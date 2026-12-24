#pragma once
#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace arm {

// The backend's background work: at most `most` threads, started when there is work for them, joined by stop().
class Workers {
public:
    explicit Workers(size_t most = 8) : most_(most) {}
    ~Workers() { stop(); }
    Workers(const Workers&) = delete;
    Workers& operator=(const Workers&) = delete;

    template <class F> void run(F&& f) {
        // std::function needs a copyable target; the shared_ptr lets a task own move-only things
        auto task = std::make_shared<std::decay_t<F>>(std::forward<F>(f));
        std::lock_guard<std::mutex> g(mx_);
        if (stopping_) return;
        queue_.push_back([task] { (*task)(); });
        if (idle_ < queue_.size() && threads_.size() < most_) threads_.emplace_back([this] { loop(); });
        wake_.notify_one();
    }

    // Drops what has not started and waits for what has.
    void stop() {
        std::deque<std::function<void()>> dropped;
        std::vector<std::thread> threads;
        {
            std::lock_guard<std::mutex> g(mx_);
            stopping_ = true;
            dropped.swap(queue_);
            threads.swap(threads_);
        }
        wake_.notify_all();
        for (auto& t : threads) t.join();
    }

private:
    void loop() {
        std::unique_lock<std::mutex> g(mx_);
        for (;;) {
            idle_++;
            wake_.wait(g, [this] { return stopping_ || !queue_.empty(); });
            idle_--;
            if (stopping_) return;
            auto task = std::move(queue_.front());
            queue_.pop_front();
            g.unlock();
            try {
                task();
            } catch (...) {
            }
            task = nullptr;  // what the task held is let go here, before the next wait
            g.lock();
        }
    }

    const size_t most_;
    std::mutex mx_;
    std::condition_variable wake_;
    std::deque<std::function<void()>> queue_;
    std::vector<std::thread> threads_;
    size_t idle_ = 0;
    bool stopping_ = false;
};

}  // namespace arm
