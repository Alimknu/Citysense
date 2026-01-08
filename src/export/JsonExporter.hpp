#pragma once
#include <fstream>
#include <string>
#include "../core/Aggregator.hpp"

namespace export_
{

    // Minimal JSON-like output without third-party libs.
    class JsonExporter
    {
        std::string path_;

    public:
        explicit JsonExporter(std::string path) : path_(std::move(path)) {}

        void emit(const core::Summary &s, bool readable = true)
        {
            std::ofstream out(path_, std::ios::trunc);
            if (!out.is_open())
            {
                throw std::runtime_error("JsonExporter: cannot open file " + path_);
            }

            if (readable)
            {
                out << "{\n  \"total_count\": " << s.total_count << ",\n";
                out << "  \"by_zone\": {\n";
                for (auto it = s.by_zone.begin(); it != s.by_zone.end(); ++it)
                {
                    out << "    \"" << it->first << "\": " << it->second;
                    if (std::next(it) != s.by_zone.end())
                        out << ",";
                    out << "\n";
                }
                out << "  }"; // close by_zone

                if (!s.trend_last_hour.empty())
                {
                    out << ",\n  \"trend_last_hour\": {\n";
                    for (auto it = s.trend_last_hour.begin(); it != s.trend_last_hour.end(); ++it)
                    {
                        out << "    \"" << it->first << "\": " << it->second;
                        if (std::next(it) != s.trend_last_hour.end())
                            out << ",";
                        out << "\n";
                    }
                    out << "  }"; // close trend_last_hour
                }

                out << "\n}\n"; // close top-level object
            }
            else
            {
                out << "{" << "\"total_count\":" << s.total_count << ",\"by_zone\":{";
                for (auto it = s.by_zone.begin(); it != s.by_zone.end(); ++it)
                {
                    out << "\"" << it->first << "\":" << it->second;
                    if (std::next(it) != s.by_zone.end())
                        out << ",";
                }
                out << "}"; // close by_zone

                if (!s.trend_last_hour.empty())
                {
                    out << ",\"trend_last_hour\":{";
                    for (auto it = s.trend_last_hour.begin(); it != s.trend_last_hour.end(); ++it)
                    {
                        out << "\"" << it->first << "\":" << it->second;
                        if (std::next(it) != s.trend_last_hour.end())
                            out << ",";
                    }
                    out << "}";
                }

                out << "}\n";
            }
        }
    };

} // namespace export_
