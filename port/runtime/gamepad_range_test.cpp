/* port/runtime/gamepad_range_test.cpp: five kinds of gamepad over the whole way
   of their sticks and triggers, on the Linux backend, held against what the
   console's pad gives for the same place. A stand-in device of each kind (one
   end of a socket pair, whose ioctl calls this test answers) sends the numbers,
   one axis at a time. test.py links the game's own input code: its dead zone
   (input_gamepads.cpp) and the push that moves and turns the player
   (input_gamepad_mapping.cpp).

   The console's pad gives a stick's place as -32768 to 32767 on each axis, up
   and right positive, and a trigger's as 0 to 255. A PC's pads have 256, 65536
   or 65535 steps to an axis, y down, and 256 or 1024 to an analog trigger.
   Some triggers are buttons.

   The console's axes come to their ends before the stick comes to its edge.
   The runtime gives today's round sticks that reach (stick_reach.h), so past
   four fifths of the way a number may be up to a tenth further on. The NOTE
   for each kind gives the largest error in the stick reading and the push.
   Values between the console's result and the result with the full extra
   reach count as zero error.

   Start at check_kind for the order of the tests and g_kinds for the five
   layouts. The tests also check for a full push in every direction at the
   edge of a round stick, check which buttons give black and white, and that these
   two stay down when the kernel loses events. */

#include "test.h"
#include "test_root.h"
#include "host_input.h"
#include "globals.h"
#include "input_gamepads.h"
#include "input_gamepad_mapping.h"
#include "test_event.h"
#include "stick_reach.h"
#include <math.h>

extern "C" int __cdecl close(int fd);

/* what the two files need from the rest of the game */
void input_on_gamepad_change(dword)
{
}
bool input_is_using_flight_controls(long)
{
	return false;
}
s_current_game *g_current_game;
s_game_time_globals *g_game_time_globals;
#undef g_player_slots /* globals.h: the record has the name of its start */
s_player_slots_storage g_player_slots;
byte g_input_gamepad_globals[0x1bc];

/* what input_apply_layouts leaves for each player (0x50 bytes, from 0x70 on):
   the step to the front and to the left, the turn to the left and up */
static float pushed(int offset)
{
	return *(float *)(g_input_gamepad_globals + 0x70 + offset);
}
enum { STEP_FRONT = 0x38, STEP_LEFT = 0x3c, TURN_LEFT = 0x40, TURN_UP = 0x44, LEFT_TRIGGER = 0x30, RIGHT_TRIGGER = 0x34 };

/* ---- the kinds of gamepad ---- */

enum
{
	EV_SYN = 0, EV_KEY = 1, EV_ABS = 3, SYN_REPORT = 0, SYN_DROPPED = 3,
	BTN_A = 0x130, BTN_B, BTN_C, BTN_X, BTN_Y, BTN_Z, BTN_TL, BTN_TR, BTN_TL2, BTN_TR2, BTN_SELECT, BTN_START,
	ABS_X = 0, ABS_Y = 1, ABS_Z = 2, ABS_RX = 3, ABS_RY = 4, ABS_RZ = 5, ABS_GAS = 9, ABS_BRAKE = 10
};

struct kind
{
	const char *name;
	long minimum, maximum; /* a stick's axis */
	long trigger;          /* a trigger's highest number, or 0 for a key */
	int right_x, right_y, left_trigger, right_trigger; /* their axes */
	bool bumpers;          /* BTN_TL and BTN_TR; else BTN_C and BTN_Z */
	unsigned short vendor;
};

static const kind g_kinds[] = {
	{ "the console's own pad on a PC", -32768, 32767, 255, ABS_RX, ABS_RY, ABS_Z, ABS_RZ, false, 0x045e },
	{ "an Xbox One pad by cable", -32768, 32767, 1023, ABS_RX, ABS_RY, ABS_Z, ABS_RZ, true, 0x045e },
	{ "an Xbox One pad by radio", 0, 65535, 1023, ABS_Z, ABS_RZ, ABS_BRAKE, ABS_GAS, true, 0x045e },
	{ "a PlayStation pad", 0, 255, 255, ABS_RX, ABS_RY, ABS_Z, ABS_RZ, true, 0x054c },
	{ "a Nintendo pad", -32767, 32767, 0, ABS_RX, ABS_RY, -1, -1, true, 0x057e }
};
enum { KINDS = sizeof(g_kinds) / sizeof(g_kinds[0]) };

static const kind *g_kind;
static int g_device = -1, g_other = -1; /* the backend's end of the socket pair, and the test's */
static long g_said[64]; /* what the kernel has of each axis: 0 until the device has told of it */
static int g_held;      /* the last key event's code for a press, or 0 for a release */

static void set_bit(unsigned char *bits, unsigned long size, int bit)
{
	if (bit >= 0 && (unsigned long)bit / 8 < size)
		bits[bit / 8] = (unsigned char)(bits[bit / 8] | 1 << bit % 8);
}

#ifdef HOST_IOCTL
extern "C" int __cdecl HOST_IOCTL_ANSWER(int fd, unsigned long request, void *argument)
{
	unsigned long number = request & 0xffff, size = (request >> 16) & 0x3fff;
	if (fd < 0 || fd != g_device)
		return HOST_IOCTL_REAL(fd, request, argument);
	const kind *k = g_kind;
	if (number == HOST_IOCTL_GET_ID)
	{
		host_input_id *id = (host_input_id *)argument;
		id->bustype = HOST_BUS_USB;
		id->vendor = k->vendor;
		id->product = 1;
		id->version = 1;
		return 0;
	}
	if (number == HOST_IOCTL_GET_KEY_BITS)
	{
		unsigned char *bits = (unsigned char *)argument;
		test_fill(bits, 0, size);
		for (int code = BTN_A; code <= BTN_START; code++)
		{
			const bool bumper = code == BTN_TL || code == BTN_TR, six = code == BTN_C || code == BTN_Z;
			const bool key = code == BTN_TL2 || code == BTN_TR2;
			if ((!bumper || k->bumpers) && (!six || !k->bumpers) && (!key || k->left_trigger < 0))
				set_bit(bits, size, code);
		}
		return (int)size;
	}
	if (number == HOST_IOCTL_GET_KEYS_DOWN)
	{
		test_fill(argument, 0, size);
		if (g_held)
			set_bit((unsigned char *)argument, size, g_held);
		return (int)size;
	}
	if (number == HOST_IOCTL_GET_ABS_BITS)
	{
		unsigned char *bits = (unsigned char *)argument;
		test_fill(bits, 0, size);
		set_bit(bits, size, ABS_X);
		set_bit(bits, size, ABS_Y);
		set_bit(bits, size, k->right_x);
		set_bit(bits, size, k->right_y);
		set_bit(bits, size, k->left_trigger);
		set_bit(bits, size, k->right_trigger);
		return (int)size;
	}
	if (number >= HOST_IOCTL_GET_ABS && number < HOST_IOCTL_SET_FF)
	{
		host_absinfo *info = (host_absinfo *)argument;
		const int axis = (int)number - HOST_IOCTL_GET_ABS;
		const bool trigger = axis == k->left_trigger || axis == k->right_trigger;
		test_fill(info, 0, sizeof(*info));
		info->minimum = trigger ? 0 : k->minimum;
		info->maximum = trigger ? k->trigger : k->maximum;
		info->value = g_said[axis];
		return 0;
	}
	return -1;
}
#endif

/* ---- a number sent, and what the game has of it ---- */

static DWORD g_counter;
static HANDLE g_reader;

/* Send a sample and its SYN_REPORT in one write. */
static void send(int type, int code, long value)
{
	host_input_event events[2];
	test_fill(events, 0, sizeof(events));
	events[0].type = (unsigned short)type;
	events[0].code = (unsigned short)code;
	events[0].value = value;
	events[1].type = EV_SYN;
	events[1].code = SYN_REPORT;
	if (type == EV_ABS)
		g_said[code] = value;
	else if (type == EV_KEY)
		g_held = value ? code : 0;
	write(g_other, events, sizeof(events));
}

/* Send a sample and return true if the change count changes within 2000 tries.
   The game's read usually takes the sample immediately. Sleep for a millisecond
   on the 22nd unsuccessful read and each one thereafter. */
static bool give(int type, int code, long value, XINPUT_STATE *state)
{
	send(type, code, value);
	for (long i = 0; i < 2000; i++)
	{
		if (SUCCEEDED(XInputGetState(g_reader, state)) && state->port_change_count != g_counter)
		{
			g_counter = state->port_change_count;
			return true;
		}
		if (i > 20)
			Sleep(1);
	}
	return false;
}

static double absolute(double value)
{
	return value < 0 ? -value : value;
}

/* Returns the number that the console's pad gives at PLACE, -1 to 1. It is a
   whole count from -32768 to 32767, rounded down. */
static long console_number(double place)
{
	const long number = (long)(place * 32767.5 + 32768.0) - 32768;
	return number < -32768 ? -32768 : number > 32767 ? 32767 : number;
}

/* what the console's game makes of a stick's number on one axis with the
   other at rest: input_read_gamepads's dead zone, then input_apply_layouts's
   step to 1 */
static double console_push(long number)
{
	if (number > 9000)
		number = (number - 9000) * 32767 / 23767;
	else if (number < -9000)
		number = (number + 9000) * -32768 / -23768;
	else
		number = 0;
	const double push = number / 32767.0;
	return push < -1 ? -1 : push > 1 ? 1 : push;
}

/* how far VALUE lies outside of the two others, which come in either order */
static double outside(double value, double one, double other)
{
	const double least = one < other ? one : other, most = one < other ? other : one;
	return value < least ? least - value : value > most ? value - most : 0;
}

/* Results for one stick axis. came means every sample in the sweep arrives.
   ends means both extremes give the full stick value and push. rest means
   the middle gives no push. even means that as the device value increases,
   the push never decreases on an X axis or increases on a Y axis. */
struct sweep
{
	bool came, ends, rest, even;
	double worst;      /* largest distance outside the allowed range of pushes */
	double number_off; /* largest distance outside the allowed range of stick readings before the dead zone */
	double first;      /* the nearest place tried that pushes right or up, as a part of the way */
};

/* Moves one stick axis over its whole range and compares each stick reading
   and each push with the console's. CODE is the device's axis. AXIS_INDEX is
   its place among the four stick numbers in XINPUT_STATE. SIGN is 1 if the
   device counts right or up as positive, and -1 if it counts the other way.
   OFFSET names the push that the axis drives (pushed). PUSH_SIGN is -1 if that
   push is positive to the left. */
static sweep sweep_axis(int code, int axis_index, int sign, int offset, int push_sign)
{
	const kind *k = g_kind;
	const long steps = k->maximum - k->minimum, middle = (k->minimum + k->maximum + 1) / 2;
	const long by = steps > 4096 ? 7 : 1; /* Sample every seventh value on the two large ranges. Stop at the end or on failure. */
	const double step = 2.0 / steps;
	sweep result = { true, true, true, true, 0.0, 0.0, 2.0 };
	XINPUT_STATE state;
	double last = sign > 0 ? -2.0 : 2.0;
	for (long value = k->minimum;; value = value + by < k->maximum ? value + by : k->maximum)
	{
		result.came = give(EV_ABS, code, value, &state);
		input_update_all();
		input_apply_layouts();
		const short number = (&state.Gamepad.sThumbLX)[axis_index];
		const double place = sign * ((value - k->minimum) * step - 1.0), push = push_sign * pushed(offset);
		/* the console's pad at this place, and with all the reach that the runtime may give there */
		const long console = console_number(place);
		const long furthest = console_number(absolute(place) > PORT_STICK_PLAIN ? place * PORT_STICK_REACH : place);
		const double off = outside(number, console, furthest);
		const double wrong = outside(push, console_push(console), console_push(furthest));
		if (off > result.number_off)
			result.number_off = off;
		if (wrong > result.worst)
			result.worst = wrong;
		if (value == k->minimum || value == k->maximum)
			result.ends = result.ends && push == (place > 0 ? 1.0 : -1.0) && number == (place > 0 ? 32767 : -32768);
		if (push > 0 && place < result.first)
			result.first = place;
		if (sign > 0 ? push < last : push > last)
			result.even = false; /* the push went backward */
		last = push;
		if (!result.came || value == k->maximum)
			break;
	}
	/* Check the middle separately because the sweep can skip it. */
	give(EV_ABS, code, middle, &state);
	input_update_all();
	input_apply_layouts();
	result.rest = pushed(offset) == 0;
	return result;
}

/* sends a stick's place on one axis, -1 to 1 and up or right positive, unless the device is there already */
static void push_axis(int code, int sign, double place)
{
	const double middle = (g_kind->minimum + g_kind->maximum) / 2.0, half = (g_kind->maximum - g_kind->minimum) / 2.0;
	const double exact = middle + sign * place * half;
	const long value = (long)(exact < 0 ? exact - 0.5 : exact + 0.5);
	XINPUT_STATE state;
	if (value != g_said[code])
		give(EV_ABS, code, value, &state);
}

/* the larger absolute stick deflection for turning, 1 at most:
   player_control_read_gamepad stretches a push once more where both axes are past a tenth */
static double quicker_turn(double side, double up)
{
	const double x = absolute(side), y = absolute(up), longer = x > y ? x : y;
	const double shorter = x > y ? y : x, slope = shorter > 0.1 ? shorter / longer : 0;
	const double turn = longer * sqrt(1 + slope * slope);
	return turn < 1 ? turn : 1;
}

/* A round stick at its edge, a direction for each degree: the game has to
   make a full push of every one, as it does of the console's pad's */
static void check_round_sticks(const kind *k)
{
	double least_step = 2, least_turn = 2;
	int step_at = 0, turn_at = 0;
	for (int degree = 0; degree < 360; degree++)
	{
		const double across = cos(degree * 3.14159265358979 / 180), up = sin(degree * 3.14159265358979 / 180);
		push_axis(ABS_X, 1, across);
		push_axis(ABS_Y, -1, up);
		push_axis(k->right_x, 1, across);
		push_axis(k->right_y, -1, up);
		input_update_all();
		input_apply_layouts();
		const double front = pushed(STEP_FRONT), left = pushed(STEP_LEFT);
		const double step = sqrt(front * front + left * left), turn = quicker_turn(pushed(TURN_LEFT), pushed(TURN_UP));
		if (step < least_step)
			least_step = step, step_at = degree;
		if (turn < least_turn)
			least_turn = turn, turn_at = degree;
	}
	TEST_CHECK("input_apply_layouts", "a round stick at its edge walks at full speed in every direction", least_step > 0.999);
	TEST_CHECK("input_apply_layouts", "and turns the view at full speed in every direction", least_turn > 0.999);
	printf("NOTE  a round stick at its edge: the least step %.3f at %d degrees, the least turn %.3f at %d\n", least_step, step_at,
		least_turn, turn_at);
	const int sticks[4] = { ABS_X, ABS_Y, k->right_x, k->right_y };
	for (int i = 0; i < 4; i++)
		push_axis(sticks[i], 1, 0);
}

/* The console reports zero below 32 and the original pressure from 32 on. */
static long trigger_place(long place)
{
	return place >= 32 ? place : 0;
}

static void plug_in()
{
	XINPUT_STATE state;
	g_device = open_event_stream(&g_other);
	test_fill(g_said, 0, sizeof(g_said));
	TEST_CHECK("port_evdev_attach", "the pad gets the first port", port_evdev_attach(g_device) == 0);
	for (long i = 0; i < 400 && !input_current_buttons_and_sticks(0); i++)
	{
		input_update_all();
		Sleep(1);
	}
	g_reader = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
	g_counter = 0;
	XInputGetState(g_reader, &state);
	g_counter = state.port_change_count;
	input_update_all();
	input_apply_layouts();
	TEST_CHECK("port_evdev_attach", "nothing is pushed or pressed before its first event", input_current_buttons_and_sticks(0) &&
		pushed(STEP_FRONT) == 0 && pushed(STEP_LEFT) == 0 && pushed(TURN_LEFT) == 0 && pushed(TURN_UP) == 0 &&
		pushed(LEFT_TRIGGER) == 0 && pushed(RIGHT_TRIGGER) == 0);
}

static void check_sticks(const kind *k)
{
	XINPUT_STATE state;
	/* The kernel says 0 for an axis until the device tells of it (g_said).
	   Put each stick in its middle first, except on the range -32768 to
	   32767, whose middle is that 0. */
	const int sticks[4] = { ABS_X, ABS_Y, k->right_x, k->right_y };
	for (int i = 0; i < 4; i++)
		if (k->minimum + k->maximum + 1)
			give(EV_ABS, sticks[i], (k->minimum + k->maximum + 1) / 2, &state);
	const sweep right = sweep_axis(ABS_X, 0, 1, STEP_LEFT, -1), front = sweep_axis(ABS_Y, 1, -1, STEP_FRONT, 1);
	const sweep turn = sweep_axis(k->right_x, 2, 1, TURN_LEFT, -1), up = sweep_axis(k->right_y, 3, -1, TURN_UP, 1);
	const sweep *all[4] = { &right, &front, &turn, &up };
	bool came = true, ends = true, rest = true, even = true, near_console = true, same_number = true;
	double worst = 0, number_off = 0;
	/* the game's dead zone leaves 23767 of 32767 for the push, so a step of
	   the device is that much more of it */
	const double step = 2.0 / (k->maximum - k->minimum) * 32767 / 23767, one = 2.5 / 32767; /* (one count of the number is one or two of the push) */
	for (int i = 0; i < 4; i++)
	{
		came = came && all[i]->came;
		ends = ends && all[i]->ends;
		rest = rest && all[i]->rest;
		even = even && all[i]->even;
		near_console = near_console && all[i]->worst <= one;
		same_number = same_number && all[i]->number_off <= 1;
		if (all[i]->worst > worst)
			worst = all[i]->worst;
		if (all[i]->number_off > number_off)
			number_off = all[i]->number_off;
	}
	TEST_CHECK("port_evdev_attach", "every number sent reaches the game", came);
	TEST_CHECK("input_apply_layouts", "a stick at an end is a full push, all four ways of both sticks", ends);
	TEST_CHECK("input_apply_layouts", "a stick at rest is none", rest);
	TEST_CHECK("input_apply_layouts", "a stick pushed further is never a smaller push", even);
	TEST_CHECK("XInputGetState", "at every place the number is the console's pad's, to one count, or near the edge within its reach", same_number);
	TEST_CHECK("input_apply_layouts", "and so is the push the player moves and turns by", near_console);
	TEST_CHECK("input_apply_layouts", "both sticks begin to push at the same place, right and up", absolute(right.first - front.first) <= step &&
		absolute(turn.first - up.first) <= step && absolute(right.first - turn.first) <= step);
	printf("NOTE  sticks: the number at most %.0f off, the push at most %.6f; it begins at %.4f of the way to the right, %.4f up; "
		"one step of the pad is %.4f of it\n", number_off, worst, right.first, front.first, step);
}

static void check_triggers(const kind *k)
{
	XINPUT_STATE state;
	bool came = true, same = true, pull = true; /* (pull: what the game makes of the left one's number) */
	if (k->trigger)
	{
		for (long value = 0; value <= k->trigger; value++)
		{
			came = give(EV_ABS, k->left_trigger, value, &state) && came;
			const int left = state.Gamepad.bAnalogButtons[6];
			came = give(EV_ABS, k->right_trigger, k->trigger - value, &state) && came;
			input_update_all();
			input_apply_layouts();
			same = same && left == trigger_place(value * 256 / (k->trigger + 1)) &&
				state.Gamepad.bAnalogButtons[7] == trigger_place((k->trigger - value) * 256 / (k->trigger + 1));
			pull = pull && absolute(pushed(LEFT_TRIGGER) - left / 255.0) < 1e-6;
		}
		give(EV_ABS, k->right_trigger, 0, &state);
		give(EV_ABS, k->left_trigger, 0, &state);
	}
	else
	{
		same = give(EV_KEY, BTN_TL2, 1, &state) && state.Gamepad.bAnalogButtons[6] == 255 && state.Gamepad.bAnalogButtons[7] == 0;
		same = give(EV_KEY, BTN_TR2, 1, &state) && state.Gamepad.bAnalogButtons[6] == 255 && state.Gamepad.bAnalogButtons[7] == 255 && same;
		same = give(EV_KEY, BTN_TL2, 0, &state) && state.Gamepad.bAnalogButtons[6] == 0 && state.Gamepad.bAnalogButtons[7] == 255 && same;
		same = give(EV_KEY, BTN_TR2, 0, &state) && state.Gamepad.bAnalogButtons[6] == 0 && state.Gamepad.bAnalogButtons[7] == 0 && same;
	}
	TEST_CHECK("XInputGetState", "each place of a trigger past its rest is one of the console's 256, or a key all the way", came && same && pull);
}

/* Checks that black and white come from the right and left bumper, or from
   BTN_C and BTN_Z on a pad without bumpers, such as the console's own. */
static void check_black_and_white(const kind *k)
{
	XINPUT_STATE state;
	const int black = k->bumpers ? BTN_TR : BTN_C, white = k->bumpers ? BTN_TL : BTN_Z;
	bool buttons = give(EV_KEY, black, 1, &state) && state.Gamepad.bAnalogButtons[4] == 255 && state.Gamepad.bAnalogButtons[5] == 0;
	buttons = give(EV_KEY, black, 0, &state) && state.Gamepad.bAnalogButtons[4] == 0 && state.Gamepad.bAnalogButtons[5] == 0 && buttons;
	buttons = give(EV_KEY, white, 1, &state) && state.Gamepad.bAnalogButtons[5] == 255 && state.Gamepad.bAnalogButtons[4] == 0 && buttons;
	buttons = give(EV_KEY, white, 0, &state) && state.Gamepad.bAnalogButtons[4] == 0 && state.Gamepad.bAnalogButtons[5] == 0 && buttons;
	TEST_CHECK("XInputGetState", "black and white are the right and left bumper, or the console's pad's own two", buttons);
}

/* Returns true if a read finds analog button ANALOG at VALUE and the left
   stick's X reading matches PUSHED. The reading must be above 16384 when
   PUSHED is true and at or below 16384 otherwise. Tries up to 2000 times.
   On success, g_counter holds the change count from that read. */
static bool state_comes(int analog, int value, bool pushed)
{
	XINPUT_STATE state;
	for (long i = 0; i < 2000; i++)
	{
		if (SUCCEEDED(XInputGetState(g_reader, &state)) && state.Gamepad.bAnalogButtons[analog] == value &&
			(state.Gamepad.sThumbLX > 16384) == pushed)
		{
			g_counter = state.port_change_count;
			return true;
		}
		if (i > 20)
			Sleep(1);
	}
	return false;
}

/* Returns true if the button reads fully down before the loss of events,
   stays down as the left stick moves right and back, and reads zero when
   released. The loss makes the backend read the device's state again.
   Moving the stick after the loss identifies a reading from after that gap. */
static bool stays_down(int code, int analog)
{
	host_input_event lost[2];
	test_fill(lost, 0, sizeof(lost));
	lost[0].type = lost[1].type = EV_SYN;
	lost[0].code = SYN_DROPPED;
	lost[1].code = SYN_REPORT;
	send(EV_KEY, code, 1);
	bool down = state_comes(analog, 255, false);
	write(g_other, lost, sizeof(lost));
	send(EV_ABS, ABS_X, g_kind->maximum);
	down = state_comes(analog, 255, true) && down;
	send(EV_ABS, ABS_X, (g_kind->minimum + g_kind->maximum) / 2);
	down = state_comes(analog, 255, false) && down;
	send(EV_KEY, code, 0);
	return state_comes(analog, 0, false) && down;
}

static void check_lost_events(const kind *k)
{
	const bool black = stays_down(k->bumpers ? BTN_TR : BTN_C, 4), white = stays_down(k->bumpers ? BTN_TL : BTN_Z, 5);
	TEST_CHECK("port_evdev_attach", "black or white held while the kernel loses events stays down", black && white);
}

static void pull_out()
{
	XInputClose(g_reader);
	close(g_other);
	for (long i = 0; i < 400 && input_current_buttons_and_sticks(0); i++)
	{
		Sleep(1);
		input_update_all();
	}
	g_device = -1;
}

static void check_kind(const kind *k)
{
	g_kind = k;
	printf("NOTE %s: %ld steps to an axis, %ld to a trigger\n", k->name, k->maximum - k->minimum + 1, k->trigger ? k->trigger + 1 : 2);
	plug_in();
	check_sticks(k);
	check_round_sticks(k);
	check_triggers(k);
	check_black_and_white(k);
	check_lost_events(k);
	pull_out();
}

int main()
{
	test_own_root();
	TEST_CHECK("input_gamepads.cpp", "input_open_devices starts the input layer", input_open_devices());
#ifdef HOST_IOCTL
	for (int i = 0; i < KINDS; i++)
		check_kind(&g_kinds[i]);
#else
	TEST_CHECK("port_evdev_attach", "test.py names the backend's ioctl (HOST_IOCTL), so the stand-in devices answer", false);
#endif
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}
