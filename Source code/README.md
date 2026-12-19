# Quest Emulator

Quest Emulator runs Meta Quest games on a Mac. No headset is needed: you see the game in the Game tab and
control it with the keyboard and trackpad.

## Using it

1. Open **Quest Emulator.app** and sign in with your Meta account.
2. Install a game from the **Library** tab. You can only install games your account owns.
3. Open the **Game** tab, press Play, then click the picture to control the game. Press Esc to get your mouse back.

| Key / input | Does |
| --- | --- |
| W A S D | Walk (left stick) |
| Trackpad | Look around |
| Q E or arrow keys | Turn and look (right stick) |
| Click / right-click | Right / left trigger |
| Space, C, F, G | A, B, X, Y |
| Tab | Menu |
| Shift / Alt | Right / left grip |
| Scroll | Move the hands forward and back |
| R | Center the view |

## Needs on the Mac

Homebrew packages `molten-vk`, `vulkan-loader`, `openssl@4` and `libidn2`.

## Building

Run `tools/macos/make-quest-emulator-app.sh <runtime folder> <output folder>` after a normal CMake build.

## License

Quest Emulator is built on open-source software. Its licenses are in the `LICENSE` file and the `LICENSES` folder.
