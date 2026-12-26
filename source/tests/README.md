# Tests

None of these need a board.

| Run | What it checks | Time |
|---|---|---|
| `./run.sh` | Draws every page in about 1,000 situations and works out the sky for eight places, then runs the main loop on a pretend clock through days of taps, tilts, alarms, flyovers and lost Wi-Fi | a few minutes |
| `./emulator.sh` | Builds the real program, runs it in Espressif's emulator against good, broken and slow servers, and saves settings from a pretend phone | 5 minutes |

`run.sh` compares with `golden.txt` (a fingerprint of each picture and calculation) and `diary.txt` (what the pretend clock
did, and when). If you meant to change something, look at the difference, then run `./run.sh --accept`.

The fingerprints were recorded on 64-bit Linux with GCC. Another compiler may round the last digit differently.

What these can't check: the screen, touch, speaker, battery and motion sensor themselves, and joining real Wi-Fi.
Try those on a board before a release.
