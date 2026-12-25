/* port/runtime/gamepad_evdev.h: what the files of the Linux gamepad backend
   share. gamepad_evdev.c says which file does what. The game's digital button
   bits and analog button bytes are in runtime.h: PORT_PAD_ and PORT_ANALOG_. */

#ifndef PORT_GAMEPAD_EVDEV_H
#define PORT_GAMEPAD_EVDEV_H

#include <linux/input.h>
#include <pthread.h>
#include <stdint.h>
#include <sys/types.h>

#include "runtime.h"

#define PORT_EVDEV_MAX 16 /* four that play, each in two halves, as many copies, and some to spare */
#define PORT_EVDEV_WAITS (-2) /* port_evdev_add: taken, with no port yet */
#define PORT_EVDEV_STIRS 32 /* a real pad's last presses, for a copy that is read after several */
#define PORT_EVDEV_COPY_TICK_MS 20 /* the thread's step while a copy is looked at */
#define PORT_EVDEV_PORTS 4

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

/* a map's elements: the library's button and axis names, in its
   order */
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

/* one element of a map's line, with the device's code it reads */
struct port_evdev_bind
{
	unsigned char input;    /* PORT_BIND_BUTTON, _AXIS or _HAT */
	unsigned char output;   /* PORT_BIND_BUTTON or _AXIS */
	unsigned char target;   /* the element: a PORT_MAP_ button or axis */
	unsigned char hat_mask; /* a hat input's direction: 1 up, 2 right, 4 down, 8 left */
	int code;               /* the device's key or axis code, or a hat's number (0-3) */
	int input_minimum;      /* an axis input's range, -32768 to 32767; reversed by ~ */
	int input_maximum;
	int output_minimum;     /* an axis output's range */
	int output_maximum;
};

#define PORT_MAP_AXIS_MIN (-32768)
#define PORT_MAP_AXIS_MAX 32767

/* who a gamepad is: its bus, vendor, product and version, its own
   number (empty: it has none) and where it is plugged in */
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
	unsigned char slides; /* a bit for each hat that does (port_evdev_slides) */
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
	enum port_evdev_half half;
	struct port_evdev_pad *other_half; /* NULL: a whole one, or one that waits for its other half */
	dev_t device; /* 0 for a stream that is not a device */
	struct port_evdev_identity who;
	int is_virtual;   /* a program's device, possibly a copy */
	int apart;        /* no copy: it had a press that no real pad shared */
	unsigned down;    /* what was down at its last report (port_evdev_down) */
	uint64_t stirred[PORT_EVDEV_STIRS]; /* when something of it went down (nanoseconds), and how often it has */
	unsigned stirs;
	uint64_t pressed; /* the press of a program's pad that is looked at, or 0 */
	int used;         /* a program's pad that has been pressed */
	int shares;       /* its presses in a row that a real pad shared */
	long long least, most; /* and how long after that one's they came */
	int described; /* it answers an event device's calls (a pipe in a test does not) */
	unsigned char axes[ABS_MAX / 8 + 1]; /* the axes it reports, then */
	int z_is_stick; /* ABS_Z and ABS_RZ are the right stick */
	int turned;     /* and ABS_RX and ABS_RY the triggers, */
	int settled;    /* which is known, or needs no look any more (port_evdev_rest) */
	int silent;     /* the device has not told of its sticks yet (port_evdev_is_silent) */
	unsigned char slides; /* a bit for each hat that slides, */
	int clicks;     /* and it has keys for the direction pad */
	int swap_xy; /* the two are named by position, or HALO2_PORT_GAMEPAD_SWAP_XY when the pad was attached */
	int no_bumpers; /* it has neither BTN_TL nor BTN_TR */
	int timed; /* its events carry the steady clock's time */
	uint64_t when; /* the last event's (nanoseconds; 0: not known) */
	int minimum[PORT_AXIS_COUNT];
	int maximum[PORT_AXIS_COUNT];
	int swap_mapped; /* a map that the player did not give, with HALO2_PORT_GAMEPAD_SWAP_XY at 1 */
	/* the state being built from the events since the last report */
	unsigned short key_bits;
	unsigned short hat_bits;
	unsigned char analog[PORT_ANALOG_COUNT];
	short sticks[4];
	int dropping; /* after SYN_DROPPED: events are skipped until a report */
	/* a part of an event a pipe gave without the rest */
	unsigned char partial[sizeof(struct input_event)];
	size_t partial_length;
	/* rumble: whether the device takes it, the number the kernel
	   gave the gamepad's effect (-1 before the first upload), the sends it
	   refused in a row, the speeds last sent and when */
	int rumble;
	int effect;
	int refused;
	unsigned short sent_left;
	unsigned short sent_right;
	long long sent_at;
	/* a mapped pad (binds NULL for the kernel's layout): its
	   bindings, each axis's range, the binding each axis last matched
	   (-1 none), each hat's two axes and directions, and the elements'
	   state, the library's buttons as bits and its axes */
	struct port_evdev_bind *binds;
	int bind_count;
	int abs_minimum[ABS_CNT];
	int abs_maximum[ABS_CNT];
	signed char axis_match[ABS_CNT];
	signed char hat_axes[4][2];
	unsigned char hat_mask[4];
	unsigned int map_buttons;
	short map_axes[PORT_MAP_AXIS_COUNT];
};

/* the gamepad each of the game's ports last held (known 0: none yet, or a
   stream that is not a device) */
struct port_evdev_last
{
	int known;
	struct port_evdev_identity who;
	int spoke; /* a real pad has sent something in it */
};

/* ---- shared, under the lock (gamepad_evdev.c) ---- */

extern pthread_mutex_t port_evdev_lock;
extern struct port_evdev_pad port_evdev_pads[PORT_EVDEV_MAX];
extern struct port_evdev_last port_evdev_last[PORT_EVDEV_PORTS];

/* gamepad_evdev.c: an open device or stream as a gamepad: its port,
   PORT_EVDEV_WAITS, or -1 (the descriptor stays the caller's); a port for one
   that has just come, and for any, the one it had last where that is free; a
   note of whose a port is; and a pad's state handed to the game. WHO is NULL
   for a stream that is no device */
int port_evdev_add(int fd, dev_t device, int is_virtual);
int port_evdev_choose_port(int is_virtual, const struct port_evdev_identity *who);
int port_evdev_claim(const struct port_evdev_identity *who);
void port_evdev_remember(int port, const struct port_evdev_identity *who);
void port_evdev_publish(const struct port_evdev_pad *pad);

/* gamepad_evdev_search.c: one search for gamepads that are not plugged in yet */
void port_evdev_search(void);

/* gamepad_evdev_maps.c: the lines read, once; what a device says of itself (0:
   it is no event device); and the line it is read by, or NULL for the
   kernel's names (GIVEN: the player gave it) */
void port_evdev_load_maps(void);
int port_evdev_describe(int fd, struct port_evdev_description *description);
int port_evdev_ignored_device(const struct port_evdev_description *description);
int port_evdev_first_button(const struct port_evdev_description *description);
const char *port_evdev_choose_map(const struct port_evdev_description *description, int *given);

/* gamepad_evdev_binds.c: a pad read by the line MAP from now on (with no memory
   for it, by the kernel's names), its events, and its state in the game's
   terms */
void port_evdev_init_map(struct port_evdev_pad *pad, const struct port_evdev_description *description, const char *map);
void port_map_key(struct port_evdev_pad *pad, int code, int value);
void port_map_abs(struct port_evdev_pad *pad, int code, int raw);
void port_map_hat(struct port_evdev_pad *pad, int hat, int axis, int value);
void port_map_state(const struct port_evdev_pad *pad, unsigned short *buttons, unsigned char analog[PORT_ANALOG_COUNT], short sticks[4]);

/* gamepad_evdev_layout.c: a pad's axes (DESCRIPTION is NULL for a stream that
   is no device; SWAP is the setting for X and Y, or NULL), what it has down
   now, one event of it, and its state in the game's terms */
void port_evdev_init_axes(struct port_evdev_pad *pad, int fd, const struct port_evdev_description *description, const char *swap);
void port_evdev_sync(struct port_evdev_pad *pad);
void port_evdev_event(struct port_evdev_pad *pad, const struct input_event *event);
void port_evdev_state(const struct port_evdev_pad *pad, unsigned short *buttons, unsigned char analog[PORT_ANALOG_COUNT], short sticks[4]);

/* gamepad_evdev_twice.c: what a pad has down, a bit each; a look at what its
   last report has pressed; and at the presses of programs' pads that no real
   pad has shared in time: whether one is still looked at */
unsigned port_evdev_down(const struct port_evdev_pad *pad);
void port_evdev_look(struct port_evdev_pad *pad);
int port_evdev_settle(void);

/* gamepad_evdev_halves.c. Whether a device is half a gamepad, and a pad one
   that waits for its other half */
enum port_evdev_half port_evdev_which_half(const struct port_evdev_description *description);
int port_evdev_lone_half(const struct port_evdev_pad *pad);
/* whether a half's button is one that a whole gamepad has not */
int port_evdev_edge_button(const struct port_evdev_pad *pad, int code);
/* a port, or -1 for none, for a gamepad and its other half; and who the two
   are, by which their port knows them again: NULL for a stream that is no
   device */
void port_evdev_put(struct port_evdev_pad *pad, int port);
const struct port_evdev_identity *port_evdev_who(const struct port_evdev_pad *pad);
/* the state of the other HALF put to a half's */
void port_evdev_add_half(const struct port_evdev_pad *half, unsigned short *buttons, unsigned char analog[PORT_ANALOG_COUNT], short sticks[4]);
/* a half that waits put together with one of the other kind that does: their
   port, or PORT_EVDEV_WAITS; the same after a press on one that waits, as the
   bumpers of two bring them together; and a half that has gone taken from its
   other one, which then waits again */
int port_evdev_join(struct port_evdev_pad *pad);
void port_evdev_half_pressed(struct port_evdev_pad *pad);
void port_evdev_part(struct port_evdev_pad *pad);

/* gamepad_evdev_rumble.c: whether a stream takes motor speeds; and every pad
   sent those that the game last asked for, where they have changed */
int port_evdev_takes_rumble(int fd);
void PORT_HOST_CALL port_evdev_send_rumble(void);

static inline int port_bit(const unsigned char *bits, int n)
{
	return (bits[n / 8] >> (n % 8)) & 1;
}

#endif
