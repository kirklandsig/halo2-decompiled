# What a desktop does, and what the window does about it

How the window behaves on Windows and on Linux desktops. On Linux the window uses the SDL 2 library.
On Windows it calls the system directly.

Some Linux systems supply SDL 2 as a layer over SDL 3. Look for `window library`
in the log. If the third number of the SDL version is 50 or more, as in 2.32.70,
the port treats it as SDL 2 built on SDL 3. This page says where the two differ.

## What it does

- **Hidden or minimized**, the window draws nothing and still answers; the first frame
  after it comes back is whole. A minimized window lets the display rest. A Wayland desktop
  does not tell a program that its window is minimized: there the window goes on drawing,
  and lets the display rest whenever it does not have the focus. A restore
  alone need not bring the focus back. On either backend the game can
  go on while the window is away.
- With capture on, **the mouse** stays in the game while its window has focus,
  even in menus, and Alt+Tab gives it back.
- **The display stays on** during play, since a gamepad does not count as the
  user's input for a screen saver.
- **Scaled displays.** On Windows the program asks to use each display's own scale.
  If Windows refuses or lacks that call, the program asks for the main display's scale.
  On a Wayland
  desktop the window's sizes are in the desktop's units, and a graphics card draws the
  picture in the display's own pixels. Where the processor draws, that would take four
  times as long at a scale of 200 %, so there the desktop enlarges the picture, which
  softens it.
- **Signals.** The library's handlers for the interrupt and the termination signal are off. A
  handler the program sets for the interrupt is run by the close as Ctrl+C would run it.
- **One read of each gamepad.** On Linux the window starts only SDL's video part.
  The [runtime](../../runtime/docs/gamepads.md) reads the gamepads.

## What a real Windows PC does

Windows's own calls (`window_system*.c`) take care of what a PC does and Wine does not show.
The window works on real PCs with Windows 11. The tests put stand-ins in the place of the
system's calls, and no player has reported yet on most of the cases below.

- *Displays.* A window moved to a display of another scale takes the place the system
  suggests and keeps its size to the eye. When the display of a full-screen
  window is unplugged, the way back puts the window on a display that is there, in reach and
  with that size.
- *Keys.* A key with no scan code (a keyboard on the screen, a remote desktop) is known by its
  virtual key. Pause and Num Lock share a code and are told apart. The left control key that
  many layouts make up before the right Alt key is left out. Of two Shift keys held at once,
  the release of the first is noticed though no message tells it.
- *Shortcuts.* While the window has the focus it turns off the shortcuts for Sticky Keys,
  Toggle Keys and Filter Keys, leaving each one the player uses alone. It puts them back when
  it loses focus or the program ends. Ctrl+Escape opens the Start menu. The window infers
  the shortcut from losing focus with Ctrl held and gives the game a press of Escape.
  With the usual keys that pauses the game. The Windows key and Alt+Tab work as usual.
- *The mouse.* A remote desktop or a virtual machine may report the pointer's position.
  The window takes the difference between successive positions as the mouse's motion.
  A button let go outside the window is not lost.
- *The pointer.* If another program frees the pointer, or the window failed to hold it
  inside, the window tries again within about a second. A click on the title bar that makes
  the window active leaves the pointer free until the button is up.
- *The program's text window* can come up after the game's on a busy PC and take the front, and
  with it the keys and gamepads. For its first 30 seconds the game's window takes the front
  back from the text window, three times at most. It stops trying at the first key or mouse
  button pressed in the game's window.
- *Answering.* When the game handles messages, it checks even an empty queue at the next poll
  after a second. The system puts no "not responding" picture over the window. The input method editor is off.
- *Signing out or shutting down Windows* [ends the game](closing.md#closed-in-a-campaign-level) without a
  save. With its own thread the window waits up to 2 s for the game to leave a session with other machines.
  The window allows up to 4 s for the program's exit-time functions before answering Windows.
- *Another program's hook* may hold the window's thread for good. The game
  waits as long as it takes for the window to open. When the game sends that thread
  a message, it waits up to 2 s for the answer.

## Held by its title bar

While a player holds a window by its title bar or a border, or has its system menu open,
Windows keeps the messages of the window's thread in a loop of its own until the button is
up. With the game's thread there, the game, its sound and a network game's other machines
would stand still that long. So with Windows's own calls the window has a thread of its own,
which opens it, takes its messages and does nothing else.

- The game's thread draws each frame straight into the window. What it asks of the window (a
  size, full screen, the mouse, the title) goes to the window's thread as a message. After startup
  that thread handles messages independently of the game's. The first poll
  posts the message that tells it to start taking queued events.
- The last frame is kept, and the window's thread draws it again when the window is uncovered
  or resized and the game has not tried to draw for a tenth of a second, as while a level loads.
- Windows takes the release of the button that began the loop. So the window releases
  all keys and buttons as the loop begins and ignores presses until it ends. A key
  still down afterwards counts from its next press. The pointer is free meanwhile.
- Outside such a hold the full-screen key and the close are answered at once, whatever the
  game does. After a close the game may first [save the level](closing.md).

With `HALO2_PORT_WINDOW_THREAD=0`, or where no thread can be started (one line says so), the
game's thread does it all, and a hold stops the game. The window library wants its window and
its drawing on one thread: on Linux nothing is lost by it, since the desktop moves windows
itself.

## Answered within a long frame

The window checks for events at each presented frame and each time the presenting
thread reads the keyboard's gamepad port. Drawing on the processor or loading can take seconds
between checks. The desktop may then offer to end the program.

During drawing, `port_target_window_answer()` in `port/graphics/graphics_present.c`
calls `port_window_answer()` if the window is wanted. The latter takes waiting
events at most once every 50 ms, draws nothing and keeps the title up to date.
With no window open it reads one flag and returns.

When the game's thread takes the events, the [counts](scripts_and_counts.md#the-windows-own-cost)
give the longest gap between checks for events and the number of gaps of half a second or more.
The Vulkan code checks for events while it waits for drawing to finish. A single call to the
driver, such as making a pipeline, can still hold up the game's thread. On Windows the window's
own thread takes its messages meanwhile.

## Full screen and the display's size

Full screen covers the display the window is on, at the desktop's own mode. With the window
library that is the library's own full-screen mode. On Windows the window loses its frame and
can still be minimized by the desktop. Windows's own calls read the display's
place from the first that gives one: the display the system names for the window, the desktop
window's rectangle, the screen's width and height, the last reading that gave a size.

On Windows the window's thread checks the bounds of the display every 50 ms outside the
system's move, resize and menu loops. Without that thread the checks follow the events.
If the full-screen window no longer fits, it is fitted again once the bounds have held for
250 ms, or at the next check after a display change message. A minimized
window remembers that message until it can check the display. Under Wine the display can
report no size while another program starts in the same prefix. If the system cuts the
window's size then, the window asks for its size again up to three times once the display
reports a size.

## A player's first hour

What a desktop does to a player of keyboard and mouse, and what the window does about it
(found on GNOME with Wayland and its X server, with SDL 2.30 and with one made on SDL 3).
In the last column `pc` is a [test mode with `--wine`](tests_on_windows.md).
Run the searches named by their C files with `python3 port/small_tests.py port/window/`.
The other names are groups of checks. Look for them after PASS or FAIL in
[the test output](../README.md#tests). `system` and `wine` are in the
`made-up-system` runs, the others in `made-up-library`.

| What happens | What the window does | Test |
| --- | --- | --- |
| the way back from full screen puts an X window lower by its title bar's height each time | the place from before is kept, and a shift of at most 100 pixels undone | `place` |
| a Wayland desktop holds the pointer only for a mouse that was there when it was taken. Of one that is plugged in later the library tells one motion, hundreds of pixels long, and then none: the view leaps aside and stands still for good | the mouse is taken again at the first motion after the capture, after a new size of the window, or after a display came or went. That motion does not count. On the first motion after a pause of at least 100 ms it also checks `/dev/input` and takes the mouse again if the folder changed | `late-mouse` |
| the same with an SDL 2 made on SDL 3. It gives no motion at all of a mouse that is plugged in later: the view stands still for good | when the pointer changes place without a motion event or after a failed attempt, the window tries again at most once a quarter second | `late-mouse` |
| GNOME 46 crashes, with everything open in it, when the mouse is unplugged within some hundredths of a second of being let go and taken again | the window waits for motion before taking a loose mouse again | `late-mouse` |
| after a resize, a switch to full screen or back, or a display coming or going, Wayland can report the pointer's new position as a motion of hundreds of pixels. The view leaps aside | the window ignores motion until at least 0.3 s have passed and it has received two frames. It also ignores the first batch of events with mouse motion after both limits | `placed-pointer` |
| keyboard and mouse were gone and come back together, as behind a switch for two PCs: the library makes a motion of the pointer's new place on a Wayland desktop, and the view leaps aside | the first motion after the mouse was taken does not count there | `placed-pointer` |
| the click that brings the window back would fire a shot | a press within 50 ms of the focus coming back is left out; Windows is told to drop it | `return-click`, `pc` |
| a Wayland desktop puts the window back at its old place after full screen, also when that display was unplugged meanwhile: nobody can reach it | if SDL identifies the lost display as the original one, if the desktop's own key made the window full screen so that none was noted, or if there are fewer displays, the window is hidden and shown once so the desktop gives it a new place. If minimized meanwhile, it waits for a restore | `unplugged`, `restore_test.c` |
| a display is unplugged or goes to sleep on Wayland. SDL 2.30.0 can read the freed display record and free it again | until the next batch of events, the window collects blocks freed on that thread and ignores duplicates. It keeps the last 256 until newer blocks replace them | `display-gone` |
| on GNOME, when a window of the X server moves, the pointer it holds moves as far the other way. After F11 the pointer can be outside the window or on another display: the view stands still, and a click goes to another program | the mouse is let go before the change and taken again after it, and meanwhile its pointer is where the small window's middle is | `freed-pointer` |
| the same, whatever moves the window | on a Wayland desktop a library from version 2.30 on is asked for Wayland first unless `SDL_VIDEODRIVER` or `HALO2_PORT_WINDOW_DRIVER` chooses a driver | `wayland` |
| the Windows program under Wine: GNOME maximizes a window that gets its frame back while it covers the display, so after full screen it stayed that large | the window gets its old size first, and its frame a quarter of a second later | `system`, `wine` |
| the same program: GNOME hides the window until the frame is made, and gives the keyboard's focus to the window that was used last before it. That is another program's. No key arrives, and the next F11 does nothing | a window of the game's own, one pixel large, is shown just before, so that it is the one used last. It goes once the frame is made, and GNOME gives the focus to the game's window | `wine` |
| the same program: a maximized window comes back small, since GNOME forgets that as it makes the frame | the window asks for it again until the frame has been there for most of a second | `wine` |
| the same program: the pointer it holds moves as in the X server's window above, and the mouse is dead after F11 | the pointer is let go before the change, in the middle of the small window, and held again after it | `wine` |
| on Windows the window's own thread takes a key, a change of the focus or the close while the game's thread is in a call about the same | the second of two quick presses of F11 switches back, the pointer and the gamepads follow the focus, and a closed window stays hidden | `two_threads_test.c` |
| the window loses focus while Wine is confining the pointer | after the short wait, the window checks whether it still has the mouse before hiding the pointer | `thread_order_test.c` |
| Wine on Wayland: the X server can lose its hold on the pointer when the window moves or a mouse is plugged in. The view stops at the display's edge or when the pointer leaves the window | the window confines the pointer, then hides it. After opening, moving, resizing or a change of input devices, it waits for two mouse reports less than 100 ms apart before taking the pointer again | `wine` |
| the Windows program under Wine: Wine takes a hold as large as the display for none, and in full screen the view stops at the display's edge | the room of the pointer is one pixel narrower than the window | `wine` |
| Wine on Wayland: the pointer's entry into the window can look like a motion of hundreds of pixels. The view leaps aside | after at least 100 ms without a mouse report, the window ignores a relative motion of more than 50 counts on either axis | `wine` |
| OpenGL is not there in its 32-bit form, which SDL's package does not ask for. On a Wayland desktop SDL 2.30 then ends the program as the window opens, and one made on SDL 3 can leave the window empty | on Wayland the window tests for OpenGL before opening if the library has the calls. Without it the window is the X server's, which needs none, and one line of the log says so. Where no X server's window opens either, there is no window, and the line names both reasons | `wayland` |

Known and left:

- A key held through Alt+Tab and back has to be pressed again.
- On X11, where the desktop's own key or menu switched the window to full screen or back, F11 has to be pressed twice:
  SDL 2 does not hear of that switch. On a Wayland desktop one press does it.
- When the display's scale is changed under a full-screen window, GNOME's desktop answers nobody
  while it draws itself anew, some seconds where the processor draws. No program's window gets a
  frame through meanwhile.
- On a Wayland desktop the mouse turns the view only once the pointer has been over the window. It can lie beside
  it after F11 back to a window, when the game began in full screen or another window was in front meanwhile. And
  a mouse that is plugged in again moves freely until the window takes it, some hundredths of a second after its
  first motion: a quick hand can leave a small window by then. Moving the pointer over the window is enough.
- When GNOME's own keys move a window of its X server (Super and an arrow), the mouse can be lost as
  above, since the window hears of the move too late. A click in the window or F11 twice brings it back.
- The Windows program under Wine takes about a second to come back from full screen, as it waits for the
  desktop. A key that is held meanwhile has to be pressed again.
- Under Wine on Wayland, about a quarter of a second of mouse motion is lost each
  time the window takes the pointer again (160 ms while releasing and confining it,
  then 100 ms ignored afterward). On an X11 desktop this is off, since the pointer
  is never lost there.
- With an SDL 2 made on SDL 3, a window of GNOME's X server stands still when a key and a mouse
  button are held as the desktop's overview opens, until the overview is closed.
- GNOME 46 can crash, with everything open in it, when keyboard and mouse are unplugged together
  while an SDL 2 made on SDL 3 holds the pointer. That is between the library and the desktop;
  newer GNOME versions were not tried with such an SDL.
