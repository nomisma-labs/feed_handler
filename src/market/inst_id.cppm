// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#include <fmt/ostream.h>

export module nom.market:inst_id;

import std;

export namespace nom
{
    struct inst_id
    {
        static constexpr auto invalid = std::numeric_limits<std::uint16_t>::max();

        std::uint16_t id{invalid};

        inst_id() = default;

        constexpr explicit inst_id(std::uint16_t value) noexcept : id(value)
        {
        }

        std::strong_ordering operator<=>(const inst_id&) const noexcept = default;

        constexpr explicit operator std::uint16_t() const noexcept
        {
            return id;
        }

        friend std::ostream& operator<<(std::ostream& os, const inst_id& instrument)
        {
            if (instrument.id == invalid)
                return os << "INVALID";
            return os << instrument.id;
        }
    };

    consteval inst_id operator""_iid(unsigned long long id)
    {
        if (id > inst_id::invalid)
            throw std::out_of_range("instrument ID exceeds 16 bits");
        return inst_id{static_cast<std::uint16_t>(id)};
    }

} // namespace nom

template <> struct fmt::formatter<nom::inst_id> : fmt::ostream_formatter
{
};
