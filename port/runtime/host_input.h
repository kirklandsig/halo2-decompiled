/* port/runtime/host_input.h: the runtime's gamepad slots as plain C calls,
   for host input code: what an input backend calls to plug a gamepad into
   one of the game's four ports, give its state and read the rumble the game
   asked for, the Linux event-device backend's own entry point
   (gamepad_evdev.c), and the scripted gamepad's check (gamepad_script.c). C calling convention on both sides, no platform types
   (the game's WORD and BYTE are 16 and 8 bits), so host code and a game
   object (Microsoft ABI, fast call by default) can both include it. */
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
   four are taken */
int PORT_HOST_CALL port_gamepad_claim(void);
/* a gamepad's state, in the game's terms (function_124c00 reads them):
   buttons, the eight digital buttons' bits (dpad up 0x01, down 0x02, left
   0x04, right 0x08, start 0x10, back 0x20, left thumb 0x40, right thumb
   0x80); analog, the eight analog buttons 0-255 (A, B, X, Y, black,
   white, left trigger, right trigger); the sticks -32768 to 32767, up and
   right positive */
void PORT_HOST_CALL port_gamepad_set_state(int port, unsigned short buttons, const unsigned char analog[8],
	short left_x, short left_y, short right_x, short right_y);
/* the motor speeds the game last asked for (function_124ee0) */
void PORT_HOST_CALL port_gamepad_rumble(int port, unsigned short *left, unsigned short *right);

/* The Linux event-device backend (gamepad_evdev.c). It starts with the
   game's XInitDevices, finds gamepads among the event devices
   ($HALO2_PORT_INPUT_DIR, default /dev/input; HALO2_PORT_GAMEPADS=0 turns
   the search off), plugs each into a free port and follows its events.
   port_evdev_attach hands it a stream that is already open (an event
   device, or a pipe of the kernel's input events in a test): the port it
   took, or -1 (no free port, or a bad stream; the stream stays the
   caller's then). Once attached, the stream is the backend's: it closes it
   when it ends, and the gamepad is taken out. HALO2_PORT_GAMEPAD_SWAP_XY=1
   when a gamepad is attached swaps its BTN_X and BTN_Y. */
int PORT_HOST_CALL port_evdev_attach(int fd);

/* The scripted gamepad (gamepad_script.c): with HALO2_PORT_GAMEPAD_SCRIPT
   naming a plain-text file of timed button presses and stick positions,
   the game's XInitDevices plugs a gamepad into the first port and replays
   the file into it, in place of the event-device search (the file's form
   is in gamepad_script.c and the README). port_gamepad_script_check reads
   a script without running it and reports each line it cannot read on the
   standard error: the number of steps it would make (a press is two, its
   down and its up), or -1 when the file cannot be read. */
int PORT_HOST_CALL port_gamepad_script_check(const char *path);

#ifdef __cplusplus
}
#endif

#endif
