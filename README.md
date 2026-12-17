## Arkanoid

![Arkanoid](screenshots/screenshot.png "Arkanoid")

### Description

Arkanoid is a block breaker video game. Its plot involves the starship Arkanoid being attacked by a mysterious entity from space named DOH. A small paddle-shaped craft, the Vaus, is ejected from the Arkanoid.

### How to run

```sh
make run
```

`make build` only builds the game, `make clean` removes the build folder. Without make:

```sh
cmake -S . -B build
cmake --build build
./build/arkanoid/arkanoid
```

### Features

- 8 level layouts (see [levels.h](src/levels.h)), the ball gets faster on every level
- Bricks that take 2-3 hits and indestructible bricks
- Bonuses: wide bar (W), multi-ball (M), slow ball (S), extra life (+1)
- Combo: every brick destroyed without touching the bar is worth more, up to x10
- High score, saved to `~/.arkanoid_highscore`
- Particles, ball trail and screen shake

### Controls

- Mouse or arrow keys to move
- Space or left click to launch the ball
- P to pause, the game also pauses when the window loses focus
- Esc to quit

### License

Game sources are licensed under an unmodified zlib/libpng license, which is an OSI-certified, BSD-like license that allows static linking with closed source software. Check [LICENSE](LICENSE) for further details.

_Copyright (c) 2024 Alexander Satretdinov_
