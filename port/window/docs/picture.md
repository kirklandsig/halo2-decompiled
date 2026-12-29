# How the picture is shown

The game draws 640 x 480 dots. This page is about how they reach the display.

## The picture: resizing and full screen

With nothing set, the window shows the console's picture: the game's own frame, each of
its pixels as it is, none blended, in the frame's own shape. (On a phone the pixels' edges
may be blended, see [below](#sharp-or-smooth-pixels).) The settings for the filter,
the fit and the display's refresh are there because a PC's display is no television. They
change how a finished frame is shown and never what the game draws. The wide picture, a
setting of the console's own, changes both.

The window opens at the frame's size times `HALO2_PORT_WINDOW_SCALE`, a whole number
from 1 to 16 or `auto`. The window itself defaults to 1. `demo.py` and the players'
start files choose `auto`. The window can be
resized by its edges and maximised, F11 or Alt+Enter switch full screen, and the way back
gives the window the size and place it had, maximised or not.

- The picture keeps its shape: as large as the window holds, centred, with black bars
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
- A frame of another size changes the window's size while the window still has the size
  the frames gave it. Once the player has given it another, that stays.
- A window resized or uncovered shows the next frame at its new size. On Windows the last frame
  is drawn again if none comes for a tenth of a second.
- The display's mode is never changed, and only `stretch` draws the picture out of its shape.

With the `nearest` filter, the default on a PC, picture column `x`, counting from 0
inside the bars, shows frame column `floor((2*x + 1) * frame_width / (2 * picture_width))`.
The same rule gives the row.

`auto` chooses the largest whole scale up to 16 that fits the desktop after allowing for
panels, the task bar and the window's frame. It uses 1 if the free room is unknown or
no scale fits. The window limits its opening size to 8,192 pixels each way.

## The wide picture

    HALO2_PORT_WIDESCREEN = 1

in `settings.txt` is the console's own setting for a wide television, which lay outside the
game and was off on a new console. The game asks for it once, as it starts. It goes on drawing
640 x 480 dots, but for a picture of 16:9, and the television stretched them. The port's setting
does both: the game draws so, and the window shows each frame a third wider, at its first size,
resized and in full screen, by each way to draw. (With `stretch` the window's shape decides.)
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

The last row is the console's too. In a half-screen view the game does use a smaller layout for the
bottom right of the player's display. The port draws the sea a little wider where the console's
stopped short of the sides
([why](../../compat/docs/picture_size.md#the-games-own-wide-setting)).

## Sharp or smooth pixels

A 1920 x 1080 display holds a picture of 1440 x 1080, 2.25 times the frame, so frame
pixels come out in two sizes. `HALO2_PORT_WINDOW_FILTER` (`--filter`) chooses:

| Filter | The picture | At a whole scale |
| --- | --- | --- |
| `nearest` (default, but on Android `sharp` is) | each pixel the frame's nearest: sharp, in two sizes | each frame pixel N x N |
| `linear` | blended from the four nearest: even and soft | soft too |
| `sharp` | first enlarged by the largest whole factor, then blended to size: sharp pixels of one size, soft only at their seams | as `nearest` |

`sharp` chooses the whole factor separately across and down. Below twice the frame's
size in both directions it gives `linear`. The SDL renderer uses a second texture for
the first step of `sharp`. If it cannot draw into one, it uses `linear` and says so.
The window surface and Windows's own calls blend on the processor.

## Two ways to draw

On Linux and the Mac `HALO2_PORT_WINDOW_RENDERER` (`--renderer`) chooses how SDL shows the
finished frame. The default, `auto`, tries `accelerated` first and falls back to
`surface`.

- **SDL's 2-D renderer** takes the frame into a texture at its own size. With
  `accelerated` the graphics card scales it. With `software` the processor does. The
  software renderer of an SDL 2 made on SDL 3 misses the window's first change of size, so
  there it gives way to the surface at that change, with one line.
- **The window's surface** (`surface`) lets `window_draw.c` write each pixel,
  8 MB a frame in full screen at 1920 x 1080, 33 MB at 3840 x 2160.

A renderer that fails (a card's device is lost behind a locked screen or in the PC's
sleep) loses only the frames it fails. One that fails for three seconds while the window
has the focus, or before it ever drew, gives way to the surface, with one line. The
opening line names the renderer, and none for the surface. Windows's own calls draw
through the system and take no notice of the setting.

## Waiting for the display's refresh

The game paces itself, and by default the window hands each frame over as it comes. On an
X11 desktop with nothing that composes its windows a frame may then change while the
display is sending the one before: a line across the picture while the view turns.
`HALO2_PORT_WINDOW_VSYNC=1` (`--vsync`) asks SDL's renderer to wait for the refresh.
If it cannot, the log says so.
It costs up to a refresh a frame, on the game's own thread. Wayland, a composed desktop and
Windows show each picture whole and need nothing; the surface and Windows's own calls have
no wait and say so. A Wayland desktop tells no refresh to a window that nobody sees, and SDL
would hold the game to 18 frames a second there. So on Wayland the window waits only while
it has the focus.

## The frame rate in the title

`HALO2_PORT_WINDOW_TITLE_RATE=1` (`--title-rate`) adds the frame rate to the title. The
players' start files turn it on. `demo.py` leaves it off. Once a second the window divides the
frames handed to it since the last count by the seconds elapsed. Frames handed to a hidden
window count too.

    Halo 2 (native port), 59.9 frames a second

## While the game loads

The window opens with the game's first frame, about a second after the start. The first
start is the longest: the game copies its maps to its own drives (at a later one the
menu's alone). It does that behind the opening film, or, where no film can be shown, under its
loading screen; then the picture is dark for three seconds until the title comes. On a slower PC that is many
seconds with no frame, or with a black one now and then. The picture is the game's alone,
so the window's title says it: `Halo 2 (native port): loading, please wait`. It says so
after two seconds without a frame, or two seconds of black frames at fewer than ten a
second. The message goes away when a frame that is not black comes within half a second
of the previous frame. Once a running level has had 150 updates (five seconds of game
time), the window leaves the message off however slowly the PC draws.

When the game waits for a disk that is away, such as a stick that was pulled out, the title
says `Halo 2 (native port): waiting for the disk with your saves` instead, in a level too.
While a close waits for a level to be saved or a session to be left, the title tells of that
alone, whatever else the game waits for.
