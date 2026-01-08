#pragma once
#include <string>
#include <vector>
#include <stdexcept>
#include <string_view>

namespace app {

struct CliArgs {
    std::string config_path{"data/config.json"};
    std::string out_path;

    std::vector<std::string> inputs;
    std::vector<int> zones;

    int window_minutes{-1};

    bool benchmark{false};
};

inline CliArgs parse_cli(int argc, char** argv) {
    CliArgs a;
    if (argc > 1) a.config_path = argv[1];

    // Parse argv to find flags
    for (int i = 1; i < argc; ++i)
    {
        std::string_view sv = argv[i];

        auto requiredArgs = [&](std::string_view flag)
        {
            if (i + 1 >= argc)
            {
                throw std::runtime_error(std::string(flag) + " no argument provided");

            }
        
            // Pass the parser along
            return std::string(argv[++i]);
        };

        if (sv == "--config")
        {
            a.config_path = requiredArgs("--config");
        }

        else if (sv == "--inputs")
        {
            a.inputs.push_back(requiredArgs("--inputs"));
        }
        
        else if (sv == "--zones")
        {
            std::string s = requiredArgs("--zones");

            size_t pos = 0;

            while (pos < s.size())
            {
                auto comma = s.find(',', pos);
                auto partialInput = s.substr(pos, comma == std::string::npos ? std::string::npos : comma - pos);

                if (!partialInput.empty())
                {
                    a.zones.push_back(std::stoi(partialInput));
                }

                if (comma == std::string::npos)
                {
                    break;
                }

                pos = comma + 1;
            }
        }

        else if (sv == "--window")
        {
            a.window_minutes = std::stoi(requiredArgs("--window"));
        }

        else if (sv == "--out")
        {
            a.out_path = requiredArgs("--out");
        }

        else if (sv == "--benchmark") 
        {
            a.benchmark = true;
        }


        // No args passed
        else 
        {
            a.config_path = std::string(sv);
        }

    }
    return a;
}

} // namespace app
