/* port/runtime/gamepad_windows.h: what the files of the Windows gamepad
   backend share. gamepad_windows.c gives the gamepads their ports and reads the
   ones that the system's gamepad library presents. gamepad_windows_maps.c
   reads others through the system's older joystick calls and a map, and says
   which pads gamepad_reports.c leaves to it. */

#ifndef PORT_GAMEPAD_WINDOWS_H
#define PORT_GAMEPAD_WINDOWS_H

/* ---- the system's gamepad library ---- */

/* LoadLibraryExA's flag to look in the system folder only: a file of the same
   name beside the program is not taken for the library */
#define PORT_LOAD_FROM_SYSTEM_FOLDER 0x00000800

/* a gamepad's state as the library documents it (16 bytes) */
struct port_winpad_state
{
	unsigned long packet; /* changes when the state does */
	unsigned short buttons;
	unsigned char left_trigger;
	unsigned char right_trigger;
	short left_x;
	short left_y;
	short right_x;
	short right_y;
};

/* the library's button bits */
#define PORT_WINPAD_UP 0x0001
#define PORT_WINPAD_DOWN 0x0002
#define PORT_WINPAD_LEFT 0x0004
#define PORT_WINPAD_RIGHT 0x0008
#define PORT_WINPAD_START 0x0010
#define PORT_WINPAD_BACK 0x0020
#define PORT_WINPAD_LEFT_THUMB 0x0040
#define PORT_WINPAD_RIGHT_THUMB 0x0080
#define PORT_WINPAD_LEFT_BUMPER 0x0100
#define PORT_WINPAD_RIGHT_BUMPER 0x0200
#define PORT_WINPAD_A 0x1000
#define PORT_WINPAD_B 0x2000
#define PORT_WINPAD_X 0x4000
#define PORT_WINPAD_Y 0x8000

/* Buttons still held on the library pad playing in this port. */
unsigned port_windows_gamepad_held(int port);

/* ---- a pad of another kind (gamepad_windows_maps.c) ---- */

/* one element of its map: where it is read, and what it is in the state */
struct port_joypad_bind
{
	char from;            /* 'a' an axis, 'b' a button, 'h' a hat's direction */
	unsigned char number; /* the axis or the button; for a hat its direction: 1 up, 2 right, 4 down, 8 left */
	signed char half;     /* 1 or -1: that half of the axis alone */
	unsigned char turned; /* the axis the other way round */
	unsigned char target; /* its place in port_joy_elements (gamepad_windows_maps.c) */
	signed char side;     /* the sign before a stick's name: 1 the right or lower side alone, -1 the left or upper one, 0 no sign */
};

#define PORT_JOYPAD_BINDS 32
#define PORT_JOYPAD_AXES 6

struct port_joypad
{
	unsigned id;         /* its number in the system's joystick calls */
	unsigned long model; /* its maker's number << 16 | its model's */
	int axes, binds;
	/* each axis in the map's order: which of the calls' six it is, and its ends */
	unsigned char axis[PORT_JOYPAD_AXES];
	unsigned long least[PORT_JOYPAD_AXES], most[PORT_JOYPAD_AXES];
	struct port_joypad_bind bind[PORT_JOYPAD_BINDS];
};

/* Return 1 if the joystick reader has a map for this model. For a model
   with its own report reader, only a map from the port's player settings
   counts. Other models can also use a launcher's map or a built-in map.
   Return 0 if a launcher's lists exclude the model.
   SDL_GAMECONTROLLER_IGNORE_DEVICES takes precedence over
   SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT. */
int port_joypad_mapped(unsigned long model);
/* Would a map let the player use an otherwise unrecognized pad? */
int port_joypad_needs_map(unsigned long model);
/* Return 1 if gamepad_reports.c must skip this model. The player supplied
   a map through HALO2_PORT_GAMEPAD_MAP or its file, or a launcher's lists
   exclude the model. */
int port_joypad_skip_reports(unsigned long model);
/* whether the map of a model is a guess: the port does not know the model, and
   takes the usual order of pads with its buttons and sticks */
int port_joypad_guessed(unsigned long model);
/* Opens the joystick numbered ID and reads its first state.
   Returns 1 if its model is among the COUNT entries in MODELS, it has
   a map and the read succeeds. On success, fills *PAD and *STATE.
   Returns 0 otherwise.
   The first lookup checks LIBRARY first so a test can supply the calls.
   With NULL it checks only the system library. All later calls use the
   result of that first lookup. */
int port_joypad_open(void *library, unsigned id, const unsigned long *models, int count, struct port_joypad *pad,
	struct port_winpad_state *state);
/* Reads the pad into *state in the gamepad library's format.
   Returns 0 on success. If the read fails, clears *state and returns -1. */
int port_joypad_read(const struct port_joypad *pad, struct port_winpad_state *state);
/* Ask the system to refresh its list when the models change, if the
   joystick calls include joyConfigChanged. */
void port_joypads_changed(void *library);
#define PORT_JOYPAD_IDS 16 /* the calls number their pads from 0 to 15 */

#endif
