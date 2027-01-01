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

TEST_CASE_METHOD(capture, "Only run_feeder opens the streams and brackets the merged records with feed events")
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

TEST_CASE_METHOD(capture, "At the replay limit feed_finished carries the last delivered receive time")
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

TEST_CASE_METHOD(capture, "Replay without market data emits neither feed_started nor feed_finished")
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

TEST_CASE_METHOD(capture, "A read failure interrupts replay without sending feed_finished")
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
