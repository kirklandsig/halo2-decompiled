/* port/runtime/host_input.h: the runtime's gamepad slots as plain C calls,
   for host input code: what an input backend calls to plug a gamepad into
   one of the game's four ports, give its state and read the rumble the game
   asked for; the call that stops every motor, for the port's way out; the
   Linux event-device backend's own entry point (gamepad_evdev.c), the
   Windows backend's report (gamepad_windows.c), and the scripted gamepad's
   check and port (gamepad_script.c). C calling convention on both sides, no
   platform types (the game's WORD and BYTE are 16 and 8 bits), so host
   code and a game object (Microsoft ABI, fast call by default) can both
   include it. */
#ifndef PORT_HOST_INPUT_H
#define PORT_HOST_INPUT_H

#include "host_paths.h" /* PORT_HOST_CALL */

#ifdef __cplusplus
extern "C" {
#endif

/* a gamepad plugged into port 0-3, or taken out (the game sees it as an
   insertion or removal at its next XGetDeviceChanges) */
void PORT_HOST_CALL port_gamepad_connect(int port);
void PORT_HOST_CALL port_gamepad_disconnect(int port);
/* plugs a gamepad into the lowest free port: the port, or -1 when all
   four are taken and none is lent (port_gamepad_lend below). While HALO2_PORT_GAMEPAD_SCRIPT names a file that can
   be opened, the scripted gamepad's port (the first,
   port_gamepad_script_port below) is never handed out here, nor the port
   of any other pad the file names ("pad N"), even before the script
   starts (the game's XInitDevices starts it): the script owns those
   ports, and a window or a backend that claims early gets the next free
   one */
int PORT_HOST_CALL port_gamepad_claim(void);
/* the port's gamepad is a real one, until it is taken out: the game gets of
   its buttons what the console's game would have seen, which read them once
   a picture. A tap that came and went between two reads at that pace is
   lost, as there. Of a source that does not say this every press counts,
   however short: a script's, a program's. The runtime's two backends call
   it as they plug a gamepad in */
void PORT_HOST_CALL port_gamepad_device(int port);
/* a gamepad's state, in the game's terms (input_read_gamepads reads them):
   buttons, the eight digital buttons' bits (dpad up 0x01, down 0x02, left
   0x04, right 0x08, start 0x10, back 0x20, left thumb 0x40, right thumb
   0x80); analog, the eight analog buttons 0-255 (A, B, X, Y, black,
   white, left trigger, right trigger); the sticks -32768 to 32767, up and
   right positive */
void PORT_HOST_CALL port_gamepad_set_state(int port, unsigned short buttons, const unsigned char analog[8],
	short left_x, short left_y, short right_x, short right_y);
/* 1 when the game's last XInputGetState of the port gave it the port's
   newest state, 0 when a source has given one since, the game has not
   read it, or a press still waits for a read. For what must stay until the
   game has seen it: the scripted gamepad's tap (gamepad_script.c), the
   window's keys (port/window/window_player.c). A button that a source's states show
   down and up again between two reads reaches the next read without it, but
   for a real gamepad's (port_gamepad_device); pressed twice there it reaches
   the next read, is up at the one after and down again at the third; a
   stick's push is not kept */
int PORT_HOST_CALL port_gamepad_state_read(int port);
/* The film player's word that a film is shown from now on (1) or no more
   (0). A film ends at any button that is down, and on the console a press
   that was over before the film began, or while the game read no gamepad
   behind it (a map being copied), was never seen. The runtime keeps such a
   press for the game's next read (port_gamepad_set_state), so here it is
   forgotten; a button that is still held counts, as on the console.
   port_gamepad_forgotten says how often that has been done, for a source
   that keeps presses of its own (port/window/window_player.c). */
void PORT_HOST_CALL port_gamepad_film(int shown);
unsigned PORT_HOST_CALL port_gamepad_forgotten(void);
/* what the game has down by its last reads, in words ("gamepad 1: a (255)",
   the keyboard and mouse as the gamepad of their port), into SIZE bytes:
   how many buttons. It takes an analog button from the read before the last
   (input_read_gamepads), so both count for those eight */
int PORT_HOST_CALL port_gamepad_down(char *text, unsigned size);
/* the motor speeds the game last asked for (input_send_rumble) */
void PORT_HOST_CALL port_gamepad_rumble(int port, unsigned short *left, unsigned short *right);

/* A backend that reads its devices when asked, instead of following a
   stream of events, gives the runtime two calls (either may be NULL):
   before_read(port) runs just before the game's XInputGetState copies that
   port's state, so the game reads the device as it is at that moment (the
   backend calls port_gamepad_set_state, or port_gamepad_disconnect when it
   finds the gamepad gone). The runtime calls send_rumble() on a change
   of focus or a stop. On Windows the worker sends the speeds except
   at exit. Set these calls before plugging a gamepad in. */
void PORT_HOST_CALL port_gamepad_backend_calls(void (PORT_HOST_CALL *before_read)(int port),
	void (PORT_HOST_CALL *send_rumble)(void));
/* A call before a read kept for one port (NULL takes it away), for a
   source of input that owns that port alone (the window's keyboard and
   mouse) beside a backend that holds the calls above: the game's
   XInputGetState of that port makes this call first, then the backend's
   before_read. port_gamepad_disconnect of the port takes the call away,
   so a source sets it after plugging its gamepad in. */
void PORT_HOST_CALL port_gamepad_port_calls(int port, void (PORT_HOST_CALL *before_read)(int port));
/* A keyboard and mouse that play in PORT beside its gamepad, for a player
   who has both and is one player: the port is plugged in while either is
   there, and the game reads every button either holds and, of each stick,
   the source that pushes it further. Each call gives the keyboard's state;
   the first plugs it in (an insertion only when the port was empty).
   port_gamepad_claim still hands the port to a gamepad, which joins the
   keyboard. When that gamepad goes, the keyboard goes with it, so that the
   game pauses and asks for it as it does on the console; the next call
   plugs the keyboard in again, so the player may answer with a key and play
   on. port_gamepad_beside_there says whether it is in. */
void PORT_HOST_CALL port_gamepad_beside(int port, unsigned short buttons, const unsigned char analog[8],
	short left_x, short left_y, short right_x, short right_y);
int PORT_HOST_CALL port_gamepad_beside_there(int port);
/* The ports (a bit each, port 0's the lowest) whose gamepad the player is
   away from: another program is in front of the game's window, and what the
   gamepad does is meant for that one. The game reads such a gamepad as
   plugged in with nothing held, and its motors stand still. Told again with
   0 every gamepad is the game's once more; a button still held then counts
   when it is next pressed, as a key held on the way back does, and a motor
   runs as the game asks. A gamepad that comes meanwhile is away too. The
   scripted gamepads are nobody's to be away from and stay as they are, and
   so does a keyboard beside a gamepad (port_gamepad_beside), whose source
   sees to it itself. */
void PORT_HOST_CALL port_gamepad_away(unsigned ports);
/* The state of a keyboard and mouse that have PORT to themselves, as with
   port_gamepad_set_state, but lent: while every port is taken,
   port_gamepad_claim gives this one to a gamepad that comes, so a fourth
   gamepad plays too. 0 as long as none has come. 1: one is in, this state
   was not taken, and from now on the keyboard's state goes beside it
   (port_gamepad_beside). */
int PORT_HOST_CALL port_gamepad_lend(int port, unsigned short buttons, const unsigned char analog[8],
	short left_x, short left_y, short right_x, short right_y);
/* which of the game's gamepads, 0 to 3, the one in PORT is. It is PORT until the
   first press at the title, which makes the keyboard or gamepad it comes from
   the game's first (input.c, "who is player one"). For whoever shows or is asked
   for the game's number; every other call here takes the port that was claimed. */
int PORT_HOST_CALL port_gamepad_seat(int port);
/* every motor off: zeroes the speeds the game asked for in all four ports
   and at exit has the backend send them before the call returns.
   On Windows an earlier stop goes through the worker. For the way out
   of the program: a host may leave a gamepad's motors running after the
   program that started them has ended. The runtime calls it itself when
   the program ends through exit (the first XInitDevices registers it with
   atexit, so it runs before the port's end of a run); other ways out (a
   crash, a stop) may call it. */
void PORT_HOST_CALL port_gamepad_stop_rumble(void);

/* The Linux event-device backend (gamepad_evdev.c). It starts with the
   game's XInitDevices, finds gamepads among the event devices
   ($HALO2_PORT_INPUT_DIR, default /dev/input; HALO2_PORT_GAMEPADS=0 turns
   the search off), plugs each into a free port and follows its events.
   port_evdev_attach hands it a stream that is already open (an event
   device, or a pipe of the kernel's input events in a test): the port it
   took, or -1 (no free port, or a bad stream; the stream stays the
   caller's then). Once attached, the stream is the backend's: it closes it
   when it ends, and the gamepad is taken out. HALO2_PORT_GAMEPAD_SWAP_XY=1
   when a gamepad is attached swaps its BTN_X and BTN_Y, 0 leaves them;
   unset, a PlayStation or Nintendo pad has them swapped, whose driver
   names them by their place and not by their letter. A stream whose
   device has a line in SDL's mapping format (HALO2_PORT_GAMEPAD_MAP and
   the rest, gamepad_evdev.c) follows the line instead. A stream open for
   writing whose device reports FF_RUMBLE gets the game's motor speeds as
   a rumble effect; the kernel erases that effect when the stream is
   closed, which ends the motors on every way out of the program, so
   Linux needs no stop of its own for the ways that run no exit-time
   function. */
int PORT_HOST_CALL port_evdev_attach(int fd);

/* The Windows backend (gamepad_windows.c; built only for Windows). It
   starts with the game's XInitDevices, loads the system's gamepad library
   at run time (HALO2_PORT_GAMEPAD_LIBRARY names another one with the same
   two calls; HALO2_PORT_GAMEPADS=0 turns the backend off), plugs each
   gamepad the library reports into a free port, polls it every 8 ms
   and sends the motor speeds the game asks for. PlayStation pads, the
   Switch Pro Controller and the Joy-Con, which the library does not report,
   are read by their own reports (gamepad_reports.c), and any other pad that
   the player has a map for through the system's joystick calls
   (gamepad_windows_maps.c).
   port_windows_gamepad_library gives the name of the library in use, or
   NULL (none found, turned off, or not started yet). */
const char *PORT_HOST_CALL port_windows_gamepad_library(void);
/* every motor the backend has set going is sent a zero speed at once,
   with no lock taken: for the ways out that run no exit-time function and
   may come from a thread that holds one (the Windows start-up's crash
   report and its time limit call it; port_gamepad_stop_rumble is the
   exit-time way). Nothing when the backend has not loaded a library. */
void PORT_HOST_CALL port_windows_gamepads_motors_off(void);

/* The scripted gamepad (gamepad_script.c): with HALO2_PORT_GAMEPAD_SCRIPT
   naming a plain-text file of timed button presses and stick positions,
   the game's XInitDevices plugs a gamepad into the first port and replays
   the file into it, in place of the event-device search (the file's form
   is in gamepad_script.c and the README). port_gamepad_script_check reads
   a script without running it and reports each line it cannot read on the
   standard error: the number of steps it would make (a press is two, its
   down and its up; a tap one, its release following the game's read), or
   -1 when the file cannot be read. */
int PORT_HOST_CALL port_gamepad_script_check(const char *path);
/* The port the scripted gamepad takes, for a source of input that must
   know it before the script starts (the window claims a port at the
   game's first frame, before XInitDevices): 0, the first port, while
   HALO2_PORT_GAMEPAD_SCRIPT names a file that can be opened for reading
   (the test the script's own read makes); -1 when the variable is unset
   or empty, or the file cannot be opened, so that the script will plug
   nothing in. Until XInitDevices starts the script the file is tested at
   each call; from then on the answer is what the start gave (0 once the
   script has read its file, even while an unplug step has the gamepad
   out; -1 when it could not read it). port_gamepad_claim leaves this port
   free, by the same call, and the window asks here too: a file that cannot
   be opened leaves the first port to the window. Any thread. */
int PORT_HOST_CALL port_gamepad_script_port(void);

#ifdef __cplusplus
}
#endif

/* the digits of a map line's GUID that have a pad's maker and model, as the
   log names them for a player who looks for the line in a list */
#define PORT_MAP_DIGITS "%02x%02x0000%02x%02x"
#define PORT_MAP_DIGITS_OF(maker, model) (unsigned)(maker) & 0xff, (unsigned)(maker) >> 8 & 0xff, (unsigned)(model) & 0xff, \
	(unsigned)(model) >> 8 & 0xff

#endif
