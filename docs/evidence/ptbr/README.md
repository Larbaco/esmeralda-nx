# PT-BR slice, screenshots

`tests/translation/slice.sh build/ptbr OUT` plays `tests/translation/slice.replay`
(title to OLDALE TOWN, 23,792 frames, 6 s) in the PT-BR build and writes these
284x160 frames; `slice-run.log` is its log. `first-gym-run.log` is the log of
`tests/route/first-gym.replay` in the same build (PASS at frame 191,459; the
English evidence is `docs/evidence/g1/run.log`, PASS at 191,029; the HP and
turn numbers differ because the RNG advances with the frames text takes).

| File | Shows |
|---|---|
| s01-title | the title screen (unchanged art) |
| s02-main-menu | NOVO JOGO, OPÇÕES (`Õ`) |
| s03-birch-welcome, s04-birch-speech | PROF. BIRCH's first pages |
| s04b-birch-speech-last-page | `investigações` (`ç`, `õ`) |
| s05-boy-or-girl | MENINO / MENINA, `Você é menino?` |
| s06-naming-screen | SEU NOME?, `MOVER OK VOLTAR` |
| s07-truck, s09-clock | the truck, the clock (no text) |
| s08-mom-arrival | `MÃE: … chegamos, meu bem!` (`Ã`, `ã`) |
| s10-littleroot | the map name popup `VILA LITTLEROOT` |
| s11-start-menu | MOCHILA, SALVAR, OPÇÕES, SAIR |
| s11b-option-menu | the OPTION menu's original page: OPÇÕES, VEL. DO TEXTO, ANIM. BATALHA, ESTILO BATALHA, SOM, MODO BOTÕES, MOLDURA, CANCELAR |
| s12-route101 | `Na minha MOCHILA! Há uma POKé BOLA!` |
| s13-starter-bag, s14-starter-confirm | `O PROF. BIRCH está em apuros!`, `PINTINHO POKéMON`, `Você escolhe este POKéMON?`, SIM / NÃO |
| s15-first-battle | `O que MUDKIP fará?`, LUTAR BOLSA POKéMON FUGIR |
| s16-battle-moves | INVESTIDA, ROSNADURA, `PP 35/35`, `TIPO/NORMAL` |
| s17-lab, s18-nickname-yes-no | PROF. BIRCH's lab and the nickname question |
| s19-oldale | `VILA OLDALE` |

## Wave 1 (2026-12-14, second run)

`tests/route/run.sh --menus build/ptbr OUT` plays `tests/route/menus.replay` in the PT-BR build (PASS) and
`w1-*.png` are copies of its screenshots, 284x160. They are taken with the wave 1 catalog only: item, move and
ability names and the Pokédex's entries are wave 3, so they are still English here (see `w3-*.png`).

| File | Shows |
|---|---|
| w1-battle | `O que MUDKIP fará?`; LUTAR, MOCHILA (narrow font), POKéMON, FUGIR |
| w1-battle-bag, w1-battle-party | `POKé BOLAS`, `FECHAR MOCHILA`; `Escolha POKéMON ou CANCELAR.` |
| w1-bag | ITENS pocket, `FECHAR MOCHILA` |
| w1-party, w1-party-menu | `Que fazer com este POKéMON?`, RESUMO / ITEM / CANCELAR |
| w1-summary-info, -skills, -moves, -move-detail | `INFO POKéMON`, `Natureza RELAXADA, encontrado no Nv.5, ROTA 101.`; `HABILIDADES` with `AT.ESP.`, `DF.ESP.`, `VELOC.`; `GOLPES BATALHA`, `PODER`, `PRECISÃO` |
| w1-pokedex, w1-dex-entry, w1-dex-size | the list, `POKéMON PEIXE-LAMA`, `ALT. 0,4 m`, `PESO 7,6 kg` (patches 0114 and 0115), `TAMANHO COMPARADO A` |
| w1-mart | COMPRAR / VENDER / SAIR and the buy list |
| w1-option, w1-save | `OPÇÕES`; `CIDADE PETALBURG`, `JOGADOR`, `INSÍGNIAS`, `TEMPO` |
| w1-storage, w1-nickname | `RETIRAR POKéMON`...; `Apelido de WURMPLE?` (patch 0118) |
| w1-berry-tag, w1-trainer-card | `TAM. / 3,5 cm`, `TEXT. / Duríssima` (patch 0117); the card is art |

What stays English on these screens is art, not text: the type chips, `Lv`/`HP`/`EXP`, the summary's pane headers
(`PROFILE`, `ABILITY`, `TRAINER MEMO`, `ITEM`, `RIBBON`, `STATS`, `MOVES`, `DESCRIPTION`), the bag's `MONEY`, the
card, the Pokédex's `SEEN`/`OWN`/`AREA`/`CRY`/`SIZE`.

## Wave 2 (2026-12-14, second run)

`tests/translation/wave2.sh build/ptbr OUT` plays `tests/translation/wave2.replay`, the first-gym route with extra
waits and screenshots of the story text (no extra keys: the route is the same). `w2-*.png` are its frames, 284x160;
`first-gym-run.log` is the log of `tests/route/first-gym.replay` in the PT-BR build with waves 1 to 3 (PASS at
frame 185,763, `FLAG_BADGE01_GET` set; English: PASS at 191,029, `docs/evidence/g1/run.log`).

| File | Shows |
|---|---|
| w2-petalburg | the popup `CIDADE PETALBURG` |
| w2-petalburg-woods | the popup `BOSQUE PETALBURG` |
| w2-rustboro | the popup `CIDADE RUSTBORO` |
| w2-center | the nurse: `Olá, boas-vindas ao CENTRO POKéMON.` |
| w2-norman | NORMAN at the PETALBURG GYM: `PAI: Hum?` |
| w2-roxanne-intro, w2-roxanne | ROXANNE: `Olá, eu sou ROXANNE, a LÍDER DO GINÁSIO POKéMON de RUSTBORO.` |
| w2-roxanne-battle | `O que MARSHTOMP fará?`, LUTAR / MOCHILA / POKéMON / FUGIR |
| w2-badge | `… recebeu a INSÍGNIA PEDRA de ROXANNE.` |

## Wave 3 (2026-12-14, second run)

Taken with the full catalog (waves 1 to 3) from `tests/route/run.sh --menus build/ptbr OUT` and `wave2.sh`; 284x160.

| File | Shows |
|---|---|
| w3-bag, w3-bag-menu | `POÇÃO`, `Restaura 20 PS de um POKéMON.`, `Selecionado: POÇÃO.`, USAR / DAR / JOGAR / CANCELAR |
| w3-bag-balls | `POKé BOLA`, `BOLA BRINDE` (PREMIER BALL), `Uma BOLA rara, feita para comemorar um evento.` |
| w3-bag-berries, w3-berry-tag | `FRUTA ORAN` (patch 0116), `Item segurado que restaura 10 PS na batalha.`; the tag: `TAM. / 3,5 cm`, `Uma FRUTA curiosa, de vários sabores.` |
| w3-mart | POKé BOLA, POÇÃO, ANTÍDOTO, CURA PARALIS., DESPERTAR with prices; `Um objeto usado para capturar POKéMON selvagens.` |
| w3-summary-info | the ability `DILÚVIO` and `Reforça ÁGUA no aperto.`, `Natureza RELAXADA` |
| w3-summary-move | `INVESTIDA`, `ROSNADURA`, `Avança contra o alvo com o corpo inteiro.` |
| w3-dex-entry, w3-dex-page-caught | `Em terra, firma as quatro patas e ergue com força pedras enormes…`; `POKéMON LAGARTA` (WURMPLE), `PESO 3,6 kg` |
| w3-class-intro | `LÍDER ROXANNE quer batalhar!` |

