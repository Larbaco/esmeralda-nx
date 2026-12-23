# D5 pre-public audit (2026-12-15)

Read-only audit of this repository before it becomes public
(`docs/DISTRIBUTION.md`, D5). Nothing was deleted, rewritten or force-pushed
by the audit itself. The owner then chose the rewrite; see "The rewrite as
run" at the end. The rewrite also replaced the values in this file, so a few
passages below read as placeholders. Paths are those of the audited revision:
some of the files it names are gone.
The fixes below are the owner's decisions. Personal values are masked here
(`<owner-email>`, `<switch-ip>`, `<user-id>`), so this file does not
add another copy of them.

**Scope.** Every object reachable from `git rev-list --all` at `1050211`:
179 commits (2026-12-12 to 2026-12-15), 27 of them merges, 24 local
branches, 1,164 distinct blobs, 12,623,266 bytes. The remote holds only
`main` and `p1-build` (both `1050211`), with no tags, releases, pull requests,
Actions caches or forks. All local branches except `test-battle-oled` (1
commit, never pushed) are ancestors of `p1-build`. The audit also covers the
GitHub side of the private repository: Actions artifacts and settings.

**Tools.**
- `tools/dist/history-scan.py --rom ROM` (new) checks every blob for names
  and shapes, for runs of 64 or more bytes equal to the ROM, and for pret
  files. It finds runs with `leak-check.py`'s anchor index and run finder.
  Its `--self-test` plants a 200-byte ROM slice, a save on a deleted side
  branch and a copied pret PNG in a scratch repository, then checks that the
  scan reports all three. The ROM was read from the build cache and never
  copied. Output: `history-scan.txt`.
- gitleaks v8.21.2 (Docker), `detect --log-opts=--all`.
- A regex pass over every non-image blob and every commit message, looking
  for home paths, private and Tailscale IPv4 addresses, emails, the owner's
  names and hostnames, MAC addresses, 32-digit user IDs, agent and session
  traces, and token shapes.
- `gh api` read the repository's artifacts, caches, releases, tags and pull
  requests.

## Findings by severity

### High: fix before the repository is public

**H1. Pre-D4 NROs are still downloadable as Actions artifacts.** The `nx`
workflow kept 20 artifacts of 23 to 33 MB each: the SD folder with the NRO,
and the unstripped ELF. 19 of them were built from `ab6cca1` (2026-12-13)
through `fa5c37c` (2026-12-15), and none has expired. Each of the 19
predates D4 and still carries bytes equal to the ROM. `fa5c37c` holds 112,992 of them.
The 12-13 and early 12-14 builds predate D1, so the game's graphics, maps,
sound, songs and text are compiled in. On a public repository, any signed-in
GitHub user can download the artifacts until they expire on 2027-01-12
through 2027-01-14. The git history is clean, so this is the one way the
public repository would distribute game content.

Fix: delete them before the visibility changes. Deletion cannot be undone,
and the owner runs it:

```sh
# The 19 built before D4's merge (05:27Z, esmeralda-nx-1050211) and nothing after.
gh api --paginate repos/Larbaco/esmeralda-nx/actions/artifacts \
  --jq '.artifacts[] | select(.created_at < "2026-12-15T05:00:00Z") | .id' |
  while read -r id; do gh api -X DELETE "repos/Larbaco/esmeralda-nx/actions/artifacts/$id"; done
gh api --paginate repos/Larbaco/esmeralda-nx/actions/artifacts \
  --jq '.artifacts[] | [.name, .created_at] | @tsv'   # expect only D4's and later
```

The artifacts from D4's merge (`esmeralda-nx-1050211`, 05:27Z) and later
pass the leak check and may stay. Waiting for the old artifacts to expire is
the alternative, and the repository then stays private until 2027-01-14.

### Medium: the owner decides, before the repository is public

**M1. The owner's personal Gmail address is in every commit and in 42
patch files.** All 179 commits have author and committer
`Thiago Cabral <<owner-email>>`, the only identity in the history. 42
files in `patches/` (0001–0162) start with a `From: … <<owner-email>>`
header written by `git format-patch`. A public repository shows the address on
every commit, including to scrapers. `tools/apply_patches.sh` uses
`git apply`, which ignores the header, so a different address changes no build.

- Without a rewrite: a new commit can replace the header address with the
  GitHub noreply address. The patches stay byte-identical below the header,
  and the gates do not change. Set the noreply address for future commits
  (`git config user.email <id>+Larbaco@users.noreply.github.com`), and turn on
  GitHub → Settings → Emails → "Keep my email address private" and "Block
  command line pushes that expose my email". The 179 old commits keep the
  Gmail address.
- With a rewrite: `git filter-repo --mailmap` and `--replace-text` change
  the address everywhere. The commands are under "History rewrite" below.

**M2. The console's Switch user ID.** `docs/evidence/oled/runs.txt`
(lines 52 and 56, in `HEAD` and two older commits) contains the
`saves/<user-id>/` folder of the owner's real Switch account, from the
profile selector run. The ID is local to the console and grants nothing, but it
identifies the owner's console account. `docs/NX_GAME.md` has only
Ryujinx's placeholder ID (`0000…0001…`), which is fine.
Fix: replace it with `<user-id>` in a new commit, or with `--replace-text`
in a rewrite.

**M3. Paths and agent traces from the owner's machines.** 20 blobs (17
in `HEAD`) contain `~/…`. 42 (10 in `HEAD`) contain
a scratch disk's `tmp` folder or the games disk, and some contain an
agent's scratchpad path with its session ID. They appear in the g2, g6,
nx-game and nx-skeleton evidence logs, `docs/DW3_LESSONS.md`,
`docs/GOAL.md`, `docs/NX_SKELETON.md`, `docs/walkthrough/*.md` and four
scripts (`tests/route/run-nx.sh`, `tools/nx-esmeralda.sh`, `tools/nx-g2.sh`,
`tools/nx-game-evidence.sh` and `tools/ryu-run.sh` use the scratch disk as a
default). The username matches the public GitHub login, so it reveals
little that is new, but it exposes the disk layout and the agent session IDs.
Fix: a new commit with `$HOME/…` in the docs, and in the scripts a default
taken from `${TMPDIR:-/tmp}` or the build tree. That is a code change and
needs the gates. `--replace-text` can clean the history.

**M4. The Switch's LAN address.** `<switch-ip>` with the FTP port is in
`CLAUDE.md` (rule 6) and `docs/PRIOR_ART.md`, 6 blobs in all. The address
is private (RFC 1918) and cannot be reached from the internet. It reveals
only the home network's layout. The agents' global instructions already
hold it (`~/.claude*/CLAUDE.md`). Fix: in `CLAUDE.md`, write "the owner's
Switch (address in the owner's local instructions)", and drop the address
from `PRIOR_ART.md`. `--replace-text` can clean the history.

### Low: keep, with a note, or tidy when convenient

**L1. Evidence screenshots show the game's graphics.** `HEAD` has 274
PNGs under `docs/evidence/` (1,757,593 bytes) and the icon. Three more
PNGs exist only in the history: `g3/*-pillarbox.png`, deleted when the
battles went wide. History holds 263 image blobs (1,676,543 bytes). No
image is a copy of a pret file: the scan compared every blob with the
pinned pret tree. The images are frames that the port renders from the
ROM. They contain Nintendo/Game Freak art, as any screenshot of the game
does.

| Group | PNGs | Bytes | Role | Recommendation |
|---|---:|---:|---|---|
| `menus/`, `g1/`, `p1/`, `g3/`, `g4/`, `g7/` (top level) | 127 | 562,044 | **Gate references.** `tools/perf-gates.sh` and `tools/ppu-gates.sh` compare the replays' frames with them byte for byte. `g7.sh` and `widescreen-fixes.sh` regenerate them | Keep. Alternative: store each frame's SHA-256 instead of the PNG, a change to the gate tools. The gates already compare bytes, so a hash loses nothing but the picture |
| `ptbr/`, `d3/`, `settings/`, `controls/`, `widescreen-fixes/`, `nx-game/`, `nx-skeleton/`, `g1-nx/`, `g3-nx/`, `g4-nx/`, `g7/ryujinx/` | 147 | 1,195,549 | **Documentation only.** Pictures of a fix or of a Ryujinx or OLED run, referenced from the docs | Removable. Keep a few for the README (one field, one battle, one pt-BR screen), or keep them all. Screenshots are what fan projects usually publish, with far less risk than assets |
| `platform/switch/icon.jpg` | 1 | 32,743 | the official box art, **owner's documented exception** (CLAUDE.md rule 1, 2026-12-14) | Keep as decided. It is the only official artwork that the NRO itself carries |

**L2. Player names from the owner's saves.** `docs/evidence/g4*/`
(`a-baco.png`, `a-teros.png`, `check-saves.txt`) show the trainer names
"Baco" and "Teros" from the owner's real saves. The saves are not
committed. Leave them, or rename the evidence files if "Baco" is too
close to the owner's handle.

**L3. AI co-author lines and the agents' instructions.** Commit messages
hold 131 `Claude Opus 5.5`, 8 `Claude Sonnet 5.5` and 19 `Codex
<noreply@openai.com>` co-author lines. Patches 0160–0162 carry the Codex
line too. `CLAUDE.md` is the agents' rule file. None of this is personal
data. It shows how the project was made. Keep it. A rewrite is not worth
it for these.

**L4. How the walkthrough sources were fetched.**
`docs/walkthrough/FONTES.md` ("Como foi obtido") says that curl and
WebFetch got Cloudflare's HTTP 403 from Bulbapedia and a browser agent was
used instead. It also names a cache path under `/home/…`. Public readers
can take that as getting around Bulbapedia's bot protection. Fix: shorten
the section to "the pages listed, read on 2026-12-14", and drop the path.
The Bulbapedia credit and the CC BY-NC-SA note stay. The walkthrough uses
facts only, and its text is the project's own.

**L5. Nothing prevented an agent's `.claude/` folder or a packed `dist/`
from being committed.** Fixed in D5: `.gitignore` now also ignores
`.claude/`, `/dist/`, `*.rtc` and `*.srm` (`*.gba`, `*.bin`, `*.sav`,
`*.nro` and `*.elf` were already ignored).

### Clean (no finding)

- **ROM, BIOS, saves and SD folders:** none in any commit. No blob is named
  or shaped like a ROM, BIOS or save (`*.gba`, `*.bin`, `*.sav`, `*.srm`,
  `*.rtc`, `gba_bios`, 16 or 32 MiB, 128, 64 or 16 KiB), none has the GBA
  header logo or the flash save signature, and none is the ROM. No
  `logs/`, `profile.txt`, `settings.txt`, `.nro`, `.elf` or `.zip` was ever
  committed.
- **ROM bytes:** 0 blobs with a run of 64 or more bytes equal to the ROM,
  across all 1,164 blobs. The data tables (`platform/dist/rom_tables.tsv`,
  `rom_assets.tsv`) hold offsets, sizes and SHA-1s, not bytes.
- **pret assets:** 0 blobs identical to a file of the pinned pret tree
  (`c2dcc62`), and no path outside the submodule that looks like a pret
  asset (`graphics/`, `sound/`, `.pcm`, `.latfont`, `.4bpp`, `.gbapal`,
  ...). The only submodule ever recorded is `third_party/pokeemerald`,
  pointing at `https://github.com/pret/pokeemerald`.
- **Secrets:** gitleaks found nothing. The regex pass found no token shapes
  (`ghp_`, `github_pat_`, `AKIA…`, private keys, `sk-…`, `xox?-`,
  `password=`).
- **Hostnames and other addresses:** neither machine's hostname, no
  Tailscale address and no MAC address appears. No `.claude/`,
  `settings.local.json` or Shuttle session data was ever committed.
  "Shuttle" appears only as the name of the browser in L4 and in
  `translations/pt-BR/glossary.md`.
- **Commit messages:** only the author identity (M1) and the co-author
  lines (L3).

## Before the repository is public: the owner's steps

1. **Rewrite or not.** M1 is the only finding that a new commit cannot
   remove from the history. Now is the cheapest moment to rewrite: the
   repository is private, has no forks or pull requests, and only two
   remote branches. **Recommended:** rewrite once now (M1 + M2 + M3 + M4
   in one pass), if the owner does not want the Gmail address public.
   Otherwise, fix M2 to M4 in a new commit and accept M1.
2. **Delete the 19 pre-D4 artifacts (H1)**, with the commands above.
3. **Fix L4**, and optionally L1's documentation-only images, in a new
   commit through the usual branch and merge.
4. **Settings:** Settings → Emails → keep the email private and block
   pushes that expose it. In the repository: Settings → Actions → General →
   "Require approval for all outside collaborators" for fork pull
   requests, and an artifact retention of 7 to 14 days. The wiki is already
   off.
5. **Dry-run the release** (Actions → release → Run workflow, tag
   `v0.1.0-preview.1`, publish unticked), and check the artifact's three
   files. D5 already ran one, see `docs/RELEASES.md`.
6. **Flip:** `gh repo edit Larbaco/esmeralda-nx --visibility public --accept-visibility-change-consequences`.
7. **Release:** `git tag -a v0.1.0-preview.1 -m "First public preview" origin/main && git push origin v0.1.0-preview.1`.

## History rewrite (only if the owner chooses it)

Run it in a fresh mirror, never in the working clone with its worktrees:

```sh
# 0. Back up, and stop all agents and worktrees that push.
git clone --mirror git@github.com:Larbaco/esmeralda-nx.git esmeralda-nx-backup.git
git clone --no-local --mirror esmeralda-nx-backup.git esmeralda-nx-rewrite.git
cd esmeralda-nx-rewrite.git

# 1. The values, typed by the owner (not stored in the repository).
OLD_EMAIL='…@gmail.com'
NEW_EMAIL="$(gh api user --jq .id)+Larbaco@users.noreply.github.com"
SWITCH_IP='<switch-ip>'
USER_ID='<user-id>'          # the full 32 digits from docs/evidence/oled/runs.txt

# 2. Identity in commits, and the same text in every blob.
printf 'Thiago Cabral <%s> <%s>\n' "$NEW_EMAIL" "$OLD_EMAIL" > ../mailmap
cat > ../replacements.txt <<EOF
$OLD_EMAIL==>$NEW_EMAIL
$SWITCH_IP==><switch-ip>
$USER_ID==><user-id>
<home-path>/==>~/
<scratch-disk>/tmp==>/tmp
regex:<agent-scratchpad-regex>==><scratch>
EOF
git filter-repo --mailmap ../mailmap --replace-text ../replacements.txt

# 3. Check, then push only the two published branches (the owner's call).
git log --all --format='%ae %ce' | sort -u            # expect only NEW_EMAIL
git grep -n -e "$OLD_EMAIL" -e "$SWITCH_IP" -e "$USER_ID" $(git rev-list --all) | head   # expect nothing
git remote add origin git@github.com:Larbaco/esmeralda-nx.git
git push --force origin main p1-build
```

What a rewrite breaks:

- **Every commit SHA changes.** The docs cite commits and NRO revisions
  (`1050211`, `61c3f33`, `a2df6bd965`, the `rev` lines in evidence logs,
  `NX_GIT_REV` in the NROs already built and in `boot.log`). Those IDs then
  point nowhere. `git filter-repo` writes `filter-repo/commit-map` in the
  mirror, which maps old to new. Keep it next to the backup.
- **Local clones and worktrees.** The working clone, its 17 worktrees and
  24 branches (`git worktree list`), and any clone on the other machine,
  still hold the old history. Pushing from one of them would bring the old
  commits back. Re-clone, or reset each one onto the new `origin/main`, and
  remove the old worktrees first. The unpushed `test-battle-oled` commit
  needs `git rebase --onto` or a cherry-pick.
- **CI artifacts and runs.** Old runs and artifacts keep the old SHAs in
  their names. Delete them under H1 anyway.
- **Pull requests:** none are open today, so none break.
- **GitHub caches.** Until GitHub's garbage collection runs, old commits
  stay reachable by their SHA URL. That is harmless while the repository
  is private: rewrite first and flip afterwards, never the reverse. After
  the flip, only GitHub Support can purge them.
- **Signatures:** none are lost. No commit is signed.

## LICENSE recommendation

The repository has no LICENSE file, and D5 adds none.

- **pret/pokeemerald has no license.** pret's contributors keep all rights
  to their own work, and the decompiled code is derived from Nintendo, Game
  Freak and Creatures' program. A public repository without a license is
  "all rights reserved". Others may view and fork it on GitHub under
  GitHub's terms, and nothing more. Nintendo has sent GitHub takedown notices
  for decompilation-based ports before, for example the 2020 Super Mario 64
  PC ports. The owner takes that risk knowingly (`docs/DISTRIBUTION.md`).
  A license here cannot reduce it.
- **What a license can cover:** only the work written for this project:
  `platform/` (apart from the files copied from uehlbran or dw3-switch,
  which keep their MIT licenses, `THIRD_PARTY.md`), `tools/`, `tests/`,
  `cmake/`, `CMakeLists.txt` and the docs. `patches/` are diffs of pret's
  code. `translations/` and the font patch derive from the game's text and
  glyphs. `platform/switch/icon.jpg` is Nintendo's box art. A license
  grants nothing over any of these.
- **Recommended:** MIT, scoped as uehlbran's is, with the owner's name. The
  owner's dw3-switch uses MIT too. Add a sentence: "This license covers only
  the files written for esmeralda-nx. It grants no rights over the
  pret/pokeemerald decompilation, the patches to it (`patches/`), the
  translation catalogs derived from the game's text (`translations/`), or
  Nintendo's, Game Freak's and Creatures' material, including the icon." The
  alternative is to add no license. The code then stays all rights reserved,
  which suits a project that only wants to be read and built.

## The rewrite as run (2026-12-15)

The owner chose to rewrite, before the repository became public. The steps:

1. Backup: `git bundle create … --all` of the working clone (184 commits,
   every local branch), verified with `git bundle verify`, plus mirror
   clones of the working clone and of GitHub. All are outside the
   repository, on the owner's machine.
2. Content fixes as normal commits first, merged into `p1-build`: the scoped
   MIT `LICENSE`, the portable Ryujinx defaults in the five scripts (M3) and
   the shorter `FONTES.md` (L4). `tools/perf-gates.sh` passed.
3. `git filter-repo` in a bare repository that held only `main` and
   `p1-build` (187 commits), with:
   - `--email-callback`: the one Gmail address becomes
     `6701593+Larbaco@users.noreply.github.com` (the name stays);
   - `--replace-text` and `--replace-message`, by regex, so the rules file
     held no personal value: any `@gmail.com` address to the noreply address
     (the patches' `From:` headers), the Switch user ID to `<user-id>`, the
     Switch's LAN address to `<switch-ip>`, agent scratchpad paths to
     `<scratch>`, the home folder to `~`, the scratch disk's `tmp` to `/tmp`
     and the games disk to `<games-dir>`;
   - `--path-glob '*__pycache__/*' --invert-paths`: three Python bytecode
     caches committed by mistake in P1 and deleted later held the home path,
     and `--replace-text` skips binary files;
   - `--prune-empty never`: no commit was dropped (187 in, 187 out).
4. Checks on the result: no object and no commit message holds the Gmail
   address, the user ID, the LAN address, a home, scratch-disk or games-disk
   path, or a scratchpad path; `tools/dist/history-scan.py` found 0 shape, 0
   ROM-run and 0 pret findings over 1,184 blobs; in a fresh clone the tip
   builds and `tools/perf-gates.sh` passes. (The first run there failed
   `saves` and `settings` on the 5-second no-frame watchdog. The build's
   `.text`, `.rodata` and `.data` were byte-identical to those of the
   pre-rewrite tip, whose fresh clone passed, and the rerun passed.) The only changed lines in the tip
   are the patches' `From:` headers (`git apply` ignores them) and the
   replaced values in the docs and evidence logs.
5. Only `main` and `p1-build` were force-pushed. The local-only branches and
   worktrees keep the old history on the owner's machine.

**Old SHAs.** Every commit SHA changed. Commits cited in the docs and in
evidence logs from before the rewrite (for example `1050211`, `fa5c37c`, the
`rev` lines and the NROs' `NX_GIT_REV`) are old SHAs. `commit-map.txt`, next
to this file, maps each old SHA (left) to its new one (right).

