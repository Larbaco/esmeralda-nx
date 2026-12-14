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

Not translated yet (waves 1-3): the party, bag and Pokédex screens, items,
most move names, and every map past OLDALE TOWN.
