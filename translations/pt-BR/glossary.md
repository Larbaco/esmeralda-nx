# Glossário PT-BR

Each term the catalog uses, with where it comes from. Source codes:

- **brief**: the owner's task text names it ("Pokédex", "Centro Pokémon", "Mochila", "Poké Bola").
- **BP**: Bulbapedia, "In other languages", the Brazilian Portuguese row, read on 2026-12-14
  (the tag in brackets is what Bulbapedia names as the source of that spelling). The main series
  has no Brazilian Portuguese release that Bulbapedia lists, so these are the terms of the
  official Brazilian products it does cite (Pokémon UNITE, the TCG, the anime and manga,
  and games where it says "games").
- **own**: no official term was found; our choice, open to the owner's change.

Change a term here and in the catalog (`grep -rn` the old one); `tools/translation/fit.py` re-checks the fit.

## Conventions

| Rule | Why |
|---|---|
| Names of things stay in capitals as in pret (`POKéMON`, `MOCHILA`, `TÊNIS DE CORRIDA`, `LABORATÓRIO`) | the game's own style; the 6x16 font has both cases, the original uses capitals for proper nouns and menu words |
| `POKéMON`, `POKéDEX`, `POKéNAV`, `POKé BOLA` keep the lowercase é | the é is part of the game's logo-like spelling and exists in the font |
| Species names, trainer names and the characters' names are not translated | the brief; `keep` in `translations/waves.txt` |
| Nothing that addresses the player takes a gendered ending (`pronto/pronta`, `querido/querida`) | the player is a boy or a girl; "você", verbs and "meu bem" are neutral |
| `{KUN}` is empty in the English game and stays in the text where pret has it | control-code parity is checked |
| Quotation marks are `“ ”` as pret writes them; there is no `«»` or `–` in the font | charmap |
| A name's foreign prefix ("Wild ", "Foe ") is `Selvagem ` and `Inimigo `, and sentences are rewritten so no preposition stands before it | the game concatenates prefix and name in code (`HANDLE_NICKNAME_STRING_CASE`) |
| Stat changes are participles after the stat: `ATAQUE muito reduzido!` | the game builds "{adverb}{verb}" from two strings, in English order |
| The rival's child nouns carry their possessive: `gText_Son` is `nosso filho`, `gText_Daughter` `nossa filha` | one variable, two genders |

## Terms

| English | PT-BR | Source |
|---|---|---|
| POKéDEX | POKéDEX | brief |
| POKéMON | POKéMON | brief (species names stay as pret) |
| POKéMON CENTER | CENTRO POKéMON | brief; BP "Centro Pokémon" (anime, manga) |
| BAG | MOCHILA | brief; BP "Bolsa / Mochila" |
| POKé BALL | POKé BOLA | brief; BP "Poké Bola" |
| GREAT BALL | GRANDE BOLA | BP "Grande Bola" |
| ULTRA BALL | ULTRA BOLA | BP "Ultra Bola" |
| MASTER BALL | BOLA MESTRA | BP "Bola Mestra" |
| POTION | POÇÃO | BP "Poção" |
| POKé MART | POKé MART | BP "Poké Mart" |
| TRAINER | TREINADOR | BP "Treinador Pokémon" (generic masculine) |
| GYM | GINÁSIO | BP "Ginásio" |
| GYM LEADER | LÍDER DE GINÁSIO | BP "Líder de Ginásio" |
| BADGE | INSÍGNIA | BP "Insígnia" |
| POKéMON LEAGUE | LIGA POKéMON | BP "Liga Pokémon" |
| CHAMPION | CAMPEÃO | BP "Campeão" |
| POKéMON CONTEST | CONCURSO POKéMON | BP "Concurso Pokémon" |
| SAFARI ZONE | ZONA SAFÁRI | BP "Zona Safári" |
| Wild POKéMON | POKéMON selvagem | BP "Pokémon selvagem" |
| ROUTE n | ROTA n | BP "Rota" |
| TOWN / CITY | VILA / CIDADE | own (no Hoenn place names in BP) |
| LAB | LABORATÓRIO | own |
| PROF. | PROF. | own |
| RUNNING SHOES | TÊNIS DE CORRIDA | own |
| MOM / DAD | MÃE / PAI | own |
| TM / HM | MT / MO | own, pending the item wave |
| MYSTERY GIFT / MYSTERY EVENTS | PRESENTE MISTERIOSO / EVENTOS MISTERIOSOS | own |
| NEW GAME / CONTINUE / OPTION | NOVO JOGO / CONTINUAR / OPÇÕES | own |
| SAVE / EXIT / RETIRE / REST | SALVAR / SAIR / DESISTIR / REPOUSO | own |
| FIGHT / BAG / POKéMON / RUN (battle menu) | LUTAR / BOLSA / POKéMON / FUGIR | own; BP lists "Bolsa" beside "Mochila". The second column holds 40 dots and MOCHILA is 42, so only the battle menu says BOLSA |
| BOY / GIRL | MENINO / MENINA | own |
| TEXT SPEED SLOW / MID / FAST | VEL. DO TEXTO: LENTO / MÉD. / RÁP. | own; three words must share 94 dots |
| BATTLE SCENE ON / OFF | ANIM. BATALHA: SIM / NÃO | own |
| BATTLE STYLE SHIFT / SET | ESTILO BATALHA: TROCA / FIXO | own |
| SOUND MONO / STEREO | SOM: MONO / ESTÉREO | own |
| BUTTON MODE, FRAME, TYPE | MODO BOTÕES, MOLDURA, TIPO | own |
| EXP. Points | Pontos de EXP. | own |
| LV. | NV. | BP "Nível" |
| HP | PS | own (the HP bar's "HP" is a graphic and is not translated) |
| ATTACK / DEFENSE / SPEED | ATAQUE / DEFESA / VELOCIDADE | own |
| SP. ATK / SP. DEF | AT. ESP. / DEF. ESP. | own |
| accuracy / evasiveness | precisão / evasão | own |
| fainted | desmaiou | own |
| critical hit | golpe crítico | BP "Golpe crítico" |
| super effective / not very effective | super eficaz / não foi muito eficaz | own |
| sleep, poison, burn, paralysis, ice, confusion | sono, veneno, queimadura, paralisia, gelo, confusão | BP "Dormindo/Envenenado/Queimado/Paralisado" turned into nouns; own |

### Types (6 letters at most: `TYPE_NAME_LENGTH`)

| English | PT-BR | Source |
|---|---|---|
| NORMAL | NORMAL | BP |
| FIGHT | LUTA | BP "Luta" (also "Lutador", too long) |
| FLYING | VOADOR | BP |
| POISON | VENENO | BP "Veneno" ("Venenoso" is 8 letters) |
| GROUND | TERRA | BP "Terra" ("Terrestre" is 9) |
| ROCK | PEDRA | BP |
| BUG | INSETO | BP |
| GHOST | FANTAS | own abbreviation of BP "Fantasma" (8 letters) |
| STEEL | AÇO | BP |
| FIRE | FOGO | BP |
| WATER | ÁGUA | BP |
| GRASS | PLANTA | BP |
| ELECTR | ELÉTR. | own abbreviation of BP "Elétrico" |
| PSYCHC | PSÍQ. | own abbreviation of BP "Psíquico" |
| ICE | GELO | BP |
| DRAGON | DRAGÃO | BP |
| DARK | TREVAS | BP "Trevas" (alternate; "Sombrio" is 7) |

### Moves of the slice (12 letters at most: `MOVE_NAME_LENGTH`)

| English | PT-BR | Source |
|---|---|---|
| TACKLE | INVESTIDA | BP "Investida" (games, animated series) |
| GROWL | ROSNADURA | BP "Rosnadura" (UNITE, TCG, Adventures) |
| SCRATCH | ARRANHÃO | BP "Arranhão" (games, animated series, TCG) |
| POUND | PANCADA | BP "Pancada" (games) |
| LEER | ENCARAR | BP "Encarar" (animated series, TCG) |
| WATER GUN | JATO D'ÁGUA | BP "Jato de Água" (early anime, Handbook); "Revólver d'Água" (games) is 15 letters |
| MUD-SLAP | TAPA DE LAMA | BP "Tapa de Lama" (games) |
| STRING SHOT | ESTILINGADA | BP "Estilingada" (BW103 on, TCG) |
| HOWL | UIVO | own (BP has no entry) |
| BITE | MORDIDA | BP "Mordida" (games) |

### Pokédex categories shown with " POKéMON" after them

| English | PT-BR | Source |
|---|---|---|
| WOOD GECKO (TREECKO) | GECO-ÁRVORE | own |
| CHICK (TORCHIC) | PINTINHO | own |
| MUD FISH (MUDKIP) | PEIXE-LAMA | own |
