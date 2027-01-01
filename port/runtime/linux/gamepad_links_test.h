/* Part of input_test_search.py on 64-bit Linux.

   I keep my player when I plug in or pull out the cable. A press on the link
   that plays counts once and a release sticks, even if the other link keeps
   repeating a report. Rumble follows me, and a failed stop gets another try.
   My friend's identical pad stays theirs. Two pads without numbers still work.

   A step opens or closes a link, makes it report Start down or up, repeats
   its last report, lets it fall silent or looks for pads again. A motor step
   requests a speed and lets the pad accept or refuse the write. The clock,
   kernel and HID calls stand in for hardware. input_test_sources.h supplies
   the real drivers, game calls, samples and reset between orders. */
#define _GNU_SOURCE
#include <fcntl.h>
#include <pthread.h>
#include <unistd.h>
#include <setjmp.h>
#include <sys/ioctl.h>

static int answer(int fd, unsigned long request, void *data);
static int effect(int fd, const void *data, int size);
#define ioctl answer
#define fcntl(...) (O_RDWR | O_NONBLOCK)
static int close_pad(int fd) { return 0; }
#define close close_pad
#define write effect
#define pthread_once(a,b) ((void)(a), (void)(b))
#define pthread_create(t,a,f,p) ((void)(t), (void)(f), 0)
#include "../input_test_sources.h"
#include "../gamepad_evdev_maps.c"
#include "../gamepad_evdev_rumble.c"
#include "../gamepad_evdev_search.c"

/* Even paths are Bluetooth, odd paths USB. The first four paths belong
   to two numbered pads. The last two have no usable number. */
static int motor[6], refuses, writes;
static const char *serial_text;
static int failed_read, four, one_number;
static struct port_evdev_pad *events[6];

static int answer(int fd, unsigned long request, void *data)
{
	if (request == EVIOCGID)
		*(struct input_id *)data = (struct input_id){fd % 2 ? BUS_USB : BUS_BLUETOOTH, 0x054c, 0x0ce6, 1};
	else if (request == EVIOCGUNIQ(127) && fd != 5)
		sprintf(data, "02:00:5e:ab:cd:%02x", one_number ? 1 : fd < 4 ? fd / 2 + 1 : 0);
	else if (request == EVIOCGBIT(EV_FF, FF_MAX / 8 + 1))
		((unsigned char *)data)[FF_RUMBLE / 8] |= 1 << (FF_RUMBLE % 8);
	else if (request == EVIOCSFF)
		((struct ff_effect *)data)->id = 1;
	else
		return -1;
	return 0;
}

static int effect(int fd, const void *data, int size)
{
	if (size == sizeof(struct input_event))
		motor[fd] = ((const struct input_event *)data)->value;
	return size;
}

static void *open_pad(const unsigned short *path, unsigned long access, unsigned long share, void *security,
	unsigned long disposition, unsigned long flags, void *file)
{
	return &motor[*path - 'A'];
}

static unsigned char describe(void *file, void **data)
{
	*data = file;
	return 1;
}

static long sizes(void *data, unsigned short *length)
{
	int wired = ((int *)data - motor) % 2;
	length[2] = wired ? 64 : 78;
	length[3] = wired ? 48 : 78;
	return PORT_REPORT_FINE;
}

static unsigned char serial(void *file, void *data, unsigned long bytes)
{
	const int id = (int *)file - motor;
	const char *digits = serial_text ? serial_text : id == 0 ? "02005eAbCD01" : id == 2 ? "02005eAbCD02" : "000000000000";
	assert(bytes >= (strlen(digits) + 1) * sizeof(unsigned short));
	for (size_t i = 0; i <= strlen(digits); i++)
		((unsigned short *)data)[i] = digits[i];
	return !failed_read;
}

static unsigned char feature(void *file, void *data, unsigned long bytes)
{
	const int id = (int *)file - motor;
	unsigned char *report = data;
	assert(report[0] == (four ? 0x12 : 9) && bytes == 64);
	if (id < 4)
		memcpy(report + 1, (unsigned char[]){one_number ? 1 : id / 2 + 1, 0xcd, 0xab, 0x5e, 0, 2}, 6);
	return !failed_read;
}

static long value_of_use(int kind, unsigned short page, unsigned short group, unsigned short use, unsigned long *value,
	void *data, const char *report, unsigned long length)
{
	*value = use == 0x39 ? 8 : use == 0x33 ? 0 : use == 0x34 ? (pressed ? 255 : 0) : 128;
	return PORT_REPORT_FINE;
}

static long buttons_down(int kind, unsigned short page, unsigned short group, unsigned short *uses, unsigned long *count,
	void *data, const char *report, unsigned long length)
{
	uses[0] = 10;
	*count = pressed;
	return PORT_REPORT_FINE;
}

static int send_speed(void *file, const void *data, unsigned long size, unsigned long *put, void *overlapped)
{
	const unsigned char *bytes = data;
	writes++;
	if (refuses)
		return 0;
	*(int *)file = bytes[bytes[0] == 0x31 ? 6 : 4];
	return 1;
}

static struct port_report_pad *hid(int id)
{
	struct port_report_pad *p = port_report_place_by_id(id);
	return p && p->open ? p : NULL;
}

/* Start the real HID reader on this thread and jump out at its first read.
   No locks are held here. Later, step_link calls sample for a report. */
static jmp_buf reading;
static int await_report(void *file, void *bytes, unsigned long length, unsigned long *got, void *pending)
{
	longjmp(reading, 1);
}

static int end_file(void *file) { return 1; }
static unsigned char forget(void *data) { return 1; }

static void arrive(int id)
{
	if (driver == 'E')
	{
		struct stat status = {.st_rdev = id + 1};
		if (!port_evdev_known(&status))
		{
			events[id] = port_evdev_free_entry();
			if (port_evdev_add(id, id + 1, 0) == -1)
				events[id] = NULL;
		}
	}
	else
	{
		struct port_host_pad found = {.model = PORT_PSPAD_PS5, .name = {'A' + id}};
		struct port_report_pad *p = port_report_new(&found, &port_playstation_kind, 0);
		if (p)
		{
			assert(port_report_open(p) == 1);
			if (!setjmp(reading))
				port_report_thread(p);
		}
	}
}

#define EXPOSE __attribute__((visibility("default")))
EXPOSE void start_links(int source, int full)
{
	JNI(reset)(NULL, NULL, source, 0, 0);
	port_input_seated = 1;
	port_evdev_running = 1;
	port_evdev_wake[1] = 99;
	memset(events, 0, sizeof(events));
	memset(motor, 0, sizeof(motor));
	refuses = writes = 0;
	port_report_calls.read = await_report;
	port_report_calls.close = end_file;
	port_report_calls.forget = forget;
	port_report_calls.value = value_of_use;
	port_report_calls.buttons = buttons_down;
	port_report_calls.serial = serial;
	port_report_calls.feature = feature;
	port_report_calls.open = open_pad;
	port_report_calls.describe = describe;
	port_report_calls.sizes = sizes;
	port_report_calls.write = send_speed;
	for (int i = 4 - full; i < 4; i++)
		port_gamepad_connect(i);
}

static void sample(int id)
{
	if (driver == 'E')
		kernel_sample(events[id]);
	else if (!(id % 2))
		report_sample(hid(id));
	else
	{
		struct port_report_pad *p = hid(id);
		unsigned char report[64] = {1};
		struct port_report_state state;
		assert(p->kind->read(p, report, sizeof(report), &state) == PORT_REPORT_READ);
		port_report_heard(p, report[0]);
		p->spoke = 1;
		port_report_take(p, &state);
	}
}

EXPOSE void step_link(int id, int step, int down)
{
	search_time += PORT_INPUT_PICTURE_60;
	pressed = down;
	if (step == 'i' || step == 's')
	{
		arrive(id);
		return;
	}
	if (step == 'o')
	{
		if (driver == 'E')
		{
			port_evdev_remove(events[id]);
			events[id] = NULL;
		}
		else
			port_report_close(hid(id));
		motor[id] = 0;
	}
	else if (step == 'q')
	{
		if (driver == 'E')
		{
			search_time += 2100000000;
			return;
		}
		for (int i = 0; i < 10; i++)
		{
			for (int j = 0; j < 6; j++)
				if (j != id && hid(j) && hid(j)->spoke && !hid(j)->silent)
				{
					port_report_heard(hid(j), j % 2 ? 1 : 0x31);
					hid(j)->reported = port_monotonic_ms();
				}
			port_report_pads_send();
			search_time += 250000000;
		}
	}
	else
		sample(id);
}

/* Observe insertions and removals before the game's read consumes them.
   Keep a motor running on each player, so the destination is observable. */
EXPOSE int observe(unsigned char *key, int *ports, int *buttons, int *motors)
{
	int changed = port_gamepad_insertions | port_gamepad_removals;
	for (int i = 0; i < 4; i++)
	{
		buttons[i] = JNI(read)(NULL, NULL, i);
		port_gamepads[i].rumble_left = 0xff00;
		key[i] = driver == 'E' ? port_evdev_last[i].who.number[16] : port_report_pads[i].name[0];
	}
	if (driver == 'E')
		port_evdev_send_rumble();
	else
		port_report_pads_send();
	for (int i = 0; i < 6; i++)
	{
		struct port_report_pad *p = hid(i);
		ports[i] = driver == 'E' ? (events[i] ? events[i]->port : -1) : p ? p->port : -1;
		motors[i] = motor[i];
		key[4 + i] = driver == 'E' ? (events[i] ? 1 + events[i] - port_evdev_pads : 0) :
			port_report_pads[i].last_port + 1;
	}
	return changed;
}

EXPOSE int try_speed(int speed, int fail, int delay)
{
	search_time += (uint64_t)delay * 1000000;
	pressed = 0;
	report_sample(hid(0));
	port_gamepads[0].rumble_left = speed << 8;
	refuses = fail;
	writes = 0;
	port_report_pads_send();
	return motor[0] | writes << 8;
}

EXPOSE void check_numbers(void)
{
	const uint64_t wanted = 0x02005eabcd01ull;
	struct port_report_pad pad = {.kind = &port_playstation_kind, .model = PORT_PSPAD_PS5, .length = 78, .file = motor};
	start_links('H', 0);
	assert(port_report_number(&pad) == wanted);
	serial_text = "02005eAbCD0";
	assert(!port_report_number(&pad));
	serial_text = "02005eAbCD012";
	assert(!port_report_number(&pad));
	serial_text = "02005eAbCG01";
	assert(!port_report_number(&pad));
	serial_text = NULL;
	failed_read = 1;
	assert(!port_report_number(&pad));
	pad.length = 64;
	pad.file = motor + 1;
	assert(!port_report_number(&pad));
	failed_read = 0;
	assert(port_report_number(&pad) == wanted);
	four = 1;
	pad.model = 0x054c09cc;
	assert(port_report_number(&pad) == wanted);
	four = 0;

	pad = (struct port_report_pad){.kind = &port_switch_kind, .model = 0x057e2009, .length = 64, .file = motor,
		.out_length = 49, .begun = {.step = PORT_SWITCH_STAY, .tries = 1, .sent_at = 1}};
	assert(port_report_number(&pad) == wanted);
	pad.out_length = 64;
	assert(!port_report_number(&pad));
	unsigned char command[64] = {0}, reply[64] = {0x21, [14] = 2, [19] = 2, 0, 0x5e, 0xab, 0xcd, 1};
	struct port_report_state state;
	unsigned char early[12] = {0x3f};
	assert(port_switch_read(&pad, early, sizeof(early), &state) == PORT_REPORT_NOTHING);
	assert(port_switch_begin(&pad, -1, 1000, command) == 64 && command[10] == 2);
	port_switch_read(&pad, reply, sizeof(reply), &state);
	assert(!pad.number);
	reply[13] = 0x80;
	port_switch_read(&pad, reply, 24, &state);
	assert(!pad.number);
	port_switch_read(&pad, reply, sizeof(reply), &state);
	assert(pad.number == wanted);
	pad.number = 0;
	memset(reply + 19, 0, 6);
	port_switch_read(&pad, reply, sizeof(reply), &state);
	assert(!pad.number);
	pad.begun.answered = 0;
	pad.begun.tries = PORT_SWITCH_TRIES;
	assert(port_switch_begin(&pad, -1, 5000, command) == 64 && command[10] == 0x10);
	assert(port_switch_read(&pad, early, sizeof(early), &state) == PORT_REPORT_READ);

	start_links('E', 0);
	arrive(0);
	struct port_evdev_identity other = events[0]->who;
	other.id.bustype = BUS_USB;
	assert(port_evdev_link(&other) == events[0]);
	other.id.product++;
	assert(!port_evdev_link(&other));
	other.id.product--;
	other.id.vendor++;
	assert(!port_evdev_link(&other));
	other.id.vendor--;
	strcpy(other.number, "00:00:00:00:00:00");
	strcpy(events[0]->who.number, other.number);
	assert(!port_evdev_link(&other));
}

/* Some makers give all their pads one number. Two of them on cables are two players.
   On HID the second keeps its place when both are pulled out and it comes back first. */
EXPOSE void check_one_number(int source)
{
	start_links(source, 0);
	one_number = 1;
	step_link(1, 'i', 0);
	step_link(1, 'r', 0);
	step_link(3, 'i', 0);
	step_link(3, 'r', 0);
	assert(source == 'E' ? events[1]->port == 0 && events[3]->port == 1 : hid(1)->port == 0 && hid(3)->port == 1);
	if (source == 'H')
	{
		step_link(1, 'o', 0);
		step_link(3, 'o', 0);
		step_link(3, 'i', 0);
		step_link(3, 'r', 0);
		assert(hid(3)->port == 1);
	}
	one_number = 0;
}

/* A pad on its cable that reports only changes keeps its player while nothing changes. */
EXPOSE void check_quiet_cable(void)
{
	start_links('H', 0);
	step_link(1, 'i', 0);
	step_link(1, 'r', 0);
	step_link(1, 'q', 0);
	assert(hid(1)->port == 0 && !port_gamepad_removals);
}

EXPOSE void check_pending_stop(void)
{
	start_links('H', 0);
	step_link(0, 'i', 0);
	assert(try_speed(1, 0, 8) == 257);
	assert(try_speed(2, 1, 8) == 257);
	assert(try_speed(2, 1, 8) == 257);
	/* After two refused writes, simulate a pending stop that failed. */
	struct port_report_pad *pad = hid(0);
	pad->sent_before = pad->sent;
	pad->sent = 0;
	pad->waits = pad->waits_motors = 1;
	pad->pending_write.status = 1;
	assert(try_speed(0, 0, 8) == 256);
}
