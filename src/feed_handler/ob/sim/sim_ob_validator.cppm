// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

export module nom.feed_handler:sim_ob_validator;

import std;
import nom.core;
import nom.market;
import :ob_events;
import :order_book;

namespace nom::sim::detail
{
    [[noreturn]] void report_book_mismatch(const ob::order_book& native,
                                           const ob::order_book& sim,
                                           clock::time_point now)
    {
        std::ostringstream error;
        error << "Order book mismatch at " << clock::ts(now) << ": native " << native.instr_ptr->symbol << ", sim "
              << sim.instr_ptr->symbol;

        for (const auto book_side : {side::buy, side::sell})
        {
            const auto& expected = book_side == side::buy ? native.bids : native.asks;
            const auto& actual = book_side == side::buy ? sim.bids : sim.asks;
            const auto [left, right] = std::ranges::mismatch(expected, actual);
            if (left == expected.end() && right == actual.end())
                continue;

            error << ", " << (book_side == side::buy ? "bid" : "ask") << " level "
                  << std::distance(expected.begin(), left) + 1 << " native=";
            if (left == expected.end())
                error << "<end>";
            else
                error << *left;
            error << " sim=";
            if (right == actual.end())
                error << "<end>";
            else
                error << *right;
            break;
        }
        throw std::runtime_error(std::move(error).str());
    }
} // namespace nom::sim::detail

export namespace nom::sim
{
    template <typename Traits> struct ob_validator
    {
        void on_response(const event::finish_ob_update& finish)
        {
            const auto& ctx = nom::ctx(this);
            const auto& native = ctx.curr_native_ob();
            const auto& sim = ctx.curr_sim_ob();
            if (native != sim)
                detail::report_book_mismatch(native, sim, ctx.current_time());
            nom::relay<Traits>::pass_response(this, finish);
        }
    };
} // namespace nom::sim
