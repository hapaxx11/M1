# M1 external games

This directory builds the ten games formerly linked into the firmware as
relocatable external applications. Clock and the built-in Games menu have been
removed. Music Player is in `apps/media/` and Hex Viewer is in `apps/tools/`.

| App | Game |
|---|---|
| `2048.m1app` | 2048 |
| `coin_flip.m1app` | Coin Flip |
| `dice.m1app` | Dice |
| `flappy.m1app` | Flappy |
| `pong.m1app` | Pong |
| `queens.m1app` | Queens, the Hapax-original puzzle |
| `rps.m1app` | Rock Paper Scissors |
| `snake.m1app` | Snake |
| `tetris.m1app` | Tetris |
| `trex.m1app` | T-Rex runner |

The normal firmware build creates these files under `build/apps/games/` and
includes them in `build/m1-assets.zip` under `apps/Games/`. Install the asset
archive on the SD card and launch each game from **Apps → Games**.

## Controls

- Arrow buttons move, select, or control the current object.
- OK starts, plays, jumps, rotates, or retries as indicated on screen.
- BACK exits the app.

Each app carries an M1 manifest with an 8 KiB task stack. The shared
`game_compat.c` adapter maps the original game display and button-bar calls to
the external-app SDK. The game implementations are independent of the firmware
image and are linked only into their corresponding `.m1app` files.

## Validation

The build compiles every app for Cortex-M33 and the asset builder rejects an
app whose ELF lacks a nonempty `.text` section or a valid `.m1meta` manifest.
Host tests cover archive contents and the empty-app regression. On-device
launch, controls, rendering, and exit/re-entry require M1 validation.
