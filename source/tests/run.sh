#!/bin/bash
# Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
# SPDX-License-Identifier: GPL-3.0-only
# Tests the clock on this computer, without a board. Needs g++ and ESP-IDF ($IDF_PATH), which has cJSON.
#   run.sh            check everything
#   run.sh --accept   after changing something on purpose: take today's results as the right ones
cd "$(dirname "$0")" || exit 1
main=../main json=${IDF_PATH:?Set IDF_PATH to the ESP-IDF folder}/components/json/cJSON
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
build() { g++ -std=gnu++20 -O2 -w -I$main -I$main/core -I"$json" "$@" $main/core/*.cpp -x c "$json/cJSON.c" -lm; }
failed=0
check() { # name, file with the right answer, file with today's
  if [ "$accept" ]; then cp "$3" "$2"; echo "$1: accepted"
  elif cmp -s "$2" "$3"; then echo "$1: ok"
  else echo "$1: DIFFERENT"; diff "$2" "$3" | head -10; failed=1; fi
}
[ "$1" = --accept ] && accept=1

build -o "$work/golden" golden.cpp || exit 1
"$work/golden" >"$work/golden.txt"
check "pages and sky math" golden.txt "$work/golden.txt"

build -Isimulator -include stdarg.h -include simulator/simcore.h -o "$work/sim" \
  simulator/sim.cpp $main/{app,worker,settings}.cpp || exit 1
for scene in pages quiet alerts flyover cloudy allcloud alarm cycle tilt offline phone setup off first again hello helloleft lost; do
  echo "== $scene"; "$work/sim" $scene
done >"$work/diary.txt"
check "buttons, alarms and alerts" diary.txt "$work/diary.txt"
exit $failed
