/* port: the host side of changing_network_test.cpp. It runs the commands
   that change a private network (changing_network_test.py starts the
   program in one of its own), keeps the time, opens a tunnel, and starts
   processes that send datagrams at a set rate from an address of their
   own. It also has the test's own sockets, and a getifaddrs in front of the
   C library's that can make the list of network cards slow to come. */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <linux/if_tun.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "changing_network_test_host.h"

static volatile unsigned int *counts;   /* shared with the senders: the datagrams that went out, by each */

/* Return the low 32 bits of the clock in microseconds so elapsed times wrap by unsigned subtraction. */
static unsigned int clock_microseconds(clockid_t clock)
{
	struct timespec now;
	clock_gettime(clock, &now);
	return (unsigned int)now.tv_sec * 1000000u + (unsigned int)(now.tv_nsec / 1000);
}

unsigned int PORT_NET_CALL cn_microseconds(void)
{
	return clock_microseconds(CLOCK_MONOTONIC);
}

unsigned int PORT_NET_CALL cn_processor_microseconds(void)
{
	return clock_microseconds(CLOCK_PROCESS_CPUTIME_ID);
}

/* Only drown sets the clock, on the receiving thread. Each part runs
   in its own process. Zero leaves the host clock in use. */
static __thread unsigned int read_clock;

void PORT_NET_CALL cn_set_read_clock(unsigned int milliseconds)
{
	read_clock = milliseconds;
}

unsigned int PORT_NET_CALL __real_port_net_milliseconds(void);

unsigned int PORT_NET_CALL __wrap_port_net_milliseconds(void)
{
	return read_clock ? read_clock : __real_port_net_milliseconds();
}

void PORT_NET_CALL cn_flush(void) { fflush(NULL); }
void PORT_NET_CALL cn_sleep(int milliseconds) { usleep((useconds_t)milliseconds * 1000); }
int PORT_NET_CALL cn_system(const char *command) { return system(command); }
void PORT_NET_CALL cn_setenv(const char *name, const char *value) { setenv(name, value, 1); }

/* The test intercepts getifaddrs to simulate a slow network card list
   while other programs change the network. cn_slow_cards resets the
   count and sets how many milliseconds each caller waits before the
   C library runs. Only calls from the game's main thread count. */
static volatile int list_delay_milliseconds, asked_by_game;

void PORT_NET_CALL cn_slow_cards(int milliseconds)
{
	asked_by_game = 0;
	list_delay_milliseconds = milliseconds;
}

int PORT_NET_CALL cn_asked_by_game(void) { return asked_by_game; }

int getifaddrs(struct ifaddrs **list)
{
	int (*real)(struct ifaddrs **) = (int (*)(struct ifaddrs **))dlsym(RTLD_NEXT, "getifaddrs");
	if (gettid() == getpid())
		asked_by_game++;
	cn_sleep(list_delay_milliseconds);
	return real(list);
}

/* Opens a tunnel interface with this name, as a private network's program does.
   Returns its descriptor, or -1 where the system gives none. The interface exists
   while the program has the descriptor open, and it cannot broadcast. */
int PORT_NET_CALL cn_tunnel(const char *name)
{
	struct ifreq request;
	int s = open("/dev/net/tun", O_RDWR | O_CLOEXEC);
	if (s < 0)
		return -1;
	memset(&request, 0, sizeof(request));
	request.ifr_flags = IFF_TUN | IFF_NO_PI;
	strncpy(request.ifr_name, name, sizeof(request.ifr_name) - 1);
	if (ioctl(s, TUNSETIFF, &request))
	{
		close(s);
		return -1;
	}
	return s;
}

/* Fill a fresh IPv4 socket address, leaving the IP zero if the text does not parse. */
static void set_socket_address(struct sockaddr_in *address, const char *text, int port)
{
	memset(address, 0, sizeof(*address));
	address->sin_family = AF_INET;
	address->sin_port = htons((unsigned short)port);
	inet_pton(AF_INET, text, &address->sin_addr);
}

/* Starts a sender and returns its process ID, or -1 if fork fails.
   The sender targets datagrams_per_second for the requested number of
   milliseconds. It sends from the source address to the destination address
   and port. Each datagram contains length bytes of data, at most 2048.
   If count_and_time_at is nonnegative, leave eight bytes there in the data.
   The sender writes a four-byte sequence number followed by a four-byte
   time in microseconds, both low byte first. cn_sent(counter_index) gives the
   number of datagrams the sender successfully sends. */
int PORT_NET_CALL cn_send(const char *from, const char *to, int port, const unsigned char *data, int length,
	int count_and_time_at, int datagrams_per_second, int milliseconds, int counter_index)
{
	int child;
	if (!counts)
		counts = (volatile unsigned int *)mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
	counts[counter_index] = 0;
	fflush(stdout);
	child = fork();
	if (child == 0)
	{
		unsigned char bytes[2048];
		struct sockaddr_in address;
		const unsigned int duration_microseconds = (unsigned int)milliseconds * 1000u;
		unsigned int start, elapsed, tried = 0;
		int s = socket(AF_INET, SOCK_DGRAM, 0), room = 1 << 20;
		prctl(PR_SET_PDEATHSIG, SIGKILL);
		setsockopt(s, SOL_SOCKET, SO_SNDBUF, &room, sizeof(room));
		memcpy(bytes, data, (size_t)length);
		set_socket_address(&address, from, 0);
		if (bind(s, (struct sockaddr *)&address, sizeof(address)))
			_exit(1);
		/* Reuse the bound address so an invalid destination leaves the source IP in place. */
		inet_pton(AF_INET, to, &address.sin_addr);
		address.sin_port = htons((unsigned short)port);
		start = cn_microseconds();
		while ((elapsed = cn_microseconds() - start) < duration_microseconds)
		{
			const unsigned int due = (unsigned int)((double)elapsed * datagrams_per_second / 1000000.0) + 1;
			/* one that cannot keep up with its rate stops in time too */
			for (; tried < due && cn_microseconds() - start < duration_microseconds; tried++)
			{
				if (count_and_time_at >= 0)
				{
					unsigned int now = cn_microseconds();
					memcpy(bytes + count_and_time_at, &tried, 4);
					memcpy(bytes + count_and_time_at + 4, &now, 4);
				}
				if (sendto(s, bytes, (size_t)length, 0, (struct sockaddr *)&address, sizeof(address)) == length)
					counts[counter_index]++;
			}
			usleep(500);
		}
		_exit(0);
	}
	return child;
}

unsigned int PORT_NET_CALL cn_sent(int counter_index) { return counts ? counts[counter_index] : 0; }

void PORT_NET_CALL cn_wait(int child)
{
	int status;
	if (child > 0)
		waitpid(child, &status, 0);
}

/* Opens a nonblocking UDP socket for the test to send datagrams and read
   replies. Returns the socket bound to address_text and port, or -1 if
   the bind fails. */
int PORT_NET_CALL cn_socket(const char *address_text, int port)
{
	struct sockaddr_in address;
	int s = socket(AF_INET, SOCK_DGRAM | SOCK_NONBLOCK, 0), room = 4 << 20, on = 1;
	setsockopt(s, SOL_SOCKET, SO_RCVBUF, &room, sizeof(room));
	setsockopt(s, SOL_SOCKET, SO_BROADCAST, &on, sizeof(on));
	set_socket_address(&address, address_text, port);
	if (bind(s, (struct sockaddr *)&address, sizeof(address)))
	{
		close(s);
		return -1;
	}
	return s;
}

int PORT_NET_CALL cn_socket_send(int s, const char *to, int port, const unsigned char *data, int length)
{
	struct sockaddr_in address;
	set_socket_address(&address, to, port);
	return (int)sendto(s, data, (size_t)length, 0, (struct sockaddr *)&address, sizeof(address));
}

int PORT_NET_CALL cn_socket_read(int s, unsigned char *data, int length)
{
	return (int)recv(s, data, (size_t)length, 0);
}

void PORT_NET_CALL cn_socket_close(int s) { close(s); }
