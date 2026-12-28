/*
 * Argentroom for Android — native engine: deterministic parallel-for (worker
 * count resolution). GPLv3. Film modeling powered by spektrafilm (GPLv3).
 */
#include "kernels/parallel.h"
#include "kernels/cpu_topology_metrics.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <condition_variable>
#include <limits>
#include <mutex>
#include <thread>
#include <vector>
#if defined(__linux__)
#include <pthread.h>
#endif

#if defined(__linux__)
#include <cerrno>
#include <sched.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

namespace spk {

namespace {

thread_local ParallelCancellationScope* g_cancellation_scope = nullptr;

// Env flag helper: 1/on/true/yes enable, anything else (including unset) disable.
bool env_enabled(const char* name) {
    const char* v = std::getenv(name);
    if (!v || !*v) return false;
    return std::strcmp(v, "1") == 0 || std::strcmp(v, "on") == 0 ||
           std::strcmp(v, "true") == 0 || std::strcmp(v, "yes") == 0;
}

// Programmatic big-core override (parallel_set_big_cores). -1 defers to the env
// var, which is the default and keeps every existing host/CI invocation exactly
// as it was. Relaxed ordering is enough: a stale read costs at most one render
// on the previous policy, and the policy never affects the arithmetic.
std::atomic<int> g_big_cores_mode{-1};

// Bumped on every policy change. A thread whose pin latch predates the current
// value re-applies the mask, which is what makes turning the setting OFF at
// runtime actually unpin an already-pinned worker.
std::atomic<unsigned> g_big_cores_generation{0};

// Current policy: the programmatic override when set, else the env var.
bool big_cores_enabled() {
    const int mode = g_big_cores_mode.load(std::memory_order_relaxed);
    if (mode >= 0) return mode != 0;
    return env_enabled("SPK_BIG_CORES");
}

#if defined(__linux__)
// Read one unsigned from a sysfs file; 0 when the file is absent or unreadable
// (a kernel without cpufreq, or a core that is offline right now).
unsigned read_uint_file(const char* path) {
    std::FILE* f = std::fopen(path, "r");
    if (!f) return 0;
    unsigned long v = 0;
    const int got = std::fscanf(f, "%lu", &v);
    std::fclose(f);
    return got==1&&v<=std::numeric_limits<unsigned>::max()?static_cast<unsigned>(v):0u;
}
#endif

// Default big-core classification ratio when SPK_BIG_CORE_RATIO is unset.
// 0.72 keeps Qualcomm Snapdragon 8 Elite (including overclocked 4.47-4.61 GHz
// Prime + 3.53-3.63 GHz Oryon Performance clusters, ~0.79x fmax) intact while
// still excluding efficiency clusters (Cortex-A510/A520 ~0.58-0.69x fmax) on
// Snapdragon 8 Gen 2/3/8s Gen 3 and MediaTek Dimensity 8300/9200/9300/9400+.
constexpr double kDefaultBigCoreRatio = 0.72;

#if defined(__linux__)
// Read complete tables separately and preserve sparse online CPU IDs.
static cpu::Metrics read_cluster_metrics(){
    cpu::Metrics m;
    bool read_online=false;
    if(auto* f=std::fopen("/sys/devices/system/cpu/online","r")){
        char list[8192]{};
        if(std::fgets(list,sizeof(list),f)){
            read_online=true;
            // Linux presents a single newline-terminated CPU list. A
            // readable malformed/truncated list is not evidence of CPU IDs.
            if(std::feof(f)||(std::strchr(list,'\n')&&std::fgetc(f)==EOF))
                m.ids=cpu::parse_online_ids(list,CPU_SETSIZE);
        }
        std::fclose(f);
    }
    if(read_online&&m.ids.empty())return m;
    if(m.ids.empty()){
        const unsigned n=std::thread::hardware_concurrency();
        if(n==0||n>CPU_SETSIZE)return m;
        for(unsigned i=0;i<n;++i)m.ids.push_back(static_cast<int>(i));
    }
    char path[128];
    for(int id:m.ids){
        std::snprintf(path,sizeof(path),"/sys/devices/system/cpu/cpu%d/cpufreq/cpuinfo_max_freq",id);
        m.freq.push_back(read_uint_file(path));
        std::snprintf(path,sizeof(path),"/sys/devices/system/cpu/cpu%d/cpu_capacity",id);
        m.capacity.push_back(read_uint_file(path));
    }
    return m;
}
#endif

// Classify by complete EAS cpu_capacity, otherwise complete max-frequency data and build the "big" mask. Computed once: the
// topology cannot change under us, and this is sysfs I/O we must not do per
// render. Returns the number of big cores; fills `mask` when non-null.
int detect_big_cores(
#if defined(__linux__)
    cpu_set_t* mask
#else
    void* mask
#endif
) {
#if defined(__linux__)
    // The ratio is a knob so on-device runs can sweep it; 1.0 keeps only the
    // prime core.
    double ratio = kDefaultBigCoreRatio;
    if (const char* rv = std::getenv("SPK_BIG_CORE_RATIO")) {
        const double r = std::atof(rv);
        if (r > 0.0 && r <= 1.0) ratio = r;
    }
    const auto metrics=read_cluster_metrics();
    if(metrics.ids.size()<=1)return 0;
    bool eas=false;
    const auto selected=cpu::big_ids(metrics,ratio,eas);
    if(mask){CPU_ZERO(mask);for(int id:selected)CPU_SET(id,mask);}
    // Pinning to every online core buys nothing.
    return selected.size()==metrics.ids.size()?0:static_cast<int>(selected.size());
#else
    (void)mask;
    return 0;
#endif
}

}  // namespace

ParallelCancellationScope::ParallelCancellationScope(
        ParallelCancelCheck check, void* context) noexcept
    : check_(check), context_(context), previous_(g_cancellation_scope) {
    g_cancellation_scope = this;
}

ParallelCancellationScope::~ParallelCancellationScope() {
    g_cancellation_scope = previous_;
}

bool parallel_cancellation_active() noexcept {
    return g_cancellation_scope != nullptr &&
           g_cancellation_scope->check_ != nullptr;
}

bool parallel_cancellation_latched() noexcept {
    return g_cancellation_scope != nullptr &&
           g_cancellation_scope->cancelled_;
}

bool parallel_cancellation_requested() noexcept {
    ParallelCancellationScope* scope = g_cancellation_scope;
    if (!scope || !scope->check_) return false;
    if (!scope->cancelled_) {
        scope->cancelled_ = scope->check_(scope->context_) != 0;
    }
    return scope->cancelled_;
}

bool parallel_cancellation_poll(ParallelCancelCheck check,
                                void* context) noexcept {
    if (!check) return false;
    ParallelCancellationScope* scope = g_cancellation_scope;
    if (scope && scope->check_ == check && scope->context_ == context) {
        return parallel_cancellation_requested();
    }
    return check(context) != 0;
}

int parallel_big_core_count() {
    // The sysfs probe is cached because the topology cannot change under us; the
    // POLICY is read live so a runtime toggle takes effect without a restart.
    // (Previously the probe was folded into the policy in one `static const`,
    // which pinned the answer to whatever the env said on the very first call.)
    if (!big_cores_enabled()) return 0;
    static const int n = detect_big_cores(nullptr);
    return n;
}

CpuTopology parallel_cpu_topology() {
    CpuTopology t;
    const unsigned hw = std::thread::hardware_concurrency();
    t.cores = static_cast<int>(hw);
#if defined(__linux__)
    const auto metrics=read_cluster_metrics();
    if(!metrics.ids.empty())t.cores=static_cast<int>(metrics.ids.size());
    bool eas=false;
    t.big_cores=static_cast<int>(cpu::big_ids(metrics,kDefaultBigCoreRatio,eas).size());
    t.capacity_method=metrics.classification(eas)?(eas?2:1):0;
    if(cpu::complete(metrics.freq,metrics.ids.size())){
        t.max_khz=*std::max_element(metrics.freq.begin(),metrics.freq.end());
        for(unsigned f:metrics.freq)t.sum_max_khz+=f;
    }
    cpu_set_t allowed{};
    if(sched_getaffinity(0,sizeof(allowed),&allowed)==0)t.allowed_cores=CPU_COUNT(&allowed);
#endif
    return t;
}

void parallel_set_big_cores(int mode) {
    const int m = mode < 0 ? -1 : (mode != 0 ? 1 : 0);
    const int prev = g_big_cores_mode.exchange(m, std::memory_order_relaxed);
    // Only a real change costs a re-pin; a settings screen that rewrites the same
    // value on every recomposition must not force a syscall per render.
    if (prev != m) g_big_cores_generation.fetch_add(1u, std::memory_order_relaxed);
}

namespace {
// One owner's export policy cannot affect a concurrent preview or probe.
thread_local int g_worker_nice=0;
}  // namespace

void parallel_set_worker_nice(int nice) {
    g_worker_nice=std::clamp(nice,0,19);
}
int parallel_worker_nice() noexcept {return g_worker_nice;}

ParallelWorkerNiceScope::ParallelWorkerNiceScope(int nice) noexcept
    : previous_(parallel_worker_nice()){parallel_set_worker_nice(nice);}
ParallelWorkerNiceScope::~ParallelWorkerNiceScope(){parallel_set_worker_nice(previous_);}

namespace {
#if defined(__linux__)
// Lowering Linux priority is generally permitted; restoring it may require
// a positive RLIMIT_NICE or CAP_SYS_NICE. Do not assume elevated privileges,
// retry a denied operation, or permanently demote an ordinary app worker.
// Linux's unprivileged minimum permitted nice is 20 - soft RLIMIT_NICE.
bool can_restore_worker_nice(int value) noexcept {
    struct rlimit limit{};
    if(getrlimit(RLIMIT_NICE,&limit)!=0)return false;
    if(limit.rlim_cur==RLIM_INFINITY)return true;
    const int floor=20-static_cast<int>(std::min<rlim_t>(limit.rlim_cur,40));
    return value>=floor;
}
bool suitable_pool_birth_priority() noexcept {
    errno=0;
    const int current=getpriority(PRIO_PROCESS,0);
    if(errno!=0)return false;
    // A persistent pool born on an already-demoted thread inherits its
    // priority. Instead of guessing it can be raised, let this owner's
    // disposable fork/join workers finish; a later normal owner can start
    // the pool. No caller affinity or OS nice value is changed here.
    return current<=0;
}
// The only intentional app demotion is neutral 0 to background 10.
// A permissive RLIMIT alone is not proof that an Android policy will
// actually allow the return syscall. Probe the exact transition ONCE on
// a disposable thread, never on a persistent worker or the render owner.
bool verified_background_roundtrip(int from,int to) noexcept {
    if(from!=0||to!=10||!can_restore_worker_nice(from))return false;
    static const bool usable=[]() noexcept {
        bool result=false;
        try {
            std::thread probe([&](){
                errno=0;
                const int before=getpriority(PRIO_PROCESS,0);
                if(errno!=0||before!=0)return;
                if(setpriority(PRIO_PROCESS,0,10)!=0)return;
                if(setpriority(PRIO_PROCESS,0,0)!=0)return;
                errno=0;result=getpriority(PRIO_PROCESS,0)==0&&errno==0;
            });
            probe.join();
        }catch(...){return false;}
        return result;
    }();
    return usable;
}
#endif
// Applies this job owner's nice request (see parallel.h). The latch
// records the requested policy as well as the actual successful application.
// On a kernel that refuses to raise a niced thread back up (RLIMIT_NICE), one
// refusal per worker/policy transition is enough. Retrying on every chunk
// does not improve authority and adds thousands of unnecessary syscalls.
void apply_worker_nice(int want) {
#if defined(__linux__)
    static thread_local int applied = [] {
        errno = 0;
        const int inherited = getpriority(PRIO_PROCESS, 0);
        return errno == 0 ? inherited : 0;
    }();
    static thread_local int attempted = std::numeric_limits<int>::min();
    if (attempted == want) return;
    attempted = want;
    if (applied == want) return;
    // A higher numeric nice value is a demotion. Retain the current nice
    // unless the exact priority that would be lost can be recovered later.
    // Likewise do not attempt a known-unavailable promotion.
    if(!can_restore_worker_nice(std::min(applied,want)))return;
    if(want>applied&&!verified_background_roundtrip(applied,want))return;
    const pid_t tid = static_cast<pid_t>(syscall(SYS_gettid));
    if (setpriority(PRIO_PROCESS, static_cast<id_t>(tid), want) == 0) {
        applied = want;
        return;
    }
    static std::atomic<bool> warned{false};
    if (!warned.exchange(true, std::memory_order_relaxed)) {
        std::fprintf(stderr, "spektra: pool worker nice %d -> %d refused (errno %d)\n",
                     applied, want, errno);
    }
#endif
}
}  // namespace

void parallel_pin_to_big_cores() {
#if defined(__linux__)
    // One latch per thread, versioned by the policy generation: workers spawned
    // after this inherit the mask, so the pool is covered by the orchestrator's
    // single call, and a thread that somehow starts its own parallel_for pays one
    // syscall and no more. Storing the generation (rather than a bare bool) is
    // what lets a mid-session toggle re-apply: a thread pinned under generation N
    // re-evaluates once the counter moves to N+1.
    static thread_local unsigned applied = 0u;  // 0 = never applied
    const unsigned gen = g_big_cores_generation.load(std::memory_order_relaxed) + 1u;
    if (applied == gen) return;
    applied = gen;

    // The mask this thread had before we first touched it, so that turning the
    // setting OFF restores the scheduler's own placement instead of leaving the
    // pool stuck on the big cluster. Captured lazily: workers are spawned fresh
    // per fork-join, so probing affinity on threads we are never going to pin
    // would put two syscalls on the DEFAULT (feature-off) path of every render.
    static thread_local cpu_set_t original;
    static thread_local bool restorable = false;  // captured AND since pinned

    if (!big_cores_enabled()) {
        if (restorable) {
            (void)sched_setaffinity(0, sizeof(original), &original);
            restorable = false;
        }
        return;
    }
    cpu_set_t mask;
    if(detect_big_cores(&mask)<=0)return;
    if(!restorable&&sched_getaffinity(0,sizeof(original),&original)!=0)return;
    // Developer-only pinning must not broaden the render owner's affinity,
    // nor install an affinity that cannot be restored.
    cpu_set_t permitted;
    CPU_AND(&permitted,&mask,&original);
    if(CPU_COUNT(&permitted)==0)return;
    if(sched_setaffinity(0,sizeof(permitted),&permitted)==0)restorable=true;
#endif
}


// ---------------------------------------------------------------------------
// Persistent worker pool (issue #182).
//
// One process-wide pool, created on first pooled dispatch and never destroyed
// (a leaked singleton: worker threads block in a condition-variable wait at
// process exit and there is no static-destruction-order hazard). A dispatch is
// a Job on the OWNER's stack: workers claim chunk indices from it under the pool
// mutex, run them unlocked, and account completion under the job's own mutex.
// The owner retires the job only after every claimed chunk has been accounted,
// and the accounting notify happens while the job mutex is held, so no worker
// can touch a Job after its owner has left pool_run.
//
// Chunk boundaries are decided by the caller (parallel.h); the pool only
// decides WHO runs a chunk, which cannot change a byte of a disjoint-write body.
// ---------------------------------------------------------------------------
namespace {

std::atomic<int> g_pool_mode{-1};              // 1 on, 0 off, -1 env
std::atomic<int> g_chunks_per_worker{0};       // 0 = env / default 1

thread_local bool t_pool_worker = false;

struct PoolJob {
    spk::detail::PoolTask task;
    int nchunks = 0;
    int worker_nice = 0; // immutable per owner's dispatch
    int max_concurrent = 1;  // task-level concurrency cap (pool mutex)
    int worker_budget = 0;   // immutable after admission, excludes a claiming owner
    int in_flight = 0;       // chunks currently executing across owner + workers (pool mutex)
    int next = 0;            // next unclaimed chunk (pool mutex)
    int finished = 0;        // chunks that ran or were skipped (job mutex)
    bool stop = false;       // early stop requested by the owner (pool mutex)
    std::mutex done_mutex;
    std::condition_variable done_cv;
};

class ParallelPool {
public:
    // Allocate only the small pool coordinator on first use. Individual
    // threads are created by a real dispatch, never by a diagnostic query.
    // Single-core or unsafe pool birth falls back to per-call dispatch.
    static ParallelPool* instance() {
        static std::atomic<ParallelPool*> pool{nullptr};
        static std::mutex creation;
        static bool attempted=false;
        if(auto* p=pool.load(std::memory_order_acquire))return p;
        std::lock_guard<std::mutex> lock(creation);
        if(attempted)return pool.load(std::memory_order_relaxed);
#if defined(__linux__)
        if(!suitable_pool_birth_priority())return nullptr;
#endif
        attempted=true;
        auto* p=create();
        pool.store(p,std::memory_order_release);
        return p;
    }

    int workers() const { return worker_count_.load(std::memory_order_acquire); }

    // Grow only to actual outstanding dispatch demand, including concurrent
    // independent owners, within the same old physical capacity. A demoted
    // owner or developer-pinned caller must never birth persistent workers
    // that inherit an unrestorable priority/affinity. If the existing pool
    // cannot supply this new owner's demand, use its normal short-lived
    // dispatcher instead. The workers' arithmetic/splits stay unchanged.
    bool submit(PoolJob* job, bool owner_claims, int& owner_chunk) {
        owner_chunk = -1;
        int wake = 0;
        int started = 0;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            job->worker_budget = std::min(capacity_, std::max(0, job->max_concurrent - (owner_claims ? 1 : 0)));
            int demand = job->worker_budget;
            for(const auto* active:jobs_)
                if (!active->stop)
                    demand = std::min(capacity_, demand + active->worker_budget);
            if(static_cast<int>(threads_.size())<demand){
                bool safe_birth=!big_cores_enabled();
#if defined(__linux__)
                safe_birth=safe_birth&&suitable_pool_birth_priority();
#endif
                if(safe_birth){
                    while(static_cast<int>(threads_.size())<demand){
                        const int index=static_cast<int>(threads_.size());
                        try{
                            threads_.emplace_back([this,index](){worker_main(index);});
                            worker_count_.store(static_cast<int>(threads_.size()),std::memory_order_release);
                        }catch(...){break;}
                    }
                }else if(static_cast<int>(threads_.size())<std::min(capacity_,job->worker_budget)){
                    return false;
                }
            }
            started=static_cast<int>(threads_.size());
            if(started==0)return false;
            jobs_.push_back(job);
            if (owner_claims && !job->stop && job->next < job->nchunks &&
                job->in_flight < job->max_concurrent) {
                owner_chunk = job->next++;
                ++job->in_flight;
            }
            const int rem_chunks = job->nchunks - job->next;
            const int rem_slots = job->max_concurrent - job->in_flight;
            wake = std::max(0, std::min(rem_chunks, rem_slots));
        }
        if (wake >= started) {
            cv_.notify_all();
        } else {
            for (int i = 0; i < wake; ++i) cv_.notify_one();
        }
        return true;
    }

    // Claim one chunk of `job` for the calling thread while staying within
    // `max_concurrent`; -1 when none is left or all concurrency slots are full.
    int claim(PoolJob* job) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (job->stop || job->next >= job->nchunks ||
            job->in_flight >= job->max_concurrent) {
            return -1;
        }
        ++job->in_flight;
        return job->next++;
    }

    void request_stop(PoolJob* job) {
        int skipped = 0;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (!job->stop) {
                job->stop = true;
                skipped = job->nchunks - job->next;  // never claimed, never will be
                job->next = job->nchunks;
            }
        }
        if (skipped > 0) {
            std::lock_guard<std::mutex> lock(job->done_mutex);
            job->finished += skipped;
            if (job->finished == job->nchunks) job->done_cv.notify_all();
        }
    }

    void retire(PoolJob* job) {
        std::lock_guard<std::mutex> lock(mutex_);
        for (size_t i = 0; i < jobs_.size(); ++i) {
            if (jobs_[i] == job) {
                jobs_.erase(jobs_.begin() + static_cast<std::ptrdiff_t>(i));
                break;
            }
        }
    }

    void run_chunk(PoolJob* job, int index, bool wake_on_release) {
        job->task.fn(job->task.ctx, index);
        bool notify_worker = false;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            --job->in_flight;
            notify_worker = (wake_on_release || jobs_.size() > 1) &&
                            !job->stop && job->next < job->nchunks &&
                            job->in_flight < job->max_concurrent;
        }
        if (notify_worker) cv_.notify_one();
        {
            std::lock_guard<std::mutex> lock(job->done_mutex);
            ++job->finished;
            // Notify under the lock: the owner cannot retire the job (and free
            // the cv) before this thread has released the mutex.
            if (job->finished == job->nchunks) job->done_cv.notify_all();
        }
    }

private:
    static ParallelPool* create() {
        const unsigned hw = std::thread::hardware_concurrency();
        int n = hw == 0 ? 0 : static_cast<int>(hw) - 1;
        if (n > 63) n = 63;
        if (n <= 0) return nullptr;
        return new ParallelPool(n);
    }

    void worker_main(int index) {
#if defined(__linux__)
        char name[16];
        std::snprintf(name, sizeof(name), "spk-pool-%d", index);
        pthread_setname_np(pthread_self(), name);
#endif
        (void)index;
        t_pool_worker = true;
        for (;;) {
            PoolJob* job = nullptr;
            int chunk = -1;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                cv_.wait(lock, [this, &job, &chunk]() {
                    for (PoolJob* j : jobs_) {
                        if (!j->stop && j->next < j->nchunks &&
                            j->in_flight < j->max_concurrent) {
                            job = j;
                            chunk = j->next++;
                            ++j->in_flight;
                            return true;
                        }
                    }
                    return false;
                });
            }
            // Pinning policy may have changed since this worker was created; the
            // per-thread latch makes this one predicted branch when it has not.
            spk::parallel_pin_to_big_cores();
            const ParallelWorkerNiceScope owner_priority(job->worker_nice);
            apply_worker_nice(job->worker_nice);
            run_chunk(job, chunk, /*wake_on_release=*/false);
        }
    }

    explicit ParallelPool(int capacity):capacity_(capacity){}
    const int capacity_;
    std::atomic<int> worker_count_{0};
    std::mutex mutex_;
    std::condition_variable cv_;
    std::vector<PoolJob*> jobs_;
    std::vector<std::thread> threads_;
};

}  // namespace

void parallel_set_pool(int mode) {
    g_pool_mode.store(mode < 0 ? -1 : (mode != 0 ? 1 : 0), std::memory_order_relaxed);
}

bool parallel_pool_enabled() {
    const int mode = g_pool_mode.load(std::memory_order_relaxed);
    if (mode >= 0) return mode != 0;
    // Default ON since the #182 release-device A/B (SM-S948W, 12 MP BASE exports,
    // interleaved with cool-downs): -4.6% simulate / -3.3% whole render with the
    // 4-chunks-per-worker split, identical digests. SPK_PARALLEL_POOL=0/off/false
    // restores the per-call fork-join.
    const char* v = std::getenv("SPK_PARALLEL_POOL");
    if (!v || !*v) return true;
    return env_enabled("SPK_PARALLEL_POOL");
}

int parallel_pool_workers() {
    if (!parallel_pool_enabled()) return 0;
    ParallelPool* pool = ParallelPool::instance();
    return pool ? pool->workers() : 0;
}

void parallel_set_chunks_per_worker(int n) {
    if (n < 0) n = 0;
    if (n > 64) n = 64;
    g_chunks_per_worker.store(n, std::memory_order_relaxed);
}

int parallel_chunks_per_worker() {
    const int set = g_chunks_per_worker.load(std::memory_order_relaxed);
    if (set > 0) return set;
    if (const char* env = std::getenv("SPK_PARALLEL_CHUNKS_PER_WORKER")) {
        const int n = std::atoi(env);
        if (n >= 1) return n > 64 ? 64 : n;
    }
    return kParallelDefaultChunksPerWorker;
}

namespace detail {

bool pool_worker_thread() noexcept { return t_pool_worker; }

bool pool_run(int nchunks, int max_concurrent, PoolTask task, bool owner_claims,
              bool (*poll)(void*), void* poll_ctx) {
    if (nchunks < 1 || !task.fn) return false;
    if (t_pool_worker || !parallel_pool_enabled()) return false;
    ParallelPool* pool = ParallelPool::instance();
    if (!pool) return false;

    PoolJob job;
    job.task = task;
    job.nchunks = nchunks;
    job.worker_nice = parallel_worker_nice();
    job.max_concurrent = std::max(1, std::min(max_concurrent, nchunks));
    int index = -1;
    if (!pool->submit(&job, owner_claims, index)) return false;

    bool stopped = false;
    if (owner_claims) {
        while (index >= 0) {
            pool->run_chunk(&job, index, /*wake_on_release=*/false);
            if (poll && !stopped && poll(poll_ctx)) {
                stopped = true;
                pool->request_stop(&job);
                break;
            }
            index = pool->claim(&job);
        }
    }
    // Wait for the workers' chunks. With a poll callback, keep sampling from the
    // owner thread (the only one allowed to touch a thread-affine cancellation
    // callback) instead of blocking on a stale signal.
    {
        std::unique_lock<std::mutex> lock(job.done_mutex);
        for (;;) {
            int remaining = job.nchunks - job.finished;
            if (remaining <= 0) break;
            if (poll) {
                job.done_cv.wait_for(lock, std::chrono::milliseconds(2));
                if (!stopped && poll(poll_ctx)) {
                    stopped = true;
                    lock.unlock();
                    pool->request_stop(&job);
                    lock.lock();
                }
            } else {
                job.done_cv.wait(lock);
            }
        }
    }
    pool->retire(&job);
    return true;
}

}  // namespace detail

int parallel_num_threads() {
    // Explicit override (tests, or a host that wants to pin the worker count).
    if (const char* env = std::getenv("SPK_NUM_THREADS")) {
        const int n = std::atoi(env);
        if (n >= 1) return n;
    }
    // With big-core pinning on, sizing the pool to hardware_concurrency() would
    // oversubscribe the mask — more workers than runnable cores, so chunks queue
    // behind each other and the join waits for two serial chunks instead of one.
    // Cap to the big-core count. Output is unchanged: the chunk split is a pure
    // function of (count, nthreads) and every worker count is byte-identical.
    const int nbig = parallel_big_core_count();
    const unsigned hw = std::thread::hardware_concurrency();
    int available = hw == 0 ? 1 : static_cast<int>(hw);
#if defined(__linux__)
    // hardware_concurrency is a topology count, not the set of CPUs that the
    // scheduler actually permits this render owner to use. Mobile cpusets can
    // change between interactive/export/background work. Query independently of
    // brand, and never pin a core or guess a frequency. Keep the physical pool
    // capacity unchanged so a later foreground render can regain concurrency.
    cpu_set_t affinity;
    if (sched_getaffinity(0, sizeof(affinity), &affinity) == 0) {
        const int allowed = CPU_COUNT(&affinity);
        if (allowed > 0) available = std::min(available, allowed);
    }
#endif
    int count = nbig > 0 ? std::min(nbig, available) : available;
#if defined(__ANDROID__)
    // The app marks export workers at background priority. Leave scheduling
    // room for input and the foreground app on large devices. Keep previews
    // and the explicitly configured host harness unchanged.
    if (parallel_worker_nice() > 0 && available >= 6)
        count = std::min(count, available - 2);
#endif
    return count;
}

int parallel_min_chunk() {
    // Test-only override. Unset (the shipping default) yields kParallelMinChunk, so
    // production behaviour — and therefore every golden — is unchanged.
    if (const char* env = std::getenv("SPK_PARALLEL_MIN_CHUNK")) {
        const int n = std::atoi(env);
        if (n >= 1) return n;
    }
    return kParallelMinChunk;
}

}  // namespace spk
