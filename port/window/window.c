/* port/window/window.c: the port's window, the part both hosts share. The
   graphics device hands each presented frame to port_window_present
   (window.h); with HALO2_PORT_WINDOW=1 the first frame opens a window of
   its size (times HALO2_PORT_WINDOW_SCALE) through one of the backends
   (window_library.c: the host's window library, loaded at run time;
   window_system.c: Windows's own window calls), and the keyboard and
   mouse are plugged into the game as a gamepad through the runtime's
   slots (port/runtime/host_input.h). Without the switch nothing is
   loaded and the call returns at once; without the library or without a
   display one line on the standard error says so and the run goes on as
   before.

   The keyboard and mouse as a gamepad. The game reads a gamepad's state
   in its own terms (port/runtime/README.md, "Gamepads"): eight analog
   buttons 0-255 (A, B, X, Y, black, white, the triggers), eight digital
   bits (the pad's four directions, start, back, the two stick presses)
   and two sticks, -32768 to 32767, up and right positive. A map names,
   for each of the gamepad's elements, the keys and mouse inputs that
   drive it (README.md, "The map"): a key or button held is the analog
   button at 255, the bit set, or a stick half at its end; the mouse's
   motion is the right stick, its speed scaled by HALO2_PORT_WINDOW_MOUSE
   and started past the game's own dead zone (9000 on each axis:
   unknown_1248b0.cpp's input_thumbstick_dead_zone), so the slowest motion
   already turns. The state goes to the runtime just before each of the
   game's reads of the port (port_gamepad_backend_calls) and after each
   frame's events. A key or button pressed and let go again between two
   hand-overs still reads as held at the next one, so a tap shorter than
   a frame reaches the game (port_window_give_state).

   Threads. The backends' calls are made on the thread that presents (the
   window belongs to it). The runtime's call before a read may come on
   another thread: it then gives the state the last frame's events made;
   on the presenting thread it takes the waiting events first.

   The window's own cost. The time spent inside the window's calls is
   added up by part (opening, showing a frame, a frame's events, the call
   before a read), so a frame rate measurement can leave the window out:
   port_window_read_status gives the sums, and HALO2_PORT_WINDOW_COUNTS=N
   prints them every N frames (README.md, "The window's own cost"). */

#ifdef _WIN32
#include <pthread.h> /* the runtime's host layer (port/runtime/windows) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#else
#define _GNU_SOURCE
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#endif

#include "window.h"
#include "window_backend.h"
#include "../runtime/host_input.h"

/* ---- settings ---- */

const char *port_window_setting(const char *name)
{
	const char *value = getenv(name);
	return value && *value ? value : NULL;
}

/* ---- notes ---- */

static pthread_mutex_t port_window_note_lock = PTHREAD_MUTEX_INITIALIZER;

void port_window_note(const char *text)
{
	/* each different text once (the first 32 kept) */
	static const char *said[32];
	static int count;
	int i, again = 0;
	if (!text)
		return;
	pthread_mutex_lock(&port_window_note_lock);
	for (i = 0; i < count; i++)
		if (said[i] == text || strcmp(said[i], text) == 0)
			again = 1;
	if (!again && count < 32)
		said[count++] = text;
	pthread_mutex_unlock(&port_window_note_lock);
	if (!again)
	{
		fprintf(stderr, "port window: %s\n", text);
		fflush(stderr);
	}
}

/* ---- the map ---- */

/* the gamepad's elements, in the names of the gamepad map lines of lane
   12's backend (port/runtime/README.md, "Maps for pads with another
   layout"); rightshoulder is black and leftshoulder white, as there */
enum
{
	PORT_WINDOW_A, PORT_WINDOW_B, PORT_WINDOW_X, PORT_WINDOW_Y, PORT_WINDOW_BLACK, PORT_WINDOW_WHITE,
	PORT_WINDOW_LEFT_TRIGGER, PORT_WINDOW_RIGHT_TRIGGER, /* analog buttons 0-7 */
	PORT_WINDOW_DPAD_UP, PORT_WINDOW_DPAD_DOWN, PORT_WINDOW_DPAD_LEFT, PORT_WINDOW_DPAD_RIGHT, PORT_WINDOW_START,
	PORT_WINDOW_BACK, PORT_WINDOW_LEFT_THUMB, PORT_WINDOW_RIGHT_THUMB, /* digital bits 0x01-0x80 */
	PORT_WINDOW_HALVES, /* +leftx, -leftx, +lefty, -lefty, +rightx, -rightx, +righty, -righty */
	PORT_WINDOW_AXES = PORT_WINDOW_HALVES + 8, /* leftx, lefty, rightx, righty */
	PORT_WINDOW_ELEMENTS = PORT_WINDOW_AXES + 4
};

static const char *const port_window_elements[PORT_WINDOW_ELEMENTS] = {
	"a", "b", "x", "y", "rightshoulder", "leftshoulder", "lefttrigger", "righttrigger",
	"dpup", "dpdown", "dpleft", "dpright", "start", "back", "leftstick", "rightstick",
	"+leftx", "-leftx", "+lefty", "-lefty", "+rightx", "-rightx", "+righty", "-righty",
	"leftx", "lefty", "rightx", "righty"};

enum { PORT_WINDOW_KEY, PORT_WINDOW_BUTTON, PORT_WINDOW_WHEEL, PORT_WINDOW_MOTION };

struct port_window_binding
{
	unsigned char element;
	unsigned char kind;
	unsigned short code;   /* the key's position; the button 1-5; the wheel 1 up, 2 down; the axis 0 x, 1 y */
	unsigned char reversed;
};

#define PORT_WINDOW_BINDINGS 128

/* the keys by name: the USB HID keyboard usage of each */
struct port_window_key_name
{
	const char *name;
	unsigned short key;
};

static const struct port_window_key_name port_window_key_names[] = {
	{"enter", 40}, {"return", 40}, {"escape", 41}, {"backspace", 42}, {"tab", 43}, {"space", 44},
	{"minus", 45}, {"equals", 46}, {"leftbracket", 47}, {"rightbracket", 48}, {"backslash", 49},
	{"semicolon", 51}, {"apostrophe", 52}, {"grave", 53}, {"comma", 54}, {"period", 55}, {"slash", 56},
	{"capslock", 57}, {"printscreen", 70}, {"scrolllock", 71}, {"pause", 72}, {"insert", 73},
	{"home", 74}, {"pageup", 75}, {"delete", 76}, {"end", 77}, {"pagedown", 78}, {"right", 79},
	{"left", 80}, {"down", 81}, {"up", 82}, {"numlock", 83}, {"kp_divide", 84}, {"kp_multiply", 85},
	{"kp_minus", 86}, {"kp_plus", 87}, {"kp_enter", 88}, {"kp_period", 99}, {"lctrl", 224},
	{"lshift", 225}, {"lalt", 226}, {"lgui", 227}, {"rctrl", 228}, {"rshift", 229}, {"ralt", 230},
	{"rgui", 231}};

/* the default map, in the map's own form (README.md shows it) */
static const char port_window_default_map[] =
	"keyboard,default,"
	"a:space,a:enter,b:q,b:backspace,x:e,x:r,y:1,y:wheelup,y:wheeldown,"
	"rightshoulder:g,leftshoulder:f,lefttrigger:mouseright,righttrigger:mouseleft,"
	"dpup:up,dpdown:down,dpleft:left,dpright:right,start:escape,back:tab,"
	"leftstick:lctrl,leftstick:c,rightstick:mousemiddle,rightstick:z,"
	"-lefty:w,+lefty:s,-leftx:a,+leftx:d,"
	"rightx:mousex,righty:mousey,-righty:i,+righty:k,-rightx:j,+rightx:l,";

static int port_window_lower(int c)
{
	return c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c;
}

/* the length of text before its first character among stops (or its
   end); the Windows host layer has no strcspn */
static size_t port_window_until(const char *text, const char *stops)
{
	size_t length = 0;
	while (text[length] && !strchr(stops, text[length]))
		length++;
	return length;
}

/* text equal to a name, without regard to case */
static int port_window_named(const char *text, size_t length, const char *name)
{
	size_t i;
	for (i = 0; i < length; i++)
		if (!name[i] || port_window_lower((unsigned char)text[i]) != name[i])
			return 0;
	return name[length] == 0;
}

static int port_window_number(const char *text, size_t length, unsigned limit, unsigned *out)
{
	unsigned value = 0;
	size_t i;
	if (!length || length > 4)
		return 0;
	for (i = 0; i < length; i++)
	{
		if (text[i] < '0' || text[i] > '9')
			return 0;
		value = value * 10 + (unsigned)(text[i] - '0');
	}
	if (value >= limit)
		return 0;
	*out = value;
	return 1;
}

/* a binding's source from its text: 1, or 0 when the text names none */
static int port_window_source(const char *text, size_t length, struct port_window_binding *out)
{
	size_t i;
	unsigned value;
	out->reversed = 0;
	if (length > 1 && text[length - 1] == '~')
	{
		out->reversed = 1;
		length--;
	}
	if (port_window_named(text, length, "mousex") || port_window_named(text, length, "mousey"))
	{
		out->kind = PORT_WINDOW_MOTION;
		out->code = port_window_lower((unsigned char)text[5]) == 'x' ? 0 : 1;
		return 1;
	}
	if (out->reversed)
		return 0; /* only an axis turns round */
	if (port_window_named(text, length, "wheelup") || port_window_named(text, length, "wheeldown"))
	{
		out->kind = PORT_WINDOW_WHEEL;
		out->code = port_window_lower((unsigned char)text[5]) == 'u' ? 1 : 2;
		return 1;
	}
	out->kind = PORT_WINDOW_BUTTON;
	if (port_window_named(text, length, "mouseleft"))
		return out->code = 1, 1;
	if (port_window_named(text, length, "mousemiddle"))
		return out->code = 2, 1;
	if (port_window_named(text, length, "mouseright"))
		return out->code = 3, 1;
	if (length == 6 && port_window_named(text, 5, "mouse") && (text[5] == '4' || text[5] == '5'))
		return out->code = (unsigned short)(text[5] - '0'), 1;
	out->kind = PORT_WINDOW_KEY;
	if (length == 1)
	{
		int c = port_window_lower((unsigned char)text[0]);
		if (c >= 'a' && c <= 'z')
			return out->code = (unsigned short)(4 + c - 'a'), 1;
		if (c >= '1' && c <= '9')
			return out->code = (unsigned short)(30 + c - '1'), 1;
		if (c == '0')
			return out->code = 39, 1;
	}
	if ((length == 2 || length == 3) && port_window_lower((unsigned char)text[0]) == 'f' &&
		port_window_number(text + 1, length - 1, 13, &value) && value >= 1)
		return out->code = (unsigned short)(58 + value - 1), 1;
	if (length == 3 && port_window_named(text, 2, "kp") && text[2] >= '0' && text[2] <= '9')
		return out->code = (unsigned short)(text[2] == '0' ? 98 : 89 + text[2] - '1'), 1;
	if (length > 3 && port_window_named(text, 3, "key") && port_window_number(text + 3, length - 3, PORT_WINDOW_KEYS, &value))
		return out->code = (unsigned short)value, 1;
	for (i = 0; i < sizeof(port_window_key_names) / sizeof(port_window_key_names[0]); i++)
		if (port_window_named(text, length, port_window_key_names[i].name))
			return out->code = port_window_key_names[i].key, 1;
	return 0;
}

/* one map line's bindings: the number read, or -1 when the line is not
   a keyboard line for this host (left alone, as a gamepad line is) */
static int port_window_parse_line(const char *line, struct port_window_binding *bindings, char *name, size_t room,
	int report)
{
	const char *at = line, *end;
	int field = 0, count = 0;
	char note[200];
	while (*at == ' ' || *at == '\t')
		at++;
	if (*at == '#' || *at == 0)
		return -1;
	/* the platform first: a line for another host is not this host's */
	{
		const char *platform = strstr(line, "platform:");
		if (platform)
		{
			const char *value = platform + 9;
			size_t length = port_window_until(value, ",\r\n");
#ifdef _WIN32
			if (!port_window_named(value, length, "windows"))
#else
			if (!port_window_named(value, length, "linux"))
#endif
				return -1;
		}
	}
	for (;; at = end + 1, field++)
	{
		size_t length;
		const char *colon;
		end = at + port_window_until(at, ",\r\n");
		length = (size_t)(end - at);
		while (length && (at[0] == ' ' || at[0] == '\t'))
			at++, length--;
		while (length && (at[length - 1] == ' ' || at[length - 1] == '\t'))
			length--;
		if (field == 0)
		{
			if (!port_window_named(at, length, "keyboard"))
				return -1;
		}
		else if (field == 1)
		{
			size_t take = length < room - 1 ? length : room - 1;
			memcpy(name, at, take);
			name[take] = 0;
		}
		else if (length)
		{
			struct port_window_binding binding;
			unsigned element;
			colon = at;
			while (colon < at + length && *colon != ':')
				colon++;
			if (colon == at + length)
			{
				if (report)
				{
					snprintf(note, sizeof(note), "map: \"%.*s\" has no colon; left out", (int)length, at);
					port_window_note(strdup(note));
				}
			}
			else if (port_window_named(at, (size_t)(colon - at), "platform"))
				;
			else
			{
				size_t element_length = (size_t)(colon - at);
				for (element = 0; element < PORT_WINDOW_ELEMENTS; element++)
					if (port_window_named(at, element_length, port_window_elements[element]))
						break;
				if (element == PORT_WINDOW_ELEMENTS ||
					!port_window_source(colon + 1, length - element_length - 1, &binding) ||
					(element >= PORT_WINDOW_AXES) != (binding.kind == PORT_WINDOW_MOTION))
				{
					/* an element the console's pad has not (guide, paddles,
					   touchpad), a source not known, or a key on a whole axis
					   (its halves take keys) or the mouse's motion on a button */
					if (report)
					{
						snprintf(note, sizeof(note), "map: \"%.*s\" binds nothing the window knows; left out",
							(int)length, at);
						port_window_note(strdup(note));
					}
				}
				else if (count < PORT_WINDOW_BINDINGS)
				{
					binding.element = (unsigned char)element;
					bindings[count++] = binding;
				}
			}
		}
		if (*end != ',')
			break;
	}
	return count;
}

/* ---- the state ---- */

#ifdef _WIN32
typedef unsigned long port_window_thread;
static port_window_thread port_window_this_thread(void)
{
	return port_host_thread_id();
}
static int port_window_same_thread(port_window_thread a, port_window_thread b)
{
	return a == b;
}
#else
typedef pthread_t port_window_thread;
static port_window_thread port_window_this_thread(void)
{
	return pthread_self();
}
static int port_window_same_thread(port_window_thread a, port_window_thread b)
{
	return pthread_equal(a, b);
}
#endif

static pthread_mutex_t port_window_lock = PTHREAD_MUTEX_INITIALIZER;

static struct
{
	int asked, wanted, state;
	const struct port_window_backend *backend;
	port_window_thread thread;
	unsigned scale, frame_width, frame_height;
	int port, hook, focused, capture_wanted, captured, capture_on;
	unsigned long counts_every;
	double hook_seen;
	unsigned long frames, events, reads;
	/* seconds inside the window's calls: the open, the frames' showing,
	   the frames' events, the calls before reads; the longest frame (its
	   showing and events); and the sums at the last line of counts */
	double open_time, show_time, events_time, read_time, worst_frame;
	double counted_show, counted_events, counted_read;
	unsigned long counted_frames, counted_reads;
	unsigned char keys[PORT_WINDOW_KEYS];
	unsigned char buttons[8];
	/* a key or button that went down since the state was last handed to
	   the runtime: it reads as held at the next hand-over even when it has
	   come up again by then, so a tap shorter than a frame (or than the
	   gap between two reads) is not lost. 1: not handed over yet; 2:
	   handed over after a frame's events, where no read is known to
	   follow (port_window_give_state) */
	unsigned char key_tapped[PORT_WINDOW_KEYS];
	unsigned char button_tapped[8];
	int tapped;
	/* the wheel: notches waiting (up positive), and the one being given:
	   its direction, the hand-overs left with its button down and then up */
	int wheel_waiting, wheel_direction, wheel_down_left, wheel_up_left;
	/* the mouse: motion since the last sample, the sample's time, and the
	   speed then, as a fraction of the stick's travel (y down) */
	double motion_x, motion_y, sampled, mouse_x, mouse_y, sensitivity;
	struct port_window_binding bindings[PORT_WINDOW_BINDINGS];
	int binding_count;
	char map_name[64];
	char describe[96];
} port_window;

static double port_window_now(void)
{
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return (double)now.tv_sec + (double)now.tv_nsec * 1e-9;
}

/* the game's thumbstick dead zone (unknown_1248b0.cpp), on each axis */
#define PORT_WINDOW_DEAD_ZONE 9000
/* mouse speed, in pixels a second, that takes the stick to its end at
   sensitivity 1 */
#define PORT_WINDOW_FULL_SPEED 1000.0
/* the shortest time a mouse speed is taken over */
#define PORT_WINDOW_SAMPLE 0.008
/* a runtime call before reads not heard of for this long: the frame's
   events give the state instead */
#define PORT_WINDOW_HOOK_QUIET 0.5

static short port_window_stick(int plus, int minus, double mouse)
{
	double magnitude;
	if (plus != minus)
		return plus ? 32767 : -32768;
	if (mouse > 1.0)
		mouse = 1.0;
	if (mouse < -1.0)
		mouse = -1.0;
	magnitude = mouse < 0 ? -mouse : mouse;
	if (magnitude < 1e-6)
		return 0;
	magnitude = PORT_WINDOW_DEAD_ZONE + magnitude * (32767 - PORT_WINDOW_DEAD_ZONE);
	return (short)(mouse < 0 ? -magnitude : magnitude);
}

/* the taps a frame's hand-over has shown since the frame before it are
   over (lock held) */
static void port_window_end_shown_taps(void)
{
	int i, left = 0;
	for (i = 0; i < PORT_WINDOW_KEYS; i++)
	{
		if (port_window.key_tapped[i] == 2)
			port_window.key_tapped[i] = 0;
		left |= port_window.key_tapped[i];
	}
	for (i = 0; i < 8; i++)
	{
		if (port_window.button_tapped[i] == 2)
			port_window.button_tapped[i] = 0;
		left |= port_window.button_tapped[i];
	}
	port_window.tapped = left != 0;
}

/* the gamepad state from the keys, buttons, wheel and mouse (lock held);
   each call is one hand-over to the runtime (the wheel's notch counts
   them). from_read: the hand-over is the one just before a read of the
   game's, which takes the state at once; otherwise it follows a frame's
   events and the state stays in the runtime until the next hand-over.

   A tap (a key or button that came up again before any hand-over) must
   reach one read of the game's. At a read's hand-over it is shown and is
   over. At a frame's hand-over it is shown and kept: if a read's
   hand-over comes next, that one shows it again and ends it (the read
   would otherwise find it already gone); if the next frame's hand-over
   comes first, the tap has been in the runtime for a whole frame, and
   ends there. */
static void port_window_give_state(int from_read)
{
	int down[PORT_WINDOW_AXES];
	double axis[4] = {0, 0, 0, 0};
	unsigned short buttons = 0;
	unsigned char analog[8];
	int i, wheel = 0;
	if (port_window.port < 0)
		return;
	if (!from_read && port_window.tapped)
		port_window_end_shown_taps();
	if (!port_window.wheel_down_left && !port_window.wheel_up_left && port_window.wheel_waiting)
	{
		port_window.wheel_direction = port_window.wheel_waiting > 0 ? 1 : 2;
		port_window.wheel_waiting += port_window.wheel_waiting > 0 ? -1 : 1;
		port_window.wheel_down_left = 2;
	}
	if (port_window.wheel_down_left)
		wheel = port_window.wheel_direction;
	memset(down, 0, sizeof(down));
	for (i = 0; i < port_window.binding_count; i++)
	{
		const struct port_window_binding *b = &port_window.bindings[i];
		int on = 0;
		switch (b->kind)
		{
		case PORT_WINDOW_KEY:
			on = port_window.keys[b->code] || port_window.key_tapped[b->code];
			break;
		case PORT_WINDOW_BUTTON:
			on = port_window.buttons[b->code & 7] || port_window.button_tapped[b->code & 7];
			break;
		case PORT_WINDOW_WHEEL:
			on = wheel == b->code;
			break;
		case PORT_WINDOW_MOTION:
			axis[b->element - PORT_WINDOW_AXES] += (b->code ? port_window.mouse_y : port_window.mouse_x) *
				(b->reversed ? -1.0 : 1.0);
			break;
		}
		if (on && b->element < PORT_WINDOW_AXES)
			down[b->element] = 1;
	}
	for (i = 0; i < 8; i++)
		analog[i] = down[i] ? 255 : 0;
	for (i = 0; i < 8; i++)
		if (down[PORT_WINDOW_DPAD_UP + i])
			buttons |= (unsigned short)(1u << i);
	/* the lines' y is down positive, as on the device; the game's is up */
	{
		short lx = port_window_stick(down[PORT_WINDOW_HALVES + 0], down[PORT_WINDOW_HALVES + 1], axis[0]);
		short ly = port_window_stick(down[PORT_WINDOW_HALVES + 3], down[PORT_WINDOW_HALVES + 2], -axis[1]);
		short rx = port_window_stick(down[PORT_WINDOW_HALVES + 4], down[PORT_WINDOW_HALVES + 5], axis[2]);
		short ry = port_window_stick(down[PORT_WINDOW_HALVES + 7], down[PORT_WINDOW_HALVES + 6], -axis[3]);
		port_gamepad_set_state(port_window.port, buttons, analog, lx, ly, rx, ry);
	}
	if (port_window.tapped && from_read)
	{
		/* the game's read takes them now */
		memset(port_window.key_tapped, 0, sizeof(port_window.key_tapped));
		memset(port_window.button_tapped, 0, sizeof(port_window.button_tapped));
		port_window.tapped = 0;
	}
	else if (port_window.tapped)
	{
		/* shown after a frame's events: kept for a read's hand-over, or
		   until the next frame's */
		for (i = 0; i < PORT_WINDOW_KEYS; i++)
			if (port_window.key_tapped[i])
				port_window.key_tapped[i] = 2;
		for (i = 0; i < 8; i++)
			if (port_window.button_tapped[i])
				port_window.button_tapped[i] = 2;
	}
	if (port_window.wheel_down_left)
	{
		if (--port_window.wheel_down_left == 0)
			port_window.wheel_up_left = 1;
	}
	else if (port_window.wheel_up_left)
		port_window.wheel_up_left--;
}

/* the mouse's speed over the motion since the last sample, once that is
   long enough to measure (lock held) */
static void port_window_sample(double now)
{
	double elapsed = now - port_window.sampled;
	if (elapsed < PORT_WINDOW_SAMPLE)
		return;
	port_window.mouse_x = port_window.motion_x / elapsed * port_window.sensitivity / PORT_WINDOW_FULL_SPEED;
	port_window.mouse_y = port_window.motion_y / elapsed * port_window.sensitivity / PORT_WINDOW_FULL_SPEED;
	port_window.motion_x = port_window.motion_y = 0;
	port_window.sampled = now;
}

/* the backend's events: its pump, then the speed's sample; the state goes
   to the runtime when the runtime's call before reads is not ours or has
   gone quiet (otherwise the read takes it) */
static void port_window_events(int from_read)
{
	double now;
	port_window.backend->pump();
	now = port_window_now();
	pthread_mutex_lock(&port_window_lock);
	port_window_sample(now);
	if (!from_read && (!port_window.hook || now - port_window.hook_seen > PORT_WINDOW_HOOK_QUIET))
		port_window_give_state(0);
	pthread_mutex_unlock(&port_window_lock);
}

/* the runtime's call just before the game reads a port */
static void PORT_HOST_CALL port_window_before_read(int port)
{
	int pump;
	double began = port_window_now(), ended;
	pthread_mutex_lock(&port_window_lock);
	pump = port == port_window.port && port_window.state == PORT_WINDOW_OPEN &&
		port_window_same_thread(port_window.thread, port_window_this_thread());
	pthread_mutex_unlock(&port_window_lock);
	if (pump)
		port_window_events(1);
	pthread_mutex_lock(&port_window_lock);
	if (port == port_window.port)
	{
		port_window.reads++;
		port_window_give_state(1);
		ended = port_window_now();
		port_window.hook_seen = ended;
		port_window.read_time += ended - began;
	}
	pthread_mutex_unlock(&port_window_lock);
}

/* ---- the backends' events (presenting thread) ---- */

void port_window_on_event(void)
{
	pthread_mutex_lock(&port_window_lock);
	port_window.events++;
	pthread_mutex_unlock(&port_window_lock);
}

void port_window_on_key(unsigned key, int down)
{
	if (key >= PORT_WINDOW_KEYS)
		return;
	pthread_mutex_lock(&port_window_lock);
	port_window.keys[key] = (unsigned char)(down != 0);
	if (down)
		port_window.key_tapped[key] = 1, port_window.tapped = 1;
	pthread_mutex_unlock(&port_window_lock);
}

static void port_window_capture(int on);

void port_window_on_button(unsigned button, int down)
{
	int again;
	if (button >= 8)
		return;
	pthread_mutex_lock(&port_window_lock);
	port_window.buttons[button] = (unsigned char)(down != 0);
	if (down)
		port_window.button_tapped[button] = 1, port_window.tapped = 1;
	/* a click in a focused window whose capture was let go or refused
	   asks for it again */
	again = down && port_window.focused && port_window.capture_on && !port_window.captured;
	pthread_mutex_unlock(&port_window_lock);
	if (again)
		port_window_capture(1);
}

void port_window_on_motion(int dx, int dy)
{
	pthread_mutex_lock(&port_window_lock);
	port_window.motion_x += dx;
	port_window.motion_y += dy;
	pthread_mutex_unlock(&port_window_lock);
}

void port_window_on_wheel(int steps)
{
	pthread_mutex_lock(&port_window_lock);
	port_window.wheel_waiting += steps;
	if (port_window.wheel_waiting > 4)
		port_window.wheel_waiting = 4;
	if (port_window.wheel_waiting < -4)
		port_window.wheel_waiting = -4;
	pthread_mutex_unlock(&port_window_lock);
}

/* the capture follows the focus (HALO2_PORT_WINDOW_CAPTURE=0 never
   captures) */
static void port_window_capture(int on)
{
	int done;
	pthread_mutex_lock(&port_window_lock);
	on = on && port_window.capture_on;
	port_window.capture_wanted = on;
	pthread_mutex_unlock(&port_window_lock);
	done = port_window.backend->capture(on);
	pthread_mutex_lock(&port_window_lock);
	port_window.captured = on && done;
	pthread_mutex_unlock(&port_window_lock);
	if (on && !done)
		port_window_note("the window library cannot capture the mouse here; its motion still reaches the "
			"game while the pointer is over the window");
}

void port_window_on_focus(int gained)
{
	pthread_mutex_lock(&port_window_lock);
	port_window.focused = gained != 0;
	if (!gained)
	{
		/* keys let go elsewhere never come back up here: nothing stays held */
		memset(port_window.keys, 0, sizeof(port_window.keys));
		memset(port_window.buttons, 0, sizeof(port_window.buttons));
		memset(port_window.key_tapped, 0, sizeof(port_window.key_tapped));
		memset(port_window.button_tapped, 0, sizeof(port_window.button_tapped));
		port_window.tapped = 0;
		port_window.wheel_waiting = 0;
		port_window.motion_x = port_window.motion_y = 0;
		port_window.mouse_x = port_window.mouse_y = 0;
	}
	pthread_mutex_unlock(&port_window_lock);
	port_window_capture(gained);
}

#ifdef _WIN32
/* the start-up's way for Ctrl+C (port/runtime/windows/start.c): a thread
   of the program's own calls exit with the status the system's default
   gives, while the game's thread goes on until the process ends */
#define PORT_WINDOW_INTERRUPT_STATUS 0xc000013aul
static void *port_window_end(void *unused)
{
	(void)unused;
	exit((int)PORT_WINDOW_INTERRUPT_STATUS);
	return NULL;
}
#endif

/* the player closed the window: the run ends as Ctrl+C ends it. On Linux
   that is the system's default for the interrupt signal (the port sets no
   handler for it: port/link/start.cpp, port/runtime/README.md), so the
   signal goes to the process with its default action back in place; on
   Windows it is the start-up's handler's way (above) */
void port_window_on_close(void)
{
	pthread_mutex_lock(&port_window_lock);
	if (port_window.state == PORT_WINDOW_CLOSED)
	{
		pthread_mutex_unlock(&port_window_lock);
		return;
	}
	port_window.state = PORT_WINDOW_CLOSED;
	pthread_mutex_unlock(&port_window_lock);
#ifdef _WIN32
	fputs("port window: the window was closed; the program ends through exit, as at Ctrl+C\n", stderr);
	fflush(stderr);
	{
		pthread_t thread;
		pthread_attr_t attributes;
		pthread_attr_init(&attributes);
		pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
		if (pthread_create(&thread, &attributes, port_window_end, NULL) != 0)
			exit((int)PORT_WINDOW_INTERRUPT_STATUS);
		pthread_attr_destroy(&attributes);
	}
#else
	fputs("port window: the window was closed; the program ends as at Ctrl+C (the interrupt signal)\n", stderr);
	fflush(stderr);
	{
		sigset_t interrupt;
		int waited;
		signal(SIGINT, SIG_DFL);
		sigemptyset(&interrupt);
		sigaddset(&interrupt, SIGINT);
		pthread_sigmask(SIG_UNBLOCK, &interrupt, NULL);
		kill(getpid(), SIGINT);
		/* the signal ends the process; should every thread hold it off,
		   the same status by hand */
		for (waited = 0; waited < 200; waited++)
		{
			struct timespec step = {0, 10000000L};
			nanosleep(&step, NULL);
		}
		_exit(128 + SIGINT);
	}
#endif
}

/* ---- opening ---- */

/* the map's lines: HALO2_PORT_WINDOW_MAP_FILE (a file), then
   HALO2_PORT_WINDOW_MAP (lines); the last keyboard line wins, and with
   none the default map stands */
static void port_window_read_map(void)
{
	static char line[4096];
	const char *path = port_window_setting("HALO2_PORT_WINDOW_MAP_FILE");
	const char *lines = port_window_setting("HALO2_PORT_WINDOW_MAP");
	struct port_window_binding scratch[PORT_WINDOW_BINDINGS];
	char name[64], note[160];
	int found = 0, count;
	if (path)
	{
		FILE *file = fopen(path, "r");
		if (!file)
		{
			snprintf(note, sizeof(note), "map: the file %.100s cannot be read; the default map stands", path);
			port_window_note(strdup(note));
		}
		else
		{
			while (fgets(line, sizeof(line), file))
			{
				count = port_window_parse_line(line, scratch, name, sizeof(name), 1);
				if (count >= 0)
				{
					memcpy(port_window.bindings, scratch, sizeof(scratch));
					port_window.binding_count = count;
					memcpy(port_window.map_name, name, sizeof(name));
					found = 1;
				}
			}
			fclose(file);
		}
	}
	if (lines)
	{
		const char *at = lines;
		while (*at)
		{
			size_t length = port_window_until(at, "\n");
			if (length >= sizeof(line))
				length = sizeof(line) - 1;
			memcpy(line, at, length);
			line[length] = 0;
			count = port_window_parse_line(line, scratch, name, sizeof(name), 1);
			if (count >= 0)
			{
				memcpy(port_window.bindings, scratch, sizeof(scratch));
				port_window.binding_count = count;
				memcpy(port_window.map_name, name, sizeof(name));
				found = 1;
			}
			at += length;
			if (*at == '\n')
				at++;
		}
	}
	if (!found)
	{
		port_window.binding_count = port_window_parse_line(port_window_default_map, port_window.bindings,
			port_window.map_name, sizeof(port_window.map_name), 1);
	}
}

/* the settings, read once */
static void port_window_ask(void)
{
	const char *value;
	if (port_window.asked)
		return;
	port_window.asked = 1;
	port_window.port = -1;
	value = port_window_setting("HALO2_PORT_WINDOW");
	port_window.wanted = value && strcmp(value, "1") == 0;
	port_window.scale = 1;
	value = port_window_setting("HALO2_PORT_WINDOW_SCALE");
	if (value)
	{
		char *end;
		long scale = strtol(value, &end, 10);
		if (*end || scale < 1 || scale > 16)
			port_window_note("HALO2_PORT_WINDOW_SCALE is not a whole number from 1 to 16; the scale is 1");
		else
			port_window.scale = (unsigned)scale;
	}
	port_window.sensitivity = 1.0;
	value = port_window_setting("HALO2_PORT_WINDOW_MOUSE");
	if (value)
	{
		char *end;
		double sensitivity = strtod(value, &end);
		if (*end || !(sensitivity >= 0.0 && sensitivity <= 100.0))
			port_window_note("HALO2_PORT_WINDOW_MOUSE is not a number from 0 to 100; the mouse's sensitivity is 1");
		else
			port_window.sensitivity = sensitivity;
	}
	value = port_window_setting("HALO2_PORT_WINDOW_CAPTURE");
	port_window.capture_on = !(value && strcmp(value, "0") == 0);
	/* a line of counts every N frames shown, for a run's log */
	value = port_window_setting("HALO2_PORT_WINDOW_COUNTS");
	port_window.counts_every = value ? strtoul(value, NULL, 10) : 0;
}

int PORT_WINDOW_CALL port_window_wanted(void)
{
	int wanted;
	pthread_mutex_lock(&port_window_lock);
	port_window_ask();
	wanted = port_window.wanted && (port_window.state == PORT_WINDOW_OFF || port_window.state == PORT_WINDOW_OPEN);
	pthread_mutex_unlock(&port_window_lock);
	return wanted;
}

/* the backend to try: the window library; on Windows without its DLL (or
   with HALO2_PORT_WINDOW_LIBRARY=system) the system's own calls */
static int port_window_open(unsigned width, unsigned height)
{
	char why[200], text[400];
	unsigned scale = port_window.scale;
	const char *library = port_window_setting("HALO2_PORT_WINDOW_LIBRARY");
	int opened = 0;
	while (scale > 1 && (width * scale > 8192 || height * scale > 8192))
		scale--;
	port_window.scale = scale;
	why[0] = 0;
	if (!(library && strcmp(library, "system") == 0))
	{
		port_window.backend = &port_window_library_backend;
		opened = port_window.backend->open(width * scale, height * scale, why, sizeof(why));
	}
#ifdef _WIN32
	if (!opened)
	{
		char first[200];
		memcpy(first, why, sizeof(first));
		port_window.backend = &port_window_system_backend;
		opened = port_window.backend->open(width * scale, height * scale, why, sizeof(why));
		if (!opened && first[0])
		{
			snprintf(text, sizeof(text), "%s; %s", first, why);
			memcpy(why, text, sizeof(why));
			why[sizeof(why) - 1] = 0;
		}
	}
#endif
	if (!opened)
	{
		snprintf(text, sizeof(text), "no window (%s); the run goes on without one", why[0] ? why : "no reason given");
		port_window_note(strdup(text));
		return 0;
	}
	port_window.frame_width = width;
	port_window.frame_height = height;
	port_window.thread = port_window_this_thread();
	port_window.backend->describe(port_window.describe, sizeof(port_window.describe));
	port_window_read_map();
	/* the keyboard and mouse as a gamepad in the lowest free port; the
	   runtime's call before each read, unless Windows's gamepad backend
	   holds it (its gamepads would then lose their read at the game's call
	   and their stop at exit; README.md, "Requests") */
	port_window.port = port_gamepad_claim();
#ifdef _WIN32
	port_window.hook = port_windows_gamepad_library() == NULL;
#else
	port_window.hook = 1;
#endif
	if (port_window.hook)
		port_gamepad_backend_calls(port_window_before_read, NULL);
	port_window.sampled = port_window_now();
	snprintf(text, sizeof(text), "%u x %u (scale %u), %s; keyboard and mouse map \"%s\" (%d bindings) %s",
		width * scale, height * scale, scale, port_window.describe, port_window.map_name, port_window.binding_count,
		port_window.port >= 0 ? "as a gamepad" : "unplugged: the four gamepad ports are taken");
	if (port_window.port >= 0)
		snprintf(text + strlen(text), sizeof(text) - strlen(text), " in port %d", port_window.port);
	port_window_note(strdup(text));
	return 1;
}

/* ---- the frame ---- */

/* the line of counts (HALO2_PORT_WINDOW_COUNTS=N, every N frames shown;
   lock held): the totals, then the window's own time since the last line,
   as milliseconds a frame for the showing and the events and microseconds
   a read for the call before reads, and the longest frame of the run */
static void port_window_counts(void)
{
	unsigned long frames = port_window.frames - port_window.counted_frames;
	unsigned long reads = port_window.reads - port_window.counted_reads;
	fprintf(stderr, "port window: %lu frames shown, %lu events, %lu reads of port %d; the window's own time: "
		"showing %.3f ms a frame, events %.3f ms a frame, before reads %.1f us a read (%lu reads), "
		"longest frame %.3f ms; %.3f s in all\n",
		port_window.frames, port_window.events, port_window.reads, port_window.port,
		frames ? (port_window.show_time - port_window.counted_show) * 1e3 / frames : 0.0,
		frames ? (port_window.events_time - port_window.counted_events) * 1e3 / frames : 0.0,
		reads ? (port_window.read_time - port_window.counted_read) * 1e6 / reads : 0.0, reads,
		port_window.worst_frame * 1e3,
		port_window.open_time + port_window.show_time + port_window.events_time + port_window.read_time);
	port_window.counted_frames = port_window.frames;
	port_window.counted_reads = port_window.reads;
	port_window.counted_show = port_window.show_time;
	port_window.counted_events = port_window.events_time;
	port_window.counted_read = port_window.read_time;
}

int PORT_WINDOW_CALL port_window_present(const void *pixels, unsigned width, unsigned height, unsigned pitch,
	unsigned format)
{
	int shown, state;
	double before_show, after_show, after_events;
	if (!port_window_wanted())
		return 0;
	if (format != PORT_WINDOW_FORMAT_LINEAR_A && format != PORT_WINDOW_FORMAT_LINEAR_B)
	{
		port_window_note("a frame of a format the window does not show (only the device's linear 32-bit colour "
			"formats) was left out");
		return 0;
	}
	if (!pixels || !width || !height || width > 8192 || height > 8192 || pitch < width * 4)
		return 0;
	pthread_mutex_lock(&port_window_lock);
	state = port_window.state;
	pthread_mutex_unlock(&port_window_lock);
	if (state == PORT_WINDOW_OFF)
	{
		double began = port_window_now();
		int opened = port_window_open(width, height);
		pthread_mutex_lock(&port_window_lock);
		port_window.state = opened ? PORT_WINDOW_OPEN : PORT_WINDOW_FAILED;
		pthread_mutex_unlock(&port_window_lock);
		if (!opened)
			return 0;
		if (port_window.backend->query_focus())
			port_window_on_focus(1);
		port_window.open_time = port_window_now() - began;
	}
	else if (state != PORT_WINDOW_OPEN)
		return 0;
	if (width != port_window.frame_width || height != port_window.frame_height)
	{
		unsigned scale = port_window.scale;
		while (scale > 1 && (width * scale > 8192 || height * scale > 8192))
			scale--;
		port_window.backend->resize(width * scale, height * scale);
		pthread_mutex_lock(&port_window_lock);
		port_window.scale = scale;
		port_window.frame_width = width;
		port_window.frame_height = height;
		pthread_mutex_unlock(&port_window_lock);
	}
	before_show = port_window_now();
	shown = port_window.backend->show((const unsigned char *)pixels, width, height, pitch, port_window.scale);
	after_show = port_window_now();
	port_window_events(0);
	after_events = port_window_now();
	pthread_mutex_lock(&port_window_lock);
	if (shown)
		port_window.frames++;
	port_window.show_time += after_show - before_show;
	port_window.events_time += after_events - after_show;
	if (after_events - before_show > port_window.worst_frame)
		port_window.worst_frame = after_events - before_show;
	if (shown && port_window.counts_every && port_window.frames % port_window.counts_every == 0)
		port_window_counts();
	pthread_mutex_unlock(&port_window_lock);
	return shown;
}

void PORT_WINDOW_CALL port_window_read_status(struct port_window_status *status)
{
	memset(status, 0, sizeof(*status));
	pthread_mutex_lock(&port_window_lock);
	port_window_ask();
	status->state = port_window.state;
	status->scale = port_window.scale;
	status->width = port_window.frame_width * port_window.scale;
	status->height = port_window.frame_height * port_window.scale;
	status->port = port_window.port;
	status->focused = port_window.focused;
	status->capture_wanted = port_window.capture_wanted;
	status->captured = port_window.captured;
	status->before_read = port_window.hook;
	status->frames = port_window.frames;
	status->events = port_window.events;
	status->reads = port_window.reads;
	status->open_microseconds = (unsigned long)(port_window.open_time * 1e6);
	status->show_microseconds = (unsigned long)(port_window.show_time * 1e6);
	status->events_microseconds = (unsigned long)(port_window.events_time * 1e6);
	status->read_microseconds = (unsigned long)(port_window.read_time * 1e6);
	status->worst_frame_microseconds = (unsigned long)(port_window.worst_frame * 1e6);
	memcpy(status->backend, port_window.describe, sizeof(status->backend));
	status->backend[sizeof(status->backend) - 1] = 0;
	pthread_mutex_unlock(&port_window_lock);
	if (status->state == PORT_WINDOW_OPEN || status->state == PORT_WINDOW_CLOSED)
		status->window_id = port_window.backend->window_id();
}
