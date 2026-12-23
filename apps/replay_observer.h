// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

#pragma once

import std;
import nom.core;
import nom.feed_handler;

template <typename Traits> struct replay_observer
{
    void on_response(const nom::event::sim::feed_started& event) const noexcept
    {
        std::cout << nom::clock::ts(event.start_time) << " feed_started " << nom::clock::format_utc(event.start_time)
                  << std::endl;
    }

    void on_response(const nom::event::sim::feed_finished& event) const noexcept
    {
        std::cout << nom::clock::ts(event.last_recv_ts) << " feed_finished "
                  << nom::clock::format_utc(event.last_recv_ts) << std::endl;
    }
};
