Play Meta Quest VR games on an Apple Silicon Mac. **No headset needed.** The game shows in a window and you play with
the keyboard and mouse.

Quest Emulator is not made by, or connected to, Meta. You need to own the games you play. It does not remove or
bypass a game's ownership checks.

## What it does

- Lets you run your Meta Quest games on your Mac.
- **Store tab:** search the whole Meta Quest Store and download apps/games directly.
  Press **Download** to get a game: it uses your Meta account, and if you are not signed in
  the app asks you to sign in first.
- **Library tab:** sign in with Meta (optional) to list the games you own and install them. Or import games you expored,
- **Play tab:** the live game picture, keyboard and mouse controls for both VR controllers, sliders for head, body and
  arms, and buttons that hold a fist or a button for you. The panels you switch on or off are remembered.
- **Two game engines** (Settings > Game engine):
  - **Auto / Dynarmic JIT** (default): recompiles the game's ARM code while it runs. Works with the most games and
    shows the game inside the app window.
  - **Klepton (native, experimental):** translates a Unity game once and runs it natively. Opens its own window.
- Microphone input, online play, a live log view, game and save export, and a **streamer mode** that hides names and
  file paths.

## What works and what does not

Tested on a MacBook Neo:

| Game | Result |
| --- | --- |
| BONELAB | Plays. Smooth for the first minutes, then short stalls can appear when the Mac runs low on memory. |

## Install

1. Open the `.dmg` and drag **Quest Emulator** to Applications.
2. The app is not signed with an Apple Developer ID, so macOS blocks the first start. Right-click the app, choose
   **Open**, then **Open** again. Or run this once in Terminal:

   ```bash
   xattr -dr com.apple.quarantine "/Applications/Quest Emulator.app"
   ```
3. Start it and play.

**Requirements**

- A Mac with an Apple Silicon chip (M1 or newer). Intel Macs are not supported currently.
- macOS 13.3 (Ventura) or newer. has only been tested on macOS 27 so far. Please report
  problems on older versions.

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

- **macOS says the app is damaged or from an unidentified developer.** Do the right-click > Open step above.
- **Something else.** Open Settings > Logs, or send the file `Documents/Quest Emulator/Data/App data/logs/launcher.log`
  when you report it. Turn on Streamer mode first if you do not want your name in the log.
  

The packaging script copies every library the app needs into the app, scrubs build-machine paths from the programs
and signs everything ad hoc.

## Credits and licence

See `CREDITS.md` for the projects and libraries this is built on. The licence is in `LICENSE`, and the licences of
the libraries are in `LICENSES/`.

Meta, Quest and Oculus are trademarks of their owners. This project is not affiliated with or endorsed by Meta.
