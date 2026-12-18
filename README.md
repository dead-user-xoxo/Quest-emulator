Play Meta Quest VR games on an Apple Silicon Mac. **No headset needed.** The game shows in a window and you play with
the keyboard and mouse.

> **V1.0, first public release.** It works well for the games listed below and some games do not run yet. Please read
> **What works and what does not** before you try a game.

Quest Emulator is not made by, or connected to, Meta. You need to own the games you play. It does not remove or
bypass a game's ownership checks.

## What it does

- Runs Android Quest games (arm64) on your Mac and shows the picture in the app window.
- **Store tab:** search the whole Meta Quest Store **without signing in**. See the cover, rating, price, age rating,
  developer and description. Press **Download** to get a game: it uses your Meta account, and if you are not signed in
  the app asks you to sign in first.
- **Library tab:** sign in with Meta (optional) to list the games you own and install them. Or import games you
  already have, from a Quest over USB or from APK and OBB files.
- **Play tab:** the live game picture, keyboard and mouse controls for both VR controllers, sliders for head, body and
  arms, and buttons that hold a fist or a button for you. The panels you switch on or off are remembered.
- **Two game engines** (Settings > Game engine):
  - **Auto / Dynarmic JIT** (default): recompiles the game's ARM code while it runs. Works with the most games and
    shows the game inside the app window.
  - **Klepton (native, experimental):** translates a Unity game once and runs it natively. Opens its own window.
    Unity games only, and only on macOS 27.
- Microphone input, online play, a live log view, game and save export, and a **streamer mode** that hides names and
  file paths.
- A warning in the Play tab when your Mac runs out of memory (the game then stalls).

## What works and what does not

Tested by the author on one Mac (Apple Silicon, 8 GB of memory):

| Game | Result |
| --- | --- |
| BONELAB | Plays. Smooth for the first minutes, then short stalls can appear when the Mac runs low on memory. |
| Gorilla Tag | Starts and plays. Some textures look blocky. |
| Aim XR | Does not run (it crashes in the web view it embeds). |
| Beat Saber Demo | Does not start. It is a 32-bit game and macOS does not let the app reserve the low memory it needs. |

Every other game is **untested**. 32-bit games (older Quest titles) are not supported. Games that check for a real Quest headset (device attestation) cannot run. Reports
of other games are welcome.

## Install

1. Open the `.dmg` and drag **Quest Emulator** to Applications.
2. The app is not signed with an Apple Developer ID, so macOS blocks the first start. Right-click the app, choose
   **Open**, then **Open** again. Or run this once in Terminal:

   ```bash
   xattr -dr com.apple.quarantine "/Applications/Quest Emulator.app"
   ```
3. Start it. The first start makes the folder `Documents/Quest Emulator` and asks a few setup questions.
4. Open the **Store** tab to look for games. Sign in with Meta (Library tab) when you want to download one.

**Requirements**

- A Mac with an Apple Silicon chip (M1 or newer). Intel Macs are not supported.
- macOS 13.3 (Ventura) or newer. The app is built for this, but it has only been run on macOS 27 so far. Please report
  problems on older versions.
- 8 GB of memory is enough for light games. Heavy games such as BONELAB use most of it: close other apps first.
- Free disk space for the games (BONELAB is about 7 GB).

## Controls

| Key | Action | Key | Action |
| --- | --- | --- | --- |
| W A S D | Walk (left stick) | Click | Right trigger |
| Mouse / trackpad | Look around | Right-click | Left trigger |
| Q E or arrows | Right stick | Space / C | A / B button |
| F / G | X / Y button | Tab | Menu |
| V / B | Click left / right stick | Shift / Alt | Right / left grip |
| Scroll | Hands forward and back | R | Center the view |
| N / M | Both arms down / up | , / . | Arms together / apart |
| Z / X | Crouch / stand | 1 / 2 / 3 | Hold a fist left / right / open both |
| Esc | Give the mouse back | | |

Click the game picture to start controlling it. The mouse is hidden from the menus while you do.

## Your files

Everything is in `Documents/Quest Emulator`:

- `Games`: downloaded and imported games.
- `Data/App data`: settings, sign-in, caches and **logs** (`logs/launcher.log`, plus one log per game).
- `Data/Game data`: each game's saves, per account.

Settings > Data can export a game's files or saves to another folder. Settings > Logs shows the newest log lines.
Your sign-in is stored encrypted on your Mac and is never sent anywhere except to Meta.

## Troubleshooting

- **The game stalls or freezes.** Your Mac is probably out of memory. Close browsers and chat apps. The Play tab shows
  a warning when this happens.
- **macOS says the app is damaged or from an unidentified developer.** Do the right-click > Open step above.
- **Download says the account does not own the game.** Meta only gives a game to accounts that own it. Get it on the
  Meta Quest Store first.
- **Something else.** Open Settings > Logs, or send the file `Documents/Quest Emulator/Data/App data/logs/launcher.log`
  when you report it. Turn on Streamer mode first if you do not want your name in the log.

## Known problems

- Some games lose sound (a long streamed sound can drop out while short sounds play). The audio buffer was made larger
  on Mac to help; this is not confirmed fixed.
- The first start of a big Unity game can take minutes while shaders are prepared.
- Several accounts are supported by design (each has its own saves and library), but this has been tested with one
  account only.
- The Store search shows up to 15 results per search, because that is what the public page gives.
- Not notarized, so the first start needs the right-click step above.

## Build from source

You need the Xcode command line tools, CMake 3.28 or newer, Ninja, and these Homebrew packages: `molten-vk`,
`vulkan-loader`, `openssl@4`, `libidn2`, `sdl3`, `openjdk@21`.

```bash
tools/macos/configure-mac-build.sh    # configure (set QE_PROJECT if your folders differ)
ninja -C "<build folder>"             # build
tools/macos/make-quest-emulator-app.sh "<build folder>/bin" "<output folder>"   # makes the .app and the .dmg
```

The packaging script copies every library the app needs into the app, scrubs build-machine paths from the programs
and signs everything ad hoc.

## Credits and licence

See `CREDITS.md` for the projects and libraries this is built on. The licence is in `LICENSE`, and the licences of
the libraries are in `LICENSES/`.

Meta, Quest and Oculus are trademarks of their owners. This project is not affiliated with or endorsed by Meta.
