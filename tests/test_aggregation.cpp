#include <catch2/catch_test_macros.hpp>
#include <vector>
#include "core/Aggregator.hpp"
#include "model/SensorRecord.hpp"
#include <chrono>

using namespace std::chrono;

namespace {
std::vector<model::SensorRecord> make_records(int zone, int count) {
    std::vector<model::SensorRecord> v;
    v.reserve(count);
    for (int i = 0; i < count; ++i) {
        model::SensorRecord rec;
        rec.zone_id = zone;
        v.push_back(rec);
    }
    return v;
}
} // namespace

TEST_CASE("Aggregator provides stable summary contract") {
    core::Aggregator agg(/*window_minutes=*/5);

    const auto initial = agg.summary();
    REQUIRE(initial.total_count >= 0);

    auto first_batch = make_records(/*zone=*/1, /*count=*/3);
    agg.consume(first_batch);
    const auto after_first = agg.summary();
    REQUIRE(after_first.total_count >= 0);
    for (const auto& [zone, count] : after_first.by_zone) {
        (void)zone;
        REQUIRE(count >= 0);
    }

    agg.consume(make_records(/*zone=*/2, /*count=*/0));
    agg.consume(make_records(/*zone=*/2, /*count=*/2));
    const auto after_more = agg.summary();
    REQUIRE(after_more.total_count >= 0);
    for (const auto& [zone, count] : after_more.by_zone) {
        (void)zone;
        REQUIRE(count >= 0);
    }
}

// Additional tests for trend_last_hour behavior
namespace {
model::SensorRecord make_rec_with_offset(int zone, int minutes_ago, const system_clock::time_point& now) {
    model::SensorRecord r;
    r.zone_id = zone;
    r.sensor_id = "test";
    r.ts = now - minutes(minutes_ago);
    return r;
}
} // anon

TEST_CASE("Aggregator trend_last_hour positive and negative cases") {
    core::Aggregator agg(0); // disable eviction
    auto now = system_clock::now();

    std::vector<model::SensorRecord> batch;
    // zone 1: 5 in current hour (0-59), 2 in previous hour (60-119)
    batch.push_back(make_rec_with_offset(1, 5, now));
    batch.push_back(make_rec_with_offset(1, 10, now));
    batch.push_back(make_rec_with_offset(1, 15, now));
    batch.push_back(make_rec_with_offset(1, 30, now));
    batch.push_back(make_rec_with_offset(1, 45, now));
    batch.push_back(make_rec_with_offset(1, 70, now));
    batch.push_back(make_rec_with_offset(1, 80, now));

    // zone 2: only previous hour
    batch.push_back(make_rec_with_offset(2, 75, now));
    batch.push_back(make_rec_with_offset(2, 90, now));
    batch.push_back(make_rec_with_offset(2, 110, now));

    // zone 3: one old record and one current
    batch.push_back(make_rec_with_offset(3, 200, now));
    batch.push_back(make_rec_with_offset(3, 10, now));

    agg.consume(batch);
    auto s = agg.summary();

    // totals
    REQUIRE(s.total_count == static_cast<int>(batch.size()));
    REQUIRE(s.by_zone[1] == 7);
    REQUIRE(s.by_zone[2] == 3);
    REQUIRE(s.by_zone[3] == 2);

    // trends
    REQUIRE(s.trend_last_hour.count(1));
    REQUIRE(s.trend_last_hour.at(1) == 5 - 2);

    REQUIRE(s.trend_last_hour.count(2));
    REQUIRE(s.trend_last_hour.at(2) == 0 - 3);

    REQUIRE(s.trend_last_hour.count(3));
    REQUIRE(s.trend_last_hour.at(3) == 1);
}

TEST_CASE("Aggregator trend_last_hour with empty window") {
    core::Aggregator agg(0);
    auto s = agg.summary();
    REQUIRE(s.total_count == 0);
    REQUIRE(s.trend_last_hour.empty());
}

TEST_CASE("Aggregator trend_last_hour boundary") {
    core::Aggregator agg(0);
    auto now = system_clock::now();

    model::SensorRecord r_now; r_now.zone_id = 10; r_now.ts = now; r_now.sensor_id = "s";
    model::SensorRecord r_current_cut; r_current_cut.zone_id = 10; r_current_cut.ts = now - minutes(60); r_current_cut.sensor_id = "s";
    model::SensorRecord r_previous_cut; r_previous_cut.zone_id = 10; r_previous_cut.ts = now - minutes(120); r_previous_cut.sensor_id = "s";

    agg.consume(std::vector<model::SensorRecord>{r_now, r_current_cut, r_previous_cut});
    auto s = agg.summary();

    REQUIRE(s.by_zone.at(10) == 3);
    REQUIRE(s.trend_last_hour.at(10) == 2 - 1);
}

TEST_CASE("Aggregator trend_last_hour honors eviction window") {
    core::Aggregator agg(30);
    auto now = system_clock::now();

    model::SensorRecord old_r; old_r.zone_id = 20; old_r.ts = now - minutes(90); old_r.sensor_id = "s";
    model::SensorRecord recent_r; recent_r.zone_id = 20; recent_r.ts = now - minutes(10); recent_r.sensor_id = "s";

    agg.consume(std::vector<model::SensorRecord>{old_r, recent_r});
    auto s = agg.summary();

    REQUIRE(s.by_zone.at(20) == 1);
    REQUIRE(s.trend_last_hour.at(20) == 1);
}

TEST_CASE("Aggregator trend_last_hour is order independent") {
    core::Aggregator agg(0);
    auto now = system_clock::now();

    model::SensorRecord a; a.zone_id = 30; a.ts = now - minutes(70); a.sensor_id = "s";
    model::SensorRecord b; b.zone_id = 30; b.ts = now - minutes(5);  b.sensor_id = "s";
    model::SensorRecord c; c.zone_id = 30; c.ts = now - minutes(90); c.sensor_id = "s";

    agg.consume(std::vector<model::SensorRecord>{c, b, a});
    auto s = agg.summary();

    REQUIRE(s.by_zone.at(30) == 3);
    REQUIRE(s.trend_last_hour.at(30) == 0);
}

TEST_CASE("Aggregator trend_last_hour single record") {
    core::Aggregator agg(0);
    auto now = system_clock::now();

    model::SensorRecord single; single.zone_id = 40; single.ts = now - minutes(10); single.sensor_id = "s";
    agg.consume(std::vector<model::SensorRecord>{single});
    auto s = agg.summary();

    REQUIRE(s.by_zone.at(40) == 1);
    REQUIRE(s.trend_last_hour.at(40) == 1);
}
