// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>
#include <json_config/nlohmann_json.h>

#include "../replay_fixture.h"

import std;
import nom.app;
import nom.core;
import nom.feed_handler;
import nom.market;
import nom.sim_core;

namespace
{
    using namespace nom;
    using namespace std::chrono_literals;

    template <typename Traits> struct book_probe
    {
        struct context_mixin
        {
            std::vector<std::pair<inst_id, clock::time_point>> deliveries;
            std::vector<clock::time_point> exchange_times;
            std::optional<clock::time_point> start;
            std::optional<clock::time_point> finish;
            bool interrupt_delivery{};

            void update_time(clock::time_point ts)
            {
                const auto& ctx = nom::ctx<Traits>(this);
                if (deliveries.empty())
                    CHECK_FALSE(ctx.feed_instrument()->is_valid());
                else
                {
                    CHECK(ctx.feed_instrument()->id == deliveries.back().first);
                    CHECK(ctx.feed_recv_ts() == deliveries.back().second);
                }
                exchange_times.push_back(ts);
            }
        };

        void on_response(const event::sim::started& event)
        {
            auto& ctx = nom::ctx(this);
            REQUIRE_FALSE(ctx.start);
            ctx.start = event.start_time;
        }

        void on_response(const event::sim::finished& event)
        {
            auto& ctx = nom::ctx(this);
            REQUIRE_FALSE(ctx.finish);
            ctx.finish = event.end_time;
        }

        void on_response(const event::finish_ob_update&)
        {
            auto& ctx = nom::ctx(this);
            CHECK(ctx.feed_instrument() == ctx.current_instrument());
            REQUIRE(ctx.start);
            REQUIRE_FALSE(ctx.finish);
            CHECK(ctx.curr_native_ob() == ctx.curr_sim_ob());
            ctx.deliveries.emplace_back(ctx.current_instrument()->id, ctx.feed_recv_ts());
            ctx.run_feeder();
            if (ctx.interrupt_delivery)
                throw std::runtime_error("delivery failed");
        }
    };

    template <typename Traits> struct request_probe
    {
        struct context_mixin
        {
            std::vector<std::type_index> requests;
        };

        void on_request(const auto& command)
        {
            nom::ctx(this).requests.emplace_back(typeid(command));
            relay<Traits>::pass_request(this, command);
        }
    };

    template <typename Traits>
    using replay_assembly = assembly<Traits,
                                     config_owner,
                                     instrument_store,
                                     book_probe,
                                     sim::ob_builder,
                                     current_instrument_accessor,
                                     sim::feed_handler,
                                     request_probe>;

    struct replay : replay_assembly<replay>
    {
        struct config : replay_settings
        {
            sim::feed_handler_config sim_feed_handler;

            std::expected<void, std::string> validate() const
            {
                return sim_feed_handler.validate(instruments);
            }
        };

        struct custom_traits : event_suppressors, ob::builder_traits
        {
            static constexpr bool emit_ob_level_updates = true;
            using suppressed_requests = type_list<event::app_start, event::app_stop, event::app_health_check>;
            using suppressed_responses = type_list<event::trade, event::ticker>;
        };
    };

    struct default_replay : assembly<default_replay, config_owner, instrument_store, sim::feed_handler>
    {
        using config = replay::config;
    };

    using default_feeds = sim::feed_handler<default_replay>::supported_feeds;
    using default_child = default_feeds::feed<default_replay, exchange::okx_spot>;
    static_assert(std::same_as<default_feeds, sim::feed_handler_traits::supported_feeds>);
    static_assert(std::same_as<default_child, sim::exchange_feed_handler<default_replay, exchange::okx_spot>::feed>);
    static_assert(!apply_custom_traits_t<default_replay, ob::builder_traits>::emit_ob_level_updates);
    static_assert(apply_custom_traits_t<default_child::assembly, ob::builder_traits>::emit_ob_level_updates);

    struct spot_only : replay_assembly<spot_only>
    {
        using config = replay::config;

        struct custom_traits : replay::custom_traits, sim::feed_handler_traits
        {
            using supported_feeds = nom::sim::supported_feeds<exchange::okx_spot>;
        };
    };

    struct live_selection
    {
        struct custom_traits : nom::feed_handler_traits
        {
            using supported_feeds = nom::supported_feeds<exchange::okx_perp>;
        };
    };

    static_assert(std::same_as<sim::feed_handler<live_selection>::supported_feeds, default_feeds>);
    static_assert(
        std::same_as<nom::feed_handler<spot_only>::supported_feeds, nom::feed_handler_traits::supported_feeds>);

    struct unchecked_replay : replay_assembly<unchecked_replay>
    {
        using custom_traits = spot_only::custom_traits;

        struct config : replay::config
        {
            // Exercise replay startup when the app omits the handler's configuration validation.
            std::expected<void, std::string> validate() const
            {
                return validate_instruments(instruments);
            }
        };
    };

    template <typename Context>
    concept feed_registry = requires(Context& ctx) { ctx.register_feed(exchange::okx_spot, {}); };
    static_assert(!feed_registry<relay<replay>::context>);
} // namespace

TEST_CASE("Simulated feed configuration preserves raw exchange sections alongside the replay options")
{
    static_assert(std::derived_from<sim::feed_handler_config, feed_handler_config>);
    const nlohmann::json document = {{"okx_spot", {{"stop_after", "child value"}, {"nested", {1, 2}}}},
                                     {"deribit_perp", {{"deribit_perp.BTC-PERPETUAL", "capture"}}},
                                     {"stop_after", "5m"},
                                     {"run_speed", 2.5}};
    auto config = document.get<sim::feed_handler_config>();
    REQUIRE(config.feeds.size() == 2);
    REQUIRE(config.has_config<exchange::okx_spot>());
    CHECK(config.get_config<exchange::okx_spot>().config == document.at("okx_spot"));
    CHECK(config.stop_after == "5m");
    REQUIRE(config.run_speed);
    CHECK(config.run_speed->get() == 2.5);
    CHECK(nlohmann::json(config) == document);

    const nlohmann::json defaults = {{"okx_spot", {{"okx_spot.BTC-USDT", "capture"}}}, {"run_speed", nullptr}};
    defaults.get_to(config);
    CHECK_FALSE(config.stop_after);
    CHECK_FALSE(config.run_speed);
    CHECK_FALSE(config.has_config<exchange::deribit_perp>());

    const nlohmann::json unknown = {{"unknown", {}}, {"stop_after", "2h"}};
    CHECK_THROWS_WITH(unknown.get<sim::feed_handler_config>(), "Unknown feed exchange: unknown");
}

TEST_CASE_METHOD(capture_files, "The next symbol advances time before replacing the previous feed context")
{
    init_logger(main_logger);
    replay::config config;
    config.sim_feed_handler.feeds[exchange::okx_spot].config = {{"okx_spot.BTC-USDT", folder.string()},
                                                                {"okx_spot.ETH-USDT", folder.string()}};

    const clock::time_point first{2h + 12ms}, second{2h + 16ms};
    std::ofstream(folder / "btc.dat")
        << clock::ts(first)
        << R"( {"arg":{"channel":"books"},"action":"snapshot","data":[{"ts":"7200010","bids":[["3","1"]],"asks":[]}]})"
        << '\n';
    std::ofstream(folder / "eth.dat")
        << clock::ts(second)
        << R"( {"arg":{"channel":"books"},"action":"snapshot","data":[{"ts":"7200014","bids":[],"asks":[["5","2"]]}]})"
        << '\n';

    relay<replay> app(config);
    auto& ctx = app.ctx();
    ctx.run_feeder();
    app.request(event::app_start{});
    CHECK_FALSE(ctx.start);
    CHECK(ctx.deliveries.empty());

    constexpr inst_id btc{0}, eth{1};
    SECTION("running the feeder from a book delivery does not reenter replay")
    {
        ctx.run_feeder();
        ctx.run_feeder();
        app.request(event::app_stop{});

        CHECK(ctx.start == clock::hour_point{1h});
        CHECK(ctx.exchange_times == std::vector{first - 2ms, second - 2ms});
        CHECK(ctx.deliveries == std::vector{std::pair{btc, first}, std::pair{eth, second}});
        CHECK(ctx.finish == second);
        CHECK(ctx.get_native_ob(btc).bids.size() == 1);
        CHECK(ctx.get_native_ob(eth).asks.size() == 1);
    }
    SECTION("an interrupted delivery cannot restart the replay")
    {
        ctx.interrupt_delivery = true;
        CHECK_THROWS_WITH(ctx.run_feeder(), "delivery failed");
        ctx.interrupt_delivery = false;
        app.request(event::app_start{});
        ctx.run_feeder();
        CHECK(ctx.deliveries == std::vector{std::pair{btc, first}});
        CHECK_FALSE(ctx.finish);
    }
}

TEST_CASE_METHOD(capture_files, "Replay opens only the exchanges selected by the assembly")
{
    static_assert(sim::feed_handler<replay>::supported_feeds::contains(exchange::deribit_perp));
    using selected = sim::feed_handler<spot_only>::supported_feeds;
    using child = selected::feed<spot_only, exchange::okx_spot>;
    static_assert(std::same_as<selected, sim::supported_feeds<exchange::okx_spot>>);
    static_assert(std::same_as<child::assembly::parent, sim::feed_handler<spot_only>>);
    static_assert(selected::contains(exchange::okx_spot));
    static_assert(!selected::contains(exchange::deribit_perp));

    init_logger(main_logger);
    spot_only::config config;
    config.instruments[0].symbol = symbol{"deribit_perp.BTC-PERPETUAL"};
    auto& feeds = config.sim_feed_handler.feeds;
    feeds[exchange::deribit_perp].config = {{"deribit_perp.BTC-PERPETUAL", (folder / "missing").string()}};
    feeds[exchange::okx_spot].config = {{"okx_spot.ETH-USDT", folder.string()}};
    REQUIRE(config.validate());

    const clock::time_point first{2h + 12ms};
    std::ofstream(folder / "eth.dat")
        << clock::ts(first)
        << R"( {"arg":{"channel":"books"},"action":"snapshot","data":[{"ts":"7200010","bids":[["3","1"]],"asks":[]}]})"
        << '\n';

    relay<spot_only> app(config);
    app.request(event::app_start{});
    app.ctx().run_feeder();
    CHECK(app.ctx().deliveries == std::vector{std::pair{inst_id{1}, first}});
    CHECK(app.ctx().finish == first);
}

TEST_CASE_METHOD(capture_files, "Replay forwards lifecycle requests and prepares streams only on the first start")
{
    using handler = sim::feed_handler<spot_only>;
    using child = handler::supported_feeds::feed<spot_only, exchange::okx_spot>;
    static_assert(requires(child& feed) {
        feed.request(event::app_start{});
        feed.request(event::app_health_check{});
        feed.request(event::app_stop{});
    });

    init_logger(main_logger);
    spot_only::config config;
    config.sim_feed_handler.feeds[exchange::okx_spot].config = {{"okx_spot.BTC-USDT", folder.string()}};
    std::ofstream(folder / "btc.dat")
        << R"(7200012000 {"arg":{"channel":"books"},"action":"snapshot","data":[{"ts":"7200010","bids":[],"asks":[]}]})"
        << '\n';

    relay<spot_only> app(config);
    app.request(event::app_start{});
    app.request(event::app_health_check{});
    app.request(event::app_start{});
    app.ctx().run_feeder();
    app.request(event::app_stop{});

    CHECK(app.ctx().deliveries.size() == 1);
    CHECK(app.ctx().requests == std::vector<std::type_index>{typeid(event::app_start),
                                                             typeid(event::app_health_check),
                                                             typeid(event::app_start),
                                                             typeid(event::app_stop)});
}

TEST_CASE_METHOD(capture_files, "Replay rejects an instrument under the wrong exchange before opening its capture")
{
    init_logger(main_logger);
    unchecked_replay::config config;
    config.instruments[0].symbol = symbol{"deribit_perp.BTC-PERPETUAL"};
    config.sim_feed_handler.feeds[exchange::okx_spot].config = {
        {"deribit_perp.BTC-PERPETUAL", (folder / "missing").string()}};

    relay<unchecked_replay> app(config);
    CHECK_THROWS_WITH(app.request(event::app_start{}),
                      "/sim_feed_handler/okx_spot/deribit_perp.BTC-PERPETUAL: symbol belongs to a different exchange");
    app.ctx().run_feeder();
    CHECK_FALSE(app.ctx().start);
    CHECK_FALSE(app.ctx().finish);
}

TEST_CASE_METHOD(capture_files, "Empty captures fail during startup without publishing feed events")
{
    init_logger(main_logger);
    replay::config config;
    config.sim_feed_handler.feeds[exchange::okx_spot].config = {{"okx_spot.BTC-USDT", folder.string()}};
    std::ofstream{folder / "btc.dat"};
    relay<replay> app(config);
    CHECK_THROWS_WITH(app.request(event::app_start{}), "sim_feed_handler: all configured streams are empty");
    app.ctx().run_feeder();
    CHECK_FALSE(app.ctx().start);
    CHECK_FALSE(app.ctx().finish);
}

TEST_CASE("Simulated subscriptions must belong to their exchange and match a configured instrument")
{
    replay::config config;
    auto& feeds = config.sim_feed_handler.feeds;
    feeds[exchange::okx_spot].config = {{"okx_spot.BTC-USDT", "capture"}};
    REQUIRE(config.validate());

    SECTION("a known symbol under another exchange")
    {
        feeds[exchange::okx_perp].config = {{"okx_spot.BTC-USDT", "capture"}};
        CHECK_FALSE(config.validate());
    }
    SECTION("an unknown instrument under the right exchange")
    {
        feeds[exchange::okx_spot].config["okx_spot.UNKNOWN"] = "capture";
        CHECK_FALSE(config.validate());
    }
}
