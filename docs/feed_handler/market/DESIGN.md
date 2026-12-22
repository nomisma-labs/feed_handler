# Market Module - Design Rationale

<!-- SPDX-FileCopyrightText: 2026 Alexey Tkachenko -->
<!-- SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0 -->

The `nom.market` module provides a common foundation for processing market
data across different venues and feed types. It provides the means to
identify venues and instruments, describe their trading parameters, and
efficiently access instrument-specific data.

**The module preserves venue-specific naming conventions and imposes no
particular instrument classification or feed model.**

## Exchange

An `exchange` represents a trading venue. **The platform treats `okx_spot` and `okx_perp`
as separate venues even though OKX operates both.** Each venue defines a scope in which
instrument names are unique, without requiring a separate hierarchy of asset classes.

**Extension.** **The platform recognizes only venues in `NOM_MARKET_EXCHANGE_LIST`.**
Adding a venue starts with appending its name in `src/market/exchange.cppm` in the
`feed_handler` repository. Processing its feed requires additional work.

## Symbol

A `symbol` pairs a venue with the instrument's native name, as in `okx_spot.BTC-USDT`.
By definition, **the pair <exchange.symbol-name> uniquely identifies an instrument
across the platform,** even when different venues use the same instrument name.

The platform uses the native name as is, preserving case and separators. This
eliminates the need for separate internal names and mappings between them and
the names used by each venue.

Whether instruments traded on different venues are equivalent depends on the intended
trading logic. **The strategy is therefore responsible for matching such equivalent
instruments (e.g., for arbitrage).**

## Instrument

An `instrument` holds its symbol, local ID and three trading parameters. These are the
price increment (`tick_size`), quantity increment (`lot_size`) and minimum order size
(`min_ord_size`).

We add parameters as operations require them. This avoids the ongoing cost of fitting
every new listing into a comprehensive product classification.

**Extension.** An `instrument` should hold all the parameters required by the
applications that use it. As application requirements evolve, the set of
parameters will grow accordingly. The extension mechanism remains an open
design question. One possible approach is to accommodate application-specific
properties through a key-value map.

## Instrument ID

An `inst_id` is a flat, zero-based index local to an application instance
and shared across the entire processing pipeline. **Its primary purpose is
to enable efficient selection of instrument-specific data at each stage
of processing.**

Each node maintains its own instrument-specific data in a vector indexed
by `inst_id`. Once the current instrument is established at the beginning
of the pipeline, every subsequent node can access its corresponding data
by direct indexing, without repeated symbol lookups. Order books, simulation
order books, ledgers and other instrument-specific structures can all follow
the same pattern.

**Keeping IDs local to the application ensures that the index space is dense.**
An application working with N instruments needs only N entries in each
vector, regardless of the total number of instruments supported by the
platform.

An alternative would be to colocate all data associated with an instrument
in a single structure. While potentially beneficial for memory locality,
this approach introduces a common data layout that depends on the
requirements of all participating components.

A shared index provides a compromise between efficient data access and
component independence. Each node retains ownership of its data and
control over its internal representation.

In [live_feeder](../../../apps/okx/live_feeder/README.md) and
[okx_feed_replay](../../../apps/okx/okx_feed_replay/README.md), `instrument_store`
assigns IDs in configuration order. Spot and perpetual instruments share one ID
space even when their updates arrive over separate connections.
