# Making a HOME menu fast

[Español](RENDIMIENTO.md)

What was learned making this menu come back quickly from a game and not stutter, for anyone who writes a HOME menu, a launcher or any
homebrew full of pictures. Each section says the problem, what was done and the file where it is. The code is GPLv3: take what you need.

## What was gained

On one console, with about 150 titles and a nearly full card. Yours will give other numbers: what matters is the difference.

| | Before | Now |
| --- | --- | --- |
| First picture of HOME, back from a game, since the menu starts | 1.02–1.03 s | 0.2–0.6 s |
| The icons of the menu (about 30) | 380–700 ms | 80–150 ms |
| The covers of the screen you left | one by one | 30–180 ms, all together |
| The background of a game, decoded | 128–200 ms | ~35 ms (up to 300 while starting) |
| Changing view | up to 0.7 s waiting | 0.12 s of waiting at most |

The last row is the limit set in the code, not a measurement. The others come from `menu.log`.

The menu does not start when HOME is pressed: first the game lets go of the screen and the system opens it, usually 0.7 to 1 s (at times, 3). Counting
from the button, the picture usually comes up in 1–1.2 s and the menu is complete at 2 s. To measure it, match `daemon.log` and `menu.log` by their `tick_ms`.

## Why it is hard

The menu **starts from nothing** each time HOME is pressed: it is closed while a game runs, to leave it the memory. So nothing it had
in memory is there, and everything comes from the SD card.

And the SD card is **one queue**. The menu has a single file session (`__nx_fs_num_sessions = 1`): two threads that read do not read at
once, they take turns. Reading less, and in order, helps more than adding threads.

## 1. Keep the result, not the picture

Opening a PNG or a JPEG, decoding it, scaling it and tinting it is the expensive part. It is done once, and what comes out is kept.

| What | How it is kept | Where |
| --- | --- | --- |
| Covers and backgrounds | **BC7**, which the GPU reads as it is | [`Bc7.hpp`](../projects/menu/src/launcher/Bc7.hpp), [`CoverStore`](../projects/menu/src/launcher/CoverStore.hpp) |
| Icons | Pixels, zipped | [`ReadyIcons`](../projects/menu/src/icons/ReadyIcons.hpp) |

- **BC7 is a quarter** of RGBA8, on the card and in the GPU's memory. Nothing has to be decompressed: read and upload.
- **Not for icons.** BC7 spoils thin edges over transparency, and a flat icon is smaller zipped. Try each kind of picture.
- The width and height must be **multiples of 4**. Here up to 3 pixels of the edge are cut off.
- Compressing takes 0.1 to 0.5 s a picture. It is done **later**, when nobody is touching anything.

## 2. One file instead of thirty

Opening a file costs almost as much as reading a small one. All the covers go again in one file (`covers/all.bc7`) and the icons in
another (`cache/icons.bin`). The menu also notes, on leaving, which covers were on the screen: on the way back it reads **those first**, and
the rest afterwards.

Three rules keep this from breaking:

- **Write aside, then rename.** If the power goes, the good file is still there.
- **Save with it what it was made from** (a stamp of the original files). If a picture changes, the stamp does not match, and it is made again.
- **Never trust the file.** Cut short, from another version or not ours: it is ignored, and the picture is decoded as always.

Be careful with dates in the stamp: on this console the same file's date came out different after returning from a game. Size is safer.

## 3. Asking whether a file exists is also reading

Looking for the icons of one window took 80 ms of a frame, without opening a single one. So:

- The answers are kept in memory, "it is not there" included.
- Those needed at the start are saved in a file (`cache/posters.txt`) and **checked afterwards**, in the background.
- On the drawing thread, no `exists()`, no `stat()`, no opening files.

## 4. Threads: who goes first

[`ThreadPool.hpp`](../lib/nxui/include/nxui/core/ThreadPool.hpp) has three workers and three ways in:

| | For | Example |
| --- | --- | --- |
| `submit(task, true)` | Someone is waiting for it | The cover of the chosen game, on changing view |
| `submit(task)` | It will be seen soon | The covers of the next page |
| `submitQuiet(task)` | Nobody is waiting | Looking through the themes, compressing |

The quiet ones go **one at a time and behind the rest**. Without that, three long tasks took the three workers (one was 2.7 s long), and a
cover that takes 20 ms arrived after 700. It looked like a slow cover; it was a queue.

Long tasks ask now and then whether they should stop. A game does not start until the menu has closed, so a task that does not stop is time
that the player waits.

On the Switch, a new thread starts on **core 0**, the one that draws, with lower priority: it only works in the gaps. Move it to 1 or 2
(`moveToWorkerCores`).

## 5. Do not wait: show what there is

- Changing view waits **0.12 s** at most for its cover. Past that, the change goes ahead with the picture it had, and the new one comes in on
  the way.
- A picture is never removed until the next one is ready. An empty gap is noticed more than an old picture.
- On the way back from a game, the last picture of HOME covers the load. It is withdrawn when the screen is complete, with a limit of 0.6 s.

## 6. Moving quickly through a list

The first version waited 0.25 s after each move before loading the background, and each move began the wait again. At a medium pace it
**never** arrived. Now:

- It loads at once. It only waits when the direction is held down.
- The three neighbours on each side are read ahead.
- If the one you reach was already on its way, it is **adopted**, not cancelled and asked for again.
- While you move, the change from one to the next is shorter.

## 7. Uploading to the GPU

- A few pictures a frame, not all at once, and the most visible first.
- Text also takes that memory. Some is always left free, or the letters disappear.
- Do not destroy a texture that the last frame may still be using. Wait for the GPU, or reuse it.

## How to measure

Without measuring, we would have got it wrong several times. The view that "loaded slowly" was waiting in a queue.

1. Create an empty file `sdmc:/config/SwitchU/frame_log`. From the next start, `menu.log` notes each slow frame and **what** took it.
2. Use the menu as always, and read `config/SwitchU/menu.log`. Every line has its time.
3. Look for `slow` (frames), `splash waited` (the return), `layout-prefetch` (changing view), `[covers]` and `[icons]`.
4. Delete `frame_log` when you finish.

What is pure logic has a test that runs on the computer, and what depends on time can be **simulated** there: a false SD card with its
delays, and the same code. ThreadSanitizer also works that way, and not on the console. [How to run them](DEVELOPMENT.md#tests).

## What did not work

| Tried | Why not |
| --- | --- |
| Loading the three thumbnail files at once | They took every worker, and the background of the game came in after HOME. |
| Dropping the covers of the page you leave | Each turn of a page read them from the card again. They go only when memory is needed, the farthest first. |
| The covers of every shape in one go | After changing shape, it read 1–2 s of the old one. |
| `std::thread` with `detach()` | On libnx it throws, and the menu closes. Use `threadCreate`, or `join`. |
