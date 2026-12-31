#!/bin/bash
# Puts the plug-ins as they are in $1/old, and with the lighter drawing in $1/new.
set -e
here=$(cd "$(dirname "$0")" && pwd); mkdir -p "$1/old" "$1/new"
for x in "5iwrrl the-make-louder" "8hbpax the-lowkey-louderer" "b521vp the-make-er-cleanerer"; do
  set -- "$1" $x
  git fetch -q --depth 1 origin "claude/project-thread-$2"
  git archive FETCH_HEAD "$3" | tar x -C "$1/old"
  if [ -e "$here/$3.patch" ]; then git archive FETCH_HEAD "$3" | tar x -C "$1/new"; (cd "$1/new" && patch -s -p1 < "$here/$3.patch"); fi
done
