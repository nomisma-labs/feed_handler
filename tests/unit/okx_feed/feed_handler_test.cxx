// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <json_config/config.h>

#include "../feed_handler_fixture.h"

import std;
import nom.app;
import nom.asio_comm;
import nom.core;
import nom.feed_handler;
import nom.market;
import nom.md;

namespace
{
    using namespace nom;

    template <typename Traits> struct lifecycle_observer
    {
        struct context_mixin
        {
            int checks{};
            int stops{};
        };

        void on_request(event::app_health_check)
        {
            ++ctx(this).checks;
        }

        void on_request(event::app_stop)
        {
            ++ctx(this).stops;
        }
    };

    struct default_app : assembly<default_app, config_owner, asio_service, instrument_store, feed_handler>
    {
        using config = settings;
    };

    using default_feeds = feed_handler<default_app>::supported_feeds;
    using spot_feed = default_feeds::feed<default_app, exchange::okx_spot>;
    using perp_feed = default_feeds::feed<default_app, exchange::okx_perp>;
    static_assert(default_feeds::contains(exchange::okx_spot) && default_feeds::contains(exchange::okx_perp));
    static_assert(default_feeds::contains(exchange::deribit_spot) && default_feeds::contains(exchange::deribit_perp));
    static_assert(default_feeds::contains(exchange::coinbase_spot) && default_feeds::contains(exchange::coinbase_perp));
    static_assert(default_feeds::contains(exchange::crypto_com_spot) &&
                  default_feeds::contains(exchange::crypto_com_perp));
    static_assert(default_feeds::contains(exchange::htx_spot) && default_feeds::contains(exchange::htx_perp));
    static_assert(!std::same_as<spot_feed, perp_feed>);
    static_assert(spot_feed::assembly::exchange == exchange::okx_spot);
    static_assert(perp_feed::assembly::exchange == exchange::okx_perp);

    struct spot_only : assembly<spot_only,
                                config_owner,
                                asio_service,
                                instrument_store,
                                current_instrument_accessor,
                                feed_handler,
                                lifecycle_observer>
    {
        using config = settings;

        struct custom_traits : event_suppressors, feed_handler_traits
        {
            using supported_feeds = nom::supported_feeds<exchange::okx_spot>;
            using suppressed_requests = type_list<event::app_start, event::app_stop, event::app_health_check>;
            using suppressed_responses = type_list<event::app_failed>;
        };
    };

    // Observe construction and fan-out without opening sockets.
    template <typename ParentTraits, exchange Exchange>
    struct alignas(Exchange == exchange::okx_spot ? 64 : alignof(void*)) probe_feed
    {
        probe_feed(feed_handler<ParentTraits>* parent, const jcfg::raw_config& config) : log(ctx(parent).cfg().log)
        {
            CHECK(&config == &ctx(parent).cfg().feed_handler.feeds.at(Exchange));
            if (log.fail_on == Exchange)
                throw std::runtime_error("feed construction failed");
            log.initialized.push_back(Exchange);
            log.addresses.push_back(reinterpret_cast<std::uintptr_t>(this));
            CHECK(log.addresses.back() % alignof(probe_feed) == 0);
        }

        ~probe_feed()
        {
            log.destroyed.push_back(Exchange);
        }

        void request(event::app_start)
        {
            log.started.push_back(Exchange);
            if (auto callback = std::exchange(log.on_start, {}))
                callback();
        }

        void request(event::app_health_check)
        {
            log.checked.push_back(Exchange);
        }

        void request(event::app_stop)
        {
            log.stopped.push_back(Exchange);
        }

        feed_log& log;
        // Make the first feed larger than the maximum padding before the second.
        std::array<std::byte, 64> buffer{};
    };

    template <exchange... Exchanges> struct probe_feeds : supported_feeds<Exchanges...>
    {
        template <typename ParentTraits, exchange Exchange> using feed = probe_feed<ParentTraits, Exchange>;
    };

    struct probe_app : assembly<probe_app, config_owner, instrument_store, feed_handler>
    {
        using config = probe_config;

        struct custom_traits : event_suppressors, feed_handler_traits
        {
            using supported_feeds = probe_feeds<exchange::okx_perp, exchange::okx_spot>;
            using suppressed_requests = type_list<event::app_start, event::app_stop, event::app_health_check>;
        };
    };

    TEST_CASE("Configured feeds are constructed with the assembly and reused on restart")
    {
        init_logger(main_logger);
        std::vector<exchange> expected;
        SECTION("only spot is configured")
        {
            expected = {exchange::okx_spot};
        }
        SECTION("only perpetuals are configured")
        {
            expected = {exchange::okx_perp};
        }
        SECTION("both markets are configured")
        {
            expected = {exchange::okx_perp, exchange::okx_spot};
        }

        feed_log log;
        probe_app::config config{{}, log};
        for (const auto exchange : expected)
            config.feed_handler.feeds[exchange] = {};
        relay<probe_app> app(config);
        CHECK(log.initialized == expected);
        CHECK(log.started.empty());
        CHECK(log.checked.empty());
        CHECK(log.stopped.empty());

        app.request(event::app_start{});
        app.request(event::app_health_check{});
        app.request(event::app_stop{});
        CHECK(log.initialized == expected);
        CHECK(log.started == expected);
        CHECK(log.checked == expected);
        CHECK(log.stopped == expected);

        log.started.clear();
        app.request(event::app_start{});
        CHECK(log.initialized == expected);
        CHECK(log.started == expected);
    }

    TEST_CASE("A reentrant start reuses the constructed feed")
    {
        init_logger(main_logger);
        feed_log log;
        probe_app::config config{{}, log};
        config.feed_handler.feeds[exchange::okx_spot] = {};
        relay<probe_app> app(config);
        log.on_start = [&app] { app.request(event::app_start{}); };
        app.request(event::app_start{});
        CHECK(log.started == std::vector{exchange::okx_spot, exchange::okx_spot});
        CHECK(log.initialized == std::vector{exchange::okx_spot});
    }

    TEST_CASE("The feed arena destroys only fully constructed feeds")
    {
        init_logger(main_logger);
        feed_log log;
        probe_app::config config{{}, log};
        config.feed_handler.feeds[exchange::okx_perp] = {};
        config.feed_handler.feeds[exchange::okx_spot] = {};

        SECTION("the first feed throws")
        {
            log.fail_on = exchange::okx_perp;
            REQUIRE_THROWS_AS(relay<probe_app>{config}, std::runtime_error);
            CHECK(log.initialized.empty());
        }
        SECTION("the second feed throws")
        {
            log.fail_on = exchange::okx_spot;
            REQUIRE_THROWS_AS(relay<probe_app>{config}, std::runtime_error);
            CHECK(log.initialized == std::vector{exchange::okx_perp});
        }
        SECTION("both feeds are aligned and the assembly is destroyed without starting")
        {
            relay<probe_app> app(config);
            REQUIRE(log.initialized == std::vector{exchange::okx_perp, exchange::okx_spot});
            CHECK(log.destroyed.empty());

            using first = probe_feed<probe_app, exchange::okx_perp>;
            using second = probe_feed<probe_app, exchange::okx_spot>;
            static_assert(alignof(first) < alignof(second));
            REQUIRE(log.addresses.size() == 2);
            CHECK(log.addresses[0] % alignof(first) == 0);
            const auto first_end = log.addresses[0] + sizeof(first);
            REQUIRE(log.addresses[1] >= first_end);
            CHECK(log.addresses[1] - first_end < alignof(second));
            CHECK(log.addresses[1] % alignof(second) == 0);
        }
        CHECK(log.started.empty());
        CHECK(log.destroyed == log.initialized);
    }

    TEST_CASE("Only selected exchanges with a configuration create child feeds")
    {
        init_logger(main_logger);
        settings config;
        REQUIRE(config.validate());
        CHECK_THROWS_AS(relay<spot_only>{config}, std::invalid_argument);

        config.feed_handler.feeds[exchange::okx_perp] = {};
        CHECK_THROWS_AS(relay<spot_only>{config}, std::invalid_argument);

        config.instruments.push_back({{}, symbol{"binance_spot.BTC-USDT"}, {0.1}, {0.01}, {0.01}});
        // A disabled feed's section is never mapped to OKX settings.
        config.feed_handler.feeds[exchange::binance_spot].config = {{"channels", "custom"}};
        config.feed_handler.feeds[exchange::okx_perp].config = {{"channels", {"duplicate", "duplicate"}}};
        config.feed_handler.feeds[exchange::okx_spot] = {};
        REQUIRE(config.validate());
        relay<spot_only> app(config);

        CHECK_FALSE(app.ctx().current_instrument()->is_valid());
        CHECK(&*app.ctx().get_native_ob(1_iid).instr_ptr == &app.ctx().get_instrument(1_iid));
        app.request(event::app_health_check{});
        app.request(event::app_stop{});
        CHECK(app.ctx().checks == 1);
        CHECK(app.ctx().stops == 1);
    }

    TEST_CASE("Feed configuration preserves each raw section and requires exact exchange keys")
    {
        const auto document =
            nlohmann::json::parse(R"({"okx_spot":{},"okx_perp":{"channels":["books"],"extra":{"value":42}}})");
        const auto config = document.get<feed_handler_config>();
        REQUIRE(config.validate(settings{}.instruments));
        CHECK(nlohmann::json(config) == document);
        CHECK_THROWS_AS(nlohmann::json::parse(R"({"OKX_SPOT":{}})").get<feed_handler_config>(), std::invalid_argument);
    }

    TEST_CASE("The OKX bridge owns its typed defaults and overrides")
    {
        using bridge = detail::feed_handler_bridge<spot_feed::assembly>::context_mixin;
        jcfg::raw_config raw;
        const bridge defaults(nullptr, raw);
        CHECK(*defaults.cfg().connection->heartbeat_sec == 20);
        CHECK(*defaults.cfg().channels == std::vector<std::string>{"books", "tickers", "trades"});

        raw.config = {{"channels", {"books5", "custom"}}, {"connection", {{"heartbeat_sec", 0}}}};
        const bridge custom(nullptr, raw);
        raw.config["connection"]["heartbeat_sec"] = 29;
        CHECK(*custom.cfg().connection->heartbeat_sec == 0);
        CHECK(*custom.cfg().channels == std::vector<std::string>{"books5", "custom"});
        const bridge updated(nullptr, raw);
        CHECK(*updated.cfg().connection->heartbeat_sec == 29);
    }

    // All rows share a receive timestamp, including distinct updates in the same message.
    constexpr auto received_at = clock::from_ts(1234);

    template <typename Traits> struct bridge_input
    {
        struct context_mixin
        {
            instrument_ptr feed_instrument() const noexcept
            {
                return instrument_ptr{nom::ctx<Traits>(this).instruments().back()};
            }

            clock::time_point feed_recv_ts() const noexcept
            {
                return received_at;
            }
        };
    };

    template <typename Traits> struct bridge_probe
    {
        using relay = nom::relay<Traits>;

        struct context_mixin
        {
            int feed_updates{}, clock_updates{};

            void update_time(clock::time_point ts)
            {
                CHECK(ts == received_at);
                ++clock_updates;
            }
        };

        void set_feed_context(instrument_ptr instr, clock::time_point ts)
        {
            CHECK(instr->id == 1_iid);
            CHECK(ts == received_at);
            ++ctx(this).feed_updates;
        }

        struct child : assembly<child, detail::feed_handler_bridge, okx::ob_builder, okx::feed_parser, bridge_input>
        {
            using parent = bridge_probe;
            using feed_config = okx::feed_config;
            static constexpr nom::exchange exchange = nom::exchange::okx_spot;
            using custom_traits = typename Traits::custom_traits;
        };

        void on_request(event::app_start)
        {
            nom::relay<child> feed{this, jcfg::raw_config{}};
            auto deliver = [&](std::string_view payload) { feed.respond(event::market_data{received_at, payload}); };
            deliver(R"({"arg":{"channel":"books"},"action":"snapshot","data":[
                {"ts":"1","bids":[["100","2"]],"asks":[["101","3"]]}]})");
            deliver(R"({"arg":{"channel":"books"},"action":"update","data":[
                {"ts":"2","bids":[],"asks":[]},{"ts":"3","bids":[["100","1"]],"asks":[]}]})");
            deliver(R"({"arg":{"channel":"tickers"},"data":[
                {"ts":"4","bidPx":"100","bidSz":"1","askPx":"101","askSz":"3"}]})");
            deliver(R"({"arg":{"channel":"trades"},"data":[
                {"ts":"5","tradeId":"1","side":"buy","px":"101","sz":"2"}]})");
            feed.respond(event::app_failed{});
        }
    };

    template <typename Traits> struct bridge_observer
    {
        struct context_mixin
        {
            std::vector<int> updates;
        };

        void on_response(const auto&)
        {
            auto& ctx = nom::ctx(this);
            CHECK(ctx.feed_updates == ctx.clock_updates);
            ctx.updates.push_back(ctx.feed_updates);
        }
    };

    template <bool EmitLevels>
    struct bridge_app : assembly<bridge_app<EmitLevels>, config_owner, instrument_store, bridge_observer, bridge_probe>
    {
        using config = settings;
        struct custom_traits : ob::builder_traits
        {
            static constexpr bool emit_ob_level_updates = EmitLevels;
        };
    };

    TEST_CASE("The live bridge updates the feed context and clock once per logical event")
    {
        init_logger(main_logger);
        relay<bridge_app<true>> detailed{settings{}};
        detailed.request(event::app_start{});
        CHECK(detailed.ctx().updates == std::vector{1, 1, 1, 1, 2, 2, 3, 3, 3, 4, 5, 5});

        relay<bridge_app<false>> compact{settings{}};
        compact.request(event::app_start{});
        CHECK(compact.ctx().updates == std::vector{1, 1, 2, 2, 3, 3, 4, 5, 5});
    }

    TEST_CASE("The transport checks the endpoint during feed construction")
    {
        init_logger(main_logger);
        settings config;
        for (const auto* address : {"invalid", "ws://localhost/public", "https://localhost/public"})
        {
            config.feed_handler.feeds[exchange::okx_spot].config = {{"connection", {{"endpoint", address}}}};
            REQUIRE(config.validate());
            CHECK_THROWS_AS(relay<spot_only>{config}, std::invalid_argument);
        }
    }

    TEST_CASE("Feed validation leaves subscription size limits to the exchange")
    {
        settings config;
        config.feed_handler.feeds[exchange::okx_spot] = {};
        config.instruments.back().symbol.name.assign(64 * 1024, 'X');
        REQUIRE(config.validate());
    }

    TEST_CASE("A configured exchange requires matching instruments before the assembly is built")
    {
        settings config;
        config.feed_handler.feeds[exchange::okx_spot] = {};
        config.instruments.pop_back();
        REQUIRE_FALSE(config.validate());
    }

    TEST_CASE("Only the selected feed maps and validates its own settings during construction")
    {
        init_logger(main_logger);
        settings config;
        auto& spot = config.feed_handler.feeds[exchange::okx_spot].config;
        std::string expected;

        SECTION("duplicate channel")
        {
            spot = {{"channels", {"custom", "books", "custom"}}};
            expected = "/channels: duplicate channel custom";
        }
        SECTION("empty subscription")
        {
            spot = {{"channels", nlohmann::json::array()}};
            expected = "/channels must be nonempty";
        }
        SECTION("late heartbeat")
        {
            spot = {{"connection", {{"heartbeat_sec", 30}}}};
            expected = "/connection/heartbeat_sec";
        }
        SECTION("wrong field type")
        {
            spot = {{"channels", 42}};
            expected = ": ";
        }
        REQUIRE(config.validate());
        CHECK_THROWS_WITH(relay<spot_only>{config}, Catch::Matchers::StartsWith("/feed_handler/okx_spot" + expected));
    }
} // namespace
