/* port/runtime/gamepad_evdev.c reads Linux gamepads through the kernel's
   event devices and assigns them to the game's ports.

   Start with port_evdev_start for startup and port_evdev_add for a new pad.
   port_evdev_thread watches for devices and reads their events.
   port_evdev_before_read also reads pending events just before the game
   reads a port, if it can take the lock without waiting.

   gamepad_evdev_search.c   finds the devices
   gamepad_evdev_maps.c     chooses an SDL mapping for a pad that needs one
   gamepad_evdev_binds.c    reads a pad through that mapping
   gamepad_evdev_layout.c   reads the others by the kernel's names
   gamepad_evdev_halves.c   two halves of a gamepad that play as one
   gamepad_evdev_twice.c    a pad that a program shows a second time
   gamepad_evdev_rumble.c   the motors

   Each report goes to input.c, which keeps short presses that the console
   would have sampled for the game's next reads. */

#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/inotify.h>
#include <sys/stat.h>
#include <unistd.h>

#include "gamepad_evdev.h"
#include "host_faults.h"
#include "host_settings.h"
#include "monotonic.h"

#define PORT_EVDEV_STEAM_PAD 0x28de11ffu /* the pad Steam makes, by its maker's and model's numbers */

struct port_evdev_pad port_evdev_pads[PORT_EVDEV_MAX];
pthread_mutex_t port_evdev_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_once_t port_evdev_once = PTHREAD_ONCE_INIT;
static int port_evdev_running;
static int port_evdev_wake[2] = {-1, -1};

struct port_evdev_last port_evdev_last[PORT_EVDEV_PORTS];

void port_evdev_publish(const struct port_evdev_pad *pad)
{
	unsigned short buttons;
	unsigned char analog[PORT_ANALOG_COUNT];
	short sticks[4];
	port_evdev_state(pad, &buttons, analog, sticks);
	if (pad->other_half)
		port_evdev_add_half(pad->other_half, &buttons, analog, sticks);
	port_gamepad_set_state_at(pad->port, pad->when, buttons, analog, sticks[0], sticks[1], sticks[2], sticks[3]);
}

static void port_evdev_wake_thread(void)
{
	char byte = 1;
	if (port_evdev_wake[1] >= 0)
		(void)!write(port_evdev_wake[1], &byte, 1);
}

static void *port_evdev_thread(void *unused);
static void PORT_HOST_CALL port_evdev_before_read(int port);

static void port_evdev_start_once(void)
{
	pthread_t thread;
	pthread_attr_t attributes;
	int i;
	for (i = 0; i < PORT_EVDEV_MAX; i++)
		port_evdev_pads[i].fd = -1;
	port_evdev_load_maps();
	if (pipe2(port_evdev_wake, O_CLOEXEC | O_NONBLOCK) == 0)
	{
		if (pthread_attr_init(&attributes) == 0)
		{
			port_evdev_running = pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED) == 0 &&
				pthread_create(&thread, &attributes, port_evdev_thread, NULL) == 0;
			pthread_attr_destroy(&attributes);
		}
		if (port_evdev_running)
		{
			/* the stop of every motor (port_gamepad_stop_rumble) sends through
			   the backend, and the game's reads take what has come */
			port_gamepad_backend_calls(port_evdev_before_read, port_evdev_send_rumble);
			return;
		}
		close(port_evdev_wake[0]);
		close(port_evdev_wake[1]);
		port_evdev_wake[0] = port_evdev_wake[1] = -1;
	}
	fprintf(stderr, "port runtime: gamepads: no thread for them; no gamepads\n");
}

void port_evdev_start(void)
{
	pthread_once(&port_evdev_once, port_evdev_start_once);
}

/* Records which gamepad last had the port, or marks its identity unknown when WHO is NULL. */
void port_evdev_remember(int port, const struct port_evdev_identity *who)
{
	port_evdev_last[port].known = who != NULL;
	if (who)
		port_evdev_last[port].who = *who;
}

/* Claims a port for the gamepad and returns its number, or -1 if none
   is available. The caller holds port_evdev_lock.

   Try remembered ports in increasing order. Match the full identity, including
   the socket. If the pad has an identifier of its own (who->number), try
   again without the socket. Then try a unique match of maker,
   model and number, ignoring bus, version and case in the number.

   If all searches fail, try the lowest free port and then the port lent
   to the keyboard. Skip ports reserved for a script throughout. */
int port_evdev_claim(const struct port_evdev_identity *who)
{
	int port, moved, claimed = -1;
	for (moved = 0; who && moved < (who->number[0] ? 2 : 1) && claimed < 0; moved++)
		for (port = 0; port < PORT_EVDEV_PORTS && claimed < 0; port++)
			if (port_evdev_last[port].known && memcmp(&port_evdev_last[port].who, who,
				moved ? offsetof(struct port_evdev_identity, where) : sizeof(*who)) == 0)
				claimed = port_gamepad_claim_port(port);
	if (claimed < 0 && who && who->number[0])
	{
		int matches = 0, match = -1;
		for (port = 0; port < PORT_EVDEV_PORTS; port++)
		{
			const struct port_evdev_identity *old = &port_evdev_last[port].who;
			if (port_evdev_last[port].known && old->id.vendor == who->id.vendor &&
				old->id.product == who->id.product && !strcasecmp(old->number, who->number))
			{
				matches++;
				match = port;
			}
		}
		if (matches == 1)
			claimed = port_gamepad_claim_port(match);
	}
	if (claimed < 0)
	{
		claimed = port_gamepad_claim();
		if (claimed >= 0 && claimed < PORT_EVDEV_PORTS)
			port_evdev_last[claimed].spoke = 0; /* that was the pad before it */
	}
	if (claimed >= 0 && claimed < PORT_EVDEV_PORTS)
		port_evdev_remember(claimed, who);
	return claimed;
}

/* Prefer a physical device over an unused virtual one. If a physical
   device already has a port, a new virtual device waits until its
   events distinguish it from a copy. */
int port_evdev_choose_port(int is_virtual, const struct port_evdev_identity *who)
{
	int i;
	for (i = 0; i < PORT_EVDEV_MAX; i++)
	{
		struct port_evdev_pad *other = &port_evdev_pads[i];
		if (other->fd < 0 || other->port < 0 || other->is_virtual == is_virtual)
			continue;
		if (is_virtual)
			return PORT_EVDEV_WAITS;
		if (!other->used)
		{
			port_gamepad_disconnect(other->port);
			other->port = -1;
		}
	}
	return port_evdev_claim(who);
}

static struct port_evdev_pad *port_evdev_free_entry(void)
{
	int i;
	for (i = 0; i < PORT_EVDEV_MAX; i++)
		if (port_evdev_pads[i].fd < 0)
			return &port_evdev_pads[i];
	return NULL;
}

/* whether a stream with these FLAGS can be read, setting it nonblocking
   if needed: a read that waits would hold the lock */
static int port_evdev_readable(int fd, int flags)
{
	return flags >= 0 && (flags & O_ACCMODE) != O_WRONLY && ((flags & O_NONBLOCK) || fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0);
}

static void port_evdev_tell_added(const struct port_evdev_pad *pad, const char *map, int port)
{
	if (port == PORT_EVDEV_WAITS)
		fprintf(stderr, "port runtime: gamepads: a program shows one more gamepad (%04x:%04x) beside yours. It may be the same one "
			"twice, as Steam can show it. If it is another, press a button on it, and it plays.\n", pad->who.id.vendor, pad->who.id.product);
	else if (pad->binds)
	{
		const char *name = strchr(map, ',') + 1; /* the name follows the pad's identifier and a comma */
		fprintf(stderr, "port runtime: gamepads: the gamepad in port %d follows the map for \"%.*s\" (%d elements)\n",
			port + 1, (int)strcspn(name, ","), name, pad->bind_count);
	}
}

/* Initializes a free entry for the gamepad on fd and reads its current
   state. Uses map if present and memory is available for the bindings.
   Otherwise it uses the kernel's names. A nonzero given means the player
   or a launcher supplies the map. A stream that is not a device has a
   NULL description. */
static void port_evdev_set_up(struct port_evdev_pad *pad, int fd, enum port_evdev_half half,
	const struct port_evdev_description *description, const char *map, int given)
{
	const char *swap = port_setting("HALO2_PORT_GAMEPAD_SWAP_XY");
	unsigned short buttons;
	unsigned char analog[PORT_ANALOG_COUNT];
	memset(pad, 0, sizeof(*pad));
	pad->fd = fd;
	pad->half = half;
	pad->described = description != NULL;
	pad->rumble = port_evdev_takes_rumble(fd);
	pad->effect = -1;
	pad->silent = pad->described; /* (until it is found to have told of its sticks) */
	port_evdev_init_axes(pad, fd, description, swap);
	if (map)
		port_evdev_init_map(pad, description, map);
	pad->swap_mapped = map && !given && swap && swap[0] == '1';
	port_evdev_sync(pad);
	pad->down = port_evdev_down(pad, &buttons, analog);
}

struct port_evdev_pad *port_evdev_link(const struct port_evdev_identity *who)
{
	const int bus = who->id.bustype == BUS_USB ? BUS_BLUETOOTH : who->id.bustype == BUS_BLUETOOTH ? BUS_USB : 0;
	struct port_evdev_pad *pad;
	if (!bus || !who->number[strspn(who->number, "0:-")])
		return NULL;
	for (pad = port_evdev_pads; pad < port_evdev_pads + PORT_EVDEV_MAX; pad++)
		if (pad->fd >= 0 && !pad->is_virtual && !pad->half && pad->who.id.bustype == bus && pad->who.id.vendor == who->id.vendor &&
			pad->who.id.product == who->id.product && !strcasecmp(pad->who.number, who->number))
			return pad;
	return NULL;
}

int port_evdev_add(int fd, dev_t device, int is_virtual)
{
	static unsigned arrival;
	const char *map = NULL;
	struct port_evdev_description description;
	struct port_evdev_pad *pad;
	enum port_evdev_half half = PORT_EVDEV_WHOLE;
	int port = -1, described, given = 0, flags;
	port_evdev_start();
	if (!port_evdev_running || fd < 0)
		return -1;
	described = port_evdev_describe(fd, &description);
	if (described)
	{
		is_virtual |= description.ids == PORT_EVDEV_STEAM_PAD;
		map = port_evdev_choose_map(&description, &given);
		if (!map && !is_virtual)
			half = port_evdev_which_half(&description);
	}
	flags = fcntl(fd, F_GETFL);
	pthread_mutex_lock(&port_evdev_lock);
	pad = port_evdev_free_entry();
	if (pad && port_evdev_wake[1] >= 0 && port_evdev_readable(fd, flags)) /* (an app may have closed the thread's pipe meanwhile) */
		port = half || (described && !is_virtual && port_evdev_link(&description.who)) ? PORT_EVDEV_WAITS :
			port_evdev_choose_port(is_virtual, described ? &description.who : NULL);
	if (port == -1)
	{
		pthread_mutex_unlock(&port_evdev_lock);
		if (flags >= 0)
			fcntl(fd, F_SETFL, flags); /* try to restore the caller's flags */
		return -1;
	}
	port_evdev_set_up(pad, fd, half, described ? &description : NULL, map, given);
	pad->port = port == PORT_EVDEV_WAITS ? -1 : port;
	pad->device = device;
	pad->arrival = ++arrival;
	pad->is_virtual = is_virtual;
	port_gamepad_device(pad->port);
	port_evdev_publish(pad);
	if (half != PORT_EVDEV_WHOLE)
		port = port_evdev_join(pad);
	else if (is_virtual || port >= 0)
		port_evdev_tell_added(pad, map, port);
	port_evdev_wake_thread();
	pthread_mutex_unlock(&port_evdev_lock);
	return port;
}

int PORT_HOST_CALL port_evdev_attach(int fd)
{
	struct stat status;
	dev_t device = 0;
	if (fstat(fd, &status) == 0 && S_ISCHR(status.st_mode))
		device = status.st_rdev;
	return port_evdev_add(fd, device, 0);
}

/* On stream failure, end of input or app shutdown, remove the pad and pass its port to its other link
   if present. The caller holds the lock. */
static void port_evdev_remove(struct port_evdev_pad *pad)
{
	struct port_evdev_pad *const link = pad->port >= 0 && !pad->half && !pad->is_virtual ? port_evdev_link(&pad->who) : NULL;
	unsigned gone = 1u << (pad - port_evdev_pads);
	if (pad->other_half)
	{
		gone |= 1u << (pad->other_half - port_evdev_pads);
		memset(pad->other_half->stirred, 0, sizeof(pad->other_half->stirred));
	}
	for (struct port_evdev_pad *copy = port_evdev_pads; copy < port_evdev_pads + PORT_EVDEV_MAX; copy++)
	{
		copy->beside &= ~gone;
		if (copy->like == pad || (pad->other_half && copy->like == pad->other_half))
		{
			copy->like = NULL;
			copy->shares = 0;
		}
	}
	if (link && link->port < 0)
	{
		link->port = pad->port;
		link->when = 0; /* its state is what it is now, not what its last report said */
		port_evdev_sync(link);
		port_evdev_publish(link);
	}
	else
		port_gamepad_disconnect(pad->port);
	close(pad->fd);
	pad->fd = -1;
	free(pad->binds);
	pad->binds = NULL;
	port_evdev_part(pad);
}

/* Reads what a stream has; 0 when it ended or failed. At most
   PORT_EVDEV_READS_PER_WAKE buffers at a time: a stream that never runs dry (a
   pipe whose writer never waits) must not keep the lock, which the search,
   port_evdev_attach and the stop of the motors at the program's end all need.
   The thread's next poll comes back to it at once. */
#define PORT_EVDEV_READS_PER_WAKE 16
static int port_evdev_read(struct port_evdev_pad *pad)
{
	unsigned char buffer[64 * sizeof(struct input_event)];
	int round;
	for (round = 0; round < PORT_EVDEV_READS_PER_WAKE; round++)
	{
		size_t used = pad->partial_length, offset = 0;
		int older_events = 0;
		ssize_t count;
		memcpy(buffer, pad->partial, used);
		count = read(pad->fd, buffer + used, sizeof(buffer) - used);
		if (count < 0)
			return errno == EAGAIN || errno == EINTR;
		if (count == 0)
			return 0;
		used += (size_t)count;
		while (used - offset >= sizeof(struct input_event))
		{
			struct input_event event;
			memcpy(&event, buffer + offset, sizeof(event));
			const int asked = port_evdev_event(pad, &event);
			offset += sizeof(event);
			older_events |= asked && used - offset >= sizeof(event);
		}
		if (older_events)
		{
			/* The first report after lost events made port_evdev_event call port_evdev_sync partway through this buffer.
			   A key query discards queued key events in the kernel, but events here may predate the reply.
			   Sync again after processing the last event in the buffer. */
			port_evdev_sync(pad);
			port_evdev_publish(pad);
		}
		pad->partial_length = used - offset;
		memcpy(pad->partial, buffer + offset, pad->partial_length);
	}
	return 1;
}

/* Just before the game reads a port: takes what the pad's stream has now, or
   those of its two halves. The game does not wait if the lock is busy.
   The backend's thread also takes it to check and add devices, identify
   copies and send the motors their speeds. Sending the speeds can take a while. */
static void PORT_HOST_CALL port_evdev_before_read(int port)
{
	int i;
	if (pthread_mutex_trylock(&port_evdev_lock) != 0)
		return;
	for (i = 0; i < PORT_EVDEV_MAX; i++)
	{
		struct port_evdev_pad *pad = &port_evdev_pads[i];
		if (pad->fd >= 0 && pad->port == port && !port_evdev_read(pad))
			port_evdev_remove(pad);
	}
	pthread_mutex_unlock(&port_evdev_lock);
}

/* ---- the thread ---- */

/* The watch and the periodic search use the same folder (gamepad_evdev_search.c). */
extern const char *port_evdev_folder(void);

/* A watch on the devices' folder tells of new entries and changes to their
   rights (the desktop may grant access after the entry appears). Returns -1
   without a watch, leaving only the periodic search if enabled. */
static int port_evdev_watch(void)
{
	const char *folder = port_evdev_folder();
	int watch = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
	if (watch >= 0 && inotify_add_watch(watch, folder, IN_CREATE | IN_MOVED_TO | IN_ATTRIB) < 0)
	{
		close(watch);
		watch = -1;
	}
	return watch;
}

/* The thread's longest wait for an event: while a gamepad takes rumble, while a
   program's pad may turn out to be a copy, and with only new devices to look for */
#define PORT_EVDEV_RUMBLE_TICK_MS 8
#define PORT_EVDEV_COPY_TICK_MS 20
#define PORT_EVDEV_IDLE_TICK_MS 250
#define PORT_EVDEV_SEARCH_MS 1000 /* interval between scans without a folder event */

/* The wake pipe and folder watch come first. poll ignores a missing watch
   (fd -1). From PORT_EVDEV_POLL_PADS on, place[i] indexes the gamepad
   in port_evdev_pads whose descriptor is in fds[i]. */
enum { PORT_EVDEV_POLL_WAKE, PORT_EVDEV_POLL_WATCH, PORT_EVDEV_POLL_PADS };

struct port_evdev_poll_list
{
	struct pollfd fds[PORT_EVDEV_POLL_PADS + PORT_EVDEV_MAX];
	int place[PORT_EVDEV_POLL_PADS + PORT_EVDEV_MAX];
	int count;
	int rumble; /* one of the gamepads takes rumble */
	int copies; /* one waits to be known as another's copy, or not */
};

/* Collect the descriptors to poll and the flags that determine how long to wait. */
static void port_evdev_list(struct port_evdev_poll_list *list, int watch)
{
	int i;
	list->fds[PORT_EVDEV_POLL_WAKE].fd = port_evdev_wake[0];
	list->fds[PORT_EVDEV_POLL_WATCH].fd = watch;
	list->fds[PORT_EVDEV_POLL_WATCH].revents = 0;
	list->count = PORT_EVDEV_POLL_PADS;
	list->rumble = 0;
	pthread_mutex_lock(&port_evdev_lock);
	list->copies = port_evdev_settle(); /* after every pad's events */
	for (i = 0; i < PORT_EVDEV_MAX; i++)
		if (port_evdev_pads[i].fd >= 0)
		{
			list->fds[list->count].fd = port_evdev_pads[i].fd;
			list->place[list->count++] = i;
			list->rumble |= port_evdev_pads[i].rumble;
		}
	pthread_mutex_unlock(&port_evdev_lock);
	for (i = 0; i < list->count; i++)
		list->fds[i].events = POLLIN;
}

/* the events of every gamepad that has some; one whose stream ended goes */
static void port_evdev_read_all(const struct port_evdev_poll_list *list)
{
	int i;
	pthread_mutex_lock(&port_evdev_lock);
	for (i = PORT_EVDEV_POLL_PADS; i < list->count; i++)
	{
		struct port_evdev_pad *pad = &port_evdev_pads[list->place[i]];
		if (list->fds[i].revents && pad->fd == list->fds[i].fd && !port_evdev_read(pad))
			port_evdev_remove(pad);
	}
	pthread_mutex_unlock(&port_evdev_lock);
}

/* what waits in a pipe or a watch, read and forgotten */
static void port_evdev_drain(int fd)
{
	char drain[4096] __attribute__((aligned(__alignof__(struct inotify_event))));
	while (read(fd, drain, sizeof(drain)) > 0)
		;
}

#ifdef PORT_APP
/* at the end of the app: the wake pipe, which elsewhere stays until the process
   ends, and the gamepads */
static void port_evdev_close(void)
{
	int i;
	pthread_mutex_lock(&port_evdev_lock);
	close(port_evdev_wake[0]);
	close(port_evdev_wake[1]);
	port_evdev_wake[0] = port_evdev_wake[1] = -1;
	for (i = 0; i < PORT_EVDEV_MAX; i++)
		if (port_evdev_pads[i].fd >= 0)
			port_evdev_remove(&port_evdev_pads[i]);
	pthread_mutex_unlock(&port_evdev_lock);
}
#endif

static void *port_evdev_thread(void *unused)
{
	struct port_evdev_poll_list list;
	long long searched = 0;
	const int watch = port_evdev_watch();
	(void)unused;
	port_host_fault_stack(); /* try to make stack overflows here reportable too */
	for (;;)
	{
		const long long now = port_monotonic_ms();
		if (now - searched >= PORT_EVDEV_SEARCH_MS)
		{
			port_evdev_search();
			searched = now;
		}
		port_evdev_list(&list, watch);
		if (list.rumble)
			port_evdev_send_rumble();
#ifdef PORT_APP
		if (port_app_finishing())
		{
			if (watch >= 0)
				close(watch);
			port_evdev_close();
			break;
		}
#endif
		if (poll(list.fds, (nfds_t)list.count, list.rumble ? PORT_EVDEV_RUMBLE_TICK_MS : list.copies ? PORT_EVDEV_COPY_TICK_MS :
			PORT_EVDEV_IDLE_TICK_MS) <= 0)
			continue;
		if (list.fds[PORT_EVDEV_POLL_WAKE].revents)
			port_evdev_drain(port_evdev_wake[0]);
		if (list.fds[PORT_EVDEV_POLL_WATCH].revents)
		{
			port_evdev_drain(watch);
			searched = now - PORT_EVDEV_SEARCH_MS; /* a search at once */
		}
		port_evdev_read_all(&list);
	}
	return NULL;
}
