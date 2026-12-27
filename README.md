# blackhole

A real-time Schwarzschild black hole in C and WebGL2 (Emscripten). Photon paths are integrated per pixel, showing the lensed accretion disk and starfield.

![Black hole with lensed accretion disk](docs/screenshots/1.jpg)

## Gallery

![View 2](docs/screenshots/2.jpg)
![View 3](docs/screenshots/3.jpg)
![View 4](docs/screenshots/4.jpg)
![View 5](docs/screenshots/5.jpg)
![View 6](docs/screenshots/6.jpg)

## Run

Open `blackhole.html`. Drag to orbit, scroll or pinch to approach. Needs WebGL2 with float render targets.

## Build

    ./build.sh

## Layout

- `src/blackhole.c`: setup, camera, render passes
- `src/shaders/`: ray march, history blend, glow, display
- `src/shell.html`: page and input handling

## Note

The canvas is kept within the GPU texture limit. Firefox with fingerprinting resistance reports a limit of 2048.
