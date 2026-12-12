/* port: the host side of the native networking test
   (online_native_test.cpp): what the test needs and the game never does
   itself, on the host's sockets. It finds free loopback ports, plays the
   far end of a TCP connection (listen, accept, echo, close), since the
   game only ever connects out, and sends a datagram that is not the
   port's. It also sets the port's settings in the environment and starts
   and waits for the second process the peer checks need. Host code, built
   like online_host.c. */

#ifdef PORT_ONLINE_NATIVE

#define _GNU_SOURCE
#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define PORT_TEST_CALL __attribute__((cdecl))

/* the longest any step waits, in milliseconds */
#define PORT_TEST_WAIT 5000

static int port_test_bound(int type, unsigned short *port)
{
	struct sockaddr_in address;
	socklen_t length = sizeof(address);
	int s = socket(AF_INET, type, 0);
	if (s < 0)
		return -1;
	memset(&address, 0, sizeof(address));
	address.sin_family = AF_INET;
	address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	if (bind(s, (struct sockaddr *)&address, sizeof(address)) ||
		getsockname(s, (struct sockaddr *)&address, &length))
	{
		close(s);
		return -1;
	}
	*port = ntohs(address.sin_port);
	return s;
}

/* a UDP port on the loopback interface that nothing holds now */
int PORT_TEST_CALL port_test_free_udp_port(unsigned short *port)
{
	int s = port_test_bound(SOCK_DGRAM, port);
	if (s < 0)
		return -1;
	close(s);
	return 0;
}

/* a TCP listener on the loopback interface; its port in host order */
int PORT_TEST_CALL port_test_listen(unsigned short *port)
{
	int s = port_test_bound(SOCK_STREAM, port);
	if (s >= 0 && listen(s, 4))
	{
		close(s);
		s = -1;
	}
	return s;
}

static int port_test_wait(int s)
{
	struct pollfd p;
	p.fd = s;
	p.events = POLLIN;
	p.revents = 0;
	return poll(&p, 1, PORT_TEST_WAIT) == 1 ? 0 : -1;
}

int PORT_TEST_CALL port_test_accept(int listener)
{
	if (port_test_wait(listener))
		return -1;
	return accept(listener, NULL, NULL);
}

/* reads what has come and sends it back; the count, or -1 */
int PORT_TEST_CALL port_test_echo(int s)
{
	char buffer[256];
	ssize_t count;
	if (port_test_wait(s))
		return -1;
	count = recv(s, buffer, sizeof(buffer), 0);
	if (count <= 0)
		return -1;
	return send(s, buffer, (size_t)count, MSG_NOSIGNAL) == count ? (int)count : -1;
}

int PORT_TEST_CALL port_test_close(int s)
{
	return close(s);
}

/* whether a UDP port on any address is free now */
static int port_test_udp_free(unsigned int port)
{
	struct sockaddr_in address;
	int s = socket(AF_INET, SOCK_DGRAM, 0), result;
	if (s < 0 || port > 0xffff)
	{
		if (s >= 0)
			close(s);
		return 0;
	}
	memset(&address, 0, sizeof(address));
	address.sin_family = AF_INET;
	address.sin_port = htons((unsigned short)port);
	result = bind(s, (struct sockaddr *)&address, sizeof(address)) == 0;
	close(s);
	return result;
}

/* a port base under which the game's ports 1000 and 1002 (the port's QoS
   port) are both free; 0 when found */
int PORT_TEST_CALL port_test_free_base(unsigned int *base)
{
	int tries;
	for (tries = 0; tries < 100; tries++)
	{
		unsigned short port = 0;
		if (port_test_free_udp_port(&port) || port <= 1000)
			continue;
		if (port_test_udp_free(port) && port_test_udp_free(port + 2u))
		{
			*base = port - 1000u;
			return 0;
		}
	}
	return -1;
}

/* a plain UDP datagram, with no header, to a port on the loopback
   interface; 0 when sent */
int PORT_TEST_CALL port_test_send_raw(unsigned short port, const void *data, int length)
{
	struct sockaddr_in address;
	int s = socket(AF_INET, SOCK_DGRAM, 0);
	ssize_t sent;
	if (s < 0)
		return -1;
	memset(&address, 0, sizeof(address));
	address.sin_family = AF_INET;
	address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	address.sin_port = htons(port);
	sent = sendto(s, data, (size_t)length, 0, (struct sockaddr *)&address, sizeof(address));
	close(s);
	return sent == length ? 0 : -1;
}

/* sets (or, for NULL, removes) one of the port's settings */
int PORT_TEST_CALL port_test_setenv(const char *name, const char *value)
{
	return value ? setenv(name, value, 1) : unsetenv(name);
}

/* a second process (0 in it, its id in this one, -1 when none) */
int PORT_TEST_CALL port_test_fork(void)
{
	fflush(stdout);
	return (int)fork();
}

/* waits up to milliseconds for the second process to end: its exit
   status, -1 when it ended otherwise, -2 while it still runs; with a
   negative time it is stopped (-1) */
int PORT_TEST_CALL port_test_wait_child(int child, int milliseconds)
{
	int status = 0, waited;
	if (milliseconds < 0)
	{
		kill((pid_t)child, SIGKILL);
		waitpid((pid_t)child, &status, 0);
		return -1;
	}
	for (waited = 0;; waited += 5)
	{
		pid_t done = waitpid((pid_t)child, &status, WNOHANG);
		if (done == (pid_t)child)
			return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
		if (done < 0)
			return -1;
		if (waited >= milliseconds)
			return -2;
		{
			struct timespec pause = { 0, 5000000 };
			nanosleep(&pause, NULL);
		}
	}
}

/* a pause, as a frame of the game's loop takes */
void PORT_TEST_CALL port_test_sleep(int milliseconds)
{
	struct timespec pause;
	pause.tv_sec = milliseconds / 1000;
	pause.tv_nsec = (long)(milliseconds % 1000) * 1000000L;
	nanosleep(&pause, NULL);
}

/* ends the second process at once */
void PORT_TEST_CALL port_test_exit(int code)
{
	fflush(stdout);
	_exit(code);
}

#else

/* an empty file is not valid C */
typedef int port_online_native_test_host_offline;

#endif
