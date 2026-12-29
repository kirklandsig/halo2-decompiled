/* Check Windows child process state, socket waits and route lookup on Linux without
   starting a child or opening a socket. Build from the root with
   clang -std=c99 -ffunction-sections -Wl,--gc-sections -pthread \
       port/online/online_windows_parts_test.c -o build/online_windows_parts_test */
#define _GNU_SOURCE
#define _WIN32
#define PORT_ONLINE_NATIVE
#define __stdcall
#define __cdecl
#include "online_native_test_host.c"
#include "online_host_windows.c"
#include <assert.h>

/* Stand in for _putenv on the child state setting. An empty value
   removes the setting. Return 0 on success. */
int _putenv(const char *text)
{
	static const char prefix[] = PORT_TEST_SECOND "=";
	assert(!strncmp(text, prefix, sizeof(prefix) - 1));
	const char *value = text + sizeof(prefix) - 1;
	return *value ? setenv(PORT_TEST_SECOND, value, 1) : unsetenv(PORT_TEST_SECOND);
}

/* Check that port_test_is_second rejects a digit outside 0-9 and a-f
   after the initial "ab" and leaves the setting intact. The decoder
   accepts only lowercase hex letters, so it rejects uppercase F too.
   The first byte decodes to 0xab. A bad high digit leaves the second
   byte untouched. A bad low digit leaves the decoded high digit in
   place and the low four bits clear. */
static void check_invalid(const char *text, unsigned char second_byte)
{
	unsigned char state[2] = { 0, 0xff };
	assert(!setenv(PORT_TEST_SECOND, text, 1));
	assert(!port_test_is_second(state, 2));
	assert(state[0] == 0xab && state[1] == second_byte);
	assert(!strcmp(getenv(PORT_TEST_SECOND), text));
}

/* Check missing and malformed settings, then every possible byte. */
static void check_second_state(void)
{
	unsigned char state[PORT_TEST_STATE_ROOM];
	char text[2 * PORT_TEST_STATE_ROOM + 1];
	assert(!unsetenv(PORT_TEST_SECOND));
	assert(!port_test_is_second(state, 0));
	assert(!setenv(PORT_TEST_SECOND, "", 1));
	assert(!port_test_is_second(state, -1));
	assert(!port_test_is_second(state, 1));
	assert(port_test_is_second(state, 0));
	assert(!getenv(PORT_TEST_SECOND));
	check_invalid("abF0", 0xff);
	check_invalid("ab9g", 0x90);
	for (unsigned int i = 0; i < sizeof(state); i++)
		sprintf(text + 2 * i, "%02x", i);
	assert(!port_test_setenv(PORT_TEST_SECOND, text));
	assert(!strcmp(getenv(PORT_TEST_SECOND), text));
	assert(port_test_is_second(state, sizeof(state)));
	for (unsigned int i = 0; i < sizeof(state); i++)
		assert(state[i] == i);
	assert(!getenv(PORT_TEST_SECOND));
	puts("second process state: pass");
}

enum route_failure { route_ok, fail_open, fail_connect, fail_address };
static enum route_failure failure;
static unsigned short local_family;
static int closes;
static const port_ws_socket route_handle = 42;
static const unsigned char destination[] = { 1, 2, 3, 4 };
static const unsigned char local[] = { 5, 6, 7, 8 };

/* Supply one datagram socket unless the test asks for an open failure. */
static port_ws_socket route_socket(int family, int type, int protocol)
{
	assert(family == PORT_WS_IPV4 && type == PORT_WS_DATAGRAM && !protocol);
	return failure == fail_open ? PORT_WS_NONE : route_handle;
}

/* Check the destination in the Windows IPv4 socket address. */
static int route_connect(port_ws_socket s, const void *address, int length)
{
	assert(s == route_handle && length == PORT_TEST_IPV4_SOCKET_ADDRESS_BYTES);
	assert(!memcmp((const unsigned char *)address + PORT_TEST_IPV4_ADDRESS_OFFSET, destination, sizeof(destination)));
	return failure == fail_connect ? -1 : 0;
}

/* Return the selected Windows address family and known IPv4 bytes. */
static int route_own_address(port_ws_socket s, void *address, int *length)
{
	assert(s == route_handle && failure != fail_connect);
	memset(address, 0, *length);
	memcpy(address, &local_family, sizeof(local_family));
	memcpy((unsigned char *)address + PORT_TEST_IPV4_ADDRESS_OFFSET, local, sizeof(local));
	return failure == fail_address ? -1 : 0;
}

/* Count how often the lookup releases its socket. */
static int route_close(port_ws_socket s)
{
	assert(s == route_handle);
	closes++;
	return 0;
}

/* Replace socket library startup with the four calls used by the lookup. */
static void install_route_calls(void)
{
	ws_socket = route_socket;
	ws_connect = route_connect;
	ws_own_address = route_own_address;
	ws_close = route_close;
	ws_up = 1;
}

/* Look up the way to destination with this address family and this failure,
   and check that the lookup returns expected. Only a successful IPv4 lookup
   may change the caller's address. A socket that was opened must be closed
   once. */
static void check_route(unsigned short family, enum route_failure fail, int expected)
{
	unsigned char from[sizeof(destination)];
	memcpy(from, destination, sizeof(from));
	local_family = family;
	failure = fail;
	closes = 0;
	assert(port_net_host_way_to(destination, from) == expected);
	assert(!memcmp(from, expected == 0 ? local : destination, sizeof(from)));
	assert(closes == (fail != fail_open));
}

/* These waits must succeed without reaching the shared error handlers. */
int port_net_record(int reason, int detail)
{
	(void)reason;
	(void)detail;
	abort();
}

int PORT_NET_CALL port_net_fail(int reason)
{
	return port_net_record(reason, 0);
}

/* Report the first socket readable and writable and both others failed. */
static int select_ready(int unused, struct port_ws_set *read_set, struct port_ws_set *write_set,
	struct port_ws_set *failed_set, const struct port_ws_time *limit)
{
	assert(!unused && limit && limit->seconds == 1 && limit->microseconds == 500000);
	assert(read_set->count == 1 && read_set->sockets[0] == 1);
	assert(write_set->count == 2 && write_set->sockets[0] == 1 && write_set->sockets[1] == 2);
	assert(failed_set->count == 3 && failed_set->sockets[0] == 1 &&
		failed_set->sockets[1] == 2 && failed_set->sockets[2] == 3);
	write_set->count = 1;
	failed_set->count = 2;
	failed_set->sockets[0] = 2;
	failed_set->sockets[1] = 3;
	return 4;
}

/* Count a socket ready in two ways once and report failure only when requested. */
static void check_wait_sets(void)
{
	const int sockets[] = { 1, 2, 3 };
	const unsigned char wanted[] = { PORT_NET_READ | PORT_NET_WRITE, PORT_NET_WRITE, PORT_NET_ERROR };
	unsigned char ready[3] = { 0xff, 0xff, 0xff };
	ws_select = select_ready;
	assert(port_net_host_wait(3, sockets, wanted, ready, 1500) == 2);
	assert(ready[0] == wanted[0] && !ready[1] && ready[2] == PORT_NET_ERROR);
}

int main(void)
{
	check_second_state();
	pthread_once(&ws_once, install_route_calls);
	check_wait_sets();
	check_route(PORT_WS_IPV4, route_ok, 0);
	check_route(PORT_WS_IPV6, route_ok, -1);
	check_route(0, route_ok, -1);
	check_route(PORT_WS_IPV4, fail_open, -1);
	check_route(PORT_WS_IPV4, fail_connect, -1);
	check_route(PORT_WS_IPV4, fail_address, -1);
	puts("Windows route address: pass");
	return 0;
}
