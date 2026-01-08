#pragma once
#include <string>
#include <vector>
#include <fstream>
#include <optional>
#include <stdexcept>
#include <sstream>
#include <unordered_map>
#include <iostream>
#include <cctype>
#include <algorithm>
#include "../model/SensorRecord.hpp"
#include "io/ParseUtils.hpp"
#include "../app/Config.hpp"

namespace io
{
    inline std::string readJSONFile(std::ifstream &in)
    {
        std::ostringstream oss;

        oss << in.rdbuf();

        return oss.str();
    }

    inline void skipWhiteSpace(const std::string &text, std::size_t &index)
    {
        while (index < text.size() && std::isspace(static_cast<unsigned char>(text[index])))
        {
            ++index;
        }
    }

    inline std::vector<std::string> extractObjects(const std::string &text)
    {
        std::vector<std::string> res;

        std::size_t i = 0;

        skipWhiteSpace(text, i);

        if (i >= text.size())
        {
            return res;
        }

        if (text[i] == '[')
        {
            ++i;

            while (i < text.size())
            {
                skipWhiteSpace(text, i);

                if (i < text.size() && text[i] == ']')
                {
                    break;
                }

                if (i >= text.size())
                {
                    break;
                }

                if (text[i] == '{')
                {
                    std::size_t start = i;

                    int x = 0;

                    while (i < text.size())
                    {
                        if (text[i] == '{')
                        {
                            ++x;
                        }

                        else if (text[i] == '}')
                        {
                            --x;

                            if (x == 0)
                            {
                                ++i;
                                break;
                            }
                        }

                        ++i;
                    }

                    res.push_back(text.substr(start, i - start));

                    skipWhiteSpace(text, i);

                    if (i < text.size() && text[i] == ',')
                    {
                        ++i;
                    }
                }

                else
                {
                    while (i < text.size() && text[i] != ',' && text[i] != ']')
                    {
                        ++i;
                    }

                    if (i < text.size() && text[i] == ',')
                    {
                        ++i;
                    }
                }
            }
        }

        else if (text[i] == '{')
        {
            std::size_t start = i;

            int x = 0;

            while (i < text.size())
            {
                if (text[i] == '{')
                {
                    ++x;
                }

                else if (text[i] == '}')
                {
                    --x;

                    if (x == 0)
                    {
                        ++i;
                        break;
                    }
                }

                ++i;
            }

            res.push_back(text.substr(start, i - start));
        }

        return res;
    }

    inline std::string parseJSONString(const std::string &str, std::size_t &i)
    {
        std::string res;

        if (i >= str.size() || str[i] != '"')
        {
            return res;
        }

        ++i;

        while (i < str.size())
        {
            char c = str[i++];

            if (c == '\\' && i < str.size())
            {
                char escape = str[i++];

                switch (escape)
                {
                case '"':
                    res.push_back('"');
                    break;
                case '\\':
                    res.push_back('\\');
                    break;
                case '/':
                    res.push_back('/');
                    break;
                case 'b':
                    res.push_back('\b');
                    break;
                case 'f':
                    res.push_back('\f');
                    break;
                case 'n':
                    res.push_back('\n');
                    break;
                case 'r':
                    res.push_back('\r');
                    break;
                case 't':
                    res.push_back('\t');
                    break;
                default:
                    res.push_back(escape);
                    break;
                }
            }

            else if (c == '"')
            {
                break;
            }

            else
            {
                res.push_back(c);
            }
        }

        return res;
    }

    inline std::unordered_map<std::string, std::string> parseObjectText(const std::string &object)
    {
        std::unordered_map<std::string, std::string> res;
        std::size_t i = 0;

        skipWhiteSpace(object, i);

        if (i >= object.size() || object[i] != '{')
        {
            return res;
        }

        ++i;

        while (i < object.size())
        {
            skipWhiteSpace(object, i);

            if (i >= object.size())
            {
                break;
            }

            if (object[i] == '}')
            {
                break;
            }

            if (object[i] != '"')
            {
                break;
            }

            std::string key = parseJSONString(object, i);
            skipWhiteSpace(object, i);

            if (i >= object.size() || object[i] != ':')
            {
                break;
            }

            ++i;

            skipWhiteSpace(object, i);

            if (i >= object.size())
            {
                break;
            }

            if (object[i] == '"')
            {
                std::string value = parseJSONString(object, i);
                res.emplace(key, value);
            }

            else if (std::isdigit(static_cast<unsigned char>(object[i])) || object[i] == '-')
            {
                std::size_t start = i;

                if (object[i] == '-')
                {
                    ++i;
                }

                while (i < object.size() && (std::isdigit(static_cast<unsigned char>(object[i]))))
                {
                    ++i;
                }

                if (i < object.size() && object[i] == '.')
                {
                    ++i;
                    while (i < object.size() && std::isdigit(static_cast<unsigned char>(object[i])))
                    {
                        ++i;
                    }
                }

                if (i < object.size() && (object[i] == 'e' || object[i] == 'E'))
                {
                    ++i;
                    if (i < object.size() && (object[i] == '+' || object[i] == '-'))
                    {
                        ++i;
                    }

                    while (i < object.size() && std::isdigit(static_cast<unsigned char>(object[i])))
                    {
                        ++i;
                    }
                }

                res.emplace(key, object.substr(start, i - start));
            }

            else if (object.compare(i, 4, "null") == 0)
            {
                res.emplace(key, std::string());
                i += 4;
            }

            else
            {
                std::size_t start = i;
                int x = 0;

                while (i < object.size())
                {
                    if (object[i] == '{' || object[i] == '[')
                    {
                        ++x;
                    }

                    else if (object[i] == '}' || object[i] == ']')
                    {
                        if (x == 0)
                        {
                            break;
                        }

                        --x;
                    }

                    else if (object[i] == ',')
                    {
                        if (x == 0)
                        {
                            break;
                        }
                    }

                    ++i;
                }

                res.emplace(key, object.substr(start, i - start));
            }

            skipWhiteSpace(object, i);

            if (i < object.size() && object[i] == ',')
            {
                ++i;
            }
        }

        return res;
    }

    class ReaderJSON
    {
    public:
        explicit ReaderJSON(std::vector<std::string> inputs)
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
                throw std::runtime_error("ReaderJSON: no input files could be opened");
            }

            const std::string parsedText = readJSONFile(in);
            std::vector<std::string> objects = extractObjects(parsedText);

            std::vector<model::SensorRecord> res;
            std::size_t skippedLines = 0;

            for (const auto &text : objects)
            {
                if (res.size() >= max_rows)
                {
                    break;
                }

                try
                {
                    auto p = parseObjectText(text);

                    model::SensorRecord rec;

                    auto get = [&](const char *key) -> std::string
                    {
                        auto it = p.find(key);
                        if (it == p.end())
                        {
                            return {};
                        }

                        return it->second;
                    };

                    std::string ts = get("timestamp");
                    if (ts.empty())
                    {
                        ++skippedLines;
                        continue;
                    }
                    rec.ts = io::parse::stot(ts);

                    rec.sensor_id = get("sensor_id");
                    if (rec.sensor_id.empty())
                    {
                        ++skippedLines;
                        continue;
                    }

                    std::string zone = get("zone_id");
                    if (zone.empty())
                    {
                        ++skippedLines;
                        continue;
                    }
                    rec.zone_id = std::stoi(zone);

                    auto setOptional = [&](const char *key, std::optional<double> &res)
                    {
                        std::string value = get(key);

                        if (value.empty())
                        {
                            return;
                        }

                        try
                        {
                            res = std::stod(value);
                        }

                        catch (...)
                        {
                        }
                    };

                    setOptional("speed", rec.speed);
                    setOptional("flow", rec.flow);
                    setOptional("pm25", rec.pm25);
                    setOptional("pm10", rec.pm10);
                    setOptional("db", rec.db);

                    res.push_back(std::move(rec));
                }

                catch (const std::exception &)
                {
                    ++skippedLines;
                }
            }

            if (skippedLines)
            {
                std::cerr << "ReaderJSON skipped " << skippedLines << " entries in " << opened_path << "\n";
            }

            return res;
        }

        static app::Config load_config(const std::string &path);

    private:
        std::vector<std::string> inputs_;
    };

    inline app::Config io::ReaderJSON::load_config(const std::string &path)
    {
        std::ifstream in(path);

        if (!in)
        {
            throw std::runtime_error("Could not open the config file: " + path);
        }

        const std::string parsedText = readJSONFile(in);

        std::vector<std::string> objects = extractObjects(parsedText);

        if (objects.empty())
        {
            throw std::runtime_error("Config file does not contain a JSON object");
        }

        auto p = parseObjectText(objects.front());

        app::Config cfg;

        auto findKey = [&](const std::string &key) -> std::optional<std::string>
        {
            auto it = p.find(key);

            if (it == p.end())
            {
                return std::nullopt;
            }

            return it->second;
        };

        auto parseStringArray = [&](const std::string &arr) -> std::vector<std::string>
        {
            std::vector<std::string> res;

            std::size_t position = parsedText.find('"' + arr + '"');

            if (position == std::string::npos)
            {
                return res;
            }

            position = parsedText.find('[', position);

            if (position == std::string::npos)
            {
                return res;
            }

            ++position;

            while (position < parsedText.size())
            {
                skipWhiteSpace(parsedText, position);

                if (position >= parsedText.size())
                {
                    break;
                }

                if (parsedText[position] == ']')
                {
                    break;
                }

                if (parsedText[position] == '"')
                {
                    std::string value = parseJSONString(parsedText, position);

                    res.push_back(value);

                    skipWhiteSpace(parsedText, position);

                    if (position < parsedText.size() && parsedText[position] == ',')
                    {
                        ++position;
                    }
                }

                else
                {
                    while (position < parsedText.size() && parsedText[position] != ',' && parsedText[position] != ']')
                    {
                        ++position;
                    }

                    if (position < parsedText.size() && parsedText[position] == ',')
                    {
                        ++position;
                    }
                }
            }

            return res;
        };

        auto inputs = parseStringArray("inputs");

        if (!inputs.empty())
        {
            cfg.inputs = inputs;
        }

        if (auto value = findKey("out_path"); value)
        {
            std::string str = *value;

            if (!str.empty() && str.front() == '"' && str.back() == '"')
            {
                str = str.substr(1, str.size() - 2);
            }

            cfg.out_path = str;
        }

        if (auto value = findKey("window_minutes"); value)
        {
            try
            {
                cfg.window_minutes = std::stoi(*value);
            }

            catch (...)
            {
            }
        }

        std::size_t detectorsPosition = parsedText.find("\"detectors\"");

        if (detectorsPosition != std::string::npos)
        {
            detectorsPosition = parsedText.find('{', detectorsPosition);

            if (detectorsPosition != std::string::npos)
            {
                std::size_t start = detectorsPosition;
                std::size_t i = start;
                int x = 0;

                while (i < parsedText.size())
                {
                    if (parsedText[i] == '{')
                    {
                        ++x;
                    }

                    else if (parsedText[i] == '}')
                    {
                        --x;

                        if (x == 0)
                        {
                            ++i;
                            break;
                        }
                    }

                    ++i;
                }

                std::string detectorsText = parsedText.substr(start, i - start);

                std::unordered_map<std::string, std::string> detectorsList = parseObjectText(detectorsText);

                auto getDetector = [&](const char *key) -> std::optional<std::string>
                {
                    auto it = detectorsList.find(key);

                    if (it == detectorsList.end())
                    {
                        return std::nullopt;
                    }

                    return it->second;
                };

                if (auto tst = getDetector("traffic_speed_threshold"); tst)
                {
                    try
                    {
                        cfg.traffic_speed_threshold = std::stod(*tst);
                    }

                    catch (...)
                    {
                    }
                }

                if (auto cm = getDetector("consec_minutes"); cm)
                {
                    try
                    {
                        cfg.consec_minutes = std::stoi(*cm);
                    }

                    catch (...)
                    {
                    }
                }

                if (auto pm = getDetector("pm25_threshold"); pm)
                {
                    try
                    {
                        cfg.pm25_threshold = std::stod(*pm);
                    }

                    catch (...)
                    {
                    }
                }

                if (auto db = getDetector("db_threshold"); db)
                {
                    try
                    {
                        cfg.db_threshold = std::stod(*db);
                    }

                    catch (...)
                    {
                    }
                }

                if (auto nct = getDetector("noise_count_threshold"); nct)
                {
                    try
                    {
                        cfg.noise_count_threshold = std::stoi(*nct);
                    }
                    catch (...)
                    {
                    }
                }

                if (auto nwm = getDetector("noise_window_minutes"); nwm)
                {
                    try
                    {
                        cfg.noise_window_minutes = std::stoi(*nwm);
                    }
                    catch (...)
                    {
                    }
                }
            }
        }

        if (cfg.window_minutes <= 0)
        {
            cfg.window_minutes = 5;
        }

        return cfg;
    }

} // namespace io