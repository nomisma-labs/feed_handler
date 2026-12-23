// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <json_config/config.h>

import std;
import nom.app;
import nom.asio_comm;
import nom.core;
import nom.feed_handler;
import nom.market;

namespace
{
    using namespace nom;

    struct settings
    {
        cfg_vector<instrument> instruments{
            {{}, symbol{"okx_perp.BTC-USDT-SWAP"}, {0.1}, {0.01}, {0.01}},
            {{}, symbol{"okx_spot.BTC-USDT"}, {0.1}, {1e-8}, {1e-5}},
        };
        feed_handler_config feed_handler;

        std::expected<void, std::string> validate() const
        {
            return feed_handler.validate(instruments);
        }
    };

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

    struct spot_only
        : assembly<spot_only, config_owner, asio_service, instrument_store, feed_handler, lifecycle_observer>
    {
        using config = settings;

        struct custom_traits : event_suppressors, feed_handler_traits
        {
            using supported_feeds = nom::supported_feeds<exchange::okx_spot>;
            using suppressed_requests = type_list<event::app_start, event::app_stop, event::app_health_check>;
            using suppressed_responses = type_list<event::app_failed>;
        };
    };

    // The log outlives the assembly, including when a feed constructor throws.
    struct feed_log
    {
        std::vector<exchange> initialized, started, checked, stopped, destroyed;
        std::vector<std::uintptr_t> addresses;
        std::optional<exchange> fail_on;
        std::function<void()> on_start;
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
        struct config : settings
        {
            feed_log& log;
        };

        struct custom_traits : event_suppressors, feed_handler_traits
        {
            using supported_feeds = probe_feeds<exchange::okx_perp, exchange::okx_spot>;
            using suppressed_requests = type_list<event::app_start, event::app_stop, event::app_health_check>;
        };
    };

    // A parent can provide registration without a file reader or a particular router type.
    template <typename Traits> struct registration_probe
    {
        struct context_mixin
        {
            void register_feed(exchange target, const auto&)
            {
                auto& log = nom::ctx<Traits>(this).cfg().log;
                if (log.fail_on == target)
                    throw std::runtime_error("registration failed");
                log.initialized.push_back(target);
            }
        };

        void on_response(const auto&)
        {
        }
    };

    struct sim_probe_app : assembly<sim_probe_app, config_owner, instrument_store, registration_probe, feed_handler>
    {
        using config = probe_app::config;

        struct custom_traits : event_suppressors, feed_handler_traits
        {
            using supported_feeds = sim_supported_feeds<exchange::okx_spot, exchange::okx_perp>;
            using suppressed_requests = type_list<event::app_start, event::app_stop>;
        };
    };

    TEST_CASE("Simulated children register once with the parent during construction")
    {
        feed_log log;
        sim_probe_app::config config{{}, log};
        config.feed_handler.feeds[exchange::okx_spot] = {};
        config.feed_handler.feeds[exchange::okx_perp] = {};

        SECTION("starting the same assembly again keeps its registrations")
        {
            relay<sim_probe_app> app(config);
            CHECK(log.initialized == std::vector{exchange::okx_spot, exchange::okx_perp});
            app.request(event::app_start{});
            app.request(event::app_stop{});
            app.request(event::app_start{});
            CHECK(log.initialized == std::vector{exchange::okx_spot, exchange::okx_perp});
        }
        SECTION("the second registration fails")
        {
            log.fail_on = exchange::okx_perp;
            CHECK_THROWS_WITH(relay<sim_probe_app>{config}, "registration failed");
            CHECK(log.initialized == std::vector{exchange::okx_spot});
        }
    }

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
