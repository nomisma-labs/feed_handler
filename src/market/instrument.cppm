// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#include <fmt/ostream.h>
#include <json_config/config.h>

export module nom.market:instrument;

import std;
import nom.json_config;
import :inst_id;
import :symbol;

export namespace nom
{
    struct instrument
    {
        inst_id id{};
        ::nom::symbol symbol{};
        cfg_double tick_size{};
        cfg_double lot_size{};
        cfg_double min_ord_size{};

        static const instrument invalid;

        constexpr std::strong_ordering operator<=>(const instrument& other) const noexcept
        {
            return id <=> other.id;
        }

        constexpr bool operator==(const instrument& other) const noexcept
        {
            return id == other.id;
        }

        constexpr bool is_valid() const noexcept
        {
            return id.id != inst_id::invalid;
        }

        friend std::ostream& operator<<(std::ostream& os, const instrument& value)
        {
            return os << "instrument{id=" << value.id << " symbol=" << value.symbol << " tick_size=" << value.tick_size
                      << " lot_size=" << value.lot_size << " min_ord_size=" << value.min_ord_size << '}';
        }
    };
    inline constexpr instrument instrument::invalid{};

    NOM_JCONFIG(instrument, symbol, tick_size, lot_size, min_ord_size)

    struct instrument_ptr : std::reference_wrapper<const instrument>
    {
        constexpr instrument_ptr() noexcept : instrument_ptr(instrument::invalid)
        {
        }

        constexpr explicit instrument_ptr(const instrument& value) noexcept : reference_wrapper(value)
        {
        }

        // Reject instrument rvalues to avoid a dangling reference to a temporary (e.g. instrument_ptr p{instrument{}}).
        // The handle itself is movable.
        explicit instrument_ptr(const instrument&&) = delete;

        constexpr const instrument& operator*() const noexcept
        {
            return get();
        }

        constexpr const instrument* operator->() const noexcept
        {
            return std::addressof(get());
        }

        constexpr std::strong_ordering operator<=>(const instrument_ptr& other) const noexcept
        {
            return get() <=> other.get();
        }

        constexpr bool operator==(const instrument_ptr& other) const noexcept
        {
            return get() == other.get();
        }

        friend std::ostream& operator<<(std::ostream& os, const instrument_ptr& ptr)
        {
            return os << "instrument_ptr{" << ptr->symbol << '}';
        }
    };
} // namespace nom

template <> struct fmt::formatter<nom::instrument> : fmt::ostream_formatter
{
};

template <> struct fmt::formatter<nom::instrument_ptr> : fmt::ostream_formatter
{
};
