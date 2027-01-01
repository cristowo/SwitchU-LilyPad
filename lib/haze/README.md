# haze

MTP server from Atmosphère (`troposphere/haze`, tag 1.11.2), GPLv2.
Copyright (c) Atmosphère-NX. https://github.com/Atmosphere-NX/Atmosphere

Vendored **only** for the `switchu-mtp` Atmosphère sysmodule
(`projects/mtp/`). SwitchU-menu does **not** link this library:
it starts it and ends it.

Changes from upstream:

- Dropped the standalone app: `main.cpp`, `console_main_loop.hpp`, `gpu_console.c`
  and its shaders.
- `ptp_object_heap.cpp`: a fixed 2 x 2 MiB object heap instead of all free
  memory minus 30 MiB, since it shares the console's memory with the menu; a failed
  allocation fails the session instead of asserting.
- `ptp_object_database.cpp`: object ids count on across sessions, from a random
  start. They began again at 1, and a computer that kept an old one could delete
  another file.
- Added `transfer_status.hpp/.cpp` and calls to it in the send, receive and
  delete operations, so the menu can show what is being transferred.
