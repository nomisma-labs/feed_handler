// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

#pragma once

import std;
import nom.core;
import nom.market;
import nom.md;

template <typename Traits> struct md_printer
{
    void on_response(const nom::event::market_data& event)
    {
        std::cout << nom::clock::ts(event.recv_ts) << ' ' << nom::ctx(this).feed_instrument()->symbol << ' '
                  << event.payload << '\n';
        nom::relay<Traits>::pass_response(this, event);
    }
};
