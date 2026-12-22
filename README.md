# Downwell PSP Edition

***This is a fan project***

A fan-made, unofficial experiment: a generic GameMaker runtime written in C for the PlayStation Portable (pspdev), plus the tools that convert a game data file into a pack the PSP can read.

## Disclaimer

- **You must own Downwell.** This repository contains **no game content**: no code, graphics, music, sound or other assets of Downwell, and no converted game data. To use anything here you need your own legally obtained copy of the game and its `data.win`.
- This project is **not affiliated with, endorsed by or connected to** the creators or publishers of Downwell (Moppin / Devolver Digital), Sony, or YoYo Games.
- Downwell and its characters, art, music and code are the property of their respective owners. "PSP", "PlayStation" and "Sony" are trademarks of Sony. All other trademarks belong to their owners.
- Provided as is, for education and personal use with a copy of the game you own. Use at your own risk.
- If you are a rights holder and have a concern about this repository, please open an issue or contact the owner and it will be addressed promptly.

## What is here

- `psp/engine/` runtime: bytecode VM, renderer, audio mixer, save files, trophies, native fast paths
- `psp/downwell/` the PSP application
- `tools/` converters (UndertaleModCli scripts) and build scripts (`build_psp.sh`, `build_linux.sh`)
- `build/cull/` test and analysis scripts for the headless Linux test harness

Everything game-related (`Downwell/`, `dump/`, `pack/`, the XMB art and music, built EBOOTs) is git-ignored and is generated locally from your own copy.

## How it works (short)

1. The converter scripts read your own `data.win` (with UndertaleModCli) and write a `pack/` folder.
2. The C runtime, built with pspdev, loads that pack and runs the game's own scripts. Nothing in this repository replaces the game's content.
3. Copy the built `EBOOT.PBP` and your generated `pack/` folder to `PSP/GAME/<name>/` on a custom-firmware PSP.

Build outputs and converted data are for your own use and must not be shared.

## Controls (sideways play)

Hold the PSP sideways (D-pad end down). Nub = move, D-pad = jump/shoot, L = pause, Circle = back.
