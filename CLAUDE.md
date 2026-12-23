# CLAUDE.md — esmeralda-nx

A native Nintendo Switch port of Pokémon Emerald (USA), built from the
pret/pokeemerald decompilation. It is our own implementation: no recompiler,
no CPU emulation, and no code from mstan/EmeraldRecomp, gbarecomp or recomp-ui.
Those projects, and the ports in `docs/PRIOR_ART.md`, are reference only.

## Rules

1. **ROM-gated.** The build refuses to run without the owner's ROM, USA sha1
   `f3ae0881…` (`third_party/pokeemerald/rom.sha1`). Never commit or share a
   ROM, a BIOS, a save, or an SD folder that contains one.
   Exception (owner, 2026-12-14): the NRO's icon is the official box art
   (`platform/switch/icon.jpg`), for the hbmenu entry and a HOME forwarder,
   in private builds and public releases alike.
2. **pret is pinned and untouched.** `third_party/pokeemerald` is a submodule.
   Port changes go in `platform/` or as patches applied at build time, so a
   pret bump stays a one-line diff.
3. **mGBA is the oracle.** pret builds a byte-identical ROM, so for the same
   inputs mGBA running the ROM is the expected output: frames, audio, saves.
   A difference is a port bug unless a hardware test says otherwise.
4. **Copy only permissive code, with attribution.** Allowed: the owner's dw3-switch, and MIT/BSD/zlib code,
   for example uehlbran's `platform/`. Not allowed: unlicensed, GPL or
   CC BY-NC-SA ports. See `docs/PRIOR_ART.md` §6.
5. **Saves stay in the GBA layout**, so they round-trip with mGBA and a cart.
6. **Switch access:** the owner's Switch is at `<switch-ip>`, with Sphaira
   FTP on port 5000, and it is read-only for logs. Pushing builds needs the
   owner's OK for each session.

## Layout

- `README.md`: what it is, install, build, credits, legal.
- `docs/NEXT.md`: the queue, the open items, the settled constraints and the gates before a merge.
- `docs/GOAL.md`: the goals G1-G7 and how each is gated.
- `docs/FEATURES.md`: the port's features (settings, controls, every QOL row), "Adding a setting".
- `docs/COMPANION.md`: the LAN companion app, as built.
- `docs/WIDESCREEN.md`: the 284-wide frames: field, sprites, battles, checks, gaps.
- `docs/NX_GAME.md`: the Switch build: SD layout, host layer, logs, profiles, Ryujinx runs, performance.
- `docs/DISTRIBUTION.md`: how the NRO carries no game content (D1-D5) and the leak check.
- `docs/RELEASES.md`: tags, the release workflow, what a release holds.
- `docs/DECISIONS.md`: settled decisions with their evidence. `docs/PATCHES.md`: the patch series. `docs/SAVE_LAYOUT.md`: the save converter.
- `docs/TRANSLATION.md`: the Portuguese (pt-BR) translation: approach, catalog, fonts, fit checker, waves (`translations/`, `tools/translation/`, patch 0110).
- `docs/PRIOR_ART.md`: existing ports, per-subsystem approaches, licenses.
- `docs/DW3_LESSONS.md`: what to copy or learn from the owner's dw3-switch (MIT, same owner, copying allowed).
- `docs/walkthrough/`: the Portuguese walkthrough. `docs/evidence/`: the pictures and logs the gates compare (`p1`, `g1`, `g3`, `menus`, `settings`), the snapshots checked against the schema (`companion/state-*.json`), the sheets `tools/check-saves.sh` (`g4`) and `tools/evidence/g7.sh` (`g7`) draw again for a look at `git diff`, and a few pictures per feature; `docs/evidence/d5/` is the history audit.
- `THIRD_PARTY.md`: copied code and its licenses.
