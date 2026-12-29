# Feed handler table of contents

<!-- SPDX-FileCopyrightText: 2026 Alexey Tkachenko -->
<!-- SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0 -->

## Overview and design

### [README.md](README.md)

- [Examples](README.md#examples)
- [Build](README.md#build)
- [Docs](README.md#docs)
- [Licensing](README.md#licensing)

### [docs/README.md](docs/README.md)

- [Design and workflows](docs/README.md#design-and-workflows)
- [Market model](docs/README.md#market-model)
- [Node reference](docs/README.md#node-reference)
- [Examples](docs/README.md#examples)
- [Build and development](docs/README.md#build-and-development)

### [docs/feed_handler/DESIGN.md](docs/feed_handler/DESIGN.md)

- [Instrument Store](docs/feed_handler/DESIGN.md#instrument-store)
- [Feed Sources](docs/feed_handler/DESIGN.md#feed-sources)
- [Venue-Specific Feed Processing](docs/feed_handler/DESIGN.md#venue-specific-feed-processing)
  - [Feed Parser](docs/feed_handler/DESIGN.md#feed-parser)
  - [Order Book Representation](docs/feed_handler/DESIGN.md#order-book-representation)
  - [Native Order Book Builder](docs/feed_handler/DESIGN.md#native-order-book-builder)
- [Common Feed Representation](docs/feed_handler/DESIGN.md#common-feed-representation)
  - [Simulation Order Book](docs/feed_handler/DESIGN.md#simulation-order-book)

## Market model

### [docs/feed_handler/market/DESIGN.md](docs/feed_handler/market/DESIGN.md)

- [Exchange](docs/feed_handler/market/DESIGN.md#exchange)
- [Symbol](docs/feed_handler/market/DESIGN.md#symbol)
- [Instrument](docs/feed_handler/market/DESIGN.md#instrument)
- [Instrument ID](docs/feed_handler/market/DESIGN.md#instrument-id)

### [docs/feed_handler/market/README.md](docs/feed_handler/market/README.md)

- [Configuration](docs/feed_handler/market/README.md#configuration)
- [Identity and lifetime](docs/feed_handler/market/README.md#identity-and-lifetime)
- [Price and quantity precision](docs/feed_handler/market/README.md#price-and-quantity-precision)

## Assembly and workflows

### [docs/feed_handler/README.md](docs/feed_handler/README.md)

- [Components](docs/feed_handler/README.md#components)
- [OKX feed handler](docs/feed_handler/README.md#okx-feed-handler)
- [Integration options](docs/feed_handler/README.md#integration-options)
- [Feed parser and OB builder workflow](docs/feed_handler/README.md#feed-parser-and-ob-builder-workflow)
  - [Decoding OKX market data](docs/feed_handler/README.md#decoding-okx-market-data)
  - [Building the native order book and publishing events](docs/feed_handler/README.md#building-the-native-order-book-and-publishing-events)
- [Simulation book](docs/feed_handler/README.md#simulation-book)

## Examples

### [apps/instrument_db/README.md](apps/instrument_db/README.md)

### [apps/live_feeder/README.md](apps/live_feeder/README.md)

- [Live assembly](apps/live_feeder/README.md#live-assembly)
- [Run the example](apps/live_feeder/README.md#run-the-example)
- [Select feeds and channels](apps/live_feeder/README.md#select-feeds-and-channels)
- [Using nom::feed_handler](apps/live_feeder/README.md#using-nomfeed_handler)
- [Receiving updates](apps/live_feeder/README.md#receiving-updates)

### [apps/okx/okx_feed_replay/README.md](apps/okx/okx_feed_replay/README.md)

- [Replay assembly](apps/okx/okx_feed_replay/README.md#replay-assembly)
- [Reading the output](apps/okx/okx_feed_replay/README.md#reading-the-output)
- [Run the sample captures](apps/okx/okx_feed_replay/README.md#run-the-sample-captures)
  - [Follow one snapshot](apps/okx/okx_feed_replay/README.md#follow-one-snapshot)

### [apps/deribit/deribit_feed_replay/README.md](apps/deribit/deribit_feed_replay/README.md)

- [Run](apps/deribit/deribit_feed_replay/README.md#run)
- [Deribit messages](apps/deribit/deribit_feed_replay/README.md#deribit-messages)

## Node reference

### [docs/feed_handler/instrument_store.md](docs/feed_handler/instrument_store.md)

- [Purpose](docs/feed_handler/instrument_store.md#purpose)
- [Configuration](docs/feed_handler/instrument_store.md#configuration)
- [Exposed context](docs/feed_handler/instrument_store.md#exposed-context)
- [Emitted events](docs/feed_handler/instrument_store.md#emitted-events)
- [Processed events](docs/feed_handler/instrument_store.md#processed-events)
- [Internal logic](docs/feed_handler/instrument_store.md#internal-logic)

### [docs/feed_handler/feed_handler.md](docs/feed_handler/feed_handler.md)

- [Purpose](docs/feed_handler/feed_handler.md#purpose)
- [Configuration](docs/feed_handler/feed_handler.md#configuration)
  - [Feed selection](docs/feed_handler/feed_handler.md#feed-selection)
  - [Validation](docs/feed_handler/feed_handler.md#validation)
- [Exposed context](docs/feed_handler/feed_handler.md#exposed-context)
- [Emitted events](docs/feed_handler/feed_handler.md#emitted-events)
- [Processed events](docs/feed_handler/feed_handler.md#processed-events)
- [Internal logic](docs/feed_handler/feed_handler.md#internal-logic)
  - [Live feeds](docs/feed_handler/feed_handler.md#live-feeds)
  - [Exchange-specific behavior](docs/feed_handler/feed_handler.md#exchange-specific-behavior)
  - [Multi-exchange replay](docs/feed_handler/feed_handler.md#multi-exchange-replay)

### [docs/feed_handler/file_feeder.md](docs/feed_handler/file_feeder.md)

- [Purpose](docs/feed_handler/file_feeder.md#purpose)
- [Configuration](docs/feed_handler/file_feeder.md#configuration)
- [Exposed context](docs/feed_handler/file_feeder.md#exposed-context)
- [Emitted events](docs/feed_handler/file_feeder.md#emitted-events)
- [Processed events](docs/feed_handler/file_feeder.md#processed-events)
- [Internal logic](docs/feed_handler/file_feeder.md#internal-logic)
  - [Capture input](docs/feed_handler/file_feeder.md#capture-input)
  - [Replay order](docs/feed_handler/file_feeder.md#replay-order)

### [docs/feed_handler/okx_feed_parser.md](docs/feed_handler/okx_feed_parser.md)

- [Purpose](docs/feed_handler/okx_feed_parser.md#purpose)
- [Configuration](docs/feed_handler/okx_feed_parser.md#configuration)
- [Exposed context](docs/feed_handler/okx_feed_parser.md#exposed-context)
- [Emitted events](docs/feed_handler/okx_feed_parser.md#emitted-events)
- [Processed events](docs/feed_handler/okx_feed_parser.md#processed-events)
- [Internal logic](docs/feed_handler/okx_feed_parser.md#internal-logic)

### [docs/feed_handler/okx_ob_builder.md](docs/feed_handler/okx_ob_builder.md)

- [Purpose](docs/feed_handler/okx_ob_builder.md#purpose)
- [Configuration](docs/feed_handler/okx_ob_builder.md#configuration)
- [Exposed context](docs/feed_handler/okx_ob_builder.md#exposed-context)
- [Emitted events](docs/feed_handler/okx_ob_builder.md#emitted-events)
- [Processed events](docs/feed_handler/okx_ob_builder.md#processed-events)
- [Internal logic](docs/feed_handler/okx_ob_builder.md#internal-logic)

### [docs/feed_handler/sim_ob_builder.md](docs/feed_handler/sim_ob_builder.md)

- [Purpose](docs/feed_handler/sim_ob_builder.md#purpose)
- [Configuration](docs/feed_handler/sim_ob_builder.md#configuration)
- [Exposed context](docs/feed_handler/sim_ob_builder.md#exposed-context)
- [Printing a book](docs/feed_handler/sim_ob_builder.md#printing-a-book)
- [Emitted events](docs/feed_handler/sim_ob_builder.md#emitted-events)
- [Processed events](docs/feed_handler/sim_ob_builder.md#processed-events)
- [Internal logic](docs/feed_handler/sim_ob_builder.md#internal-logic)

## Repository reference

### [CHANGELOG.md](CHANGELOG.md)

- [Unreleased](CHANGELOG.md#unreleased)
- [0.14.0 - 2026-12-24](CHANGELOG.md#0140---2026-12-24)
- [0.13.0 - 2026-12-24](CHANGELOG.md#0130---2026-12-24)
- [0.12.1 - 2026-12-24](CHANGELOG.md#0121---2026-12-24)
- [0.12.0 - 2026-12-24](CHANGELOG.md#0120---2026-12-24)
- [0.11.0 - 2026-12-24](CHANGELOG.md#0110---2026-12-24)
- [0.10.0 - 2026-12-24](CHANGELOG.md#0100---2026-12-24)
- [0.9.0 - 2026-12-24](CHANGELOG.md#090---2026-12-24)
- [0.8.0 - 2026-12-22](CHANGELOG.md#080---2026-12-22)
- [0.7.1 - 2026-12-20](CHANGELOG.md#071---2026-12-20)
- [0.7.0 - 2026-12-18](CHANGELOG.md#070---2026-12-18)
- [0.6.0 - 2026-12-17](CHANGELOG.md#060---2026-12-17)
- [0.5.0 - 2026-12-17](CHANGELOG.md#050---2026-12-17)
- [0.4.0 - 2026-12-17](CHANGELOG.md#040---2026-12-17)
- [0.3.0 - 2026-12-17](CHANGELOG.md#030---2026-12-17)
- [0.2.1 - 2026-12-16](CHANGELOG.md#021---2026-12-16)
- [0.1.2 - 2026-12-13](CHANGELOG.md#012---2026-12-13)
- [0.1.1 - 2026-12-13](CHANGELOG.md#011---2026-12-13)
- [0.1.0 - 2026-12-12](CHANGELOG.md#010---2026-12-12)

### [AGENTS.md](AGENTS.md)

### [CLAUDE.md](CLAUDE.md)

## Shared kit

### [docs/kit/README.md](docs/kit/README.md)

### [docs/kit/build.md](docs/kit/build.md)

- [Commands](docs/kit/build.md#commands)
- [Toolchain](docs/kit/build.md#toolchain)
- [Python environment](docs/kit/build.md#python-environment)
  - [Native Python wheels](docs/kit/build.md#native-python-wheels)
- [Presets](docs/kit/build.md#presets)
- [Selecting apps by preset](docs/kit/build.md#selecting-apps-by-preset)
- [compile_commands.json](docs/kit/build.md#compile_commandsjson)
- [The CMake kit](docs/kit/build.md#the-cmake-kit)
- [Dependencies](docs/kit/build.md#dependencies)
- [App configuration collection](docs/kit/build.md#app-configuration-collection)
- [Modules](docs/kit/build.md#modules)
- [Tests](docs/kit/build.md#tests)
- [Install and use](docs/kit/build.md#install-and-use)
- [Versioning](docs/kit/build.md#versioning)
- [Checks and CI](docs/kit/build.md#checks-and-ci)
- [Git hooks](docs/kit/build.md#git-hooks)

### [docs/kit/conventions.md](docs/kit/conventions.md)

- [C++ identifiers](docs/kit/conventions.md#c-identifiers)
- [Files, directories, includes, modules, tests](docs/kit/conventions.md#files-directories-includes-modules-tests)
- [CMake names](docs/kit/conventions.md#cmake-names)
- [Enforcement](docs/kit/conventions.md#enforcement)

### [docs/kit/howto.md](docs/kit/howto.md)

- [A library](docs/kit/howto.md#a-library)
- [A module](docs/kit/howto.md#a-module)
- [An app](docs/kit/howto.md#an-app)
- [A unit test suite](docs/kit/howto.md#a-unit-test-suite)
- [Library usage integration tests](docs/kit/howto.md#library-usage-integration-tests)
- [A Python package](docs/kit/howto.md#a-python-package)
- [A dependency](docs/kit/howto.md#a-dependency)
- [An experiment](docs/kit/howto.md#an-experiment)
- [A release](docs/kit/howto.md#a-release)

### [cmake/kit/README.md](cmake/kit/README.md)

### [tools/kit/README.md](tools/kit/README.md)

### [docs/kit/agents.md](docs/kit/agents.md)

- [Build and test](docs/kit/agents.md#build-and-test)
- [Layout](docs/kit/agents.md#layout)
- [Adding code](docs/kit/agents.md#adding-code)
- [Rules](docs/kit/agents.md#rules)

### [docs/kit/new_repo.md](docs/kit/new_repo.md)

- [How the feature works](docs/kit/new_repo.md#how-the-feature-works)
- [One-time setup](docs/kit/new_repo.md#one-time-setup)
- [Creating a repo](docs/kit/new_repo.md#creating-a-repo)
- [Licensing](docs/kit/new_repo.md#licensing)
  - [Test creation locally](docs/kit/new_repo.md#test-creation-locally)
- [Per-repo settings](docs/kit/new_repo.md#per-repo-settings)
- [Keeping repos in sync](docs/kit/new_repo.md#keeping-repos-in-sync)

### [tools/kit/licenses/README.md](tools/kit/licenses/README.md)

## Summary

A **feed handler** turns exchange messages into order books, tickers and trades.
The `nom::feed_handler` assembly node in
[src/feed_handler/feed_handler.cppm](src/feed_handler/feed_handler.cppm)
manages exchange feeds and presents their results to the application.
An application can also connect a source, parser and native book builder
directly, as in [apps/okx/okx_feed_replay/main.cpp](apps/okx/okx_feed_replay/main.cpp).

### Document summaries

- [README.md](README.md)
  introduces the project and its sample applications. Start here to choose an
  example and find the build instructions.
- [docs/README.md](docs/README.md)
  links to design decisions, workflows, market types, node references,
  runnable examples and development guides.
- [docs/feed_handler/DESIGN.md](docs/feed_handler/DESIGN.md)
  explains why sources identify instruments before parsing and why parsers and
  native builders work in pairs. It traces the trade-offs that determine where
  strategies first see exchange-independent events.
- [docs/feed_handler/market/DESIGN.md](docs/feed_handler/market/DESIGN.md)
  explains why symbols preserve native names and why instrument IDs are local
  to an application. The shared ID lets independent nodes index their own state
  without repeating a symbol lookup.
- [docs/feed_handler/market/README.md](docs/feed_handler/market/README.md)
  describes the C++ types and JSON fields for an instrument. Use it when
  defining trading parameters, retaining an instrument handle or formatting a level.
- [docs/feed_handler/README.md](docs/feed_handler/README.md)
  traces a live message or a capture record through the OKX parser and native
  builder. Follow the diagram to see which stages the two inputs share and how
  a simulation book can be reconstructed from the output.
- [apps/instrument_db/README.md](apps/instrument_db/README.md)
  shows how exchange parameters map to configuration fields and how to inspect
  the resulting instruments before the store assigns IDs.
- [apps/live_feeder/README.md](apps/live_feeder/README.md)
  shows how to configure subscriptions and place a consumer in the assembly.
  Use it to follow an update from a public connection to the consumer's callback.
- [apps/okx/okx_feed_replay/README.md](apps/okx/okx_feed_replay/README.md)
  follows a recorded snapshot from the raw message to the printed book.
  Use the sample to compare the native and simulated books after the same update.
- [apps/deribit/deribit_feed_replay/README.md](apps/deribit/deribit_feed_replay/README.md)
  shows how to run the same replay pattern with Deribit data. It explains how
  to spot a gap in book updates and interpret the quantities in each message.
- [docs/feed_handler/instrument_store.md](docs/feed_handler/instrument_store.md)
  describes how the store assigns IDs and owns instrument records. Use it to
  look up an instrument by symbol or ID and check how long a reference stays valid.
- [docs/feed_handler/feed_handler.md](docs/feed_handler/feed_handler.md)
  shows how the parent selects child feeds, shares native books and forwards
  platform events. It also explains how each exchange reports book changes.
- [docs/feed_handler/file_feeder.md](docs/feed_handler/file_feeder.md)
  describes how the feeder binds each capture stream to an instrument. Its
  ordering rules explain which record arrives next when timestamps coincide.
- [docs/feed_handler/okx_feed_parser.md](docs/feed_handler/okx_feed_parser.md)
  maps OKX messages to native notifications and identifies which fields the
  builder can read during each callback, including the lifetime of borrowed data.
- [docs/feed_handler/okx_ob_builder.md](docs/feed_handler/okx_ob_builder.md)
  describes how the builder applies snapshots and incremental updates. Use it
  to trace a native notification to a book change or a platform event.
- [docs/feed_handler/sim_ob_builder.md](docs/feed_handler/sim_ob_builder.md)
  shows how headers and level updates reconstruct the book seen by a strategy.
  It explains when a snapshot clears that book and when comparison with the
  native book is meaningful.
- [CHANGELOG.md](CHANGELOG.md)
  summarizes changes by release. Use it to check when an interface or behavior
  became available.
- [AGENTS.md](AGENTS.md)
  records the repository's rules for parsing, book updates and simulation events
  so coding agents preserve the event contract.
- [CLAUDE.md](CLAUDE.md)
  directs Claude to the same repository instructions so the rules have one source.
- [docs/kit/README.md](docs/kit/README.md)
  indexes the documentation shared across Nomisma repositories. Start here
  for build and contribution questions that apply to other projects too.
- [docs/kit/build.md](docs/kit/build.md)
  explains the build environment, presets, tests and installation. Use it to
  reproduce a build or diagnose a failed check.
- [docs/kit/conventions.md](docs/kit/conventions.md)
  sets out naming and layout rules so new code follows the repository conventions.
- [docs/kit/howto.md](docs/kit/howto.md)
  provides recipes for adding targets, tests and dependencies and for preparing a release.
- [cmake/kit/README.md](cmake/kit/README.md)
  describes the CMake helpers and their arguments. Consult it when declaring
  targets or exporting an installed package.
- [tools/kit/README.md](tools/kit/README.md)
  lists the checks, Git hooks and maintenance scripts so contributors can
  run the appropriate tool locally.
- [docs/kit/agents.md](docs/kit/agents.md)
  collects the common development rules that the repository's agent instructions import.
- [docs/kit/new_repo.md](docs/kit/new_repo.md)
  explains how maintainers create a project and keep its shared files in sync
  with the template.
- [tools/kit/licenses/README.md](tools/kit/licenses/README.md)
  explains how the template selects license notices and uses
  [tools/kit/licenses/LicenseRef-Sustainable-Use-1.0.txt](tools/kit/licenses/LicenseRef-Sustainable-Use-1.0.txt).
  [project_license.json](project_license.json) lists the scaffold files that retain
  [cmake/kit/LICENSE](cmake/kit/LICENSE) alongside the project [LICENSE](LICENSE).

## Proposed reading order

| Topic | Question to answer | Guides |
| --- | --- | --- |
| [Overview and design](#overview-and-design) | What does a feed handler do? Where does exchange-specific processing end? | [README.md](README.md), [docs/README.md](docs/README.md), [docs/feed_handler/DESIGN.md](docs/feed_handler/DESIGN.md) |
| [Market model](#market-model) | How do the source, builder and strategy identify an instrument? | [docs/feed_handler/market/DESIGN.md](docs/feed_handler/market/DESIGN.md), [docs/feed_handler/market/README.md](docs/feed_handler/market/README.md) |
| [Assembly and workflows](#assembly-and-workflows) | How does an application select feeds, share books and receive events? | [docs/feed_handler/README.md](docs/feed_handler/README.md), [docs/feed_handler/feed_handler.md](docs/feed_handler/feed_handler.md) |
| [Examples](#examples) | How can I inspect instruments, subscribe to a feed or replay a capture? | [apps/instrument_db/README.md](apps/instrument_db/README.md), [apps/live_feeder/README.md](apps/live_feeder/README.md), [apps/okx/okx_feed_replay/README.md](apps/okx/okx_feed_replay/README.md), [apps/deribit/deribit_feed_replay/README.md](apps/deribit/deribit_feed_replay/README.md) |
| [Node reference](#node-reference) | What does each node read, own and publish? | [docs/feed_handler/instrument_store.md](docs/feed_handler/instrument_store.md), [docs/feed_handler/feed_handler.md](docs/feed_handler/feed_handler.md), [docs/feed_handler/file_feeder.md](docs/feed_handler/file_feeder.md), [docs/feed_handler/okx_feed_parser.md](docs/feed_handler/okx_feed_parser.md), [docs/feed_handler/okx_ob_builder.md](docs/feed_handler/okx_ob_builder.md), [docs/feed_handler/sim_ob_builder.md](docs/feed_handler/sim_ob_builder.md) |

[Repository reference](#repository-reference) and the [shared kit](#shared-kit)
cover release history, development and build instructions.

## Proposed changes to the structure

- Link the module guide to [Feed selection](docs/feed_handler/feed_handler.md#feed-selection)
  and follow the data through [apps/live_feeder/main.cpp](apps/live_feeder/main.cpp),
  where each child subscribes to its exchange, and the simulator repository's
  `sim_feeder`, where one source merges capture streams and routes each record
  to a child. Keep commands and sample settings in the application guides.
- Link [Integration options](docs/feed_handler/README.md#integration-options)
  to [Multi-exchange replay](docs/feed_handler/feed_handler.md#multi-exchange-replay)
  to show how live and simulated feeds share parsers and native books.
