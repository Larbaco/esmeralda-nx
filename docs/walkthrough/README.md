# Roteiro de Pokémon Emerald (USA) — protótipo

Primeiro rascunho de um passo a passo de Pokémon Emerald, em português do Brasil,
somente texto. É um roteiro/esboço, não uma implementação: nada aqui descreve
como o conteúdo seria mostrado dentro do jogo. O dono do esmeralda-nx pode
transformá-lo depois em um guia embutido.

Status: protótipo. Cobertura detalhada do início do jogo até o primeiro Ginásio
(Roxanne, Rustboro). O resto do jogo está só como esboço de capítulos.

Os fatos (onde fica cada item, quem luta com quem, níveis, taxas) vêm da
Bulbapedia; o texto é próprio. Ver `FONTES.md` (créditos e páginas) e `NOTAS.md`
(incertezas e diferenças do Emerald).

## Formato escolhido e por quê

- **Um arquivo por capítulo** (`01-...md`, `02-...md`), cada um cobrindo um trecho
  jogável curto (uma ou duas rotas/cidades). Capítulos curtos são fáceis de
  revisar, de ligar a uma tela do jogo mais tarde e de conferir contra uma
  gravação.
- **Seções fixas, sempre na mesma ordem:** Objetivo, Passo a passo, Treinadores,
  Itens, Pokémon selvagens, Dicas, Referências de imagem. Quem só quer seguir os
  passos lê o "Passo a passo"; quem prepara um teste lê "Treinadores" e "Itens"
  como lista de conferência.
- **Passos numerados em ordem de jogo.** Cada passo é uma ação concreta (ir a,
  falar com, escolher, lutar com, pegar). O identificador de um passo é
  `capítulo.passo`, por exemplo `03.5` (capítulo 03, passo 5). Um script de
  replay pode citar esses identificadores.
- **Dados em tabelas simples**, para serem lidos por pessoas e fáceis de
  converter em dados depois: treinador, Pokémon e nível, prêmio em dinheiro.
- **Marco de conclusão** no fim do "Objetivo" de cada capítulo: o estado do jogo
  que mostra que o capítulo terminou (por exemplo "tem a Insígnia Pedra").
- **Imagens só por nome de arquivo**, como `(ref: route101-map.png)`. As imagens
  ficam fora do repositório (ver abaixo).

### Convenções do texto

- Nomes de espécies ficam como no jogo (Zigzagoon, Treecko...).
- Nomes de lugares ficam em inglês (Littleroot Town, Petalburg Woods), porque os
  jogos de Hoenn não têm nomes oficiais em PT-BR para eles. "Route" vira "Rota".
- Classes de treinador ficam em inglês (Youngster, Bug Catcher, Lass...), pelo
  mesmo motivo.
- Dinheiro em `₽`. Níveis como `Nv.`. Gênero do Pokémon (♂/♀) só quando a fonte
  traz, e só se for útil.
- Itens e golpes: nome em PT-BR oficial quando existe; quando não há certeza, o
  nome em inglês vai entre parênteses.

### Termos usados

| Inglês | PT-BR adotado | Observação |
|---|---|---|
| Poké Ball | Poké Bola | oficial |
| Great Ball | Grande Bola | confirmar |
| Premier Ball | Premier Ball | sem tradução segura |
| Pokémon Center | Centro Pokémon | oficial |
| Poké Mart | Poké Mart | sem tradução segura |
| Bag | Mochila | oficial |
| Gym | Ginásio | oficial |
| Badge | Insígnia | oficial |
| Stone Badge | Insígnia Pedra | nome da insígnia traduzido do inglês; confirmar |
| Gym Leader | Líder de Ginásio | oficial |
| Potion | Poção | |
| Super Potion | Super Poção (Super Potion) | confirmar |
| Antidote | Antídoto | |
| Parlyz Heal | Parlyz Heal (cura de paralisia) | confirmar |
| Awakening | Despertar | |
| Escape Rope | Corda de Fuga | |
| Repel | Repel (repelente) | confirmar |
| Berry | Fruta (por exemplo "Fruta Oran", Oran Berry) | "Fruta" é o termo dos jogos; nomes por fruta a confirmar |
| TM / HM | MT / MO | MT39 = Rock Tomb, MO01 = Cortar |
| Running Shoes | Tênis de Corrida | confirmar |
| Tackle | Investida | |
| Scratch | Arranhão | |
| Pound | Pancada | |
| Growl | Rosnadura (Growl) | confirmar |
| Leer | Encarar (Leer) | confirmar |
| Ember | Brasa | |
| Water Gun | Revólver d'Água | |
| Absorb | Absorção (Absorb) | confirmar |
| Mud-Slap | Tapa de Lama | |
| Rock Tomb | Tumba de Rochas | |
| Rock Throw | Lançamento de Rocha | |
| Bullet Seed | Projétil de Semente | |
| Cut | Cortar | |
| Surf | Surfar | |
| Types | Normal, Fogo, Água, Planta, Elétrico, Gelo, Lutador, Veneno, Terra, Voador, Psíquico, Inseto, Pedra, Fantasma, Dragão, Sombrio, Aço | |

A coluna "Observação" diz o que ainda precisa ser conferido. Onde o termo está
marcado "confirmar", os capítulos trazem o inglês entre parênteses na primeira
menção.

## Imagens de referência

As imagens (mapas, plantas de ginásio, sprites) são material da Nintendo e da
Bulbapedia. Elas foram baixadas só como referência, **fora do repositório**:

`~/.cache/esmeralda-nx/ref/walkthrough-images/`

com um `SOURCES.txt` que lista, para cada arquivo, a URL da imagem e a página do
arquivo na Bulbapedia. Nenhuma imagem é versionada aqui. Os capítulos só citam
os nomes dos arquivos.

## Capítulos

A coluna "Bulbapedia" diz que parte do walkthrough da Bulbapedia o capítulo
segue. Capítulos 01 a 07 estão detalhados; os demais são só esboço (uma linha
cada).

| # | Capítulo | Estado |
|---|---|---|
| 01 | Littleroot Town e a casa: escolher gênero e nome, acertar o relógio, conhecer os vizinhos. (Bulbapedia, parte 1) | detalhado: `01-littleroot-e-a-casa.md` |
| 02 | Rota 101: salvar o Prof. Birch, escolher Treecko, Torchic ou Mudkip, laboratório. (parte 1) | detalhado: `02-rota-101-e-o-inicial.md` |
| 03 | Oldale Town, Rota 103: Poção grátis, primeira luta contra o rival, Pokédex, Poké Bolas e Tênis de Corrida. (parte 1) | detalhado: `03-oldale-rota-103-e-o-rival.md` |
| 04 | Rota 102 e Petalburg City: treinadores, Norman e Wally capturando Ralts. (parte 1) | detalhado: `04-rota-102-e-petalburg-city.md` |
| 05 | Rota 104 (sul) e Petalburg Woods: praia, Team Aqua Grunt, Grande Bola. (parte 2) | detalhado: `05-rota-104-sul-e-petalburg-woods.md` |
| 06 | Rota 104 (norte) e Rustboro City: loja de flores, MO01 Cortar, escola, troca de Seedot. (parte 2) | detalhado: `06-rota-104-norte-e-rustboro-city.md` |
| 07 | Ginásio de Rustboro: Roxanne (Pedra), Insígnia Pedra e MT39. (parte 2) | detalhado: `07-ginasio-de-rustboro.md` |
| 08 | Rota 116 e Túnel Rusturf: resgatar o Wingull do Sr. Briney, entregar as Devon Goods, segunda luta com o rival. (partes 2 e 3) | esboço |
| 09 | Rotas 105 a 109 e Dewford Town: Ginásio de Dewford (Brawly, Lutador), Granite Cave e a carta para Steven. (parte 3) | esboço |
| 10 | Slateport City, Museu Oceânico (Team Aqua), Rota 110 e Casa do Truque; terceira luta com o rival. (parte 4) | esboço |
| 11 | Mauville City: Ginásio (Wattson, Elétrico), Rota 117, Verdanturf Town e o Túnel Rusturf com Wally. (parte 5) | esboço |
| 12 | Rotas 111 a 114, Fiery Path, Fallarbor Town e a primeira visita a Meteor Falls. (partes 6 e 7) | esboço |
| 13 | Rota 115, Mt. Chimney (Team Magma), Jagged Pass e Lavaridge Town: Ginásio (Flannery, Fogo). (parte 7) | esboço |
| 14 | Deserto da Rota 111, Mirage Tower e Ginásio de Petalburg (Norman, Normal). (parte 8) | esboço |
| 15 | Abandoned Ship, New Mauville e Rota 118. (parte 9) | esboço |
| 16 | Rotas 119 e 120, Weather Institute e Fortree City: Ginásio (Winona, Voador). (partes 10 e 11) | esboço |
| 17 | Rotas 121 e 122, Safari Zone, Mt. Pyre, Rota 123 e o esconderijo da Team Magma em Jagged Pass. (partes 11 e 12) | esboço |
| 18 | Lilycove City, esconderijo da Team Aqua, Mossdeep City e Space Center: Ginásio (Tate e Liza, Psíquico). (partes 13 e 14) | esboço |
| 19 | Shoal Cave, Rotas 125 a 128, Seafloor Cavern e Sootopolis City: Cave of Origin. (partes 15 e 16) | esboço |
| 20 | Rotas 129 a 134, Pacifidlog Town, ruínas dos Regi, Sky Pillar (Rayquaza) e Ginásio de Sootopolis (Juan, Água). (partes 16 e 17) | esboço |
| 21 | Ever Grande City, Victory Road e Liga Pokémon: Sidney, Phoebe, Glacia, Drake e o Campeão Wallace. (partes 18 e 19) | esboço |
| 22 | Pós-jogo: Safari Zone ampliada, cavernas especiais, Trainer Hill, S.S. Tidal e a Battle Frontier. (partes 20 e 21) | esboço |

As oito insígnias do Emerald, na ordem do roteiro da Bulbapedia: Pedra
(Roxanne), Punho (Brawly), Dínamo (Wattson), Calor (Flannery), Equilíbrio
(Norman), Pena (Winona), Mente (Tate e Liza) e Chuva (Juan). Os nomes de insígnia
fora da Pedra ainda não foram conferidos em PT-BR e são tradução livre do
inglês (Stone, Knuckle, Dynamo, Heat, Balance, Feather, Mind, Rain).

A Bulbapedia também lista uma "parte 22" (Faraway Island, Southern Island, Birth
Island, Navel Rock) que não existe como página; essas ilhas dependem de eventos
e ficam fora deste roteiro.

## Arquivos desta pasta

- `README.md` — este arquivo.
- `FONTES.md` — fontes e créditos.
- `NOTAS.md` — incertezas e diferenças do Emerald em relação ao Ruby/Sapphire.
- `01-...md` a `07-...md` — capítulos detalhados.
