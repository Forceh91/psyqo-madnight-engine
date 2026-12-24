![Tests](https://github.com/Forceh91/psyqo-madnight-engine/actions/workflows/build.yml/badge.svg)

> [!NOTE]
> AI usage in this repository has been limited to tooling, documentation generation, and unit testing. AI was **not** used to author any engine code. However, AI assistance was used to refactor existing logic and implement fixes for minor bugs and logic issues. All AI-generated changes went through the issue tracker and were reviewed and approved before being merged, and were submitted under @RixNobis.

# Madnight Engine (psyqo)

TLDR: Use the engine to make a game however you want, I don't care. It can be free or commerical, either is fine. All that you need to do is open source any changes that you make to the engine, as outlined in the [LICENSE](./LICENSE) in the file.

## Disclaimer

This engine is is an **ALPHA state**, however it is at the point where you should be able to at least get some form of 3D game working with it. My unreleased tech demo of [Supermarket Sweep](https://discord.com/channels/642647820683444236/1485343661439848508) runs off of it. Pull requests with fixes and improvements are more than welcome!

## Getting Started

This engine is just a library that links into your game code, so you'll create a new git repository with the engine (and its `nugget` submodule) added as a submodule, then scaffold your game code on top of it.

For the full walkthrough — toolchain setup, adding the submodule, scaffolding your game, building, and running it in an emulator — see [`getting-started/README.md`](./getting-started/README.md).

The full documentation is at [forceh91.github.io/psyqo-madnight-engine](https://forceh91.github.io/psyqo-madnight-engine/). If you are updating from an older version, start with [Updating the Engine](https://forceh91.github.io/psyqo-madnight-engine/getting-started/updating-the-engine).

### Asset Usage

If you wish to dynamically load assets rather than having them hardcoded as header files or whatever then you will need to take a look at pcsx-redux's [authoring tool](https://github.com/grumpycoders/pcsx-redux/tree/main/tools/authoring).

In the `cdrom` directory you will see an example [toc.json](./cdrom/toc.json) that you can pass into the authoring tool to generate your ISO.

## Credits

Huge thank you to the following for their involvement in getting this engine started and understanding so much about psyqo; along with the PS1 and its hardware.

- [PSX.Dev Discord](https://discord.gg/QByKPpH)
- [Nicolas Noble](https://github.com/nicolasnoble)

Also shout-out to Quilt for providing the models and textures for the unreleased tech demo of [Supermarket Sweep](https://discord.com/channels/642647820683444236/1485343661439848508) which is what has pushed engine development forward!

- [Quilt](https://github.com/MrQuetch)
