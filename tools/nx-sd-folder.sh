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
esmeralda-nx: Pokemon Emerald nativo no Switch (compilado do pret/pokeemerald)
NRO sha1 $sha, revisao $(git -C "$ROOT" rev-parse --short=10 HEAD)

1. Copie a pasta switch/ para a raiz do cartao SD (apague um
   esmeralda-nx.nro antigo, de antes da troca de nome). Fica assim:
   sd:/switch/esmeralda-nx/esmeraldanx.nro
2. Copie o dump do SEU cartucho Pokemon Emerald (USA) para a mesma pasta,
   com qualquer nome terminado em .gba:  sd:/switch/esmeralda-nx/<nome>.gba
   (o jogo confere o sha1 f3ae088181bf583e55daf962a92bb46f4f1d07b7 de cada
   .gba da pasta e usa o que bater; sem nenhum, mostra uma mensagem de erro).
3. Abra o hbmenu (de preferencia segurando R ao abrir um jogo, modo titulo)
   e escolha "Pokémon Emerald NX".

Controles: A, B, L, R; + = Start; - = Select; direcional ou analogico
esquerdo. Segurar ZR = avanco rapido (3x). HOME sai normalmente.
Perfis: cada usuario do Switch tem o seu save. Ao abrir, o jogo usa o
perfil escolhido no HOME (forwarder na tela inicial ou hbmenu aberto por
cima de um jogo); se nao houver, usa o unico usuario do console; se houver
varios, mostra o seletor de perfil do Switch. Cancelar o seletor fecha o
jogo sem gravar nada.
Saves: salvar pelo menu do jogo grava em
sd:/switch/esmeralda-nx/saves/<usuario>/<nome>.sav (e <nome>.sav.rtc, o
relogio), com o nome do ROM, como no mGBA: <nome>.gba salva <nome>.sav, no
formato .sav do GBA (abre no mGBA; o par .gba + .sav de um emulador pode
ser copiado como esta). <usuario> e o codigo da conta em 32 digitos; o
profile.txt dentro da pasta diz o apelido. Um emerald.sav antigo continua
sendo usado enquanto nao houver <nome>.sav.
O save antigo: na primeira vez de cada usuario, os saves que estavam em
sd:/switch/esmeralda-nx/ (<nome>.sav, emerald.sav e os .rtc) sao COPIADOS
para a pasta dele. Os originais ficam onde estao e nao mudam mais; cada
usuario novo recebe a sua copia. As opcoes do port valem para todos os
usuarios.
Opcoes do port: no menu OPTION do jogo, L ou R abre a segunda pagina
(SCREEN: WIDE ou GBA; FILTER: SHARP ou NEAREST). Ficam em
sd:/switch/esmeralda-nx/settings.txt, separadas do save.
Logs de cada execucao: sd:/switch/esmeralda-nx/logs/<data-hora>/
(boot.log, frames.csv, stderr.log; crash.txt se travar).
EOF
ls -l "$DEST"
