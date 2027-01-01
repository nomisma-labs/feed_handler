// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#if defined(__GNUC__) && !defined(__clang__) && __GNUC__ == 16
// GCC 16 crashes in nonnull_arg_p when optimizing the imported snprintf wrapper.
#include <cstdio>
// nom.app supplies the io_context definition. Including it again duplicates Asio symbols on GCC 16.
#include <boost/asio/execution_context.hpp>
#else
#include <boost/asio/io_context.hpp>
#endif

export module nom.feed_handler:sim_pacer;

import std;
import nom.app;
import nom.asio_comm;
import nom.core;

namespace nom::sim::detail
{
    struct replay_pacer
    {
        using steady_clock = std::chrono::steady_clock;

        boost::asio::io_context io;
        nom::timer timer{io.get_executor(), "sim_feeder"};
        clock::time_point first_recv_ts;
        double run_speed;
        steady_clock::time_point wall_start = steady_clock::now();

        replay_pacer(clock::time_point first, double speed) : first_recv_ts(first), run_speed(speed)
        {
        }

        [[nodiscard]] clock::duration delay_until(clock::time_point recv_ts) const
        {
            // Use the same origin for every record so late wakeups do not shift later deadlines.
            using microseconds = std::chrono::duration<long double, std::micro>;
            const auto recorded_elapsed = microseconds{recv_ts.time_since_epoch()} - first_recv_ts.time_since_epoch();
            const auto wall_elapsed = microseconds{steady_clock::now() - wall_start};
            const auto remaining = recorded_elapsed / run_speed - wall_elapsed;
            if (remaining <= microseconds::zero())
                return clock::duration::zero();
            if (remaining >= clock::duration::max())
                throw std::overflow_error("Replay delay exceeds the timer range");
            return std::max(min_delay, std::chrono::ceil<clock::duration>(remaining));
        }

    private:
        // 15 ms is just under one frame at 60 Hz, letting nearby records share a timer wakeup during visual replay.
        static constexpr clock::duration min_delay = std::chrono::milliseconds{15};
    };
} // namespace nom::sim::detail
