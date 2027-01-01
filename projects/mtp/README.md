# SwitchU-MTP

The SD card on a computer over USB (MTP), for SwitchU's **USB connection** tile.

This program is Atmosphère's [haze](https://github.com/Atmosphere-NX/Atmosphere) (GPLv2, Copyright (c) Atmosphère-NX)
with a small `main.cpp` around it. It is a program of its own, **not** linked into the menu. Its source is in
`projects/mtp` and `lib/haze` of [SwitchU LilyPad](https://github.com/cristowo/SwitchU-LilyPad).

It is not started with the console: HOME starts it when the tile is turned on, and it ends, leaving the USB port and its
memory, when it is turned off. Without it (`atmosphere/contents/01000000000008FE`) only that tile stops working.
