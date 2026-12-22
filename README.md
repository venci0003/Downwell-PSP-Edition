# Downwell PSP Edition

***This is a fan project***

A generic GameMaker runtime in C for the PSP (pspdev). It reads a data pack converted from your own copy of Downwell's `data.win`.
No game content is stored here: `Downwell/`, `dump/`, `pack/`, the XMB art/music and all built EBOOTs are git-ignored.

- `psp/engine/` runtime (VM, renderer, audio, game-specific native fast paths), `psp/downwell/` PSP app
- `tools/` converters (UndertaleModCli scripts) and build scripts (`build_psp.sh`, `build_linux.sh`)
- `build/cull/` test and analysis scripts for the Linux headless harness

***Not affiliated with the game's creators or Sony.***

## Screenshots

Rendered by the project's headless test renderer (same game code and sideways portrait layout as the PSP build; not photos of the console).

| Hub | The well | Water area |
|---|---|---|
| ![hub](screenshots/01-hub.png) | ![well](screenshots/02-well.png) | ![water](screenshots/03-water-area.png) |

| Deep area | Final boss | Trophy banner |
|---|---|---|
| ![deep](screenshots/04-deep-area.png) | ![boss](screenshots/05-final-boss.png) | ![banner](screenshots/06-trophy-banner.png) |

| Records menu | Trophies page |
|---|---|
| ![records](screenshots/07-records-menu.png) | ![trophies](screenshots/08-trophies-page.png) |

## Release

`v1.0` (private release, see Releases): `Downwell/EBOOT.PBP` + `Downwell/pack/`. Copy the `Downwell` folder to `ms0:/PSP/GAME/` on a custom-firmware PSP. Hold the PSP sideways (D-pad end down); nub = move, D-pad = jump/shoot, L = pause. The release contains data converted from the owner's copy of the game, so it must stay private.
