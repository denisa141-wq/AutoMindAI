#include "automindai/apsds.hpp"
#include <algorithm>
#include <charconv>
#include <cstdint>
#include <fstream>
#include <limits>
#include <mutex>
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/file.h>
#include <unistd.h>
#endif
#include <iomanip>
#include <system_error>
#include <sstream>
#include <unordered_map>
#include <unordered_set>
namespace automindai::apsds {
namespace {
constexpr std::size_t kMaxGoalIdLength = 256;
constexpr std::size_t kMaxTitleLength = 1024;
constexpr std::size_t kMaxDomainLength = 128;
constexpr std::size_t kMaxEvidenceCount = 1000;
constexpr std::size_t kMaxStepCount = 1000;
constexpr std::size_t kMaxEvidenceSourceLength = 1024;
constexpr std::size_t kMaxEvidenceObservationLength = 8192;
constexpr std::size_t kMaxStepIdLength = 256;
constexpr std::size_t kMaxStepDescriptionLength = 4096;
constexpr std::uintmax_t kMaxJournalBytes = 64ULL * 1024ULL * 1024ULL;
constexpr std::size_t kMaxJournalRecordBytes = 32ULL * 1024ULL * 1024ULL;
constexpr std::size_t kMaxJournalGoals = 10000;
std::mutex g_apsds_journal_mutex;

bool valid_text(const std::string& value, const std::size_t max_length) {
    if (value.empty() || value.size() > max_length) {
        return false;
    }
    return std::none_of(value.begin(), value.end(), [](const unsigned char character) {
        return character < 0x20 || character == 0x7f;
    });
}

bool valid_scheduler_task_ids(const Proposal& proposal) {
    for (const auto& step : proposal.steps) {
        const auto generated_size = 9U +
            std::to_string(proposal.id.size()).size() + proposal.id.size() +
            std::to_string(step.id.size()).size() + step.id.size();
        if (generated_size > kMaxScheduledTaskIdBytes) {
            return false;
        }
    }
    return true;
}
bool valid_proposal(const Proposal& proposal, const Policy& policy) {
    if (!valid_text(proposal.id, kMaxGoalIdLength) ||
        !valid_text(proposal.title, kMaxTitleLength) ||
        !valid_text(proposal.domain, kMaxDomainLength) ||
        proposal.resource_units == 0 ||
        proposal.resource_units > policy.max_resource_units_per_goal ||
        proposal.priority < 0 || proposal.priority > 100 ||
        proposal.evidence.empty() || proposal.evidence.size() > kMaxEvidenceCount ||
        proposal.steps.empty() || proposal.steps.size() > kMaxStepCount ||
        !valid_scheduler_task_ids(proposal)) {
        return false;
    }
    const int risk = static_cast<int>(proposal.risk);
    if (risk < static_cast<int>(Risk::InternalReversible) ||
        risk > static_cast<int>(Risk::SafetyCritical)) {
        return false;
    }
    for (const auto& evidence : proposal.evidence) {
        if (!valid_text(evidence.source, kMaxEvidenceSourceLength) ||
            !valid_text(evidence.observation, kMaxEvidenceObservationLength)) {
            return false;
        }
    }
    for (std::size_t i = 0; i < proposal.steps.size(); ++i) {
        const auto& step = proposal.steps[i];
        if (!valid_text(step.id, kMaxStepIdLength) ||
            !valid_text(step.description, kMaxStepDescriptionLength)) {
            return false;
        }
        for (std::size_t j = i + 1; j < proposal.steps.size(); ++j) {
            if (step.id == proposal.steps[j].id) {
                return false;
            }
        }
    }
    return true;
}
bool read_field(const std::string& value, std::size_t& pos, std::string& out) {
    const auto colon=value.find(':',pos); if(colon==std::string::npos) return false;
    std::size_t length=0; const auto parsed=std::from_chars(value.data()+pos,value.data()+colon,length);
    if(parsed.ec!=std::errc{} || parsed.ptr!=value.data()+colon || length>value.size()-colon-1) return false;
    pos=colon+1; out.assign(value,pos,length); pos+=length; return true;
}
bool protected_risk(Risk risk) { return risk!=Risk::InternalReversible; }
bool persistence_failure(const std::string& error) {
    return error == "Cannot open APSDS journal" ||
        error == "Failed writing APSDS journal" ||
        error == "Failed serializing APSDS journal record" ||
        error.rfind("Cannot create APSDS journal directory:", 0) == 0 ||
        error.rfind("Cannot inspect APSDS journal size:", 0) == 0 ||
        error == "APSDS journal size limit exceeded" ||
        error == "APSDS journal must be a regular non-symlink file" ||
        error == "Cannot safely open APSDS journal" ||
        error == "Cannot open APSDS journal" ||
        error == "APSDS journal is unsafe, locked, or its size limit would be exceeded" ||
        error == "APSDS journal is unsafe, changed during read, or exceeds its size limit";
}

bool read_journal_contents(const std::filesystem::path& path,
                           std::string& contents, std::string& error) {
    const std::lock_guard<std::mutex> journal_guard(g_apsds_journal_mutex);
#ifdef _WIN32
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr, OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_SEQUENTIAL_SCAN,
        nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        const DWORD code = GetLastError();
        if (code == ERROR_FILE_NOT_FOUND || code == ERROR_PATH_NOT_FOUND) {
            contents.clear();
            error.clear();
            return true;
        }
        error = "Cannot safely open APSDS journal";
        return false;
    }
    BY_HANDLE_FILE_INFORMATION info{};
    LARGE_INTEGER size{};
    OVERLAPPED lock{};
    bool locked = false;
    bool ok = GetFileInformationByHandle(file, &info) != 0 &&
        GetFileType(file) == FILE_TYPE_DISK &&
        (info.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY |
                                  FILE_ATTRIBUTE_DEVICE)) == 0U &&
        GetFileSizeEx(file, &size) != 0 && size.QuadPart >= 0 &&
        static_cast<std::uintmax_t>(size.QuadPart) <= kMaxJournalBytes;
    if (ok) {
        locked = LockFileEx(file, LOCKFILE_FAIL_IMMEDIATELY, 0, static_cast<DWORD>(kMaxJournalBytes), 0U, &lock) != 0;
        ok = locked;
    }
    if (ok) {
        LARGE_INTEGER locked_size{};
        ok = GetFileSizeEx(file, &locked_size) != 0 && locked_size.QuadPart >= 0 &&
            static_cast<std::uintmax_t>(locked_size.QuadPart) <= kMaxJournalBytes;
        if (ok) {
            contents.assign(static_cast<std::size_t>(locked_size.QuadPart), '\0');
            std::size_t offset = 0;
            while (offset < contents.size()) {
                DWORD received = 0;
                const DWORD request = static_cast<DWORD>(std::min<std::size_t>(
                    contents.size() - offset, static_cast<std::size_t>(MAXDWORD)));
                if (!ReadFile(file, contents.data() + offset, request, &received, nullptr) ||
                    received == 0U) {
                    ok = false;
                    break;
                }
                offset += received;
            }
            char extra = 0;
            DWORD trailing = 0;
            LARGE_INTEGER final_size{};
            if (ok) {
                ok = ReadFile(file, &extra, 1U, &trailing, nullptr) != 0 &&
                    trailing == 0U && GetFileSizeEx(file, &final_size) != 0 &&
                    final_size.QuadPart == locked_size.QuadPart;
            }
        }
    }
    if (locked) (void)UnlockFileEx(file, 0, static_cast<DWORD>(kMaxJournalBytes), 0U, &lock);
    (void)CloseHandle(file);
    if (!ok) {
        error = "APSDS journal is unsafe, changed during read, or exceeds its size limit";
        return false;
    }
#else
    const int file = ::open(path.c_str(), O_RDONLY | O_NOFOLLOW | O_NONBLOCK
#ifdef O_CLOEXEC
        | O_CLOEXEC
#endif
    );
    if (file < 0) {
        if (errno == ENOENT) {
            contents.clear();
            error.clear();
            return true;
        }
        error = "Cannot safely open APSDS journal";
        return false;
    }
    struct stat info {};
    bool ok = ::fstat(file, &info) == 0 && S_ISREG(info.st_mode) &&
        info.st_size >= 0 && static_cast<std::uintmax_t>(info.st_size) <= kMaxJournalBytes;
    bool locked = false;
    if (ok) {
        locked = ::flock(file, LOCK_SH | LOCK_NB) == 0;
        ok = locked;
    }
    if (ok) {
        struct stat locked_info {};
        ok = ::fstat(file, &locked_info) == 0 && S_ISREG(locked_info.st_mode) &&
            locked_info.st_size >= 0 &&
            static_cast<std::uintmax_t>(locked_info.st_size) <= kMaxJournalBytes;
        if (ok) {
            contents.assign(static_cast<std::size_t>(locked_info.st_size), '\0');
            std::size_t offset = 0;
            while (offset < contents.size()) {
                const auto received = ::read(file, contents.data() + offset,
                                             contents.size() - offset);
                if (received < 0 && errno == EINTR) continue;
                if (received <= 0) {
                    ok = false;
                    break;
                }
                offset += static_cast<std::size_t>(received);
            }
            char extra = 0;
            const auto trailing = ok ? ::read(file, &extra, 1U) : -1;
            struct stat final_info {};
            if (ok) {
                ok = trailing == 0 && ::fstat(file, &final_info) == 0 &&
                    final_info.st_size == locked_info.st_size;
            }
        }
    }
    if (locked) (void)::flock(file, LOCK_UN);
    (void)::close(file);
    if (!ok) {
        error = "APSDS journal is unsafe, changed during read, or exceeds its size limit";
        return false;
    }
#endif
    error.clear();
    return true;
}
}
PlanningEngine::PlanningEngine(Policy policy,std::filesystem::path journal)
    :policy_(std::move(policy)),journal_(std::move(journal)){}
bool PlanningEngine::domain_allowed(const std::string& d) const {
    return std::find(policy_.allowed_domains.begin(),policy_.allowed_domains.end(),d)!=policy_.allowed_domains.end();
}
bool PlanningEngine::persist(const Goal& g,std::string& error) const {
    const std::lock_guard<std::mutex> journal_guard(g_apsds_journal_mutex);
    const auto& p = g.proposal;
    std::ostringstream record;
    record << "APSDS_GOAL_V1 " << std::quoted(p.id) << ' ' << std::quoted(p.title) << ' '
           << std::quoted(p.domain) << ' ' << p.priority << ' ' << p.resource_units << ' '
           << static_cast<int>(p.risk) << ' ' << static_cast<int>(g.status) << ' '
           << p.evidence.size() << ' ' << p.steps.size() << '\n';
    for (const auto& evidence : p.evidence)
        record << "E " << std::quoted(evidence.source) << ' '
               << std::quoted(evidence.observation) << '\n';
    for (const auto& step : p.steps)
        record << "S " << std::quoted(step.id) << ' ' << std::quoted(step.description) << ' '
               << step.requires_approval << ' ' << step.approved << ' ' << step.completed << '\n';
    if (!record) {
        error = "Failed serializing APSDS journal record";
        return false;
    }
    const auto serialized = record.str();
    if (serialized.size() > kMaxJournalRecordBytes) {
        error = "APSDS journal size limit exceeded";
        return false;
    }
    std::error_code ec;
    if (!journal_.parent_path().empty())
        std::filesystem::create_directories(journal_.parent_path(), ec);
    if (ec) {
        error = "Cannot create APSDS journal directory: " + ec.message();
        return false;
    }

#ifdef _WIN32
    HANDLE file = CreateFileW(journal_.c_str(), GENERIC_READ | GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS,
        FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        error = "Cannot open APSDS journal";
        return false;
    }
    BY_HANDLE_FILE_INFORMATION info{};
    LARGE_INTEGER size{};
    bool ok = GetFileInformationByHandle(file, &info) != 0 &&
        GetFileType(file) == FILE_TYPE_DISK &&
        (info.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY |
                                  FILE_ATTRIBUTE_DEVICE)) == 0U;
    OVERLAPPED lock{};
    bool locked = false;
    if (ok) {
        locked = LockFileEx(file, LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY, 0, static_cast<DWORD>(kMaxJournalBytes), 0U, &lock) != 0;
        ok = locked;
    }
    if (ok) {
        ok = GetFileSizeEx(file, &size) != 0 && size.QuadPart >= 0 &&
            static_cast<std::uintmax_t>(size.QuadPart) <= kMaxJournalBytes &&
            serialized.size() <= kMaxJournalBytes - static_cast<std::uintmax_t>(size.QuadPart);
    }
    if (ok) {
        LARGE_INTEGER end_position{};
        ok = SetFilePointerEx(file, end_position, nullptr, FILE_END) != 0;
    }
    std::size_t offset = 0;
    while (ok && offset < serialized.size()) {
        const DWORD request = static_cast<DWORD>(std::min<std::size_t>(
            serialized.size() - offset, static_cast<std::size_t>(MAXDWORD)));
        DWORD written = 0;
        if (!WriteFile(file, serialized.data() + offset, request, &written, nullptr) ||
            written == 0U) {
            ok = false;
            break;
        }
        offset += written;
    }
    if (ok) ok = FlushFileBuffers(file) != 0;
    if (locked) (void)UnlockFileEx(file, 0, static_cast<DWORD>(kMaxJournalBytes), 0U, &lock);
    if (!CloseHandle(file)) ok = false;
    if (!ok) {
        error = "APSDS journal is unsafe, locked, or its size limit would be exceeded";
        return false;
    }
#else
    const int file = ::open(journal_.c_str(),
        O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK,
        S_IRUSR | S_IWUSR);
    if (file < 0) {
        error = "Cannot open APSDS journal";
        return false;
    }
    struct stat info {};
    bool ok = ::fstat(file, &info) == 0 && S_ISREG(info.st_mode);
    bool locked = false;
    if (ok) {
        locked = ::flock(file, LOCK_EX | LOCK_NB) == 0;
        ok = locked;
    }
    if (ok) {
        struct stat locked_info {};
        ok = ::fstat(file, &locked_info) == 0 && S_ISREG(locked_info.st_mode) &&
            locked_info.st_size >= 0 &&
            static_cast<std::uintmax_t>(locked_info.st_size) <= kMaxJournalBytes &&
            serialized.size() <= kMaxJournalBytes -
                static_cast<std::uintmax_t>(locked_info.st_size);
    }
    std::size_t offset = 0;
    while (ok && offset < serialized.size()) {
        const auto written = ::write(file, serialized.data() + offset,
                                     serialized.size() - offset);
        if (written < 0 && errno == EINTR) continue;
        if (written <= 0) {
            ok = false;
            break;
        }
        offset += static_cast<std::size_t>(written);
    }
    if (ok) {
        int sync_result = 0;
        do {
            sync_result = ::fsync(file);
        } while (sync_result != 0 && errno == EINTR);
        ok = sync_result == 0;
    }
    if (locked) (void)::flock(file, LOCK_UN);
    if (::close(file) != 0) ok = false;
    if (!ok) {
        error = "APSDS journal is unsafe, locked, or its size limit would be exceeded";
        return false;
    }
#endif
    error.clear();
    return true;
}
bool PlanningEngine::restore(std::string& error) {
    goals_.clear();
    std::string journal_contents;
    if (!read_journal_contents(journal_, journal_contents, error)) return false;
    if (journal_contents.empty()) {
        error.clear();
        return true;
    }
    std::istringstream in(journal_contents);
    std::vector<Goal> loaded;
    std::unordered_map<std::string, std::size_t> goal_indices;
    std::string tag;
    while(in>>tag){
        if(tag!="APSDS_GOAL_V1"){error="Unknown APSDS journal record";return false;}
        Goal g; auto& p=g.proposal; int risk=0,status=0; std::size_t ec=0,sc=0;
        if(!(in>>std::quoted(p.id)>>std::quoted(p.title)>>std::quoted(p.domain)>>p.priority
             >>p.resource_units>>risk>>status>>ec>>sc) ||
             risk<static_cast<int>(Risk::InternalReversible) ||
             risk>static_cast<int>(Risk::SafetyCritical) ||
             status<static_cast<int>(GoalStatus::Active) ||
             status>static_cast<int>(GoalStatus::Rejected) ||
             ec==0 || ec>kMaxEvidenceCount || sc==0 || sc>kMaxStepCount){
            error="Malformed APSDS journal goal";return false;
        }
        p.risk=static_cast<Risk>(risk); g.status=static_cast<GoalStatus>(status);
        for(std::size_t i=0;i<ec;++i){
            Evidence e;
            if(!(in>>tag>>std::quoted(e.source)>>std::quoted(e.observation))||tag!="E"){
                error="Malformed APSDS evidence";return false;
            }
            p.evidence.push_back(std::move(e));
        }
        for(std::size_t i=0;i<sc;++i){
            Step step;
            int requires_approval=0, approved=0, completed=0;
            if(!(in>>tag>>std::quoted(step.id)>>std::quoted(step.description)
                 >>requires_approval>>approved>>completed)||tag!="S"||
                 (requires_approval!=0&&requires_approval!=1)||
                 (approved!=0&&approved!=1)||(completed!=0&&completed!=1)){
                error="Malformed APSDS step";return false;
            }
            step.requires_approval=requires_approval==1;
            step.approved=approved==1;
            step.completed=completed==1;
            p.steps.push_back(std::move(step));
        }
        const auto existing=goal_indices.find(p.id);
        if(existing==goal_indices.end()){
            if(loaded.size()>=kMaxJournalGoals){
                error="APSDS journal goal count limit exceeded";
                return false;
            }
            goal_indices.emplace(p.id,loaded.size());
            loaded.push_back(std::move(g));
        }else{
            loaded[existing->second]=std::move(g);
        }
    }
    if(!in.eof()){error="I/O error reading APSDS journal";return false;}
    for (const auto& goal : loaded) {
        const auto& proposal = goal.proposal;
        if (!domain_allowed(proposal.domain) || !valid_proposal(proposal, policy_)) {
            error = "Recovered goal violates mission policy or APSDS input limits";
            return false;
        }
        std::unordered_set<std::string> step_ids;
        bool incomplete_seen = false;
        bool all_completed = true;
        for (const auto& step : proposal.steps) {
            if (!step_ids.insert(step.id).second ||
                (step.completed && incomplete_seen) ||
                (step.completed && step.requires_approval && !step.approved) ||
                (protected_risk(proposal.risk) && !step.requires_approval)) {
                error = "Recovered goal contains an invalid or out-of-order step";
                return false;
            }
            if (!step.completed) {
                incomplete_seen = true;
                all_completed = false;
            }
        }
        if ((goal.status == GoalStatus::Completed && !all_completed) ||
            ((goal.status == GoalStatus::Active || goal.status == GoalStatus::Blocked) &&
             all_completed)) {
            error = "Recovered goal status conflicts with its step completion state";
            return false;
        }
    }
    const auto active=std::count_if(loaded.begin(),loaded.end(),[](const Goal& g){return g.status==GoalStatus::Active||g.status==GoalStatus::Blocked;});
    if(static_cast<std::size_t>(active)>policy_.max_active_goals){error="Recovered goals exceed active-goal limit";return false;}
    goals_=std::move(loaded); return true;
}
bool PlanningEngine::submit(Proposal p,std::string& error) {
    if(!domain_allowed(p.domain)||!valid_proposal(p,policy_)){
        error="Proposal rejected by mission policy, APSDS input limits, or scheduler task ID limit";
        return false;
    }
    if(std::any_of(goals_.begin(),goals_.end(),[&](const Goal& g){return g.proposal.id==p.id;})){error="Duplicate goal id";return false;}
    if (std::any_of(p.steps.begin(), p.steps.end(),
                    [](const Step& step) { return step.approved; })) {
        error = "New APSDS proposals cannot pre-approve steps; use authorize after submission";
        return false;
    }
    const auto active=std::count_if(goals_.begin(),goals_.end(),[](const Goal& g){return g.status==GoalStatus::Active||g.status==GoalStatus::Blocked;});
    if(static_cast<std::size_t>(active)>=policy_.max_active_goals){error="APSDS active-goal limit reached";return false;}
    if(protected_risk(p.risk)) for(auto& s:p.steps) s.requires_approval=true;
    Goal g{std::move(p),GoalStatus::Active}; if(!persist(g,error)) return false; goals_.push_back(std::move(g)); return true;
}
bool PlanningEngine::authorize(const std::string& gid,const std::string& sid,std::string& error) {
    auto it=std::find_if(goals_.begin(),goals_.end(),[&](const Goal& g){return g.proposal.id==gid;});
    if(it==goals_.end()){error="Unknown APSDS goal";return false;}
    if (it->status != GoalStatus::Active) {
        error = "Only active APSDS goals can be authorized";
        return false;
    }
    Goal copy=*it; auto next=std::find_if(copy.proposal.steps.begin(),copy.proposal.steps.end(),[](const Step& s){return !s.completed;});
    if(next==copy.proposal.steps.end()||next->id!=sid||!next->requires_approval){error="Approval is only valid for the next protected step";return false;}
    next->approved=true;if(!persist(copy,error))return false;*it=std::move(copy);return true;
}
bool PlanningEngine::block(const std::string& gid, std::string& error) {
    auto it = std::find_if(goals_.begin(), goals_.end(),
        [&](const Goal& goal) { return goal.proposal.id == gid; });
    if (it == goals_.end()) {
        error = "Unknown APSDS goal";
        return false;
    }
    if (it->status != GoalStatus::Active) {
        error = "Only active APSDS goals can be blocked";
        return false;
    }
    Goal copy = *it;
    copy.status = GoalStatus::Blocked;
    if (!persist(copy, error)) return false;
    *it = std::move(copy);
    return true;
}

bool PlanningEngine::mark_completed(const std::string& gid,const std::string& sid,std::string& error) {
    auto it=std::find_if(goals_.begin(),goals_.end(),[&](const Goal& g){return g.proposal.id==gid;});
    if(it==goals_.end()){error="Unknown APSDS goal";return false;}
    if (it->status != GoalStatus::Active) {
        error = "Only active APSDS goals can be completed";
        return false;
    }
    Goal copy=*it;auto next=std::find_if(copy.proposal.steps.begin(),copy.proposal.steps.end(),[](const Step& s){return !s.completed;});
    if(next==copy.proposal.steps.end()||next->id!=sid||(next->requires_approval&&!next->approved)){error="Step out of order or approval missing";return false;}
    next->completed=true;
    if(std::all_of(copy.proposal.steps.begin(),copy.proposal.steps.end(),[](const Step& s){return s.completed;}))copy.status=GoalStatus::Completed;
    if (!persist(copy, error)) {
        return false;
    }
    *it = std::move(copy);
    return true;
}
std::vector<Goal> PlanningEngine::goals() const{return goals_;}
ApsdsRuntime::ApsdsRuntime(std::filesystem::path dir,
                           ResourceTelemetryProvider& telemetry,
                           ResourceMonitor& monitor, Policy policy)
    : owned_scheduler_(std::make_unique<Scheduler>(dir / "apsds_tasks.sqlite")),
      scheduler_(*owned_scheduler_),
      owned_dispatcher_(std::make_unique<ResourceAwareScheduler>(
          scheduler_, telemetry, monitor)),
      dispatcher_(*owned_dispatcher_),
      planning_(std::move(policy), dir / "apsds_journal.log") {}

ApsdsRuntime::ApsdsRuntime(std::filesystem::path dir, Scheduler& scheduler,
                           ResourceAwareScheduler& dispatcher, Policy policy)
    : owned_scheduler_(), scheduler_(scheduler), owned_dispatcher_(),
      dispatcher_(dispatcher),
      planning_(std::move(policy), dir / "apsds_journal.log"),
      load_scheduler_on_restore_(false) {}
std::string ApsdsRuntime::task_id(const std::string& g,const std::string& s){return "apsds/"+std::to_string(g.size())+"/"+g+"/"+std::to_string(s.size())+"/"+s;}
std::string ApsdsRuntime::payload(const std::string& g,const std::string& s){return "APSDS1"+std::to_string(g.size())+":"+g+std::to_string(s.size())+":"+s;}
bool ApsdsRuntime::enqueue_next(const Goal& g,std::string& error){
    if (g.status != GoalStatus::Active) {
        return true;
    }
    auto s=std::find_if(g.proposal.steps.begin(),g.proposal.steps.end(),[](const Step& x){return !x.completed;});
    if(s==g.proposal.steps.end()||(s->requires_approval&&!s->approved))return true;
    const auto id = task_id(g.proposal.id, s->id);
    const auto existing = scheduler_.find(id);
    if (existing) {
        if (existing->state == TaskState::Pending ||
            existing->state == TaskState::Running) {
            return true;
        }
        error = "Scheduler state conflicts with the next incomplete APSDS step; manual review required";
        return false;
    }
    ScheduledTask t;t.id=id;t.payload=payload(g.proposal.id,s->id);
    t.priority=g.proposal.priority>=50?TaskPriority::Normal:TaskPriority::Low;
    if(!scheduler_.enqueue(std::move(t))){error="Failed to enqueue APSDS step";return false;}return true;
}
bool ApsdsRuntime::restore(std::string& error){
    restored_ = false;
    // A failed scheduler finalization after a durable planning completion is
    // reconciled against the existing in-memory scheduler state. Do not call
    // Scheduler::load() here: its Running-task guard protects active handlers.
    if ((load_scheduler_on_restore_ && !scheduler_reconciliation_pending_ &&
         !scheduler_.load()) || !planning_.restore(error)) {
        if (error.empty()) error = "Unable to restore APSDS state";
        return false;
    }
    const auto goals = planning_.goals();
    for (const auto& task : scheduler_.snapshot()) {
        // A shared RuntimeHost queue contains unrelated task families. APSDS
        // validates only its own namespace and must not reject other handlers.
        if (task.id.rfind("apsds/", 0) != 0) {
            continue;
        }
        bool matched = false;
        for (const auto& goal : goals) {
            const auto next = std::find_if(
                goal.proposal.steps.begin(), goal.proposal.steps.end(),
                [](const Step& step) { return !step.completed; });
            for (const auto& step : goal.proposal.steps) {
                if (task.id != task_id(goal.proposal.id, step.id)) {
                    continue;
                }
                matched = true;
                const auto expected_priority = goal.proposal.priority >= 50
                    ? TaskPriority::Normal : TaskPriority::Low;
                if (task.payload != payload(goal.proposal.id, step.id) ||
                    task.priority != expected_priority) {
                    error = "APSDS scheduler task payload or priority conflicts with planning journal";
                    return false;
                }
                if (!step.completed) {
                    if (goal.status == GoalStatus::Active) {
                        if (next == goal.proposal.steps.end() || next->id != step.id) {
                            error = "Active APSDS scheduler step is non-next or out of order; manual review required";
                            return false;
                        }
                    } else if (goal.status == GoalStatus::Blocked) {
                        if (task.state == TaskState::Running ||
                            task.state == TaskState::CancelRequested) {
                            error = "Blocked APSDS goal still has an active handler; manual review required";
                            return false;
                        }
                    } else {
                        error = "Non-active APSDS scheduler step is out of order; manual review required";
                        return false;
                    }
                }
                if (!step.completed && step.requires_approval && !step.approved) {
                    error = "Unapproved APSDS step has a persisted scheduler task; manual review required";
                    return false;
                }
            }
        }
        if (!matched) {
            error = "Orphan APSDS scheduler task has no matching planning journal record; manual review required";
            return false;
        }
    }
    restored_=true;
    for (const auto& g : goals) {
        if (g.status == GoalStatus::Blocked || g.status == GoalStatus::Rejected) {
            for (const auto& step : g.proposal.steps) {
                if (step.completed) continue;
                const auto prior = scheduler_.find(task_id(g.proposal.id, step.id));
                if (prior && (prior->state == TaskState::Pending ||
                              prior->state == TaskState::Paused)) {
                    if (!scheduler_.cancel(prior->id)) {
                        error = "Failed to cancel a queued task for a blocked APSDS goal";
                        restored_ = false;
                        return false;
                    }
                    const auto cancelled = scheduler_.find(prior->id);
                    if (!cancelled || cancelled->state != TaskState::Cancelled) {
                        error = "Blocked APSDS task cancellation was not durably confirmed";
                        restored_ = false;
                        return false;
                    }
                } else if (prior && (prior->state == TaskState::Running ||
                                     prior->state == TaskState::CancelRequested)) {
                    error = "Blocked APSDS goal still has an active handler; manual review required";
                    restored_ = false;
                    return false;
                }
            }
        }
        for(const auto& s:g.proposal.steps) if(s.completed){
            const auto prior=scheduler_.find(task_id(g.proposal.id,s.id));
            if(prior&&(prior->state==TaskState::Pending||prior->state==TaskState::Running)&&
               !scheduler_.reconcile_completed(prior->id)){
                error="Failed reconciling completed APSDS step with scheduler state";
                restored_=false;
                return false;
            }
            if(prior&&(prior->state==TaskState::Paused||prior->state==TaskState::Cancelled||
                       prior->state==TaskState::Failed||prior->state==TaskState::CancelRequested)){
                error="Conflicting scheduler terminal or paused state; manual review required";
                restored_=false;
                return false;
            }
        }
        if(!enqueue_next(g,error)){restored_=false;return false;}
    }
    scheduler_reconciliation_pending_ = false;
    error.clear();
    return true;
}
bool ApsdsRuntime::submit(Proposal p,std::string& error){
    if(!restored_){error="Call restore before accepting APSDS work";return false;}
    if(!planning_.submit(std::move(p),error)){
        if (persistence_failure(error)) restored_ = false;
        return false;
    }
    const auto all=planning_.goals();
    if (all.empty() || !enqueue_next(all.back(),error)) {
        restored_ = false;
        if (error.empty()) error = "APSDS goal persisted but scheduler enqueue failed; restore required";
        return false;
    }
    return true;
}
std::optional<ScheduledTask> ApsdsRuntime::dispatch(bool interactive){if(!restored_)return std::nullopt;return dispatcher_.take_next(interactive);}
bool ApsdsRuntime::complete(const std::string& id,std::string& error){
    if(!restored_){error="APSDS runtime has not been restored";return false;}
    const auto task=scheduler_.find(id);
    if (!task || !task->payload.starts_with("APSDS1")) {
        error = "Unknown APSDS task";
        return false;
    }
    if (task->state != TaskState::Running) {
        error = "APSDS task must be Running before completion can be recorded";
        return false;
    }
    std::size_t pos=6;std::string gid,sid;
    if(!read_field(task->payload,pos,gid)||!read_field(task->payload,pos,sid)||pos!=task->payload.size()){
        error="Malformed APSDS payload";
        restored_=false;
        return false;
    }
    if (id != task_id(gid, sid) || task->payload != payload(gid, sid)) {
        error = "APSDS task ID and payload do not identify the same goal step";
        restored_ = false;
        return false;
    }
    if(!planning_.mark_completed(gid,sid,error)){
        if (persistence_failure(error)) restored_ = false;
        return false;
    }
    if(!scheduler_.complete(id)){
        error="Planning completion saved; scheduler reconciliation required";
        scheduler_reconciliation_pending_=true;
        restored_=false;
        return false;
    }
    const auto all=planning_.goals();auto g=std::find_if(all.begin(),all.end(),[&](const Goal& x){return x.proposal.id==gid;});
    if (g == all.end()) {
        error = "Completed APSDS goal is missing from planning state";
        restored_ = false;
        return false;
    }
    if (!enqueue_next(*g,error)) {
        restored_ = false;
        return false;
    }
    return true;
}
bool ApsdsRuntime::retry(const std::string& id, const std::chrono::milliseconds delay,
                         std::string& error) {
    if (!restored_) {
        error = "APSDS runtime has not been restored";
        return false;
    }
    if (delay < std::chrono::milliseconds::zero()) {
        error = "APSDS retry delay cannot be negative";
        return false;
    }
    const auto task = scheduler_.find(id);
    std::string goal_id;
    std::string step_id;
    std::size_t offset = 6;
    if (!task || task->state != TaskState::Running ||
        !task->payload.starts_with("APSDS1") ||
        !read_field(task->payload, offset, goal_id) ||
        !read_field(task->payload, offset, step_id) ||
        offset != task->payload.size() || id != task_id(goal_id, step_id)) {
        error = "Only a canonical running APSDS task can be retried";
        return false;
    }
    if (!scheduler_.retry(id, delay)) {
        error = "Failed to durably requeue APSDS task";
        restored_ = false;
        return false;
    }
    error.clear();
    return true;
}

bool ApsdsRuntime::fail(const std::string& id, std::string& error) {
    if (!restored_) {
        error = "APSDS runtime has not been restored";
        return false;
    }
    const auto task = scheduler_.find(id);
    std::string goal_id;
    std::string step_id;
    std::size_t offset = 6;
    if (!task || task->state != TaskState::Running ||
        !task->payload.starts_with("APSDS1") ||
        !read_field(task->payload, offset, goal_id) ||
        !read_field(task->payload, offset, step_id) ||
        offset != task->payload.size() || id != task_id(goal_id, step_id)) {
        error = "Only a canonical running APSDS task can be failed";
        return false;
    }
    if (!scheduler_.fail(id)) {
        error = "Failed to durably mark APSDS task failed";
        restored_ = false;
        return false;
    }
    error.clear();
    return true;
}

bool ApsdsRuntime::block_goal(const std::string& goal_id, std::string& error) {
    if (!restored_) {
        error = "APSDS runtime has not been restored";
        return false;
    }

    const auto goals = planning_.goals();
    const auto goal = std::find_if(goals.begin(), goals.end(),
        [&](const Goal& item) { return item.proposal.id == goal_id; });
    if (goal == goals.end() || goal->status != GoalStatus::Active) {
        error = "Only an existing active APSDS goal can be blocked";
        return false;
    }

    // Never mark a goal blocked while its handler is still executing. The
    // caller must first let the active step settle or recover the runtime.
    for (const auto& step : goal->proposal.steps) {
        if (step.completed) continue;
        const auto task = scheduler_.find(task_id(goal_id, step.id));
        if (task && (task->state == TaskState::Running ||
                     task->state == TaskState::CancelRequested)) {
            error = "Cannot block an APSDS goal while one of its handlers is active";
            return false;
        }
    }

    if (!planning_.block(goal_id, error)) {
        if (persistence_failure(error)) restored_ = false;
        return false;
    }

    // The journal is authoritative. If cancellation persistence fails, remain
    // fail-closed; restore() will retry cancellation from the blocked journal.
    for (const auto& step : goal->proposal.steps) {
        if (step.completed) continue;
        const auto task = scheduler_.find(task_id(goal_id, step.id));
        if (task && (task->state == TaskState::Pending ||
                     task->state == TaskState::Paused)) {
            if (!scheduler_.cancel(task->id)) {
                error = "Goal was blocked in the journal, but queued task cancellation failed; restore required";
                restored_ = false;
                return false;
            }
        }
    }
    error.clear();
    return true;
}

bool ApsdsRuntime::authorize(const std::string& gid,const std::string& sid,std::string& error){
    if(!restored_){error="APSDS runtime has not been restored";return false;}
    if(!planning_.authorize(gid,sid,error)){
        if (persistence_failure(error)) restored_ = false;
        return false;
    }
    const auto all=planning_.goals();auto g=std::find_if(all.begin(),all.end(),[&](const Goal& x){return x.proposal.id==gid;});
    if (g == all.end()) {
        error = "Authorized APSDS goal is missing from planning state";
        restored_ = false;
        return false;
    }
    if (!enqueue_next(*g,error)) {
        restored_ = false;
        return false;
    }
    return true;
}
} // namespace automindai::apsds