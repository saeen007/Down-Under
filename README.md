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

- **The library:** a note on the desk with a moth on it, a tall clock that is wrong, and a locked door.
- **The kitchen:** a fridge whose handle needs more weight than the room has. A stove that burns feet and silk, and a sink full of water, are in the way of some of it.

What you lead on a thread comes through the door with you, if it is light. Some things are fixed but can be pulled: grab them, then use K2. After about a minute without headway the game gives a hint.

<details><summary>The answers</summary>

1. Pull the lamp's cord: the moth leaves for the candle. Go to the note and read the time on it (it changes each game).
2. Grab a hand of the tall clock and turn K2 until it shows that time. The case opens and the key falls out.
3. Tie the key's thread over the door and hoist it to the lock.
4. Lead the toy block into the kitchen.
5. Grab the kettle and jump off the table: the fall tips it and puts the fire out. The pan is safe to take.
6. From the window sill, grab the plug's chain and pull. The mug is at the bottom of the sink.
7. Hang the pan, the onion, the mug and the block from the fridge's handle.

</details>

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
