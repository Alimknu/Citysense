#pragma once
#include <iostream>
#include <chrono>
#include "../core/Detector.hpp"
#include "../core/Window.hpp"

namespace detectors {

class NoiseSpike : public core::Detector {
    double db_thr_;
    int count_thr_;
    int window_min_;
public:
    NoiseSpike(double db_thr, int count_thr, int window_min)
      : db_thr_(db_thr), count_thr_(count_thr), window_min_(window_min) {}

    void detect(const core::Window& w) override {
        if (w.records.empty() || count_thr_ <= 0) {
            return;
        }

        using namespace std::chrono;

        //find latest timestamp
        auto max_ts = w.records.front().ts;
        for (const auto& rec : w.records) {
            if (rec.ts > max_ts) {
                max_ts = rec.ts;
            }
        }

        //if window_min_ <= 0, consider whole window
        bool use_time_window = window_min_ > 0;
        system_clock::time_point cutoff{};
        if (use_time_window) {
            cutoff = max_ts - minutes(window_min_);
        }

        int loud_count = 0;

        for (const auto& rec : w.records) {
            if (!rec.db.has_value()) {
                continue;
            }

            if (use_time_window && rec.ts < cutoff) {
                continue;
            }

            if (*rec.db > db_thr_) {
                ++loud_count;
            }
        }

        if (loud_count >= count_thr_) {
            std::cout << "[detector][noise] spike: " << loud_count << " readings above " << db_thr_ << " dB in the last " << (use_time_window ? window_min_ : 0) << " minutes\n";
        }
    }
};

} // namespace detectors
