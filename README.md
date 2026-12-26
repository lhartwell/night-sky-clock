# Night Sky Clock

A desk gadget for people who look up. Is it clear out tonight, or so cloudy that the telescope may as well stay
inside? It sits on your desk and tells you. It also knows when it gets fully dark, what to point the telescope at, what
the Moon is doing, when the International Space Station is flying over, and when the next rocket goes up. It runs on a
small ESP32 touch-screen board.

There are no accounts, no API keys, no ads and no tracking. You set it up from the browser on
your phone or computer.

## What it shows

- **Clock** with weather, Moon phase and the next good ISS flyover
- **ISS flyovers** for the next 10 days, with a sky map of the path, and a sound before the ones you care about
- **Weather** now and for the hours ahead
- **Moon**: how it looks, when it rises and sets, and the next four phases
- **Telescope targets** for tonight, picked for your location, your horizon and the Moon
- **Coming up**: meteor showers, planets, close pairs, eclipses and seasons, for the year ahead
- **Planets** tonight: when each is highest, and where to look
- **Rocket launches** with a countdown, and this year's launch scoreboard

It also has a gentle alarm that can tell you when it's time to stop working, quiet hours, 12 or 24-hour time, imperial or
metric units, six color styles, and a full user manual that the clock itself serves to your phone or computer.

**Made for observing, too.** In Night mode, every screen shows only red, so your eyes stay adapted to the dark
at the telescope.

All the sky math happens on the clock.

## What you need

- A [Waveshare ESP32-S3-Touch-LCD-1.54](https://docs.waveshare.com/ESP32-S3-Touch-LCD-1.54), the one with
  **Touch** in its name. Other boards won't work without changes to `source/main/board.cpp`. It comes with or
  without a battery, and both work. With a battery, charge it when it gets low. Without one, it has to stay plugged in.
- A USB-C cable that carries data
- 2.4 GHz Wi-Fi
- A computer with Chrome, Edge, or Firefox 151 or newer

You don't need a microSD card.

## Install it

**The easy way, on Windows, Mac or Linux:** plug in the board, open
**[starportbbs.com/clock](https://starportbbs.com/clock/)** and press Install. There is nothing to download.

**From a terminal on Linux:** download this project, open a terminal in its folder, plug in the board and run
`bash flash.sh`. It checks that it found the right board, and asks before it changes anything.

**With [esptool](https://docs.espressif.com/projects/esptool/), on anything:**

```
esptool --chip esp32s3 write-flash 0x0 firmware/bootloader.bin 0x8000 firmware/partition-table.bin 0x10000 firmware/nightsky.bin
```

Then follow the steps on the clock's screen. Your settings are kept when you install a newer version.

## Build it yourself

You need [ESP-IDF 5.5.1](https://docs.espressif.com/projects/esp-idf/en/v5.5.1/esp32s3/get-started/).

```
cd source
idf.py build
idf.py flash
```

### Where things are

| | |
|---|---|
| `source/main/app.cpp` | the main loop: touch, buttons, alerts, and which page is on the screen |
| `source/main/worker.cpp` | the slow work in the background: when to download and when to do the sky math |
| `source/main/fetch.cpp` | downloads |
| `source/main/web.cpp`, `web/` | the settings page and the manual |
| `source/main/settings.cpp` | what is kept in flash |
| `source/main/wifi.cpp` | joining Wi-Fi, and the setup network |
| `source/main/board.cpp` | everything that knows about this board |
| `source/main/core/` | everything that needs no hardware: pages, sky math, rules |
| `source/tools/` | the scripts that made the data files, fonts and manual pictures |
| `source/tests/` | tests that need no board ([how to run them](source/tests/README.md)) |

To make a release, change the version in three places: `VERSION` in `source/main/core/model.h`, `PROJECT_VER` in
`source/CMakeLists.txt` and `VERSION` in `flash.sh`. Then run `source/tools/genmanual.py`, build, and copy the three
`.bin` files to `firmware/`. The install page at starportbbs.com has its own copy of them, which needs updating too.

## Good to know

- The weather comes from [Open-Meteo](https://open-meteo.com/), whose free service is for **non-commercial use**.
- To get your forecast, the clock sends your location to Open-Meteo. The other services only see your internet address.
- Times and forecasts can be wrong. Don't rely on them where safety matters, and never look at the Sun without a proper
  solar filter.
- This is an independent hobby project, not made or endorsed by NASA, SpaceX, Waveshare or any of the services it uses.

## License and thanks

Copyright (C) 2026 Maka Hartwell.

Night Sky Clock is free software under [version 3 of the GNU General Public License](LICENSE). You can use it, study it,
change it and share it. If you share it or a changed version, including on a board, you have to pass on the source code
and these same freedoms.

There is one additional permission, in [NOTICE.txt](NOTICE.txt): the clock may be combined with Espressif's libraries,
some of which come only in compiled form.

The telescope target list, `source/main/core/dso_data.h`, is adapted from OpenNGC and stays under CC BY-SA 4.0. Other
parts keep their own licenses, listed in [LICENSES](LICENSES/README.txt). The clock's own Credits page thanks everyone
whose work and data it uses.
