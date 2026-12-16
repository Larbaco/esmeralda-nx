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

### Terms decided for waves 1 to 3 (2026-12-14)

Bulbapedia ("In other languages", Brazilian Portuguese; BP) was read again on 2026-12-14 through the
Shuttle browser, per move, ability, item and trainer class. Where BP has a row for the move or item, the
first term attested for the games, GO or UNITE wins, then the TCG, then the anime, then the manga. Where
BP has none (173 of the 309 items) or its term is longer than the window, the term is `own`.

| English | PT-BR | Source |
|---|---|---|
| BERRY | FRUTA | BP "Fruta" (games, anime, manga); a berry is `FRUTA CHERI`, never `BAGA` |
| TM / HM | MT / MO | BP "Máquina Técnica (MT)", "Máquina Oculta (MO)" |
| move (list label) | GOLPES | own, as in BP "golpe crítico" |
| ABILITY | HABILIDADE | BP |
| NATURE | NATUREZA | own (BP's "Alinhamento de atributos" names no source); a nature is a feminine adjective in capitals, read after "Natureza" |
| held item | item segurado | BP "Item de segurar" (UNITE) |
| EGG | OVO | BP |
| EVOLUTION | EVOLUÇÃO | BP |
| SECRET BASE | BASE SECRETA | BP |
| ELITE FOUR | ELITE DOS QUATRO | BP (games, anime, manga) |
| POKéBLOCK | POKéBLOCK | the font has the word as five fixed glyphs (`{POKEBLOCK}`), so it stays; BP has "Pokébloco" (anime, manga) |
| BERRY BLENDER | PROCESSADOR DE FRUTAS | BP |
| PC (the storage) | PC; the boxes: CAIXA | BP "Caixa" for the storage system |
| POKéMON DAY CARE | CRECHE POKéMON | BP "Creche Pokémon" (anime) |
| TRAINER CARD | CARTÃO DE TREINADOR | own |
| SUMMARY | RESUMO | own |
| status: paralysis, poison, burn, sleep, freeze | paralisia, veneno, queimadura, sono, congelamento | BP "Paralisado, Gravemente envenenado, Queimado, Dormindo, Congelado" turned into nouns |
| POKé DOLL, MAIL | BONECO POKé, CARTA | own |
| Pokédex category | the word that follows `POKéMON`: `POKéMON SEMENTE` | own; patch 0114 prints `POKéMON` first |
| a foreign POKéMON in battle | `ZIGZAGOON selvagem`, `MUDKIP inimigo` | patch 0112 appends the adjective; `sText_WildPkmnPrefix` is the suffix ` selvagem`, `sText_FoePkmnPrefix` ` inimigo` |
| the two sides of a double battle (`{B_ATK_PREFIX2}`...) | `time aliado`, `time inimigo` | own; they follow `O` and `do` ("O time aliado foi coberto por um véu!") |
| stat change | `ATAQUE de MUDKIP aumentou muito!` | patch 0113 puts the verb before the adverb; the stat's name has no article because the game uses one string for every sentence |
| BATTLE FRONTIER and its facilities | FRONTEIRA DE BATALHA; TORRE, CÚPULA, PALÁCIO, ARENA, FÁBRICA, PIQUE, PIRÂMIDE DE BATALHA; PASSE DA FRONTEIRA | own (BP has none) |
| CONTEST | CONCURSO | BP "Concurso Pokémon" (manga) |
| the Pokédex's measures | `1,7 m`, `6,9 kg`, a berry `2,0 cm` | patches 0115 and 0117: the data is metric; the English page converts it |
| the Pokémon's level | `NV.` in text; the game's `Lv` glyph and graphics keep `Lv` | `{LV}`, the HUD and the summary header are graphics |

### Wave 3 and the later parts of wave 1 (2026-12-14)

Written by workers from Bulbapedia's Brazilian Portuguese rows (BP) and checked against each other by the lead.
`translations/pt-BR/w3-moves.tr`, `w3-abilities.tr`, `w3-items.tr` and `w3-ribbons-classes.tr` are the
authority for every name; this lists the rules that built them.

| Area | Rule | Source |
|---|---|---|
| Moves (344 names) | 12 letters. The first attested term for the games, GO or UNITE, then the TCG, then the anime, then the manga; a longer one is shortened by dropping "de/do/da" (`DANÇA ESPADA`, `GARRA METAL`) or coined (`PSIRRAIO`). One word per family: PUNCH `SOCO`, KICK `CHUTE`, BEAM `RAIO`, BLAST `RAJADA`, WAVE `ONDA`, DANCE `DANÇA`, FURY `FÚRIA`, RAZOR `GILETE`, ABSORB `ABSORVE` | BP has a row for every move; own for the shortenings (the attested term often exceeds 12 letters) |
| Moves in text | `golpe`, `o alvo` (never `inimigo`), `recuar` (flinch), `dano de rebote` (recoil), the stats as words (`o ataque especial`) | own |
| Abilities (77) | 12 letters, same order of sources; the 144-dot line of the description is about 24 characters | BP (77 of 78 have a row), own |
| Natures (25) | feminine adjectives read after `Natureza` (`ROBUSTA`, `CORAJOSA`, `ACANHADA`, `EXCÊNTRICA`) | own |
| Items (309) | 13 letters and 80 dots; BP where it has a row (`SUPERPOÇÃO`, `BOLA MESTRA`), else built like the attested ones: balls `BOLA X`, cures `CURA X`, `PÓ`, `PEDRA`, `ESCAMA`, `CARTA X` for MAIL, `TALISMÃ`, `FAIXA`, `SINO`, `BILHETE`, `CHAVE`, `PIFE X` for the flutes, `CACO X`, `XALE X`, `ORBE X` | BP, own |
| Berries | `FRUTA CHERI`; the bare names stay (`CHERI`); `MT01` to `MT50`, `MO01` to `MO08` | BP (`Fruta`, `MT`, `MO`), pret |
| Trainer classes (66) | 12 letters, read before a name: `PESCADOR`, `MONTANHISTA` (BP), `MÉDIUM` for PSYCHIC (GO), `ÁS DO DOMO` and the other Frontier Brain titles | BP, own |
| Ribbons | `FITA`; the five contests `ESTILO`, `BELEZA`, `FOFURA`, `ESPERTEZA`, `DUREZA` | own |
| Pokédex entries | four lines, third person, metric units; a category is the word after `POKéMON` (11 letters at most; a dozen lost a word to the limit, as `TARTARUGA` for TINY TURTLE) | own |
| Frontier and battle labels | `PB` for the Battle Points (`PONTOS DE BATALHA`), ranks `NÍVEL NORMAL/SUPER/HIPER/MESTRE`, `SIMPLES/DUPLA/MÚLTIPLA`, `CHAVEAMENTO` for the tourney tree, `ADVERSÁRIO`, `MOCHILA DE BATALHA` | own |
| Link and Mystery Gift | `CARTÃO MARAVILHA`, `NOTÍCIAS MARAVILHA`, `SELO`, `SALA DE UNIÃO`, `Adaptador Sem Fio`, `bate-papo` | own |
| Mini-games | `ESMAGA-FRUTAS` (Berry Crush), `PULO POKéMON`, `COLHEITA DO DODRIO` | own |
| Pokénav, Easy Chat | the Easy Chat tabs are at most 9 characters (`SAUDAÇÕES`, `PESSOAS`, `VOZES`, `GÍRIAS`); `MATCH CALL` stays English | own |

### Wave 4

| English | PT-BR | Source |
|---|---|---|
| KNUCKLE BADGE | INSÍGNIA PUNHO | own |
| DEWFORD HALL | SALÃO DE DEWFORD | own |
| trendy phrase | expressão da moda | own. Allow space for two Easy Chat words in Dewford dialogue. |
| SEASHORE HOUSE / MR. SEA | CASA DA PRAIA / SR. MAR | own |
| BATTLE TENT | TENDA DE BATALHA | own |
| Battle Swap Tournament | Torneio de Batalhas com Troca | own |
| Set KO Tourney | Torneio de Nocaute em Ordem Fixa | own |
| CYCLING ROAD | CICLOVIA | own |
| TRICK HOUSE / TRICK MASTER | CASA DOS TRUQUES / MESTRE DOS TRUQUES | own |
| GAME CORNER / COINS | SALÃO DE JOGOS / MOEDAS | own |
| DYNAMO BADGE | INSÍGNIA DÍNAMO | own |
| MOVE TUTOR | TUTOR DE GOLPES | own |
| FOSSIL MANIAC | MANÍACO POR FÓSSEIS | own |
| HEAT BADGE / FEATHER BADGE | INSÍGNIA CALOR / INSÍGNIA PENA | own |
| WEATHER INSTITUTE | INSTITUTO DO CLIMA | own |
| MIMIC CIRCLE | CÍRCULO DA MÍMICA | own |
| MOVE DELETER | APAGADOR DE GOLPES | own |
| COVE LILY MOTEL | POUSADA COVE LILY | own |
| LILYCOVE DEPARTMENT STORE | LOJA DE DEPARTAMENTOS DE LILYCOVE | own |
| POKéMON CONTEST HALL | SALÃO DE CONCURSOS POKéMON | own |
| POKéBLOCK FEEDER | COMEDOURO DE {POKEBLOCK}S | own |
| MIND BADGE | INSÍGNIA MENTE | own |
| RAIN BADGE | INSÍGNIA CHUVA | own |
| VICTORY ROAD / HALL OF FAME | ESTRADA VITÓRIA / SALÃO DA FAMA | wave 1 map and menu labels |
| BLEND MASTER | MESTRE DA MISTURA | own |
| JUDGE / MC / appeal | JURADO / APRESENTADOR / APELO | Lilycove spectators and move menus |
| FAVOR LADY / QUIZ LADY / CONTEST LADY | DAMA DOS FAVORES / DAMA DO QUIZ / DAMA DOS CONCURSOS | own |
| TRAINER HILL / Time Board | COLINA TREINADOR / QUADRO DE TEMPOS | menu labels |
| CABLE CLUB / WIRELESS CLUB / DIRECT CORNER | CLUBE DO CABO / CLUBE SEM FIO / ESPAÇO DIRETO | own |
