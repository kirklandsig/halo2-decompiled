/* port: the native networking test's host side on a POSIX host: its sockets, a
   wait that signals interrupt, the settings, and a second process, which is a
   fork. online_native_test_host.c includes this file and nothing else does;
   online_native_test_host_windows.h is its twin. */
#ifndef PORT_ONLINE_ONLINE_NATIVE_TEST_HOST_POSIX_H
#define PORT_ONLINE_ONLINE_NATIVE_TEST_HOST_POSIX_H

#include <arpa/inet.h>
#include <dlfcn.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

/* Fill an IPv4 socket address from a host and port in host byte order. */
static void port_test_address(struct sockaddr_in *address, unsigned int host, unsigned short port)
{
	memset(address, 0, sizeof(*address));
	address->sin_family = AF_INET;
	address->sin_addr.s_addr = htonl(host);
	address->sin_port = htons(port);
}

/* a socket bound to a free port on the loopback interface, and that port in host
   order; -1 for none */
static int port_test_bound(int type, unsigned short *port)
{
	struct sockaddr_in address;
	socklen_t length = sizeof(address);
	int s = socket(AF_INET, type, 0);
	if (s < 0)
		return -1;
	port_test_address(&address, INADDR_LOOPBACK, 0);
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

/* Wait until poll reports an event on the socket, for PORT_TEST_WAIT
   milliseconds at most. Return 0 on an event or -1 on timeout or poll failure. */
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

static int port_test_udp_free(unsigned int port)
{
	struct sockaddr_in address;
	int s, result;
	if (port > 0xffff)
		return 0;
	s = socket(AF_INET, SOCK_DGRAM, 0);
	if (s < 0)
		return 0;
	port_test_address(&address, INADDR_ANY, (unsigned short)port);
	result = bind(s, (struct sockaddr *)&address, sizeof(address)) == 0;
	close(s);
	return result;
}

/* a UDP datagram of the test's own making to a port on the loopback
   interface, from a loopback address (any of 127.x.y.z), so many times;
   0 when all are sent */
int PORT_TEST_CALL port_test_send_from(unsigned int host, unsigned short port, const void *data, int length, int times)
{
	struct sockaddr_in address;
	int s = socket(AF_INET, SOCK_DGRAM, 0);
	ssize_t sent = -1;
	if (s < 0)
		return -1;
	port_test_address(&address, host, 0);
	if (bind(s, (struct sockaddr *)&address, sizeof(address)) == 0)
	{
		port_test_address(&address, INADDR_LOOPBACK, port);
		do
			sent = sendto(s, data, (size_t)length, 0, (struct sockaddr *)&address, sizeof(address));
		while (sent == length && --times > 0);
	}
	close(s);
	return sent == length ? 0 : -1;
}

/* The timer requests a signal every 20 ms until the wait ends or the handler
   receives 50 signals. This lets a wait that restarts at each signal end. */
#define PORT_TEST_SIGNAL_TIME 20000    /* microseconds */
#define PORT_TEST_SIGNALS 50
static volatile sig_atomic_t port_test_signals;

static void port_test_signal(int number)
{
	(void)number;
	if (++port_test_signals >= PORT_TEST_SIGNALS)
	{
		struct itimerval none;
		memset(&none, 0, sizeof(none));
		setitimer(ITIMER_REAL, &none, NULL);
	}
}

/* Measure how many milliseconds port_net_wait takes on an empty socket
   while signals interrupt it. Return -1 if the wait fails, the socket
   becomes ready or all 50 signals arrive before the wait ends. A wait
   that restarts after each signal lasts through all 50. A process that
   cannot run for a while can take just as long but gets only one signal
   for that interval. This test replaces and cancels any earlier real-time
   timer. */
int PORT_TEST_CALL port_test_interrupted_wait(int s, int milliseconds)
{
	struct itimerval every, none;
	struct sigaction action;
	unsigned char wanted = PORT_NET_READ, ready = 0;
	unsigned int start = port_net_milliseconds();
	int whole;
	memset(&none, 0, sizeof(none));
	memset(&every, 0, sizeof(every));
	every.it_interval.tv_usec = every.it_value.tv_usec = PORT_TEST_SIGNAL_TIME;
	memset(&action, 0, sizeof(action));
	action.sa_handler = port_test_signal;
	port_test_signals = 0;
	if (sigaction(SIGALRM, &action, NULL) || setitimer(ITIMER_REAL, &every, NULL))
		return -1;
	whole = port_net_wait(1, &s, &wanted, &ready, milliseconds) == 0 && port_test_signals < PORT_TEST_SIGNALS;
	setitimer(ITIMER_REAL, &none, NULL);
	/* the action stays: in the emulator for ARM programs (port/compat/not_x86) the last
	   signal can come after the timer's end */
	return whole ? (int)(port_net_milliseconds() - start) : -1;
}

/* sets (or, for NULL, removes) one of the port's settings */
int PORT_TEST_CALL port_test_setenv(const char *name, const char *value)
{
	return value ? setenv(name, value, 1) : unsetenv(name);
}

/* a second process that goes on from here with all this one has: 0 in it, its id
   in this one, -1 when there is none. The state is not needed here: it is for a
   host that has to start the program again (online_native_test_host_windows.h) */
int PORT_TEST_CALL port_test_second(const void *state, int size)
{
	(void)state;
	(void)size;
	fflush(stdout);
	return (int)fork();
}

/* whether this process was started again as the second one: never on this host */
int PORT_TEST_CALL port_test_is_second(void *state, int size)
{
	(void)state;
	(void)size;
	return 0;
}

/* Wait for the second process to exit and return its exit status.
   Check immediately, then every 5 milliseconds. Round the requested
   wait up to a whole number of steps. Return -2 if the process still
   runs at the last check. Return -1 if the wait fails or the process
   ends abnormally. A negative time stops the process and returns -1. */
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

/* Flush the standard output and end the calling process at once with this exit
   status. The second process calls it when its part is done. */
void PORT_TEST_CALL port_test_exit(int code)
{
	fflush(stdout);
	_exit(code);
}

#endif
