# How the picture is shown

The game draws 640 x 480 dots. This page is about how they reach the display.

On Linux and Windows use [settings.txt](../../README.md#settings) for full screen, fit and widescreen.
Set the other variables in the environment. With `demo.py` use the `--` options shown below.
On the [Mac](../../macos/README.md) use `options.txt`, one `NAME=VALUE` per line.

## The picture: resizing and full screen

With nothing set, the window shows the console's picture: the game's own frame, each of
its pixels as it is, none blended, in the frame's own shape. (On a phone the pixels' edges
may be blended, see [below](#sharp-or-smooth-pixels).) The settings for the filter,
the fit and the display's refresh are there because a PC's display is no television. They
change how a finished frame is shown and never what the game draws. The wide picture, a
setting of the console's own, changes both.

The window opens at the frame's height times `HALO2_PORT_WINDOW_SCALE` (`--scale`),
with the width that keeps the picture's shape. Choose a whole number from 1 to 16 or
`auto`. The window itself defaults to 1. `demo.py` and the players' start files choose `auto`.

You can resize the window by its edges or maximize it. F11 or Alt+Enter (Option+Return
on the Mac) switches full screen on and off. The window returns to its old size and
place, maximized or not. To start in full screen use `HALO2_PORT_WINDOW_FULLSCREEN=1`
(`--fullscreen`).

- The picture keeps its shape: as large as the window holds, centered, with black bars
  on two sides. This is `HALO2_PORT_WINDOW_FIT = any` in `settings.txt`, and its other two
  words follow here.
- `HALO2_PORT_WINDOW_FIT = whole` uses the largest whole multiple of the frame's height that
  fits, with the width that keeps the picture's shape. If none fits, the usual rule applies.
- `HALO2_PORT_WINDOW_FIT = stretch` draws the picture over the whole window, whatever its
  shape. No bars stay between the picture and the window's edges, and things look wider or
  taller than they are. The bars that the game draws in a story scene are a part of the
  picture and stay. You see a difference wherever the window has another shape than the
  picture. On a desktop it opens at the picture's shape, so that is mostly after a resize or in
  full screen. On Android the system gives the window its size.
- If the frame size changes, the window follows while it still has the old frame's scaled size and is out of full screen.
- If the window is resized, restored or uncovered while it takes a frame's events,
  it tries that frame again once. This also works when the first attempt
  found the window minimized or the driver refused the picture. If SDL
  reports a device reset, the renderer makes fresh textures for the retry.
  On Windows the window's own thread can also redraw the last frame if the game has
  made no attempt to draw for a tenth of a second.
- The display's mode is never changed, and only `stretch` draws the picture out of its shape.

On the window surface with `nearest` (the PC default), picture column `x`, counting from 0
inside the bars, shows frame column `floor((2*x + 1) * frame_width / (2 * picture_width))`.
The same rule gives the row.

`auto` chooses the largest whole scale up to 16 that fits the desktop after allowing for
panels, the task bar and the window's frame. It uses 1 if the free room is unknown or
no scale fits. The window reduces the scale to fit within 8,192 units each way, stopping at 1.

## The wide picture

    HALO2_PORT_WIDESCREEN = 1

turns on the console's own setting for a wide television. It is off by default.
The game reads it at start-up and draws a 16:9 picture in the same 640 x 480 dots.
The window does what the television did and shows the frame a third wider.
This holds at the opening size, after a resize and in full screen. With `stretch` the
window's shape decides.
With the usual fit, full screen on a 16:9 display has no bars.

| | The normal picture | The wide one |
| --- | --- | --- |
| a level | 4:3 | as high, a third more across |
| a scene of the story | a black bar above and below | what lies between the bars fills the picture |
| two players on one screen | one above the other | side by side |
| three | the first has the upper half | the first has the left half |
| four | a quarter each | the same |
| the menus, the letters, the display over a level, the films | as they were drawn | the same dots, a third wider |

On Android the app's page Settings has [a box for it](../../android/docs/playing.md#the-wide-picture), and one that
[stretches either picture over the whole screen](../../android/docs/playing.md#stretch-over-the-whole-screen).

In a half-screen view the game makes one exception to the last row. With the wide setting
it uses a smaller layout for the bottom right of the player's display. With either setting
the port extends the water to the edges of the view where the console's calculation fell short
([why](../../compat/docs/picture_size.md#the-games-own-wide-setting)).

## Sharp or smooth pixels

With the normal picture and the usual fit, full screen at 1920 x 1080 gives a picture
of 1440 x 1080, 2.25 times the frame. With `nearest`, each frame column then takes
two or three display columns, and likewise for the rows. `HALO2_PORT_WINDOW_FILTER`
(`--filter`) chooses:

| Filter | The picture | At whole scales |
| --- | --- | --- |
| `nearest` (default, but on Android `sharp` is) | each pixel the frame's nearest: sharp, in two sizes | each frame pixel fills a rectangle of display pixels |
| `linear` | blended from the four nearest: even and soft | soft too |
| `sharp` | first enlarged by the largest whole factor, then blended to size: sharp pixels of one size, soft only at their seams | as `nearest` |

`sharp` chooses the whole factor separately across and down. Below twice the frame's
size in both directions it gives `linear`. The SDL renderer uses a second texture for
the first step of `sharp`. If it lacks that feature or gives up trying to make the texture, it uses `linear` and says so.
The window surface and Windows's own calls blend on the processor.

## Two ways to draw

On Linux and the Mac `HALO2_PORT_WINDOW_RENDERER` (`--renderer`) chooses how SDL shows the
finished frame. The default, `auto`, tries `accelerated` first and falls back to
`surface`.

- **SDL's 2-D renderer** takes the frame into a texture at its own size. With
  `accelerated` SDL's graphics driver scales it. With `software` the processor does. The
  software renderer of an SDL 2 made on SDL 3 misses the window's first change of size, so
  there it gives way to the surface at that change, with one line.
- **The window's surface** (`surface`) lets `window_draw.c` write each pixel,
  8 MB a frame in full screen at 1920 x 1080, 33 MB at 3840 x 2160.

If the renderer fails on its first frame, the surface takes over at once. After a
successful frame the window normally skips failed frames and tries again.
If SDL's software renderer misses a resize, the surface takes over at once. The surface takes
over after three seconds of consecutive failures while the window has the focus.
Each failed frame counts for at most a tenth of a second, so a PC's sleep does not
use up the wait.

The opening line names the renderer if there is one. A later switch to the surface
gets a line of its own. Windows uses the system's own calls and ignores this setting.

## Waiting for the display's refresh

The game paces itself, and by default the window hands each frame over as it comes. On an
X11 desktop with nothing that composes its windows a frame may then change while the
display is sending the one before: a line across the picture while the view turns.
`HALO2_PORT_WINDOW_VSYNC=1` (`--vsync`) asks SDL's renderer to wait for the refresh.
If it cannot, the log says so.
The wait can cost the game's own thread up to one refresh interval per frame.
Wayland, a desktop that composes its windows and Windows already show each picture
whole. The surface and Windows's own calls cannot add a wait and say so if asked.

Wayland sends no refresh signal to a window that nobody sees, and SDL would hold
the game to 18 frames a second there. On Wayland, where SDL can change the wait,
the window turns it off when it has no focus and back on when it gains it.

## The frame rate in the title

`HALO2_PORT_WINDOW_TITLE_RATE=1` (`--title-rate`) adds the frame rate to the title.
The Windows player build and `play.sh` turn it on. `demo.py` leaves it off. Once a second
the window divides the frames since the last count by the seconds elapsed. Frames handed to a hidden
window count too. A loading or disk message takes the rate's place. The count starts
again when the message goes away. If the build has a name, it follows `Halo 2 (native port)`
in the titles shown here.

    Halo 2 (native port), 59.9 frames a second

## While the game loads

The window opens with the first valid frame it receives. The game makes [working copies of
the maps](../../runtime/docs/files.md#the-copies-of-the-maps) as it needs them.
At later starts it normally copies only the menu again. This happens behind the opening
film or the loading screen. Then the picture is dark for three seconds before the title
screen appears.

On a slow PC several seconds may pass without a frame, or with only an occasional
black frame. The window puts `Halo 2 (native port): loading, please wait` in its title
when it checks events between frames after two seconds without one, or after two seconds
of black frames at fewer than ten a second. It checks every eighth row
for color. The message goes away when a frame that is not black comes within half a second
of the previous frame. Once a running level has had 150 updates (five seconds of game
time), the window leaves the message off however slowly the PC draws.

When the game waits for a disk that is away, such as a stick that was pulled out, the title
says `Halo 2 (native port): waiting for the disk with your saves` instead, in a level too.
While a close waits for a level to be saved or a session to be left, the title tells of that
alone, whatever else the game waits for.
