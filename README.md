# feed_handler

<!-- repo-description:begin -->
C++ components for handling market-data feeds in Nomisma applications. The project
depends on [`md` v0.1.0](https://github.com/nomisma-labs/md/tree/v0.1.0), which supplies
the `nom.md` module and the `nom::md` CMake target.
<!-- repo-description:end -->

The `nom.market` module provides `nom::exchange`, `nom::symbol`, and `nom::inst_id`.
Link `nom::market` and use `import nom.market;`. Installed consumers use
`find_package(feed_handler CONFIG REQUIRED)`.

`NOM_JCONFIG` fields of type `nom::exchange` and `nom::symbol` use JSON strings,
such as `"okx_perp"` and `"okx_perp.BTC-USDT-SWAP"`, respectively.

## Licensing

Project code uses the [Sustainable Use License 1.0](LICENSE). The shared build kit and the
scaffold files listed in [project_license.json](project_license.json) retain their
[MIT license](cmake/kit/LICENSE).

## Build

Install the tools listed in [docs/kit/build.md](docs/kit/build.md#toolchain), then:

```bash
git submodule update --init --recursive
./bootstrap.sh                   # fresh builds, tests and checks for every preset but release
cmake --workflow --preset dev    # configure, build and test one preset
```

Everyday commands, the presets and what bootstrap checks: [docs/kit/build.md](docs/kit/build.md).

## Docs

Agents start at [AGENTS.md](AGENTS.md), people at [docs/](docs/README.md). Adding a library, an
app, tests or a dependency: [docs/kit/howto.md](docs/kit/howto.md). Releases: [CHANGELOG.md](CHANGELOG.md).
