/* port: what a real Windows PC does to the online folder's host code and
   Wine does not show: the socket library's own errors, two programs on one
   port, the network adapters of a real PC, and a headset that is pulled
   out, plugged in late or hangs. A program of its own beside
   online_native_test.cpp (build_test.py --windows --wine builds and runs
   it); plain C, only for Windows.

   The sockets: some calls of the socket library are handed to stand-ins of
   this file (port_net_host_stand_in) that answer as the library's public
   description says Windows does, or refuse what it refuses; the rest go to
   the library underneath. The headset: the stand-in for the wave devices
   (online_native_test_server_windows.h), whose devices go away while
   PORT_TEST_WAVE_GONE is set.

   Start at main for the list of tests. The first section defines the socket
   stand-ins. The socket tests start at test_sockets and the headset tests
   at test_headset. */

#if defined(PORT_ONLINE_NATIVE) && defined(_WIN32)

#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "online_host.h"
#include "online_host_system.h"
#include "voice_codec.h"
#include "voice_sound.h"

int __cdecl _putenv(const char *text);

static int failures, passes;

static void check(int passed, const char *what)
{
	if (passed)
		passes++;
	else
		failures++;
	printf("%s: %s\n", passed ? "ok" : "FAIL", what);
	fflush(stdout);
}

/* ---- the stand-ins for the socket library ---- */

/* the library's error numbers that the stand-ins answer with. The two notices
   tell of a datagram sent earlier, at a later read or send of its socket */
enum
{
	NO_ACCESS = 10013,
	WRONG_ARGUMENT = 10022,
	NO_MORE_SOCKETS = 10024,
	WOULD_WAIT = 10035,
	UNKNOWN_OPTION = 10042,
	PORT_IN_USE = 10048,
	NETWORK_DOWN = 10050,
	NO_WAY_THERE = 10051,
	NOTICE_PASSED_ON = 10052,		/* it was passed on too often */
	NOTICE_NOT_DELIVERED = 10054,
	NO_ROOM = 10055,
	HOST_DOWN = 10064
};

#define IPV4 2
#define NO_SOCKET (~(test_socket)0)

typedef uintptr_t test_socket;
struct test_piece
{
	unsigned long length;
	char *bytes;
};

typedef int (__stdcall *error_call)(void);
typedef int (__stdcall *send_to_call)(test_socket s, struct test_piece *pieces, unsigned long count,
	unsigned long *sent, unsigned long flags, const void *to, int to_length, void *overlapped, void *routine);
typedef int (__stdcall *receive_from_call)(test_socket s, struct test_piece *pieces, unsigned long count,
	unsigned long *received, unsigned long *flags, void *from, int *from_length, void *overlapped, void *routine);
typedef int (__stdcall *send_call)(test_socket s, const char *buffer, int length, int flags);
typedef int (__stdcall *control_call)(test_socket s, unsigned long code, void *in, unsigned long in_size,
	void *out, unsigned long out_size, unsigned long *returned, void *overlapped, void *routine);
typedef int (__stdcall *address_call)(test_socket s, const void *address, int length);
typedef int (__stdcall *own_address_call)(test_socket s, void *address, int *length);
typedef int (__stdcall *option_call)(test_socket s, int level, int name, const char *value, int length);
typedef test_socket (__stdcall *socket_call)(int family, int type, int protocol);
typedef int (__stdcall *close_call)(test_socket s);

static error_call real_error;
static send_to_call real_send_to;
static receive_from_call real_receive_from;
static send_call real_send;
static control_call real_control;
static address_call real_connect, real_bind;
static own_address_call real_own_address;
static option_call real_option;
static socket_call real_socket;
static close_call real_close;

/* The stand-ins count all datagram calls. During injection every third
   call across all threads gets a notice before any queued failure. */
enum { NOTICE_INTERVAL = 3 };
static int fail_sends, fail_reads, fail_with;
static int sends, reads;
static int inject_notices, calls_during_injection;

/* the stand-ins' last failure, each thread's own as the library's is */
static long error_slot = -1;

static void set_error(int detail)
{
	port_host_set_thread_value(error_slot, (void *)(intptr_t)detail);
}

static int __stdcall fake_error(void)
{
	/* the library's own first: the system's call that reads a thread's
	   value leaves "no error" behind */
	int own = real_error(), detail = (int)(intptr_t)port_host_thread_value(error_slot);
	return detail ? detail : own;
}

/* Returns true when this call gets a simulated notice and sets the
   calling thread's error to that notice. While injection is on, every
   third call across all threads gets one. The two notices alternate. */
static int notice(void)
{
	int turn;
	if (!inject_notices)
		return 0;
	turn = __atomic_add_fetch(&calls_during_injection, 1, __ATOMIC_RELAXED);
	if (turn % NOTICE_INTERVAL)
		return 0;
	set_error(turn % 2 ? NOTICE_NOT_DELIVERED : NOTICE_PASSED_ON);
	return 1;
}

/* Counts a send or read and returns true if the stand-in must fail it. */
static int fail_datagram_call(int *calls, int *failures_left)
{
	__atomic_add_fetch(calls, 1, __ATOMIC_RELAXED);
	set_error(0);
	if (notice())
		return 1;
	if (!*failures_left)
		return 0;
	(*failures_left)--;
	set_error(fail_with);
	return 1;
}

static int __stdcall fake_send_to(test_socket s, struct test_piece *pieces, unsigned long count,
	unsigned long *sent, unsigned long flags, const void *to, int to_length, void *overlapped, void *routine)
{
	if (fail_datagram_call(&sends, &fail_sends))
		return -1;
	return real_send_to(s, pieces, count, sent, flags, to, to_length, overlapped, routine);
}

static int __stdcall fake_receive_from(test_socket s, struct test_piece *pieces, unsigned long count,
	unsigned long *received, unsigned long *flags, void *from, int *from_length, void *overlapped, void *routine)
{
	if (fail_datagram_call(&reads, &fail_reads))
		return -1;
	return real_receive_from(s, pieces, count, received, flags, from, from_length, overlapped, routine);
}

static int __stdcall fake_send(test_socket s, const char *buffer, int length, int flags)
{
	(void)s;
	(void)buffer;
	(void)length;
	(void)flags;
	set_error(fail_with);
	return -1;
}

/* the codes of the control calls: two turn the notices off, and one asks for
   the PC's adapters */
#define TELL_NOT_DELIVERED 0x9800000cu
#define TELL_PASSED_ON 0x9800000fu
#define INTERFACES 0x4004747fu

/* an adapter's flags */
#define UP 0x3				/* up, with a broadcast address */
#define UP_TUNNEL 0x11		/* up, with multicast and no broadcast address */
#define LOOPBACK 0x4

/* an entry of the library's list of adapters: the flags, then the adapter's own
   address, its broadcast address and its mask, each with its family in front */
#define ENTRY_SIZE 76
#define ENTRY_OWN 4
#define ENTRY_BROADCAST 28
#define ENTRY_MASK 52
#define IPV4_SOCKET_ADDRESS_BYTES 16
#define ADDRESS_OFFSET 4		/* The IPv4 address follows the family and port. */

struct adapter
{
	unsigned int flags;
	unsigned char own[4], mask[4];
};

/* how often each notice was turned off: [0] a datagram not delivered,
   [1] one passed on too often */
static int asked_off[2];
static const struct adapter *adapters;
static int adapter_count;
static const unsigned char *way_out; /* the address the system sends from, NULL: no way */

static int __stdcall fake_control(test_socket s, unsigned long code, void *in, unsigned long in_size,
	void *out, unsigned long out_size, unsigned long *returned, void *overlapped, void *routine)
{
	set_error(0);
	if (code == TELL_NOT_DELIVERED || code == TELL_PASSED_ON)
	{
		unsigned long on = 1;
		if (in && in_size == 4)
			memcpy(&on, in, 4);
		if (!on)
			__atomic_add_fetch(&asked_off[code == TELL_PASSED_ON], 1, __ATOMIC_RELAXED);
		return 0;
	}
	if (code == INTERFACES && adapters)
	{
		const unsigned short family = IPV4;
		unsigned char *entry = (unsigned char *)out;
		int i;
		if (adapter_count < 0 || out_size < (unsigned long)adapter_count * ENTRY_SIZE)
		{
			set_error(NO_ROOM);
			return -1;
		}
		memset(out, 0, (size_t)adapter_count * ENTRY_SIZE);
		for (i = 0; i < adapter_count; i++, entry += ENTRY_SIZE)
		{
			memcpy(entry, &adapters[i].flags, 4);
			memcpy(entry + ENTRY_OWN, &family, 2);
			memcpy(entry + ENTRY_OWN + ADDRESS_OFFSET, adapters[i].own, 4);
			memcpy(entry + ENTRY_BROADCAST, &family, 2);
			memset(entry + ENTRY_BROADCAST + ADDRESS_OFFSET, 0xff, 4);
			memcpy(entry + ENTRY_MASK, &family, 2);
			memcpy(entry + ENTRY_MASK + ADDRESS_OFFSET, adapters[i].mask, 4);
		}
		*returned = (unsigned long)adapter_count * ENTRY_SIZE;
		return 0;
	}
	return real_control(s, code, in, in_size, out, out_size, returned, overlapped, routine);
}

/* how many sockets the system still gives, and how many are open */
static int sockets_left, sockets_open;

static test_socket __stdcall fake_socket(int family, int type, int protocol)
{
	set_error(0);
	if (sockets_left-- > 0)
	{
		test_socket s = real_socket(family, type, protocol);
		sockets_open += s != NO_SOCKET;
		return s;
	}
	set_error(NO_MORE_SOCKETS);
	return NO_SOCKET;
}

static int __stdcall fake_close(test_socket s)
{
	set_error(0);
	sockets_open--;
	return real_close(s);
}

/* fake_connect remembers the destination so fake_own can return the
   source address of a route that serves just one peer on a private network. */
static unsigned char last_destination[4];
static const unsigned char private_peer[4] = { 198, 51, 100, 212 };
static const unsigned char *private_peer_source;

static int __stdcall fake_connect(test_socket s, const void *address, int length)
{
	(void)s;
	(void)length;
	memcpy(last_destination, (const char *)address + ADDRESS_OFFSET, sizeof(last_destination));
	set_error(0);
	if (way_out)
		return 0;
	set_error(NO_WAY_THERE);
	return -1;
}

/* Stand in for getsockname and return the local address chosen for the last destination. */
static int __stdcall fake_own(test_socket s, void *address, int *length)
{
	const unsigned short family = IPV4;
	(void)s;
	set_error(0);
	memset(address, 0, IPV4_SOCKET_ADDRESS_BYTES);
	memcpy(address, &family, 2);
	const unsigned char *source = way_out;
	if (private_peer_source && !memcmp(last_destination, private_peer, sizeof(private_peer)))
		source = private_peer_source;
	memcpy((char *)address + ADDRESS_OFFSET, source, sizeof(last_destination));
	*length = IPV4_SOCKET_ADDRESS_BYTES;
	return 0;
}

/* Windows's rule for one port: a second socket may have it unless the
   first, or the second, asked for it alone (Wine's sockets are its host's
   and never share a port this way). known: the sockets that asked for a port,
   or how to have it, while fake_option and fake_bind stand in; they do so in
   test_one_port alone, which opens five on one thread */
#define SOCKET_LEVEL 0xffff
#define SHARED 0x0004
#define ALONE (~SHARED)
static struct
{
	test_socket s;
	int alone, bound;
	unsigned char port[2];
} known[16];
static int known_count, alone_refused;		/* alone_refused: the system does not know ALONE */

static int place_of(test_socket s)
{
	int i;
	for (i = 0; i < known_count && known[i].s != s; i++)
		;
	if (i == known_count)
	{
		memset(&known[i], 0, sizeof(known[i]));
		known[known_count++].s = s;
	}
	return i;
}

static int __stdcall fake_option(test_socket s, int level, int name, const char *value, int length)
{
	set_error(0);
	if (level == SOCKET_LEVEL && name == ALONE && length == 4)
	{
		int on;
		memcpy(&on, value, 4);
		if (alone_refused)
		{
			set_error(UNKNOWN_OPTION);
			return -1;
		}
		known[place_of(s)].alone = on != 0;
		return 0;
	}
	if (level == SOCKET_LEVEL && name == SHARED && known[place_of(s)].alone)
	{
		set_error(WRONG_ARGUMENT); /* the two exclude each other */
		return -1;
	}
	return real_option(s, level, name, value, length);
}

static int __stdcall fake_bind(test_socket s, const void *address, int length)
{
	int at = place_of(s), i;
	(void)length;
	set_error(0);
	memcpy(known[at].port, (const char *)address + 2, 2);
	for (i = 0; i < known_count; i++)
	{
		if (i == at || !known[i].bound || memcmp(known[i].port, known[at].port, 2))
			continue;
		if (known[i].alone || known[at].alone)
		{
			set_error(known[i].alone && !known[at].alone ? NO_ACCESS : PORT_IN_USE);
			return -1;
		}
	}
	known[at].bound = 1;
	return 0;
}

static void stand_in(const char *name, void *call, void *was)
{
	if (!port_net_host_stand_in(name, call, was))
		check(0, name);
}

/* ---- the sockets ---- */

/* Returns a datagram socket bound to a loopback port and fills in its
   address. Returns -1 if all 200 attempts to bind fail. */
static int bound_socket(struct port_net_address *address)
{
	enum { first_port = 21000, port_count = 20000, process_stride = 131, attempt_stride = 7, bind_attempts = 200 };
	static unsigned int turn;
	int tries, s = port_net_socket(PORT_NET_FAMILY_IPV4, PORT_NET_DATAGRAM);
	memset(address, 0, sizeof(*address));
	address->family = PORT_NET_FAMILY_IPV4;
	address->address[0] = 127;
	address->address[3] = 1;
	for (tries = 0; tries < bind_attempts; tries++)
	{
		unsigned int port = first_port + ((unsigned int)port_net_host_process() * process_stride +
			__atomic_add_fetch(&turn, 1, __ATOMIC_RELAXED) * attempt_stride) % port_count;
		address->port[0] = (unsigned char)(port >> 8);
		address->port[1] = (unsigned char)port;
		if (!port_net_bind(s, address))
		{
			port_net_set_nonblocking(s, 1); /* a datagram that never comes must not hold the test */
			return s;
		}
	}
	port_net_close(s);
	return -1;
}

static void pause_ms(long milliseconds)
{
	struct timespec wait = { milliseconds / 1000, milliseconds % 1000 * 1000000 };
	nanosleep(&wait, NULL);
}

/* Reads an expected datagram and returns the number of bytes copied into
   data, or -1 on failure. On a nonblocking socket it retries for up to
   half a second if the read would block. */
static int receive(int s, char *data, int room)
{
	struct port_net_address from;
	struct port_net_frame frame;
	unsigned int start = port_net_milliseconds();
	int result;
	memset(data, 0, (size_t)room);
	while ((result = port_net_receive_frame(s, &frame, data, room, &from)) == -1 &&
		port_net_last_reason() == PORT_NET_ERROR_WOULD_BLOCK && port_net_milliseconds() - start < 500)
		pause_ms(5);
	return result;
}

/* one read without retrying; the socket must be nonblocking to avoid waiting */
static int receive_now(int s)
{
	struct port_net_address from;
	struct port_net_frame frame;
	char data[64];
	return port_net_receive_frame(s, &frame, data, sizeof(data), &from);
}

/* two datagram sockets, and where the second is reached */
struct pair
{
	int a, b;
	struct port_net_address there;
	struct port_net_frame frame;
};

static int send_there(const struct pair *pair, const char *text)
{
	return port_net_send_frame(pair->a, &pair->frame, text, (int)strlen(text), &pair->there);
}

/* the second socket reads that text whole */
static int arrives(const struct pair *pair, const char *text)
{
	char data[64];
	int length = receive(pair->b, data, sizeof(data));
	return length == (int)strlen(text) && !memcmp(data, text, (size_t)length);
}

/* a failure that says to try again later, in this host's number for it */
static int would_wait(int result)
{
	return result == -1 && port_net_last_reason() == PORT_NET_ERROR_WOULD_BLOCK && port_net_last_detail() == WOULD_WAIT;
}

/* A nonblocking call must stop before this bound. A blocking read must pass that many notices. */
enum { NOTICE_BURST = 3, NOTICE_FLOOD = 1000000, NONBLOCKING_RETRY_BOUND = 200 };

/* a notice in place of a send's own answer */
static void test_notices_at_a_send(const struct pair *pair)
{
	const char *text = "still sent";
	int i, result;
	for (i = 0; i < 2; i++)
	{
		fail_with = i ? NOTICE_PASSED_ON : NOTICE_NOT_DELIVERED;
		fail_sends = NOTICE_BURST;
		sends = 0;
		result = send_there(pair, text);
		check(result == (int)strlen(text) && sends == NOTICE_BURST + 1,
			i ? "a send that got the notice of a datagram passed on too often is made again"
			: "a send that got the notice of a datagram not delivered is made again");
		check(arrives(pair, text), "and its datagram arrives, once");
	}
	fail_with = NOTICE_NOT_DELIVERED;
	fail_sends = NOTICE_FLOOD;
	sends = 0;
	check(would_wait(send_there(pair, "never")) && sends > 1 && sends < NONBLOCKING_RETRY_BOUND,
		"a send that gets nothing but notices gives up in the end, as one that would wait");
	fail_sends = 0;
}

static void test_notices_at_a_read(const struct pair *pair)
{
	int i;
	fail_with = NOTICE_PASSED_ON;
	send_there(pair, "after notices");
	fail_reads = NOTICE_BURST;
	reads = 0;
	check(arrives(pair, "after notices") && reads >= NOTICE_BURST + 1,
		"a read passes over the notices of datagrams passed on too often");
	for (i = 0; i < 2; i++)
	{
		/* anyone can cause them, so a flood of them is no failure of the
		   socket, whose own datagram is still there after it */
		fail_with = i ? NOTICE_PASSED_ON : NOTICE_NOT_DELIVERED;
		send_there(pair, "after a flood");
		pause_ms(20);
		fail_reads = NOTICE_FLOOD;
		reads = 0;
		check(would_wait(receive_now(pair->b)) && reads > 1 && reads < NONBLOCKING_RETRY_BOUND,
			i ? "the read reports 'would block' after repeated notices that a datagram was forwarded too many times"
			: "the read reports 'would block' after repeated notices that a datagram was not delivered");
		fail_reads = 0;
		check(arrives(pair, "after a flood"), "The next datagram is read after the flood.");
	}
	port_net_set_nonblocking(pair->b, 0);
	send_there(pair, "waited for");
	fail_reads = NONBLOCKING_RETRY_BOUND;
	reads = 0;
	check(arrives(pair, "waited for") && reads == NONBLOCKING_RETRY_BOUND + 1,
		"a blocking read continues past the nonblocking retry bound");
	fail_reads = 0;
	port_net_set_nonblocking(pair->b, 1);
}

static void test_failures_of_a_send(const struct pair *pair, int stream)
{
	static const struct
	{
		int detail, reason;
		const char *what;
	} rows[] = {
		{ NO_ROOM, PORT_NET_ERROR_WOULD_BLOCK, "no room for a datagram now: a send that would wait" },
		{ WOULD_WAIT, PORT_NET_ERROR_WOULD_BLOCK, "a send that would wait" },
		{ NETWORK_DOWN, PORT_NET_ERROR_UNREACHABLE, "the network adapter off (a cable, a sleep): no route" },
		{ HOST_DOWN, PORT_NET_ERROR_UNREACHABLE, "the far host known to be down: no route" },
		{ NO_WAY_THERE, PORT_NET_ERROR_UNREACHABLE, "no way to the far network: no route" },
		{ NO_ACCESS, PORT_NET_ERROR_OTHER, "a send a firewall refuses: another failure" },
	};
	int i, result;
	for (i = 0; i < (int)(sizeof(rows) / sizeof(rows[0])); i++)
	{
		fail_with = rows[i].detail;
		fail_sends = 1;
		sends = 0;
		result = send_there(pair, "x");
		check(result == -1 && sends == 1 && port_net_last_reason() == rows[i].reason &&
			port_net_last_detail() == rows[i].detail, rows[i].what);
		fail_sends = 0;
	}
	stand_in("send", (void *)fake_send, &real_send);
	fail_with = NO_ROOM;
	result = port_net_send(stream, "x", 1);
	check(result == -1 && port_net_last_reason() == PORT_NET_ERROR_WOULD_BLOCK, "no room on a stream: a send that would wait");
	stand_in("send", (void *)real_send, NULL);
	set_error(0);
}

static void test_sockets(void)
{
	const int untracked_socket = 0x7ffffff0;
	struct pair pair;
	struct port_net_address here;
	int stream;

	asked_off[0] = asked_off[1] = 0;
	pair.a = bound_socket(&here);
	pair.b = bound_socket(&pair.there);
	memset(&pair.frame, 0x11, sizeof(pair.frame));
	check(pair.a >= 0 && pair.b >= 0, "two datagram sockets on the loopback interface");
	check(asked_off[0] == 2 && asked_off[1] == 2,
		"every datagram socket has both notices turned off: a datagram not delivered, and one passed on too often");
	stream = port_net_socket(PORT_NET_FAMILY_IPV4, PORT_NET_STREAM);
	check(stream >= 0 && asked_off[0] == 2 && asked_off[1] == 2, "a stream socket has no such notice");

	test_notices_at_a_send(&pair);
	test_notices_at_a_read(&pair);
	test_failures_of_a_send(&pair, stream);

	port_net_set_nonblocking(pair.a, 0);
	check(port_net_host_is_nonblocking(pair.a) == 0 && port_net_host_is_nonblocking(untracked_socket) == 1,
		"a socket that is not known is not waited on, as on a POSIX host");
	port_net_close(pair.a);
	port_net_close(pair.b);
	port_net_close(stream);
}

/* Tracks how many sockets the host opens and limits how many it can create. */
static void install_socket_stand_ins(void)
{
	stand_in("socket", (void *)fake_socket, &real_socket);
	stand_in("closesocket", (void *)fake_close, &real_close);
}

/* Restores both socket calls after the test closes its sockets. */
static void restore_socket_calls(void)
{
	stand_in("socket", (void *)real_socket, NULL);
	stand_in("closesocket", (void *)real_close, NULL);
}

/* Checks what happens when the host runs out of room to track which
   sockets block. It has room for 256 sockets. */
static void test_many_sockets(void)
{
	enum { tracking_limit = 256, socket_attempts = 400 };
	static int many[socket_attempts];
	int count = 0, last, i;
	install_socket_stand_ins();
	sockets_left = 1000;
	sockets_open = 0;
	while (count < socket_attempts && (many[count] = port_net_socket(PORT_NET_FAMILY_IPV4, PORT_NET_DATAGRAM)) >= 0)
		count++;
	check(count == tracking_limit && port_net_last_reason() == PORT_NET_ERROR_OTHER && port_net_last_detail() == NO_MORE_SOCKETS,
		"256 sockets at once, and one more is refused as by a system that has no more");
	check(sockets_open == count, "and that one is closed again");
	last = count ? many[count - 1] : -1;
	check(!port_net_host_is_nonblocking(last) && !port_net_set_nonblocking(last, 1) && port_net_host_is_nonblocking(last),
		"the last one's way is known, and can be changed");
	if (count)
		port_net_close(many[--count]);
	last = port_net_socket(PORT_NET_FAMILY_IPV4, PORT_NET_DATAGRAM);
	check(last >= 0 && !port_net_host_is_nonblocking(last), "with one closed there is room for a new one, which waits");
	port_net_close(last);
	for (i = 0; i < count; i++)
		port_net_close(many[i]);
	check(!sockets_open, "all of them closed");
	restore_socket_calls();
	set_error(0);
}

/* several threads at once, each with sockets of its own, notices among
   their calls */
#define THREADS 6
static int thread_wrong[THREADS];

static void *talk(void *argument)
{
	const int me = (int)(intptr_t)argument;
	struct port_net_address here, there;
	struct port_net_frame frame;
	char out[32], in[64];
	int round, i, a, b;
	memset(&frame, me, sizeof(frame));
	for (round = 0; round < 4; round++)
	{
		a = bound_socket(&here);
		b = bound_socket(&there);
		if (a < 0 || b < 0)
			thread_wrong[me]++;
		for (i = 0; i < 40; i++)
		{
			int length = snprintf(out, sizeof(out), "%d of %d in %d", i, me, round);
			if (port_net_send_frame(a, &frame, out, length, &there) != length ||
				receive(b, in, sizeof(in)) != length || memcmp(in, out, (size_t)length))
				thread_wrong[me]++;
			/* a failure of this thread's is this thread's to read */
			if (receive_now(b) != -1 || port_net_last_reason() != PORT_NET_ERROR_WOULD_BLOCK)
				thread_wrong[me]++;
		}
		if (!port_net_host_is_nonblocking(a))
			thread_wrong[me]++;
		port_net_close(a);
		port_net_close(b);
	}
	return NULL;
}

static void test_threads(void)
{
	pthread_t threads[THREADS];
	int i, wrong = 0, started = 0;
	inject_notices = 1;
	calls_during_injection = 0;
	while (started < THREADS && !pthread_create(&threads[started], NULL, talk, (void *)(intptr_t)started))
		started++;
	for (i = 0; i < started; i++)
		pthread_join(threads[i], NULL);
	inject_notices = 0;
	for (i = 0; i < THREADS; i++)
		wrong += thread_wrong[i];
	printf("note: %d calls among %d threads, %d given a notice, %d wrong\n",
		calls_during_injection, started, calls_during_injection / NOTICE_INTERVAL, wrong);
	check(started == THREADS && calls_during_injection > 1000 && !wrong,
		"six threads with sockets of their own, every third call given a notice: every datagram arrives, once and whole");
}

/* two programs, one port */
static void test_one_port(void)
{
	struct port_net_address address;
	char text[120];
	int a, b, c, d;
	stand_in("bind", (void *)fake_bind, &real_bind);
	stand_in("setsockopt", (void *)fake_option, &real_option);
	memset(&address, 0, sizeof(address));
	address.family = PORT_NET_FAMILY_IPV4;
	address.port[0] = 0x12;
	address.port[1] = 0x34;
	a = port_net_socket(PORT_NET_FAMILY_IPV4, PORT_NET_DATAGRAM);
	b = port_net_socket(PORT_NET_FAMILY_IPV4, PORT_NET_DATAGRAM);
	check(!port_net_bind(a, &address), "a port nobody has is bound");
	check(port_net_bind(b, &address) == -1 && port_net_last_reason() == PORT_NET_ERROR_OTHER,
		"a second program on the same port is refused, not given a share of its datagrams");
	port_net_host_error_text(PORT_IN_USE, text, sizeof(text));
	check(strstr(text, "in use") != NULL, "in words: the address is in use");
	port_net_host_error_text(NO_ACCESS, text, sizeof(text));
	check(strstr(text, "another program") != NULL && strstr(text, "10013") != NULL,
		"and for a port another program has to itself, or the system keeps");
	/* a port the game asks to share stays shared */
	address.port[1] = 0x35;
	c = port_net_socket(PORT_NET_FAMILY_IPV4, PORT_NET_DATAGRAM);
	d = port_net_socket(PORT_NET_FAMILY_IPV4, PORT_NET_DATAGRAM);
	check(!port_net_set_option(c, PORT_NET_OPTION_REUSE_ADDRESS, 1) &&
		!port_net_set_option(d, PORT_NET_OPTION_REUSE_ADDRESS, 1), "an address asked to be shared");
	check(!port_net_bind(c, &address) && !port_net_bind(d, &address), "is bound by both");
	check(!port_net_set_option(a, PORT_NET_OPTION_REUSE_ADDRESS, 1), "sharing asked for after the bind is not an error");
	/* a system that does not know the request */
	port_net_close(b);
	alone_refused = 1;
	address.port[1] = 0x36;
	b = port_net_socket(PORT_NET_FAMILY_IPV4, PORT_NET_DATAGRAM);
	check(port_net_host_bind(b, &address, 1) == -1, "a port the system will not give us alone cannot claim a base");
	check(!port_net_bind(b, &address), "a system that refuses the request still binds the port");
	alone_refused = 0;
	stand_in("bind", (void *)real_bind, NULL);
	stand_in("setsockopt", (void *)real_option, NULL);
	port_net_close(a);
	port_net_close(b);
	port_net_close(c);
	port_net_close(d);
}

/* the adapters of a real PC */
static const struct adapter pc[] = {
	{ UP, { 169, 254, 7, 9 }, { 255, 255, 0, 0 } },      /* a cable with nothing at its other end */
	{ UP, { 172, 20, 16, 1 }, { 255, 255, 240, 0 } },    /* a virtual machine's network */
	{ UP, { 192, 168, 1, 50 }, { 255, 255, 255, 0 } },   /* the player's */
	{ UP | LOOPBACK, { 127, 0, 0, 1 }, { 255, 0, 0, 0 } },
};
static const unsigned char player[4] = { 192, 168, 1, 50 };
static const unsigned char unlisted_address[4] = { 10, 8, 0, 2 };

static void give_adapters(const struct adapter *list, int count, const unsigned char *way)
{
	adapters = list;
	adapter_count = count;
	way_out = way;
}

/* Asks the port to choose an address from the current adapters.
   Returns 0 and stores the choice in address, or -1 if no address qualifies. */
static int best_address(unsigned char *address)
{
	struct port_net_card_list list;
	port_net_ask_for_cards(&list);
	return port_net_best_address(&list, address);
}

/* Returns true if the current list of network adapters includes address. */
static int holds_address(const unsigned char *address)
{
	struct port_net_card_list list;
	port_net_ask_for_cards(&list);
	return port_net_card_of(&list, address) != NULL;
}

/* Returns true if the port gives the address the requested classification
   within a minute. The calling thread checks the adapters the first time.
   A worker handles later checks if it starts. */
static int place_becomes(const unsigned char *address, int place)
{
	unsigned int start = port_net_milliseconds();
	while (port_net_place(address) != place)
	{
		if (port_net_milliseconds() - start > 60000)
			return 0;
		port_net_host_pause();
	}
	return 1;
}

/* which address the port takes among them */
static void test_choice_of_address(void)
{
	static const struct adapter off[] = {
		{ 0, { 192, 168, 1, 50 }, { 255, 255, 255, 0 } },
		{ UP | LOOPBACK, { 127, 0, 0, 1 }, { 255, 0, 0, 0 } },
	};
	static const unsigned char everybody[4] = { 192, 168, 1, 255 }, loopback[4] = { 127, 0, 0, 1 };
	struct port_net_card cards[PORT_NET_CARDS_MAX];
	unsigned char address[4];
	give_adapters(pc, 4, player);
	check(!best_address(address) && !memcmp(address, player, 4),
		"of a PC's adapters, the one the system sends to far hosts from");
	check(port_net_host_cards(cards, PORT_NET_CARDS_MAX) == 3 && !memcmp(cards[2].address, player, 4) &&
		!memcmp(cards[2].broadcast, everybody, 4), "and its broadcast address");
	give_adapters(pc, 4, NULL);
	check(!best_address(address) && address[0] == 172, "with no way out, the first that was given its address");
	give_adapters(pc, 4, unlisted_address);
	check(!best_address(address) && address[0] == 172, "a way out that is not in the list changes nothing");
	give_adapters(pc, 1, NULL);
	check(!best_address(address) && address[0] == 169,
		"an adapter that gave itself its address is taken when there is no other");
	give_adapters(off, 2, player);
	check(best_address(address) == -1, "one that is off, and the loopback one, are not");
	check(!holds_address(player) && !holds_address(loopback), "nor do they hold an address for the port");
}

/* a private network's tunnel, which the system sends everything through */
static void test_tunnel(void)
{
	static const struct adapter private_network[] = {
		{ UP_TUNNEL, { 203, 0, 113, 130 }, { 255, 255, 255, 255 } },
		{ UP, { 203, 0, 113, 20 }, { 255, 255, 255, 128 } },
	};
	const unsigned char *through = private_network[0].own, *own = private_network[1].own;
	unsigned char address[4];
	give_adapters(private_network, 2, through);
	check(!best_address(address) && !memcmp(address, own, 4),
		"a tunnel that cannot broadcast is not taken, though it is the way out: no search for games would get through");
	check(holds_address(through) && holds_address(own), "an address is held while an adapter that is up has it");
	check(place_becomes(through, PORT_NET_PLACE_OWN) && port_net_place(private_peer) == PORT_NET_PLACE_FAR,
		"through a way that takes everything, everybody is far");
	give_adapters(private_network, 2, own);
	private_peer_source = through;
	check(place_becomes(private_peer, PORT_NET_PLACE_NEAR) && port_net_place(unlisted_address) == PORT_NET_PLACE_FAR,
		"a PC that the system has a way of its own to is near, and any other far one is not");
	private_peer_source = NULL;
	give_adapters(private_network, 1, through);
	check(!holds_address(own), "and not once it has gone");
	check(!best_address(address) && !memcmp(address, through, 4), "a tunnel is taken when there is no other");
	give_adapters(private_network, -1, through);
	check(!holds_address(through), "nor when the system does not give its list");
}

/* the scan's own calls failing half way: the socket it asks the way out with,
   and the list itself */
static void test_scan_that_fails(void)
{
	unsigned char address[4];
	give_adapters(pc, 4, player);
	install_socket_stand_ins();
	sockets_left = 1;
	check(!best_address(address) && address[0] == 172, "no socket left to ask the way out with: the list alone");
	sockets_left = 0;
	check(best_address(address) == -1, "nor for the list: no address");
	sockets_left = 100;
	check(!best_address(address) && !memcmp(address, player, 4), "and with sockets again, as before");
	give_adapters(pc, -1, player);
	check(best_address(address) == -1, "a list the system does not give: no address");
	check(!sockets_open, "each socket those asked with is closed again");
	restore_socket_calls();
}

static void test_adapters(void)
{
	stand_in("connect", (void *)fake_connect, &real_connect);
	stand_in("getsockname", (void *)fake_own, &real_own_address);
	test_choice_of_address();
	test_scan_that_fails();
	/* Keep this test last. It calls port_net_place, which has the port's own
	   thread ask for the adapters. That thread can still ask after the test. */
	test_tunnel();
	adapters = NULL;
	stand_in("connect", (void *)real_connect, NULL);
	stand_in("getsockname", (void *)real_own_address, NULL);
}

/* ---- the headset ---- */

#define BLOCK PORT_VOICE_CODEC_SAMPLES
#define SPOKEN "windows-test-spoken.wav"
#define HEARD "windows-test-heard.raw"
enum { SPOKEN_SAMPLE = 1000, PLAYED_SAMPLE = 2000 };

/* Writes the test microphone's input file. Every sample is SPOKEN_SAMPLE.
   The microphone stand-in skips the first 44 bytes.
   Returns true if the file opens and closes successfully. */
static int write_spoken(void)
{
	enum { spoken_blocks = 500 };    /* ten seconds at 20 ms per block */
	static const unsigned char header[44];
	short samples[BLOCK];
	int i;
	FILE *file = fopen(SPOKEN, "wb");
	if (!file)
		return 0;
	for (i = 0; i < BLOCK; i++)
		samples[i] = SPOKEN_SAMPLE;
	fwrite(header, 1, sizeof(header), file);
	for (i = 0; i < spoken_blocks; i++)
		fwrite(samples, 1, sizeof(samples), file);
	return !fclose(file);
}

/* Reads blocks until one comes from the device or, with from_device 0,
   until one does not. A block from the device begins with SPOKEN_SAMPLE.
   Returns how many blocks it read, or -1 if a read fails or the time
   limit expires before the next read starts. A read already in progress
   can still return a matching block after the limit. */
static int read_until(struct port_voice_device *device, int from_device, unsigned int milliseconds)
{
	unsigned int start = port_net_milliseconds();
	short samples[BLOCK];
	int blocks = 0;
	while (port_net_milliseconds() - start < milliseconds)
	{
		if (port_voice_device_read(device, samples, BLOCK))
			return -1;
		blocks++;
		if ((samples[0] == SPOKEN_SAMPLE) == from_device)
			return blocks;
	}
	return -1;
}

/* Reads count blocks with no device and returns the elapsed milliseconds.
   Returns -1 if a read fails or a sample falls outside the quiet-room limits. */
static int read_quiet(struct port_voice_device *device, int count)
{
	unsigned int start = port_net_milliseconds();
	short samples[BLOCK];
	int i, k;
	enum { QUIET_SAMPLE_LIMIT = 40 };
	for (i = 0; i < count; i++)
	{
		if (port_voice_device_read(device, samples, BLOCK))
			return -1;
		for (k = 0; k < BLOCK; k++)
			if (!samples[k] || samples[k] > QUIET_SAMPLE_LIMIT || samples[k] < -QUIET_SAMPLE_LIMIT)
				return -1;
	}
	return (int)(port_net_milliseconds() - start);
}

/* Write count blocks to the earpiece and return elapsed milliseconds, or -1 on failure. */
static int write_blocks(struct port_voice_device *device, int count)
{
	unsigned int start = port_net_milliseconds();
	short samples[BLOCK];
	int i;
	for (i = 0; i < BLOCK; i++)
		samples[i] = PLAYED_SAMPLE;
	for (i = 0; i < count; i++)
		if (port_voice_device_write(device, samples, BLOCK))
			return -1;
	return (int)(port_net_milliseconds() - start);
}

static long heard_bytes(void)
{
	FILE *file = fopen(HEARD, "rb");
	long bytes = -1;
	if (file)
	{
		fseek(file, 0, SEEK_END);
		bytes = ftell(file);
		fclose(file);
	}
	return bytes;
}

/* Playback succeeds if the writes succeeded and the device recorded more
   than 20 blocks. Keep the comparison signed so a failed size check fails too. */
static int playback_heard(int elapsed_ms)
{
	enum { block_threshold = 20 };
	const long bytes = block_threshold * BLOCK * sizeof(short);
	return elapsed_ms >= 0 && heard_bytes() > bytes;
}

static void test_headset(void)
{
	/* With no device, 30 blocks of 20 ms should still take about 600 ms. */
	enum { timed_blocks = 30, min_elapsed_ms = 450, max_elapsed_ms = 3000 };
	enum { close_limit_ms = 4000, recovery_limit_ms = 6000 };
	struct port_voice_device *device;
	unsigned int start;
	int took;
	if (!write_spoken())
	{
		check(0, "the sound file the microphone speaks can be written: " SPOKEN);
		return;
	}
	_putenv("PORT_TEST_SERVER_SPOKEN=" SPOKEN);
	_putenv("PORT_TEST_SERVER_HEARD=" HEARD);

	/* a microphone pulled out and put back */
	device = port_voice_device_open(1, "test");
	check(device && read_until(device, 1, 1000) > 0, "a microphone gives its samples");
	_putenv("PORT_TEST_WAVE_GONE=refuse");
	check(device && read_until(device, 0, 1000) > 0, "pulled out, the reads go on");
	took = device ? read_quiet(device, timed_blocks) : -1;
	check(took >= min_elapsed_ms && took < max_elapsed_ms, "at the pace of its blocks, each as loud as a quiet room");
	_putenv("PORT_TEST_WAVE_GONE=");
	check(device && read_until(device, 1, 5000) > 0, "put back, it gives its samples again");

	/* one that hangs */
	_putenv("PORT_TEST_WAVE_GONE=stuck");
	check(device && read_until(device, 0, recovery_limit_ms) > 0, "a microphone that hangs is let go, and the reads go on");
	_putenv("PORT_TEST_WAVE_GONE=");
	check(device && read_until(device, 1, recovery_limit_ms) > 0, "and one that works is found after it");
	check(device && read_until(device, 1, 1000) == 1, "whose blocks the first one's late end does not touch");
	_putenv("PORT_TEST_WAVE_GONE=stuck");
	start = port_net_milliseconds();
	if (device)
		port_voice_device_close(device);
	took = (int)(port_net_milliseconds() - start);
	/* Once one outstanding block times out, close stops waiting for the rest. */
	check(device && took < close_limit_ms, "a device that hangs holds up its close for one patience, not one a block");
	_putenv("PORT_TEST_WAVE_GONE=");

	/* an earpiece plugged in after the start */
	_putenv("PORT_TEST_WAVE_GONE=refuse");
	remove(HEARD);
	device = port_voice_device_open(0, "test");
	check(device != NULL, "a PC with nothing to play on has a headset all the same");
	took = device ? write_blocks(device, timed_blocks) : -1;
	check(took >= min_elapsed_ms && took < max_elapsed_ms && heard_bytes() == -1, "whose blocks take their time and go nowhere");
	_putenv("PORT_TEST_WAVE_GONE=");
	took = device ? write_blocks(device, 150) : -1;
	check(playback_heard(took), "and are heard once something is plugged in");
	_putenv("PORT_TEST_WAVE_GONE=stuck");
	took = device ? write_blocks(device, 20) : -1;
	check(took >= 0 && took < recovery_limit_ms, "one that hangs is let go");
	_putenv("PORT_TEST_WAVE_GONE=");
	remove(HEARD);
	took = device ? write_blocks(device, 200) : -1;
	check(playback_heard(took), "and the next one is heard");
	if (device)
		port_voice_device_close(device);
	remove(HEARD);
}

/* the microphone and the earpiece on threads of their own, as the port
   runs them, while the devices go and come back. The two counts have the
   earpiece's blocks at [0] and the microphone's at [1]. blocks_failed is -1
   for a device that did not open. */
static int ending, blocks_done[2], blocks_failed[2];
static int microphone_starts;

static void *headset_thread(void *argument)
{
	const int record = argument != NULL;
	int speaking = 0;
	struct port_voice_device *device = port_voice_device_open(record, "test");
	short samples[BLOCK];
	memset(samples, 1, sizeof(samples));
	while (device && !__atomic_load_n(&ending, __ATOMIC_ACQUIRE))
	{
		if (record ? port_voice_device_read(device, samples, BLOCK) : port_voice_device_write(device, samples, BLOCK))
			blocks_failed[record]++;
		else
		{
			blocks_done[record]++;
			if (record)
			{
				/* Only the stand-in microphone gives this sample. Quiet-room reads also succeed. */
				int spoken = samples[0] == SPOKEN_SAMPLE;
				microphone_starts += spoken && !speaking;
				speaking = spoken;
			}
		}
	}
	if (device)
		port_voice_device_close(device);
	else
		blocks_failed[record] = -1;
	return NULL;
}

static void test_headset_threads(void)
{
	enum { change_interval_ms = 900, thread_block_threshold = 50 };
	static const char *const gone[] = { "refuse", "", "stuck", "", "refuse", "stuck", "" };
	pthread_t threads[2];
	int i, started = 0;
	_putenv("PORT_TEST_WAVE_GONE=");
	/* the earpiece's first, then the microphone's, which any non-NULL argument stands for */
	while (started < 2 && !pthread_create(&threads[started], NULL, headset_thread, started ? (void *)&ending : NULL))
		started++;
	for (i = 0; i < (int)(sizeof(gone) / sizeof(gone[0])); i++)
	{
		char setting[64];
		pause_ms(change_interval_ms);
		snprintf(setting, sizeof(setting), "PORT_TEST_WAVE_GONE=%s", gone[i]);
		_putenv(setting);
	}
	/* Allow both devices a full two-second retry interval after the last loss. */
	pause_ms(3 * change_interval_ms);
	__atomic_store_n(&ending, 1, __ATOMIC_RELEASE);
	for (i = 0; i < started; i++)
		pthread_join(threads[i], NULL);
	printf("note: %d blocks played, %d recorded; %d and %d failed\n", blocks_done[0], blocks_done[1], blocks_failed[0],
		blocks_failed[1]);
	check(microphone_starts >= 2, "the microphone gives its samples before and after a loss");
	check(started == 2 && !blocks_failed[0] && !blocks_failed[1] &&
		blocks_done[0] > thread_block_threshold && blocks_done[1] > thread_block_threshold,
		"both on their own threads while the devices go, hang and come back: no block fails");
}

int main(void)
{
	error_slot = port_host_thread_slot();
	stand_in("WSAGetLastError", (void *)fake_error, &real_error);
	stand_in("WSASendTo", (void *)fake_send_to, &real_send_to);
	stand_in("WSARecvFrom", (void *)fake_receive_from, &real_receive_from);
	stand_in("WSAIoctl", (void *)fake_control, &real_control);
	test_sockets();
	test_many_sockets();
	test_threads();
	test_one_port();
	test_adapters();
	test_headset();
	test_headset_threads();
	remove(SPOKEN);
	remove(HEARD);
	printf("on a real PC: %d checks passed, %d failed\n", passes, failures);
	return failures != 0;
}

#else

/* an empty file is not valid C */
typedef int port_online_windows_test_none;

#endif
