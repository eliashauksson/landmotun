#include "core/parallel.hpp"

#include <algorithm>
#include <condition_variable>
#include <exception>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <vector>

#ifdef __linux__
#include <sys/resource.h>
#include <unistd.h>
#endif

namespace lm {
namespace {

// One parallel_for in progress. Everything but the first three members is
// guarded by the pool's mutex.
struct Job {
    Job(const std::function<void(std::size_t, std::size_t)>& task, std::size_t items,
        std::size_t per_range)
        : body(task), count(items), grain(per_range) {}

    const std::function<void(std::size_t, std::size_t)>& body;
    const std::size_t count;
    const std::size_t grain;
    std::size_t next = 0;     // the begin of the next range to be taken
    std::size_t running = 0;  // ranges taken and not yet ended
    std::exception_ptr error;
    std::size_t error_begin = 0;  // of the range that threw error
};

class Pool {
public:
    Pool() { jobs_.reserve(256); }  // far more than calls inside calls make
    ~Pool() { stop(); }

    void resize(unsigned count) {
        stop();
        const std::lock_guard lock(mutex_);
        wanted_ = count > 0 ? count : machine_threads();
    }

    // Ends the threads, as they can't be given their priority back. The next work starts
    // new ones.
    void set_gives_way(bool gives_way) {
        stop();
        const std::lock_guard lock(mutex_);
        gives_way_ = gives_way;
    }

    void run(Job& job) {
        std::unique_lock lock(mutex_);
        start();
        jobs_.push_back(&job);
        work_.notify_all();
        while (job.next < job.count) {
            run_range(job, lock);
        }
        done_.wait(lock, [&job] { return job.running == 0; });
    }

private:
    static unsigned machine_threads() {
        return std::max(1u, std::thread::hardware_concurrency());
    }

    // Starts the workers not yet there. With the lock held. A thread that
    // cannot be made is done without: the caller runs every range itself.
    void start() {
        try {
            while (threads_.size() + 1 < wanted_) {
                threads_.emplace_back([this] { work(); });
            }
        } catch (const std::exception&) {
            wanted_ = static_cast<unsigned>(threads_.size() + 1);
        }
    }

    void stop() {
        {
            const std::lock_guard lock(mutex_);
            quit_ = true;
        }
        work_.notify_all();
        for (std::thread& thread : threads_) {
            thread.join();
        }
        const std::lock_guard lock(mutex_);
        threads_.clear();
        quit_ = false;
    }

    // Takes the job's next range and runs it. Called with the lock held, the
    // job in jobs_ and a range left; returns with the lock held. The job is
    // not touched after its last range has ended and the lock is released,
    // since its caller then returns.
    void run_range(Job& job, std::unique_lock<std::mutex>& lock) {
        const std::size_t begin = job.next;
        const std::size_t end = begin + std::min(job.grain, job.count - begin);
        job.next = end;
        ++job.running;
        if (end == job.count) {
            std::erase(jobs_, &job);
        }
        lock.unlock();
        std::exception_ptr error;
        try {
            job.body(begin, end);
        } catch (...) {
            error = std::current_exception();
        }
        lock.lock();
        if (error && (!job.error || begin < job.error_begin)) {
            job.error = std::move(error);
            job.error_begin = begin;
        }
        if (--job.running == 0 && job.next == job.count) {
            done_.notify_all();
        }
    }

    void work() {
        std::unique_lock lock(mutex_);
        if (gives_way_) {
            give_way();
        }
        while (!quit_) {
            if (jobs_.empty()) {
                work_.wait(lock);
            } else {
                // The newest job first: it may be what an older one waits for.
                run_range(*jobs_.back(), lock);
            }
        }
    }

    std::mutex mutex_;
    std::condition_variable work_;
    std::condition_variable done_;
    std::vector<Job*> jobs_;  // those with ranges left
    std::vector<std::thread> threads_;
    unsigned wanted_ = machine_threads();
    bool gives_way_ = false;
    bool quit_ = false;
};

Pool& pool() {
    static Pool the_pool;
    return the_pool;
}

}  // namespace

void detail::run_ranges(std::size_t count, std::size_t grain,
                        const std::function<void(std::size_t, std::size_t)>& body) {
    if (grain == 0) {
        throw std::invalid_argument("parallel_for: the grain must be above 0");
    }
    if (count == 0) {
        return;
    }
    Job job{body, count, grain};
    pool().run(job);
    if (job.error) {
        std::rethrow_exception(job.error);
    }
}

void parallel_invoke(const std::function<void()>& first, const std::function<void()>& second) {
    parallel_for(2, 1, [&](std::size_t begin, std::size_t) {
        if (begin == 0) {
            first();
        } else {
            second();
        }
    });
}

void set_thread_count(unsigned count) { pool().resize(count); }

void give_way() {
#ifdef __linux__
    // Linux has a priority for each thread. Lowering one is always allowed; one that is lower
    // still, as the program was started so, stays.
    const auto thread = static_cast<id_t>(gettid());
    if (getpriority(PRIO_PROCESS, thread) < giving_way_nice) {
        setpriority(PRIO_PROCESS, thread, giving_way_nice);
    }
#endif
}

void set_pool_gives_way(bool gives_way) { pool().set_gives_way(gives_way); }

}  // namespace lm
