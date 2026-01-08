#include <iostream>
#include <future>
#include <thread>
#include <algorithm>
#include <vector>
#include <memory>
#include "app/Cli.hpp"
#include "app/Config.hpp"
#include "io/ReaderCSV.hpp"
#include "io/ReaderJSON.hpp"
#include "core/Aggregator.hpp"
#include "detectors/TrafficCongestion.hpp"
#include "detectors/AirAlert.hpp"
#include "detectors/NoiseSpike.hpp"
#include "export/ConsolePrinter.hpp"
#include "export/JsonExporter.hpp"
#include "util/Benchmark.hpp"

inline std::vector<std::string> load_lines_from_file(const std::string& path) {
    std::ifstream file(path);
    std::vector<std::string> lines;
    std::string line;

    while (std::getline(file, line)) {
        if (!line.empty())
            lines.push_back(line);
    }
    return lines;
}


inline void run_micro_benchmark() {
    // Load from CSV files instead of hardcoding
    std::vector<std::string> air_lines     = load_lines_from_file("data/air.csv");
    std::vector<std::string> noise_lines   = load_lines_from_file("data/noise.csv");
    std::vector<std::string> traffic_lines = load_lines_from_file("data/traffic.csv");

    // Combine all lines
    std::vector<std::string> all_lines;
    all_lines.reserve(air_lines.size() + noise_lines.size() + traffic_lines.size());
    all_lines.insert(all_lines.end(), air_lines.begin(), air_lines.end());
    all_lines.insert(all_lines.end(), noise_lines.begin(), noise_lines.end());
    all_lines.insert(all_lines.end(), traffic_lines.begin(), traffic_lines.end());

    core::Aggregator aggregator(5); // 5-min window
    std::vector<std::unique_ptr<core::Detector>> detectors;
    detectors.push_back(std::make_unique<detectors::AirAlert>(35));
    detectors.push_back(std::make_unique<detectors::NoiseSpike>(70, 2, 5));
    detectors.push_back(std::make_unique<detectors::TrafficCongestion>(30, 2));

    // Memory usage comparison
    std::vector<model::SensorRecord> recs_temp(all_lines.size());
    std::vector<model::SensorView>   views_temp(all_lines.size());
    std::cout << "[Memory] SensorRecord total size: " << recs_temp.size() * sizeof(model::SensorRecord) << " bytes\n";
    std::cout << "[Memory] SensorView   total size: " << views_temp.size() * sizeof(model::SensorView) << " bytes\n";

    size_t maxThreads = std::thread::hardware_concurrency();
    if (maxThreads == 0) maxThreads = 1;

    // Benchmark SensorRecord
    long long t_record = time_ms([&]() {
        std::vector<std::future<std::vector<model::SensorRecord>>> futures;
        size_t chunkSize = all_lines.size() / maxThreads + 1;

        for (size_t start = 0; start < all_lines.size(); start += chunkSize) {
            futures.emplace_back(std::async(std::launch::async,
                [start, chunkSize, &all_lines]() {
                    size_t end = std::min(all_lines.size(), start + chunkSize);
                    std::vector<model::SensorRecord> local;
                    local.reserve(end - start);
                    for (size_t i = start; i < end; ++i)
                        local.push_back(parse_record(all_lines[i]));
                    return local;
            }));
        }

        for (auto &fut : futures)
            aggregator.consume(fut.get());

        auto windowView = aggregator.current_window_view();
        for (auto &det : detectors)
            det->detect(windowView);
    });

    // Benchmark SensorView
    long long t_view = time_ms([&]() {
        std::vector<std::future<void>> futures;
        size_t chunkSize = all_lines.size() / maxThreads + 1;

        for (size_t start = 0; start < all_lines.size(); start += chunkSize) {
            futures.emplace_back(std::async(std::launch::async,
                [start, chunkSize, &all_lines, &aggregator]() {
                    size_t end = std::min(all_lines.size(), start + chunkSize);
                    std::vector<model::SensorView> local;
                    local.reserve(end - start);
                    for (size_t i = start; i < end; ++i)
                        local.push_back(parse_view(all_lines[i]));
                    aggregator.consume(local);
            }));
        }

        for (auto &f : futures) f.get();

        auto windowView = aggregator.current_window_view();
        for (auto &det : detectors)
            det->detect(windowView);
    });

    std::cout << "[Benchmark] SensorRecord (owning) pipeline: " << t_record << " ms\n";
    std::cout << "[Benchmark] SensorView   (non-owning) pipeline: " << t_view << " ms\n";
    std::cout << "[Benchmark] Speedup: "
              << (double)t_record / (double)t_view
              << "x faster using SensorView\n";
}

int main(int argc, char **argv)
{
    try
    {
        auto args = app::parse_cli(argc, argv);

        if (args.benchmark) {
            run_micro_benchmark();
            return 0;  // skip normal pipeline
        }

        // Try loading the config
        app::Config cfg = io::ReaderJSON::load_config(args.config_path);

        if (!args.inputs.empty())
        {
            cfg.inputs = args.inputs;
        }

        if (args.window_minutes >= 0)
        {
            cfg.window_minutes = args.window_minutes;
        }

        if (!args.out_path.empty())
        {
            cfg.out_path = args.out_path;
        }

        if (cfg.inputs.empty())
        {
            throw std::runtime_error("No inputs have been provided");
        }

        core::Aggregator aggregator(cfg.window_minutes);
        export_::ConsolePrinter console_printer;
        export_::JsonExporter json_exporter(cfg.out_path);

        std::vector<std::unique_ptr<core::Detector>> detectorsVec;
        detectorsVec.push_back(std::make_unique<detectors::TrafficCongestion>(cfg.traffic_speed_threshold, cfg.consec_minutes));
        detectorsVec.push_back(std::make_unique<detectors::AirAlert>(cfg.pm25_threshold));
        detectorsVec.push_back(std::make_unique<detectors::NoiseSpike>(cfg.db_threshold, cfg.noise_count_threshold, cfg.noise_window_minutes));

        std::vector<std::string> csvFiles, jsonFiles;

        // Split up the paths by their file extensions
        for (auto &p : cfg.inputs)
        {
            if (p.size() >= 4 && p.substr(p.size() - 4) == ".csv")
            {
                csvFiles.push_back(p);
            }

            else
            {
                jsonFiles.push_back(p);
            }
        }

        std::vector<std::string> allFiles;
        allFiles.insert(allFiles.end(), csvFiles.begin(), csvFiles.end());
        allFiles.insert(allFiles.end(), jsonFiles.begin(), jsonFiles.end());

        size_t h = std::thread::hardware_concurrency();
        size_t maxThreads = h == 0 ? 1u : h;

        for (size_t start = 0; start < allFiles.size(); start += maxThreads)
        {
            size_t end = std::min(allFiles.size(), start + maxThreads);

            std::vector<std::future<void>> todo;

            for (size_t i = start; i < end; ++i)
            {
                const std::string path = allFiles[i];

                todo.emplace_back(std::async(std::launch::async, [&aggregator, path]()
                                             {
                    try 
                    {
                        if (path.size() >= 4 && path.substr(path.size() - 4) == ".csv")
                        {
                            io::ReaderCSV reader({path});
                            auto batch = reader.next_batch();
                            aggregator.consume(batch);
                        }

                        else 
                        {
                            io::ReaderJSON reader({path});
                            auto batch = reader.next_batch();
                            aggregator.consume(batch);
                        }
                    }
                    catch (const std::exception &e)
                    {
                        std::cerr << "Parse failed for path: " << path << " due to reason: " << e.what() << "\n";
                    } }));
            }

            for (auto &x : todo)
            {
                x.get();
            }
        }

        auto windowView = aggregator.current_window_view();

        for (auto &det : detectorsVec)
        {
            det->detect(windowView);
        }

        auto summary = aggregator.summary();
        console_printer.emit(summary);
        json_exporter.emit(summary);

        return 0;
    }

    catch (const std::exception &e)
    {
        std::cerr << "Error: " << e.what() << "\n";

        return 1;
    }
}