# Feed handler documentation

<!-- SPDX-FileCopyrightText: 2026 Alexey Tkachenko -->
<!-- SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0 -->

A **feed handler** turns exchange messages into order books, tickers and trades.
The [nom::feed_handler](src/feed_handler/feed_handler.cppm) assembly node manages
exchange feeds and presents their results to the application. An application can
also build a feed handler by connecting a source, parser and native book builder
directly, as [okx_feed_replay](apps/okx/okx_feed_replay/main.cpp) does.

## Proposed reading order

| Topic | Question to answer | Guides on master |
| --- | --- | --- |
| [Overview and design](#overview-and-design) | What does a feed handler do? Where does exchange-specific processing end? | [Introduction](README.md), [documentation index](docs/README.md), [design rationale](docs/feed_handler/DESIGN.md) |
| [Market model](#market-model) | How do the source, builder and strategy identify an instrument? | [Market rationale](docs/feed_handler/market/DESIGN.md), [market types](docs/feed_handler/market/README.md) |
| [Assembly and workflows](#assembly-and-workflows) | How does an application select feeds, share books and receive events? | [Feed handler module](docs/feed_handler/README.md) |
| [Examples](#examples) | How can I inspect instruments, subscribe to a feed or replay a capture? | [instrument_db](apps/instrument_db/README.md), [live_feeder](apps/okx/live_feeder/README.md), [OKX replay](apps/okx/okx_feed_replay/README.md), [Deribit replay](apps/deribit/deribit_feed_replay/README.md) |
| [Node reference](#node-reference) | What does each node read, own and publish? | [Instrument store](src/feed_handler/instrument_store.md), [file feeder](src/feed_handler/sim/file_feeder.md), [OKX parser](src/feed_handler/okx/okx_feed_parser.md), [native builder](src/feed_handler/okx/okx_ob_builder.md), [simulation builder](src/feed_handler/ob/sim/sim_ob_builder.md) |

The [working notes](#working-notes) record alternatives and implementation findings.
[Repository reference](#repository-reference) and the [shared kit](#shared-kit)
cover release history, development and build instructions.

## Proposed changes to the structure

- Move [Feed Selection](docs/feed_handler/DESIGN.md#feed-selection) from the
  design rationale to the [module guide](docs/feed_handler/README.md). The
  rationale should explain why each exchange has its own parser and native
  builder. The module guide should explain how `supported_feeds` determines
  which feeds an application can run and how configuration selects the active ones.
- Introduce the parent and child assemblies once in the module guide. Then
  follow the data through [live_feeder](apps/okx/live_feeder/main.cpp), where
  each child subscribes to its exchange, and [sim_feeder](apps/sim_feeder/main.cpp),
  where one source merges capture streams and routes each record to a child.
  Keep commands and sample settings in the application guides.
- Give multi-exchange replay a place alongside the live workflow. The root
  README still lists it under [Future work](README.md#future-work).
  The [proposal](docs/sim_feed_handler_proposal.md) explains the alternatives,
  and the [journal](feedhandller_wip.md#multi-exchange-simulation) describes
  the implementation. There is no dedicated guide to `sim_feeder` on `master`.

## Current table of contents

The outline groups the documents on `master` at `6882e9e` by topic. Within each
document, the links preserve the existing headings, order and nesting.

### Overview and design

#### [Feed Handler](README.md)

Introduces the project and its sample applications. Start here to choose an
example and find the build instructions.

- [Examples](README.md#examples)
- [Future work](README.md#future-work)
- [Licensing](README.md#licensing)
- [Build](README.md#build)
- [Docs](README.md#docs)

#### [Documentation](docs/README.md)

Points readers to the feed handler, market types and shared development guides.

#### [Feed Handler - Design Rationale](docs/feed_handler/DESIGN.md)

Explains why sources identify instruments before parsing and why parsers and
native builders work in pairs. It traces the trade-offs that determine where
strategies first see exchange-independent events.

- [Feed Selection](docs/feed_handler/DESIGN.md#feed-selection)
- [Instrument Store](docs/feed_handler/DESIGN.md#instrument-store)
- [Feed Sources](docs/feed_handler/DESIGN.md#feed-sources)
- [Venue-Specific Feed Processing](docs/feed_handler/DESIGN.md#venue-specific-feed-processing)
  - [Feed Parser](docs/feed_handler/DESIGN.md#feed-parser)
  - [Order Book Representation](docs/feed_handler/DESIGN.md#order-book-representation)
  - [OKX Order Book Builder](docs/feed_handler/DESIGN.md#okx-order-book-builder)
- [Common Feed Representation](docs/feed_handler/DESIGN.md#common-feed-representation)
  - [Simulation Order Book](docs/feed_handler/DESIGN.md#simulation-order-book)

### Market model

#### [Market Module - Design Rationale](docs/feed_handler/market/DESIGN.md)

Explains why symbols preserve native names and why instrument IDs are local
to an application. The shared ID lets independent nodes index their own state
without repeating a symbol lookup.

- [Exchange](docs/feed_handler/market/DESIGN.md#exchange)
- [Symbol](docs/feed_handler/market/DESIGN.md#symbol)
- [Instrument](docs/feed_handler/market/DESIGN.md#instrument)
- [Instrument ID](docs/feed_handler/market/DESIGN.md#instrument-id)

#### [Market foundation types](docs/feed_handler/market/README.md)

Describes the C++ types and JSON fields for an instrument. Use it when
defining trading parameters, retaining an instrument handle or formatting a level.

- [Configuration](docs/feed_handler/market/README.md#configuration)
- [Identity and lifetime](docs/feed_handler/market/README.md#identity-and-lifetime)
- [Price and quantity precision](docs/feed_handler/market/README.md#price-and-quantity-precision)

### Assembly and workflows

#### [Feed handler module](docs/feed_handler/README.md)

Traces a live message or a capture record through the OKX parser and native
builder. Follow the diagram to see which stages the two inputs share and how
a simulation book can be reconstructed from the output.

- [Components](docs/feed_handler/README.md#components)
  - [OKX feed handler](docs/feed_handler/README.md#okx-feed-handler)
- [Live feed workflow](docs/feed_handler/README.md#live-feed-workflow)
- [Feed replay workflow](docs/feed_handler/README.md#feed-replay-workflow)
- [Feed parser and OB builder workflow](docs/feed_handler/README.md#feed-parser-and-ob-builder-workflow)
  - [Decoding OKX market data](docs/feed_handler/README.md#decoding-okx-market-data)
  - [Building the native order book and publishing events](docs/feed_handler/README.md#building-the-native-order-book-and-publishing-events)
- [Simulation book](docs/feed_handler/README.md#simulation-book)

### Examples

#### [instrument_db](apps/instrument_db/README.md)

Shows how exchange parameters map to configuration fields and how to inspect
the resulting instruments before the store assigns IDs.

#### [live_feeder](apps/okx/live_feeder/README.md)

Shows how to configure subscriptions and place a consumer in the assembly.
Use it to follow an update from a public connection to the consumer's callback.

- [Run the example](apps/okx/live_feeder/README.md#run-the-example)
- [Select feeds and channels](apps/okx/live_feeder/README.md#select-feeds-and-channels)
- [Using nom::feed_handler](apps/okx/live_feeder/README.md#using-nomfeed_handler)
- [Receiving updates](apps/okx/live_feeder/README.md#receiving-updates)

#### [okx_feed_replay](apps/okx/okx_feed_replay/README.md)

Follows a recorded snapshot from the raw message to the printed book.
Use the sample to compare the native and simulated books after the same update.

- [Run the sample captures](apps/okx/okx_feed_replay/README.md#run-the-sample-captures)
  - [Follow one snapshot](apps/okx/okx_feed_replay/README.md#follow-one-snapshot)

#### [deribit_feed_replay](apps/deribit/deribit_feed_replay/README.md)

Shows how to run the same replay pattern with Deribit data. It explains how
to spot a gap in book updates and interpret the quantities in each message.

- [Run](apps/deribit/deribit_feed_replay/README.md#run)
- [Deribit messages](apps/deribit/deribit_feed_replay/README.md#deribit-messages)

### Node reference

#### [nom::instrument_store](src/feed_handler/instrument_store.md)

Describes how the store assigns IDs and owns instrument records. Use it to
look up an instrument by symbol or ID and check how long a reference stays valid.

- [Purpose](src/feed_handler/instrument_store.md#purpose)
- [Configuration](src/feed_handler/instrument_store.md#configuration)
- [Exposed context](src/feed_handler/instrument_store.md#exposed-context)
- [Emitted events](src/feed_handler/instrument_store.md#emitted-events)
- [Processed events](src/feed_handler/instrument_store.md#processed-events)
- [Internal logic](src/feed_handler/instrument_store.md#internal-logic)

#### [nom::file_feeder](src/feed_handler/sim/file_feeder.md)

Describes how the feeder binds each capture stream to an instrument. Its
ordering rules explain which record arrives next when timestamps coincide.

- [Purpose](src/feed_handler/sim/file_feeder.md#purpose)
- [Configuration](src/feed_handler/sim/file_feeder.md#configuration)
- [Exposed context](src/feed_handler/sim/file_feeder.md#exposed-context)
- [Emitted events](src/feed_handler/sim/file_feeder.md#emitted-events)
- [Processed events](src/feed_handler/sim/file_feeder.md#processed-events)
- [Internal logic](src/feed_handler/sim/file_feeder.md#internal-logic)
  - [Capture input](src/feed_handler/sim/file_feeder.md#capture-input)
  - [Replay order](src/feed_handler/sim/file_feeder.md#replay-order)

#### [nom::okx::feed_parser](src/feed_handler/okx/okx_feed_parser.md)

Maps OKX messages to native notifications and identifies which fields the
builder can read during each callback, including the lifetime of borrowed data.

- [Purpose](src/feed_handler/okx/okx_feed_parser.md#purpose)
- [Configuration](src/feed_handler/okx/okx_feed_parser.md#configuration)
- [Exposed context](src/feed_handler/okx/okx_feed_parser.md#exposed-context)
- [Emitted events](src/feed_handler/okx/okx_feed_parser.md#emitted-events)
- [Processed events](src/feed_handler/okx/okx_feed_parser.md#processed-events)
- [Internal logic](src/feed_handler/okx/okx_feed_parser.md#internal-logic)

#### [nom::okx::ob_builder](src/feed_handler/okx/okx_ob_builder.md)

Describes how the builder applies snapshots and incremental updates. Use it
to trace a native notification to a book change or a platform event.

- [Purpose](src/feed_handler/okx/okx_ob_builder.md#purpose)
- [Configuration](src/feed_handler/okx/okx_ob_builder.md#configuration)
- [Exposed context](src/feed_handler/okx/okx_ob_builder.md#exposed-context)
- [Emitted events](src/feed_handler/okx/okx_ob_builder.md#emitted-events)
- [Processed events](src/feed_handler/okx/okx_ob_builder.md#processed-events)
- [Internal logic](src/feed_handler/okx/okx_ob_builder.md#internal-logic)

#### [nom::ob::sim_ob_builder](src/feed_handler/ob/sim/sim_ob_builder.md)

Shows how headers and level updates reconstruct the book seen by a strategy.
It explains when a snapshot clears that book and when comparison with the
native book is meaningful.

- [Purpose](src/feed_handler/ob/sim/sim_ob_builder.md#purpose)
- [Configuration](src/feed_handler/ob/sim/sim_ob_builder.md#configuration)
- [Exposed context](src/feed_handler/ob/sim/sim_ob_builder.md#exposed-context)
- [Printing a book](src/feed_handler/ob/sim/sim_ob_builder.md#printing-a-book)
- [Emitted events](src/feed_handler/ob/sim/sim_ob_builder.md#emitted-events)
- [Processed events](src/feed_handler/ob/sim/sim_ob_builder.md#processed-events)
- [Internal logic](src/feed_handler/ob/sim/sim_ob_builder.md#internal-logic)

### Working notes

#### [Proposal for replaying multiple exchanges in one simulation](docs/sim_feed_handler_proposal.md)

Compares routing by type in one assembly with registering child feeds.
It explains the reasoning behind the second approach, used in
[sim_feeder](apps/sim_feeder/main.cpp).

- [Option 1 — Route by type in one assembly](docs/sim_feed_handler_proposal.md#option-1--route-by-type-in-one-assembly)
- [Option 2 — Register child feeds with one replay source](docs/sim_feed_handler_proposal.md#option-2--register-child-feeds-with-one-replay-source)
- [Recommendation for review](docs/sim_feed_handler_proposal.md#recommendation-for-review)

#### [Feed handler journal](feedhandller_wip.md)

Records exchange-specific behavior, replay checks and live profiles. Its
multi-exchange simulation section describes the implemented routing and
configuration rules that were still open in the proposal.

- [Native order books](feedhandller_wip.md#native-order-books)
- [Crypto.com](feedhandller_wip.md#cryptocom)
- [HTX](feedhandller_wip.md#htx)
- [Coinbase](feedhandller_wip.md#coinbase)
- [Replay applications](feedhandller_wip.md#replay-applications)
- [Multi-exchange simulation](feedhandller_wip.md#multi-exchange-simulation)
- [Live profiles](feedhandller_wip.md#live-profiles)
- [Verification](feedhandller_wip.md#verification)

### Repository reference

#### [Changelog](CHANGELOG.md)

Summarizes changes by release. Use it to check when an interface or behavior
became available.

- [Unreleased](CHANGELOG.md#unreleased)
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

#### [AGENTS.md](AGENTS.md)

Records the repository's rules for parsing, book updates and simulation events
so coding agents preserve the event contract.

#### [CLAUDE.md](CLAUDE.md)

Directs Claude to the same repository instructions so the rules have one source.

### Shared kit

#### [Shared docs](docs/kit/README.md)

Indexes the documentation shared across Nomisma repositories. Start here
for build and contribution questions that apply to other projects too.

#### [Build](docs/kit/build.md)

Explains the build environment, presets, tests and installation. Use it to
reproduce a build or diagnose a failed check.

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

#### [Conventions](docs/kit/conventions.md)

Sets out naming and layout rules so new code follows the repository conventions.

- [C++ identifiers](docs/kit/conventions.md#c-identifiers)
- [Files, directories, includes, modules, tests](docs/kit/conventions.md#files-directories-includes-modules-tests)
- [CMake names](docs/kit/conventions.md#cmake-names)
- [Enforcement](docs/kit/conventions.md#enforcement)

#### [How to add code](docs/kit/howto.md)

Provides recipes for adding targets, tests and dependencies and for preparing a release.

- [A library](docs/kit/howto.md#a-library)
- [A module](docs/kit/howto.md#a-module)
- [An app](docs/kit/howto.md#an-app)
- [A unit test suite](docs/kit/howto.md#a-unit-test-suite)
- [Library usage integration tests](docs/kit/howto.md#library-usage-integration-tests)
- [A Python package](docs/kit/howto.md#a-python-package)
- [A dependency](docs/kit/howto.md#a-dependency)
- [An experiment](docs/kit/howto.md#an-experiment)
- [A release](docs/kit/howto.md#a-release)

#### [CMake kit](cmake/kit/README.md)

Describes the CMake helpers and their arguments. Consult it when declaring
targets or exporting an installed package.

#### [tools/kit](tools/kit/README.md)

Lists the checks, Git hooks and maintenance scripts so contributors can
run the appropriate tool locally.

#### [Agent rules](docs/kit/agents.md)

Collects the common development rules that the repository's agent instructions import.

- [Build and test](docs/kit/agents.md#build-and-test)
- [Layout](docs/kit/agents.md#layout)
- [Adding code](docs/kit/agents.md#adding-code)
- [Rules](docs/kit/agents.md#rules)

#### [New repos from the template](docs/kit/new_repo.md)

Explains how maintainers create a project and keep its shared files in sync
with the template.

- [How the feature works](docs/kit/new_repo.md#how-the-feature-works)
- [One-time setup](docs/kit/new_repo.md#one-time-setup)
- [Creating a repo](docs/kit/new_repo.md#creating-a-repo)
- [Licensing](docs/kit/new_repo.md#licensing)
  - [Test creation locally](docs/kit/new_repo.md#test-creation-locally)
- [Per-repo settings](docs/kit/new_repo.md#per-repo-settings)
- [Keeping repos in sync](docs/kit/new_repo.md#keeping-repos-in-sync)

#### [License choices](tools/kit/licenses/README.md)

Explains how the template uses its [license text](tools/kit/licenses/LicenseRef-Sustainable-Use-1.0.txt)
and selects notices. The [project policy](project_license.json) lists the
scaffold files that retain the [kit license](cmake/kit/LICENSE) alongside
the [project license](LICENSE).
