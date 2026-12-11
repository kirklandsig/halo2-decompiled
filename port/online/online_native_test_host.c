/* port: the host side of the native networking test
   (online_native_test.cpp): what the test needs and the game never does
   itself, on the host's sockets. It finds free loopback ports, and plays
   the far end of a TCP connection (listen, accept, echo, close), since the
   game only ever connects out. Host code, built like online_host.c. */

#ifdef PORT_ONLINE_NATIVE

#define _GNU_SOURCE
#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <string.h>
#include <sys/socket.h>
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

#else

/* an empty file is not valid C */
typedef int port_online_native_test_host_offline;

#endif
