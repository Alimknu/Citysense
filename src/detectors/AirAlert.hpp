#pragma once
#include <iostream>
#include "../core/Detector.hpp"
#include "../core/Window.hpp"

namespace detectors {

class AirAlert : public core::Detector {
    double pm25_thr_;
public:
    explicit AirAlert(double pm25_thr) : pm25_thr_(pm25_thr) {}

     void detect(const core::Window& w) override {
        if (w.records.empty()) {
            return;
        }

        double sum_pm25 = 0.0;
        int count_pm25 = 0;

        for (const auto& rec : w.records) {
            if (rec.pm25.has_value()) {
                sum_pm25 += *rec.pm25;
                ++count_pm25;
            }
        }

        if (count_pm25 == 0) {
            return;
        }

        const double avg_pm25 = sum_pm25 / static_cast<double>(count_pm25);

        if (avg_pm25 > pm25_thr_) {
            std::cout << "[detector][air] PM2.5 alert: rolling mean " << avg_pm25 << " exceeds threshold " << pm25_thr_ << "\n";
        }
    }
};

} // namespace detectors
