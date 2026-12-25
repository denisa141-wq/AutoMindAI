#include "ai/persistent_vector_index.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <system_error>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#include <utility>
#include <unordered_set>

namespace automind::ai {
namespace {
constexpr char kMagic[] = {'A','M','V','E','C','1','\0','\0'};
constexpr std::uint32_t kVersion = 1;
constexpr std::uint32_t kMaxEntries = 1000000;
constexpr std::uint32_t kMaxDimensions = 65536;
constexpr std::uint32_t kMaxString = 1024U * 1024U;

bool write_u32(std::ostream& out,std::uint32_t value){for(unsigned i=0;i<4;++i)out.put(static_cast<char>((value>>(i*8U))&0xffU));return static_cast<bool>(out);}
bool read_u32(std::istream& in,std::uint32_t& value){value=0;for(unsigned i=0;i<4;++i){const int c=in.get();if(c==std::char_traits<char>::eof())return false;value|=static_cast<std::uint32_t>(static_cast<unsigned char>(c))<<(i*8U);}return true;}
bool write_string(std::ostream& out,const std::string& value){if(value.size()>kMaxString||!write_u32(out,static_cast<std::uint32_t>(value.size())))return false;out.write(value.data(),static_cast<std::streamsize>(value.size()));return static_cast<bool>(out);}
bool read_string(std::istream& in,std::string& value){std::uint32_t n=0;if(!read_u32(in,n)||n>kMaxString)return false;value.assign(n,'\0');if(n)in.read(value.data(),static_cast<std::streamsize>(n));return static_cast<bool>(in);}
VectorIndexResult fail(std::string error){return {false,std::move(error)};}
VectorIndexResult ok(){return {true,{}};}
double cosine(const std::vector<float>& a,const std::vector<float>& b){double dot=0.0,aa=0.0,bb=0.0;for(std::size_t i=0;i<a.size();++i){const double x=a[i],y=b[i];dot+=x*y;aa+=x*x;bb+=y*y;}if(aa==0.0||bb==0.0)return 0.0;return std::clamp(dot/(std::sqrt(aa)*std::sqrt(bb)),-1.0,1.0);}
}
PersistentVectorIndex::PersistentVectorIndex(std::filesystem::path file_path):file_path_(std::move(file_path)){}
bool PersistentVectorIndex::valid_entry(const VectorEntry& e,std::string& error){if(e.record_id.empty()){error="record id is required";return false;}if(e.provider_id.empty()){error="embedding provider id is required";return false;}if(e.embedding.empty()||e.embedding.size()>kMaxDimensions){error="embedding dimension is invalid";return false;}if(e.record_id.size()>kMaxString||e.provider_id.size()>kMaxString){error="entry identifier exceeds size limit";return false;}for(float v:e.embedding)if(!std::isfinite(v)){error="embedding contains a non-finite value";return false;}return true;}
VectorIndexResult PersistentVectorIndex::load(){std::lock_guard<std::mutex> lock(mutex_);std::ifstream in(file_path_,std::ios::binary);if(!in){if(!std::filesystem::exists(file_path_))return ok();return fail("cannot open vector index");}char magic[sizeof(kMagic)]{};in.read(magic,static_cast<std::streamsize>(sizeof(magic)));if(!in||!std::equal(std::begin(magic),std::end(magic),std::begin(kMagic)))return fail("invalid vector index header");std::uint32_t version=0,count=0,dimension=0;if(!read_u32(in,version)||version!=kVersion||!read_u32(in,count)||count>kMaxEntries||!read_u32(in,dimension)||dimension>kMaxDimensions)return fail("unsupported vector index version or invalid dimensions");std::vector<VectorEntry> loaded;loaded.reserve(count);for(std::uint32_t i=0;i<count;++i){VectorEntry e;std::uint32_t n=0;if(!read_string(in,e.record_id)||!read_string(in,e.provider_id)||!read_u32(in,n)||n!=dimension||n==0)return fail("invalid vector entry header");e.embedding.resize(n);for(float& v:e.embedding){std::uint32_t bits=0;if(!read_u32(in,bits))return fail("truncated vector entry");v=0.0F;static_assert(sizeof(v)==sizeof(bits));std::memcpy(&v,&bits,sizeof(v));}std::string error;if(!valid_entry(e,error))return fail("invalid vector entry: "+error);if(std::any_of(loaded.begin(),loaded.end(),[&](const auto& x){return x.record_id==e.record_id;}))return fail("duplicate record id in vector index");loaded.push_back(std::move(e));}if(in.peek()!=std::char_traits<char>::eof())return fail("unexpected trailing vector index data");if(count==0&&dimension!=0)return fail("empty vector index has nonzero dimensions");entries_=std::move(loaded);dimensions_=dimension;return ok();}
VectorIndexResult PersistentVectorIndex::save_locked(std::stop_token cancellation) const {
    if (cancellation.stop_requested()) return fail("vector index save cancelled");
    std::error_code ec;
    if (!file_path_.parent_path().empty())
        std::filesystem::create_directories(file_path_.parent_path(), ec);
    if (ec) return fail("cannot create vector index directory: " + ec.message());

    auto temp = file_path_;
    temp += ".tmp";
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    if (!out) return fail("cannot create temporary vector index");
    const auto cancel_or_fail = [&](const std::string& message) {
        out.close();
        std::error_code remove_error;
        std::filesystem::remove(temp, remove_error);
        return fail(message);
    };

    out.write(kMagic, static_cast<std::streamsize>(sizeof(kMagic)));
    if (!write_u32(out, kVersion) ||
        !write_u32(out, static_cast<std::uint32_t>(entries_.size())) ||
        !write_u32(out, static_cast<std::uint32_t>(dimensions_)))
        return cancel_or_fail("cannot write vector index header");

    for (const auto& entry : entries_) {
        if (cancellation.stop_requested())
            return cancel_or_fail("vector index save cancelled");
        if (!write_string(out, entry.record_id) ||
            !write_string(out, entry.provider_id) ||
            !write_u32(out, static_cast<std::uint32_t>(entry.embedding.size())))
            return cancel_or_fail("cannot write vector entry header");
        for (std::size_t i = 0; i < entry.embedding.size(); ++i) {
            if ((i % 1024U) == 0U && cancellation.stop_requested())
                return cancel_or_fail("vector index save cancelled");
            std::uint32_t bits = 0;
            std::memcpy(&bits, &entry.embedding[i], sizeof(bits));
            if (!write_u32(out, bits))
                return cancel_or_fail("cannot write vector component");
        }
    }
    if (cancellation.stop_requested())
        return cancel_or_fail("vector index save cancelled");
    out.flush();
    if (!out) return cancel_or_fail("cannot flush vector index");
    if (cancellation.stop_requested())
        return cancel_or_fail("vector index save cancelled");
    out.close();
    if (!out) {
        std::error_code remove_error;
        std::filesystem::remove(temp, remove_error);
        return fail("cannot close vector index");
    }
    if (cancellation.stop_requested()) {
        std::error_code remove_error;
        std::filesystem::remove(temp, remove_error);
        return fail("vector index save cancelled");
    }

#ifdef _WIN32
    if (!MoveFileExW(temp.c_str(), file_path_.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        const std::error_code replace_error(
            static_cast<int>(GetLastError()), std::system_category());
        std::error_code remove_error;
        std::filesystem::remove(temp, remove_error);
        return fail("cannot replace vector index: " + replace_error.message());
    }
#else
    std::filesystem::rename(temp, file_path_, ec);
    if (ec) {
        std::error_code remove_error;
        std::filesystem::remove(temp, remove_error);
        return fail("cannot replace vector index: " + ec.message());
    }
#endif
    return ok();
}
VectorIndexResult PersistentVectorIndex::save()const{std::lock_guard<std::mutex> lock(mutex_);return save_locked();}
VectorIndexResult PersistentVectorIndex::upsert(VectorEntry entry){std::string error;if(!valid_entry(entry,error))return fail(error);std::lock_guard<std::mutex> lock(mutex_);if(!entries_.empty()&&entry.embedding.size()!=dimensions_)return fail("embedding dimensions do not match this index");const auto it=std::find_if(entries_.begin(),entries_.end(),[&](const auto& e){return e.record_id==entry.record_id;});if(it!=entries_.end()){if(it->provider_id!=entry.provider_id)return fail("cannot change provider for an existing index record; erase it first");const auto old=*it;*it=std::move(entry);auto result=save_locked();if(!result.success)*it=old;return result;}const auto old_dimensions=dimensions_;dimensions_=entry.embedding.size();entries_.push_back(std::move(entry));auto result=save_locked();if(!result.success){entries_.pop_back();dimensions_=old_dimensions;}return result;}
VectorIndexResult PersistentVectorIndex::replace_all(
    std::vector<VectorEntry> entries, std::stop_token cancellation) {
    if (cancellation.stop_requested()) return fail("vector index replacement cancelled");
    if (entries.size() > kMaxEntries) return fail("replacement exceeds the supported entry limit");
    std::size_t new_dimensions = 0;
    std::unordered_set<std::string> seen_ids;
    for (const auto& entry : entries) {
        if (cancellation.stop_requested())
            return fail("vector index replacement cancelled");
        std::string error;
        if (!valid_entry(entry, error)) return fail(error);
        if (new_dimensions == 0) new_dimensions = entry.embedding.size();
        if (entry.embedding.size() != new_dimensions)
            return fail("replacement entries have inconsistent dimensions");
        if (!seen_ids.insert(entry.record_id).second)
            return fail("replacement contains duplicate record identifiers");
    }

    std::lock_guard<std::mutex> lock(mutex_);
    auto previous_entries = std::move(entries_);
    const auto previous_dimensions = dimensions_;
    entries_ = std::move(entries);
    dimensions_ = new_dimensions;
    auto result = save_locked(cancellation);
    if (!result.success) {
        entries_ = std::move(previous_entries);
        dimensions_ = previous_dimensions;
    }
    return result;
}

VectorIndexResult PersistentVectorIndex::erase(const std::string& record_id){std::lock_guard<std::mutex> lock(mutex_);const auto it=std::find_if(entries_.begin(),entries_.end(),[&](const auto& e){return e.record_id==record_id;});if(it==entries_.end())return fail("record is not indexed");const auto old=*it;const auto pos=static_cast<std::size_t>(std::distance(entries_.begin(),it));entries_.erase(it);const auto old_dimensions=dimensions_;if(entries_.empty())dimensions_=0;auto result=save_locked();if(!result.success){entries_.insert(entries_.begin()+static_cast<std::ptrdiff_t>(pos),old);dimensions_=old_dimensions;}return result;}
std::vector<VectorSearchHit> PersistentVectorIndex::search(const std::string& provider_id,const std::vector<float>& query,std::size_t limit,double minimum_similarity)const{std::lock_guard<std::mutex> lock(mutex_);std::vector<VectorSearchHit> result;if(provider_id.empty()||query.size()!=dimensions_||query.empty()||!std::isfinite(minimum_similarity)||minimum_similarity < -1.0||minimum_similarity>1.0)return result;for(float v:query)if(!std::isfinite(v))return {};for(const auto& e:entries_)if(e.provider_id==provider_id){const double score=cosine(query,e.embedding);if(score>=minimum_similarity)result.push_back({e.record_id,score});}std::sort(result.begin(),result.end(),[](const auto& a,const auto& b){if(a.similarity==b.similarity)return a.record_id<b.record_id;return a.similarity>b.similarity;});if(result.size()>limit)result.resize(limit);return result;}
std::size_t PersistentVectorIndex::size()const{std::lock_guard<std::mutex> lock(mutex_);return entries_.size();}
std::vector<std::string> PersistentVectorIndex::record_ids() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<std::string> result;
    result.reserve(entries_.size());
    for (const auto& entry : entries_) result.push_back(entry.record_id);
    return result;
}
std::vector<std::string> PersistentVectorIndex::provider_ids() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<std::string> result;
    result.reserve(entries_.size());
    for (const auto& entry : entries_) result.push_back(entry.provider_id);
    std::sort(result.begin(), result.end());
    result.erase(std::unique(result.begin(), result.end()), result.end());
    return result;
}
std::size_t PersistentVectorIndex::dimensions()const{std::lock_guard<std::mutex> lock(mutex_);return dimensions_;}
const std::filesystem::path& PersistentVectorIndex::path()const noexcept{return file_path_;}
} // namespace automind::ai
