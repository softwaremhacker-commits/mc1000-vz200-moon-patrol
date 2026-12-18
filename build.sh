#!/bin/sh
# Recompila o Moon Patrol MC-1000 nas duas versoes de video:
#   CG6 128x192 (moon / moon-basic)
#   GR  128x64  (moon-gr / moon-gr-basic, -DGR_MODE)
# cada uma em versao TLOAD (modo de jogo) e BASIC LOAD+RUN.
# Usa o z88dk local do projeto do Freeway se existir, senao o
# do PATH.
set -e
cd "$(dirname "$0")"
for cand in \
    "$HOME/workspace/projects/freeway-mc1000/tools/z88dk" \
    "../../../../projects/freeway-mc1000/tools/z88dk" \
    "../freeway-mc1000/tools/z88dk"; do
    if [ -x "$cand/bin/zcc" ]; then
        Z88DK_HOME=$(cd "$cand" && pwd)
        PATH="$Z88DK_HOME/bin:$PATH"
        ZCCCFG="$Z88DK_HOME/lib/config"
        export Z88DK_HOME PATH ZCCCFG
        break
    fi
done
FLAGS="-create-app -m -O3 -pragma-define:CRT_ENABLE_STDIO=0 -Cz--audio -Cz--fast"
zcc +mc1000 -subtype=gaming $FLAGS -o moon src/moon.c
cp moon moon.bin
zcc +mc1000 $FLAGS -o moon-basic src/moon.c
cp moon-basic moon-basic.bin
zcc +mc1000 -subtype=gaming -DGR_MODE $FLAGS -o moon-gr src/moon.c
cp moon-gr moon-gr.bin
zcc +mc1000 -DGR_MODE $FLAGS -o moon-gr-basic src/moon.c
cp moon-gr-basic moon-gr-basic.bin
ls -lh moon.bin moon.cas moon.wav \
       moon-basic.bin moon-basic.cas moon-basic.wav \
       moon-gr.bin moon-gr.cas moon-gr.wav \
       moon-gr-basic.bin moon-gr-basic.cas moon-gr-basic.wav
