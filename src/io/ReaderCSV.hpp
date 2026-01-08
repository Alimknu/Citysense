#pragma once
#include <string>
#include <vector>
#include <iostream>
#include <fstream>
#include <chrono>
#include <string_view>
#include <stdexcept>
#include <cctype>
#include <ctime>
#include "../model/SensorRecord.hpp"
#include <unordered_map>
#include "io/ParseUtils.hpp"

namespace io
{
    class ReaderCSV
    {
    public:
        explicit ReaderCSV(std::vector<std::string> inputs)
            : inputs_(std::move(inputs)) {}

        std::vector<model::SensorRecord> next_batch(std::size_t max_rows = 1000)
        {
            std::ifstream in;
            std::string opened_path;

            for (const auto &p : inputs_)
            {
                in.open(p);

                if (in)
                {
                    opened_path = p;
                    break;
                }
            }

            if (!in)
            {
                throw std::runtime_error("ReaderCSV failed to open input file");
            }

            std::string header;

            if (!std::getline(in, header))
            {
                return {};
            }

            auto columns = io::parse::splitCSVLine(header);

            std::unordered_map<std::string, std::size_t> index;

            for (std::size_t i = 0; i < columns.size(); ++i)
            {
                index.emplace(io::parse::toLower(columns[i]), i);
            }

            auto contains = [&](const char *name)
            {
                return (index.find(name) != index.end());
            };

            if (!contains("timestamp") || !contains("sensor_id") || !contains("zone_id"))
            {
                throw std::runtime_error("ReaderCSV is missing one of the following columns: timestamp, sensor_id, or zone_id");
            }

            std::vector<model::SensorRecord> res;

            std::string line;
            std::size_t skippedLines = 0;

            while (res.size() < max_rows && std::getline(in, line))
            {
                if (line.empty())
                {
                    continue;
                }

                auto sections = io::parse::splitCSVLine(line);
                auto fetch = [&](const char *name) -> std::string
                {
                    auto iterator = index.find(name);
                    if (iterator == index.end() || iterator->second >= sections.size())
                    {
                        return {};
                    }

                    return sections[iterator->second];
                };

                try
                {
                    model::SensorRecord loopRes;

                    auto timestamp = fetch("timestamp");
                    if (timestamp.empty())
                    {
                        ++skippedLines;
                        continue;
                    }
                    loopRes.ts = io::parse::stot(timestamp);

                    loopRes.sensor_id = fetch("sensor_id");
                    if (loopRes.sensor_id.empty())
                    {
                        ++skippedLines;
                        continue;
                    }

                    auto zoneID = fetch("zone_id");
                    if (zoneID.empty())
                    {
                        ++skippedLines;
                        continue;
                    }
                    loopRes.zone_id = std::stoi(zoneID);

                    auto s = fetch("speed");
                    if (!s.empty())
                    {
                        loopRes.speed = std::stod(s);
                    }

                    auto f = fetch("flow");
                    if (!f.empty())
                    {
                        loopRes.flow = std::stod(f);
                    }

                    auto p25 = fetch("pm25");
                    if (!p25.empty())
                    {
                        loopRes.pm25 = std::stod(p25);
                    }

                    auto p10 = fetch("pm10");
                    if (!p10.empty())
                    {
                        loopRes.pm10 = std::stod(p10);
                    }

                    auto db = fetch("db");
                    if (!db.empty())
                    {
                        loopRes.db = std::stod(db);
                    }

                    res.push_back(std::move(loopRes));
                }

                catch (const std::exception &)
                {
                    ++skippedLines;
                }
            }

            if (skippedLines)
            {
                std::cerr << "ReaderCSV skipped " << skippedLines << " lines in " << opened_path << "\n";
            }

            return res;
        }

    private:
        std::vector<std::string> inputs_;
    };

} // namespace io
