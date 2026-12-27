/* Test the Linux gamepad stand-in without opening a socket. On 64-bit Linux run
   clang++ -O1 -fms-extensions -fshort-wchar -Wno-ignored-attributes -Iport/platform \
       port/runtime/linux/stand_in_pads_test.cpp -o build/stand_in_pads_test && build/stand_in_pads_test
*/

#define socketpair test_socketpair
#define write test_write
#include "../test_stand_in_pads.h"

#define CHECK(condition) do { if (!(condition)) return __LINE__; } while (0)

enum { DEVICE_END = 3, TEST_END = 4 };
static bool fail_socket;
static host_input_event sent[4];
static int count;

extern "C" int test_socketpair(int domain, int type, int protocol, int pair[2])
{
	if (fail_socket)
		return -1;
	pair[0] = DEVICE_END;
	pair[1] = TEST_END;
	return 0;
}

int port_evdev_attach(int fd) { return fd == DEVICE_END ? 0 : -1; }

extern "C" int test_write(int fd, const void *data, unsigned int size)
{
	if (fd != TEST_END || size != sizeof(sent[0]) || count == sizeof(sent) / sizeof(sent[0]))
		return -1;
	sent[count++] = *(const host_input_event *)data;
	return (int)size;
}

int main()
{
	stand_in pad;
	kind model = {};
	host_input_id id;
	unsigned short effect[10] = {0};
	model.vendor = 23;
	model.product = 47;
	model.version = 11;
	fail_socket = true;
	CHECK(plug_in(&pad, &model) == -1 && pad.device == -1 && pad.other == -1);
	fail_socket = false;
	CHECK(plug_in(&pad, &model) == 0 && pad.device == DEVICE_END && pad.other == TEST_END);

	CHECK(answer(&pad, HOST_IOCTL_GET_ID, &id, sizeof(id)) == 0);
	CHECK(id.bustype == HOST_BUS_USB && id.vendor == 23 && id.product == 47 && id.version == 11);
	/* Linux places the two motor speeds at byte 16 and returns the effect ID at byte 2. */
	effect[8] = 100;
	effect[9] = 200;
	CHECK(answer(&pad, HOST_IOCTL_SET_FF, effect, sizeof(effect)) == 0);
	CHECK(effect[1] == 1 && pad.speeds[0] == 100 && pad.speeds[1] == 200);

	/* A repeated axis position produces only the end of the second report. */
	report(&pad, EV_ABS, ABS_Y, -20);
	report(&pad, EV_ABS, ABS_Y, -20);
	CHECK(count == 3 && sent[0].type == EV_ABS && sent[0].code == ABS_Y && sent[0].value == -20);
	CHECK(sent[1].type == EV_SYN && sent[2].type == EV_SYN);
	return 0;
}
