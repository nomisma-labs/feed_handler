// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

#include <fmt/format.h>
#include <json_config/config.h>

import std;
import nom.app;
import nom.assembly;
import nom.core;
import nom.feed_handler;
import nom.json_config;
import nom.market;
import nom.md;
import nom.sim_core;

namespace consumer
{
    struct market_config
    {
        nom::exchange venue{};
        nom::instrument instrument;

        std::expected<void, std::string> validate() const
        {
            if (instrument.symbol.exchange != venue)
                return std::unexpected("Instrument and venue must match");
            return {};
        }
    };
    NOM_JCONFIG(market_config, venue, instrument)

    template <typename Traits> struct native_observer
    {
        struct context_mixin
        {
            const nom::ob::order_book* updated_book{};

            nom::instrument_ptr feed_instrument() const
            {
                return nom::instrument_ptr{nom::ctx<Traits>(this).get_instrument(nom::inst_id{0})};
            }
        };

        void on_response(const nom::event::start_ob_snapshot&) const noexcept
        {
        }

        void on_response(const nom::event::start_ob_update&) const noexcept
        {
        }

        void on_response(const nom::event::finish_ob_update&)
        {
            auto& ctx = nom::ctx(this);
            ctx.updated_book = &ctx.curr_native_ob();
        }

        void on_response(const nom::event::ticker&) const
        {
        }

        void on_response(const nom::event::trade&) const
        {
        }
    };

    struct store_assembly : nom::assembly<store_assembly,
                                          nom::config_owner,
                                          nom::instrument_store,
                                          native_observer,
                                          nom::okx::ob_builder,
                                          nom::okx::feed_parser>
    {
        struct config
        {
            nom::cfg_vector<nom::instrument> instruments;

            std::expected<void, std::string> validate() const
            {
                return nom::validate_instruments(instruments);
            }
        };
    };

    template <template <typename> class Builder, typename Event>
    concept accepts = requires(Builder<store_assembly>& builder, const Event& event) { builder.on_response(event); };

    // Sharing a wire protocol or a snapshot format must not make native events interchangeable.
    static_assert(!accepts<nom::coinbase::ob_builder, nom::deribit::event::start_depth_update>);
    static_assert(!accepts<nom::deribit::ob_builder, nom::coinbase::event::level<nom::side::buy>>);
    static_assert(!accepts<nom::htx::ob_builder, nom::crypto_com::event::start_snapshot>);
    static_assert(!accepts<nom::crypto_com::ob_builder, nom::htx::event::level<nom::side::sell>>);

    template <typename Traits> struct sim_observer
    {
        struct context_mixin
        {
            const nom::ob::order_book* updated_book{};
            nom::clock::time_point received_at{};
            nom::clock::time_point delivered_at{};

            nom::instrument_ptr feed_instrument() const
            {
                return nom::instrument_ptr{nom::ctx<Traits>(this).get_instrument(nom::inst_id{0})};
            }

            nom::clock::time_point feed_recv_ts() const noexcept
            {
                return received_at;
            }
        };

        void on_response(const nom::event::finish_ob_update&)
        {
            auto& ctx = nom::ctx(this);
            ctx.updated_book = &ctx.curr_sim_ob();
            ctx.delivered_at = ctx.current_time();
        }
    };

    struct sim_assembly : nom::assembly<sim_assembly,
                                        nom::config_owner,
                                        nom::sim::time_service,
                                        nom::instrument_store,
                                        sim_observer,
                                        nom::sim::ob_builder,
                                        nom::sim::feed_delay_channel>
    {
        using config = store_assembly::config;

        struct custom_traits : nom::event_suppressors, nom::ob::builder_traits
        {
            static constexpr bool emit_ob_level_updates = true;
            using suppressed_responses = nom::type_list<nom::event::ticker, nom::event::trade>;
        };
    };
} // namespace consumer

static_assert(nom::to_exchange("okx_perp") == nom::exchange::okx_perp);
static_assert(!nom::instrument_ptr{}->is_valid());
static_assert(std::same_as<decltype(nom::ob::level::price), nom::ob::price>);
static_assert(std::same_as<decltype(nom::ob::level::qty), nom::ob::qty>);
static_assert(std::same_as<decltype(nom::event::trade::price), nom::ob::price>);
static_assert(std::same_as<decltype(nom::event::trade::qty), nom::ob::qty>);

int main(int argc, char** argv)
{
    const auto arguments = nom::jcfg::parse_config_arguments(argc, argv);
    auto loaded = nom::jcfg::load_config<consumer::market_config>(arguments.options);
    const consumer::store_assembly::config config{{loaded.value.instrument}};
    nom::relay<consumer::store_assembly> store(config);
    const auto& stored = store.ctx().get_instrument(loaded.value.instrument.symbol);
    if (stored.id != nom::inst_id{0} || &stored != &store.ctx().get_instrument(stored.id))
        return 1;
    store.respond(
        nom::event::market_data{{}, R"({"arg":{"channel":"books","instId":"BTC-USDT-SWAP"},"action":"snapshot",
        "data":[{"ts":"1","bids":[["164.25","1.5","0","1"]],"asks":[]}]})"});
    const auto& native_book = store.ctx().get_native_ob(stored.id);
    const auto& bids = native_book.side<nom::side::buy>();
    if (store.ctx().updated_book != &native_book || bids.size() != 1 ||
        static_cast<const nom::ob::level&>(bids.front()) !=
            nom::ob::level{nom::ob::price{16425, -2}, nom::ob::qty{15, -1}})
        return 1;
    store.respond(nom::event::market_data{{}, R"({"arg":{"channel":"books"},"action":"snapshot",
        "data":[{"ts":"2","bids":[],"asks":[]}]})"});
    if (!bids.empty())
        return 1;

    nom::relay<consumer::sim_assembly> sim(config);
    const auto updated_at = nom::clock::from_ts(123'456);
    sim.respond(nom::event::sim::started{updated_at - nom::clock::duration{1}});
    sim.ctx().received_at = updated_at;
    sim.respond(nom::event::start_ob_update{});
    sim.respond(nom::event::sim::ob_level_update<nom::side::sell>{{nom::ob::price{165}, nom::ob::qty{2}}});
    sim.respond(nom::event::finish_ob_update{});
    const auto& sim_book = sim.ctx().get_sim_ob(stored.id);
    sim.ctx().update_time(updated_at);
    if (sim.ctx().updated_book || !sim_book.asks.empty())
        return 1;
    const auto snapshot_at = updated_at + nom::clock::duration{1};
    sim.ctx().update_time(snapshot_at);
    if (sim.ctx().updated_book != &sim_book || sim_book.asks.size() != 1 || sim.ctx().delivered_at != updated_at)
        return 1;
    std::ostringstream ask_price;
    ask_price << nom::ob::fmt_decimal{sim_book.asks.front().price, sim_book.instr_ptr->format.price_places};
    if (ask_price.str() != "165.00")
        return 1;
    sim.ctx().received_at = snapshot_at;
    sim.respond(nom::event::start_ob_snapshot{});
    sim.respond(nom::event::finish_ob_update{});
    if (sim_book.asks.empty())
        return 1;
    sim.respond(nom::event::sim::finished{snapshot_at});
    if (!sim_book.asks.empty() || sim.ctx().delivered_at != snapshot_at)
        return 1;

    const nom::instrument_ptr contract{loaded.value.instrument};
    if (contract->is_valid() || loaded.value.venue != nom::exchange::okx_perp ||
        contract->symbol != nom::symbol{loaded.value.venue, "BTC-USDT-SWAP"})
        return 1;

    loaded.value.instrument.init(nom::inst_id{42});
    const nlohmann::json encoded = loaded.value;
    if (encoded != nom::jcfg::read_config(loaded.location))
        return 1;

    if (fmt::format("{}", contract) != "instrument_ptr{okx_perp.BTC-USDT-SWAP}")
        return 1;

    return fmt::format("{}", *contract) ==
                   "instrument{id=42 symbol=okx_perp.BTC-USDT-SWAP tick_size=0.25 lot_size=1 min_ord_size=2}"
               ? 0
               : 1;
}
