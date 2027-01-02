/* port/runtime/gamepad_windows_maps.c reads gamepads through the Windows
   joystick calls. A map translates their numbered buttons and axes into
   the state that gamepad_windows.c reads from the gamepad library.

   Start at port_joypad_open. It gets the model's map from port_joy_map,
   matches the controls to the pad and calls port_joypad_read for the
   first sample. port_joypad_read also translates each later sample.
   gamepad_windows.c assigns the ports. On Linux gamepad_evdev.c reads
   pads through the kernel's event devices.

   The calls. winmm.dll handles up to 16 joysticks and gamepads.
   joyGetDevCapsA gives the maker, model and axis ranges. joyGetPosEx
   gives six axes, 32 buttons and the direction pad's angle.
   The runtime looks up these calls by name on first use. They have
   no control over the motors, so pads read this way do not rumble.

   Maps. Each kind of pad numbers its controls differently. A map gives
   their names in SDL's controller mapping format (gamepad_maps.h).
   Here is a Windows example.

     GUID,name,a:b1,b:b2,leftx:a0,lefty:a1,lefttrigger:a3,dpup:h0.1,...,platform:Windows,

   - button n is bit n of the calls' buttons;
   - axis n is the n-th the pad has, in the order X, Y, Z, the turns about X
     and about Y, the turn about Z. The calls name the last three otherwise,
     U, V and R, and their documents do not say outright which is which. A
     PlayStation pad shows it as it is plugged in (port_joy_look_at_rest);
   - +aN and -aN are the halves of an axis, aN~ the axis turned round;
   - before the colon a sign takes one side of a stick: +rightx:b9 is a
     button that pushes the right stick to the right;
   - the only hat is the direction pad: 1 up, 2 right, 4 down, 8 left.

   The GUID, the 32-digit hexadecimal identifier at the start of the line,
   must match the pad's vendor and product. Skip lines for
   another system, lines with a nonzero GUID byte 14 (counting from 0)
   and lines whose hint condition fails.

   Search HALO2_PORT_GAMEPAD_MAP, HALO2_PORT_GAMEPAD_MAP_FILE,
   SDL_GAMECONTROLLERCONFIG and SDL_GAMECONTROLLERCONFIG_FILE in order.
   Use the last matching line in the first source that has one.
   For pads with their own report reader (gamepad_reports.c), only
   the first two settings can supply a map.

   A pad with no line can have a map of the port's own (port_joy_own_map):
   some by their model (gamepad_windows_known.h), others by their form. With
   thirteen or fourteen buttons, a direction pad and two sticks it is most
   likely made like a PlayStation pad, as on Linux (gamepad_evdev_maps.c).
   Any other is left alone, since a guess would put the buttons in the wrong
   places. */

#ifdef _WIN32

#include "host_windows.h"

#include "runtime.h"
#include "gamepad_maps.h"
#include "gamepad_windows.h"
#include "gamepad_windows_known.h"
#include "host_settings.h"

/* ---- the joystick calls, as they are documented ----

   port_joy_caps is the system's JOYCAPSA and port_joy_state its JOYINFOEX. */

struct port_joy_caps
{
	unsigned short maker, model;
	char name[32];
	unsigned int x_least, x_most, y_least, y_most, z_least, z_most;
	unsigned int buttons, period_least, period_most;
	unsigned int r_least, r_most, u_least, u_most, v_least, v_most;
	unsigned int has, axes_most, axes, buttons_most;
	char registry[32], driver[260];
};
typedef char port_joy_caps_check[sizeof(struct port_joy_caps) == 404 ? 1 : -1];
#define PORT_JOY_SONY 0x054c
#define PORT_JOY_HAS_Z 1
#define PORT_JOY_HAS_R 2
#define PORT_JOY_HAS_U 4
#define PORT_JOY_HAS_V 8
#define PORT_JOY_HAS_DIRECTION 16

/* Windows orders the six readings differently from an SDL map. */
enum { PORT_JOY_STATE_X, PORT_JOY_STATE_Y, PORT_JOY_STATE_Z, PORT_JOY_STATE_R, PORT_JOY_STATE_U, PORT_JOY_STATE_V };

struct port_joy_state
{
	unsigned long size, asked;
	unsigned long axis[PORT_JOYPAD_AXES]; /* X, Y, Z, R, U, V */
	unsigned long buttons, button_number;
	unsigned long direction; /* in hundredths of a degree from up, to the right */
	unsigned long rest[2];
};
typedef char port_joy_state_check[sizeof(struct port_joy_state) == 52 ? 1 : -1];
#define PORT_JOY_ALL 0xff
#define PORT_JOY_NO_DIRECTION 0xffff

typedef unsigned int (__stdcall *port_joy_caps_call)(uintptr_t id, struct port_joy_caps *caps, unsigned int size);
typedef unsigned int (__stdcall *port_joy_state_call)(unsigned int id, struct port_joy_state *state);
typedef unsigned int (__stdcall *port_joy_anew_call)(unsigned long flags);

static port_joy_caps_call port_joy_caps_of;
static port_joy_state_call port_joy_state_of;
static port_joy_anew_call port_joy_anew;

/* Looks up the Windows joystick calls once and reports whether the calls
   for the pad's capabilities and state are available. */
static int port_joy_calls(void *library)
{
	static int looked;
	if (!looked)
	{
		looked = 1;
		if (!library || !port_host_dlsym(library, "joyGetPosEx"))
			library = port_host_dlopen("winmm.dll", RTLD_NOW);
		if (library)
		{
			*(void **)&port_joy_caps_of = port_host_dlsym(library, "joyGetDevCapsA");
			*(void **)&port_joy_state_of = port_host_dlsym(library, "joyGetPosEx");
			*(void **)&port_joy_anew = port_host_dlsym(library, "joyConfigChanged");
		}
	}
	return port_joy_caps_of && port_joy_state_of;
}

/* ---- the elements ---- */

enum { PORT_JOY_LEFT_TRIGGER, PORT_JOY_RIGHT_TRIGGER, PORT_JOY_LEFT_X, PORT_JOY_LEFT_Y, PORT_JOY_RIGHT_X, PORT_JOY_RIGHT_Y };

/* by the map's names: a button's bit, or with none a trigger or a stick's
   axis. The console's pad has nothing for the others (guide, misc1, the
   paddles, the touchpad) */
static const struct
{
	const char *name;
	unsigned short bit;
	unsigned char axis;
} port_joy_elements[] = {
	{"a", PORT_WINPAD_A, 0},
	{"b", PORT_WINPAD_B, 0},
	{"x", PORT_WINPAD_X, 0},
	{"y", PORT_WINPAD_Y, 0},
	{"back", PORT_WINPAD_BACK, 0},
	{"start", PORT_WINPAD_START, 0},
	{"leftstick", PORT_WINPAD_LEFT_THUMB, 0},
	{"rightstick", PORT_WINPAD_RIGHT_THUMB, 0},
	{"leftshoulder", PORT_WINPAD_LEFT_BUMPER, 0},
	{"rightshoulder", PORT_WINPAD_RIGHT_BUMPER, 0},
	{"dpup", PORT_WINPAD_UP, 0},
	{"dpdown", PORT_WINPAD_DOWN, 0},
	{"dpleft", PORT_WINPAD_LEFT, 0},
	{"dpright", PORT_WINPAD_RIGHT, 0},
	{"lefttrigger", 0, PORT_JOY_LEFT_TRIGGER},
	{"righttrigger", 0, PORT_JOY_RIGHT_TRIGGER},
	{"leftx", 0, PORT_JOY_LEFT_X},
	{"lefty", 0, PORT_JOY_LEFT_Y},
	{"rightx", 0, PORT_JOY_RIGHT_X},
	{"righty", 0, PORT_JOY_RIGHT_Y},
};
#define PORT_JOY_ELEMENTS ((int)(sizeof(port_joy_elements) / sizeof(port_joy_elements[0])))

/* ---- the maps ---- */

/* Combine the maker and product numbers in the order used by the device list. */
static unsigned long port_joy_combine_ids(unsigned short maker, unsigned short product)
{
	return (unsigned long)maker << 16 | product;
}

/* the fields of a player's line for the model; NULL when the line is for
   another pad, another system or another way to read pads */
static const char *port_joy_line(const char *line, const char *end, unsigned long model)
{
	unsigned char guid[PORT_GUID_BYTES];
	if (port_map_line(&line, end, "Windows", guid) != PORT_MAP_GOOD ||
		port_joy_combine_ids(port_guid_read(guid, PORT_GUID_VENDOR), port_guid_read(guid, PORT_GUID_PRODUCT)) != model)
		return NULL;
	return line + PORT_GUID_FIELD_LENGTH;
}

/* Returns the fields after the GUID in the last applicable Windows map line for the model,
   or NULL. On a match, sets *length to the number of bytes in those fields. */
static const char *port_joy_text_map(const char *text, unsigned long model, size_t *length)
{
	const char *found = NULL;
	while (text && *text)
	{
		const char *end = text + strcspn(text, "\r\n"), *fields = port_joy_line(text, end, model);
		if (fields)
		{
			found = fields;
			*length = (size_t)(end - fields);
		}
		text = *end ? end + 1 : end;
	}
	return found;
}

/* Reads the file that a setting names and returns its text, or "" if there is
   none. Each call reads the file again and nothing frees the text, so the
   caller keeps it. */
static const char *port_joy_file_text(const char *name)
{
	const char *path = port_setting(name);
	FILE *file = path ? fopen(path, "rb") : NULL;
	const char *text = file ? port_map_file_text(file) : NULL;
	if (path && !file)
		fprintf(stderr, "port runtime: gamepads: %s names a file that does not open\n", name);
	return text ? text : "";
}

/* Return 1 if the launcher's lists exclude this model. The first list
   excludes every model it names. A nonempty second list also excludes
   every model it omits. */
static int port_joy_kept_elsewhere(unsigned long model)
{
	unsigned int ids[PORT_MAP_IDS_MAX];
	int count = port_map_ids("SDL_GAMECONTROLLER_IGNORE_DEVICES", ids);
	while (count > 0)
		if (ids[--count] == model)
			return 1;
	count = port_map_ids("SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT", ids);
	if (count < 0)
		return 0;
	while (count > 0)
		if (ids[--count] == model)
			return 0;
	return 1;
}

static const char *port_joy_own_map(unsigned long model);
/* Keep the two guessed maps in separate arrays. port_joypad_guessed
   identifies them by address, even when a known model has the same map. */
static const char port_joy_form_of_4[] = PORT_JOY_PLAYSTATION_4, port_joy_form_of_3[] = PORT_JOY_PLAYSTATION_3;

/* Cache the port's map file and SDL's. port_joy_find reads SDL's on demand. */
static const char *port_joy_player_file, *port_joy_sdl_file;

/* Read the port's file once and check both of the port's map settings. */
static void port_joy_load_player_maps(void)
{
	const char *lines = port_setting("HALO2_PORT_GAMEPAD_MAP");
	if (port_joy_player_file)
		return;
	port_joy_player_file = port_joy_file_text("HALO2_PORT_GAMEPAD_MAP_FILE");
	if (lines)
		port_map_tell("HALO2_PORT_GAMEPAD_MAP", lines, strlen(lines), "Windows");
	if (*port_joy_player_file)
		port_map_tell("HALO2_PORT_GAMEPAD_MAP_FILE", port_joy_player_file, strlen(port_joy_player_file), "Windows");
}

/* Return the model's map fields from the first source that supplies them,
   or NULL if none does. Set *SKIP_REPORTS to 1 if the port's own settings
   supply the map and to 0 otherwise. A launcher can set SDL's two
   settings even for pads that need no map. */
static const char *port_joy_find(unsigned long model, size_t *length, int *skip_reports)
{
	const char *fields = port_joy_text_map(port_setting("HALO2_PORT_GAMEPAD_MAP"), model, length);
	if (!fields)
		fields = port_joy_text_map(port_joy_player_file, model, length);
	*skip_reports = fields != NULL;
	/* A pad with its own reader needs only the player's choice. Probing
	   its shape here would load the system joystick calls too soon. */
	if (*skip_reports || port_host_report_pad(model))
		return fields;
	fields = port_joy_text_map(port_setting("SDL_GAMECONTROLLERCONFIG"), model, length);
	if (!fields)
	{
		if (!port_joy_sdl_file)
			port_joy_sdl_file = port_joy_file_text("SDL_GAMECONTROLLERCONFIG_FILE");
		fields = port_joy_text_map(port_joy_sdl_file, model, length);
	}
	if (!fields && (fields = port_joy_own_map(model)) != NULL)
		*length = strlen(fields);
	return fields;
}

/* Return the model's map fields or NULL if there is no map for the game.
   Set *SKIP_REPORTS to 1 if the report reader must skip this model. Either the
   port's own settings supply a map or a launcher's list keeps the pad
   from the game. Otherwise set *SKIP_REPORTS to 0. */
static const char *port_joy_map(unsigned long model, size_t *length, int *skip_reports)
{
	/* what was found for the last few models, since the search asks for the
	   same ones every second */
	enum { KEPT = 8 };
	static struct { unsigned long model; const char *fields; size_t length; int skip_reports; } kept[KEPT];
	static int count, next;
	static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
	const char *fields = NULL;
	int k, known = 1;
	pthread_mutex_lock(&lock);
	for (k = 0; k < count && kept[k].model != model; k++)
		;
	if (k < count)
	{
		fields = kept[k].fields;
		*length = kept[k].length;
		*skip_reports = kept[k].skip_reports;
	}
	else
	{
		*length = 0;
		*skip_reports = 1;
		port_joy_load_player_maps();
		if (!port_joy_kept_elsewhere(model))
		{
			fields = port_joy_find(model, length, skip_reports);
			/* Leave an unrecognized model out of the cache. A later search
			   may identify its layout once the player lets go. */
			known = fields != NULL || port_host_report_pad(model);
		}
		if (known)
		{
			k = count < KEPT ? count++ : next++ % KEPT;
			kept[k].model = model;
			kept[k].fields = fields;
			kept[k].length = *length;
			kept[k].skip_reports = *skip_reports;
		}
	}
	pthread_mutex_unlock(&lock);
	return fields;
}

int port_joypad_mapped(unsigned long model)
{
	size_t length;
	int skip_reports;
	return port_joy_map(model, &length, &skip_reports) != NULL;
}

int port_joypad_needs_map(unsigned long model)
{
	size_t length;
	int skip_reports;
	return !port_joy_map(model, &length, &skip_reports) && !skip_reports && !port_host_report_pad(model);
}

int port_joypad_skip_reports(unsigned long model)
{
	size_t length;
	int skip_reports;
	port_joy_map(model, &length, &skip_reports);
	return skip_reports;
}

int port_joypad_guessed(unsigned long model)
{
	size_t length;
	int skip_reports;
	const char *fields = port_joy_map(model, &length, &skip_reports);
	return fields == port_joy_form_of_4 || fields == port_joy_form_of_3;
}

/* Reads a number of one or two digits at TEXT into *NUMBER. Returns the place
   after its last digit, or NULL if there is no digit. */
static const char *port_joy_number(const char *text, const char *end, unsigned char *number)
{
	int value = 0, digits = 0;
	while (text < end && *text >= '0' && *text <= '9' && digits < 2)
	{
		value = value * 10 + (*text++ - '0');
		digits++;
	}
	*number = (unsigned char)value;
	return digits ? text : NULL;
}

/* Adds a map field to the pad's bindings if there is room and it recognizes
   the game control and the joystick button, axis or hat direction named.
   KEY can start with the sign of a stick's side. */
static void port_joy_bind(struct port_joypad *pad, const char *key, size_t key_length,
	const char *value, const char *end)
{
	struct port_joypad_bind bind = {0, 0, 0, 0, 0, 0};
	int target;
	if (key_length && (*key == '+' || *key == '-'))
	{
		bind.side = *key++ == '+' ? 1 : -1;
		key_length--;
	}
	for (target = 0; target < PORT_JOY_ELEMENTS && !port_same_word(key, key_length, port_joy_elements[target].name); target++)
		;
	if (target == PORT_JOY_ELEMENTS || pad->binds == PORT_JOYPAD_BINDS || value == end)
		return;
	bind.target = (unsigned char)target;
	if (*value == '+' || *value == '-')
		bind.half = *value++ == '+' ? 1 : -1;
	if (value == end)
		return;
	bind.from = *value++;
	value = port_joy_number(value, end, &bind.number);
	if (!value)
		return;
	if (bind.from == 'a')
	{
		bind.turned = value < end && *value == '~';
		if (bind.number >= pad->axes)
			return;
	}
	else if (bind.from == 'h')
	{
		if (bind.number != 0 || value == end || *value != '.' || !port_joy_number(value + 1, end, &bind.number))
			return;
	}
	else if (bind.from != 'b' || bind.number >= 32)
		return;
	pad->bind[pad->binds++] = bind;
}

/* ---- a pad ---- */

void port_joypads_changed(void *library)
{
	if (port_joy_calls(library) && port_joy_anew)
		port_joy_anew(0);
}

/* the axes a pad has, in the map's order (their places in the state: X, Y, Z,
   R, U, V) */
static void port_joy_axes(struct port_joypad *pad, const struct port_joy_caps *caps)
{
	const struct { int there; unsigned char place; unsigned int least, most; } axes[PORT_JOYPAD_AXES] = {
		{1, PORT_JOY_STATE_X, caps->x_least, caps->x_most},
		{1, PORT_JOY_STATE_Y, caps->y_least, caps->y_most},
		{(caps->has & PORT_JOY_HAS_Z) != 0, PORT_JOY_STATE_Z, caps->z_least, caps->z_most},
		{(caps->has & PORT_JOY_HAS_U) != 0, PORT_JOY_STATE_U, caps->u_least, caps->u_most},
		{(caps->has & PORT_JOY_HAS_V) != 0, PORT_JOY_STATE_V, caps->v_least, caps->v_most},
		{(caps->has & PORT_JOY_HAS_R) != 0, PORT_JOY_STATE_R, caps->r_least, caps->r_most}};
	int i;
	for (i = 0; i < PORT_JOYPAD_AXES; i++)
	{
		if (!axes[i].there || axes[i].most <= axes[i].least)
			continue;
		pad->axis[pad->axes] = axes[i].place;
		pad->least[pad->axes] = axes[i].least;
		pad->most[pad->axes++] = axes[i].most;
	}
}

/* a pad's state now: 0, or another number when the read fails */
static unsigned int port_joy_look(unsigned id, struct port_joy_state *now)
{
	memset(now, 0, sizeof(*now));
	now->size = sizeof(*now);
	now->asked = PORT_JOY_ALL;
	now->direction = PORT_JOY_NO_DIRECTION;
	return port_joy_state_of(id, now);
}

/* whether a pad has the buttons and the direction pad of a PlayStation pad */
static int port_joy_playstation_form(const struct port_joy_caps *caps)
{
	return (caps->buttons == 13 || caps->buttons == 14) && (caps->has & PORT_JOY_HAS_DIRECTION);
}

enum port_joy_rest { PORT_JOY_LOW, PORT_JOY_CENTERED, PORT_JOY_OTHER };

/* Classify a map axis at rest. A trigger rests below half the first
   quarter and a stick strictly inside the middle two quarters. */
static enum port_joy_rest port_joy_axis_rest(const struct port_joypad *pad, const struct port_joy_state *now, int i)
{
	const unsigned long quarter = (pad->most[i] - pad->least[i]) / 4;
	const unsigned long raw = now->axis[pad->axis[i]] - pad->least[i];
	if (raw < quarter / 2)
		return PORT_JOY_LOW;
	if (raw > quarter && raw < 3 * quarter)
		return PORT_JOY_CENTERED;
	return PORT_JOY_OTHER;
}

/* whether the four axes X, Y, Z and R all read near the middle,
   as two sticks would at rest */
static int port_joy_two_sticks(const struct port_joypad *pad)
{
	struct port_joy_state now;
	int i;
	if (pad->axes != 4 || pad->axis[2] != PORT_JOY_STATE_Z || pad->axis[3] != PORT_JOY_STATE_R ||
		port_joy_look(pad->id, &now) != 0)
		return 0;
	for (i = 0; i < 4; i++)
		if (port_joy_axis_rest(pad, &now, i) != PORT_JOY_CENTERED)
			return 0;
	return 1;
}

/* Puts the two triggers before the right stick's vertical axis for maps
   that use this order. The pad must have all six axes.
   At rest the triggers are near their low ends and the stick near the middle.
   Returns 1 on success or 0 with the order unchanged if it cannot tell them apart. */
static int port_joy_look_at_rest(struct port_joypad *pad)
{
	struct { unsigned char axis; unsigned long least, most; } ordered[3], swap;
	struct port_joy_state now;
	int i, triggers = 0, centered = 0;
	/* A map that gives these axes other jobs uses the numbered order. */
	for (i = 0; i < pad->binds; i++)
	{
		const struct port_joypad_bind *bind = &pad->bind[i];
		const int axis = port_joy_elements[bind->target].axis;
		if (bind->from == 'a' && bind->number >= 3 && (port_joy_elements[bind->target].bit ||
			(bind->number == 5 ? axis != PORT_JOY_RIGHT_Y :
				axis != PORT_JOY_LEFT_TRIGGER && axis != PORT_JOY_RIGHT_TRIGGER)))
			return 0;
	}
	if (port_joy_look(pad->id, &now) != 0)
		return 0;
	for (i = 3; i < PORT_JOYPAD_AXES; i++)
	{
		const enum port_joy_rest rest = port_joy_axis_rest(pad, &now, i);
		int slot;
		if (rest == PORT_JOY_LOW && triggers < 2)
			slot = triggers++;
		else if (rest == PORT_JOY_CENTERED && !centered)
		{
			centered = 1;
			slot = 2;
		}
		else
			return 0;
		ordered[slot].axis = pad->axis[i];
		ordered[slot].least = pad->least[i];
		ordered[slot].most = pad->most[i];
	}
	/* The lower Windows index goes to a3. The map chooses which trigger it operates. */
	if (ordered[0].axis > ordered[1].axis)
	{
		swap = ordered[0];
		ordered[0] = ordered[1];
		ordered[1] = swap;
	}
	for (i = 0; i < 3; i++)
	{
		pad->axis[3 + i] = ordered[i].axis;
		pad->least[3 + i] = ordered[i].least;
		pad->most[3 + i] = ordered[i].most;
	}
	return 1;
}

/* Return 1 if Windows supplied the joystick's capabilities. */
static int port_joy_read_caps(unsigned id, struct port_joy_caps *caps)
{
	memset(caps, 0, sizeof(*caps));
	return port_joy_caps_of(id, caps, sizeof(*caps)) == 0;
}

/* Set the pad's identity and clear its axes and bindings before applying a map. */
static void port_joy_init_pad(struct port_joypad *pad, unsigned id, unsigned long model)
{
	memset(pad, 0, sizeof(*pad));
	pad->id = id;
	pad->model = model;
}

/* the port's own map for a model that no line is for, or NULL: by the model,
   or by the form of a connected pad. For four axes, all four must rest in
   the middle. For six axes, only the last three must look at rest (a wheel
   may have as many buttons and axes, and rests otherwise) */
static const char *port_joy_own_map(unsigned long model)
{
	const unsigned long *known;
	unsigned id;
	size_t i;
	for (i = 0; i < sizeof(port_joy_known) / sizeof(port_joy_known[0]); i++)
		for (known = port_joy_known[i].models; *known; known++)
			if (*known == model)
				return port_joy_known[i].fields;
	for (id = 0; port_joy_calls(NULL) && id < PORT_JOYPAD_IDS; id++)
	{
		struct port_joy_caps caps;
		struct port_joypad pad;
		if (!port_joy_read_caps(id, &caps) || port_joy_combine_ids(caps.maker, caps.model) != model ||
			!port_joy_playstation_form(&caps))
			continue;
		port_joy_init_pad(&pad, id, model);
		port_joy_axes(&pad, &caps);
		if (pad.axes == PORT_JOYPAD_AXES && port_joy_look_at_rest(&pad))
			return port_joy_form_of_4;
		if (port_joy_two_sticks(&pad))
			return port_joy_form_of_3;
	}
	return NULL;
}

int port_joypad_open(void *library, unsigned id, const unsigned long *models, int count, struct port_joypad *pad,
	struct port_winpad_state *state)
{
	struct port_joy_caps caps;
	const char *fields, *end;
	size_t length;
	int i, skip_reports;
	if (!port_joy_calls(library) || !port_joy_read_caps(id, &caps))
		return 0;
	port_joy_init_pad(pad, id, port_joy_combine_ids(caps.maker, caps.model));
	for (i = 0; i < count && models[i] != pad->model; i++)
		;
	if (i == count || (fields = port_joy_map(pad->model, &length, &skip_reports)) == NULL)
		return 0;
	port_joy_axes(pad, &caps);
	for (end = fields + length; fields < end; fields++)
	{
		const char *key, *value;
		size_t key_length, value_length;
		fields = port_map_field(fields, end, &key, &key_length, &value, &value_length);
		port_joy_bind(pad, key, key_length, value, value + value_length);
	}
	if (pad->axes == PORT_JOYPAD_AXES && (caps.maker == PORT_JOY_SONY || port_joy_playstation_form(&caps)))
		port_joy_look_at_rest(pad);
	return port_joypad_read(pad, state) == 0;
}

/* the direction pad's angle as a hat's bits */
static unsigned port_joy_hat(unsigned long angle)
{
	unsigned bits = 0;
	if (angle >= 36000)
		return 0; /* PORT_JOY_NO_DIRECTION among them */
	if (angle <= 4500 || angle >= 31500)
		bits |= 1;
	if (angle >= 4500 && angle <= 13500)
		bits |= 2;
	if (angle >= 13500 && angle <= 22500)
		bits |= 4;
	if (angle >= 22500 && angle <= 31500)
		bits |= 8;
	return bits;
}

/* Converts the axis reading to the range the binding uses.
   Returns 1 and sets *VALUE to a number from -32768 to 32767 for a
   full axis or from 0 to 32767 for half an axis.
   Returns 0 if the reading falls on the other half. In that case
   the caller must ignore *VALUE. */
static int port_joy_axis(const struct port_joypad *pad, const struct port_joypad_bind *bind,
	const struct port_joy_state *now, long *value)
{
	const unsigned long least = pad->least[bind->number], most = pad->most[bind->number];
	unsigned long raw = now->axis[pad->axis[bind->number]];
	raw = raw < least ? least : raw > most ? most : raw;
	*value = (long)((unsigned long long)(raw - least) * 65535 / (most - least)) - 32768;
	if (!bind->half)
	{
		if (bind->turned)
			*value = ~*value;
		return 1;
	}
	if (bind->half < 0)
		*value = ~*value;
	if (*value < 0)
		return 0;
	if (bind->turned)
		*value = 32767 - *value;
	return 1;
}

/* Convert a button, half axis or full axis to the library's trigger byte. */
static inline unsigned char port_joy_trigger(const struct port_joypad_bind *bind, long value, int down)
{
	if (bind->from != 'a')
		return down ? 255 : 0;
	if (bind->half)
		return (unsigned char)(value * 255 / 32767);
	return (unsigned char)((value + 32768) * 255 / 65535);
}

/* Pushes a stick's axis as one binding says, unless another has pushed it
   as far or further. A direction pad can move a stick beside the stick's own axes.
   VALUE is an axis's reading, DOWN says whether a button or a direction is
   pressed, which is a full push. A whole axis that moves one side alone
   rests at its low end, as a trigger does. */
static void port_joy_push(short *stick, const struct port_joypad_bind *bind, long value, int down)
{
	const int is_vertical = port_joy_elements[bind->target].axis == PORT_JOY_LEFT_Y ||
		port_joy_elements[bind->target].axis == PORT_JOY_RIGHT_Y;
	if (bind->from != 'a')
		value = down ? 32767 : 0;
	else if (bind->side && !bind->half)
		value = (value + 32768) / 2;
	if (!value)
		return;
	if (bind->side < 0)
		value = ~value;
	/* (the map's sticks have down positive, the library's up) */
	if (is_vertical)
		value = ~value;
	if (abs((int)value) > abs(*stick))
		*stick = (short)value;
}

int port_joypad_read(const struct port_joypad *pad, struct port_winpad_state *state)
{
	struct port_joy_state now;
	short *const sticks[] = {&state->left_x, &state->left_y, &state->right_x, &state->right_y};
	int i;
	memset(state, 0, sizeof(*state));
	if (port_joy_look(pad->id, &now) != 0)
		return -1;
	for (i = 0; i < pad->binds; i++)
	{
		const struct port_joypad_bind *bind = &pad->bind[i];
		const unsigned short bit = port_joy_elements[bind->target].bit;
		const int axis = port_joy_elements[bind->target].axis;
		long value = 0; /* -32768 to 32767, or 0 to 32767 for half an axis */
		int down;
		if (bind->from == 'a')
		{
			if (!port_joy_axis(pad, bind, &now, &value))
				continue;
			down = value > (bind->half ? 32767 / 2 : 0);
		}
		else
			down = bind->from == 'b' ? now.buttons >> bind->number & 1 : (port_joy_hat(now.direction) & bind->number) != 0;
		if (bit)
			state->buttons = (unsigned short)(state->buttons | (down ? bit : 0));
		else if (axis <= PORT_JOY_RIGHT_TRIGGER)
		{
			const unsigned char pull = port_joy_trigger(bind, value, down);
			unsigned char *trigger = axis == PORT_JOY_LEFT_TRIGGER ? &state->left_trigger : &state->right_trigger;
			/* two of the pad's parts can pull one trigger: the one that pulls it further counts */
			if (pull > *trigger)
				*trigger = pull;
		}
		else
			port_joy_push(sticks[axis - PORT_JOY_LEFT_X], bind, value, down);
	}
	return 0;
}

#endif
