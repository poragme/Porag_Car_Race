# Porag Car Race

A funny 3D car racing game for Linux, written in C++ (SDL2 + OpenGL).
Race 7 AI rivals (Turbo Tuktu, Banana Bablu, Captain Kola and friends)
over 3 laps. Two modes: HARD (winding tracks, including the wet
Mountain Coast road with a blue hypercar, cliff, guardrails and street
lamps) and SIMPLE (soja rasta: a wide straight highway, slower rivals,
almost no hazards - beginner friendly).
Dodge banana peels, oil
slicks and chickens, use nitro, drift around corners, and listen to the
funny English commentary. Stylised low-poly 3D that runs smoothly on
weak PCs with integrated graphics. Single player vs AI; no online
multiplayer in this version.

## Install (.deb)

    sudo apt install ./porag-car-race_1.3.0_amd64.deb
    porag-car-race

Or open "Porag Car Race" from your app menu.

## Build from source

Needs g++, SDL2 dev files and OpenGL headers:

    make
    ./porag-car-race

## Controls

- W A S D / Arrow keys: drive
- Shift or N: nitro boost
- Space: handbrake / drift
- H: horn
- C: camera (chase / close / top)
- R: reset car to track
- P: pause, Esc: menu/quit
- Menu: M mode (HARD / SIMPLE straight road), Enter start,
  D difficulty (Easy/Normal/Hard), T track (Hard mode)

## Test

    ./porag-car-race --test

MIT License. Made by Porag Apps, Bangladesh.
