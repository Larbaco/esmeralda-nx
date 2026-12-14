# Distributing the NRO, the dw3-switch way

The owner decided on 2026-12-14 to distribute the NRO publicly, the way
dw3-switch does. The NRO carries the port's code, and the game's content
comes from the player's own ROM when the game runs. dw3 ships its
decompiled code and reads every game file from the player's disc image
(`docs/DISC_SETUP.md`, `docs/RELEASES.md` there). Its release note says:
"No game files are included: bring your own disc. Unofficial fan project,
not affiliated with ...".

## Why today's NRO cannot ship

1. **pret's assets are compiled in.** Graphics, palettes, tilemaps, map
   blocks, sound samples, songs and text are built from pret's files into
   the NRO's data.
2. ~~**The icon is the official box art.**~~ Settled: the owner keeps the
   official box art as the icon in public releases too, as an exception to
   rule 1 (2026-12-14). It was first allowed for private
   use only (CLAUDE.md rule 1).
3. **The repo is private.** The owner decided on 2026-12-14 that **this
   repo** becomes the public one (see the pre-public audit in D5). Before
   that, the plan allowed a public repo, or a
   public release repo that holds only code and the NRO.

The decompiled C stays in the NRO, as dw3's does. That is a risk the owner
takes knowingly: the decompilation is derived from Nintendo's code.

## What makes it possible

The game already refuses to run without the USA ROM (sha1 `f3ae0881…`), and
it reads and hashes all 16 MiB at every launch. pret builds that ROM byte
for byte, so every asset sits at a fixed, known offset in it. The NRO
therefore needs only a table of `(symbol, ROM offset, size, sha1)`. At boot
it copies each range from the verified ROM into the asset's array, keeping
the same name and size, so `sizeof` and every use stay as they are. The
offsets and hashes are facts about the ROM, not its content.

## Phases

| Phase | What | Pass when |
|---|---|---|
| **D0** | Measure what the NRO carries. Write a leak checker: which bytes of the NRO equal ROM or pret-asset content, by category (graphics, maps, sound, songs, text, tables), in 64-byte windows. | A baseline report. The checker runs in CI against pret's asset files, with no ROM needed. |
| **D1** | Binary assets from the ROM: every `INCBIN_*` in C and every `.incbin` in the data and sound assembly becomes a same-size array, filled at boot from the ROM. The offset table comes from a dev tool run with the ROM and is committed. | The behaviour gates are unchanged: route log, menus, `--narrow` against mGBA, saves, G2 at 60 fps. The leak checker shows no INCBIN content in the NRO. |
| **D2** | Songs: the m4a sequence data, assembled from `sound/songs`. | The same, for songs. |
| **D3** | Text: the strings in the data scripts and in C (`_("...")`). The PT-BR translation (`docs/TRANSLATION.md`) becomes our own catalog applied over the text read from the ROM. | The same, for text. |
| **D4** | What remains, such as species, move, item and trainer tables. The owner decides between ROM-loaded and "code-like" data shipped as dw3 ships its tables. | The owner's decision is recorded here. |
| **D5** | Release. The icon stays the official box art (owner's exception). Then:<br>1. **Pre-public audit** of this repo's whole history, which then becomes public:<br>&nbsp;&nbsp;• no ROM, BIOS, save or asset bytes in any commit (leak checker over history);<br>&nbsp;&nbsp;• the evidence screenshots reviewed;<br>&nbsp;&nbsp;• personal data reviewed: commit author emails, home paths, Switch IP and nicknames in docs.<br>2. A tag-driven release workflow modelled on dw3's `switch-release.yml` (NRO + ELF zip + README).<br>3. The own-ROM / not-affiliated note. | A tagged release builds in CI from code alone and runs from a player's ROM. The audit is clean and the owner has flipped the repo to public. |

## Rules for every phase

- The private dev build may keep pret's assets compiled in, for speed and for
  the gates. The release build must not, and the leak checker enforces it.
- Saves stay GBA-layout (rule 5). Nothing about saves changes.
- An asset whose bytes are not found in the ROM fails the table generation,
  so the table is always complete.
