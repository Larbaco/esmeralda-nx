Pokémon Emerald NX for Nintendo Switch (homebrew) - @TAG@

A native Switch port of Pokémon Emerald (USA), built from the pret/pokeemerald
decompilation. No emulator: the game's C code runs as a Switch program and
reads its graphics, sound, text and data from your own ROM when it starts.

## Highlights
- 16:9 widescreen: the overworld and battles fill the screen (SCREEN = GBA for the original 3:2).
- Full speed: 59.73 fps, the GBA's own rate ("60 fps"), measured on a Switch OLED.
- Português (BR) as a runtime LANGUAGE option, switched in the OPTION menu (partial translation).
- Speed 1x to 8x on ZL/ZR, X opens the map, Y opens the bag, every button can be remapped.
- One save per Switch user, in the GBA format: it continues in mGBA and back.

## Known issues
- The translation covers about a quarter of the text; the rest stays in English.
- Sound is off above 2x speed.
- Double, Frontier and Safari battles are not yet tested in widescreen.

## Install / update
1. Unzip esmeralda-nx-@TAG@.zip to the root of the SD card (it makes switch/esmeralda-nx/).
2. Put your own Pokémon Emerald (USA) ROM in sdmc:/switch/esmeralda-nx/, with any name ending in .gba.
3. Start Pokémon Emerald NX from hbmenu. Saves go to sdmc:/switch/esmeralda-nx/saves/.

## Downloads
- esmeralda-nx-@TAG@.zip        the SD folder: esmeraldanx.nro and a README
- esmeralda-nx-@TAG@-elf.zip    symbols to read a crash.txt (matches this NRO only)
- README.txt                  these notes

NRO SHA-1 @NRO_SHA1@, commit @COMMIT@.

---

Pokémon Emerald NX para Nintendo Switch (homebrew) - @TAG@

Port nativo de Pokémon Emerald (USA) para o Switch, feito a partir da
decompilação pret/pokeemerald. Sem emulador: o código C do jogo roda como um
programa do Switch e lê gráficos, som, textos e dados da SUA ROM ao iniciar.

## Destaques
- Tela 16:9: o mapa e as batalhas ocupam a tela toda (SCREEN = GBA para o 3:2 original).
- Velocidade cheia: 59,73 fps, a taxa do próprio GBA ("60 fps"), medida num Switch OLED.
- Português (BR) como opção LANGUAGE no menu OPTION, trocado na hora (tradução parcial).
- Velocidade de 1x a 8x em ZL/ZR, X abre o mapa, Y abre a mochila, todos os botões podem ser trocados.
- Um save por usuário do Switch, no formato do GBA: continua no mGBA e vice-versa.

## Problemas conhecidos
- A tradução cobre cerca de um quarto do texto; o resto continua em inglês.
- O som fica desligado acima de 2x.
- Batalhas duplas, do Frontier e do Safari ainda não foram testadas em 16:9.

## Instalar / atualizar
1. Extraia esmeralda-nx-@TAG@.zip na raiz do cartão SD (cria switch/esmeralda-nx/).
2. Coloque a SUA ROM de Pokémon Emerald (USA) em sdmc:/switch/esmeralda-nx/, com qualquer nome terminado em .gba.
3. Abra Pokémon Emerald NX no hbmenu. Os saves ficam em sdmc:/switch/esmeralda-nx/saves/.

---

No game files are included: bring your own ROM (Pokémon Emerald USA, sha1
f3ae088181bf583e55daf962a92bb46f4f1d07b7). Unofficial fan project, not
affiliated with Nintendo, Game Freak or The Pokémon Company.

Nenhum arquivo do jogo está incluído: use a sua própria ROM (Pokémon Emerald
USA, sha1 f3ae088181bf583e55daf962a92bb46f4f1d07b7). Projeto de fã não
oficial, sem vínculo com a Nintendo, a Game Freak ou a The Pokémon Company.
