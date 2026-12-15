#include "ai/source_provenance.hpp"

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <limits>
#include <system_error>
#include <utility>

namespace automind::ai {
namespace {
constexpr char kMagic[] = {'A','M','P','R','O','V','1','\0'};
constexpr std::uint32_t kVersion = 1;
constexpr std::uint32_t kMaxItems = 100000;
constexpr std::uint32_t kMaxString = 4U * 1024U * 1024U;

bool write_u32(std::ostream& out, std::uint32_t value) {
    for (unsigned i = 0; i < 4; ++i) out.put(static_cast<char>((value >> (i * 8U)) & 0xffU));
    return static_cast<bool>(out);
}
bool read_u32(std::istream& in, std::uint32_t& value) {
    value = 0;
    for (unsigned i = 0; i < 4; ++i) {
        const int c = in.get();
        if (c == std::char_traits<char>::eof()) return false;
        value |= static_cast<std::uint32_t>(static_cast<unsigned char>(c)) << (i * 8U);
    }
    return true;
}
bool write_string(std::ostream& out, const std::string& value) {
    if (value.size() > kMaxString || !write_u32(out, static_cast<std::uint32_t>(value.size()))) return false;
    out.write(value.data(), static_cast<std::streamsize>(value.size()));
    return static_cast<bool>(out);
}
bool read_string(std::istream& in, std::string& value) {
    std::uint32_t size = 0;
    if (!read_u32(in, size) || size > kMaxString) return false;
    value.assign(size, '\0');
    if (size != 0) in.read(value.data(), static_cast<std::streamsize>(size));
    return static_cast<bool>(in);
}
bool write_source(std::ostream& out, const KnowledgeSource& s) {
    return write_string(out,s.id) && write_string(out,s.title) && write_string(out,s.source_type) &&
        write_string(out,s.uri) && write_string(out,s.publisher) && write_string(out,s.captured_utc) &&
        write_string(out,s.checksum) && write_string(out,s.notes);
}
bool read_source(std::istream& in, KnowledgeSource& s) {
    return read_string(in,s.id) && read_string(in,s.title) && read_string(in,s.source_type) &&
        read_string(in,s.uri) && read_string(in,s.publisher) && read_string(in,s.captured_utc) &&
        read_string(in,s.checksum) && read_string(in,s.notes);
}
ProvenanceResult fail(std::string message) { return {false, std::move(message)}; }
ProvenanceResult ok() { return {true, {}}; }
}

SourceProvenance::SourceProvenance(std::filesystem::path file_path) : file_path_(std::move(file_path)) {}

bool SourceProvenance::valid_source(const KnowledgeSource& s, std::string& error) {
    if (s.id.empty()) { error = "source id is required"; return false; }
    if (s.title.empty()) { error = "source title is required"; return false; }
    if (s.source_type.empty()) { error = "source type is required"; return false; }
    if (s.id.size() > 4096 || s.title.size() > kMaxString || s.source_type.size() > 4096 ||
        s.uri.size() > kMaxString || s.publisher.size() > kMaxString || s.captured_utc.size() > 4096 ||
        s.checksum.size() > 4096 || s.notes.size() > kMaxString) {
        error = "source field exceeds size limit"; return false;
    }
    return true;
}

ProvenanceResult SourceProvenance::load() {
    std::lock_guard<std::mutex> lock(mutex_);
    std::ifstream in(file_path_, std::ios::binary);
    if (!in) {
        if (!std::filesystem::exists(file_path_)) return ok();
        return fail("cannot open provenance file");
    }
    char magic[sizeof(kMagic)]{};
    in.read(magic, static_cast<std::streamsize>(sizeof(magic)));
    if (!in || !std::equal(std::begin(magic), std::end(magic), std::begin(kMagic))) return fail("invalid provenance file header");
    std::uint32_t version=0, source_count=0, link_count=0;
    if (!read_u32(in,version) || version != kVersion || !read_u32(in,source_count) || source_count > kMaxItems)
        return fail("unsupported version or invalid source count");
    std::vector<KnowledgeSource> loaded_sources;
    loaded_sources.reserve(source_count);
    for (std::uint32_t i=0;i<source_count;++i) {
        KnowledgeSource s;
        std::string error;
        if (!read_source(in,s) || !valid_source(s,error)) return fail("invalid source record in provenance file");
        if (std::any_of(loaded_sources.begin(),loaded_sources.end(),[&](const auto& x){return x.id==s.id;})) return fail("duplicate source id in provenance file");
        loaded_sources.push_back(std::move(s));
    }
    if (!read_u32(in,link_count) || link_count > kMaxItems) return fail("invalid source link count");
    std::vector<SourceLink> loaded_links;
    loaded_links.reserve(link_count);
    for (std::uint32_t i=0;i<link_count;++i) {
        SourceLink link;
        if (!read_string(in,link.record_id) || !read_string(in,link.source_id) || !read_string(in,link.excerpt) ||
            link.record_id.empty() || link.source_id.empty()) return fail("invalid source link");
        const bool source_exists = std::any_of(loaded_sources.begin(),loaded_sources.end(),[&](const auto& s){return s.id==link.source_id;});
        const bool duplicate = std::any_of(loaded_links.begin(),loaded_links.end(),[&](const auto& x){return x.record_id==link.record_id && x.source_id==link.source_id;});
        if (!source_exists || duplicate) return fail("orphaned or duplicate source link");
        loaded_links.push_back(std::move(link));
    }
    if (in.peek() != std::char_traits<char>::eof()) return fail("unexpected trailing data in provenance file");
    sources_ = std::move(loaded_sources);
    links_ = std::move(loaded_links);
    return ok();
}

ProvenanceResult SourceProvenance::save_locked() const {
    std::error_code ec;
    if (!file_path_.parent_path().empty()) std::filesystem::create_directories(file_path_.parent_path(),ec);
    if (ec) return fail("cannot create provenance directory: " + ec.message());
    auto temp = file_path_; temp += ".tmp";
    {
        std::ofstream out(temp,std::ios::binary|std::ios::trunc);
        if (!out) return fail("cannot create temporary provenance file");
        out.write(kMagic,static_cast<std::streamsize>(sizeof(kMagic)));
        if (!write_u32(out,kVersion) || !write_u32(out,static_cast<std::uint32_t>(sources_.size()))) return fail("cannot write provenance header");
        for (const auto& s:sources_) if (!write_source(out,s)) return fail("cannot write provenance source");
        if (!write_u32(out,static_cast<std::uint32_t>(links_.size()))) return fail("cannot write provenance link count");
        for (const auto& l:links_) if (!write_string(out,l.record_id)||!write_string(out,l.source_id)||!write_string(out,l.excerpt)) return fail("cannot write provenance link");
        out.flush(); if (!out) return fail("cannot flush provenance file");
    }
    std::filesystem::rename(temp,file_path_,ec);
    if (ec) {
        std::error_code remove_ec;
        std::filesystem::remove(file_path_,remove_ec);
        ec.clear(); std::filesystem::rename(temp,file_path_,ec);
    }
    if (ec) return fail("cannot replace provenance file: " + ec.message());
    return ok();
}
ProvenanceResult SourceProvenance::save() const { std::lock_guard<std::mutex> lock(mutex_); return save_locked(); }

ProvenanceResult SourceProvenance::add_source(KnowledgeSource source) {
    std::string error; if (!valid_source(source,error)) return fail(error);
    std::lock_guard<std::mutex> lock(mutex_);
    if (std::any_of(sources_.begin(),sources_.end(),[&](const auto& s){return s.id==source.id;})) return fail("source id already exists");
    sources_.push_back(std::move(source));
    auto result=save_locked(); if (!result.success) sources_.pop_back(); return result;
}
ProvenanceResult SourceProvenance::attach(std::string record_id,std::string source_id,std::string excerpt) {
    if (record_id.empty() || source_id.empty()) return fail("record id and source id are required");
    std::lock_guard<std::mutex> lock(mutex_);
    const bool exists=std::any_of(sources_.begin(),sources_.end(),[&](const auto& s){return s.id==source_id;});
    if (!exists) return fail("source does not exist");
    if (std::any_of(links_.begin(),links_.end(),[&](const auto& l){return l.record_id==record_id&&l.source_id==source_id;})) return fail("source is already attached to record");
    links_.push_back({std::move(record_id),std::move(source_id),std::move(excerpt)});
    auto result=save_locked(); if (!result.success) links_.pop_back(); return result;
}
ProvenanceResult SourceProvenance::detach(const std::string& record_id,const std::string& source_id) {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it=std::find_if(links_.begin(),links_.end(),[&](const auto& l){return l.record_id==record_id&&l.source_id==source_id;});
    if (it==links_.end()) return fail("source link does not exist");
    const auto old=*it; const auto index=static_cast<std::size_t>(std::distance(links_.begin(),it)); links_.erase(it);
    auto result=save_locked(); if (!result.success) links_.insert(links_.begin()+static_cast<std::ptrdiff_t>(index),old); return result;
}
ProvenanceResult SourceProvenance::erase_source(const std::string& source_id) {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it=std::find_if(sources_.begin(),sources_.end(),[&](const auto& s){return s.id==source_id;});
    if (it==sources_.end()) return fail("source does not exist");
    if (std::any_of(links_.begin(),links_.end(),[&](const auto& l){return l.source_id==source_id;})) return fail("source is still attached to records");
    const auto old=*it; const auto index=static_cast<std::size_t>(std::distance(sources_.begin(),it)); sources_.erase(it);
    auto result=save_locked(); if (!result.success) sources_.insert(sources_.begin()+static_cast<std::ptrdiff_t>(index),old); return result;
}
std::vector<KnowledgeSource> SourceProvenance::sources_for_record(const std::string& record_id) const {
    std::lock_guard<std::mutex> lock(mutex_); std::vector<KnowledgeSource> result;
    for (const auto& link:links_) if (link.record_id==record_id) { const auto it=std::find_if(sources_.begin(),sources_.end(),[&](const auto& s){return s.id==link.source_id;}); if(it!=sources_.end()) result.push_back(*it); }
    return result;
}
std::vector<std::string> SourceProvenance::records_for_source(const std::string& source_id) const {
    std::lock_guard<std::mutex> lock(mutex_); std::vector<std::string> result;
    for (const auto& link : links_) {
        if (link.source_id == source_id) result.push_back(link.record_id);
    }
    return result;
}
std::vector<KnowledgeSource> SourceProvenance::sources() const { std::lock_guard<std::mutex> lock(mutex_); return sources_; }
std::size_t SourceProvenance::link_count() const { std::lock_guard<std::mutex> lock(mutex_); return links_.size(); }
const std::filesystem::path& SourceProvenance::path() const noexcept { return file_path_; }

} // namespace automind::ai
