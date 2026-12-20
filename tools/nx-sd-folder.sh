#!/usr/bin/env bash
# Lay out the SD-card folder for a real Switch: the NRO and a README, no ROM.
#
# usage: tools/nx-sd-folder.sh [DEST]
#   DEST default ~/.cache/esmeralda-nx/sd; the result is DEST/switch/esmeralda-nx/.
# The owner copies DEST/switch to the card's root and their own ROM as any *.gba file.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
NRO="$ROOT/build/nx-game/esmeraldanx.nro"
DEST="${1:-$HOME/.cache/esmeralda-nx/sd}/switch/esmeralda-nx"
[[ -f "$NRO" ]] || { echo "no NRO at $NRO; run tools/build-nx.sh" >&2; exit 1; }
mkdir -p "$DEST"
find "$DEST" -maxdepth 1 -name '*.gba' -print -quit | grep -q . && { echo "$DEST holds a ROM; refusing" >&2; exit 1; }
rm -f "$DEST/esmeralda-nx.nro" # the name before 2026-12-14
cp "$NRO" "$DEST/esmeraldanx.nro"
sha=$(sha1sum "$NRO" | cut -c1-40)
cat > "$DEST/README.txt" <<EOF
Pokémon Emerald NX para Nintendo Switch
Versão nativa baseada no pret/pokeemerald
NRO SHA-1 $sha
Revisão do pacote $(git -C "$ROOT" rev-parse --short=10 HEAD)

Instalação

1. Copie a pasta switch/ para a raiz do cartão SD. O executável fica em
   sd:/switch/esmeralda-nx/esmeraldanx.nro. Remova o antigo esmeralda-nx.nro
   se ainda estiver no cartão.
2. Coloque uma cópia do SEU cartucho Pokémon Emerald (USA) nessa mesma
   pasta. Use qualquer nome com extensão .gba. O jogo confere o SHA-1
   f3ae088181bf583e55daf962a92bb46f4f1d07b7 e avisa se não encontrar a ROM.
3. Abra o hbmenu e escolha Pokémon Emerald NX. Para usar o modo título,
   segure R ao abrir um jogo.

Controles padrão

Use o direcional ou analógico esquerdo para se mover. A, B, L e R
correspondem aos botões do GBA. + é START e - é SELECT.
X abre o mapa de Hoenn depois que você ganha a PokéNav. Y abre a mochila.
Os atalhos funcionam durante a exploração normal, quando você tem controle
do personagem. B volta ao campo.
ZR aumenta a velocidade e ZL diminui, um passo por toque. O jogo sempre
abre em 1x. O limite é 8x. Acima de 1x, o canto superior esquerdo mostra
a velocidade. A música e os sons tocam no ritmo normal em qualquer
velocidade.
Para sair, salve o jogo e abra START. Mova o cursor para ver QUIT GAME
(SAIR DO JOGO) depois de EXIT. Da primeira opção, pressione ↑ para ir
direto até lá. Confirme com YES (SIM). Você perde o progresso desde o
último salvamento. NO (NÃO) ou B cancela. Sair por esse menu fecha o log.

Opções do port

Em OPTION, pressione L ou R para abrir PORT OPTION. Se L funcionar como
A, use R. Use ↑/↓ para escolher a linha e ←/→ para trocar o valor.
- LANGUAGE (IDIOMA) alterna entre ENGLISH e PORTUGUÊS na hora. A tradução
  é parcial e o texto restante continua em inglês.
- SCREEN (TELA) alterna WIDE e GBA. FILTER (FILTRO) alterna SHARP e NEAREST.
- SPEED STEP (PASSO DE VELOC.) define o passo de ZL/ZR de 1x a 8x.
- REMAP BUTTONS (TROCAR BOTÕES) abre com A. Selecione dois botões nas
  duas primeiras linhas. Confira as ações à direita e pressione A em
  SWAP (TROCAR). B volta. RESET BUTTONS (RESTAURAR BOTÕES) restaura os
  14 comandos ao pressionar A, mantendo as outras opções.
- COMPANION (SEGUNDA TELA), desligada de início: com ela ligada, a linha
  abaixo mostra um endereço (por exemplo 192.168.1.5:8765). Abra-o no
  navegador de um celular ou tablet na MESMA rede Wi-Fi para ver a equipe, a
  batalha, o local, o treinador e a mochila ao vivo (docs/COMPANION.md).
  Qualquer aparelho nessa rede pode ver enquanto estiver ligada. Só mostra:
  ela não controla o jogo. A aba Mapa mostra Hoenn quando você tem o PokéNav.
- CONTROLE REMOTO (PHONE CONTROL), desligado de início: deixa um celular
  escolher LUTAR, os golpes e o alvo nas batalhas (FUGIR pede um segundo toque;
  BOLSA e POKÉMON só abrem o menu no console, e o texto que espera A continua
  no console). O console cria um PIN de seis dígitos e o mostra na linha PIN
  quando o cursor está em CONTROLE REMOTO ou NOVO PIN; o celular o envia uma vez.
  NOVO PIN troca o PIN e encerra todos os pareamentos. O PIN fica em texto
  puro no settings.txt: não compartilhe esse arquivo. Quem tem o PIN joga as
  batalhas; desligado, nada disso existe. Cada passo do teste no console está na seção 9 do
  docs/COMPANION.md; as linhas "companion:" do boot.log dizem o que houve.
Essas opções valem para todos os perfis e ficam em
sd:/switch/esmeralda-nx/settings.txt, separadas do save.

Perfis e saves

Cada usuário tem seu próprio save. O jogo usa o perfil escolhido no HOME
pelo atalho ou ao abrir o hbmenu sobre um jogo. Se não houver um perfil
ativo, usa o único usuário do console ou abre o seletor quando há vários.
Cancelar o seletor fecha o jogo sem gravar nada.

Salvar pelo menu do jogo grava o arquivo no formato do GBA em
sd:/switch/esmeralda-nx/saves/<usuário>/<nome>.sav. O relógio fica em
<nome>.sav.rtc. O nome acompanha a ROM, como no mGBA. O código do usuário
tem 32 dígitos e profile.txt contém o apelido. Um emerald.sav antigo
continua em uso enquanto não houver <nome>.sav.
Na primeira execução de cada perfil, o jogo copia os saves antigos de
sd:/switch/esmeralda-nx/ (<nome>.sav, emerald.sav e seus .rtc) para a
pasta do perfil. Os originais permanecem intactos.

Cada execução cria uma pasta em sd:/switch/esmeralda-nx/logs/<data-hora>/
com boot.log, frames.csv, stderr.log e, em caso de falha, crash.txt.
EOF
ls -l "$DEST"
