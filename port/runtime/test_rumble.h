/* port/runtime/test_rumble.h: a stand-in for an event device that takes
   rumble, for the tests of the Linux event-device backend (gamepad_test.cpp,
   game_input_test.cpp). No such device can be made without privileges, so
   one end of a socket pair stands in: it carries the kernel's input events
   in and the backend's EV_FF events out, and the backend's ioctl calls on
   it are answered here. test.py links a test that includes this with the
   linker's --wrap for the ioctl name the backend's object calls
   (HOST_IOCTL: ioctl, or the C library's name for it with 64-bit times),
   so every ioctl of the backend comes here first and the others go on to
   the host's. Include it after test.h. */
#ifndef PORT_RUNTIME_TEST_RUMBLE_H
#define PORT_RUNTIME_TEST_RUMBLE_H

#include "test_event.h"

/* the host's own calls (Linux values) */
extern "C" long __cdecl recv(int fd, void *data, unsigned long size, int flags);
#define HOST_MSG_DONTWAIT 0x40

/* the kernel's force-feedback effect on a 32-bit host, as far as a rumble
   effect goes (linux/input.h: struct ff_effect; the union starts at byte
   16, after the replay's two words and two bytes of padding) */
struct host_ff_effect
{
	unsigned short type;
	short id;
	unsigned short direction;
	unsigned short trigger_button;
	unsigned short trigger_interval;
	unsigned short replay_length;
	unsigned short replay_delay;
	unsigned short padding;
	unsigned short strong_magnitude;
	unsigned short weak_magnitude;
};

enum
{
	HOST_EV_FF = 0x15, HOST_FF_RUMBLE = 0x50,
	/* the ioctl numbers without their size and direction bits:
	   EVIOCGBIT(EV_FF, size) and EVIOCSFF */
	HOST_IOCTL_GET_FF_BITS = 0x4500 | (0x20 + HOST_EV_FF), HOST_IOCTL_SET_FF = 0x4580
};

static struct
{
	int fd;                  /* the backend's end of the stand-in device, or -1 */
	int other;               /* the test's end */
	int readonly;            /* a pipe's reading end that also reports FF_RUMBLE, or -1 */
	int readonly_uploads;    /* EVIOCSFF on that one */
	bool forgotten;          /* the next update of a known effect fails (the kernel erased it) */
	bool refusing;           /* every upload fails (a device that cannot take the speeds) */
	int rejected_uploads;    /* uploads rejected while refusing */
	short next_id;           /* the number the next new effect gets */
	int uploads;             /* EVIOCSFF calls that worked */
	int forgotten_effect_updates; /* updates refused because the kernel erased the effect */
	int other_uploads;       /* EVIOCSFF on any other stream (none may take rumble) */
	host_ff_effect last;     /* the last effect uploaded, as the backend gave it */
} g_device = {-1, -1, -1, 0, false, false, 0, 3, 0, 0, 0};

/* Connects the backend and the test to opposite ends of the rumble device. */
static void open_rumble_device()
{
	g_device.fd = open_event_stream(&g_device.other);
}

#ifdef HOST_IOCTL
#define TEST_PASTE2(a, b) a##b
#define TEST_PASTE(a, b) TEST_PASTE2(a, b)
extern "C" int __cdecl TEST_PASTE(__real_, HOST_IOCTL)(int fd, unsigned long request, void *argument);
extern "C" int __cdecl TEST_PASTE(__wrap_, HOST_IOCTL)(int fd, unsigned long request, void *argument)
{
	unsigned long number = request & 0xffff, size = (request >> 16) & 0x3fff;
	if (number == HOST_IOCTL_SET_FF && fd != g_device.fd)
	{
		if (fd >= 0 && fd == g_device.readonly)
			g_device.readonly_uploads++;
		else
			g_device.other_uploads++;
	}
	if (fd < 0 || (fd != g_device.fd && fd != g_device.readonly))
		return TEST_PASTE(__real_, HOST_IOCTL)(fd, request, argument);
	if (number == HOST_IOCTL_SET_FF && fd == g_device.readonly)
		return 0;
	if (number == HOST_IOCTL_GET_FF_BITS)
	{
		/* the device's force-feedback bits: FF_RUMBLE alone */
		unsigned char *bits = (unsigned char *)argument;
		test_fill(bits, 0, size);
		if (size > HOST_FF_RUMBLE / 8)
			bits[HOST_FF_RUMBLE / 8] = (unsigned char)(1 << (HOST_FF_RUMBLE % 8));
		return (int)size;
	}
	if (number == HOST_IOCTL_SET_FF)
	{
		host_ff_effect *effect = (host_ff_effect *)argument;
		if (g_device.refusing)
		{
			g_device.rejected_uploads++;
			return -1;
		}
		if (effect->id >= 0 && g_device.forgotten)
		{
			g_device.forgotten = false;
			g_device.forgotten_effect_updates++;
			return -1;
		}
		g_device.last = *effect;
		if (effect->id < 0)
			effect->id = g_device.next_id++;
		g_device.uploads++;
		return 0;
	}
	return -1;
}
#endif

/* Read the next event from the backend and return true if it is EV_FF.
   For a complete event, store its code and value even if the type differs.
   For EV_FF the code identifies the effect and the value is 1 for play
   or 0 for stop. Return false if the event is incomplete.
   With wait false, try once. Otherwise retry for about two seconds. */
static bool device_event(bool wait, unsigned short *code, long *value)
{
	host_input_event event;
	unsigned long have = 0;
	for (long i = 0; i < (wait ? 2000 : 1) && have < sizeof(event); i++)
	{
		long count = recv(g_device.other, (unsigned char *)&event + have, sizeof(event) - have, HOST_MSG_DONTWAIT);
		if (count > 0)
			have += (unsigned long)count;
		else if (wait)
			Sleep(1);
	}
	if (have < sizeof(event))
		return false;
	unsigned short type = event.type;
	*code = event.code;
	*value = event.value;
	return type == HOST_EV_FF;
}

#endif
