/* port/runtime/gamepad_evdev.h defines the records and calls shared by the
   Linux gamepad backend. Start with struct port_evdev_pad for the state of
   one device. The declarations below the records are grouped by source file.
   gamepad_evdev.c describes each file's job. runtime.h defines the game's
   digital button bits (PORT_PAD_) and analog button bytes (PORT_ANALOG_). */

#ifndef PORT_GAMEPAD_EVDEV_H
#define PORT_GAMEPAD_EVDEV_H

#include <linux/input.h>
#include <pthread.h>
#include <stdint.h>
#include <sys/types.h>

#include "runtime.h"

#define PORT_EVDEV_PORTS 4 /* the game's */
#define PORT_EVDEV_MAX 16 /* four that play, each in two halves, as many copies, and some to spare */
#define PORT_EVDEV_WAITS (-2) /* port_evdev_add: taken, with no port yet */
#define PORT_EVDEV_STIRS 32 /* a real pad's last presses, for a copy that is read after several */

/* Vendor numbers in struct input_id, for what depends on the maker. Without
   a map, BTN_X and BTN_Y of both makers' pads are exchanged by default
   (swap_xy). Only Nintendo's devices can be half a gamepad. Rumble depends
   on write access and the device's FF_RUMBLE flag, regardless of the
   vendor. */
#define PORT_EVDEV_SONY 0x054c
#define PORT_EVDEV_NINTENDO 0x057e

/* Bits of "slides", which marks the hats whose axes slide over a range. Hat
   N has bit N. A hat is a direction switch with two axes that each report
   -1, 0 or 1. Some devices use the same axis codes for a touch pad or
   trigger. port_evdev_slides in gamepad_evdev_maps.c marks those pairs so
   the backend reads them as ordinary axes. These two bits matter when the
   pad has no map. */
#define PORT_EVDEV_HAT0_SLIDES 1 /* ABS_HAT0X and ABS_HAT0Y */
#define PORT_EVDEV_HAT2_SLIDES 4 /* ABS_HAT2X and ABS_HAT2Y */

/* the axes the backend reads by the kernel's names */
enum
{
	PORT_AXIS_LEFT_X,
	PORT_AXIS_LEFT_Y,
	PORT_AXIS_RIGHT_X,
	PORT_AXIS_RIGHT_Y,
	PORT_AXIS_LEFT_TRIGGER,
	PORT_AXIS_RIGHT_TRIGGER,
	PORT_AXIS_LEFT_TRIGGER_ALT,
	PORT_AXIS_RIGHT_TRIGGER_ALT,
	PORT_AXIS_LEFT_TRIGGER_HAT,
	PORT_AXIS_RIGHT_TRIGGER_HAT,
	PORT_AXIS_HAT_X,
	PORT_AXIS_HAT_Y,
	PORT_AXIS_COUNT
};

/* The elements of a map's line: buttons and axes in SDL's names and order */
enum
{
	PORT_MAP_A,
	PORT_MAP_B,
	PORT_MAP_X,
	PORT_MAP_Y,
	PORT_MAP_BACK,
	PORT_MAP_GUIDE,
	PORT_MAP_START,
	PORT_MAP_LEFT_STICK,
	PORT_MAP_RIGHT_STICK,
	PORT_MAP_LEFT_SHOULDER,
	PORT_MAP_RIGHT_SHOULDER,
	PORT_MAP_DPAD_UP,
	PORT_MAP_DPAD_DOWN,
	PORT_MAP_DPAD_LEFT,
	PORT_MAP_DPAD_RIGHT,
	PORT_MAP_BUTTON_COUNT = 21 /* misc1, the four paddles and the touchpad follow */
};

enum
{
	PORT_MAP_LEFT_X,
	PORT_MAP_LEFT_Y,
	PORT_MAP_RIGHT_X,
	PORT_MAP_RIGHT_Y,
	PORT_MAP_LEFT_TRIGGER,
	PORT_MAP_RIGHT_TRIGGER,
	PORT_MAP_AXIS_COUNT
};

/* what a binding reads and what it sets */
enum
{
	PORT_BIND_BUTTON = 1,
	PORT_BIND_AXIS,
	PORT_BIND_HAT
};

/* a hat's directions, as a map's line numbers them */
enum
{
	PORT_HAT_UP = 1,
	PORT_HAT_RIGHT = 2,
	PORT_HAT_DOWN = 4,
	PORT_HAT_LEFT = 8
};

/* one element of a map's line, with the device's code it reads */
struct port_evdev_bind
{
	unsigned char input;    /* PORT_BIND_BUTTON, _AXIS or _HAT */
	unsigned char output;   /* PORT_BIND_BUTTON or _AXIS */
	unsigned char target;   /* the element: a PORT_MAP_ button or axis */
	unsigned char hat_mask; /* a hat input's directions, PORT_HAT_ */
	int code;               /* the device's key or axis code, or a hat's number (0-3) */
	int input_start;        /* an axis input's range, -32768 to 32767 or either half; reversed by ~ */
	int input_end;
	int output_start;       /* an axis output's range */
	int output_end;
	int gives;              /* what the input gives the output now; 0 at rest */
};

#define PORT_MAP_AXIS_MIN (-32768)
#define PORT_MAP_AXIS_MAX 32767

/* Who a gamepad is: its bus, vendor, product and version, its unique
   identifier as the kernel gives it (number, empty if unavailable) and where
   it is plugged in. Two records are compared byte by byte, so clear one
   whole before you fill it. Keep "where" last: a comparison that leaves it
   out stops at its offset. */
struct port_evdev_identity
{
	struct input_id id;
	char number[128];
	char where[128];
};

/* what the backend reads of a device to find its line and bind it */
struct port_evdev_description
{
	unsigned char guid[16];
	int by_ids; /* the GUID holds the vendor and product (else the name) */
	unsigned int ids; /* vendor << 16 | product */
	struct port_evdev_identity who;
	char name[128];
	unsigned char keys[KEY_MAX / 8 + 1];
	unsigned char axes[ABS_MAX / 8 + 1];
	unsigned char slides; /* a bit for each hat that slides */
};

/* a gamepad, or one of the two halves that some are made of (gamepad_evdev_halves.c) */
enum port_evdev_half
{
	PORT_EVDEV_WHOLE,
	PORT_EVDEV_LEFT_HALF,
	PORT_EVDEV_RIGHT_HALF
};

struct port_evdev_pad
{
	int fd; /* -1: the entry is free */
	int port; /* -1: it has none yet */
	unsigned arrival; /* its place in the order in which they were added */
	long long heard; /* when its last report came, in milliseconds */
	enum port_evdev_half half;
	struct port_evdev_pad *other_half; /* NULL: a whole one, or one that waits for its other half */
	dev_t device; /* 0 for a stream that is not a device */
	struct port_evdev_identity who;

	/* whether it is a real pad's copy (gamepad_evdev_twice.c); times in nanoseconds */
	int is_virtual;   /* a program made it, so it may be a copy */
	int apart;        /* it is none: it had a press that no real pad shared */
	unsigned down;    /* what was down at its last report (port_evdev_down) */
	uint64_t stirred[PORT_EVDEV_STIRS]; /* when a real pad had its last presses, in turn */
	unsigned stirs;   /* how many it has had */
	uint64_t pressed; /* when a program's pad had the press that still waits for a real pad's to match it, or 0, */
	unsigned short press_buttons; /* and the buttons that were down then */
	unsigned char press_analog[PORT_ANALOG_COUNT];
	unsigned beside;  /* bits of playable real pads present since that press */
	int used;         /* a program's pad has reported a new button press since attachment */
	int shares;       /* its presses in a row that one real pad shared, */
	struct port_evdev_pad *like; /* this one */
	long long least, most; /* the shortest and the longest time from that pad's press to its own */

	/* how its keys and axes are read by the kernel's names (gamepad_evdev_layout.c) */
	int described; /* the device answered EVIOCGID (a pipe in a test does not) */
	unsigned char axes[ABS_MAX / 8 + 1]; /* a bit for each axis it reports */
	int z_is_stick; /* ABS_Z and ABS_RZ are the right stick, and it has no ABS_RX and ABS_RY */
	int turned;     /* ABS_Z and ABS_RZ are the right stick, and ABS_RX and ABS_RY the triggers */
	int settled;    /* "turned" is known, or needs no look any more (port_evdev_rest) */
	int silent;     /* the sticks appear to have no readings yet (port_evdev_is_silent) */
	unsigned char slides; /* a bit for each hat that slides */
	int clicks;     /* it reports BTN_DPAD_UP */
	int swap_xy;    /* BTN_X is the game's Y: the maker's pads are read so, or the player's setting says it */
	int no_bumpers; /* it has neither BTN_TL nor BTN_TR */
	int timed;      /* its events carry the steady clock's time */
	uint64_t when;  /* the last event's (nanoseconds; 0: not known) */
	int minimum[PORT_AXIS_COUNT];
	int maximum[PORT_AXIS_COUNT];
	int swap_mapped; /* swap X and Y on a mapped pad only if neither the player nor a launcher supplies the map */

	/* the state being built from the events since the last report */
	unsigned short key_bits;
	unsigned short hat_bits;
	unsigned char analog[PORT_ANALOG_COUNT];
	short sticks[4];
	int dropping; /* after SYN_DROPPED: events are skipped until a report */
	/* a part of an event that a pipe gave without the rest */
	unsigned char partial[sizeof(struct input_event)];
	size_t partial_length;

	/* the motors (gamepad_evdev_rumble.c) */
	int rumble;  /* the device takes speeds */
	int effect;  /* the number the kernel gave the pad's effect; -1: none was sent yet */
	int refused; /* how many sends in a row the device has refused */
	unsigned short sent_left; /* the speeds sent last, and when (milliseconds) */
	unsigned short sent_right;
	long long sent_at;

	/* a pad read by a map (gamepad_evdev_binds.c) */
	struct port_evdev_bind *binds; /* NULL: it is read by the kernel's names */
	int bind_count;
	int abs_minimum[ABS_CNT]; /* each axis's range */
	int abs_maximum[ABS_CNT];
	signed char hat_axes[4][2]; /* each hat's two axes: -1, 0 or 1 */
	unsigned int map_buttons;   /* the elements' state: a bit for each PORT_MAP_ button, */
	short map_axes[PORT_MAP_AXIS_COUNT]; /* and each axis's value */
};

/* the gamepad each of the game's ports last held */
struct port_evdev_last
{
	int known; /* 0: none yet, or a stream that is not a device */
	struct port_evdev_identity who;
	int spoke; /* a real pad has sent something in it, and no other one has come since */
};

/* ---- shared, under the lock ---- */

/* The lock guards the two tables. port_evdev_add, port_evdev_search and
   port_evdev_send_rumble take it themselves, so call them without it. Hold
   it for every other function below that uses a pad or these tables. */

extern pthread_mutex_t port_evdev_lock;
extern struct port_evdev_pad port_evdev_pads[PORT_EVDEV_MAX];
extern struct port_evdev_last port_evdev_last[PORT_EVDEV_PORTS];

/* ---- gamepad_evdev.c. WHO is NULL for a stream that is no device ---- */

/* Finds the other link of a gamepad that is there twice, by its cable and by Bluetooth, or NULL. Look for a
   physical whole pad with the same maker, model and number. Ignore empty and all-zero numbers. */
struct port_evdev_pad *port_evdev_link(const struct port_evdev_identity *who);
/* Adds an open device or stream as a gamepad. Returns its port number or
   PORT_EVDEV_WAITS if the backend accepts it without a port.
   The backend owns the descriptor in either case. Only a return of -1
   leaves the descriptor with the caller. */
int port_evdev_add(int fd, dev_t device, int is_virtual);
/* Chooses a port for a new gamepad. Returns PORT_EVDEV_WAITS for a
   virtual pad when a physical pad already has a port. Otherwise returns
   the claimed port number or -1 if no port is available. For a physical
   pad it first frees the port of each virtual pad that has reported
   no new button press since attachment. Those pads stay attached. */
int port_evdev_choose_port(int is_virtual, const struct port_evdev_identity *who);
/* Claims a port, trying matching records in port order first. Returns -1 if none is available. */
int port_evdev_claim(const struct port_evdev_identity *who);
/* notes whose a port is */
void port_evdev_remember(int port, const struct port_evdev_identity *who);
/* Hands a pad's state to the game, together with its other half's. Does
   nothing for a pad without a port. */
void port_evdev_publish(const struct port_evdev_pad *pad);

/* ---- gamepad_evdev_search.c ---- */

/* Scans the input folder for unattached gamepads unless HALO2_PORT_GAMEPADS starts with 0. */
void port_evdev_search(void);

/* ---- gamepad_evdev_maps.c ---- */

/* Loads the player's and launcher's gamepad mappings and SDL's lists of
   devices to ignore or allow. Call once when the backend starts. */
void port_evdev_load_maps(void);
/* what a device says of itself, or 0 if the ID query fails */
int port_evdev_describe(int fd, struct port_evdev_description *description);
/* whether SDL's device lists leave it out */
int port_evdev_ignored_device(const struct port_evdev_description *description);
/* the first button it has of those that joysticks and gamepads have; BTN_DIGI: none */
int port_evdev_first_button(const struct port_evdev_description *description);
/* Returns the mapping line for the device or NULL to use the kernel's
   names. Sets *given to 1 for a line supplied by the player or a launcher,
   and to 0 otherwise. */
const char *port_evdev_choose_map(const struct port_evdev_description *description, int *given);

/* ---- gamepad_evdev_binds.c ---- */

/* has a pad read by the line MAP from now on; with no memory for it the pad
   stays with the kernel's names */
void port_evdev_init_map(struct port_evdev_pad *pad, const struct port_evdev_description *description, const char *map);
/* the events of such a pad: a key's, an axis's, and a hat's AXIS (0 across, 1 up and down) */
void port_map_key(struct port_evdev_pad *pad, int code, int value);
void port_map_abs(struct port_evdev_pad *pad, int code, int raw);
void port_map_hat(struct port_evdev_pad *pad, int hat, int axis, int value);
/* and its state in the game's terms */
void port_map_state(const struct port_evdev_pad *pad, unsigned short *buttons, unsigned char analog[PORT_ANALOG_COUNT], short sticks[4]);

/* ---- gamepad_evdev_layout.c ---- */

/* finds out how a new pad's axes are to be read. DESCRIPTION is NULL for a
   stream that is no device; SWAP is HALO2_PORT_GAMEPAD_SWAP_XY's value, or NULL */
void port_evdev_init_axes(struct port_evdev_pad *pad, int fd, const struct port_evdev_description *description, const char *swap);
/* reads what the pad has down now */
void port_evdev_sync(struct port_evdev_pad *pad);
/* Updates the pad's state from one event and publishes it on SYN_REPORT.
   Returns 1 if this is the first report after SYN_DROPPED and the backend
   calls port_evdev_sync to read the current keys and axes. Otherwise returns 0.
   Events left in the same buffer may be older than that reading. */
int port_evdev_event(struct port_evdev_pad *pad, const struct input_event *event);
/* a pad's state in the game's terms */
void port_evdev_state(const struct port_evdev_pad *pad, unsigned short *buttons, unsigned char analog[PORT_ANALOG_COUNT], short sticks[4]);

/* ---- gamepad_evdev_twice.c ---- */

/* Returns what a pad has down, a bit for each button and each direction in which a stick is pushed far enough. The buttons'
   own bits also go into *buttons, and how far each analog button is pressed into analog. */
unsigned port_evdev_down(const struct port_evdev_pad *pad, unsigned short *buttons, unsigned char analog[PORT_ANALOG_COUNT]);
/* Acts on the new presses in a pad's last report. They can join two halves,
   show that a program's pad copies a real one, or get a port for a pad that
   has none. */
void port_evdev_look(struct port_evdev_pad *pad);
/* Tries to claim a port for each virtual pad that has none once its button
   press goes unmatched by a physical pad long enough. Returns 1 if any press
   still awaits a match, or 0 otherwise. */
int port_evdev_settle(void);

/* ---- gamepad_evdev_halves.c ---- */

/* Identifies the device as PORT_EVDEV_LEFT_HALF, PORT_EVDEV_RIGHT_HALF
   or PORT_EVDEV_WHOLE from its vendor and controls. */
enum port_evdev_half port_evdev_which_half(const struct port_evdev_description *description);
/* whether a pad is a half that waits for its other one */
int port_evdev_lone_half(const struct port_evdev_pad *pad);
/* whether the code names an edge button on this half, using the other half's bumper or trigger code */
int port_evdev_edge_button(const struct port_evdev_pad *pad, int code);
/* Assigns port to the gamepad and its other half, if present.
   Pass -1 to clear the assignment. */
void port_evdev_put(struct port_evdev_pad *pad, int port);
/* Returns the identity used to recognize a gamepad when it reconnects.
   A pair uses the right half's identity. A whole pad or an unpaired half
   uses its own. Returns NULL for a stream that is not a device. */
const struct port_evdev_identity *port_evdev_who(const struct port_evdev_pad *pad);
/* Adds the state of HALF, the other half of a pair, to the state in
   BUTTONS, ANALOG and STICKS. */
void port_evdev_add_half(const struct port_evdev_pad *half, unsigned short *buttons, unsigned char analog[PORT_ANALOG_COUNT], short sticks[4]);
/* Tries to pair a waiting half with a matching half of the other side.
   Returns their port number or PORT_EVDEV_WAITS if there is no match
   or no free port. A matched pair stays together while it waits for a port. */
int port_evdev_join(struct port_evdev_pad *pad);
/* Tries to pair a waiting half when its bumper is pressed.
   Holding both halves' bumpers together lets them pair. */
void port_evdev_half_pressed(struct port_evdev_pad *pad);
/* Separates a disconnected half from its partner. The remaining half
   immediately looks for another match and waits if it finds none. */
void port_evdev_part(struct port_evdev_pad *pad);

/* ---- gamepad_evdev_rumble.c ---- */

/* whether a stream takes motor speeds */
int port_evdev_takes_rumble(int fd);
/* Sends the requested motor speeds to each pad that accepts rumble.
   Sends them when they change and refreshes a running effect before it ends. */
void PORT_HOST_CALL port_evdev_send_rumble(void);

/* bit N of a list of bits, as the kernel gives them */
static inline int port_bit(const unsigned char *bits, int n)
{
	return (bits[n / 8] >> (n % 8)) & 1;
}

#endif
