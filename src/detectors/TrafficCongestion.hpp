#pragma once
#include <unordered_map>
#include <map>
#include <chrono>
#include <iostream>
#include "../core/Detector.hpp"
#include "../core/Window.hpp"
#include "../model/SensorRecord.hpp"

namespace detectors {

class TrafficCongestion : public core::Detector {
    double speed_thr_;
    int consec_min_;
public:
    TrafficCongestion(double speed_thr, int consec_min)
      : speed_thr_(speed_thr), consec_min_(consec_min) {}

    void detect(const core::Window& w) override {
        if (w.records.empty()) {
            return;
        }

        //find earliest timestamp to use as reference
        auto min_ts = w.records.front().ts;
        for (const auto& rec : w.records) {
            if (rec.ts < min_ts) {
                min_ts = rec.ts;
            }
        }

        using minute_index_t = int;
        using namespace std::chrono;

        //per zone, per minute bucket: sum of speeds and count
        std::unordered_map<int, std::map<minute_index_t, std::pair<double,int>>> buckets;

        for (const auto& rec : w.records) {
            if (!rec.speed.has_value()) {
                continue;
            }

            const auto dt = duration_cast<minutes>(rec.ts - min_ts).count();
            const minute_index_t m = static_cast<minute_index_t>(dt);

            auto& zone_map = buckets[rec.zone_id];
            auto& agg = zone_map[m];
            agg.first += *rec.speed;
            agg.second += 1;
        }

        //for each zone, find longest streak of consecutive minutes with avg speed below threshold
        for (auto& [zone, minute_map] : buckets) {
            int longest_streak = 0;
            int current_streak = 0;
            minute_index_t prev_min = 0;
            bool first = true;

            for (const auto& [minute_idx, sum_count] : minute_map) {
                const double avg_speed = sum_count.second > 0
                    ? sum_count.first / static_cast<double>(sum_count.second)
                    : 0.0;

                bool below = avg_speed < speed_thr_;

                if (below) {
                    if (first || minute_idx == prev_min + 1) {
                        ++current_streak;
                    } else {
                        current_streak = 1;
                    }
                } else {
                    current_streak = 0;
                }

                if (current_streak > longest_streak) {
                    longest_streak = current_streak;
                }

                prev_min = minute_idx;
                first = false;
            }

            if (longest_streak >= consec_min_ && longest_streak > 0) {
                std::cout << "[detector][traffic] zone " << zone << " congested for " << longest_streak << " consecutive minutes (avg speed < " << speed_thr_ << ")\n";
            }
        }
    }
};

} // namespace detectors
