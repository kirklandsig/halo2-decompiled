/* port/runtime/gamepad_evdev_maps.c: identifies Linux gamepads and chooses
   how to read their buttons and axes. Each SDL controller mapping is one
   line that assigns the device's controls to positions on a gamepad.

   Start with port_evdev_choose_map for the order of preference. It chooses
   a line from the player, a launcher, the window library or the port, or
   returns NULL to use the kernel's names. gamepad_evdev_binds.c reads the
   chosen line.

   port_evdev_describe reads a device's identity and controls.
   port_evdev_load_maps loads the player's and launcher's mappings and
   the lists of devices to include or ignore. */

#define _GNU_SOURCE
#include <dlfcn.h>
#include <link.h>
#include <pthread.h>
#include <sys/ioctl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gamepad_evdev.h"
#include "gamepad_maps.h"
#include "host_settings.h"

/* lines (their GUIDs, parsed), in the order read */
struct port_evdev_map
{
	unsigned char guid[PORT_GUID_BYTES];
	unsigned short check; /* its crc field: for pads with this check of their name alone; 0: none */
	int own; /* the player's, by a setting of the port's; else a launcher's or the window library's */
	char *line;
};

struct port_evdev_maps
{
	struct port_evdev_map *map;
	int count, capacity;
};

static struct port_evdev_maps port_evdev_given; /* the player's, and a launcher's */
static struct port_evdev_maps port_evdev_known_pads; /* the window library's own list */

/* SDL_GAMECONTROLLER_IGNORE_DEVICES and _EXCEPT: vendor << 16 | product */
#define PORT_EVDEV_IGNORE_MAX PORT_MAP_IDS_MAX
static unsigned int port_evdev_ignored[PORT_EVDEV_IGNORE_MAX];
static int port_evdev_ignored_count;
static unsigned int port_evdev_excepted[PORT_EVDEV_IGNORE_MAX];
static int port_evdev_excepted_count = -1; /* -1: the variable is unset or empty */

/* the CRC-16 the library checks a device's name with (the reflected
   polynomial 0xa001 from 0, as in CRC-16/ARC) */
static unsigned short port_crc16(const char *text)
{
	unsigned short crc = 0;
	for (; *text; text++)
	{
		int bit;
		crc ^= (unsigned char)*text;
		for (bit = 0; bit < 8; bit++)
			crc = (unsigned short)(crc & 1 ? (crc >> 1) ^ 0xa001 : crc >> 1);
	}
	return crc;
}

/* the crc field of a line that is kept, 0 without one */
static unsigned short port_evdev_line_check(const char *line)
{
	static const char field[] = ",crc:";
	const char *check = strstr(line, field);
	return check ? (unsigned short)strtoul(check + sizeof(field) - 1, NULL, 16) : 0;
}

/* keeps one line if it is for this host: a GUID of 32 hex digits and a
   comma, with no platform other than Linux and every condition holding */
static void port_evdev_maps_add_line(struct port_evdev_maps *maps, const char *line, const char *end, int own)
{
	unsigned char guid[PORT_GUID_BYTES];
	if (port_map_line(&line, end, "Linux", guid) != PORT_MAP_GOOD)
		return;
	if (maps->count == maps->capacity)
	{
		int capacity = maps->capacity ? maps->capacity * 2 : 16;
		struct port_evdev_map *grown = realloc(maps->map, (size_t)capacity * sizeof(*grown));
		if (!grown)
			return;
		maps->map = grown;
		maps->capacity = capacity;
	}
	maps->map[maps->count].line = strndup(line, (size_t)(end - line));
	if (!maps->map[maps->count].line)
		return;
	memcpy(maps->map[maps->count].guid, guid, sizeof(guid));
	maps->map[maps->count].check = port_evdev_line_check(maps->map[maps->count].line);
	maps->map[maps->count].own = own;
	maps->count++;
}

/* Adds the Linux mappings in TEXT from the variable NAME or the file it
   names. For the port's own settings, warn the player unless at least one
   line passes the checks or has an unmet condition. */
static void port_evdev_maps_add_text(const char *name, const char *text)
{
	const int own = strncmp(name, "HALO2_", 6) == 0;
	const char *line = text;
	while (*line)
	{
		const char *end = line + strcspn(line, "\r\n");
		port_evdev_maps_add_line(&port_evdev_given, line, end, own);
		line = *end ? end + 1 : end;
	}
	if (own)
		port_map_tell(name, text, strlen(text), "Linux");
}

static void port_evdev_maps_add_variable(const char *name)
{
	const char *text = port_setting(name);
	if (text)
		port_evdev_maps_add_text(name, text);
}

/* the lines of the file a variable names (a file of up to 16 MB) */
static void port_evdev_maps_add_file(const char *name)
{
	const char *path = port_setting(name);
	FILE *file;
	char *text;
	if (!path)
		return;
	file = fopen(path, "rb");
	if (!file)
	{
		fprintf(stderr, "port runtime: gamepads: %s names a file that does not open (%s)\n", name, path);
		return;
	}
	text = port_map_file_text(file);
	if (text)
		port_evdev_maps_add_text(name, text);
	free(text);
}

/* ---- the window library's own list ---- */

/* SDL, the library that opens the window (port/window/window_library.c), has
   lines for some 250 kinds of pad: plain text among the constants of its
   file, each line with a zero behind it. A pad that only a line can explain
   is looked for there, so that its player has nothing to set. SDL has a call
   that gives a pad's line, but only once it has opened all gamepads itself,
   beside this backend; so its text is read. On newer systems SDL 2 is a thin
   layer over SDL 3, and the list is in that one. */
#define PORT_EVDEV_LIBRARY "libSDL2-2.0.so.0"

/* Keeps one line of the library's list. A pad with Nintendo's letters has two
   lines there, by the letters and by the places. The port goes by the places:
   it skips the first line and cuts the condition off the second, so that the
   line holds whatever the setting says */
static void port_evdev_library_line(const char *line, const char *end)
{
	static const char by_letters[] = "hint:SDL_GAMECONTROLLER_USE_BUTTON_LABELS:";
	static const char by_places[] = "hint:!SDL_GAMECONTROLLER_USE_BUTTON_LABELS:";
	const char *places = memmem(line, (size_t)(end - line), by_places, sizeof(by_places) - 1);
	if (!memmem(line, (size_t)(end - line), by_letters, sizeof(by_letters) - 1))
		port_evdev_maps_add_line(&port_evdev_known_pads, line, places ? places : end, 0);
}

/* Collects possible controller mappings from the readable, nonwritable
   segments of a loaded SDL library. Returns 0 so dl_iterate_phdr continues
   with the next library. */
static int port_evdev_library_text(struct dl_phdr_info *library, size_t size, void *unused)
{
	int i;
	(void)size;
	(void)unused;
	if (!strstr(library->dlpi_name, "libSDL"))
		return 0;
	for (i = 0; i < library->dlpi_phnum; i++)
	{
		const ElfW(Phdr) *part = &library->dlpi_phdr[i];
		const char *text = (const char *)(library->dlpi_addr + part->p_vaddr), *end = text + part->p_filesz, *stop;
		if (part->p_type != PT_LOAD || !(part->p_flags & PF_R) || (part->p_flags & PF_W))
			continue;
		for (; text < end && (stop = memchr(text, 0, (size_t)(end - text))) != NULL; text = stop + 1)
			if (stop - text > PORT_GUID_FIELD_LENGTH && text[PORT_GUID_DIGITS] == ',')
				port_evdev_library_line(text, stop);
	}
	return 0;
}

/* Opens the window library and collects mappings from the loaded SDL
   libraries. The library stays open because the window uses it too. */
static void port_evdev_load_known_pads(void)
{
	const char *file = port_setting("HALO2_PORT_WINDOW_LIBRARY");
	if (dlopen(file ? file : PORT_EVDEV_LIBRARY, RTLD_NOW | RTLD_LOCAL))
		dl_iterate_phdr(port_evdev_library_text, NULL);
}

/* Loads the player's and a launcher's lines and the device lists. Called once,
   when the backend starts. The port's own settings come after SDL's, so their
   lines win a tie (port_evdev_find_map) */
void port_evdev_load_maps(void)
{
	port_evdev_maps_add_file("SDL_GAMECONTROLLERCONFIG_FILE");
	port_evdev_maps_add_variable("SDL_GAMECONTROLLERCONFIG");
	port_evdev_maps_add_file("HALO2_PORT_GAMEPAD_MAP_FILE");
	port_evdev_maps_add_variable("HALO2_PORT_GAMEPAD_MAP");
	port_evdev_ignored_count = port_map_ids("SDL_GAMECONTROLLER_IGNORE_DEVICES", port_evdev_ignored);
	if (port_evdev_ignored_count < 0)
		port_evdev_ignored_count = 0;
	port_evdev_excepted_count = port_map_ids("SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT", port_evdev_excepted);
}

/* Returns a bit for each hat that slides. Such a hat is no direction switch:
   its axes are those of a touch pad or a trigger. A real hat has nine places,
   and the kernel gives it -1, 0 and 1. A sliding one has many places, and the
   driver says how fine they are or how far they tremble */
static unsigned char port_evdev_slides(int fd, const unsigned char *axes)
{
	unsigned char slides = 0;
	int code;
	for (code = ABS_HAT0X; code <= ABS_HAT3Y; code++)
	{
		struct input_absinfo info;
		if (port_bit(axes, code) && ioctl(fd, EVIOCGABS(code), &info) >= 0 && (info.minimum < -1 || info.maximum > 1) &&
			(info.fuzz || info.flat || info.resolution))
			slides |= (unsigned char)(1u << (code - ABS_HAT0X) / 2);
	}
	return slides;
}

/* Write a two-byte number in the GUID's little-endian order. */
static void port_guid_write(unsigned char *guid, int offset, unsigned short value)
{
	guid[offset] = (unsigned char)value;
	guid[offset + 1] = (unsigned char)(value >> 8);
}

/* reads a device's identity, name and codes; 0 when it is not an event
   device (a pipe in a test) */
int port_evdev_describe(int fd, struct port_evdev_description *description)
{
	struct input_id id;
	unsigned char *guid = description->guid;
	memset(description, 0, sizeof(*description));
	if (ioctl(fd, EVIOCGID, &id) < 0)
		return 0;
	if (ioctl(fd, EVIOCGNAME(sizeof(description->name) - 1), description->name) < 0)
		description->name[0] = 0;
	description->name[sizeof(description->name) - 1] = 0;
	if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(description->keys)), description->keys) < 0)
		memset(description->keys, 0, sizeof(description->keys));
	if (ioctl(fd, EVIOCGBIT(EV_ABS, sizeof(description->axes)), description->axes) < 0)
		memset(description->axes, 0, sizeof(description->axes));
	description->slides = port_evdev_slides(fd, description->axes);
	description->ids = (unsigned int)id.vendor << 16 | id.product;
	description->who.id = id;
	if (ioctl(fd, EVIOCGUNIQ(sizeof(description->who.number) - 1), description->who.number) < 0)
		memset(description->who.number, 0, sizeof(description->who.number));
	if (ioctl(fd, EVIOCGPHYS(sizeof(description->who.where) - 1), description->who.where) < 0)
		memset(description->who.where, 0, sizeof(description->who.where));
	port_guid_write(guid, PORT_GUID_BUS, id.bustype);
	port_guid_write(guid, PORT_GUID_CRC, port_crc16(description->name));
	description->by_ids = id.vendor && id.product;
	if (description->by_ids)
	{
		port_guid_write(guid, PORT_GUID_VENDOR, id.vendor);
		port_guid_write(guid, PORT_GUID_PRODUCT, id.product);
		port_guid_write(guid, PORT_GUID_VERSION, id.version);
	}
	else
		strncpy((char *)guid + PORT_GUID_NAME, description->name, PORT_GUID_NAME_BYTES - 1);
	return 1;
}

/* whether the library's device lists leave the device out */
int port_evdev_ignored_device(const struct port_evdev_description *description)
{
	int i;
	for (i = 0; i < port_evdev_ignored_count; i++)
		if (port_evdev_ignored[i] == description->ids)
			return 1;
	if (port_evdev_excepted_count < 0)
		return 0;
	for (i = 0; i < port_evdev_excepted_count; i++)
		if (port_evdev_excepted[i] == description->ids)
			return 0;
	return 1;
}

/* Returns the highest scoring mapping for the device, or NULL if none fits.
   The last line read wins a tie. The bus, the vendor, the product and the
   driver bytes must match. port_evdev_describe leaves a device's driver bytes
   at zero, so a line with others never fits. Without vendor and product
   numbers, the bus and the name in the GUID must match instead. A nonzero
   crc field must match the device name's checksum.

   A matching version or a match by name earns 4 points. A nonzero crc
   field earns 2. The checksum inside the GUID earns 1 if it is zero or
   matches the device name's checksum.

   For half a gamepad (gamepad_evdev_halves.c), only the player's own lines
   count. A launcher's list could make the half play alone with one stick. */
static const char *port_evdev_find_map(const struct port_evdev_maps *maps, const struct port_evdev_description *description)
{
	const int is_half = port_evdev_which_half(description) != PORT_EVDEV_WHOLE;
	const unsigned char *device = description->guid;
	const unsigned short crc = port_guid_read(device, PORT_GUID_CRC);
	const char *best = NULL;
	int best_score = -1, i;
	for (i = 0; i < maps->count; i++)
	{
		const unsigned char *guid = maps->map[i].guid;
		const unsigned short map_crc = port_guid_read(guid, PORT_GUID_CRC);
		const int check = maps->map[i].check;
		int score = check ? 2 : 0;
		if (is_half && !maps->map[i].own)
			continue;
		if (port_guid_read(guid, PORT_GUID_BUS) != port_guid_read(device, PORT_GUID_BUS) || (check && check != crc))
			continue;
		if (description->by_ids)
		{
			if (memcmp(guid + PORT_GUID_VENDOR, device + PORT_GUID_VENDOR, PORT_GUID_IDS_BYTES) != 0 ||
				port_guid_read(guid, PORT_GUID_DRIVER) != port_guid_read(device, PORT_GUID_DRIVER))
				continue;
			if (port_guid_read(guid, PORT_GUID_VERSION) == port_guid_read(device, PORT_GUID_VERSION))
				score += 4;
		}
		else
		{
			if (memcmp(guid + PORT_GUID_NAME, device + PORT_GUID_NAME, PORT_GUID_NAME_BYTES) != 0)
				continue;
			score += 4;
		}
		if (!map_crc || map_crc == crc)
			score += 1;
		if (score >= best_score)
		{
			best = maps->map[i].line;
			best_score = score;
		}
	}
	return best;
}

/* Returns the last button code if the codes run from BTN_A without a gap.
   Returns 0 otherwise. Also returns 0 for a pad with ABS_GAS or ABS_BRAKE.
   Those pads follow Android's button order, which agrees with the kernel's.

   The kernel has drivers for a few makers' pads. For other pads it simply
   numbers the buttons. Button n gets BTN_A + n - 1, or BTN_JOYSTICK + n - 1
   if the device calls itself a joystick. A pad can therefore report BTN_A
   even when its buttons follow an order of its own. */
static int port_evdev_last_counted(const struct port_evdev_description *description)
{
	const unsigned char *keys = description->keys, *axes = description->axes;
	int code, last = 0;
	for (code = BTN_JOYSTICK; code < BTN_DIGI; code++)
	{
		if (!port_bit(keys, code))
			continue;
		if (code != (last ? last + 1 : BTN_A))
			return 0;
		last = code;
	}
	return port_bit(axes, ABS_GAS) || port_bit(axes, ABS_BRAKE) ? 0 : last;
}

/* the first of the buttons that joysticks and gamepads have; BTN_DIGI: none */
int port_evdev_first_button(const struct port_evdev_description *description)
{
	int code = BTN_JOYSTICK;
	while (code < BTN_DIGI && !port_bit(description->keys, code))
		code++;
	return code;
}

/* The port's own maps, for a pad whose buttons are counted from BTN_A to LAST */
#define PORT_EVDEV_OWN "00000000000000000000000000000000,"
#define PORT_EVDEV_OWN_PLACES "leftx:a0,lefty:a1,leftshoulder:b4,rightshoulder:b5,dpup:h0.1,dpright:h0.2,dpdown:h0.4,dpleft:h0.8,"
#define PORT_EVDEV_OWN_PLAYSTATION PORT_EVDEV_OWN "pads with the order of PlayStation's," PORT_EVDEV_OWN_PLACES \
	"a:b1,b:b2,x:b0,y:b3,back:b8,start:b9,leftstick:b10,rightstick:b11,rightx:a2,"

#define PORT_EVDEV_MICROSOFT 0x045e
#define PORT_EVDEV_ALL_STICK_AXES 0x3f /* all six codes from ABS_X through ABS_RZ */

/* the axes from ABS_X to ABS_RZ, a bit each */
static int port_evdev_stick_axes(const struct port_evdev_description *description)
{
	int code, axes = 0;
	for (code = ABS_X; code <= ABS_RZ; code++)
		axes |= port_bit(description->axes, code) << code;
	return axes;
}

/* Returns a built-in mapping for a recognized vendor and control layout,
   or NULL if neither layout fits. The two wireless layouts cover a Switch
   Pro Controller on a kernel that predates its driver and an Xbox One
   controller with its original firmware.

   LAST is the code of the last button. The codes run from BTN_A without a
   gap, so it also tells how many buttons there are: BTN_TR2 is the tenth,
   BTN_SELECT the eleventh, BTN_MODE the thirteenth and BTN_THUMBL the
   fourteenth. */
static const char *port_evdev_maker_map(const struct port_evdev_description *description, int last)
{
	const unsigned vendor = description->who.id.vendor;
	if (vendor == PORT_EVDEV_NINTENDO && (last == BTN_MODE || last == BTN_THUMBL))
		return PORT_EVDEV_OWN "a Switch Pro Controller," PORT_EVDEV_OWN_PLACES "a:b0,b:b1,x:b2,y:b3,back:b8,start:b9,"
			"leftstick:b10,rightstick:b11,rightx:a2,righty:a3,lefttrigger:b6,righttrigger:b7,";
	if (vendor == PORT_EVDEV_MICROSOFT && (last == BTN_TR2 || last == BTN_SELECT) &&
		port_evdev_stick_axes(description) == PORT_EVDEV_ALL_STICK_AXES)
		return PORT_EVDEV_OWN "an Xbox One pad's first program," PORT_EVDEV_OWN_PLACES "a:b0,b:b1,x:b2,y:b3,back:b6,start:b7,"
			"leftstick:b8,rightstick:b9,rightx:a3,righty:a4,lefttrigger:a2,righttrigger:a5,";
	return NULL;
}

/* Returns a map with the PlayStation pads' order of buttons, by place, for a
   pad with thirteen or fourteen buttons. Returns NULL for another number of
   buttons, or if the axes fit neither of the two layouts below. This is the
   most likely order. Of the pads with so many buttons that SDL has a line
   for, all 25 models have it whose triggers are axes beside the sticks', and
   22 of 32 whose triggers are buttons. (The order that Android's pads follow
   needs fifteen for two sticks to press.) The axes say where the triggers
   are: on the two beside the right stick's, or on buttons 7 and 8 */
static const char *port_evdev_likely_map(const struct port_evdev_description *description, int last)
{
	const int axes = port_evdev_stick_axes(description);
	if (last != BTN_MODE && last != BTN_THUMBL)
		return NULL;
	if (axes == PORT_EVDEV_ALL_STICK_AXES)
		return PORT_EVDEV_OWN_PLAYSTATION "righty:a5,lefttrigger:a3,righttrigger:a4,";
	if (axes == (1 << ABS_X | 1 << ABS_Y | 1 << ABS_Z | 1 << ABS_RZ))
		return PORT_EVDEV_OWN_PLAYSTATION "righty:a3,lefttrigger:b6,righttrigger:b7,";
	return NULL;
}

/* Returns the mapping to use for this device, or NULL for the kernel's
   layout. Sets *given to 1 if the mapping comes from the player or a
   launcher, and to 0 otherwise.

   Try the player's and launcher's mappings first. If none fits, look
   further only if port_evdev_last_counted finds a run of buttons or the
   first button code is below BTN_A. Try the maker's layout, the window
   library's list and finally the most likely layout, in that order. */
const char *port_evdev_choose_map(const struct port_evdev_description *description, int *given)
{
	static pthread_once_t once = PTHREAD_ONCE_INIT;
	const int last = port_evdev_last_counted(description);
	const char *map = port_evdev_find_map(&port_evdev_given, description);
	*given = map != NULL;
	if (map || (!last && port_evdev_first_button(description) >= BTN_A))
		return map;
	map = port_evdev_maker_map(description, last);
	if (map)
		return map;
	pthread_once(&once, port_evdev_load_known_pads);
	map = port_evdev_find_map(&port_evdev_known_pads, description);
	return map ? map : port_evdev_likely_map(description, last);
}
