// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include "../replay_fixture.h"

import std;
import nom.app;
import nom.core;
import nom.feed_handler;
import nom.market;
import nom.md;
import nom.sim_core;

namespace
{
    using namespace nom;
    using namespace std::chrono_literals;

    struct replay : assembly<replay, config_owner, instrument_store, observer, sim::file_feeder>
    {
        struct config : replay_settings
        {
            sim::file_feeder_config file_feeder;

            std::expected<void, std::string> validate() const
            {
                return file_feeder.validate();
            }
        };

        struct custom_traits : event_suppressors
        {
            using suppressed_requests = type_list<event::app_start>;
        };
    };

    struct timed_replay : assembly<timed_replay, config_owner, sim::time_service, instrument_store, sim::file_feeder>
    {
        using config = replay::config;

        struct custom_traits : event_suppressors
        {
            using suppressed_requests = type_list<event::app_start>;
            using suppressed_responses = type_list<event::market_data>;
        };
    };

    struct capture : capture_files
    {
        replay::config config;

        capture()
        {
            for (const auto& instr : config.instruments)
                config.file_feeder.feeds.emplace(instr.symbol, folder.string());
        }
    };
} // namespace

TEST_CASE("The store reports instrument validation errors before preparing its instruments")
{
    replay::config config;
    config.file_feeder.feeds.emplace(config.instruments[0].symbol, ".");
    REQUIRE(validate_instruments(config.instruments).has_value());

    std::string expected_error;
    SECTION("Invalid lot size")
    {
        config.instruments[1].lot_size.get() = 0;
        expected_error = "okx_spot.ETH-USDT/lot_size: must be finite and positive";
    }
    SECTION("Duplicate symbol")
    {
        config.instruments[1].symbol = config.instruments[0].symbol;
        expected_error = "Duplicate instrument symbol okx_spot.BTC-USDT";
    }

    REQUIRE(config.validate().has_value());
    const auto result = validate_instruments(config.instruments);
    REQUIRE_FALSE(result.has_value());
    CHECK(result.error() == expected_error);
    CHECK_THROWS_WITH(relay<replay>{config}, expected_error);
}

TEST_CASE_METHOD(capture, "Only run_feeder opens the streams and brackets the merged records with simulation events")
{
    relay<replay> app(config);
    app.request(event::app_start{});
    CHECK_FALSE(app.ctx().start_time);
    CHECK(app.ctx().records.empty());
    CHECK_FALSE(app.ctx().last_recv_ts);

    const clock::time_point btc{12h + 30min}, eth{12h + 10s - 1us};
    std::ofstream(folder / "btc.dat") << clock::ts(btc) << " btc\n";
    std::ofstream(folder / "eth.dat") << clock::ts(eth) << " eth\n";
    app.ctx().run_feeder();
    CHECK(app.ctx().start_time == clock::hour_point{11h});
    CHECK(app.ctx().records == std::vector{eth, btc});
    CHECK(app.ctx().last_recv_ts == btc);
}

TEST_CASE_METHOD(capture, "At the replay limit sim::finished carries the last delivered receive time")
{
    const clock::time_point first{12h + 10s};
    std::ofstream(folder / "btc.dat") << clock::ts(first) << " first\n" << clock::ts(first + 1s) << " second\n";
    std::ofstream{folder / "eth.dat"};
    config.file_feeder.max_events = cfg_uint{1};
    relay<replay> app(config);
    app.request(event::app_start{});
    app.ctx().run_feeder();
    CHECK(app.ctx().start_time == clock::hour_point{12h});
    CHECK(app.ctx().records == std::vector{first});
    CHECK(app.ctx().last_recv_ts == first);
}

TEST_CASE_METHOD(capture, "The time service runs timers through the last delivered record at the replay limit")
{
    const clock::time_point first{12h + 10s};
    std::ofstream(folder / "btc.dat") << clock::ts(first) << " first\n";
    std::ofstream(folder / "eth.dat") << clock::ts(first + 1s) << " second\n";
    config.file_feeder.max_events = cfg_uint{1};

    relay<timed_replay> app(config);
    auto& ctx = app.ctx();
    app.request(event::app_start{});
    auto alarm = ctx.create_timer();
    clock::time_point fired_at{};
    alarm.set_callback([&] { fired_at = ctx.current_time(); });
    alarm.arm_after(10s);
    auto later = ctx.create_timer();
    later.arm_at(first + 1us);

    ctx.run_feeder();
    CHECK(fired_at == first);
    CHECK(ctx.current_time() == first + 1us);
    CHECK(later.is_armed());
}

TEST_CASE_METHOD(capture, "Replay without market data emits neither sim::started nor sim::finished")
{
    SECTION("Empty streams")
    {
        std::ofstream{folder / "btc.dat"};
        std::ofstream{folder / "eth.dat"};
    }
    SECTION("Zero limit")
    {
        config.file_feeder.max_events = cfg_uint{0};
    }
    relay<replay> app(config);
    app.request(event::app_start{});
    app.ctx().run_feeder();
    CHECK_FALSE(app.ctx().start_time);
    CHECK(app.ctx().records.empty());
    CHECK_FALSE(app.ctx().last_recv_ts);
}

TEST_CASE_METHOD(capture, "A read failure interrupts replay without sending sim::finished")
{
    const clock::time_point first{12h + 10s};
    std::ofstream(folder / "btc.dat") << clock::ts(first) << " first\ninvalid timestamp\n";
    std::ofstream{folder / "eth.dat"};
    relay<replay> app(config);
    app.request(event::app_start{});
    CHECK_THROWS_AS(app.ctx().run_feeder(), std::runtime_error);
    CHECK(app.ctx().records == std::vector{first});
    CHECK_FALSE(app.ctx().last_recv_ts);
}
