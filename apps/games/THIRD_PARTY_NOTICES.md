# Third-Party Notices

## M1 firmware and native games

The game implementations originate in the Monstatek M1 and bedge117/M1
firmware lines and are distributed under the project license in `LICENSE`.
Coin Flip and Rock Paper Scissors include the native C3 game-port history.
Queens is the Hapax-original puzzle and retains its logic and UI history.
The other games retain their original M1 implementation and license headers.

## M1 external-app SDK

The external-app declarations and relocatable-link model come from the M1
firmware and M1 SDK. `src/m1_games.h`, `src/m1_button_bar.h`, and
`src/game_compat.c` provide a small compatibility layer for the original game
loops. No firmware game object is linked into more than one external app.
