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
static int failed_read, four, one_number, busy;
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
	return busy ? PORT_INVALID_HANDLE : &motor[*path - 'A'];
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
	write_error = refuses == 2 ? PORT_REPORT_PENDING : 0;
	if (write_error)
		((struct port_report_overlapped *)overlapped)->status = 1;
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
	if (source == 'H')
	{
		JNI(reset)(NULL, NULL, 'X', 0, 0);
		port_report_pads_beside(0, 0);
	}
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
		ports[i] = driver == 'E' ? (events[i] ? events[i]->port : -1) : p ? port_report_port(p) : -1;
		motors[i] = motor[i];
		key[4 + i] = driver == 'E' ? (events[i] ? 1 + events[i] - port_evdev_pads : 0) :
			port_report_pads[i].player ? port_report_pads[i].player->port + 1 : 0;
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
	assert(source == 'E' ? events[1]->port == 0 && events[3]->port == 1 :
		port_report_port(hid(1)) == 0 && port_report_port(hid(3)) == 1);
	if (source == 'H')
	{
		step_link(1, 'o', 0);
		step_link(3, 'o', 0);
		step_link(3, 'i', 0);
		step_link(3, 'r', 0);
		assert(port_report_port(hid(3)) == 1);
	}
	else
	{
		/* One switches to radio before the other leaves. */
		step_link(0, 'i', 0);
		step_link(0, 'r', 0);
		assert(events[0]->port == 0 && events[3]->port == 1);
		step_link(3, 'o', 0);
		assert(events[0]->port == 0 && !port_gamepad_connected(1));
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
	assert(port_report_port(hid(1)) == 0 && !port_gamepad_removals);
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

	/* Three stops fail after the system has taken each write. The rest
	   starts when the sender learns of the last failure. */
	assert(try_speed(1, 0, 8) == 257);
	for (int i = 0; i < 3; i++)
		assert(try_speed(0, 2, 8) == 257);
	assert(try_speed(0, 0, 8) == 1);
	assert(try_speed(0, 0, 2999) == 1);
	assert(try_speed(0, 0, 1) == 256);
}

EXPOSE void check_film_keys(int shared, int wheel)
{
	JNI(reset)(NULL, NULL, 'E', 1, shared);
	if (shared)
		device(0, 1, 0);
	port_gamepad_film(1);
	for (int frame = 0; frame < 12; frame++)
	{
		assert(JNI(read)(NULL, NULL, 0) == 0);
		search_time += 100000000;
	}
	unsigned forgotten = port_gamepad_forgotten();
	if (shared)
		device(0, 0, 0);
	else
	{
		port_window_on_focus(0);
		port_window_on_focus(1);
	}
	if (wheel)
		port_window_on_wheel(1);
	else
	{
		port_window_on_key(41, 1);
		port_window_on_key(41, 0);
	}
	JNI(frame)(NULL, NULL, 16, 1);
	int buttons = JNI(read)(NULL, NULL, 0);
	assert(wheel ? port_input_given[0][0].bAnalogButtons[PORT_ANALOG_Y] : buttons == 1);
	assert(port_gamepad_forgotten() == forgotten);
	port_gamepad_film(0);
}

EXPOSE void check_opening(int first, int analog, int held, int gap_ms, int opens)
{
	JNI(reset)(NULL, NULL, 'E', 0, 0);
	int pad = !first, keyboard = first;
	BYTE buttons[8] = {0};
	port_gamepad_connect(keyboard);
	port_gamepad_lend(keyboard, 0, buttons, 0, 0, 0, 0);
	port_gamepad_connect(pad);
	port_gamepad_device(pad);
	assert(!JNI(read)(NULL, NULL, 0) && !JNI(read)(NULL, NULL, 1));
	buttons[0] = analog ? 255 : 0;
	port_gamepad_set_state(pad, analog ? 0 : PORT_PAD_START, buttons, 0, 0, 0, 0);
	search_time += 50000000;
	buttons[0] = 0;
	if (!held)
		port_gamepad_set_state(pad, 0, buttons, 0, 0, 0, 0);
	search_time += (gap_ms - 50) * 1000000;
	assert(JNI(read)(NULL, NULL, 0) == (opens ? (analog ? 8 : 1) : 0));
	assert(!JNI(read)(NULL, NULL, 1));
	if (!opens)
	{
		port_gamepad_lend(keyboard, PORT_PAD_START, buttons, 0, 0, 0, 0);
		assert(JNI(read)(NULL, NULL, 0) == 1);
	}
	assert(port_gamepad_seat(opens ? pad : keyboard) == 0);
}

EXPOSE void check_unplugged_buttons(void)
{
	char down[100];
	check_opening(0, 1, 1, 1001, 1);
	BYTE buttons[8] = {0};
	port_gamepad_set_state(1, PORT_PAD_START, buttons, 0, 0, 0, 0);
	assert(JNI(read)(NULL, NULL, 0) == 1);
	assert(port_gamepad_down(down, sizeof(down)) == 2);
	port_gamepad_disconnect(1);
	assert(JNI(read)(NULL, NULL, 0) == -1);
	assert(!port_gamepad_down(down, sizeof(down)) && !*down);
}

EXPOSE void check_returning_link(int xbox)
{
	start_links('H', 0);
	step_link(0, 'i', 0);
	step_link(0, 'r', 0);
	assert(port_report_port(hid(0)) == 0);
	if (!xbox)
	{
		step_link(0, 'o', 0);
		port_gamepad_connect(0);
	}
	step_link(1, 'i', 0);
	step_link(1, 'r', 0);
	int seat = port_report_port(hid(1));
	assert(seat == !xbox);
	if (xbox)
	{
		step_link(0, 'o', 0);
		port_gamepad_connect(1);
		port_report_pads_beside(1, port_monotonic_ms());
	}
	step_link(1, 'o', 0);
	if (!xbox)
		port_gamepad_disconnect(0);
	step_link(1, 'i', 0);
	step_link(1, 'r', 0);
	assert(port_report_port(hid(1)) == seat && !hid(1)->told_out);
	port_report_pads_beside(0, 0);
}

static char messages[4096];

static void record_messages(void)
{
	messages[0] = 0;
	pad_log = fmemopen(messages, sizeof(messages), "w");
	assert(pad_log);
}

static void end_messages(void)
{
	assert(!fclose(pad_log));
	pad_log = NULL;
}

EXPOSE void check_quiet_radio(int cable, int xbox)
{
	start_links('H', 0);
	port_report_pads_beside(xbox, port_monotonic_ms());
	step_link(0, 'i', 0);
	step_link(0, 'r', 0);
	assert(port_report_port(hid(0)) == (xbox ? -1 : 0));
	if (cable)
	{
		step_link(1, 'i', 0);
		step_link(1, 'r', 0);
	}
	record_messages();
	step_link(0, 'q', 0);
	end_messages();
	assert(hid(0)->silent && port_gamepad_connected(0) == cable);
	assert(!!strstr(messages, "nothing comes from") == (!cable && !xbox));
	port_report_pads_beside(0, 0);
}

/* The virtual pad is already in use when the real one wakes up. */
static void start_virtual(int halves)
{
	start_links('E', 0);
	if (halves)
		device(2, 1, 0);
	events[4] = port_evdev_free_entry();
	assert(port_evdev_add(4, 5, 1) == 0);
	step_link(4, 'r', 1);
	step_link(4, 'r', 0);
}

static struct port_evdev_pad *playing_copy(int halves)
{
	start_virtual(halves);
	search_time += 200000000;
	assert(!port_evdev_settle());
	if (halves)
	{
		device(3, 1, 0);
		return &port_evdev_pads[3];
	}
	arrive(0);
	return events[0];
}

static void push_stick(struct port_evdev_pad *real)
{
	struct input_event push = {.type = EV_ABS, .code = ABS_X, .value = 25000};
	port_evdev_event(real, &push);
	kernel_sample(real);
	push.value = 0;
	port_evdev_event(real, &push);
}

static void copy_press(struct port_evdev_pad *real, int stick_ms, int delay_ms, int cable)
{
	search_time += 200000000;
	if (stick_ms < 0)
	{
		push_stick(real);
		search_time += -stick_ms * 1000000;
	}
	pressed = 1;
	kernel_sample(real);
	if (cable)
		kernel_sample(events[1]);
	if (stick_ms > 0)
	{
		search_time += stick_ms * 1000000;
		push_stick(real);
		delay_ms -= stick_ms;
	}
	search_time += delay_ms * 1000000;
	kernel_sample(events[4]);
	pressed = 0;
	kernel_sample(real);
	kernel_sample(events[4]);
}

EXPOSE void check_copy(int halves, int stick_ms, int delay_ms)
{
	struct port_evdev_pad *real = playing_copy(halves);
	assert(real->port == 1);
	for (int i = 0; i < 12; i++)
		copy_press(real, i % 2 ? stick_ms : 0, delay_ms, 0);
	assert(real->port == 0 && !port_gamepad_connected(1));
	if (halves)
		assert(real->other_half->port == 0);
}

EXPOSE void check_pending_copy(int halves, int replace)
{
	if (replace)
	{
		struct port_evdev_pad *real = playing_copy(halves);
		assert(real->port == 1);
		step_link(4, 'd', 1);
		step_link(4, 'u', 0);
		if (halves)
			port_evdev_remove(&port_evdev_pads[2]);
		else
			step_link(0, 'o', 0);
	}
	else
		start_virtual(halves);
	if (halves)
		device(replace ? 2 : 3, 1, replace);
	else
		arrive(0);
	struct port_evdev_pad *real = halves ? &port_evdev_pads[3] : events[0];
	search_time += 200000000;
	assert(!port_evdev_settle());
	for (int i = 0; i < 12; i++)
		copy_press(real, 0, 5, 0);
	assert(real->port == 0 && !port_gamepad_connected(1));
}

EXPOSE void check_new_player(void)
{
	struct port_evdev_pad *real = playing_copy(0);
	for (int i = 0; i < 11; i++)
		copy_press(real, 0, 5, 0);
	step_link(0, 'o', 0);
	arrive(2);
	assert(events[2] == real);
	copy_press(events[2], 0, 5, 0);
	assert(events[4]->port == 0 && events[2]->port == 1);
}

/* The copy presses alone before the replacement (0), with it (1), or
   alone just after it joins, while the previous pair's press is recent (2). */
EXPOSE void check_split_copy(int side, int rejoin)
{
	struct port_evdev_pad *right = playing_copy(1), *copy = events[4];
	for (int i = 0; i < 11; i++)
		copy_press(right, 0, 5, 0);
	assert(copy->like == right && copy->shares == 11 && copy->port == 0 && right->port == 1);
	search_time += 5000000;
	port_evdev_remove(&port_evdev_pads[side]);
	if (!rejoin)
	{
		search_time += 15000000;
		pressed = 1;
		kernel_sample(copy);
		assert(copy->port == 0 && port_evdev_pads[side ^ 1].port < 0 && !port_gamepad_connected(1));
		pressed = 0;
		kernel_sample(copy);
	}
	device(side, 1, 1);
	if (rejoin == 2)
	{
		search_time += 15000000;
		pressed = 1;
		kernel_sample(copy);
		pressed = 0;
		kernel_sample(copy);
		search_time += 200000000;
		assert(!port_evdev_settle());
		for (int i = 0; i < 11; i++)
			copy_press(right, 0, 5, 0);
	}
	copy_press(right, 0, 5, 0);
	assert(copy->port == 0 && right->port == 1 && right->other_half->port == 1);
}

EXPOSE void check_copy_on_cable(int first_out)
{
	struct port_evdev_pad *real = playing_copy(0);
	arrive(1);
	for (int i = 0; i < 12; i++)
		copy_press(real, 0, 5, i == 11);
	assert(events[1]->port == 0 && real->port == -1 && !port_gamepad_connected(1));
	step_link(first_out, 'o', 0);
	assert(events[!first_out]->port == 0 && port_gamepad_connected(0));
	step_link(!first_out, 'o', 0);
	assert(!port_gamepad_connected(0) && !port_gamepad_connected(1));
}

EXPOSE void check_split_pairs(int closed, int reverse)
{
	start_links('H', 0);
	for (int i = 0; i < 4; i++)
	{
		struct port_host_pad half = {.model = i % 2 ? PORT_HOST_JOY_CON_RIGHT : PORT_HOST_JOY_CON_LEFT, .name = {'A' + i}};
		struct port_report_pad *p = port_report_new(&half, &port_joy_con_kind, 0);
		p->open = 1;
		report_sample(p);
	}
	assert(port_report_port(hid(0)) == 0 && port_report_port(hid(2)) == 1);
	port_report_out(hid(1 + reverse), closed);
	record_messages();
	port_report_out(hid(2 - reverse), closed);
	report_sample(hid(0));
	report_sample(hid(3));
	end_messages();
	assert(!hid(0)->other_half && !hid(3)->other_half);
	assert(strstr(messages, "hold L and R"));
	struct port_report_state left = {.analog = {[PORT_ANALOG_WHITE] = 255}};
	struct port_report_state right = {.analog = {[PORT_ANALOG_BLACK] = 255}};
	port_report_take(hid(0), &left);
	port_report_take(hid(3), &right);
	assert(hid(0)->other_half == hid(3) && port_report_port(hid(0)) == 0);
}

static unsigned long xbox_copy(unsigned long number, struct port_winpad_state *s)
{
	s->left_x = 20000;
	return library_read(number, s);
}

static void start_xbox(int port)
{
	start_links('H', 0);
	if (port)
		port_gamepad_connect(0);
	port_winpad_get = xbox_copy;
	windows_sample(0, 1);
	port_report_pads_beside(1, port_monotonic_ms());
	if (port)
		port_gamepad_disconnect(0);
}

static void play_beside_xbox(int path)
{
	step_link(path, 'i', 0);
	step_link(path, 'r', 1);
	search_time += 160000000;
	step_link(path, 'r', 0);
	assert(port_report_port(hid(path)) == 1);
}

static void xbox_links(int cable)
{
	start_xbox(0);
	play_beside_xbox(!cable);
	step_link(cable, 'i', 0);
	step_link(cable, 'r', 0);
	assert(port_report_port(hid(cable)) == 1 && port_report_port(hid(!cable)) == -1);
}

EXPOSE void check_xbox_copy(int cable, int delay, int judge, int center)
{
	xbox_links(cable);
	for (int i = 0; i < 12; i++)
	{
		const int lag = i == 11 ? delay : 10;
		struct port_report_state down = {.buttons = PORT_PAD_START, .stick = {20000}}, up = {0};
		pressed = 1;
		port_winpad_read(0);
		port_report_take(hid(cable), &down);
		if (i == 11 && center)
		{
			port_winpad_get = library_read;
			port_winpad_read(0);
		}
		search_time += lag * 1000000;
		port_report_take(hid(!cable), &down);
		if (i == 11)
			assert(hid(cable)->shared == 11 && hid(!cable)->pressed && hid(!cable)->like == (center || lag > 40 ? -1 : 0));
		search_time += (150 - lag) * 1000000;
		pressed = 0;
		port_winpad_read(0);
		port_report_take(hid(cable), &up);
		if (i == 11)
		{
			assert(port_winpads[0].port == 1);
			search_time += (lag + 100 * judge) * 1000000;
			if (judge)
				port_report_judge_press(hid(!cable));
			else
				port_report_take(hid(!cable), &down);
			assert(port_report_port(hid(!cable)) < 0 && !port_gamepad_connected(0));
		}
		port_report_take(hid(!cable), &up);
		assert(port_report_port(hid(!cable)) < 0);
		search_time += 50000000;
		port_report_take(hid(!cable), &up);
	}
	search_time += 250000000;
	port_report_judge_press(hid(!cable));
	assert(port_winpads[0].port == 1 && !port_gamepad_connected(0));
	assert(!hid(0)->player->apart && !hid(1)->player->apart);
	assert(port_report_port(hid(0)) < 0 && port_report_port(hid(1)) < 0);
	/* A new press the Xbox pad did not make can still bring in a player. */
	step_link(!cable, 'd', 1);
	search_time += 150000000;
	step_link(!cable, 'u', 0);
	assert(port_report_port(hid(!cable)) == 0 && port_winpads[0].port == 1);
	port_report_pads_beside(0, 0);
}

static struct port_report_pad *switch_link(int cable)
{
	struct port_host_pad found = {.model = 0x057e2009, .name = {'A' + cable}};
	struct port_report_pad *pad = port_report_new(&found, &port_switch_kind, 0);
	assert(pad && port_report_open(pad) == !busy);
	if (busy)
		return pad;
	pad->out_length = cable ? 64 : 49;
	pad->number = port_report_number(pad);
	return pad;
}

static void switch_play(struct port_report_pad *pad, int down)
{
	struct port_report_state state;
	unsigned char bytes[64] = {0x30, [4] = down ? 2 : 0, 0, 0xd0, 7, 125, 0xd0, 7, 125};
	pad->begun.step = PORT_SWITCH_OVER;
	assert(port_switch_read(pad, bytes, sizeof(bytes), &state) == PORT_REPORT_READ);
	port_report_heard(pad, bytes[0]);
	pad->spoke = 1;
	port_report_take(pad, &state);
}

static void switch_ready(struct port_report_pad *pad, int down)
{
	if (port_switch_cable(pad))
	{
		struct port_report_state state;
		unsigned char reply[64] = {0x21, [13] = 0x80, 2, [19] = 2, 0, 0x5e, 0xab, 0xcd, 1};
		pad->begun.step = PORT_SWITCH_WHICH;
		assert(port_switch_read(pad, reply, sizeof(reply), &state) == PORT_REPORT_NOTHING);
	}
	assert(pad->number == 0x02005eabcd01ull);
	switch_play(pad, down);
}

EXPOSE void check_switch_restart(int radio_first)
{
	start_links('H', 0);
	struct port_report_pad *usb = switch_link(1);
	unsigned char command[64] = {0};
	usb->begun.speaks = 1;
	for (int i = 0; i < PORT_SWITCH_TRIES; i++)
	{
		assert(port_switch_begin(usb, -1, port_monotonic_ms(), command) == 64 && command[10] == 2);
		search_time += PORT_SWITCH_ANSWER_MS * 1000000;
	}
	assert(port_switch_begin(usb, -1, port_monotonic_ms(), command) == 64 && command[10] == 0x10);
	switch_play(usb, 0);
	assert(!usb->number && port_report_port(usb) == 0);
	step_link(1, 'q', 0);
	assert(usb->begun.step == PORT_SWITCH_GREET && port_report_port(usb) < 0);
	struct port_report_player *first = usb->player;
	if (radio_first)
		switch_ready(switch_link(0), 0);
	switch_ready(usb, 1);
	if (!radio_first)
		switch_ready(switch_link(0), 1);
	assert(port_gamepad_connected(0) && !port_gamepad_connected(1));
	assert(usb->player == hid(0)->player && usb->player->number == usb->number);
	assert(first == usb->player || !first->link[1]);
}

EXPOSE void check_starting_link(int kept)
{
	start_xbox(0);
	struct port_report_state down = {.buttons = PORT_PAD_START, .stick = {20000}}, up = {0};
	struct port_report_pad *usb = switch_link(1);
	switch_ready(usb, 1);
	search_time += 160000000;
	port_report_take(usb, &up);
	assert(usb->player->apart && port_report_port(usb) == 1);
	struct port_report_pad *radio = switch_link(0);
	switch_ready(radio, 0);
	assert(port_report_port(radio) == 1 && port_report_port(usb) < 0);
	port_report_close(usb);
	for (int i = 0; i < 12; i++)
	{
		pressed = 1;
		port_winpad_read(0);
		port_report_take(radio, &down);
		search_time += 100000000;
		if (i == 11)
		{
			busy = kept;
			usb = switch_link(1);
			busy = 0;
			assert(!usb->spoke && !usb->number && usb->player->apart && usb->player->port == 1);
		}
		search_time += 50000000;
		pressed = 0;
		port_winpad_read(0);
		port_report_take(radio, &up);
		search_time += 50000000;
	}
	assert(port_winpads[0].port == 1 && !port_gamepad_connected(0));
	search_time += 300000000;
	if (kept)
		usb = switch_link(1);
	switch_ready(usb, 0);
	assert(port_report_port(usb) < 0 && port_report_port(radio) < 0 && !port_gamepad_connected(0));
	port_report_pads_beside(0, 0);
}

/* Paths 0 and 1 are radio and cable, or left and right. Path 2 is
   the program's copy. A third player holds A throughout the search. */
static void copy_state(int halves, int path, int down)
{
	const int id = 2 * halves + path;
	pressed = down;
	if (driver == 'E')
		kernel_sample(path == 2 ? events[4] : halves ? &port_evdev_pads[id] : events[id]);
	else if (path == 2)
		port_winpad_read(0);
	else
	{
		struct port_report_state state = {.buttons = down ? PORT_PAD_START : 0, .stick = {halves && path ? 0 : 20000}};
		hid(id)->spoke = 1;
		port_report_take(hid(id), &state);
	}
}

static void eleven_matches(int halves, int active)
{
	for (int i = 0; i < 11; i++)
	{
		copy_state(halves, 2, 1);
		copy_state(halves, active, 1);
		search_time += 150000000;
		copy_state(halves, 2, 0);
		copy_state(halves, active, 0);
		if (hid(2 * halves + !active))
			copy_state(halves, !active, 0);
		search_time += 50000000;
	}
	assert(hid(halves ? 2 : active)->shared == 11);
}

EXPOSE void start_comparison(int source, int halves, int active)
{
	if (source == 'E')
	{
		struct port_evdev_pad *real = playing_copy(halves);
		if (!halves)
		{
			arrive(1);
			if (active)
				copy_state(0, 1, 0);
			real = events[active];
		}
		for (int i = 0; i < 11; i++)
			copy_press(real, 0, 5, 0);
		assert(events[4]->shares == 11);
	}
	else
	{
		if (halves)
		{
			start_xbox(0);
			device(2, 1, 0);
			device(3, 1, 0);
			copy_state(1, 0, 0);
			copy_state(1, 1, 1);
			search_time += 160000000;
			copy_state(1, 1, 0);
		}
		else
			xbox_links(active);
		eleven_matches(halves, active);
	}
	port_gamepad_connect(2);
	port_gamepad_device(2);
	port_gamepad_set_state(2, 0, (BYTE[8]){255}, 0, 0, 0, 0);
	search_time += 200000000;
	if (driver == 'H')
		copy_state(halves, 2, 1);
	copy_state(halves, active, 1);
}

EXPOSE void step_comparison(int halves, int path, int step)
{
	const int id = 2 * halves + path;
	search_time += 1000000;
	if (step == 'm' || step == 'w')
	{
		if (step == 'm' && driver == 'E')
		{
			search_time += 15000000;
			if (events[4])
				copy_state(halves, 2, 1);
		}
		else
		{
			search_time += 250000000;
			if (driver == 'E')
				assert(!port_evdev_settle());
			else
				for (int i = 2 * halves; i < 2 * halves + 2; i++)
					if (hid(i))
						port_report_judge_press(hid(i));
		}
	}
	else if (path == 2 && driver == 'H')
	{
		absent = step == 'o';
		windows_sample(0, !absent);
		port_report_pads_beside(!absent, port_monotonic_ms());
		absent = 0;
	}
	else if (path == 2 && step == 'i')
	{
		events[4] = port_evdev_free_entry();
		assert(port_evdev_add(4, 5, 1) == PORT_EVDEV_WAITS);
	}
	else if (path == 2)
	{
		port_evdev_remove(events[4]);
		events[4] = NULL;
	}
	else if (step == 'o')
	{
		if (driver == 'H')
			port_report_close(hid(id));
		else if (halves)
			port_evdev_remove(&port_evdev_pads[id]);
		else
		{
			port_evdev_remove(events[id]);
			events[id] = NULL;
		}
	}
	else if (step == 'i')
	{
		if (halves)
			device(id, 1, 0);
		else
			arrive(id);
	}
	else
		copy_state(halves, path, step == 'd');
}

static void twelfth_press(int halves, int path)
{
	eleven_matches(halves, path);
	copy_state(halves, 2, 1);
	copy_state(halves, path, 1);
	struct port_report_pad *pad = hid(halves ? 2 : path);
	assert(pad->pressed && pad->like == 0);
}

static void only_player(int port, int xbox)
{
	assert(port_winpads[0].port == (xbox ? port : -1));
	int playing = 0;
	for (int i = 0; i < PORT_REPORT_PADS; i++)
		if (port_report_port(&port_report_pads[i]) >= 0)
		{
			assert(!xbox);
			assert(port_report_port(&port_report_pads[i]) == port);
			playing++;
		}
	assert(playing == !xbox);
	for (int i = 0; i < 4; i++)
		assert(port_gamepad_connected(i) == (i == port));
}

/* Finish the comparison on the returning path, then remove the copy.
   A lower free port must not draw the player away. */
static void check_return(int path, int port, int held)
{
	copy_state(0, 2, held);
	assert(port_monotonic_ms() - port_winpads[0].pressed > 40);
	step_link(path, 'r', held);
	search_time += 150000000;
	sample(path);
	only_player(port, 1);
	step_comparison(0, 2, 'o');
	step_link(path, 'r', held);
	only_player(port, 0);
	assert(port_report_port(hid(path)) == port);
	assert(JNI(read)(NULL, NULL, port) == (held ? 3 : 0));
}

/* Force the next new path to reuse the first path's table slot. */
static void fill_paths(void)
{
	for (int i = 1; i < PORT_REPORT_PADS; i++)
	{
		struct port_host_pad other = {.model = PORT_PSPAD_PS5, .name = {'K' + i}};
		assert(port_report_new(&other, &port_playstation_kind, 0) == port_report_pads + i);
	}
}

EXPOSE void check_first_link(int cable, int during, int leave, int held)
{
	start_xbox(0);
	play_beside_xbox(!cable);
	twelfth_press(0, !cable);
	if (during)
		arrive(cable);
	search_time += 150000000;
	copy_state(0, !cable, 1);
	only_player(1, 1);
	if (leave)
		step_link(!cable, 'o', 0);
	if (leave == 2)
		fill_paths();
	if (!during)
		arrive(cable);
	check_return(cable, 1, held);
}

EXPOSE void check_xbox_first(int port, int held, int silent, int missing_first, int missing_next)
{
	start_xbox(port);
	failed_read = missing_first;
	arrive(0);
	failed_read = 0;
	step_link(0, 'r', 0);
	only_player(port, 1);
	twelfth_press(0, 0);
	search_time += 150000000;
	copy_state(0, 0, 1);
	only_player(port, 1);
	if (silent)
	{
		step_link(0, 'q', 0);
		assert(hid(0)->silent);
	}
	else
	{
		step_link(0, 'o', 0);
		failed_read = missing_next;
		arrive(0);
		failed_read = 0;
	}
	check_return(0, port, held);
}

EXPOSE void check_xbox_pair(int port, int side)
{
	start_xbox(port);
	device(2, 1, 0);
	device(3, 1, 0);
	copy_state(1, 0, 0);
	only_player(port, 1);
	twelfth_press(1, 1);
	search_time += 150000000;
	copy_state(1, 1, 1);
	device(side, 0, 0);
	device(side, 1, 0);
	copy_state(1, 1, 1);
	search_time += 150000000;
	copy_state(1, 1, 1);
	only_player(port, 1);
	step_comparison(1, 2, 'o');
	copy_state(1, 1, 1);
	only_player(port, 0);
}

/* A second cable with the same serial, or the same path with a different
   serial, can still bring in another player. */
EXPOSE void check_other_player(int cable, int held)
{
	start_xbox(0);
	play_beside_xbox(cable);
	twelfth_press(0, cable);
	search_time += 150000000;
	copy_state(0, cable, 1);
	only_player(1, 1);
	if (!cable)
		step_link(0, 'o', 0);
	one_number = 1;
	serial_text = "02005eAbCD02";
	const int other = cable ? 3 : 0;
	arrive(other);
	serial_text = NULL;
	one_number = 0;
	step_link(other, 'r', 1);
	search_time += 150000000;
	step_link(other, 'r', 0);
	assert(port_report_port(hid(other)) == 0 && port_winpads[0].port == 1);
	if (!cable)
	{
		step_link(other, 'o', 0);
		arrive(1);
		check_return(1, 1, held);
	}
}

EXPOSE void check_replaced_path(int evict)
{
	start_links('H', 0);
	port_gamepad_connect(0);
	arrive(0);
	sample(0);
	assert(port_report_port(hid(0)) == 1);
	step_link(0, 'o', 0);
	port_gamepad_disconnect(0);
	if (evict)
		fill_paths();
	const int other = evict ? 2 : 0;
	serial_text = "02005eAbCD02";
	arrive(other);
	serial_text = NULL;
	sample(other);
	assert(port_report_port(hid(other)) == 0);
	step_link(other, 'o', 0);
	arrive(1);
	sample(1);
	assert(port_report_port(hid(1)) == 1 && !port_gamepad_connected(0));
}

EXPOSE void check_three_links(int first, int second, int third, int judge, int leave, int held)
{
	const int order[] = {first, second, third};
	start_xbox(0);
	one_number = 1;
	/* Reserve the three table slots without a single state report. */
	for (int i = 0; i < 3; i++)
	{
		arrive(order[i]);
		assert(hid(order[i]) == port_report_pads + i);
		step_link(order[i], 'o', 0);
	}
	play_beside_xbox(1);
	arrive(0);
	step_link(0, 'r', 0);
	assert(port_report_port(hid(0)) == 1);
	step_link(1, 'o', 0);
	twelfth_press(0, 0);
	const uint64_t start = search_time;
	arrive(3);
	step_link(3, 'r', 1);
	assert(port_report_port(hid(3)) == 1 && port_report_port(hid(0)) < 0);
	search_time = start + (judge ? 250 : 150) * 1000000;
	if (judge)
		port_report_judge_press(hid(0));
	else
		copy_state(0, 0, 1);
	only_player(1, 1);
	step_link(3, 'o', 0);
	if (leave)
		step_link(0, 'o', 0);
	arrive(1);
	check_return(1, 1, held);
	one_number = 0;
}

EXPOSE int comparison_ports(int halves, int *ports)
{
	for (int i = 0; i < 2; i++)
	{
		const int id = 2 * halves + i;
		if (driver == 'E')
		{
			struct port_evdev_pad *pad = halves ? &port_evdev_pads[id] : events[id];
			ports[i] = pad && pad->fd >= 0 ? pad->port : -1;
		}
		else
			ports[i] = hid(id) ? port_report_port(port_report_front(hid(id))) : -1;
	}
	ports[2] = driver == 'E' ? (events[4] ? events[4]->port : -1) : port_winpads[0].port;
	int mask = 0;
	for (int i = 0; i < 4; i++)
	{
		const int buttons = JNI(read)(NULL, NULL, i);
		assert((buttons >= 0) == port_gamepad_connected(i));
		if (i == 2)
			assert(buttons == 8);
		if (buttons >= 0)
			mask |= 1 << i;
	}
	return mask;
}

EXPOSE void check_held_reports(int swap)
{
	static const unsigned buttons[] = {PORT_WINPAD_A, PORT_WINPAD_B, PORT_WINPAD_X,
		PORT_WINPAD_Y, PORT_WINPAD_LEFT_BUMPER, PORT_WINPAD_RIGHT_BUMPER};
	start_comparison('H', 0, 1);
	step_comparison(0, 2, 'm');
	for (int i = 0; i < 6; i++)
	{
		struct port_report_pad *pad = hid(i % 2);
		struct port_report_state down, up = {0};
		pad->swap_xy = swap;
		port_winpads[0].last.buttons = buttons[i];
		port_report_places(pad, PORT_PLACE_SOUTH << i, 8, &down);
		port_report_take(pad, &down);
		search_time += 250000000;
		port_report_judge_press(pad);
		port_report_take(pad, &up);
		assert(port_winpads[0].port == 1 && !port_gamepad_connected(0));
	}
}

/* All paths are back. Drain queued taps, then press Start on one pad.
   After a handoff the same press also comes through the copy. */
EXPOSE int comparison_press(int halves, int real, int copy)
{
	for (int path = 0; path < 3; path++)
		copy_state(halves, path, 0);
	for (int i = 0; i < 5; i++)
	{
		search_time += PORT_INPUT_PICTURE_60;
		JNI(read)(NULL, NULL, 0);
		JNI(read)(NULL, NULL, 1);
	}
	if (copy && driver == 'H')
		copy_state(halves, 2, 1);
	if (real && !halves)
		copy_state(0, 0, 1);
	if (real)
		copy_state(halves, 1, 1);
	if (copy && driver == 'E')
		copy_state(halves, 2, 1);
	int players = 0;
	for (int i = 0; i < 4; i++)
	{
		int buttons = JNI(read)(NULL, NULL, i);
		if (buttons >= 0 && (buttons & 1))
			players |= 1 << i;
	}
	return players;
}

EXPOSE void check_map_warning(void)
{
	static const struct { const char *system, *line, *warning; } cases[] = {
		{"Linux", "03000000341200000300000000000000,Pad,a:b1,hint:!SDL_GAMECONTROLLER_USE_BUTTON_LABELS:=1,platform:Windows,", "another system"},
		{"Windows", "03000000341200000300000000006800,Pad,a:b1,hint:!SDL_GAMECONTROLLER_USE_BUTTON_LABELS:=1,platform:Windows,", "number the buttons"},
		{"Linux", "03000000341200000300000000000000,Pad,a:b1,hint:!SDL_GAMECONTROLLER_USE_BUTTON_LABELS:=1,platform:Linux,", NULL}
	};
	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
	{
		const char *line = cases[i].line;
		record_messages();
		port_map_tell("HALO2_PORT_GAMEPAD_MAP", line, strlen(line), cases[i].system);
		end_messages();
		assert(cases[i].warning ? strstr(messages, cases[i].warning) != NULL : !*messages);
	}
}

EXPOSE void check_ignored(void)
{
	const unsigned long models[] = {0x046dc216, 0x046dc219, 0x12340022};
	JNI(reset)(NULL, NULL, 'J', 0, 0);
	setenv("SDL_GAMECONTROLLER_IGNORE_DEVICES", "0x046d/0xc216", 1);
	setenv("SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT", "0x046d/0xc216,0x1234/0x0022", 1);
	record_messages();
	port_winpad_search_others(models, 3);
	port_winpad_tell_others(models, 3);
	end_messages();
	assert(!strstr(messages, "046d:") && strstr(messages, "1234:0022"));
	unsetenv("SDL_GAMECONTROLLER_IGNORE_DEVICES");
	unsetenv("SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT");
}

static struct port_joy_caps caps;
static struct port_joy_state positions;

static unsigned six_axes(uintptr_t id, struct port_joy_caps *answer, unsigned size)
{
	*answer = caps;
	return id != 0;
}

static unsigned read_axes(unsigned id, struct port_joy_state *state)
{
	*state = positions;
	return id != 0;
}

EXPOSE void check_axes(void)
{
	/* Stick, left trigger and right trigger in Windows packet order (R, U, V). */
	static const struct { unsigned long model; int buttons, y, left, right; const char *map; } cases[] = {
		{0x12340001, 13, 4, 5, 3, "03000000341200000100000000000000,Pad,righty:a3,lefttrigger:a4,righttrigger:a5,"},
		{0x054c0ce6, 16, 5, 4, 3, "030000004c050000e60c000000000000,Sony,righty:a4,lefttrigger:a3,righttrigger:a5,"},
		{0x12340002, 14, 4, 3, 5, "03000000341200000200000000000000,Pad,righty:a5,lefttrigger:a3,righttrigger:a4,"},
		{0x12340003, 14, 5, 4, 3, "03000000341200000300000000000000,Pad,righty:a5,lefttrigger:a4,righttrigger:a3,"},
		{0x054c09cc, 16, 4, 5, 3, "030000004c050000cc09000000000000,Sony,righty:a5,lefttrigger:a4,righttrigger:a3,"},
		{0x12340003, 14, 3, 5, 4, "03000000341200000300000000000000,Pad,righty:a5,lefttrigger:a4,righttrigger:a3,"}
	};
	port_joy_calls(NULL);
	port_joy_caps_of = six_axes;
	port_joy_state_of = read_axes;
	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
	{
		const unsigned long model = cases[i].model;
		struct port_joypad pad;
		struct port_winpad_state state;
		port_joy_player_file = cases[i].map;
		caps = (struct port_joy_caps){.maker = model >> 16, .model = model & 0xffff, .buttons = cases[i].buttons,
			.has = PORT_JOY_HAS_DIRECTION | PORT_JOY_HAS_R | PORT_JOY_HAS_U | PORT_JOY_HAS_V | PORT_JOY_HAS_Z,
			.x_most = 65535, .y_most = 65535, .z_most = 65535, .r_most = 65535, .u_most = 65535, .v_most = 65535};
		positions = (struct port_joy_state){.axis = {32768, 32768, 32768}};
		positions.axis[cases[i].y] = 32768;
		assert(port_joypad_open(NULL, 0, &model, 1, &pad, &state));
		assert(!state.right_y && !state.left_trigger && !state.right_trigger);
		positions.axis[cases[i].y] = 0;
		positions.axis[cases[i].left] = 65535;
		positions.axis[cases[i].right] = 32768;
		assert(port_joypad_read(&pad, &state) == 0);
		assert(state.right_y == 32767 && state.left_trigger == 255 && state.right_trigger == 127);
	}
	port_joy_player_file = "";
}
