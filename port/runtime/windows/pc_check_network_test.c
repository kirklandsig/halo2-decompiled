/* Test check-pc's packet checks (look_at_packets) with simulated sockets on 64-bit Linux.
   A run prints nothing. Its exit status is 0, or the line of the CHECK that failed.
   clang -std=c99 -O1 -fms-extensions -Wno-ignored-attributes -Iport/platform \
       -ffunction-sections -fdata-sections -Wl,--gc-sections port/runtime/windows/pc_check_network_test.c \
       -o build/pc_check_network_test && build/pc_check_network_test
*/
#define _WIN32
#define PORT_ONLINE_NATIVE
#include "pc_check_network.c"

#define CHECK(condition) do { if (!(condition)) return __LINE__; } while (0)

/* The sockets by the numbers that port_net_socket gives them here: 1, 2, 3 and 4 in the order in which look_at_packets asks. */
enum { STAYS = 1, LEAVES, SECOND, SENDER };
static struct
{
	int sockets, closed[SENDER + 1];
	int stays_port, leaves_port;	/* the last one that each asked for */
	int sends, reads_after_close, reads, delays;	/* sends to the closed port, reads before SENDER opens, reads after it opens, and pauses */
	/* main can deny STAYS every port, let SECOND share its port,
	   simulate an unreachable destination after LEAVES closes or withhold the reply.
	   departure_port is the only port LEAVES can get, or 0 for none. */
	int busy, duplicate, unreachable_on_first_read, timeout, departure_port;

	/* Each letter in results records a pass (P) or failure (F).
	   The first check passes if SECOND cannot take the port of STAYS.
	   The second checks for errors after close and for the reply.
	   If STAYS gets no port, the only result is F. */
	char results[3];
	int count, invalid;	/* how many results there are; whether any call was not as it should be */
} trial;

static const unsigned char this_pc[] = {127, 0, 0, 1};
enum { DELAY_AFTER_CLOSE_MS = 50, POLL_MS = 10, MOST_POLLS = 200 };

static int port_number(const struct port_net_address *address)
{
	return address->port[0] * 256 + address->port[1];
}

int PORT_NET_CALL port_net_socket(int family, int kind)
{
	trial.invalid |= family != PORT_NET_FAMILY_IPV4 || kind != PORT_NET_DATAGRAM;
	return ++trial.sockets;
}

/* Stand in for the bind: check which port each socket asks for and answer whether it gets it.
   Normally STAYS gets its third choice. LEAVES can bind only to departure_port. */
int port_net_host_bind(int socket, const struct port_net_address *address, int choosing)
{
	int port = port_number(address);
	trial.invalid |= choosing || address->family != PORT_NET_FAMILY_IPV4 || memcmp(address->address, this_pc, sizeof(this_pc));
	if (socket == STAYS)
	{
		trial.invalid |= port != (trial.stays_port ? trial.stays_port + 1 : FIRST_TEST_PORT);
		trial.stays_port = port;
		return trial.busy || port < FIRST_TEST_PORT + 2 ? -1 : 0;
	}
	if (socket == SECOND)
	{
		trial.invalid |= port != trial.stays_port;
		return trial.duplicate ? 0 : -1;
	}
	if (socket == LEAVES)
	{
		trial.invalid |= !trial.closed[SECOND] || port != (trial.leaves_port ? trial.leaves_port : trial.stays_port) + 1;
		trial.leaves_port = port;
		return port == trial.departure_port ? 0 : -1;
	}
	trial.invalid |= socket != SENDER || port != 0;
	return 0;
}

int port_net_host_close(int socket)
{
	trial.closed[socket]++;
	return 0;
}

int port_net_host_send_frame(int socket, const struct port_net_frame *frame, const void *data,
	int length, const struct port_net_address *to)
{
	int port = port_number(to);
	trial.invalid |= length != 4 || memcmp(frame->magic, "port", 4) || frame->kind != PORT_NET_FRAME_PLAIN;
	if (socket == STAYS)
	{
		trial.invalid |= !trial.closed[LEAVES] || port != trial.leaves_port || memcmp(data, "gone", 4);
		trial.sends++;
	}
	else
		trial.invalid |= socket != SENDER || port != trial.stays_port || memcmp(data, "back", 4);
	return length;
}

/* Unless simulating a timeout, deliver an unrelated packet and one empty poll before the reply. */
int port_net_host_read_frame(int socket, struct port_net_frame *frame, void *data,
	int length, struct port_net_address *from, int no_wait)
{
	trial.invalid |= socket != STAYS || !no_wait || length < 4;
	if (trial.sockets < SENDER)
	{
		trial.reads_after_close++;
		return -1;
	}
	trial.reads++;
	if (trial.timeout || trial.reads == 2)
		return -1;
	memcpy(data, trial.reads == 1 ? "else" : "back", 4);
	return 4;
}

int port_net_host_last_reason(void)
{
	return trial.unreachable_on_first_read && trial.reads_after_close == 1 ?
		PORT_NET_ERROR_UNREACHABLE : PORT_NET_ERROR_WOULD_BLOCK;
}

int port_net_host_last_detail(void) { return 1; }

void pause_ms(long milliseconds)
{
	trial.invalid |= milliseconds != (trial.delays ? POLL_MS : DELAY_AFTER_CLOSE_MS);
	trial.delays++;
}

void result(char kind, const char *format, ...)
{
	if (trial.count < 2)
		trial.results[trial.count++] = kind;
	else
		trial.invalid = 1;
}

int main(void)
{
	trial.busy = 1;
	look_at_packets();
	CHECK(!trial.invalid && trial.stays_port == LAST_STAYS_PORT && !strcmp(trial.results, "F"));

	memset(&trial, 0, sizeof(trial));
	look_at_packets();
	CHECK(!trial.invalid && trial.leaves_port == LAST_LEAVES_PORT && !strcmp(trial.results, "PP"));
	CHECK(trial.sends == SENDS_AFTER_CLOSE && trial.reads_after_close == ERROR_READ_LIMIT);
	CHECK(trial.reads == 3 && trial.delays == 2);
	CHECK(trial.closed[STAYS] == 1 && trial.closed[SENDER] == 1);

	memset(&trial, 0, sizeof(trial));
	trial.departure_port = FIRST_TEST_PORT + 4;
	trial.duplicate = 1;
	look_at_packets();
	CHECK(!trial.invalid && trial.leaves_port == trial.departure_port && !strcmp(trial.results, "FP"));

	memset(&trial, 0, sizeof(trial));
	trial.unreachable_on_first_read = 1;
	look_at_packets();
	CHECK(!trial.invalid && !strcmp(trial.results, "PF") && trial.reads == 3);

	memset(&trial, 0, sizeof(trial));
	trial.timeout = 1;
	look_at_packets();
	CHECK(!trial.invalid && !strcmp(trial.results, "PF") && trial.reads == MOST_POLLS && trial.delays == 1 + MOST_POLLS);
	return 0;
}
