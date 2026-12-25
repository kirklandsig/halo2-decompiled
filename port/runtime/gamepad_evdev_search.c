/* port/runtime/gamepad_evdev_search.c: looks for gamepads among the kernel's
   event devices, and tells the player once of one that the game cannot use. */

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

/* devices found not to be gamepads, so the search does not open them
   again each second: by device number and the node's inode, since the
   kernel gives a number freed by an unplugged device to the next one and
   the node is made anew for it. A search drops those it no longer met, so
   the list is never longer than the folder. The backend's thread alone
   uses it. */
struct port_evdev_reject
{
	dev_t device;
	ino_t node;
	int met; /* by the search now running */
};
static struct port_evdev_reject *port_evdev_rejected;
static int port_evdev_rejected_count;
static int port_evdev_rejected_capacity;

/* whether a device needs no look: it is plugged in, or known to be no
   gamepad */
static int port_evdev_known(const struct stat *status)
{
	int i, plugged = 0;
	pthread_mutex_lock(&port_evdev_lock);
	for (i = 0; i < PORT_EVDEV_MAX; i++)
		if (port_evdev_pads[i].fd >= 0 && port_evdev_pads[i].device == status->st_rdev)
			plugged = 1;
	pthread_mutex_unlock(&port_evdev_lock);
	if (plugged)
		return 1;
	for (i = 0; i < port_evdev_rejected_count; i++)
	{
		if (port_evdev_rejected[i].device == status->st_rdev && port_evdev_rejected[i].node == status->st_ino)
		{
			port_evdev_rejected[i].met = 1;
			return 1;
		}
	}
	return 0;
}

/* a device found not to be a gamepad (with no memory for it, it is looked
   at again at the next search) */
static void port_evdev_reject(const struct stat *status)
{
	if (port_evdev_rejected_count == port_evdev_rejected_capacity)
	{
		int capacity = port_evdev_rejected_capacity ? port_evdev_rejected_capacity * 2 : 32;
		struct port_evdev_reject *grown = realloc(port_evdev_rejected, (size_t)capacity * sizeof(*grown));
		if (!grown)
			return;
		port_evdev_rejected = grown;
		port_evdev_rejected_capacity = capacity;
	}
	port_evdev_rejected[port_evdev_rejected_count].device = status->st_rdev;
	port_evdev_rejected[port_evdev_rejected_count].node = status->st_ino;
	port_evdev_rejected[port_evdev_rejected_count].met = 1;
	port_evdev_rejected_count++;
}

/* gamepads and joysticks that number their buttons in a way of their own and
   have no line, so that nobody can say which is which: those the search met,
   each model once. The backend's thread alone uses the list */
static struct { unsigned int ids; int told; } port_evdev_unknown[8];
static int port_evdev_unknown_count;

static void port_evdev_note_unknown(const struct port_evdev_description *description)
{
	int i;
	if (!description->by_ids || !port_bit(description->axes, ABS_X) || !port_bit(description->axes, ABS_Y) ||
		port_evdev_first_button(description) == BTN_DIGI)
		return;
	for (i = 0; i < port_evdev_unknown_count && port_evdev_unknown[i].ids != description->ids; i++)
		;
	if (i == port_evdev_unknown_count && i < (int)(sizeof(port_evdev_unknown) / sizeof(port_evdev_unknown[0])))
		port_evdev_unknown[port_evdev_unknown_count++].ids = description->ids;
}

/* whether a gamepad is plugged in, or one that a program shows */
static int port_evdev_any(int shown)
{
	int i, any = 0;
	pthread_mutex_lock(&port_evdev_lock);
	for (i = 0; i < PORT_EVDEV_MAX; i++)
		any |= port_evdev_pads[i].fd >= 0 && (!shown || port_evdev_pads[i].is_virtual);
	pthread_mutex_unlock(&port_evdev_lock);
	return any;
}

/* says once of each why the game does not have it, after a whole search and
   while no gamepad plays: a wheel may always be there */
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

/* whether an open event device is a gamepad: it reports BTN_A and a stick or
   a direction pad, or has a line, and SDL's device lists do not leave it out */
static int port_evdev_is_gamepad(int fd)
{
	struct port_evdev_description description;
	int given;
	if (!port_evdev_describe(fd, &description) || port_evdev_ignored_device(&description))
		return 0;
	if (port_evdev_choose_map(&description, &given) != NULL || port_evdev_which_half(&description) != PORT_EVDEV_WHOLE ||
		(port_bit(description.keys, BTN_A) && (port_bit(description.axes, ABS_X) ||
		port_bit(description.axes, ABS_RX) || port_bit(description.axes, ABS_HAT0X) || port_bit(description.keys, BTN_DPAD_UP))))
		return 1;
	port_evdev_note_unknown(&description);
	return 0;
}

static int port_evdev_entry(const struct dirent *entry)
{
	return strncmp(entry->d_name, "event", 5) == 0;
}

/* ---- a gamepad that the user may not read ---- */

/* The kernel tells everyone which keys and axes a device has, also of one that
   only some may open: a line of numbers of this program's long, the lowest
   codes last. It lies beside the devices' folder as the system has them
   (/dev/input and /sys/class/input). WHAT: "key" or "abs" */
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

/* (by the rule of port_evdev_is_gamepad) */
static int port_evdev_closed_gamepad(const char *folder, const char *entry)
{
	return port_evdev_told_bit(folder, entry, "key", BTN_A) && (port_evdev_told_bit(folder, entry, "abs", ABS_X) ||
		port_evdev_told_bit(folder, entry, "abs", ABS_RX) || port_evdev_told_bit(folder, entry, "abs", ABS_HAT0X) ||
		port_evdev_told_bit(folder, entry, "key", BTN_DPAD_UP));
}

/* says once of a gamepad that cannot be opened why the game does not have
   it. A desktop gives its user the right to a new pad a moment after the pad
   is there, so nothing is said for the first seconds; nor beside a pad that a
   program shows, which may have closed the real one to make it. Only the
   thread that searches comes here. */
#define PORT_EVDEV_CLOSED_MS 3000
static void port_evdev_tell_closed(const char *folder, const char *entry, const struct stat *status)
{
	static struct
	{
		dev_t device;
		long long since; /* -1: told, or no gamepad */
	} closed[32];
	static int count;
	const long long now = port_monotonic_ms();
	int i;
	for (i = 0; i < count && closed[i].device != status->st_rdev; i++)
		;
	if (i == (int)(sizeof(closed) / sizeof(closed[0])))
		return;
	if (i == count)
	{
		closed[count].device = status->st_rdev;
		closed[count++].since = port_evdev_closed_gamepad(folder, entry) ? now : -1;
	}
	if (closed[i].since < 0 || now - closed[i].since < PORT_EVDEV_CLOSED_MS || port_evdev_any(1))
		return;
	closed[i].since = -1;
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

/* looks for gamepads not yet attached, the programs' own last, and by their
   numbers (event2 before event10): the folder itself lists the newest
   first, which would give the first port to the pad plugged in last */
void port_evdev_search(void)
{
	const char *folder = port_setting("HALO2_PORT_INPUT_DIR");
	const char *enabled = port_setting("HALO2_PORT_GAMEPADS");
	struct dirent **entries;
	int count, i, is_virtual, kept = 0;
	if (enabled && enabled[0] == '0')
		return;
	if (!folder || !*folder)
		folder = "/dev/input";
	count = scandir(folder, &entries, port_evdev_entry, versionsort);
	if (count < 0)
		return;
	for (i = 0; i < port_evdev_rejected_count; i++)
		port_evdev_rejected[i].met = 0;
	for (i = 0; i < 2 * count; i++)
	{
		char path[1024];
		struct stat status;
		char entry[32];
		int fd, length = snprintf(path, sizeof(path), "%s/%s", folder, entries[i % count]->d_name);
		snprintf(entry, sizeof(entry), "%.31s", entries[i % count]->d_name);
		if (i >= count)
			free(entries[i - count]);
		if (length >= (int)sizeof(path))
			continue;
		if (stat(path, &status) != 0 || !S_ISCHR(status.st_mode))
			continue;
		if (port_evdev_known(&status))
			continue;
		is_virtual = port_evdev_is_virtual(folder, entry);
		if (is_virtual != i / count)
			continue;
		/* for writing too where the user may, for rumble; reading is all
		   the rest needs */
		fd = open(path, O_RDWR | O_NONBLOCK | O_CLOEXEC);
		if (fd < 0)
			fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
		if (fd < 0)
		{
			if (errno == EACCES || errno == EPERM)
				port_evdev_tell_closed(folder, entry, &status);
			continue; /* tried again at the next search */
		}
		if (!port_evdev_is_gamepad(fd))
		{
			close(fd);
			port_evdev_reject(&status);
			continue;
		}
		if (port_evdev_add(fd, status.st_rdev, is_virtual) == -1)
			close(fd);
	}
	free(entries);
	for (i = 0; i < port_evdev_rejected_count; i++)
		if (port_evdev_rejected[i].met)
			port_evdev_rejected[kept++] = port_evdev_rejected[i];
	port_evdev_rejected_count = kept;
	port_evdev_tell_unknown();
}
