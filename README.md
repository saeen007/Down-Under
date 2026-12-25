# DOWN UNDER

A 3D game for the M-VAVE FM-1. You are a huntsman spider in a big old Australian homestead. This is the first room, the library at night: a test of how well the FM-1 runs it.

![The title page](docs/img/title.png)

## Controls

| Control | What it does |
|---|---|
| PLAY | start, pause |
| HOME | title page (saves your best time) |
| SELECT | turn |
| K1 | tilt the view |
| K2 | view nearer or further |
| K3 | frame rate numbers on or off |
| K4 | detail: FINE or FAST |
| Four lowest white keys | walk, back, jump, web |
| Four highest white keys | the same, from the right: walk, back, jump, web |
| Lowest black keys | turn left, turn right |

You can walk on every surface. The web pulls you to the small cross; aimed near the moth, it catches it. A resting moth feels footsteps, so stop short and jump or shoot.

## Build

fm1-base must be at `~/fm1-base` and JieLi's toolchain at `~/.jieli/toolchain`.

    git clone https://github.com/saeen007/Down-Under ~/Down-Under
    cd ~/Down-Under
    ./sync.sh build      build the firmware, and push it here as builds/downunder-dev.fwsc
    ./sync.sh watch      the same whenever the code changes
    ./sync.sh host       run the tests in the simulator

After changing the room or the textures, make `assets.h` again, from fm1-base with this app in it as `downunder`:

    gcc -O3 -march=native -ffast-math -fopenmp -w downunder/tools/make_assets.c -Idownunder -Iinclude -lm -o /tmp/mk
    /tmp/mk downunder/assets.h

`docs/play/index.html` is the game in a browser.

By Junaid Syed. GPL-3.0. Built on fm1-base by Charles Vestal (MPL-2.0). Not affiliated with M-VAVE.
