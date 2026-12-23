// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <json_config/config.h>

#include "../feed_handler_fixture.h"

import std;
import nom.app;
import nom.core;
import nom.feed_handler;
import nom.market;
import nom.sim_feed_handler;

namespace
{
    using namespace nom;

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
        using config = probe_config;

        struct custom_traits : event_suppressors, feed_handler_traits
        {
            using supported_feeds = sim_supported_feeds<exchange::okx_spot, exchange::okx_perp>;
            using suppressed_requests = type_list<event::app_start, event::app_stop>;
        };
    };

    TEST_CASE("Simulated children register once with the parent during construction")
    {
        init_logger(main_logger);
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
} // namespace
