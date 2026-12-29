/* port/runtime/gamepad_evdev_search.c: finds gamepads among Linux event
   devices and warns the player once about pads the game cannot use.

   Start with port_evdev_search for the order of the search and
   port_evdev_try for one device. port_evdev_tell_closed handles pads the
   player lacks permission to read. port_evdev_tell_unknown handles devices
   whose button layout the game cannot identify. */

#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "gamepad_evdev.h"
#include "gamepad_maps.h"
#include "host_settings.h"
#include "monotonic.h"

/* The devices that a search met and the game does not have. A device is known by
   its number and its node's inode: the kernel gives the number of an unplugged
   device to the next one and creates a new node. At the end of each search,
   the list drops devices the search did not find. It then has at most one
   record per folder entry. Only the backend's thread uses it. */
enum port_evdev_met_state
{
	PORT_EVDEV_NO_GAMEPAD,  /* it was opened, and needs no other look */
	PORT_EVDEV_CLOSED,      /* the user may not read it: tried again at each search */
	PORT_EVDEV_CLOSED_PAD   /* the same, a gamepad by the kernel's words, of which the player was not told yet */
};
struct port_evdev_met
{
	dev_t device;
	ino_t node;
	enum port_evdev_met_state state;
	long long since;        /* when it was met first (milliseconds) */
	int seen;               /* found in the current search */
};
static struct port_evdev_met *port_evdev_met;
static int port_evdev_met_count;
static int port_evdev_met_capacity;

static struct port_evdev_met *port_evdev_find_met(const struct stat *status)
{
	int i;
	for (i = 0; i < port_evdev_met_count; i++)
		if (port_evdev_met[i].device == status->st_rdev && port_evdev_met[i].node == status->st_ino)
			return &port_evdev_met[i];
	return NULL;
}

/* Returns 1 if a device needs no look: the backend has it already, or it is
   known to be no gamepad. Also marks a device on the list as met by this
   search, so that port_evdev_drop_unmet keeps it */
static int port_evdev_known(const struct stat *status)
{
	struct port_evdev_met *met;
	int i, plugged = 0;
	pthread_mutex_lock(&port_evdev_lock);
	for (i = 0; i < PORT_EVDEV_MAX; i++)
		if (port_evdev_pads[i].fd >= 0 && port_evdev_pads[i].device == status->st_rdev)
			plugged = 1;
	pthread_mutex_unlock(&port_evdev_lock);
	if (plugged)
		return 1;
	met = port_evdev_find_met(status);
	if (met)
		met->seen = 1;
	return met && met->state == PORT_EVDEV_NO_GAMEPAD;
}

/* Notes a device that the game does not have. NULL with no memory for it: it is
   looked at anew at the next search */
static struct port_evdev_met *port_evdev_note_met(const struct stat *status, enum port_evdev_met_state state)
{
	struct port_evdev_met *met = port_evdev_find_met(status);
	if (!met && port_evdev_met_count == port_evdev_met_capacity)
	{
		int capacity = port_evdev_met_capacity ? port_evdev_met_capacity * 2 : 32;
		struct port_evdev_met *grown = realloc(port_evdev_met, (size_t)capacity * sizeof(*grown));
		if (!grown)
			return NULL;
		port_evdev_met = grown;
		port_evdev_met_capacity = capacity;
	}
	if (!met)
	{
		met = &port_evdev_met[port_evdev_met_count++];
		met->device = status->st_rdev;
		met->node = status->st_ino;
		met->since = port_monotonic_ms();
	}
	met->state = state;
	met->seen = 1;
	return met;
}

/* port_evdev_begin_met runs before a search and marks every device on the
   list as not met yet. port_evdev_drop_unmet runs after it and removes the
   devices that the search did not meet */
static void port_evdev_begin_met(void)
{
	int i;
	for (i = 0; i < port_evdev_met_count; i++)
		port_evdev_met[i].seen = 0;
}

static void port_evdev_drop_unmet(void)
{
	int i, kept = 0;
	for (i = 0; i < port_evdev_met_count; i++)
		if (port_evdev_met[i].seen)
			port_evdev_met[kept++] = port_evdev_met[i];
	port_evdev_met_count = kept;
}

/* Remember up to eight models of gamepad or joystick whose button layout we
   cannot identify from a controller mapping or the kernel's button codes.
   Each must have nonzero vendor and product IDs and both ABS_X and ABS_Y.
   Keep one entry per model across searches. Only the backend's thread
   uses this list. */
static struct { unsigned int ids; int told; } port_evdev_unknown[8];
static int port_evdev_unknown_count;

static void port_evdev_note_unknown(const struct port_evdev_description *description)
{
	int i;
	if (!description->by_ids || !port_bit(description->axes, ABS_X) || !port_bit(description->axes, ABS_Y))
		return;
	for (i = 0; i < port_evdev_unknown_count && port_evdev_unknown[i].ids != description->ids; i++)
		;
	if (i == port_evdev_unknown_count && i < (int)(sizeof(port_evdev_unknown) / sizeof(port_evdev_unknown[0])))
		port_evdev_unknown[port_evdev_unknown_count++].ids = description->ids;
}

/* Is any gamepad attached? With only_virtual set, count only devices
   created by another program. */
static int port_evdev_any(int only_virtual)
{
	int i, any = 0;
	pthread_mutex_lock(&port_evdev_lock);
	for (i = 0; i < PORT_EVDEV_MAX; i++)
		any |= port_evdev_pads[i].fd >= 0 && (!only_virtual || port_evdev_pads[i].is_virtual);
	pthread_mutex_unlock(&port_evdev_lock);
	return any;
}

/* Warn once about each model with an unknown button layout. Wait until
   a search finishes with no attached gamepad, even one waiting for a port.
   A wheel may always be present. The list retains models from earlier
   searches, so a device may already be unplugged when the warning appears. */
static void port_evdev_tell_unknown(void)
{
	const int playing = port_evdev_any(0);
	int i;
	for (i = 0; i < port_evdev_unknown_count && !playing; i++)
	{
		const unsigned int ids = port_evdev_unknown[i].ids;
		if (port_evdev_unknown[i].told)
			continue;
		port_evdev_unknown[i].told = 1;
		fprintf(stderr, "port runtime: gamepads: a gamepad or joystick is plugged in (%04x:%04x) that numbers its buttons in a way of "
			"its own, so the game cannot use it as it is. The keyboard and the mouse play, and so does an Xbox pad; or give the "
			"game a line for it in HALO2_PORT_GAMEPAD_MAP, the one with " PORT_MAP_DIGITS " in its first word.\n",
			ids >> 16, ids & 0xffff, PORT_MAP_DIGITS_OF(ids >> 16, ids & 0xffff));
	}
}

static int port_evdev_is_event_entry(const struct dirent *entry)
{
	return strncmp(entry->d_name, "event", 5) == 0;
}

/* ---- identifying gamepads by their controls ---- */

/* Returns 1 if the kernel lists BIT among the device's keys or axes.
   WHAT is "key" or "abs". The kernel makes these lists readable even
   when the player cannot open the device. For devices in /dev/input the
   lists are under /sys/class/input. Each line holds hexadecimal words
   the size of this program's long, with the lowest codes in the last word. */
static int port_evdev_told_bit(const char *folder, const char *entry, const char *what, int bit)
{
	const int bits = 8 * (int)sizeof(long);
	char path[1024], text[1024], *end;
	FILE *file;
	int word;
	if (snprintf(path, sizeof(path), "%s/../../sys/class/input/%s/device/capabilities/%s", folder, entry, what) >= (int)sizeof(path))
		return 0;
	file = fopen(path, "re");
	if (!file)
		return 0;
	end = fgets(text, sizeof(text), file) ? text + strcspn(text, "\n") : text;
	fclose(file);
	*end = 0;
	for (word = bit / bits; word > 0; word--)
	{
		char *space = strrchr(text, ' ');
		if (!space)
			return 0;
		*space = 0;
	}
	end = strrchr(text, ' ');
	return strtoul(end ? end + 1 : text, NULL, 16) >> bit % bits & 1;
}

/* An open device supplies its controls directly. For a closed device
   the folder and entry locate the kernel's capability files. */
struct port_evdev_controls
{
	const struct port_evdev_description *description;
	const char *folder, *entry;
};

/* Does the device report this button? */
static int port_evdev_has_key(const struct port_evdev_controls *pad, int code)
{
	return pad->description ? port_bit(pad->description->keys, code) : port_evdev_told_bit(pad->folder, pad->entry, "key", code);
}

/* Does the device report this absolute axis? */
static int port_evdev_has_axis(const struct port_evdev_controls *pad, int code)
{
	return pad->description ? port_bit(pad->description->axes, code) : port_evdev_told_bit(pad->folder, pad->entry, "abs", code);
}

/* A pad with the kernel's layout needs A and either stick or a direction pad. */
static int port_evdev_has_controls(const struct port_evdev_controls *pad)
{
	return port_evdev_has_key(pad, BTN_A) && (port_evdev_has_axis(pad, ABS_X) || port_evdev_has_axis(pad, ABS_RX) ||
		port_evdev_has_axis(pad, ABS_HAT0X) || port_evdev_has_key(pad, BTN_DPAD_UP));
}

/* Returns 1 if the open device qualifies as a gamepad. The device must
   supply its identity, pass SDL's device lists and report at least one
   joystick or gamepad button. It must also have a mapping, be half a
   gamepad or report BTN_A and a stick or direction pad.

   The button test rules out a gamepad's motion sensor and touch pad.
   Each is a separate device with the gamepad's numbers, so its mapping
   fits them too. Neither reports gamepad buttons. */
static int port_evdev_is_gamepad(int fd)
{
	struct port_evdev_description description;
	const struct port_evdev_controls controls = {&description, NULL, NULL};
	int given;
	if (!port_evdev_describe(fd, &description) || port_evdev_ignored_device(&description) ||
		port_evdev_first_button(&description) == BTN_DIGI)
		return 0;
	if (port_evdev_choose_map(&description, &given) != NULL || port_evdev_which_half(&description) != PORT_EVDEV_WHOLE ||
		port_evdev_has_controls(&controls))
		return 1;
	port_evdev_note_unknown(&description);
	return 0;
}

/* says once of a gamepad that cannot be opened why the game does not have
   it. A desktop gives its user the right to a new pad a moment after the pad
   is there, so nothing is said for the first seconds; nor beside a pad that a
   program shows, which may have closed the real one to make it. */
#define PORT_EVDEV_CLOSED_MS 3000
static void port_evdev_tell_closed(const char *folder, const char *entry, const struct stat *status)
{
	struct port_evdev_met *met = port_evdev_find_met(status);
	if (!met)
	{
		const struct port_evdev_controls controls = {NULL, folder, entry};
		met = port_evdev_note_met(status, port_evdev_has_controls(&controls) ? PORT_EVDEV_CLOSED_PAD : PORT_EVDEV_CLOSED);
	}
	if (!met || met->state != PORT_EVDEV_CLOSED_PAD || port_monotonic_ms() - met->since < PORT_EVDEV_CLOSED_MS || port_evdev_any(1))
		return;
	met->state = PORT_EVDEV_CLOSED;
	fprintf(stderr, "port runtime: gamepads: a gamepad is plugged in (%s) that your account may not read, so the game cannot use it. "
		"The package with the rules for gamepads mends that (steam-devices on most systems); plug the gamepad in again after it.\n", entry);
}

/* whether a program made an event device: the kernel's list of them has
   those in a folder of their own. (A pad without a cable is in another one,
   also where the system's Bluetooth service hands on what it sends.) */
static int port_evdev_is_virtual(const char *folder, const char *entry)
{
	char path[1024], target[1024];
	ssize_t length;
	if (snprintf(path, sizeof(path), "%s/../../sys/class/input/%s", folder, entry) >= (int)sizeof(path))
		return 0;
	length = readlink(path, target, sizeof(target) - 1);
	target[length > 0 ? length : 0] = 0;
	return strstr(target, "/devices/virtual/input/") != NULL;
}

/* Try to attach the gamepad at this directory entry. If want_virtual is 1,
   consider only virtual devices. If it is 0, consider only other devices. */
static void port_evdev_try(const char *folder, const char *entry, int want_virtual)
{
	char path[1024];
	struct stat status;
	int fd;
	if (snprintf(path, sizeof(path), "%s/%s", folder, entry) >= (int)sizeof(path) || stat(path, &status) != 0 || !S_ISCHR(status.st_mode))
		return;
	if (port_evdev_known(&status) || port_evdev_is_virtual(folder, entry) != want_virtual)
		return;
	/* for writing too where the user may, for rumble; reading is all the rest
	   needs */
	fd = open(path, O_RDWR | O_NONBLOCK | O_CLOEXEC);
	if (fd < 0)
		fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
	if (fd < 0)
	{
		if (errno == EACCES || errno == EPERM)
			port_evdev_tell_closed(folder, entry, &status);
		return; /* tried again at the next search */
	}
	if (!port_evdev_is_gamepad(fd))
		port_evdev_note_met(&status, PORT_EVDEV_NO_GAMEPAD);
	else if (port_evdev_add(fd, status.st_rdev, want_virtual) != -1)
		return; /* the pad has the stream now */
	close(fd);
}

/* Return the input folder to watch and search for gamepads. */
const char *port_evdev_folder(void)
{
	const char *folder = port_setting("HALO2_PORT_INPUT_DIR");
	return folder ? folder : "/dev/input";
}

/* looks for gamepads not yet attached, virtual devices last, and by their
   numbers (event2 before event10): the folder itself lists the newest
   first, which would give the first port to the pad plugged in last */
void port_evdev_search(void)
{
	const char *folder = port_evdev_folder();
	const char *enabled = port_setting("HALO2_PORT_GAMEPADS");
	struct dirent **entries;
	int count, i, want_virtual;
	if (enabled && enabled[0] == '0')
		return;
	count = scandir(folder, &entries, port_evdev_is_event_entry, versionsort);
	if (count < 0)
		return;
	port_evdev_begin_met();
	for (want_virtual = 0; want_virtual < 2; want_virtual++)
		for (i = 0; i < count; i++)
			port_evdev_try(folder, entries[i]->d_name, want_virtual);
	port_evdev_drop_unmet();
	for (i = 0; i < count; i++)
		free(entries[i]);
	free(entries);
	port_evdev_tell_unknown();
}
