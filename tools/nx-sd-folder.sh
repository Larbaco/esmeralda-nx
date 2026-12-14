#!/usr/bin/env bash
# Lay out the SD-card folder for a real Switch: the NRO and a README, no ROM.
#
# usage: tools/nx-sd-folder.sh [DEST]
#   DEST default ~/.cache/esmeralda-nx/sd; the result is DEST/switch/esmeralda-nx/.
# The owner copies DEST/switch to the card's root and their own ROM as any *.gba file.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
NRO="$ROOT/build/nx-game/esmeralda-nx.nro"
DEST="${1:-$HOME/.cache/esmeralda-nx/sd}/switch/esmeralda-nx"
[[ -f "$NRO" ]] || { echo "no NRO at $NRO; run tools/build-nx.sh" >&2; exit 1; }
mkdir -p "$DEST"
find "$DEST" -maxdepth 1 -name '*.gba' -print -quit | grep -q . && { echo "$DEST holds a ROM; refusing" >&2; exit 1; }
cp "$NRO" "$DEST/esmeralda-nx.nro"
sha=$(sha1sum "$NRO" | cut -c1-40)
cat > "$DEST/README.txt" <<EOF
esmeralda-nx: Pokemon Emerald nativo no Switch (compilado do pret/pokeemerald)
NRO sha1 $sha, revisao $(git -C "$ROOT" rev-parse --short=10 HEAD)

1. Copie a pasta switch/ para a raiz do cartao SD. Fica assim:
   sd:/switch/esmeralda-nx/esmeralda-nx.nro
2. Copie o dump do SEU cartucho Pokemon Emerald (USA) para a mesma pasta,
   com qualquer nome terminado em .gba:  sd:/switch/esmeralda-nx/<nome>.gba
   (o jogo confere o sha1 f3ae088181bf583e55daf962a92bb46f4f1d07b7 de cada
   .gba da pasta e usa o que bater; sem nenhum, mostra uma mensagem de erro).
3. Abra o hbmenu (de preferencia segurando R ao abrir um jogo, modo titulo)
   e escolha "Pokemon Emerald (esmeralda-nx)".

Controles: A, B, L, R; + = Start; - = Select; direcional ou analogico
esquerdo. Segurar ZR = avanco rapido (3x). HOME sai normalmente.
Salvar pelo menu do jogo grava o save com o nome do ROM, como no mGBA:
<nome>.gba salva em sd:/switch/esmeralda-nx/<nome>.sav, no formato .sav do
GBA (abre no mGBA; o par .gba + .sav de um emulador pode ser copiado como
esta). Um emerald.sav antigo continua sendo usado enquanto nao houver
<nome>.sav.
Opcoes do port: no menu OPTION do jogo, L ou R abre a segunda pagina
(SCREEN: WIDE ou GBA; FILTER: SHARP ou NEAREST). Ficam em
sd:/switch/esmeralda-nx/settings.txt, separadas do save.
Logs de cada execucao: sd:/switch/esmeralda-nx/logs/<data-hora>/
(boot.log, frames.csv, stderr.log; crash.txt se travar).
EOF
ls -l "$DEST"
