# How the picture is shown

The game draws 640 x 480 dots. This page is about how they reach the display.

## The picture: resizing and full screen

With nothing set, the window shows the console's picture: the game's own frame, each of
its pixels as it is, none blended, in the frame's own shape. The settings for the filter,
the fit and the display's refresh are there because a PC's display is no television. They
change how a finished frame is shown and never what the game draws. The wide picture, a
setting of the console's own, changes both.

The window opens at the frame's size (640 x 480 in the game) times the scale. It can be
resized by its edges and maximised, F11 or Alt+Enter switch full screen, and the way back
gives the window the size and place it had, maximised or not.

- The picture keeps its shape: as large as the window holds, centred, with black bars
  on two sides. `HALO2_PORT_WINDOW_FIT=whole` takes the largest whole multiple of the
  frame instead, where one fits.
- A frame of another size changes the window's size while the window still has the size
  the frames gave it. Once the player has given it another, that stays.
- A window resized or uncovered shows the last frame again at once.
- The display's mode is never changed, and the picture is never stretched out of shape.

The rule for a pixel, which the tests work out again: picture column x shows frame
column floor((2x + 1) x frame width / (2 x picture width)), and rows the same.

`auto` counts the display's free room: the desktop less its panels or its task bar, and
less the window's own frame. The scale chosen stays for the run.

## The wide picture

    HALO2_PORT_WIDESCREEN = 1

in `settings.txt` is the console's own setting for a wide television, which lay outside the
game and was off on a new console. The game asks for it once, as it starts. It goes on drawing
640 x 480 dots, but for a picture of 16:9, and the television stretched them. The port's setting
does both: the game draws so, and the window shows each frame a third wider, at its first size,
resized and in full screen, by each way to draw. Full screen on a display of 16:9 then has no bars.

| | The normal picture | The wide one |
| --- | --- | --- |
| a level | 4:3 | as high, a third more across |
| a scene of the story | a black bar above and below | what lies between the bars fills the picture |
| two players on one screen | one above the other | side by side |
| three | the first has the upper half | the first has the left half |
| four | a quarter each | the same |
| the menus, the letters, the display over a level, the films | as they were drawn | the same dots, a third wider |

The last row is the console's too: the game has no wide form of them. The sea alone is a little wider than the
console's, which ended a few dots short of the sides
([why](../../compat/docs/picture_size.md#the-games-own-wide-setting)).

## Sharp or smooth pixels

A 1920 x 1080 display holds a picture of 1440 x 1080, 2.25 times the frame, so frame
pixels come out in two sizes. `HALO2_PORT_WINDOW_FILTER` (`--filter`) chooses:

| Filter | The picture | At a whole scale |
| --- | --- | --- |
| `nearest` (default) | each pixel the frame's nearest: sharp, in two sizes | each frame pixel N x N |
| `linear` | blended from the four nearest: even and soft | soft too |
| `sharp` | first enlarged by the largest whole factor, then blended to size: sharp pixels of one size, soft only at their seams | as `nearest` |

Where the picture is less than twice the frame, `sharp` is `linear`. The library's
renderer filters on the graphics card (`sharp` in two steps, through a texture of its
own). The surface and Windows's own calls blend on the processor, 6 to 8 ms a frame at
1440 x 1080 on a busy machine here.

## Two ways to draw

On Linux a frame reaches the window one of two ways, chosen as it opens:

- **the library's 2-D renderer** (`auto` where the library makes an accelerated one;
  `accelerated`; `software`): the frame goes into a texture at its own size and the
  graphics card scales it, so the window's work does not grow with its size;
- **the window's surface** (`surface`, and `auto` otherwise): `window_draw.c` writes each
  pixel, 8 MB a frame in full screen at 1920 x 1080, 33 MB at 3840 x 2160.

A renderer that fails (a card's device is lost behind a locked screen or in the PC's
sleep) loses only the frames it fails. One that fails for three seconds while the window
has the focus, or before it ever drew, gives way to the surface, with one line. The
opening line names the renderer, and none for the surface. Windows's own calls draw
through the system and take no notice of the setting.

## Waiting for the display's refresh

The game paces itself, and by default the window hands each frame over as it comes. On an
X11 desktop with nothing that composes its windows a frame may then change while the
display is sending the one before: a line across the picture while the view turns.
`HALO2_PORT_WINDOW_VSYNC=1` (`--vsync`) has the library's renderer wait for the refresh.
It costs up to a refresh a frame, on the game's own thread. Wayland, a composed desktop and
Windows show each picture whole and need nothing; the surface and Windows's own calls have
no wait and say so.

## The frame rate in the title

The title is the program's name: the console showed no frame rate. With
`HALO2_PORT_WINDOW_TITLE_RATE=1` (`--title-rate`), once a second the title gives the
frames the game presented since the last change, over their time, a hidden window's too:

    Halo 2 (native port), 59.9 frames a second

## While the game loads

The window opens with the game's first frame, about a second after the start. The first
start is the longest: the game copies its maps to its own drives (at a later one the
menu's alone). It does that behind the opening film, or, where no film can be shown, under its
loading screen; then the picture is dark for three seconds until the title comes. On a slower PC that is many
seconds with no frame, or with a black one now and then. The picture is the game's alone,
so the window's title says it: `Halo 2 (native port): loading, please wait`. It says so
once no frame has come for two seconds, or black ones at fewer than ten a second, until two
that are not black come within half a second. A level that is played never loads, however
slowly the PC draws it and however dark it is; the first five seconds of a map's own time do
not count as played, since a slow PC still makes the map ready then.
