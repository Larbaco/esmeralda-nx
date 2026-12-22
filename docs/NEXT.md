# Next

What is open. How the shipped features behave is in `docs/FEATURES.md` and
`docs/COMPANION.md`; the goals' pass criteria are in `docs/GOAL.md`.

## The queue, in order

1. **The owner's OLED test of companion v2.0** (`docs/COMPANION.md`, "The owner's OLED checklists").
2. **The map zoom-out**, in the PokeDaisy style: a wider view of the overworld.
   The reference still has to be studied when this starts.
3. **Companion v2.1:** the party menu from the phone (switching), an A button
   for prompts the game's scripts name (level-up, learn move, next POKéMON),
   and route names on the map.
4. **Companion v2.2:** the local area map with a fog of war. It waits for the
   zoom-out, because the fog follows the camera.

Releases go out from `main` as features land (`docs/RELEASES.md`).

## Open items

- **Translation:** a native speaker has to review the pt-BR text, and the
  artwork that contains English words is still English.
- **Link battles in widescreen** are untested; they need a link cable or a
  wireless adapter.
- **The companion's frame cost with a phone paired** was above its budget in
  Ryujinx (`companion_ms` p99 0.84 to 1.04 ms against 0.45; the frame time's
  p99 +0.13 ms paired and idle, +0.30 ms with ten commands a second, over
  v1.1's). G2's 17.5 ms holds and the likely cause is Ryujinx translating
  code on first use, but only the console's `frames.csv` settles it.
- **Not verified on a console:** the companion across sleep and Wi-Fi loss.
  (v1.1 on the OLED, 2026-12-19: Chrome on a phone loaded the whole page and
  used at most 4 of the 8 sockets.)
- **Profiles, owner's OLED test:** start from the Album and from the forwarder,
  cancel the user selector once, and send `boot.log`'s `profile:` lines
  (`docs/NX_GAME.md`, "Profiles").
- **QoL:** which features to add is open.
- **At each pret bump:** regenerate `platform/dist/rom_tables.tsv` and run
  `leak-check.py --rom ROM --fail-on-rom` locally (`docs/DISTRIBUTION.md`).
- **Owner, GitHub:** turn on "Keep my email address private" and "Block command
  line pushes that expose my email" (Settings, Emails), and optionally ask
  GitHub Support to purge the pre-rewrite commits, which it still serves by SHA.

## Constraints already settled

- Saves stay in the GBA layout (CLAUDE.md rule 5). The port's settings go in
  `settings.txt`, never in `emerald.sav`.
- pret stays pinned. OPTION menu changes are patches (`docs/PATCHES.md`).
- The gates hold with every option at its default: same pixels and logs on
  the route, the menus replay and the saves checks.
- Every QoL toggle is OFF by default, and OFF is the original game.
- Speed starts at 1× at every launch and goes from 1× to 8×; speeds below 1×
  are not offered. The sound keeps its tempo at every speed.
- Out of scope: link cable, wireless adapter, e-Reader and the Berry Fix program.
- Companion: no Nintendo art in the repo, the web bundle or the page's source
  (the window frame, pictures and map come from the owner's ROM at runtime). A
  PIN is mandatory for any input from the phone. OFF is the original game.
- Distribution: the data tables that hold native pointers stay compiled in
  (D4, option C, owner 2026-12-15); the NRO's icon is the official box art
  (owner, 2026-12-14).
- Ryujinx is used by one agent at a time (`flock /tmp/esmeralda-ryujinx.lock`).

## The gates before a merge

Everything needs `ESMERALDA_ROM`; the page tests need Node 22+ and Chrome, and
skip when either command is missing (a merge needs no line that starts with `SKIP`
in the `companion` log); the save check needs the owner's saves and mGBA
(`SAVES_DIR`, `MGBA_RUN`), and G2 its save (`G2_SAVE`): see the scripts' headers. Host builds: `build/dev` (assets compiled
in) and `build/dev-rom` (assets from the ROM, `-DESMERALDA_ASSETS_FROM_ROM=ON`).

- `tools/perf-gates.sh BUILD` on both host builds: every group runs and passes.
- `tests/translation/run.sh BUILD` on both.
- `tests/dist/` checks and the leak check (`docs/DISTRIBUTION.md`).
- `tests/route/run-nx.sh` (the NRO in Ryujinx plays the first-gym route to the
  host's run log and screenshots; run `tests/route/run.sh build/dev` first, it
  makes the pictures to compare with).
- `tools/check-saves.sh --nro`, `tools/evidence/g7.sh`, and for companion
  changes `tests/companion/run-nx.sh`.
- A change that can cost speed: `tools/nx-g2.sh` (G2's fps and p99), and an A/B
  with `tools/nx-g2-ab.sh` for G6 and G6b (`docs/NX_GAME.md`, "Measuring").
- Evidence the scripts regenerate (`docs/evidence/p1`, `g3`, `g7`, `g4`) must
  come out unchanged.
