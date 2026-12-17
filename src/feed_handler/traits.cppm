// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

export module nom.feed_handler:traits;

export namespace nom
{
    // Marks the first notification of a logical feed event.
    struct distinct_event_tag
    {
    };

    namespace ob
    {
        struct builder_traits
        {
            static constexpr bool emit_sim_ob_update_events = false;
        };
    } // namespace ob
} // namespace nom
