#!/bin/bash
# Puts the three plug-ins with a secret scene in $1.
set -e
mkdir -p "$1"
while read -r at folder; do git fetch -q --depth 1 origin "$at"; git archive FETCH_HEAD "$folder" | tar x -C "$1"; done <<< "bce64ab678c592acffca27709b17c8222d8a0a29 ghost-echo
0742196eff6b4f4594f054d8f2d1c293747e3471 sucky-sucky
faa1c5ae1a8fd8ea89095b351b5784b55c75afa3 shreverb"
grep -h "^project" "$1"/*/CMakeLists.txt
