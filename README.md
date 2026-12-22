# Pokémon Emerald NX (esmeralda-nx)

A native Nintendo Switch port of Pokémon Emerald (USA), built from the
[pret/pokeemerald](https://github.com/pret/pokeemerald) decompilation. There
is no emulator and no recompiler: pret's C code is compiled for the Switch's
aarch64 CPU and runs on this project's `platform/` layer, which stands in for
the GBA hardware (memory, interrupts, DMA, the picture processor, sound, the
BIOS calls, flash and the clock).

**No game files are included.** The program reads its graphics, sound, songs,
text, fonts and data tables from your own ROM each time it starts, and refuses
to start without it.

[Português (BR) abaixo](#português-br).

## Features

- **Widescreen.** The overworld and battles fill a 16:9 screen (284 × 160):
  real map tiles and people in the margins. Other screens keep the GBA's
  picture between bars. OPTION → SCREEN = GBA gives the original 3:2.
- **Full speed.** 59.73 fps, the GBA's own rate, measured on a Switch OLED.
- **Português (BR).** A LANGUAGE option switches between English and
  Brazilian Portuguese at once. The text is fully translated; some artwork
  that contains English words is not.
- **Switch users.** Each Switch user has their own save. The game uses the
  user picked in HOME, or shows the user selector.
- **Speed and controls.** ZL/ZR step the speed from 1× to 8×. X opens the
  Hoenn map once you have the PokéNav, Y opens the bag, and START lists
  QUIT GAME. Every button can be remapped in the game's OPTION menu.
- **Quality of life, off by default.** OPTION's QOL page has 30 options and an
  event-ticket action: instant text and faster HP bars, running indoors, an
  effectiveness icon beside each move in battle (▲ super effective, ▼ not very,
  ✕ no effect), reusable TMs, trade evolutions without trading, HMs from the
  bag, IVs and EVs on the summary screen, a faster Pokémon Center and more
  (`docs/FEATURES.md`).
- **Companion app, off by default.** OPTION → PORT OPTION → COMPANION serves a
  page on your Wi-Fi, like the 3DS's lower screen: open the address shown under
  it on a phone or tablet to see the party, the battle, the place, the trainer
  card and the bag, live, in English or Português, and a Map tab with the Hoenn
  map once you have the PokéNav (the picture is read from your ROM at start-up,
  like every other asset). It answers only devices on the console's own network;
  anyone on that Wi-Fi can watch while it is on. By default it is read-only.
  PHONE CONTROL, a second switch under it (off by default), lets a phone play the
  battle menus: FIGHT, the moves and the target (RUN asks twice; BAG and POKéMON
  only open the console's own menu, and text that waits for A waits for the
  console). The console makes a six-digit PIN and shows it on that page; the phone
  sends it once. The PIN is kept in plain text in `settings.txt`, so do not share
  that file (`docs/COMPANION.md`).
- **mGBA-compatible saves.** The save is the cartridge's 128 KiB flash
  image, so it continues in mGBA (or on a cartridge) and back.
- **Assets from your ROM.** The program checks the ROM's SHA-1 and copies
  every asset from it at boot. The release build carries none of the game's
  assets, songs, text or tables (`docs/DISTRIBUTION.md`).

## Install on the Switch

You need a Switch that runs homebrew (hbmenu) and your own dump of
Pokémon Emerald (USA), SHA-1 `f3ae088181bf583e55daf962a92bb46f4f1d07b7`.

1. Download `esmeralda-nx-<version>.zip` from the
   [releases page](../../releases) and unzip it to the root of the SD card.
   It creates `switch/esmeralda-nx/esmeraldanx.nro`.
2. Copy your ROM into `sdmc:/switch/esmeralda-nx/`. Any name ending in
   `.gba` works.
3. Start **Pokémon Emerald NX** from hbmenu. A full-RAM start (hold R while
   opening a game) also works.

If no ROM matches, the Switch shows an error that names the folder.

### Controls

| Button | Action |
|---|---|
| D-pad or left stick | move |
| A, B, L, R | the GBA's A, B, L, R |
| + / − | START / SELECT |
| ZR / ZL | speed up / down, one step per press (1× to 8×; the music keeps its normal tempo) |
| X | Hoenn map (after you get the PokéNav) |
| Y | bag |

In OPTION, press R for the second page, **PORT OPTION**: SCREEN,
FILTER, LANGUAGE, SPEED STEP, REMAP BUTTONS, RESET BUTTONS, COMPANION (the page
scrolls; the address to open on a phone shows under it), PHONE CONTROL with its PIN
and NEW PIN, and R again
for **QOL**, whose rows are all OFF by default. L goes back a page. They are kept in `sdmc:/switch/esmeralda-nx/settings.txt`,
never in the save.

### Saves

Saving in the game writes
`sdmc:/switch/esmeralda-nx/saves/<user>/<rom name>.sav`, in the GBA's flash
layout, and the clock offset in `<rom name>.sav.rtc`. To continue in mGBA,
copy the `.sav` next to the ROM with the ROM's name. To continue an mGBA save
here, copy it into your user's folder the same way. Each run writes logs to
`sdmc:/switch/esmeralda-nx/logs/<date-time>/`; send `crash.txt` with a bug
report.

## Build from source

The Switch build needs Docker (it runs a pinned devkitA64 image), Python 3,
make, C and C++ compilers and the libpng headers for pret's asset tools. It needs
no ROM.

```bash
git clone --recurse-submodules https://github.com/Larbaco/esmeralda-nx
cd esmeralda-nx
tools/build-nx.sh          # build/nx-game/esmeraldanx.nro
tools/nx-sd-folder.sh dist # dist/switch/esmeralda-nx/: the NRO and a README
```

A Linux build is used for development and the tests. It needs gcc, CMake
3.20 or newer, Ninja, Python 3, the libpng and zlib headers, and optionally
SDL2 for a window:

```bash
cmake -S . -B build/dev -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
ninja -C build/dev
ESMERALDA_ROM=/path/to/your/emerald.gba build/dev/esmeralda
```

On the keyboard: arrows move, Z = A, X = B, Enter = START, Backspace =
SELECT, A/S = L/R, C/V = X/Y, Q/O = ZL/ZR. `build/dev/esmeralda --help`
lists the options (headless runs, screenshots, input replays).

The configure step copies the pinned `third_party/pokeemerald` and applies
`patches/` to the copy (`docs/PATCHES.md`); pret itself is never edited.
mGBA running the same ROM is the reference for every frame, sound and save
(`tools/oracle/`). The goals, the decisions and the test gates are in
`docs/GOAL.md`, `docs/DECISIONS.md` and `tools/perf-gates.sh`. The leak check
(`tools/dist/leak-check.py`) runs in CI on every build and fails if game
content is compiled into the NRO.

## Credits

- [pret/pokeemerald](https://github.com/pret/pokeemerald): the decompilation
  this port is built from.
- [devkitPro](https://devkitpro.org/) (devkitA64, libnx) and
  [SDL2](https://www.libsdl.org/) for the Switch.
- [uehlbran/pokeemerald-expansion-native](https://github.com/uehlbran/pokeemerald-expansion-native):
  the MIT-licensed platform modules this port copies and adapts
  (`THIRD_PARTY.md`).
- [mGBA](https://mgba.io/): the reference for every comparison.
- [Bulbapedia](https://bulbapedia.bulbagarden.net/): facts and Portuguese
  terms for the walkthrough and the glossary (`docs/walkthrough/FONTES.md`).

## Legal

Unofficial fan project, not affiliated with or endorsed by Nintendo, Game
Freak, Creatures or The Pokémon Company. Pokémon and all related names are
trademarks of their owners. No game files are included: bring your own ROM,
dumped from a cartridge you own.

The files written for this port are under the MIT license (`LICENSE`). That
license does not cover pret's decompilation (`third_party/pokeemerald`), the
patches to it (`patches/`), the translation catalogs derived from the game's
text (`translations/`), the icon (`platform/switch/icon.jpg`, Nintendo's box
art) or any data derived from the game. The code under `platform/` that this
project copies keeps its own license (`THIRD_PARTY.md`). pret's decompilation
has no license; see `docs/evidence/d5/audit.md` for what that means for this
repository.

## Português (BR)

Port nativo de Pokémon Emerald (USA) para o Nintendo Switch, feito a partir da
decompilação pret/pokeemerald. Não é emulador: o código C do jogo é compilado
para o Switch e lê gráficos, sons, textos e dados da **sua** ROM ao iniciar.
Nenhum arquivo do jogo vem junto.

**Recursos:** tela 16:9 no mapa e nas batalhas; 59,73 fps (a taxa do GBA);
idioma Português (BR) no menu OPTION, trocado na hora (texto todo traduzido);
um save por usuário do Switch; velocidade de 1× a 8× em ZL/ZR, X abre o mapa,
Y abre a mochila e todos os botões podem ser trocados; a página MELHORIAS
tem 30 opções, todas desligadas de início (texto imediato, ícone de eficácia dos
golpes, MTs reutilizáveis e mais); em OPTION, SEGUNDA TELA (desligada de início) mostra
um endereço para abrir no celular, na mesma rede Wi-Fi, com a equipe, a batalha,
o local, o treinador e a mochila ao vivo; saves no formato do GBA,
compatíveis com o mGBA.

**Instalação:**

1. Baixe `esmeralda-nx-<versão>.zip` na página de releases e extraia na raiz
   do cartão SD (cria `switch/esmeralda-nx/`).
2. Copie a sua ROM de Pokémon Emerald (USA), SHA-1
   `f3ae088181bf583e55daf962a92bb46f4f1d07b7`, para
   `sdmc:/switch/esmeralda-nx/`, com qualquer nome terminado em `.gba`.
3. Abra **Pokémon Emerald NX** no hbmenu.

Os saves ficam em `sdmc:/switch/esmeralda-nx/saves/<usuário>/`. Para levar
um save ao mGBA, copie o `.sav` para junto da ROM com o mesmo nome dela.

Projeto de fã não oficial, sem vínculo com a Nintendo, a Game Freak, a
Creatures ou a The Pokémon Company. Use a sua própria ROM.

Os arquivos escritos para este port estão sob a licença MIT (`LICENSE`), que
não cobre a decompilação do pret, os patches (`patches/`), as traduções
derivadas do texto do jogo (`translations/`), o ícone
(`platform/switch/icon.jpg`) nem dados derivados do jogo.
