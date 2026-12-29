/* Check the POSIX port and wait limits and the packet trace without opening sockets.
   port_test_udp_free (online_native_test_host_posix.h) must refuse a port
   above 65535 before it asks for a socket. A wait must accept all three
   of the game's socket sets together. The packet trace
   (online_host_trace.c) must show at most the first 16 bytes of a datagram.
   build_test.py --native runs this test. To run it alone on Linux, build from the root with
   clang -std=c99 -DPORT_ONLINE_NATIVE -ffunction-sections -Wl,--gc-sections -Wl,--wrap=socket -pthread \
       port/online/online_host_parts_test.c port/online/online_host.c port/online/online_host_posix.c \
       port/online/online_host_trace.c port/online/online_host_lag.c -o build/online_host_parts_test
   The linker drops the unused host calls and their runtime dependencies. */
#include "online_native_test_host.c"
#include "online_host_system.h"
#include <assert.h>

static int attempts;

/* Count attempts to open a socket and simulate a host with none left. */
int __wrap_socket(int family, int type, int protocol)
{
	assert(family == AF_INET && type == SOCK_DGRAM && !protocol);
	attempts++;
	return -1;
}

/* poll ignores negative descriptors, so even a full wait needs no open sockets. */
static void check_wait_limit(void)
{
	int sockets[PORT_NET_WAIT_MAX];
	unsigned char wanted[PORT_NET_WAIT_MAX], ready[PORT_NET_WAIT_MAX];
	int i;
	for (i = 0; i < PORT_NET_WAIT_MAX; i++)
	{
		sockets[i] = -1;
		wanted[i] = PORT_NET_READ;
	}
	assert(port_net_host_wait(PORT_NET_WAIT_MAX, sockets, wanted, ready, 0) == 0);
	assert(port_net_host_wait(PORT_NET_WAIT_MAX + 1, NULL, NULL, NULL, 0) == -1);
	assert(port_net_last_reason() == PORT_NET_ERROR_OTHER);
}

/* Check network byte order and that a second address clears both fields. */
static void check_test_address(void)
{
	struct sockaddr_in address;
	static const unsigned char host[] = { 127, 0, 0, 2 }, port[] = { 0x12, 0x34 };
	port_test_address(&address, 0x7f000002u, 0x1234);
	assert(address.sin_family == AF_INET);
	assert(!memcmp(&address.sin_addr.s_addr, host, sizeof(host)));
	assert(!memcmp(&address.sin_port, port, sizeof(port)));
	port_test_address(&address, INADDR_ANY, 0);
	assert(address.sin_family == AF_INET && !address.sin_addr.s_addr && !address.sin_port);
}

/* Check where the hex prefix ends, including a missing or empty payload. */
static void check_prefix(const void *buffer, int length, const char *expected)
{
	FILE *errors = stderr;
	char *line = NULL;
	size_t size;
	stderr = open_memstream(&line, &size);
	assert(stderr);
	port_net_trace_packet(PORT_NET_TRACE_SEND, 0, NULL, buffer, length, NULL, 0);
	fclose(stderr);
	stderr = errors;
	assert(strstr(line, expected));
	free(line);
}

int main(void)
{
	static const unsigned char bytes[17] = { 0x01, 0xab, 0xff, [15] = 0x7e, [16] = 0x42 };
	check_test_address();
	assert(!port_test_udp_free(65536) && attempts == 0);
	assert(!port_test_udp_free(65535) && attempts == 1);
	check_wait_limit();
	/* A regression here would wait forever. */
	alarm(5);
	for (int lag = 1; lag >= 0; lag--)
	{
		setenv("PORT_ONLINE_LAG", lag ? "1" : "0", 1);
		port_net_lag_read_settings();
		assert(port_net_lag_on() == lag);
		assert(port_net_wait(0, NULL, NULL, NULL, 0) == 0);
		assert(port_net_wait(0, NULL, NULL, NULL, -1) == -1);
		assert(port_net_last_reason() == PORT_NET_ERROR_OTHER);
	}
	alarm(0);
	setenv("PORT_ONLINE_TRACE_PACKETS", "1", 1);
	check_prefix(NULL, 1, "[]");
	check_prefix(bytes, -1, "[]");
	check_prefix(bytes, 0, "[]");
	check_prefix(bytes, 3, "[01abff]");
	check_prefix(bytes, 17, "[01abff0000000000000000000000007e]");
	puts("port limits and packet trace: pass");
	return 0;
}
