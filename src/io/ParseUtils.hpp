#pragma once
#include <string>
#include <string_view>
#include <vector>
#include <optional>
#include <chrono>
#include <cctype>
#include <stdexcept>
#include <ctime>

namespace io::parse
{
    inline std::string toLower(std::string s)
    {
        for (auto &ch : s)
            ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        return s;
    }

    inline void trim(std::string &s)
    {
        std::size_t b = 0, e = s.size();
        while (b < e && std::isspace(static_cast<unsigned char>(s[b])))
            ++b;
        while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1])))
            --e;
        if (b || e != s.size())
            s = s.substr(b, e - b);
    }

    inline std::vector<std::string> splitCSVLine(const std::string &line)
    {
        std::vector<std::string> out;
        std::string cur;
        out.reserve(8);
        for (char ch : line)
        {
            if (ch == ',')
            {
                trim(cur);
                out.push_back(cur);
                cur.clear();
            }
            else
            {
                cur.push_back(ch);
            }
        }

        trim(cur);
        out.push_back(cur);
        return out;
    }

    inline int sToInt(std::string_view v)
    {
        return std::stoi(std::string(v));
    }

    inline std::chrono::system_clock::time_point stot(std::string_view s)
    {
        if (s.size() != 20 || s[4] != '-' || s[7] != '-' || s[10] != 'T' || s[13] != ':' || s[16] != ':' || s[19] != 'Z')
        {
            throw std::runtime_error("Bad ISO-8601 UTC timestamp: " + std::string(s));
        }

        const int year = std::stoi(std::string(s.substr(0, 4)));
        const int month = sToInt(s.substr(5, 2));
        const int day = sToInt(s.substr(8, 2));
        const int hour = sToInt(s.substr(11, 2));
        const int minute = sToInt(s.substr(14, 2));
        const int second = sToInt(s.substr(17, 2));

        std::tm tm{};
        tm.tm_year = year - 1900; // TM works weird with years, they use years since 1900
        tm.tm_mon = month - 1;    // The months are tracked 0-11 instead of 1-12
        tm.tm_mday = day;
        tm.tm_hour = hour;
        tm.tm_min = minute;
        tm.tm_sec = second;

#if defined(_WIN32)
        time_t newTime = _mkgmtime(&tm);
#else
        time_t newTime = timegm(&tm);
#endif

        if (newTime == static_cast<time_t>(-1))
        {
            throw std::runtime_error("UTC conversion failed");
        }
        return std::chrono::system_clock::from_time_t(newTime);
    }
} // namespace io::parse
