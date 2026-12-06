#include "ai/memory_reconciler.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iomanip>
#include <set>
#include <sstream>
#include <system_error>

namespace automind::ai {
namespace {

std::string normalize_ascii(const std::string& input) {
    std::string out;
    out.reserve(input.size());
    bool previous_space = true;
    for (unsigned char ch : input) {
        if (ch < 0x80U && std::isalnum(ch)) {
            out.push_back(static_cast<char>(std::tolower(ch)));
            previous_space = false;
        } else if (ch >= 0x80U) {
            // Preserve UTF-8 bytes; this keeps Cyrillic searchable without
            // pretending to perform Unicode case folding.
            out.push_back(static_cast<char>(ch));
            previous_space = false;
        } else if (!previous_space) {
            out.push_back(' ');
            previous_space = true;
        }
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

std::set<std::string> tokens(const std::string& value) {
    std::istringstream in(normalize_ascii(value));
    std::set<std::string> result;
    std::string token;
    while (in >> token) result.insert(token);
    return result;
}

double similarity(const std::string& a, const std::string& b) {
    const auto left = tokens(a);
    const auto right = tokens(b);
    if (left.empty() || right.empty()) return 0.0;
    std::size_t intersection = 0;
    for (const auto& token : left) if (right.count(token)) ++intersection;
    const auto union_size = left.size() + right.size() - intersection;
    return union_size ? static_cast<double>(intersection) /
                        static_cast<double>(union_size) : 0.0;
}

std::string hex_encode(const std::string& value) {
    static constexpr char digits[] = "0123456789abcdef";
    std::string out;
    out.reserve(value.size() * 2U);
    for (unsigned char ch : value) {
        out.push_back(digits[ch >> 4U]);
        out.push_back(digits[ch & 0x0fU]);
    }
    return out;
}

bool hex_decode(const std::string& value, std::string& out) {
    if (value.size() % 2U) return false;
    auto digit = [](char ch) -> int {
        if (ch >= '0' && ch <= '9') return ch - '0';
        if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
        return -1;
    };
    out.clear();
    out.reserve(value.size() / 2U);
    for (std::size_t i = 0; i < value.size(); i += 2U) {
        const int hi = digit(value[i]), lo = digit(value[i + 1U]);
        if (hi < 0 || lo < 0) return false;
        out.push_back(static_cast<char>((hi << 4) | lo));
    }
    return true;
}

std::vector<std::string> split_tabs(const std::string& line) {
    std::vector<std::string> fields;
    std::size_t start = 0;
    for (;;) {
        const auto pos = line.find('\t', start);
        fields.push_back(line.substr(start, pos == std::string::npos
            ? std::string::npos : pos - start));
        if (pos == std::string::npos) break;
        start = pos + 1U;
    }
    return fields;
}

} // namespace

MemoryRevisionJournal::MemoryRevisionJournal(std::filesystem::path path)
    : path_(std::move(path)) {}

bool MemoryRevisionJournal::append(const MemoryRevision& revision,
                                   std::string& error) {
    if (path_.empty()) { error = "Revision-journal path must not be empty"; return false; }
    if (revision.record_id.empty() || revision.timestamp_utc.empty() ||
        revision.action.empty()) {
        error = "Revision fields must not be empty";
        return false;
    }
    std::error_code ec;
    const auto parent = path_.parent_path();
    if (!parent.empty()) {
        std::filesystem::create_directories(parent, ec);
        if (ec) { error = "Cannot create revision-journal directory: " + ec.message(); return false; }
    }
    const bool exists = std::filesystem::exists(path_, ec);
    if (ec) { error = "Cannot inspect revision journal: " + ec.message(); return false; }
    std::ofstream out(path_, std::ios::binary | std::ios::app);
    if (!out) { error = "Cannot open revision journal"; return false; }
    if (!exists || std::filesystem::file_size(path_, ec) == 0U) out << "AUTOMINDAI_MEMORY_HISTORY_V1\n";
    out << hex_encode(revision.timestamp_utc) << '\t'
        << hex_encode(revision.action) << '\t'
        << hex_encode(revision.record_id) << '\t'
        << hex_encode(revision.before_title) << '\t'
        << hex_encode(revision.before_content) << '\t'
        << hex_encode(revision.after_title) << '\t'
        << hex_encode(revision.after_content) << '\n';
    out.flush();
    if (!out) { error = "Failed writing revision journal"; return false; }
    return true;
}

std::vector<MemoryRevision> MemoryRevisionJournal::read_all(std::string& error) const {
    std::vector<MemoryRevision> result;
    if (path_.empty()) { error = "Revision-journal path must not be empty"; return result; }
    std::error_code ec;
    if (!std::filesystem::exists(path_, ec)) {
        if (ec) error = "Cannot inspect revision journal: " + ec.message();
        return result;
    }
    std::ifstream in(path_, std::ios::binary);
    if (!in) { error = "Cannot open revision journal"; return result; }
    std::string header;
    std::getline(in, header);
    if (header != "AUTOMINDAI_MEMORY_HISTORY_V1") {
        error = "Invalid revision-journal header";
        return {};
    }
    std::string line;
    while (std::getline(in, line)) {
        const auto fields = split_tabs(line);
        if (fields.size() != 7U) {
            // An incomplete final line can occur after power loss; ignore only
            // that final fragment, but reject malformed complete records.
            if (in.eof()) break;
            error = "Malformed revision-journal record";
            return {};
        }
        MemoryRevision item;
        std::string* destinations[] = {&item.timestamp_utc, &item.action,
            &item.record_id, &item.before_title, &item.before_content,
            &item.after_title, &item.after_content};
        for (std::size_t i = 0; i < fields.size(); ++i) {
            if (!hex_decode(fields[i], *destinations[i])) {
                error = "Invalid revision-journal encoding";
                return {};
            }
        }
        result.push_back(std::move(item));
    }
    return result;
}

MemoryReconciler::MemoryReconciler(double duplicate_threshold,
                                   double update_threshold)
    : duplicate_threshold_(duplicate_threshold),
      update_threshold_(update_threshold) {
    if (duplicate_threshold_ < 0.0 || duplicate_threshold_ > 1.0 ||
        update_threshold_ < 0.0 || update_threshold_ > duplicate_threshold_) {
        duplicate_threshold_ = 0.90;
        update_threshold_ = 0.45;
    }
}

MemoryProposal MemoryReconciler::propose(const MemoryCandidate& candidate,
                                         const LocalKnowledgeStore& store,
                                         std::string new_id,
                                         std::string created_utc) const {
    MemoryProposal proposal;
    proposal.proposed.id = std::move(new_id);
    proposal.proposed.kind = RecordKind::Memory;
    proposal.proposed.title = candidate.title;
    proposal.proposed.content = candidate.content;
    proposal.proposed.tags = {"user-approved", "reconciled-memory"};
    proposal.proposed.source = "explicit-user-statement";
    proposal.proposed.created_utc = std::move(created_utc);

    if (candidate.content.empty() || candidate.content.size() > 2048U ||
        proposal.proposed.id.empty() || proposal.proposed.created_utc.empty()) {
        proposal.explanation = "Candidate is incomplete or exceeds the size limit";
        return proposal;
    }

    double best = 0.0;
    KnowledgeRecord best_record;
    for (const auto& record : store.records()) {
        if (record.kind != RecordKind::Memory) continue;
        const double score = similarity(candidate.content, record.content);
        if (score > best) { best = score; best_record = record; }
    }
    proposal.similarity = best;
    if (best >= duplicate_threshold_) {
        proposal.kind = MemoryChangeKind::Duplicate;
        proposal.target_id = best_record.id;
        proposal.previous = best_record;
        proposal.explanation = "A highly similar memory already exists; no change is recommended";
    } else if (best >= update_threshold_) {
        proposal.kind = MemoryChangeKind::Update;
        proposal.target_id = best_record.id;
        proposal.previous = best_record;
        proposal.proposed.id = best_record.id;
        proposal.explanation = "A related memory exists; review the proposed replacement carefully";
    } else {
        proposal.kind = MemoryChangeKind::Create;
        proposal.explanation = "No sufficiently similar memory was found";
    }
    return proposal;
}

MemoryCommitResult MemoryReconciler::commit(const MemoryProposal& proposal,
                                             LocalKnowledgeStore& store,
                                             MemoryRevisionJournal& journal,
                                             bool user_approved,
                                             std::string timestamp_utc) const {
    if (!user_approved) return {false, false, "Explicit user approval is required"};
    if (proposal.proposed.id.empty() || proposal.proposed.content.empty() ||
        timestamp_utc.empty()) {
        return {false, false, "Proposal is incomplete"};
    }
    if (proposal.kind == MemoryChangeKind::Duplicate) {
        return {true, false, "Duplicate detected; existing memory was left unchanged"};
    }

    const bool updating = proposal.kind == MemoryChangeKind::Update ||
                          proposal.kind == MemoryChangeKind::Merge;
    if (updating) {
        const auto records = store.records();
        const auto found = std::find_if(records.begin(), records.end(),
            [&](const KnowledgeRecord& record) {
                return record.id == proposal.target_id &&
                       record.kind == RecordKind::Memory;
            });
        if (found == records.end()) return {false, false, "Target memory no longer exists"};
        if (found->content != proposal.previous.content ||
            found->title != proposal.previous.title) {
            return {false, false, "Target memory changed since proposal; create a new proposal"};
        }
    }

    MemoryRevision revision;
    revision.timestamp_utc = std::move(timestamp_utc);
    revision.action = updating ? (proposal.kind == MemoryChangeKind::Merge ? "merge" : "update")
                               : "create";
    revision.record_id = proposal.proposed.id;
    if (updating) {
        revision.before_title = proposal.previous.title;
        revision.before_content = proposal.previous.content;
    }
    revision.after_title = proposal.proposed.title;
    revision.after_content = proposal.proposed.content;

    std::string journal_error;
    if (!journal.append(revision, journal_error)) {
        return {false, false, "Could not preserve revision history: " + journal_error};
    }
    KnowledgeRecord record = proposal.proposed;
    record.kind = RecordKind::Memory;
    const auto saved = store.upsert(std::move(record));
    if (!saved.success) return {false, false, "History recorded, but memory update failed: " + saved.error};
    return {true, true, {}};
}

} // namespace automind::ai
