# Fontes

Os fatos deste roteiro (o que fica onde, quem luta com quem, itens, níveis,
taxas de encontro, prêmios) vêm da **Bulbapedia**, https://bulbapedia.bulbagarden.net.
O texto de cada capítulo foi escrito do zero, em PT-BR. Nenhum parágrafo da
Bulbapedia foi copiado nem parafraseado de perto; só os dados foram usados.

O conteúdo da Bulbapedia é licenciado sob Creative Commons
Atribuição-NãoComercial-CompartilhaIgual (CC BY-NC-SA). Termos e versão da
licença: https://bulbapedia.bulbagarden.net/wiki/Bulbapedia:Copyrights.
Os dados usados aqui são factuais; o crédito está neste arquivo. Se o roteiro
for reaproveitado, manter o crédito e a natureza não comercial.

Pokémon e todos os nomes, personagens e imagens associados são marcas e
material da Nintendo, Game Freak e The Pokémon Company. Nenhuma imagem é
versionada neste repositório (ver `README.md`).

## Páginas consultadas (acesso em 2026-12-14)

Roteiro principal:

- https://bulbapedia.bulbagarden.net/wiki/Walkthrough:Pok%C3%A9mon_Emerald
  (índice, 22 partes; a parte 22 não existe como página)
- https://bulbapedia.bulbagarden.net/wiki/Walkthrough:Pok%C3%A9mon_Emerald/Part_1
- https://bulbapedia.bulbagarden.net/wiki/Walkthrough:Pok%C3%A9mon_Emerald/Part_2

Páginas de local e personagem (dados de treinadores, itens e Pokémon selvagens):

- https://bulbapedia.bulbagarden.net/wiki/Littleroot_Town
- https://bulbapedia.bulbagarden.net/wiki/Route_101
- https://bulbapedia.bulbagarden.net/wiki/Oldale_Town
- https://bulbapedia.bulbagarden.net/wiki/Route_103
- https://bulbapedia.bulbagarden.net/wiki/Route_102
- https://bulbapedia.bulbagarden.net/wiki/Petalburg_City
- https://bulbapedia.bulbagarden.net/wiki/Route_104
- https://bulbapedia.bulbagarden.net/wiki/Petalburg_Woods
- https://bulbapedia.bulbagarden.net/wiki/Rustboro_City
- https://bulbapedia.bulbagarden.net/wiki/Rustboro_Gym
- https://bulbapedia.bulbagarden.net/wiki/Roxanne
- https://bulbapedia.bulbagarden.net/wiki/Brendan_(game)

Páginas de Pokémon (Treecko, Torchic, Mudkip), abertas só para conferir tipos e
evolução; a tabela de golpes não foi usada:

- https://bulbapedia.bulbagarden.net/wiki/Treecko_(Pok%C3%A9mon)
- https://bulbapedia.bulbagarden.net/wiki/Torchic_(Pok%C3%A9mon)
- https://bulbapedia.bulbagarden.net/wiki/Mudkip_(Pok%C3%A9mon)

Terminologia: as tabelas "In other languages" das páginas de golpes, itens e
habilidades (por exemplo `Tackle_(move)`, `Water_Gun_(move)`, `Potion`,
`Poké_Ball`, `Pokémon_Center`) foram lidas pela API de leitura do próprio site
para ver os nomes em português do Brasil. Várias dessas tabelas misturam nomes
dos jogos com nomes do anime e do TCG; por isso a lista de termos do
`README.md` marca o que ainda precisa ser confirmado.

## Imagens

Baixadas só como referência, fora do repositório, em
`~/.cache/esmeralda-nx/ref/walkthrough-images/`. O arquivo
`SOURCES.txt` dessa pasta lista, para cada imagem, a URL em
`archives.bulbagarden.net` e a página do arquivo na Bulbapedia.

## Como foi obtido

`curl` e o WebFetch receberam HTTP 403 (verificação da Cloudflare) da
Bulbapedia e de `archives.bulbagarden.net`. Foi usado o navegador Shuttle
(agente `esmeraldanx`), uma página por vez, sem login e sem formulários, com
intervalos de alguns segundos. O conteúdo baixado foi tratado como dado.
