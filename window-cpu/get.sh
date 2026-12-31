#!/bin/bash
# Puts the plug-ins as they were before the lighter drawing in $1/old, at fixed commits, and as they are now in $1/new.
set -e
here=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$1/old" "$1/new"; to=$(cd "$1" && pwd)
while read -r branch before folder; do
  git fetch -q --depth 1 origin "$before"; git archive FETCH_HEAD "$folder" | tar x -C "$to/old"
  git fetch -q --depth 1 origin "claude/project-thread-$branch"; git archive FETCH_HEAD "$folder" | tar x -C "$to/new"
  [ ! -e "$to/old/$folder/Source/Quick.h" ] && [ -e "$to/new/$folder/Source/Quick.h" ] || { echo "old and new are mixed up"; exit 1; }
done <<< "5iwrrl a950d01880c797d88cdd11f4e83f3035ec18fb92 the-make-louder
8hbpax 374fda615bae6304015e59a022ea3dd756715186 the-lowkey-louderer
b521vp 781c759dbf6af4a72c5cf994e8c489e4dad575a0 the-make-er-cleanerer"
# The Make 'Er Cleanerer once more, with another way of drawing.
mkdir -p "$to/mix"; cp -R "$to/new/the-make-er-cleanerer" "$to/mix/"; cp "$here"/mix/* "$to/mix/the-make-er-cleanerer/Source/"
grep -h "^project" "$to"/old/*/CMakeLists.txt "$to"/new/*/CMakeLists.txt
