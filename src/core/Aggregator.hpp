#pragma once
#include <unordered_map>
#include <mutex>
#include <algorithm>
#include <chrono>
#include "Window.hpp"

namespace core
{

    // Public summary contract used by tests.
    struct Summary
    {
        int total_count{0};
        std::unordered_map<int, int> by_zone; // zone_id -> count
        std::unordered_map<int, int> trend_last_hour;
    };

    class Aggregator
    {
    public:
        explicit Aggregator(int window_minutes)
            : window_minutes_(window_minutes) {}
        template <typename Range>
        void consume(const Range &r)
        {
            std::lock_guard<std::mutex> lock(mutex_);
            using std::begin;
            using std::end;
            using Elem = std::decay_t<decltype(*begin(r))>;

            if constexpr (std::is_same_v<Elem, model::SensorRecord>)
            {
                for (const auto &rec : r)
                {
                    window_.records.push_back(rec);
                }
                evict_old_unsafe();
            }
            else
            {
                dummy_count_ += static_cast<int>(std::distance(begin(r), end(r)));
            }
        }

        // Safer, gets a copy and locks to avoid a data race
        Window current_window_view() const
        {
            std::lock_guard<std::mutex> lock(mutex_);
            return window_;
        }
        Summary summary() const
        {
            std::lock_guard<std::mutex> lock(mutex_);
            Summary s;

            if (window_.records.empty())
            {
                s.total_count = dummy_count_;
                return s;
            }

            s.total_count = static_cast<int>(window_.records.size());
            for (const auto &rec : window_.records)
            {
                ++s.by_zone[rec.zone_id];
            }

            auto max = window_.records.front().ts;
            for (const auto &rec : window_.records)
            {
                if (rec.ts > max)
                {
                    max = rec.ts;
                }
            }

            const auto currentCut = max - std::chrono::minutes(60);
            const auto previousCut = currentCut - std::chrono::minutes(60);

            std::unordered_map<int, int> current;
            std::unordered_map<int, int> previous;

            for (const auto &rec : window_.records)
            {
                if (rec.ts >= currentCut)
                {
                    ++current[rec.zone_id];
                }

                else if (rec.ts >= previousCut)
                {
                    ++previous[rec.zone_id];
                }
            }

            for (const auto &[zone, count] : current)
            {
                s.trend_last_hour[zone] = count - previous[zone];
            }

            for (const auto &[zone, count] : previous)
            {
                if (s.trend_last_hour.find(zone) == s.trend_last_hour.end())
                {
                    s.trend_last_hour[zone] = 0 - count;
                }
            }

            return s;
        }

    private:
        void evict_old_unsafe()
        {
            if (window_minutes_ <= 0 || window_.records.empty())
            {
                return;
            }

            auto max_ts = window_.records.front().ts;
            for (const auto &rec : window_.records)
            {
                if (rec.ts > max_ts)
                {
                    max_ts = rec.ts;
                }
            }

            const auto cutoff = max_ts - std::chrono::minutes(window_minutes_);

            auto it = std::remove_if(window_.records.begin(), window_.records.end(), [&](const model::SensorRecord &r)
                                     { return r.ts < cutoff; });
            window_.records.erase(it, window_.records.end());
        }

        int window_minutes_{0};
        mutable std::mutex mutex_;

        Window window_;
        int dummy_count_{0};
    };

} // namespace core
