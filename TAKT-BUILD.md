# TAKT build branch

TAKT, a generative MIDI sequencer firmware for the M-VAVE FM-1, built on Hortator / Felucca (GPL-3.0).
Pushing this branch runs `.github/workflows/takt.yml`: it downloads JieLi's Linux toolchain, builds
`takt-<version>-UNTESTED.fwsc` and its one-file web installer, and puts them on the `takt-out` branch.

- Source: `firmware/takt/` (the sequencer, panel, tuner), `web/takt/` (simulator and installer pages), `tests/takt/`.
- `ci/sdk/`: three files of JieLi's AC79 SDK V1.2.1 (Apache-2.0) the package format needs; `ci/ota.bin`: the pinned update loader.
- Untested on hardware: install at your own risk; flash M-VAVE's official firmware to go back.
