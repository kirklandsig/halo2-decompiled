# What a desktop does, and what the window does about it

How the window behaves on Windows and on Linux desktops, and which habits of theirs it works round.

## What it does

- **Hidden or minimised**, the window draws nothing and still answers; the first frame
  after it comes back is whole. A minimised window lets the display rest.
- **The display stays on** while the window is open, since a gamepad does not count as the
  user's input for a screen saver.
- **Scaled displays.** On Windows the program is marked aware of each display's scale, so
  sizes are the display's own pixels and the picture is not softened. On Linux the library's
  units count.
- **Signals.** The library's handlers for the interrupt and the termination signal are off. A
  handler the program sets for the interrupt is run by the close as Ctrl+C would run it.
- **One read of each gamepad.** Only the library's video part is started, never its gamepad
  part: the runtime reads gamepads, through its own backends, in ports of their own.

## What a real Windows PC does

Windows's own calls (`window_system*.c`) take care of what a PC does and Wine does not show.
The window works on real PCs with Windows 11. The tests put stand-ins in the place of the
system's calls, and no player has reported yet on most of the cases below.

- *Displays.* A window moved to a display of another scale takes the place the system
  suggests and keeps its size to the eye. When the display of a full-screen or minimised
  window is unplugged, the way back puts the window on a display that is there, in reach and
  with that size.
- *Keys.* A key with no scan code (a keyboard on the screen, a remote desktop) is known by its
  virtual key. Pause and Num Lock share a code and are told apart. The left control key that
  many layouts make up before the right Alt key is left out. Of two Shift keys held at once,
  the release of the first is noticed though no message tells it.
- *Shortcuts.* Five presses of Shift in a row bring the system's question about sticky keys,
  and control with escape its start menu. While the window has the focus the three keyboard
  helps' shortcuts are off, for a player who uses none of them, and put back as the focus goes
  or the program ends. Escape with control held opens the system's menu, and the game gets start
  with it, so it pauses. The system's own key and Alt+Tab do what they always do.
- *The mouse.* One that reports places and not motion (a remote desktop, a virtual machine)
  turns the view by the way between them. A button let go outside the window is not lost.
- *The pointer.* When another program takes its hold off, or taking it failed, it is taken
  again within about a second. A window made active by its title bar leaves it to the player
  until the button is up.
- *The program's text window* can come up after the game's on a busy PC and take the front, and
  with it the keys and gamepads. In its first 30 seconds, and until a key or button is pressed in
  it, the game's window takes the front back from that one, three times at most.
- *Answering.* The queue is asked at least once a second even when it says it is empty, and the
  system puts no "not responding" picture over the window. The input method editor is off.
- *The end of the session* closes the window as the player does, and the answer to the system
  waits up to 4 s for the program's exit-time functions.
- *Another program's hook* may hold the window's thread for good. No call of the game's waits for
  that thread longer than 2 s, so the game still comes to its end.

## Held by its title bar

While a player holds a window by its title bar or a border, or has its system menu open,
Windows keeps the messages of the window's thread in a loop of its own until the button is
up. With the game's thread there, the game, its sound and a network game's other machines
would stand still that long. So with Windows's own calls the window has a thread of its own,
which opens it, takes its messages and does nothing else.

- The game's thread draws each frame straight into the window. What it asks of the window (a
  size, full screen, the mouse, the title) goes to the window's thread as a message, and that
  thread never waits for the game's.
- The last frame is kept, and the window's thread draws it again when the window is uncovered
  or resized and no frame has come for a tenth of a second, as while a level loads.
- The loop takes the release of the button that began it, so everything is let go as it
  begins, and what is pressed within it is not the game's. A key still down afterwards counts
  from its next press. The pointer is the player's until the loop ends.
- The full-screen key and the close are answered at once, whatever the game does.

With `HALO2_PORT_WINDOW_THREAD=0`, or where no thread can be started (one line says so), the
game's thread does it all, and a hold stops the game. The window library wants its window and
its drawing on one thread: on Linux nothing is lost by it, since the desktop moves windows
itself.

## Answered within a long frame

The window takes its events at each presented frame and at each of the game's reads of its
gamepad. A frame that takes seconds, as the processor's drawing or a load can, would leave it
unanswered, and a desktop offers to end such a program after about five. So the graphics device
calls `port_window_answer()` at each of the game's draws. It takes the waiting events at most
every 50 ms, draws nothing, and keeps the title up to date. With no window open it reads one
flag and returns.

With `HALO2_PORT_WINDOW_COUNTS` a line gives the longest stretch between two takings and the
stretches of half a second or more. In play the longest here was about 0.4 s. On a first start
on Linux, with the processor drawing and the game's programs still to be compiled, the host's
graphics driver can hold a call for up to 17 s, until it has drawn what it was given. The
graphics device waits for that itself first, and answers meanwhile. What is left is the making
of one pipeline, which took up to 1.4 s. On Windows the window's own thread takes its messages
meanwhile.

## Full screen and the display's size

Full screen covers the display the window is on, at the desktop's own mode. With the window
library that is the library's own full-screen mode. Windows's own calls read the display's
place from the first that gives one: the display the system names for the window, the desktop
window's rectangle, the screen's width and height, the last reading that gave a size.

After each frame's events the window is compared with the display, read again. When the two
differ and the display has read the same for 250 ms, or at once when the system tells of a
change of its settings, the window is put over the display again. So a new resolution is
followed and a reading that is wrong for a moment is not. Under Wine such moments are common:
while another program of the same prefix starts, the display reads no size for 30 to 150 ms. A
window placed in that moment is cut to nothing; it asks for its size again, three times at
most, once the display reads one.

## A player's first hour

What a desktop does to a player of keyboard and mouse, and what the window does about it
(found on GNOME with Wayland and its X server, library 2.30):

| What happens | What the window does | Test |
| --- | --- | --- |
| the way back from full screen puts an X window lower by its title bar's height each time | the place from before is kept, and a shift of at most 100 pixels undone | `place` |
| a Wayland desktop holds the pointer only for a mouse that was there when it was taken | the first motion after a second without one takes the mouse again | `late-mouse` |
| the click that brings the window back would fire a shot | a press within 50 ms of the focus coming back is left out; Windows is told to drop it | `return-click`, `pc` |
| a Wayland desktop puts the window back at its old place after full screen, also when that display was unplugged meanwhile: nobody can reach it | with fewer displays than when full screen began, the window is hidden and shown once, and the desktop gives it a new place | `unplugged` |
| a display goes away on a Wayland desktop, unplugged or by its own sleep: library 2.30.0 uses the display's record after giving it back, and the program crashed | what the library gives back from that event to the next frame is kept for a while, and a second giving back is left out | `display-gone` |
| after full screen the X window's pointer is left outside the window on a Wayland desktop | on a Wayland desktop a library from version 2.30 on is asked for its Wayland driver first (`HALO2_PORT_WINDOW_DRIVER=x11` goes back) | `wayland` |

Known and left: with the library's Wayland driver a mouse taken out and put in a second time is
not followed, and a key held through Alt+Tab and back has to be pressed again. When the
display's scale is changed under a full-screen window, GNOME's desktop answers nobody while it
draws itself anew, some seconds where the processor draws, and no program's window gets a frame
through meanwhile.
