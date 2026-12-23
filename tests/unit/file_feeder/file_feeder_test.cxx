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

    template <typename Traits> struct startup_probe
    {
        struct context_mixin
        {
            std::function<void()> during_start;
        };

        void on_request(event::app_start)
        {
            if (const auto& probe = nom::ctx(this).during_start)
                probe();
        }
    };

    struct sim_replay : assembly<sim_replay, config_owner, instrument_store, observer, sim_feeder, startup_probe>
    {
        struct config
        {
            cfg_vector<instrument> instruments;
            sim_feeder_config sim_feeder;

            std::expected<void, std::string> validate() const
            {
                return sim_feeder.validate();
            }
        };
    };

    struct capture
    {
        std::filesystem::path folder =
            std::filesystem::temp_directory_path() / std::format("nom_feeder_{}", clock::ts());
        replay::config config;
        sim_replay::config simulation{config.instruments, {}};

        capture()
        {
            REQUIRE(std::filesystem::create_directory(folder));
            std::filesystem::create_directory(folder / "meta");
            std::ofstream(folder / "meta/index.json")
                << R"({"files":[{"symbol":"BTC-USDT","path":"btc.dat"},{"symbol":"ETH-USDT","path":"eth.dat"}]})";
            for (const auto& entry : config.instruments)
            {
                config.file_feeder.feeds.emplace(entry.symbol, folder.string());
                simulation.sim_feeder.feeds.emplace(entry.symbol, folder.string());
            }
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
    relay<sim_replay> app(simulation);
    auto& ctx = app.ctx();
    std::vector<std::string> seen;
    const auto receive = [&](instrument_ptr source, const event::market_data& data)
    {
        ctx.records.push_back(data.recv_ts);
        seen.push_back(std::format("{} {} {}", source->symbol.name, clock::ts(data.recv_ts), data.payload));
    };

    CHECK_THROWS_AS(ctx.register_feed(exchange::okx_spot, {}), std::invalid_argument);
    ctx.register_feed(exchange::okx_spot, receive);
    CHECK_THROWS_AS(ctx.register_feed(exchange::okx_spot, receive), std::logic_error);
    app.request(event::app_start{});
    CHECK_FALSE(ctx.start_time);
    CHECK(seen.empty());
    ctx.run_feeder();
    CHECK(ctx.start_time);
    app.request(event::app_start{});
    ctx.run_feeder();
    CHECK(seen == std::vector<std::string>{"BTC-USDT 42 btc", "ETH-USDT 43 eth"});
}

TEST_CASE_METHOD(capture, "Simulation replay stays idle until downstream startup completes")
{
    std::ofstream(folder / "btc.dat") << "42 btc\n";
    std::ofstream{folder / "eth.dat"};
    relay<sim_replay> app(simulation);
    auto& ctx = app.ctx();
    ctx.register_feed(exchange::okx_spot,
                      [&](instrument_ptr, const event::market_data& data) { ctx.records.push_back(data.recv_ts); });
    bool reached = false;
    ctx.during_start = [&]
    {
        reached = true;
        ctx.run_feeder();
        CHECK_FALSE(ctx.start_time);
        CHECK(ctx.records.empty());
    };

    app.request(event::app_start{});
    REQUIRE(reached);
    CHECK_FALSE(ctx.start_time);
    ctx.run_feeder();
    CHECK(ctx.start_time);
    CHECK(ctx.records == std::vector{clock::from_ts(42)});
    CHECK(ctx.last_recv_ts == clock::from_ts(42));
}

TEST_CASE_METHOD(capture, "Simulation startup checks registrations and reads the first record of every stream")
{
    std::ofstream(folder / "btc.dat") << "42 btc\n";
    std::ofstream(folder / "eth.dat") << "invalid timestamp\n";
    relay<sim_replay> app(simulation);
    auto& ctx = app.ctx();
    const auto receive = [](instrument_ptr, const event::market_data&) { FAIL("Unexpected delivery"); };

    SECTION("missing exchange")
    {
        ctx.register_feed(exchange::deribit_perp, receive);
        CHECK_THROWS_WITH(app.request(event::app_start{}), "No simulated feed for okx_spot");
    }
    SECTION("invalid first record in the second stream")
    {
        ctx.register_feed(exchange::okx_spot, receive);
        CHECK_THROWS_WITH(app.request(event::app_start{}), Catch::Matchers::ContainsSubstring("expected a timestamp"));
    }
    ctx.run_feeder();
    CHECK_FALSE(ctx.start_time);
}

TEST_CASE_METHOD(capture, "Simulation replay preserves ties and includes records at the cutoff")
{
    simulation.sim_feeder.stop_after = "1m";
    const auto cutoff = clock::from_ts(42) + 1min;
    relay<sim_replay> app(simulation);
    auto& ctx = app.ctx();
    std::ofstream(folder / "btc.dat") << "42 btc\n42 btc2\n"
                                      << clock::ts(cutoff) << " last\n"
                                      << clock::ts(cutoff + 1us) << " after\n";
    std::ofstream(folder / "eth.dat") << "42 eth\n48 next\n" << clock::ts(cutoff + 2us) << " after\n";
    std::vector<std::string> seen;
    ctx.register_feed(exchange::okx_spot,
                      [&](instrument_ptr, const event::market_data& data)
                      {
                          REQUIRE(ctx.start_time);
                          REQUIRE_FALSE(ctx.last_recv_ts);
                          ctx.records.push_back(data.recv_ts);
                          seen.emplace_back(data.payload);
                      });

    ctx.run_feeder();
    CHECK_FALSE(ctx.start_time);
    app.request(event::app_start{});
    CHECK_FALSE(ctx.start_time);
    CHECK(seen.empty());
    ctx.run_feeder();
    CHECK(ctx.last_recv_ts == cutoff);
    ctx.run_feeder();
    CHECK(seen == std::vector<std::string>{"btc", "btc2", "eth", "next", "last"});
}

TEST_CASE_METHOD(capture, "The earliest stream sets the simulation cutoff even when another stream opens first")
{
    const clock::time_point first{12h + 10s - 1us};
    std::ofstream(folder / "btc.dat") << clock::ts(first + 2h + 1us) << " late\n";
    std::ofstream(folder / "eth.dat") << clock::ts(first) << " first\n";
    simulation.sim_feeder.stop_after = "2h";
    relay<sim_replay> app(simulation);
    auto& ctx = app.ctx();
    ctx.register_feed(exchange::okx_spot,
                      [&](instrument_ptr, const event::market_data& data) { ctx.records.push_back(data.recv_ts); });
    app.request(event::app_start{});
    CHECK_FALSE(ctx.start_time);
    ctx.run_feeder();
    CHECK(ctx.start_time == clock::hour_point{11h});
    ctx.run_feeder();
    CHECK(ctx.records == std::vector{first});
    CHECK(ctx.last_recv_ts == first);
}

TEST_CASE_METHOD(capture, "Simulation startup fails when all configured streams are empty")
{
    std::ofstream{folder / "btc.dat"};
    std::ofstream{folder / "eth.dat"};
    simulation.sim_feeder.stop_after = "1m";
    relay<sim_replay> app(simulation);
    app.ctx().register_feed(exchange::okx_spot, [](instrument_ptr, const event::market_data&) { FAIL("Empty feed"); });
    CHECK_THROWS_WITH(app.request(event::app_start{}), "sim_feeder: all configured streams are empty");
    CHECK_FALSE(app.ctx().start_time);
    CHECK_FALSE(app.ctx().last_recv_ts);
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
