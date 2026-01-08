#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <catch2/catch_approx.hpp>
#include <fstream>
#include <string>
#include <vector>

#include "io/ParseUtils.hpp"
#include "io/ReaderCSV.hpp"
#include "io/ReaderJSON.hpp"

#include <type_traits>

namespace fs = std::filesystem;

static fs::path write_temp_file(const std::string &basename, const std::string &content)
{
    fs::path p = fs::path(basename);
    std::ofstream out(p, std::ios::binary);
    REQUIRE(out.good());
    out << content;
    out.close();
    return p;
}

TEST_CASE("ParseUtils basic helpers", "[parser]")
{
    using namespace io::parse;

    SECTION("splitCSVLine trims and splits")
    {
        auto v = splitCSVLine(" a, b ,c ");
        REQUIRE(v.size() == 3);
        REQUIRE(v[0] == "a");
        REQUIRE(v[1] == "b");
        REQUIRE(v[2] == "c");
    }

    SECTION("toLower normalizes case")
    {
        REQUIRE(toLower(std::string("Pm25")) == "pm25");
        REQUIRE(toLower(std::string("DB")) == "db");
    }

    SECTION("stot rejects invalid timestamps")
    {
        REQUIRE_THROWS_AS(stot("2025-10-13 08:00:00"), std::runtime_error);
        REQUIRE_THROWS_AS(stot("2025-10-13T08:00:00"), std::runtime_error);
        REQUIRE_THROWS_AS(stot("bad"), std::runtime_error);
    }

    SECTION("stot accepts epoch")
    {
        // Valid epoch
        auto t0 = stot("1970-01-01T00:00:00Z");
        REQUIRE(t0.time_since_epoch() == std::chrono::seconds(0));
    }

    SECTION("splitCSVLine handles empty fields and trailing comma")
    {
        auto v = splitCSVLine(",,x,,");
        REQUIRE(v.size() == 5);
        REQUIRE(v[0].empty());
        REQUIRE(v[1].empty());
        REQUIRE(v[2] == "x");
        REQUIRE(v[3].empty());
        REQUIRE(v[4].empty());
    }
}

TEST_CASE("ReaderCSV parses basic rows and skips malformed", "[parser]")
{
    // Header + 3 rows (one malformed missing timestamp)
    const std::string csv =
        "timestamp,sensor_id,zone_id,speed,flow,pm25,pm10,db\n"
        "2025-10-13T08:00:00Z,S1,1,32.5,100,12.1,25.0,65.2\n"
        ",S2,2,28.0,95,10.0,20.0,60.0\n"        // missing timestamp -> skip
        "2025-10-13T08:02:00Z,S3,1,,,15.0,,\n"; // optionals empty

    auto path = write_temp_file("parser_csv_temp.csv", csv);

    io::ReaderCSV r({path.string()});
    auto out = r.next_batch(10);

    REQUIRE(out.size() == 2);
    // First record
    REQUIRE(out[0].sensor_id == "S1");
    REQUIRE(out[0].zone_id == 1);
    REQUIRE(out[0].speed.has_value());
    REQUIRE(out[0].pm25.has_value());
    REQUIRE(out[0].db.has_value());
    // Second record (optionals mostly empty)
    REQUIRE(out[1].sensor_id == "S3");
    REQUIRE(out[1].zone_id == 1);
    REQUIRE_FALSE(out[1].speed.has_value());
    REQUIRE(out[1].pm25.has_value());

    fs::remove(path);
}

TEST_CASE("ReaderCSV header case-insensitivity and max_rows", "[parser]")
{
    const std::string csv =
        "TIMESTAMP,SENSOR_ID,ZONE_ID,PM25\n"
        "2025-10-13T08:00:00Z,S1,2,10\n"
        "2025-10-13T08:01:00Z,S2,2,12\n";

    auto p = write_temp_file("parser_csv_case_temp.csv", csv);
    io::ReaderCSV r({p.string()});
    auto out = r.next_batch(1);
    REQUIRE(out.size() == 1);
    REQUIRE(out[0].sensor_id == "S1");
    REQUIRE(out[0].zone_id == 2);
    REQUIRE(out[0].pm25.has_value());
    fs::remove(p);
}

TEST_CASE("ReaderCSV throws on missing required header and missing file", "[parser]")
{
    const std::string bad =
        "timestamp,sensor_id,pm25\n" // missing zone_id
        "2025-10-13T08:00:00Z,S1,11\n";
    auto p = write_temp_file("parser_csv_bad_header.csv", bad);
    io::ReaderCSV r1({p.string()});
    REQUIRE_THROWS(r1.next_batch());
    fs::remove(p);

    io::ReaderCSV r2({"does_not_exist.csv"});
    REQUIRE_THROWS(r2.next_batch());
}

TEST_CASE("ReaderCSV returns empty on header-only file and skips bad zone_id", "[parser]")
{
    // Header only -> empty result
    {
        const std::string csv = "timestamp,sensor_id,zone_id\n";
        auto p = write_temp_file("parser_csv_header_only.csv", csv);
        io::ReaderCSV r({p.string()});
        auto out = r.next_batch();
        REQUIRE(out.empty());
        fs::remove(p);
    }

    {
        const std::string csv =
            "timestamp,sensor_id,zone_id,pm25\n"
            "2025-10-13T08:00:00Z,S1,X,12\n"  // bad zone_id
            "2025-10-13T08:01:00Z,S2,5,10\n"; // valid
        auto p = write_temp_file("parser_csv_bad_zone.csv", csv);
        io::ReaderCSV r({p.string()});
        auto out = r.next_batch();
        REQUIRE(out.size() == 1);
        REQUIRE(out[0].sensor_id == "S2");
        REQUIRE(out[0].zone_id == 5);
        REQUIRE(out[0].pm25.has_value());
        fs::remove(p);
    }
}

TEST_CASE("ReaderJSON parses array and object forms", "[parser]")
{
    // Array with one valid and one invalid object
    const std::string jarray = R"JSON([
        {
            "timestamp": "2025-10-13T08:00:00Z",
            "sensor_id": "J1",
            "zone_id": 3,
            "pm25": 13.5,
            "db": "70.0"
        },
        {
            "timestamp": "2025-10-13T08:01:00Z",
            "zone_id": 3
        }
    ])JSON";

    auto p1 = write_temp_file("parser_json_array_temp.json", jarray);

    io::ReaderJSON jr1({p1.string()});
    auto v1 = jr1.next_batch();
    REQUIRE(v1.size() == 1);
    REQUIRE(v1[0].sensor_id == "J1");
    REQUIRE(v1[0].zone_id == 3);
    REQUIRE(v1[0].pm25.has_value());
    REQUIRE(v1[0].db.has_value());

    const std::string jobject = R"JSON({
        "timestamp": "2025-10-13T09:00:00Z",
        "sensor_id": "J2",
        "zone_id": 4,
        "flow": 88
    })JSON";

    auto p2 = write_temp_file("parser_json_obj_temp.json", jobject);
    io::ReaderJSON jr2({p2.string()});
    auto v2 = jr2.next_batch();
    REQUIRE(v2.size() == 1);
    REQUIRE(v2[0].sensor_id == "J2");
    REQUIRE(v2[0].zone_id == 4);
    REQUIRE(v2[0].flow.has_value());

    fs::remove(p1);
    fs::remove(p2);
}

TEST_CASE("ReaderJSON respects max_rows and handles non-object types", "[parser]")
{
    // max_rows limiting
    {
        const std::string j = R"JSON([
            {"timestamp":"2025-10-13T08:00:00Z","sensor_id":"A","zone_id":1},
            {"timestamp":"2025-10-13T08:01:00Z","sensor_id":"B","zone_id":1}
        ])JSON";
        auto p = write_temp_file("parser_json_maxrows.json", j);
        io::ReaderJSON r({p.string()});
        auto v = r.next_batch(1);
        REQUIRE(v.size() == 1);
        REQUIRE((v[0].sensor_id == "A"));
        fs::remove(p);
    }

    // Input that is neither array nor object -> returns empty
    {
        auto p = write_temp_file("parser_json_scalar.json", "null");
        io::ReaderJSON r({p.string()});
        auto v = r.next_batch();
        REQUIRE(v.empty());
        fs::remove(p);
    }
}

TEST_CASE("ReaderJSON errors on missing files and skips malformed entries", "[parser]")
{
    io::ReaderJSON r_none({"missing1.json", "missing2.json"});
    REQUIRE_THROWS(r_none.next_batch());

    const std::string j = R"JSON([
        {"timestamp":"2025-10-13T10:00:00Z","sensor_id":"A","zone_id":1,"flow":"50"},
        {"timestamp":"bad","sensor_id":"B","zone_id":1}
    ])JSON";
    auto p = write_temp_file("parser_json_skip_temp.json", j);
    io::ReaderJSON r_ok({p.string()});
    auto v = r_ok.next_batch();
    REQUIRE(v.size() == 1);
    REQUIRE(v[0].sensor_id == "A");
    REQUIRE(v[0].flow.has_value());
    fs::remove(p);
}

TEST_CASE("ReaderJSON::load_config basic fields", "[parser]")
{
    const std::string cfg = R"JSON({
        "inputs": ["data/air.csv", "data/noise.csv"],
        "out_path": "out.json",
        "window_minutes": 7,
        "detectors": {
            "traffic_speed_threshold": 18.0,
            "consec_minutes": 3,
            "pm25_threshold": 40.0,
            "db_threshold": 82.0,
            "noise_count_threshold": 2,
            "noise_window_minutes": 8
        }
    })JSON";

    auto pcfg = write_temp_file("parser_cfg_temp.json", cfg);
    auto c = io::ReaderJSON::load_config(pcfg.string());

    REQUIRE(c.inputs.size() == 2);
    REQUIRE(c.out_path == "out.json");
    REQUIRE(c.window_minutes == 7);
    REQUIRE(c.traffic_speed_threshold == Catch::Approx(18.0));
    REQUIRE(c.consec_minutes == 3);
    REQUIRE(c.pm25_threshold == Catch::Approx(40.0));
    REQUIRE(c.db_threshold == Catch::Approx(82.0));
    REQUIRE(c.noise_count_threshold == 2);
    REQUIRE(c.noise_window_minutes == 8);

    fs::remove(pcfg);
}

TEST_CASE("ReaderJSON::load_config defaults when fields missing", "[parser]")
{
    const std::string cfg = R"JSON({
        "inputs": ["a.csv"],
        "detectors": {}
    })JSON";
    auto p = write_temp_file("parser_cfg_defaults.json", cfg);
    auto c = io::ReaderJSON::load_config(p.string());
    REQUIRE(c.inputs.size() == 1);
    REQUIRE(c.window_minutes == 5);
    fs::remove(p);
}

TEST_CASE("ReaderJSON::load_config coerces invalid window to default", "[parser]")
{
    const std::string cfg = R"JSON({
        "inputs": ["a.csv"],
        "window_minutes": 0
    })JSON";
    auto p = write_temp_file("parser_cfg_bad_window.json", cfg);
    auto c = io::ReaderJSON::load_config(p.string());
    REQUIRE(c.window_minutes == 5);
    fs::remove(p);
}

TEST_CASE("Data files in data/ - readers handle malformed files", "[parser][data]")
{
    // Helper: locate data/<name> by searching from the current working directory
    auto locateDataFile = [&](const std::string &name) -> std::string {
        fs::path p = fs::current_path();
        for (int i = 0; i < 6; ++i)
        {
            fs::path cand = p / "data" / name;
            if (fs::exists(cand)) return cand.string();
            if (p == p.parent_path()) break;
            p = p.parent_path();
        }
        throw std::runtime_error("Could not locate data/" + name);
    };

    // CSV file under data/ contains one valid row, one truncated line and one bad zone_id
    {
        std::string csvPath = locateDataFile("test_malformed.csv");
        io::ReaderCSV csvReader({csvPath});
        auto out = csvReader.next_batch();
        REQUIRE(out.size() >= 1);
        REQUIRE(out[0].sensor_id == "S1");
    }

    // JSON file under data/ has a valid object and a truncated object
    {
        std::string jsonPath = locateDataFile("test_malformed.json");
        io::ReaderJSON jsonReader({jsonPath});
        auto out = jsonReader.next_batch();
        REQUIRE(out.size() >= 1);
        REQUIRE(out[0].sensor_id == "A1");
    }

    // Completely invalid JSON should not crash the reader (may return empty)
    {
        std::string badJsonPath = locateDataFile("test_invalid.json");
        io::ReaderJSON badJsonReader({badJsonPath});
        auto out = badJsonReader.next_batch();
        (void)out;
    }
}
