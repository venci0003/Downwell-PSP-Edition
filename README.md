# Downwell PSP Edition (private)

A generic GameMaker runtime in C for the PSP (pspdev). It reads a data pack converted from your own copy of Downwell's `data.win`.
No game content is stored here: `Downwell/`, `dump/`, `pack/`, the XMB art/music and all built EBOOTs are git-ignored.

- `psp/engine/` runtime (VM, renderer, audio, game-specific native fast paths), `psp/downwell/` PSP app
- `tools/` converters (UndertaleModCli scripts) and build scripts (`build_psp.sh`, `build_linux.sh`)
- `build/cull/` test and analysis scripts for the Linux headless harness

Not affiliated with the game's creators or Sony.
