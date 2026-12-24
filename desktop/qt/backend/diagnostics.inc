// Debug mode only (see diagnostics() in core/applog.h): a watcher for the window thread being held up, and what the graphics card
// was doing at that moment. Part of class Backend (qt/backend.h): this file is included inside the class body, so it holds
// members, not a class of its own.

std::atomic<bool> hitch_stop_{false};
std::atomic<double> beat_{0};
std::thread hitch_thread_;
QTimer beat_timer_;

// a hitch of the window thread is logged with what the graphics card was doing (the Python app's watcher, without the thread
// dumps)
void start_hitch_watch() {
    beat_ = mono();
    beat_timer_.setInterval(20);
    connect(&beat_timer_, &QTimer::timeout, this, [this] { beat_ = mono(); });
    beat_timer_.start();
    hitch_thread_ = std::thread([this] {
        bool seen = false;
        double worst = 0, at = 0;
        while (!hitch_stop_) {
            std::this_thread::sleep_for(std::chrono::milliseconds(30));
            double gap = mono() - beat_;
            if (gap > 0.1) {
                worst = std::max(worst, gap);
                if (!seen) {
                    seen = true;
                    at = mono();
                }
            } else if (seen) {
                char b[160];
                std::snprintf(b, sizeof b,
                              "UI hitch: the window thread was held up for %.0f ms (noticed %.0f ms before it recovered)",
                              worst * 1000, (mono() - at) * 1000);
                log_line(b);
                log_gpu();
                seen = false;
                worst = 0;
            }
        }
    });
}
void log_gpu() {  // what the graphics card was doing just before a hitch; at most every 2 seconds
    double now = mono();
    if (now - gpu_said_ < 2) return;
    gpu_said_ = now;
    std::string t = gpu_.summary();
    if (!t.empty()) log_line("gpu at the hitch: " + t);
}
