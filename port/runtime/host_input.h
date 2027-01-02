/* port/runtime/host_input.h: how host input code connects gamepads to the
   game's four ports, supplies their states and phone turns, and reads motor speeds.
   The Linux, Windows and scripted gamepads also have calls
   of their own below.

   Host code and game objects share this header. It uses the C calling
   convention and plain C types for the game's 16-bit WORD and 8-bit BYTE. */
#ifndef PORT_HOST_INPUT_H
#define PORT_HOST_INPUT_H

#include "host_paths.h" /* PORT_HOST_CALL */

#ifdef __cplusplus
extern "C" {
#endif

/* Connect or disconnect a gamepad on port 0 through 3. The next
   XGetDeviceChanges reports the insertion unless a keyboard already
   shares the port. Disconnecting reports a removal and cancels any
   pending insertion for that port. */
void PORT_HOST_CALL port_gamepad_connect(int port);
void PORT_HOST_CALL port_gamepad_disconnect(int port);
/* Connect a gamepad to the lowest free port and return its number.
   If all four are taken, use a port lent by port_gamepad_lend or return -1.
   Even before XInitDevices starts the script, a readable file named by
   HALO2_PORT_GAMEPAD_SCRIPT reserves port 0 and every port named
   with "pad N" in a valid step. */
int PORT_HOST_CALL port_gamepad_claim(void);
/* Call this when connecting a real gamepad. Until it disconnects, the
   runtime samples its buttons at each read by the game and, if a frame takes
   longer than the console's, at the console's frame rate in between. A tap
   entirely between samples is lost. Before this call the runtime checks
   every change for presses, as it does for scripts and keyboards except
   a shared keyboard with a port callback. So a press that brought the
   gamepad in, given before this call, normally waits for the game's
   next read even if the button is up by then. A real gamepad's
   sticks also get the reach of the console's (stick_reach.h). */
void PORT_HOST_CALL port_gamepad_device(int port);
/* Select how the runtime treats the next stick positions on this port.
   Use 1 for touch controls, 2 for touch with Fire both and 0 for a gamepad. A new connection starts
   at 0. Both sources can take turns on one port. A drag has no physical
   stick limit, so the runtime leaves its coordinates unchanged. */
void PORT_HOST_CALL port_gamepad_touch(int port, int touch);
/* a gamepad's state, in the game's terms (input_read_gamepads reads them):
   buttons, the eight digital buttons' bits (dpad up 0x01, down 0x02, left
   0x04, right 0x08, start 0x10, back 0x20, left thumb 0x40, right thumb
   0x80); analog, the eight analog buttons 0-255 (A, B, X, Y, black,
   white, left trigger, right trigger); the sticks -32768 to 32767, up and
   right positive */
void PORT_HOST_CALL port_gamepad_set_state(int port, unsigned short buttons, const unsigned char analog[8],
	short left_x, short left_y, short right_x, short right_y);
/* Return 1 for a valid port if no state change or button press awaits
   a read, otherwise 0. The script and the window use this
   to decide when to release a tap or key.
   The runtime can keep two presses per button, counting one still down
   at the last read. The game sees down, up, down on successive reads.
   On a read after a gap of more than a second, the runtime drops queued
   presses from real gamepads and keeps at most one per button from other
   sources. Real gamepads follow the sampling rule in port_gamepad_device.
   Only the latest stick positions are kept. */
int PORT_HOST_CALL port_gamepad_state_read(int port);
/* Tell the runtime when a film starts (1) or ends (0).
   Starting a film clears pending presses on all ports. During a film,
   a read also clears them on all ports if more than a second has passed
   since both the start and that port's last read. Before its first read
   a real pad uses the time of port_gamepad_device.
   Ending a film does not clear them. A button still held counts.

   If skipping is allowed, Start, Back or any analog button can end a film.
   On the console the game misses a press that ends before the film
   starts or while the game copies a map without reading the gamepads.
   Outside films a queued press normally waits for the next read. After
   more than a second between reads the runtime drops queued presses
   from real gamepads but keeps up to one per button from scripts and keyboards.

   port_gamepad_forgotten returns the number of times film playback
   clears pending presses. A source that keeps its own presses can use
   this count, as port/window/window_player.c does. */
void PORT_HOST_CALL port_gamepad_film(int shown);
unsigned PORT_HOST_CALL port_gamepad_forgotten(void);
/* Lists buttons with nonzero readings and returns their count, even
   if the list does not fit in the SIZE bytes of text. The game may
   treat an analog button on the list as up because of its threshold. An entry looks like
   "gamepad 1: a (255)". The keyboard and mouse appear as the gamepad
   of their port. Digital buttons use the last read. For each of the eight
   analog buttons, the larger value from the last two reads counts, since
   input_read_gamepads also uses the previous read. */
int PORT_HOST_CALL port_gamepad_down(char *text, unsigned size);
/* Write the last requested motor speeds to *left and *right.
   Both read as zero if disconnected or marked away on a nonscripted port. */
void PORT_HOST_CALL port_gamepad_rumble(int port, unsigned short *left, unsigned short *right);

/* A backend can give the runtime two calls (either may be NULL),
   even if it also follows a stream of events:
   before_read(port) runs just before the game's XInputGetState copies that
   port's state, so the backend can update it with port_gamepad_set_state
   or call port_gamepad_disconnect if the gamepad is gone. XGetDeviceChanges
   also polls all ports when choosing player one with another pad connected.
   The runtime calls send_rumble() when the player leaves the gamepads
   or comes back (port_gamepad_away) and when every motor
   is to stop (port_gamepad_stop_rumble). On Android it also calls it each
   time the game sets the motor speeds. On Windows send_rumble() sends the
   speeds only at exit. At other times a thread of the backend sends them.
   Set these calls before plugging a gamepad in. */
void PORT_HOST_CALL port_gamepad_backend_calls(void (PORT_HOST_CALL *before_read)(int port),
	void (PORT_HOST_CALL *send_rumble)(void));
/* Register a function to update one port before the game reads it.
   Pass NULL to remove it. This lets a source with its own port, such
   as the window's keyboard and mouse, work alongside the backend.
   XInputGetState calls this function first, then the backend's
   before_read. Register it after connecting the gamepad because
   port_gamepad_disconnect removes it. */
void PORT_HOST_CALL port_gamepad_port_calls(int port, void (PORT_HOST_CALL *before_read)(int port));
/* A keyboard and mouse that play in PORT beside its gamepad, for a player
   who has both and is one player: the port is plugged in while either is
   there, and the game reads every button either holds and, of each stick,
   the source that pushes it further. Each call gives the keyboard's state;
   the first plugs it in (an insertion only when the port was empty).
   port_gamepad_claim still hands the port to a gamepad, which joins the
   keyboard. When that gamepad goes, the keyboard goes with it. The game
   can ask for the controller again and pause campaign play. The next call
   plugs the keyboard in again, so the player may answer with a key and play
   on. port_gamepad_beside_there says whether it is in. */
void PORT_HOST_CALL port_gamepad_beside(int port, unsigned short buttons, const unsigned char analog[8],
	short left_x, short left_y, short right_x, short right_y);
int PORT_HOST_CALL port_gamepad_beside_there(int port);
/* On loss of focus, clear held and queued keyboard and mouse input.
   Leave any gamepad sharing the port alone. */
void PORT_HOST_CALL port_gamepad_release_keys(int port);
/* Suspend gamepad input and rumble on the selected ports while another
   program is in front of the game window and receives the player's input.
   Each bit selects one port, with port 0 in the lowest bit.
   The game sees each selected gamepad as connected with nothing held.
   This also applies to a gamepad that connects while the player is away.

   Pass 0 to resume all gamepads. The motors run as the game requests.
   The runtime hides a button it sees as held on return until it
   sees a release. A partial release can restore an analog button's
   remaining pressure.

   Scripted gamepads keep running. A keyboard that shares a gamepad's
   port (port_gamepad_beside) handles the change itself. */
void PORT_HOST_CALL port_gamepad_away(unsigned ports);
/* Set the state of a keyboard and mouse that have PORT to themselves, as
   port_gamepad_set_state does, and lend the port: while every port is taken,
   port_gamepad_claim gives this one to a gamepad that comes, so a fourth
   gamepad plays too.
   Return 0 as long as no gamepad has come in. Return 1 when one is in, or
   was in and has gone again. This state was then not taken, and from now on
   the keyboard's state goes beside the gamepad (port_gamepad_beside). */
int PORT_HOST_CALL port_gamepad_lend(int port, unsigned short buttons, const unsigned char analog[8],
	short left_x, short left_y, short right_x, short right_y);
/* Return the game's port number (0 to 3) for the claimed port.
   Initially the numbers match. When the keyboard has its own port,
   a pending Start or A press can swap two players so the one who
   pressed it becomes player one. The runtime checks for a swap only
   outside films. Scripts keep their own order. Calls that take a port number
   use the claimed port except for port_gamepad_drag, port_gamepad_tilt and
   port_gamepad_fire_both, which take the game's port. */
int PORT_HOST_CALL port_gamepad_seat(int port);
/* True if the last read of this seat came from touch with Fire both enabled (touch = 2). */
int PORT_HOST_CALL port_gamepad_fire_both(int seat);
/* Take a direct drag once before aim assist, in radians right and down. Only the seat of port zero can have one. */
int PORT_HOST_CALL port_gamepad_drag(int seat, float *right, float *down);
/* How far the view turns with a phone that its player tilts, for mouse_look.cpp:
   the turn from the last read of the phone's port, in radians, right and down
   positive, given once. PORT is the game's port. Only the one for
   claimed port 0 can turn the view or update the app. A pause,
   a menu taking that player's input or a script holding the view still sets
   may_turn to 0 and loses the turn. zoomed is 1 for a scope. Returns
   1 when there is a turn, and 0 with two zeros when there is none, as always
   on a PC. On Android may_turn also tells the app whether the phone's player can
   look around. So make the call for every picture, even if may_turn is 0 or
   tilting is off (port/android/host/tilt.c). With Fire both, may_turn is 2 when both hands can fire. */
int PORT_HOST_CALL port_gamepad_tilt(int port, int may_turn, int zoomed, float *right, float *down);
/* every motor off: zeroes the speeds the game asked for in all four ports
   and asks the backend to send them before the call returns. On Windows
   the backend sends them directly only at exit, and a thread of the backend
   sends an earlier stop. For the way out
   of the program: a host may leave a gamepad's motors running after the
   program that started them has ended. The runtime calls it itself when
   the program ends through exit (the first XInitDevices registers it with
   atexit, so it runs before the port's end of a run); other ways out (a
   crash, a stop) may call it. */
void PORT_HOST_CALL port_gamepad_stop_rumble(void);

/* The Linux event-device backend (gamepad_evdev.c). It starts with the
   game's XInitDevices, finds gamepads among the event devices
   ($HALO2_PORT_INPUT_DIR, default /dev/input; HALO2_PORT_GAMEPADS=0 turns
   the search off) and follows their events.

   port_evdev_attach takes an open event device or a test pipe carrying
   kernel input events. It returns the port number, or -2 if the backend
   accepts the stream but has no port for it yet. A lone Joy-Con or a
   possible duplicate can wait this way. Only -1 leaves the stream with
   the caller. The backend closes an accepted stream when it ends.

   Without a map, HALO2_PORT_GAMEPAD_SWAP_XY=1 swaps BTN_X and BTN_Y,
   and 0 leaves them alone. The default swaps them on PlayStation and
   Nintendo pads, whose drivers name buttons by position. With a map of
   the port's own, 1 still swaps X and Y. A map supplied by the player or
   a launcher takes precedence (gamepad_evdev_maps.c).

   A writable device with FF_RUMBLE receives the motor speeds as a rumble
   effect. The kernel removes the effect when the stream closes, even if
   the program ends without running its exit functions. */
int PORT_HOST_CALL port_evdev_attach(int fd);

/* The Windows backend (gamepad_windows.c; built only for Windows). It
   starts with the game's XInitDevices, loads the system's gamepad library
   at run time (HALO2_PORT_GAMEPAD_LIBRARY names another one with
   XInputGetState and optionally XInputSetState; HALO2_PORT_GAMEPADS=0 turns the backend off) and looks for a free
   port for each gamepad the library reports. It polls pads that have
   a port or wait for one, with an 8 ms sleep between passes. It uses
   XInputSetState when available to send the requested motor speeds
   to pads in ports. A new gamepad that
   may duplicate a mapped gamepad waits for a button press of its own
   or for the last mapped gamepad to leave. PlayStation pads, the
   Switch Pro Controller and the Joy-Con, which the library does not report,
   are read by their own reports (gamepad_reports.c) unless the player's
   settings give them a map. Mapped pads use the system's joystick calls
   (gamepad_windows_maps.c).
   port_windows_gamepad_library gives up to 259 bytes of the library name,
   or NULL if none is in use. */
const char *PORT_HOST_CALL port_windows_gamepad_library(void);
/* Try to stop the motors on a crash or timeout, when exit functions
   may never run. For pads driven by their own reports, wait only briefly
   for the sender's lock. The crashed thread may hold it.
   Normal exit uses port_gamepad_stop_rumble. */
void PORT_HOST_CALL port_windows_gamepads_motors_off(void);

/* The scripted gamepad (gamepad_script.c) replays timed button presses
   and stick positions from a plain-text file. docs/gamepad_script.md
   describes the format.
   When HALO2_PORT_GAMEPAD_SCRIPT names a file, XInitDevices skips the
   host's gamepad backend even if the file cannot be read. If the read
   succeeds, it connects a gamepad to the first port and starts playback.

   port_gamepad_script_check reads the script without running it. It
   reports each invalid line on standard error and returns the number
   of steps from valid lines, or -1 if it cannot read the file. A press
   takes two steps, down and up. A tap takes one because the button
   comes up after the game reads it. */
int PORT_HOST_CALL port_gamepad_script_check(const char *path);
/* The window asks which port to leave for the script before XInitDevices.
   Until the script starts, each call returns 0 if the file named by
   HALO2_PORT_GAMEPAD_SCRIPT opens for reading, otherwise -1.
   Once the script tries to start, the result stays 0 if it read the file
   and -1 if it failed. An unplug step does not change the result.
   Any thread may call this. */
int PORT_HOST_CALL port_gamepad_script_port(void);

#ifdef __cplusplus
}
#endif

/* A printf format and its arguments for the digits by which a player finds a
   gamepad's line in a list of gamepad maps (HALO2_PORT_GAMEPAD_MAP,
   docs/gamepads.md). Such a line starts with 32 hex digits, its GUID. The
   numbers of the maker and the model are in it, each with its low byte first
   and two zero bytes between them. */
#define PORT_MAP_DIGITS "%02x%02x0000%02x%02x"
#define PORT_MAP_DIGITS_OF(maker, model) \
	(unsigned)(maker) & 0xff, (unsigned)(maker) >> 8 & 0xff, \
	(unsigned)(model) & 0xff, (unsigned)(model) >> 8 & 0xff

#endif
