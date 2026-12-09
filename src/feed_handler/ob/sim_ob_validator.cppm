// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

export module nom.feed_handler:sim_ob_validator;

import std;
import nom.core;
import nom.market;
import :ob_events;
import :order_book;

namespace nom::ob::detail
{
    [[noreturn]] void report_book_mismatch(const order_book& native, const order_book& sim)
    {
        std::ostringstream error;
        error.precision(std::numeric_limits<price>::max_digits10);
        error << "Order book mismatch: native " << native.instr_ptr->symbol << " at " << clock::ts(native.ts)
              << ", sim " << sim.instr_ptr->symbol << " at " << clock::ts(sim.ts);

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
} // namespace nom::ob::detail

export namespace nom::ob
{
    template <typename Traits> struct sim_ob_validator
    {
        void on_response(const event::finish_ob_update& finish)
        {
            const auto& context = nom::ctx(this);
            const auto& native = context.curr_native_ob();
            const auto& sim = context.curr_sim_ob();
            if (native.ts != sim.ts || native != sim)
                detail::report_book_mismatch(native, sim);
            nom::relay<Traits>::pass_response(this, finish);
        }
    };
} // namespace nom::ob
