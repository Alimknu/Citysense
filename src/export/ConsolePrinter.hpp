#pragma once
#include <iostream>
#include <algorithm>
#include "../core/Aggregator.hpp"

namespace export_ {

struct ConsolePrinter {
    void emit(const core::Summary& s) {
        std::cout << "=== CitySense - Summary ===\n";
        std::cout << "[summary] total_count=" << s.total_count << "\n";

        std::vector<std::pair<int,int>> sorted_zones{
            s.by_zone.begin(), s.by_zone.end()
        };
        std::sort(sorted_zones.begin(), sorted_zones.end(),
            [](const auto& a, const auto& b){ return a.second > b.second; });

        std::cout << "[summary] top_hotspots:\n";
        for (const auto& [zone_id, count] : sorted_zones) {
            std::cout << "   - zone " << zone_id << ": " << count << "\n";
        }

        if (!s.trend_last_hour.empty()) {
            std::cout << "[summary] last_1h_trend:\n";
            for (const auto& [zone, trend] : s.trend_last_hour) {
                std::cout << "   - zone " << zone
                          << ": " << (trend > 0 ? "+" : "") << trend << "\n";
            }
        } else {
            std::cout << "[summary] last_1h_trend: (not available)\n";
        }
    }
};

} // namespace export_
