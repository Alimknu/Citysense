#pragma once
#include "../model/SensorRecord.hpp"
#include "../model/SensorView.hpp"
#include "../core/Aggregator.hpp"
#include "../detectors/NoiseSpike.hpp"
#include <string>
#include <string_view>
#include <array>
#include <vector>
#include <optional>
#include <sstream>
#include <charconv>
#include <chrono>
#include <iostream>
#include <thread>
#include <future>
#include <memory>

// Utility: parse double with from_chars
inline std::optional<double> parse_double(std::string_view sv) {
    if (sv.empty()) return std::nullopt;
    double v{};
    auto res = std::from_chars(sv.data(), sv.data() + sv.size(), v);
    if (res.ec == std::errc{}) return v;
    return std::nullopt;
}


// CSV line generator for benchmarking
inline std::string generate_csv_line(int idx) {
    std::stringstream ss;
    ss << "2025-10-13T08:" << (idx % 60 < 10 ? "0" : "") << (idx % 60) << ":00Z";
    ss << ",N" << ((idx % 3) + 1);
    ss << "," << ((idx % 3) + 1);   // zone_id
    ss << "," << (60 + (idx % 40)); // db
    return ss.str();
}

// Fast split into fields (no allocations)
inline std::array<std::string_view,4> split_csv(std::string_view line) {
    std::array<std::string_view,4> out;
    size_t i = 0, start = 0, col = 0;
    while (i <= line.size() && col < 4) {
        if (i == line.size() || line[i] == ',') {
            out[col++] = std::string_view(line.data() + start, i - start);
            start = i + 1;
        }
        i++;
    }
    return out;
}

// Parse into SensorRecord (slow, owning)
inline model::SensorRecord parse_record(const std::string &line) {
    auto fields = split_csv(line);
    model::SensorRecord rec;
    rec.sensor_id = std::string(fields[1]);
    rec.zone_id = std::stoi(std::string(fields[2]));
    rec.db = parse_double(fields[3]);
    return rec;
}

// Parse into SensorView (fast, non-owning)
inline model::SensorView parse_view(std::string_view line) {
    auto fields = split_csv(line);
    model::SensorView view;
    view.sensor_id = fields[1];
    view.zone_id = std::stoi(std::string(fields[2]));
    view.db = parse_double(fields[3]);
    return view;
}

// Benchmark runner
template<typename Func>
inline long long time_ms(Func f) {
    auto start = std::chrono::steady_clock::now();
    f();
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - start).count();
}

// Measures time to parse CSV lines into SensorViews using multiple threads
inline long long benchmark_parallel_parse(const std::vector<std::string>& lines) {
    size_t maxThreads = std::thread::hardware_concurrency();
    if (maxThreads == 0) maxThreads = 1;

    return time_ms([&]() {
        std::vector<std::future<void>> tasks;
        size_t chunkSize = lines.size() / maxThreads + 1;

        for (size_t start = 0; start < lines.size(); start += chunkSize) {
            tasks.emplace_back(std::async(std::launch::async, [&lines, start, chunkSize]() {
                size_t end = std::min(lines.size(), start + chunkSize);
                for (size_t i = start; i < end; ++i) {
                    (void)parse_view(lines[i]); // discard result to avoid unused variable
                }
            }));
        }

        for (auto& f : tasks) f.get();
    });
}


// Feed them to aggregator, run detectors and get summary
inline long long benchmark_pipeline(const std::vector<std::string>& lines) {
    core::Aggregator aggregator(5);
    std::vector<std::unique_ptr<core::Detector>> detectors;
    detectors.push_back(std::make_unique<detectors::NoiseSpike>(60, 3, 5));

    return time_ms([&]() {
        std::vector<model::SensorRecord> recs;
        recs.reserve(lines.size());
        for (const auto &line : lines)
            recs.push_back(parse_record(line));

        aggregator.consume(recs);

        auto windowView = aggregator.current_window_view();
        for (auto &det : detectors)
            det->detect(windowView);

        auto summary = aggregator.summary();
    });
}

// Prints estimated memory for SensorRecords vs SensorViews
inline void memory_usage_comparison(size_t N) {
    std::vector<model::SensorRecord> recs(N);
    std::vector<model::SensorView> views(N);

    std::cout << "[Memory] SensorRecord total size: " 
              << recs.size() * sizeof(model::SensorRecord) << " bytes\n";
    std::cout << "[Memory] SensorView   total size: "
              << views.size() * sizeof(model::SensorView) << " bytes\n";
}