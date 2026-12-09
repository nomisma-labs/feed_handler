// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#include <base/util/enum.h>

export module nom.market:side;

import std;

export namespace nom
{
    NOM_ENUM(side, std::uint8_t, unknown, buy, sell)

    constexpr side operator!(side value) noexcept
    {
        switch (value)
        {
        case side::buy:
            return side::sell;
        case side::sell:
            return side::buy;
        default:
            return side::unknown;
        }
    }
} // namespace nom
