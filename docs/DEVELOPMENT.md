# For whoever wants to help

[Español](DESARROLLO.md)

Where each thing is, how to try a change and how to read what the console says. For building, see the [README](../README.md#-install).

## How it is made

| Piece | What it is | Folder |
| --- | --- | --- |
| **menu** | What you see. It starts when HOME is pressed and closes when a game starts. | `projects/menu` |
| **daemon** | Takes the place of HOME (`0100000000001000`) and is always there: it opens games, listens to the HOME button and opens the menu. | `projects/daemon` |
| **common** | How those two talk. | `projects/common` |
| **manager** | The `.nro` that turns SwitchU on and off and updates it. | `projects/manager` |
| **music** | The YouTube Music service. | `projects/music`, `projects/media` |
| **mtp** | The SD card on a computer over USB. It uses Atmosphère's haze. | `projects/mtp`, `lib/haze` |
| **nxui** | The drawing library: text, images, animations, touch. | `lib/nxui` |

The daemon has little memory and cannot fail: if it closes, so does HOME. Anything that can be in the menu goes in the menu.

Inside `projects/menu/src`:

| Folder | What is there |
| --- | --- |
| `core` | The application (`WiiUMenuApp*.cpp`), the settings, folders, groups and widgets. |
| `launcher` | The list of games, opening them and their covers. |
| `widgets` | What is drawn: tiles, cartridges, boxes, backgrounds, quick settings. |
| `settings` | The windows of settings and of customizing. |
| `steamgriddb`, `themeshop`, `icons` | Artwork, themes and icon packs. |

The texts are in `romfs/i18n`, a file for each of the 13 languages. A new one goes in all of them.

## Tests

They run on the computer, in a few seconds, with no console and no devkitPro:

```bash
sudo apt install g++ zlib1g-dev nlohmann-json3-dev   # Debian, Ubuntu or WSL
sh tests/run.sh                                      # all of them
sh tests/run.sh bc7 cover_store                      # only these
```

Each one is a file with `assert`, with no framework. To be able to test something, put its logic in a header that does not include `switch.h`:
many already say so at the top.

## Trying it on the console

Use emuMMC and keep a copy of what you replace. After `xmake install -o sd_out`:

| You changed | Copy |
| --- | --- |
| The menu | `switch/SwitchU/bin/menu/main` |
| A text | `switch/SwitchU/i18n` |
| The daemon | `atmosphere/contents/0100000000001000/exefs.nsp` |

Restart after copying. If HOME does not come up, [this is how to go back](../README.md#-if-something-goes-wrong).

## Reading the logs

They are in `config/SwitchU`. `menu.log` is the latest; the earlier ones have the date in their name.

| Search for | It says |
| --- | --- |
| `=== log end ===` at the end | The menu closed well. Without it, it closed on its own. |
| `[first-frame]`, `[leave]` | The return from a game, step by step. |
| `[frame] slow` | A slow frame and what took it. Only with an empty file called `frame_log` in `config/SwitchU`. |
| `[covers]`, `[icons]`, `[steamgriddb-ui]` | Covers, icons and backgrounds. |
| `[layout-prefetch]` | Changing view. |
| `[ytmusic]`, `[switify]` | Music. |
| `[shutdown]` | What the menu waits for before a game starts. |

## What is in `config/SwitchU`

| File | What it is | Can it be deleted? |
| --- | --- | --- |
| `settings.json` | Your settings. **It can hold your SteamGridDB key and your location: do not share it.** | You lose them |
| `lock_password` | The lock screen's password. **Do not share it either.** | The password is gone |
| `layout.json`, `folders.json` | The order and the folders. | You lose them |
| `steamgriddb`, `themes`, `wallpapers`, `widgets` | What you chose or downloaded. | You lose it |
| `covers`, `cache` | Copies made to go faster. | Yes: they are made again |
| `leave_frame.bin` | The last picture of HOME. | Yes |

If a picture looks wrong, delete `covers` and `cache` with the console off before anything else.

## Before sending a change

- Small, and one thing at a time. If it can be seen, with a photo.
- `sh tests/run.sh` with no `FAIL`, and tried on a console: say which firmware and Atmosphère.
- No files of Nintendo's or of other people's: sounds, covers, logos or themes without a licence.
- No keys, no `settings.json` and no logs with your account's name.
- On the thread that draws, do not read the card. [Why](PERFORMANCE.md).
