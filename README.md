# DOWN UNDER

A 3D game for the M-VAVE FM-1. You are a huntsman spider in a big old Australian homestead. Two rooms so far, joined by a door: the library at night, and the kitchen.

![The title page](docs/img/title.png) ![The kitchen](docs/img/kitchen.png)

## Controls

| Control | What it does |
|---|---|
| PLAY, HOME | start and pause; title page (saves your best time) |
| SELECT | turn; on the title page, choose where to start |
| K1 | tilt the view: anticlockwise looks up |
| K2 | the reel: clockwise winds the thread in, or hoists what you tied last |
| K3 | view nearer or further |
| K4 | detail: FINE or FAST |
| PRESET | the frame rate line on or off |
| Five lowest white keys | walk, back, jump, web, cut |
| Five highest white keys | the same, from the right |
| Lowest black keys | turn left, turn right |

## The web

- **WEB** with a thing in the brackets grabs it. With nothing there, it swings you to the small cross.
- **K2** reels the thing in or lets it out. Something too heavy pulls you to it instead.
- **WEB** while holding a thing ties your end of the thread where the cross is. K2 then hoists it from wherever you are.
- **CUT** lets go of what you hold, or drops what you tied last.

You can walk on every surface, and stand on the loose things. 

## The puzzles

- **The library:** get the brass key from the desk to the lock. The door swings open; walk through.
- **The kitchen:** the fridge is far too heavy to pull open. Its handle gives way under enough weight.

A room stays as you left it until you go back to the title page.

## Build

fm1-base must be at `~/fm1-base` and JieLi's toolchain at `~/.jieli/toolchain`.

    git clone https://github.com/saeen007/Down-Under ~/Down-Under
    cd ~/Down-Under
    ./sync.sh build      build the firmware, and push it here as builds/downunder-dev.fwsc
    ./sync.sh watch      the same whenever the code changes
    ./sync.sh host       run the tests in the simulator

After changing a room (`room.h`) or the textures, make `assets.h` again, from fm1-base with this app in it as `downunder`:

    gcc -O3 -march=native -ffast-math -fopenmp -w downunder/tools/make_assets.c -Idownunder -Iinclude -lm -o /tmp/mk
    /tmp/mk downunder/assets.h

`docs/play/index.html` is the game in a browser.

By Junaid Syed. GPL-3.0. Built on fm1-base by Charles Vestal (MPL-2.0). Not affiliated with M-VAVE.
