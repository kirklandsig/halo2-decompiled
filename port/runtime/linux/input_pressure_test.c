/* Read a gamepad beside one whose driver already drops pressures below 32.
   The same presses must wait and reach the game on both ports. On 64-bit Linux run
   clang -O1 -Wno-ignored-attributes -Iport/platform -ffunction-sections -Wl,--gc-sections \
       port/runtime/linux/input_pressure_test.c -pthread -lm -o build/input_pressure_test && build/input_pressure_test */
#define _GNU_SOURCE
#define PORT_SYMBOL_NAMES_H
#define PORT_SYMBOL(name, symbol)
#include <assert.h>
#include "../monotonic.h"
static uint64_t now = 1;
#define port_monotonic_ns() now
#include "../input.c"
#include "../handles.c"
#include "../errors.c"

int port_video_fifty(void) { return 0; }
unsigned port_gamepad_script_ports(void) { return 0; }

static HANDLE pads[2];

static void connect_pads(int real)
{
	for (int i = 0; i < 2; i++)
	{
		if (pads[i])
		{
			port_XInputClose(pads[i]);
			port_gamepad_disconnect(i);
		}
		port_gamepad_connect(i);
		if (real)
			port_gamepad_device(i);
		pads[i] = port_XInputOpen(&port_xdevice_gamepad, i, -1, NULL);
		assert(pads[i]);
	}
}

static void pressure(int port, BYTE value)
{
	BYTE buttons[8];
	memset(buttons, value, sizeof(buttons));
	port_gamepad_set_state(port, 0, buttons, 0, 0, 0, 0);
}

static struct port_input_gamepad read_pad(int port)
{
	XINPUT_STATE state;
	assert(port_XInputGetState(pads[port], &state) == ERROR_SUCCESS);
	return state.Gamepad;
}

enum { READ_PAD = -1, RECONNECT = -2, DEPTH = 7 };
struct state
{
	BYTE pressure;
	struct port_input_button button;
};

struct trial
{
	struct state state;
	int order[DEPTH], length;
};

static void replay(struct trial *trial, int real)
{
	struct port_gamepad *a = &port_gamepads[0], *b = &port_gamepads[1];
	int same = 1;
	connect_pads(real);
	for (int i = 0; i < trial->length; i++)
	{
		int step = trial->order[i];
		now += PORT_INPUT_PICTURE_60;
		if (step == RECONNECT)
			connect_pads(real);
		else if (step == READ_PAD)
		{
			struct port_input_gamepad first = read_pad(0), second = read_pad(1);
			same &= !memcmp(first.bAnalogButtons, second.bAnalogButtons, 8);
		}
		else
		{
			pressure(0, step);
			pressure(1, step < 32 ? 0 : step);
		}
	}
	if (!same || memcmp(a->presses.button, b->presses.button, sizeof(a->presses.button)) ||
		memcmp(a->state.Gamepad.bAnalogButtons, b->state.Gamepad.bAnalogButtons, 8))
	{
		fprintf(stderr, "Pressure or queue differs after");
		for (int i = 0; i < trial->length; i++)
			fprintf(stderr, " %d", trial->order[i]);
		fprintf(stderr, " (-1 reads, -2 reconnects)\n");
		exit(1);
	}
	trial->state.pressure = a->state.Gamepad.bAnalogButtons[0];
	trial->state.button = a->presses.button[0];
}

/* All eight buttons move together. Every step takes one console frame,
   so the pressure and one button's queue and threshold determine the next
   sample. Search breadth first to report the shortest difference. */
static void search(int real)
{
	static const int steps[] = {13, 26, 31, 32, 64, 65, 255, 0, READ_PAD, RECONNECT};
	static struct trial queue[1024];
	int count = 1;
	for (int head = 0; head < count && queue[head].length < DEPTH; head++)
		for (unsigned s = 0; s < sizeof(steps) / sizeof(*steps); s++)
		{
			struct trial next = queue[head];
			next.order[next.length++] = steps[s];
			replay(&next, real);
			int i = 0;
			while (i < count && memcmp(&queue[i].state, &next.state, sizeof(next.state)))
				i++;
			if (i == count)
			{
				assert(count < (int)(sizeof(queue) / sizeof(*queue)));
				queue[count++] = next;
			}
		}
	printf("%d pressure states through %d steps (%s)\n", count, DEPTH, real ? "sampled" : "every change");
}

int main(void)
{
	for (int real = 0; real <= 1; real++)
	{
		search(real);
		connect_pads(real);
		for (int value = 0; value <= 255; value++)
		{
			pressure(0, value);
			struct port_input_gamepad pad = read_pad(0);
			for (int i = 0; i < 8; i++)
				assert(pad.bAnalogButtons[i] == (value < 32 ? 0 : value));
		}
	}
	return 0;
}
