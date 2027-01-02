// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

#pragma once

import std;
import nom.core;
import nom.sim_core;

template <typename Traits> struct proxy_sim_service
{
    void on_response(const nom::event::sim::started& event) const
    {
        std::cout << nom::clock::ts(event.start_time) << " sim::started " << nom::clock::format_utc(event.start_time)
                  << '\n';
    }

    void on_response(const nom::event::sim::finished& event) const
    {
        std::cout << nom::clock::ts(event.end_time) << " sim::finished " << nom::clock::format_utc(event.end_time)
                  << '\n';
    }

    struct context_mixin
    {
        inline nom::clock::time_point current_time() const noexcept
        {
            return nom::ctx<Traits>(this).feed_recv_ts();
        }
    };
};
