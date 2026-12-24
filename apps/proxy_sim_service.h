// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

#pragma once

import nom.core;

template <typename Traits> struct proxy_sim_service
{
    struct context_mixin
    {
        inline nom::clock::time_point current_time() const noexcept
        {
            return nom::ctx<Traits>(this).feed_recv_ts();
        }
    };
};
