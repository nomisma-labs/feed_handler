// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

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

    template <typename Traits> struct observer
    {
        struct context_mixin
        {
            std::optional<clock::hour_point> start_time;
            std::vector<clock::time_point> records;
            std::optional<clock::time_point> last_recv_ts;
        };

        void on_response(const event::sim::feed_started& start)
        {
            auto& ctx = nom::ctx(this);
            REQUIRE_FALSE(ctx.start_time);
            ctx.start_time = start.start_time;
        }

        void on_response(const event::market_data& record)
        {
            auto& ctx = nom::ctx(this);
            REQUIRE(ctx.start_time);
            REQUIRE_FALSE(ctx.last_recv_ts);
            ctx.records.push_back(record.recv_ts);
        }

        void on_response(const event::sim::feed_finished& finish)
        {
            auto& ctx = nom::ctx(this);
            REQUIRE_FALSE(ctx.last_recv_ts);
            REQUIRE_FALSE(ctx.records.empty());
            CHECK(finish.last_recv_ts == ctx.records.back());
            ctx.last_recv_ts = finish.last_recv_ts;
        }
    };

    struct replay : assembly<replay, config_owner, instrument_store, observer, file_feeder>
    {
        struct config
        {
            cfg_vector<instrument> instruments{{{}, symbol{"okx_spot.BTC-USDT"}, {0.1}, {1e-8}, {1e-5}},
                                               {{}, symbol{"okx_spot.ETH-USDT"}, {0.01}, {1e-6}, {1e-4}}};
            file_feeder_config file_feeder;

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

    struct sim_replay : assembly<sim_replay, config_owner, instrument_store, sim_feeder>
    {
        using config = replay::config;

        struct custom_traits : event_suppressors
        {
            using suppressed_responses = type_list<event::sim::feed_started, event::sim::feed_finished>;
        };
    };

    struct capture
    {
        std::filesystem::path folder =
            std::filesystem::temp_directory_path() / std::format("nom_feeder_{}", clock::ts());
        replay::config config;

        capture()
        {
            REQUIRE(std::filesystem::create_directory(folder));
            std::filesystem::create_directory(folder / "meta");
            std::ofstream(folder / "meta/index.json")
                << R"({"files":[{"symbol":"BTC-USDT","path":"btc.dat"},{"symbol":"ETH-USDT","path":"eth.dat"}]})";
            for (const auto& entry : config.instruments)
                config.file_feeder.feeds.emplace(entry.symbol, folder.string());
        }

        ~capture()
        {
            std::error_code error;
            std::filesystem::remove_all(folder, error);
        }
    };
} // namespace

TEST_CASE_METHOD(capture, "The simulation feeder delivers records only to the registered exchange")
{
    std::ofstream(folder / "btc.dat") << "42 btc\n";
    std::ofstream(folder / "eth.dat") << "43 eth\n";
    relay<sim_replay> app(config);
    auto& ctx = app.ctx();
    std::vector<std::string> seen;
    const auto receive = [&](instrument_ptr source, const event::market_data& data)
    { seen.push_back(std::format("{} {} {}", source->symbol.name, clock::ts(data.recv_ts), data.payload)); };

    ctx.register_feed(exchange::deribit_perp, receive);
    CHECK_THROWS_WITH(ctx.run_feeder(), "No simulated feed for okx_spot");
    CHECK_THROWS_AS(ctx.register_feed(exchange::okx_spot, {}), std::invalid_argument);
    ctx.register_feed(exchange::okx_spot, receive);
    CHECK_THROWS_AS(ctx.register_feed(exchange::okx_spot, receive), std::logic_error);
    ctx.run_feeder();
    ctx.unregister_feed(exchange::okx_spot);
    CHECK_THROWS_WITH(ctx.run_feeder(), "No simulated feed for okx_spot");
    CHECK(seen == std::vector<std::string>{"BTC-USDT 42 btc", "ETH-USDT 43 eth"});
}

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
