// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

export module nom.feed_handler:deribit_feed_events;

import :native_feed;

export namespace nom::deribit
{
    using feed_data = nom::detail::native_feed_data<double>;
    namespace event = nom::detail::native_event;
    template <typename Traits> using ob_builder = nom::detail::native_ob_builder<Traits>;
} // namespace nom::deribit
