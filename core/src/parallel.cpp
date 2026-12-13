#include "parallel.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <vector>

namespace veldt {

namespace {

class Pool {
public:
    ~Pool() {
        {
            std::lock_guard<std::mutex> lk(mu_);
            stop_ = true;
            ++gen_;
        }
        wake_.notify_all();
        for (auto& t : workers_) t.join();
    }

    void run(int threads, size_t n, const std::function<void(size_t, size_t)>& range) {
        std::lock_guard<std::mutex> serial(run_mu_);  // one job at a time
        const int max_helpers = std::max(7, hardware_threads() - 1);
        const int helpers = std::clamp(threads - 1, 0, max_helpers);
        grow(helpers);
        const size_t parts = static_cast<size_t>(helpers) + 1;
        const size_t chunk = std::max<size_t>(1, n / (parts * 4));
        {
            std::lock_guard<std::mutex> lk(mu_);
            job_ = &range;
            n_ = n;
            chunk_ = chunk;
            helpers_ = helpers;
            next_.store(0, std::memory_order_relaxed);
            done_.store(0, std::memory_order_relaxed);
            gen_.fetch_add(1, std::memory_order_release);
        }
        // Always wait for helpers to finish before returning (even if range throws),
        // so they never read a destroyed range reference.
        struct WaitHelpers {
            Pool& pool;
            int helpers;
            ~WaitHelpers() {
                const auto until = std::chrono::steady_clock::now() + std::chrono::microseconds(200);
                while (pool.done_.load(std::memory_order_acquire) < helpers) {
                    if (std::chrono::steady_clock::now() > until) {
                        std::unique_lock<std::mutex> lk(pool.mu_);
                        pool.finished_.wait(lk, [&] { return pool.done_.load(std::memory_order_acquire) >= helpers; });
                        break;
                    }
                    std::this_thread::yield();
                }
            }
        } wait{*this, helpers};
        wake_.notify_all();
        work(range, n, chunk);
    }

private:
    void work(const std::function<void(size_t, size_t)>& range, size_t n, size_t chunk) {
        for (;;) {
            const size_t a = next_.fetch_add(chunk, std::memory_order_relaxed);
            if (a >= n) return;
            range(a, std::min(n, a + chunk));
        }
    }

    void grow(int helpers) {
        while (static_cast<int>(workers_.size()) < helpers) {
            const int index = static_cast<int>(workers_.size());
            uint64_t start_gen;
            {
                std::lock_guard<std::mutex> lk(mu_);
                start_gen = gen_.load(std::memory_order_relaxed);
            }
            workers_.emplace_back([this, index, start_gen] { loop(index, start_gen); });
        }
    }

    void loop(int index, uint64_t seen) {
        for (;;) {
            // Spin briefly (the next wave of a tick follows quickly), then sleep.
            const auto until = std::chrono::steady_clock::now() + std::chrono::microseconds(200);
            while (gen_.load(std::memory_order_acquire) == seen && std::chrono::steady_clock::now() < until)
                std::this_thread::yield();
            const std::function<void(size_t, size_t)>* job;
            size_t n, chunk;
            int helpers;
            {
                std::unique_lock<std::mutex> lk(mu_);
                wake_.wait(lk, [&] { return gen_.load(std::memory_order_relaxed) != seen; });
                seen = gen_.load(std::memory_order_relaxed);
                if (stop_) return;
                job = job_;
                n = n_;
                chunk = chunk_;
                helpers = helpers_;
            }
            if (index >= helpers) continue;  // not needed for this job
            work(*job, n, chunk);
            if (done_.fetch_add(1, std::memory_order_acq_rel) + 1 == helpers) {
                std::lock_guard<std::mutex> lk(mu_);
                finished_.notify_one();
            }
        }
    }

    std::mutex run_mu_, mu_;
    std::condition_variable wake_, finished_;
    std::vector<std::thread> workers_;
    std::atomic<uint64_t> gen_{0};
    std::atomic<size_t> next_{0};
    std::atomic<int> done_{0};
    const std::function<void(size_t, size_t)>* job_ = nullptr;
    size_t n_ = 0, chunk_ = 1;
    int helpers_ = 0;
    bool stop_ = false;
};

Pool& pool() {
    static Pool p;
    return p;
}

}  // namespace

void parallel_for_impl(int threads, size_t n, const std::function<void(size_t, size_t)>& range) {
    pool().run(threads, n, range);
}

int hardware_threads() { return std::max(1u, std::thread::hardware_concurrency()); }

}  // namespace veldt
