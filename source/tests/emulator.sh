#!/bin/bash
# Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
# SPDX-License-Identifier: GPL-3.0-only
# Runs the whole program in Espressif's ESP32-S3 emulator, with a pretend internet, and then uses it like a phone would.
# Needs ESP-IDF with its tools switched on (. export.sh) and the emulator: idf_tools.py install qemu-xtensa
# It takes about five minutes. The results go to the folder tests/results.
cd "$(dirname "$0")" || exit 1
out=$PWD/results build=/tmp/night-sky-clock-test port=8080
rm -rf "$out"; mkdir -p "$out" "$build"
printf 'CONFIG_ETH_USE_OPENETH=y\nCONFIG_ESP_CONSOLE_UART_DEFAULT=y\nCONFIG_ESP_TASK_WDT_PANIC=n\n' >"$build.defaults"
idf.py -C .. -B "$build" -DQEMU_TEST=1 -DROUNDS=${ROUNDS:-350} -DSDKCONFIG="$build.config" \
  -DSDKCONFIG_DEFAULTS="sdkconfig.defaults;$build.defaults" build >"$out/build.log" 2>&1 || { tail -20 "$out/build.log"; exit 1; }
python -m esptool --chip esp32s3 merge-bin --pad-to-size 16MB -o "$build/flash.bin" 0x0 "$build/bootloader/bootloader.bin" \
  0x8000 "$build/partition_table/partition-table.bin" 0x10000 "$build/nightsky.bin" >/dev/null || exit 1

python3 mock_server.py & server=$!
qemu-system-xtensa -nographic -machine esp32s3 -m 8M -drive "file=$build/flash.bin,if=mtd,format=raw" \
  -nic "user,model=open_eth,hostfwd=tcp:127.0.0.1:$port-:80" -no-reboot </dev/null >"$out/serial.txt" 2>&1 & emulator=$!
trap 'kill $server $emulator 2>/dev/null' EXIT
echo "Testing itself..."
for _ in $(seq 400); do grep -aq 'S DONE' "$out/serial.txt" && break; kill -0 $emulator 2>/dev/null || break; sleep 1; done

echo "Using the phone pages..."
phone() { curl -s -m 20 -D- -H 'Host: 127.0.0.1' "${@:3}" "http://127.0.0.1:$port$2" >"$out/$1.html"; }
send() { phone "$1" "$2" --data "$3"; sleep 2.5; }
saw() { # wait until the log has this line this many times
  for _ in $(seq 120); do [ "$(grep -ac "$1" "$out/serial.txt")" -ge "$2" ] && return; sleep 1; done
}
sleep 2
for p in "home /" "help /help" "credits /credits" "wifi /wifi" "nowhere /nope"; do phone $p; done
send sound /play s=f2; send alarm-sound /play s=a7; send turn /play s=t; send nonsense /play s=zz
send save-all /save 'full=1&place=&unit=1&clock=1&theme=2&bg=%23102030&tx=%23ffeedd&bright=80&look=1&lookw=2&sky1=1&sky2=1&sky8=1&auto=1&autos=25&home=2&agood=1&galt=35&gmag=85&gdur=60&lead=10&snd=3&iday=1&lsp=1&smin=25&suntil=16&kn0=1&kn3=1&aon=1&atime=06%3A45&arep=1&asty=4&amin=5&amsgi=6&amsg=Feed+the+cat+%26+dog&qs=0&qsw=1&qn=1&qf=21&qt=6'
saw "T live alarm" 1; phone home-after /; phone help-after /help
send bad-contrast /save 'theme=5&bg=%23ffffff&tx=%23fffffe'
send bad-color /save 'theme=5&bg=zz&tx=1'
send no-targets /save 'full=1&theme=1'
send some-fields /save 'qoff=1&bright=5&galt=99&home=9&clock=0&unit=0'
send custom /save 'full=1&theme=5&bg=%23000000&tx=%23ffffff&kn1=1&qs=1&qsw=0&atime=25%3A99'
saw "T live alarm" 3
phone other-site /save -H 'Origin: http://evil.example' -d theme=1
send move /save 'place=43.36%2C+-5.84'
saw "at the end" 1

grep -aE '^T ' "$out/serial.txt" >"$out/summary.txt"
if grep -aqiE 'guru meditation|abort\(\)|stack overflow' "$out/serial.txt"; then echo "It CRASHED. See $out/serial.txt"; exit 1; fi
grep -q 'at the end' "$out/summary.txt" || { echo "It did not finish. See $out/serial.txt"; exit 1; }
echo "It ran to the end without a crash. What it found is in $out/summary.txt"
