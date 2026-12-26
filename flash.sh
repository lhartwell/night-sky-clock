#!/bin/bash
# Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
# SPDX-License-Identifier: GPL-3.0-only
# Installs Night Sky Clock on a Waveshare ESP32-S3-Touch-LCD-1.54.
# Usage: bash flash.sh            finds the board by itself
#        bash flash.sh /dev/...   uses the port you name
VERSION=22
APP="Night Sky Clock"
# with a battery inside, pulling the cable doesn't turn it off, so it has to be switched off first
AGAIN="Unplug the cable. If the screen is still on, hold the middle button until it goes dark, then let go. Now hold BOOT, plug the cable back in, let go of BOOT, and run this again."
cd "$(dirname "$0")" || exit 1
stop() { echo; echo "$*"; echo "Nothing on the board was changed."; exit 1; }
for f in bootloader partition-table nightsky; do [ -s "firmware/$f.bin" ] || stop "The file firmware/$f.bin is missing. Extract the whole zip and run this again."; done

# --- find the board
port=$1
if [ -z "$port" ]; then
  shopt -s nullglob
  ports=(/dev/serial/by-id/*[Ee]spressif*)
  if [ ${#ports[@]} -eq 0 ]; then stop "I can't see a board. $AGAIN"; fi
  if [ ${#ports[@]} -eq 1 ]; then port=${ports[0]}; else
    echo "More than one ESP32 board is plugged in:"
    for i in "${!ports[@]}"; do echo "  $((i + 1))) $(basename "${ports[$i]}")"; done
    read -r -p "Which number? (Enter to stop) " n
    [[ $n =~ ^[0-9]+$ ]] && [ "$n" -ge 1 ] && [ "$n" -le ${#ports[@]} ] || stop "No board chosen."
    port=${ports[$((n - 1))]}
  fi
fi

# --- get the flashing tool
tool="$HOME/.local/share/night-sky-clock"
if [ ! -x "$tool/bin/esptool" ]; then
  echo "Getting the flashing tool (first time only)..."
  python3 -m venv "$tool" 2>/dev/null || { sudo apt-get install -y python3-venv && python3 -m venv --clear "$tool"; } || stop "Couldn't set up Python."
  "$tool/bin/pip" install -q "esptool>=5,<6" || stop "Couldn't download the flashing tool. Check your internet."
fi
waitport() { for _ in 1 2 3 4 5 6 7 8 9 10; do [ -e "$port" ] && return; sleep 0.5; done; }
esp() { waitport; "$tool/bin/esptool" --port "$port" "$@"; }

# --- Linux only lets some accounts use USB boards
waitport
if [ -e "$port" ] && [ ! -w "$port" ]; then
  me=$(id -un); group=$(stat -Lc %G "$port")
  echo "Linux is blocking your account from using this USB port."
  echo "Your password lets this script open the port until you unplug the board."
  if [ "$group" != root ] && [ "$group" != UNKNOWN ]; then
    echo "To never be asked again, run this once, then restart the computer:"
    echo "  sudo usermod -aG $group $me"
  fi
  dev=$(readlink -f "$port")
  if command -v setfacl >/dev/null; then sudo setfacl -m "u:$me:rw" "$dev"; else sudo chmod a+rw "$dev"; fi
  [ -w "$port" ] || stop "The port is still blocked."
fi

# --- look before touching anything
echo "Looking at the board..."
info=$(esp --after no-reset flash-id 2>&1) || { echo "$info" | tail -3; stop "The board didn't answer. $AGAIN"; }
chip=$(sed -n 's/^Chip type: *//p; s/^Chip is *//p' <<<"$info" | head -1)
mac=$(sed -n 's/^MAC: *//p' <<<"$info" | head -1)
size=$(sed -n 's/^Detected flash size: *//p' <<<"$info" | head -1)
case $chip in ESP32-S3*) ;; *) stop "This board is a ${chip:-mystery chip}. $APP needs the ESP32-S3-Touch-LCD-1.54.";; esac
[ "$size" = 16MB ] || stop "This board has ${size:-an unknown amount of} storage. The ESP32-S3-Touch-LCD-1.54 has 16MB, so this looks like a different board."
tmp=$(mktemp); now="couldn't tell"
if esp --after no-reset read-flash 0x10000 0x100 "$tmp" >/dev/null 2>&1; then
  now=$(python3 - "$tmp" <<'P'
import sys
d = open(sys.argv[1], 'rb').read()
t = lambda a, n: ''.join(c for c in d[a:a + n].split(b'\0')[0].decode('ascii', 'replace') if c.isprintable())
if d[:256] == b'\xff' * 256: print('nothing (blank)')
elif d[32:36] == bytes.fromhex('3254cdab'):
    name, ver = t(80, 32), t(48, 32)
    if name == 'nightsky': print('Night Sky Clock' + (' version ' + ver if ver not in ('', '1') else ' (an earlier copy)'))
    else: print((name + ' ' + ver).strip() or "couldn't tell")
else: print("couldn't tell")
P
)
fi
rm -f "$tmp"

echo
echo "  Board:         $chip, $size"
echo "  Board ID:      ${mac:-unknown}"
echo "  Port:          $port"
echo "  On it now:     $now"
echo "  Will install:  $APP version $VERSION"
echo
echo "This is made for the Waveshare ESP32-S3-Touch-LCD-1.54."
echo "It replaces the program that is on the board now."
read -r -p "Install it on this board? Type yes: " a
[ "${a,,}" = yes ] || stop "Stopped."

if esp --chip esp32s3 --baud 460800 write-flash 0x0 firmware/bootloader.bin 0x8000 firmware/partition-table.bin 0x10000 firmware/nightsky.bin; then
  echo; echo "Done! Version $VERSION is installed. The clock restarts by itself. If the screen stays dark, unplug the cable, wait a few seconds, and plug it back in."
else
  echo; echo "That didn't finish, so the board may not start. It isn't harmed. $AGAIN"; exit 1
fi
