/* Check broadcast destinations, POSIX port and wait limits and the packet trace without opening sockets.
   port_test_udp_free (online_native_test_host_posix.h) must refuse a port
   above 65535 before it asks for a socket. A wait must accept all three
   of the game's socket sets together. The packet trace
   (online_host_trace.c) must name close notices, keep unknown kinds
   numeric and show at most the first 16 bytes of a datagram.
   build_test.py --native runs this test. To run it alone on Linux, build from the root with
   clang -std=c99 -DPORT_ONLINE_NATIVE -ffunction-sections -Wl,--gc-sections,--wrap=socket,--wrap=bind -pthread \
       port/online/online_host_parts_test.c port/online/online_host.c port/online/online_host_posix.c \
       port/online/online_host_cards.c port/online/online_host_trace.c port/online/online_host_lag.c -o build/online_host_parts_test
   The linker drops the unused host calls and their runtime dependencies. */
#include "online_native_test_host.c"
#include "online_host_system.h"
#include <assert.h>
#include <errno.h>

static int attempts;
static unsigned int first_free_port, taken;

int port_host_fault_stack(void) { return 0; }
void port_voice_read_settings(void) {}

/* The base chooser needs a descriptor it can close. The free port check
   below sees a host with no sockets left. */
int __wrap_socket(int family, int type, int protocol)
{
	if (type == (SOCK_DGRAM | SOCK_CLOEXEC))
		return dup(STDOUT_FILENO);
	assert(family == AF_INET && type == SOCK_DGRAM && !protocol);
	attempts++;
	return -1;
}

int __wrap_bind(int s, const struct sockaddr *address, socklen_t size)
{
	assert(s >= 0 && address->sa_family == AF_INET && size == sizeof(struct sockaddr_in));
	unsigned int port = ntohs(((const struct sockaddr_in *)address)->sin_port);
	if (port >= first_free_port && port != taken)
		return 0;
	errno = EADDRINUSE;
	return -1;
}

static void check_broadcast_bases(void)
{
	static const struct {
		unsigned int first;
		const char *setting, *others;
		int count;
		unsigned int bases[5];
	} cases[] = {
		{ 31000, "", "", 1, { 30000 } },
		{ 31100, "", "", 2, { 30100, 30000 } },
		{ 31200, "", "", 3, { 30200, 30000, 30100 } },
		{ 31300, "", "", 4, { 30300, 30000, 30100, 30200 } },
		{ 31300, "", "30100,40000,40000", 5, { 30300, 30000, 30100, 40000, 30200 } },
		{ 31300, "30300", "30100,30100", 2, { 30300, 30100 } }
	};
	struct port_net_way ways[PORT_NET_WAYS_MAX];
	unsetenv("PORT_ONLINE_BROADCAST");
	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
	{
		first_free_port = cases[i].first;
		setenv("PORT_ONLINE_PORT_BASE", cases[i].setting, 1);
		setenv("PORT_ONLINE_LINK_BASES", cases[i].others, 1);
		port_net_base_anew();
		assert(port_net_link() == 0 && !port_net_base_refused());
		assert(port_net_broadcast(ways, PORT_NET_WAYS_MAX) == cases[i].count);
		for (int j = 0; j < cases[i].count; j++)
			assert(ways[j].base == cases[i].bases[j]);
		assert(port_net_broadcast(ways, 1) == 1 && ways[0].base == cases[i].bases[0]);
	}
	/* A long list can fill the caller's buffer. Keep the named destinations first. */
	first_free_port = 31300;
	unsetenv("PORT_ONLINE_PORT_BASE");
	setenv("PORT_ONLINE_BROADCAST", "192.0.2.1,192.0.2.2", 1);
	setenv("PORT_ONLINE_LINK_BASES", "40000", 1);
	port_net_base_anew();
	assert(port_net_broadcast(ways, 6) == 6);
	assert(ways[2].base == 40000 && ways[5].base == 40000 && ways[5].address[3] == 2);
	assert(port_net_broadcast(ways, 10) == 10);
	assert(ways[6].base == 30100 && ways[6].address[3] == 1 && ways[9].base == 30200 && ways[9].address[3] == 2);
}

static void check_bind_reports(void)
{
	static const struct { unsigned int first, port; int probe_only; } cases[] = {
		{ 31000, 1002, 1 }, { 31100, 1001, 0 }, { 65535, 1002, 0 }
	};
	struct port_net_address any = { .family = PORT_NET_FAMILY_IPV4 };
	FILE *errors = stderr;
	int s = port_net_socket(PORT_NET_FAMILY_IPV4, PORT_NET_DATAGRAM);
	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
	{
		unsigned int base;
		char *line = NULL;
		size_t size;
		taken = 0;
		first_free_port = cases[i].first;
		port_net_base_anew();
		assert(!port_net_title(NULL, &base));
		taken = base + cases[i].port;
		port_write_be16(any.port, taken);
		stderr = open_memstream(&line, &size);
		assert(stderr && port_net_bind(s, &any) == -1);
		port_net_report_bind(cases[i].port, &any);
		port_net_report_bind(cases[i].port, &any);
		fclose(stderr);
		stderr = errors;
		assert(port_net_last_detail() == EADDRINUSE && size && strchr(line, '\n') == line + size - 1);
		if (cases[i].probe_only)
		{
			assert(!strstr(line, "System Link stays closed") && !strstr(line, "every second"));
			assert(strstr(line, "Probes and hellos") && strstr(line, "tries again when"));
		}
		else
			assert(strstr(line, "System Link stays closed") && strstr(line, "every second"));
		free(line);
	}
	{
		unsigned int base;
		char *line = NULL;
		size_t size;
		taken = 0;
		first_free_port = 31000;
		port_net_base_anew();
		assert(!port_net_title(NULL, &base) && base == 30000);
		taken = base + PORT_NET_PROBE_PORT;
		port_write_be16(any.port, taken);
		stderr = open_memstream(&line, &size);
		assert(stderr && port_net_bind(s, &any) == -1);
		port_net_report_bind(PORT_NET_PROBE_PORT, &any);
		fclose(stderr);
		stderr = errors;
		assert(strstr(line, "Probes and hellos"));
		free(line);
		line = NULL;
		taken = base + PORT_NET_PORT_FIRST;
		port_write_be16(any.port, taken);
		stderr = open_memstream(&line, &size);
		assert(stderr && port_net_bind(s, &any) == -1);
		port_net_report_bind(PORT_NET_PORT_FIRST, &any);
		port_net_report_bind(PORT_NET_PROBE_PORT, &any);
		fclose(stderr);
		stderr = errors;
		assert(size && strchr(line, '\n') == line + size - 1 && strstr(line, "System Link stays closed"));
		free(line);
		line = NULL;
		taken = 0;
		stderr = open_memstream(&line, &size);
		assert(stderr && port_net_bind(s, &any) == 0);
		fclose(stderr);
		stderr = errors;
		assert(strstr(line, "the port came free"));
		free(line);
	}
	port_net_close(s);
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

/* Check the frame name or the hex prefix in one packet trace line. */
static void check_trace(const struct port_net_frame *frame, const void *buffer, int length, const char *expected)
{
	FILE *errors = stderr;
	char *line = NULL;
	size_t size;
	stderr = open_memstream(&line, &size);
	assert(stderr);
	port_net_trace_packet(PORT_NET_TRACE_SEND, 0, frame, buffer, length, NULL, 0);
	fclose(stderr);
	stderr = errors;
	assert(strstr(line, expected) && !strstr(line, "(failed"));
	free(line);
}

int main(void)
{
	struct port_net_frame frame = { .kind = PORT_NET_FRAME_CLOSE };
	static const unsigned char bytes[17] = { 0x01, 0xab, 0xff, [15] = 0x7e, [16] = 0x42 };
	check_test_address();
	assert(!port_test_udp_free(65536) && attempts == 0);
	assert(!port_test_udp_free(65535) && attempts == 1);
	setenv("PORT_ONLINE_ADDRESS", "127.0.0.1", 1);
	check_broadcast_bases();
	check_bind_reports();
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
	check_trace(NULL, NULL, 1, "[]");
	check_trace(NULL, bytes, -1, "[]");
	check_trace(NULL, bytes, 0, "[]");
	check_trace(NULL, bytes, 3, "[01abff]");
	check_trace(NULL, bytes, 17, "[01abff0000000000000000000000007e]");
	check_trace(&frame, "\0", 1, "s=0 close 1 bytes");
	frame.sequence[0] = 1;
	frame.sequence[1] = 2;
	check_trace(&frame, "\0", 1, "seq=513");
	frame.kind = 255;
	check_trace(&frame, bytes, 1, "s=0 kind 255 1 bytes");
	puts("port limits and packet trace: pass");
	return 0;
}
