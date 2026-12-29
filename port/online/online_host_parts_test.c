/* Check two parts of the host side without opening sockets.
   port_test_udp_free (online_native_test_host_posix.h) must refuse a port
   above 65535 before it asks for a socket. The packet trace
   (online_host_trace.c) must show at most the first 16 bytes of a datagram.
   On Linux, build from the root with
   clang -std=c99 -DPORT_ONLINE_NATIVE -ffunction-sections -Wl,--gc-sections -Wl,--wrap=socket -pthread \
       port/online/online_host_parts_test.c port/online/online_host_trace.c -o build/online_host_parts_test
   The linker drops the unused host calls and their runtime dependencies. */
#include "online_native_test_host.c"
#include <assert.h>

static int attempts;

/* Count attempts to open a socket and simulate a host with none left. */
int __wrap_socket(int family, int type, int protocol)
{
	assert(family == AF_INET && type == SOCK_DGRAM && !protocol);
	attempts++;
	return -1;
}

unsigned int PORT_NET_CALL port_net_milliseconds(void) { return 0; }
int port_net_host_last_reason(void) { return PORT_NET_ERROR_OTHER; }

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
	assert(!port_test_udp_free(65536) && attempts == 0);
	assert(!port_test_udp_free(65535) && attempts == 1);
	setenv("PORT_ONLINE_TRACE_PACKETS", "1", 1);
	check_prefix(NULL, 1, "[]");
	check_prefix(bytes, -1, "[]");
	check_prefix(bytes, 0, "[]");
	check_prefix(bytes, 3, "[01abff]");
	check_prefix(bytes, 17, "[01abff0000000000000000000000007e]");
	puts("port limits and packet trace: pass");
	return 0;
}
