/* port: the host side of the native networking test
   (online_native_test.cpp): what the test needs and the game never does
   itself, on the host's sockets. It finds free loopback ports, plays the
   far end of a TCP connection (listen, accept, echo, close), since the
   game only ever connects out, and sends a datagram that is not the
   port's, or comes from another loopback address. It also sets the
   port's settings in the environment and starts
   and waits for the second process the peer checks need, and makes and
   compares the sound headset's files. Host code, built like
   online_host.c.

   Like online_host.c it has a part for each kind of host: a POSIX host's
   first, then a Windows host's, where the socket library is loaded at run
   time (the name rule of online_host_windows.c holds for a test too) and
   the second process is this program started again, since that host
   cannot split a process in two. The sound files' part is shared. */

#ifdef PORT_ONLINE_NATIVE

#ifndef _WIN32
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#else
#include <dlfcn.h>
#include <stdint.h>
#endif
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "online_host.h"
#include "voice_codec.h"

#define PORT_TEST_CALL __attribute__((cdecl))

/* the longest any step waits, in milliseconds */
#define PORT_TEST_WAIT 5000

/* whether a UDP port on any address is free now (each host's part) */
static int port_test_udp_free(unsigned int port);
int PORT_TEST_CALL port_test_free_udp_port(unsigned short *port);

#ifndef _WIN32

/* ======== a POSIX host ======== */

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
	memset(&address, 0, sizeof(address));
	address.sin_family = AF_INET;
	address.sin_addr.s_addr = htonl(host);
	if (bind(s, (struct sockaddr *)&address, sizeof(address)) == 0)
	{
		address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
		address.sin_port = htons(port);
		do
			sent = sendto(s, data, (size_t)length, 0, (struct sockaddr *)&address, sizeof(address));
		while (sent == length && --times > 0);
	}
	close(s);
	return sent == length ? 0 : -1;
}

/* how long port_net_wait takes on a socket with nothing to read, in
   milliseconds, while a signal comes every 20 for a second at most */
static volatile sig_atomic_t port_test_signals;

static void port_test_signal(int number)
{
	(void)number;
	if (++port_test_signals >= 50)
	{
		struct itimerval none;
		memset(&none, 0, sizeof(none));
		setitimer(ITIMER_REAL, &none, NULL);
	}
}

int PORT_TEST_CALL port_test_interrupted_wait(int s, int milliseconds)
{
	struct itimerval every, none;
	struct sigaction action, before;
	unsigned char wanted = PORT_NET_READ, ready = 0;
	unsigned int start = port_net_milliseconds();
	memset(&none, 0, sizeof(none));
	memset(&every, 0, sizeof(every));
	every.it_interval.tv_usec = every.it_value.tv_usec = 20000;
	memset(&action, 0, sizeof(action));
	action.sa_handler = port_test_signal;
	port_test_signals = 0;
	if (sigaction(SIGALRM, &action, &before) || setitimer(ITIMER_REAL, &every, NULL))
		return -1;
	if (port_net_wait(1, &s, &wanted, &ready, milliseconds) != 0)
		start = 0;
	setitimer(ITIMER_REAL, &none, NULL);
	sigaction(SIGALRM, &before, NULL);
	return (int)(port_net_milliseconds() - start);
}

/* sets (or, for NULL, removes) one of the port's settings */
int PORT_TEST_CALL port_test_setenv(const char *name, const char *value)
{
	return value ? setenv(name, value, 1) : unsetenv(name);
}

/* a second process that goes on from here with all this one has: 0 in
   it, its id in this one, -1 when none. The state is what a host that
   cannot do this hands to its second process instead (below) */
int PORT_TEST_CALL port_test_second(const void *state, int size)
{
	(void)state;
	(void)size;
	fflush(stdout);
	return (int)fork();
}

/* never a process started anew */
int PORT_TEST_CALL port_test_is_second(void *state, int size)
{
	(void)state;
	(void)size;
	return 0;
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

/* ends the second process at once */
void PORT_TEST_CALL port_test_exit(int code)
{
	fflush(stdout);
	_exit(code);
}

#else /* _WIN32 */

/* ======== a Windows host ======== */

/* the socket library's calls the test makes (standard calls), found by
   name at run time; a socket's address is 16 bytes: the family (2, the
   host's order), the port (2, network order), the address (4), 8 unused */
typedef uintptr_t port_test_socket;
#define PORT_TEST_NONE (~(port_test_socket)0)
#define PORT_TEST_IPV4 2
#define PORT_TEST_STREAM 1
#define PORT_TEST_DATAGRAM 2

static int (__stdcall *test_startup)(unsigned short version, void *data);
static port_test_socket (__stdcall *test_socket)(int family, int type, int protocol);
static int (__stdcall *test_bind)(port_test_socket s, const void *address, int length);
static int (__stdcall *test_name)(port_test_socket s, void *address, int *length);
static int (__stdcall *test_listen)(port_test_socket s, int waiting);
static port_test_socket (__stdcall *test_accept)(port_test_socket s, void *address, int *length);
static int (__stdcall *test_receive)(port_test_socket s, char *buffer, int length, int flags);
static int (__stdcall *test_send)(port_test_socket s, const char *buffer, int length, int flags);
static int (__stdcall *test_send_to)(port_test_socket s, const char *buffer, int length, int flags, const void *to, int to_length);
static int (__stdcall *test_close)(port_test_socket s);
static int (__stdcall *test_select)(int unused, void *read, void *write, void *failed, const void *limit);

/* the system's calls for a second process, found the same way (the game
   has calls of its own under some of these names) */
static unsigned long (__stdcall *test_own_path)(void *module, char *path, unsigned long room);
static unsigned long (__stdcall *test_wait_for)(void *handle, unsigned long milliseconds);
static int (__stdcall *test_exit_code)(void *handle, unsigned long *code);
static int (__stdcall *test_end)(void *handle, unsigned int code);

/* the C library's */
int __cdecl _putenv(const char *text);
intptr_t __cdecl _spawnl(int mode, const char *path, const char *argument, ...);
void __cdecl _exit(int code);

static const struct
{
	void *pointer;
	const char *library, *name;
} test_calls[] = {
	{ &test_startup, "ws2_32.dll", "WSAStartup" },
	{ &test_socket, "ws2_32.dll", "socket" },
	{ &test_bind, "ws2_32.dll", "bind" },
	{ &test_name, "ws2_32.dll", "getsockname" },
	{ &test_listen, "ws2_32.dll", "listen" },
	{ &test_accept, "ws2_32.dll", "accept" },
	{ &test_receive, "ws2_32.dll", "recv" },
	{ &test_send, "ws2_32.dll", "send" },
	{ &test_send_to, "ws2_32.dll", "sendto" },
	{ &test_close, "ws2_32.dll", "closesocket" },
	{ &test_select, "ws2_32.dll", "select" },
	{ &test_own_path, "kernel32.dll", "GetModuleFileNameA" },
	{ &test_wait_for, "kernel32.dll", "WaitForSingleObject" },
	{ &test_exit_code, "kernel32.dll", "GetExitCodeProcess" },
	{ &test_end, "kernel32.dll", "TerminateProcess" },
};

/* 1 when every call is found and the socket library started */
static int port_test_ready(void)
{
	static int state;
	unsigned int i;
	union
	{
		unsigned char bytes[1024];
		void *aligned;
	} answer;
	if (state)
		return state > 0;
	state = -1;
	for (i = 0; i < sizeof(test_calls) / sizeof(test_calls[0]); i++)
	{
		void *library = dlopen(test_calls[i].library, RTLD_NOW | RTLD_LOCAL);
		void *found = library ? dlsym(library, test_calls[i].name) : NULL;
		if (!found)
			return 0;
		memcpy(test_calls[i].pointer, &found, sizeof(found));
	}
	if (test_startup(0x0202, &answer))
		return 0;
	state = 1;
	return 1;
}

static void port_test_address(unsigned char *address, unsigned int host, unsigned int port)
{
	unsigned short family = PORT_TEST_IPV4;
	memset(address, 0, 16);
	memcpy(address, &family, 2);
	address[2] = (unsigned char)(port >> 8);
	address[3] = (unsigned char)port;
	address[4] = (unsigned char)(host >> 24);
	address[5] = (unsigned char)(host >> 16);
	address[6] = (unsigned char)(host >> 8);
	address[7] = (unsigned char)host;
}

static int port_test_number(port_test_socket s)
{
	return s == PORT_TEST_NONE ? -1 : (int)s;
}

static port_test_socket port_test_bound(int type, unsigned short *port)
{
	unsigned char address[16];
	int length = (int)sizeof(address);
	port_test_socket s;
	if (!port_test_ready())
		return PORT_TEST_NONE;
	s = test_socket(PORT_TEST_IPV4, type, 0);
	if (s == PORT_TEST_NONE)
		return s;
	port_test_address(address, 0x7f000001u, 0);
	if (test_bind(s, address, (int)sizeof(address)) || test_name(s, address, &length))
	{
		test_close(s);
		return PORT_TEST_NONE;
	}
	*port = (unsigned short)(address[2] << 8 | address[3]);
	return s;
}

/* a UDP port on the loopback interface that nothing holds now */
int PORT_TEST_CALL port_test_free_udp_port(unsigned short *port)
{
	port_test_socket s = port_test_bound(PORT_TEST_DATAGRAM, port);
	if (s == PORT_TEST_NONE)
		return -1;
	test_close(s);
	return 0;
}

/* a TCP listener on the loopback interface; its port in host order */
int PORT_TEST_CALL port_test_listen(unsigned short *port)
{
	port_test_socket s = port_test_bound(PORT_TEST_STREAM, port);
	if (s != PORT_TEST_NONE && test_listen(s, 4))
	{
		test_close(s);
		s = PORT_TEST_NONE;
	}
	return port_test_number(s);
}

/* until the socket has something to read */
static int port_test_wait(port_test_socket s)
{
	struct
	{
		unsigned int count;
		port_test_socket sockets[1];
	} set;
	long limit[2];
	set.count = 1;
	set.sockets[0] = s;
	limit[0] = PORT_TEST_WAIT / 1000;
	limit[1] = 0;
	return test_select(0, &set, NULL, NULL, limit) == 1 ? 0 : -1;
}

int PORT_TEST_CALL port_test_accept(int listener)
{
	port_test_socket s = (port_test_socket)(unsigned int)listener;
	if (!port_test_ready() || port_test_wait(s))
		return -1;
	return port_test_number(test_accept(s, NULL, NULL));
}

/* reads what has come and sends it back; the count, or -1 */
int PORT_TEST_CALL port_test_echo(int number)
{
	port_test_socket s = (port_test_socket)(unsigned int)number;
	char buffer[256];
	int count;
	if (!port_test_ready() || port_test_wait(s))
		return -1;
	count = test_receive(s, buffer, (int)sizeof(buffer), 0);
	if (count <= 0)
		return -1;
	return test_send(s, buffer, count, 0) == count ? count : -1;
}

int PORT_TEST_CALL port_test_close(int s)
{
	return port_test_ready() ? test_close((port_test_socket)(unsigned int)s) : -1;
}

static int port_test_udp_free(unsigned int port)
{
	unsigned char address[16];
	port_test_socket s;
	int result;
	if (!port_test_ready() || port > 0xffff)
		return 0;
	s = test_socket(PORT_TEST_IPV4, PORT_TEST_DATAGRAM, 0);
	if (s == PORT_TEST_NONE)
		return 0;
	port_test_address(address, 0, port);
	result = test_bind(s, address, (int)sizeof(address)) == 0;
	test_close(s);
	return result;
}

/* a UDP datagram of the test's own making to a port on the loopback
   interface, from a loopback address (any of 127.x.y.z), so many times;
   0 when all are sent */
int PORT_TEST_CALL port_test_send_from(unsigned int host, unsigned short port, const void *data, int length, int times)
{
	unsigned char address[16];
	port_test_socket s;
	int sent = -1;
	if (!port_test_ready())
		return -1;
	s = test_socket(PORT_TEST_IPV4, PORT_TEST_DATAGRAM, 0);
	if (s == PORT_TEST_NONE)
		return -1;
	port_test_address(address, host, 0);
	if (test_bind(s, address, (int)sizeof(address)) == 0)
	{
		port_test_address(address, 0x7f000001u, port);
		do
			sent = test_send_to(s, (const char *)data, length, 0, address, (int)sizeof(address));
		while (sent == length && --times > 0);
	}
	test_close(s);
	return sent == length ? 0 : -1;
}

/* this host has no signals that cut a wait short: only the wait */
int PORT_TEST_CALL port_test_interrupted_wait(int s, int milliseconds)
{
	unsigned char wanted = PORT_NET_READ, ready = 0;
	unsigned int start = port_net_milliseconds();
	if (port_net_wait(1, &s, &wanted, &ready, milliseconds) != 0)
		start = 0;
	return (int)(port_net_milliseconds() - start);
}

/* sets (or, for NULL, removes) one of the port's settings: in the C
   library's copy of the environment, which is what the port reads and
   what a second process gets */
int PORT_TEST_CALL port_test_setenv(const char *name, const char *value)
{
	size_t length = strlen(name) + (value ? strlen(value) : 0) + 2;
	char *text = (char *)malloc(length);
	int result;
	if (!text)
		return -1;
	strcpy(text, name);
	strcpy(text + strlen(text), "=");
	if (value)
		strcpy(text + strlen(text), value);
	result = _putenv(text);
	free(text);
	return result;
}

/* A second process. This host cannot split a process in two, so the
   second one is this program started again, with the state it needs in
   its environment as hexadecimal digits (PORT_ONLINE_TEST_SECOND); the
   test's main asks port_test_is_second first of all, and a process
   started so gets the state back and does the second process's part.
   The id is the process's handle, or -1 when none could be started; it
   is never 0 here. */
#define PORT_TEST_SECOND "PORT_ONLINE_TEST_SECOND"

int PORT_TEST_CALL port_test_second(const void *state, int size)
{
	static const char digits[] = "0123456789abcdef";
	static char path[1024], text[2 * 256 + 1];
	const unsigned char *bytes = (const unsigned char *)state;
	intptr_t process;
	unsigned long length;
	int i;
	if (!port_test_ready() || size < 0 || size > 256)
		return -1;
	length = test_own_path(NULL, path, (unsigned long)sizeof(path));
	if (!length || length >= sizeof(path))
		return -1;
	for (i = 0; i < size; i++)
	{
		text[2 * i] = digits[bytes[i] >> 4];
		text[2 * i + 1] = digits[bytes[i] & 15];
	}
	text[2 * size] = 0;
	if (port_test_setenv(PORT_TEST_SECOND, text))
		return -1;
	fflush(NULL);
	process = _spawnl(1 /* do not wait for it */, path, "second", (const char *)NULL);
	port_test_setenv(PORT_TEST_SECOND, NULL);
	return process > 0 && process < 0x7fffffff ? (int)process : -1;
}

/* 1 in a process port_test_second started, with the state it was given */
int PORT_TEST_CALL port_test_is_second(void *state, int size)
{
	const char *text = getenv(PORT_TEST_SECOND);
	unsigned char *bytes = (unsigned char *)state;
	int i;
	if (!text || size < 0 || strlen(text) != 2 * (size_t)size)
		return 0;
	for (i = 0; i < 2 * size; i++)
	{
		int digit = text[i] >= '0' && text[i] <= '9' ? text[i] - '0' : text[i] >= 'a' && text[i] <= 'f' ? text[i] - 'a' + 10 : -1;
		if (digit < 0)
			return 0;
		if (i & 1)
			bytes[i / 2] = (unsigned char)(bytes[i / 2] | digit);
		else
			bytes[i / 2] = (unsigned char)(digit << 4);
	}
	port_test_setenv(PORT_TEST_SECOND, NULL);
	return 1;
}

/* waits up to milliseconds for the second process to end: its exit
   status, -1 when it ended otherwise, -2 while it still runs; with a
   negative time it is stopped (-1) */
int PORT_TEST_CALL port_test_wait_child(int child, int milliseconds)
{
	void *process = (void *)(intptr_t)child;
	unsigned long waited, code = 0;
	if (!port_test_ready())
		return -1;
	if (milliseconds < 0)
	{
		test_end(process, 1);
		test_wait_for(process, PORT_TEST_WAIT);
		return -1;
	}
	waited = test_wait_for(process, (unsigned long)milliseconds);
	if (waited == 0x102)                 /* the time ran out */
		return -2;
	if (waited != 0 || !test_exit_code(process, &code))
		return -1;
	return (int)code;
}

/* ends the second process at once */
void PORT_TEST_CALL port_test_exit(int code)
{
	fflush(NULL);
	_exit(code);
}

#endif /* each host's part */

/* ======== the shared part ======== */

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
	return port_test_send_from(0x7f000001u, port, data, length, 1);
}

/* a voice decoder given a minute of the same frame, the one that adds the
   most to itself, then a tone as an encoder makes it, beside a decoder
   that only gets the tone: 1 when the two end up about as loud */
int PORT_TEST_CALL port_test_codec_recovers(void)
{
	static struct port_voice_encoder encoder;
	static struct port_voice_decoder spoiled, fresh;
	unsigned char frame[PORT_VOICE_CODEC_BYTES];
	short speech[PORT_VOICE_CODEC_SAMPLES], heard[PORT_VOICE_CODEC_SAMPLES];
	double after = 0, alone = 0;
	int i, n;
	port_voice_encoder_start(&encoder);
	port_voice_decoder_start(&spoiled);
	port_voice_decoder_start(&fresh);
	memset(frame, 0xff, sizeof(frame));
	for (n = 0; n < 3000; n++)
		port_voice_decode(&spoiled, frame, heard);
	for (n = 0; n < 100; n++)
	{
		for (i = 0; i < PORT_VOICE_CODEC_SAMPLES; i++)
			speech[i] = (short)(8000 * sin((n * PORT_VOICE_CODEC_SAMPLES + i) * 6.28318530718 * 200 / PORT_VOICE_CODEC_RATE));
		port_voice_encode(&encoder, speech, frame);
		port_voice_decode(&spoiled, frame, heard);
		for (i = 0; n >= 50 && i < PORT_VOICE_CODEC_SAMPLES; i++)
			after += (double)heard[i] * heard[i];
		port_voice_decode(&fresh, frame, heard);
		for (i = 0; n >= 50 && i < PORT_VOICE_CODEC_SAMPLES; i++)
			alone += (double)heard[i] * heard[i];
	}
	return alone > 0 && after > alone / 2 && after < alone * 2;
}

/* a pause, as a frame of the game's loop takes */
void PORT_TEST_CALL port_test_sleep(int milliseconds)
{
	struct timespec pause;
	pause.tv_sec = milliseconds / 1000;
	pause.tv_nsec = (long)(milliseconds % 1000) * 1000000L;
	nanosleep(&pause, NULL);
}

/* ---- sound files for the sound headset ---- */

#define PORT_TEST_RATE 8000

/* words in the made speech: where each begins and ends, in milliseconds */
static const int port_test_words[2][2] = { { 400, 1300 }, { 2200, 3000 } };
#define PORT_TEST_SPEECH 3600

/* a voice made of pulses and three resonances, as a throat and a mouth
   make one, moving between vowels; two words with a pause between them.
   A 16-bit file of one channel at rate samples a second. 0 when written */
int PORT_TEST_CALL port_test_speech(const char *name, int rate)
{
	static const double vowels[4][3] = { { 730, 1090, 2440 }, { 270, 2290, 3010 }, { 300, 870, 2240 }, { 530, 1840, 2480 } };
	static const double widths[3] = { 70, 100, 150 };
	static double sound[PORT_TEST_SPEECH * PORT_TEST_RATE / 1000];
	const int count = (int)(sizeof(sound) / sizeof(sound[0]));
	double place[3] = { 730, 1090, 2440 }, memory[3][2], phase = 0, before = 0, most = 1e-9;
	unsigned char header[44] = { 'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ', 16, 0, 0, 0, 1, 0, 1, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 16, 0, 'd', 'a', 't', 'a' };
	unsigned int numbers[4];
	FILE *file;
	int i, j, word;
	memset(memory, 0, sizeof(memory));
	for (i = 0; i < count; i++)
	{
		double time = i * 1000.0 / PORT_TEST_RATE, loud = 0, pulse, value;
		const double *vowel = vowels[(i / 1600) % 4];
		for (word = 0; word < 2; word++)
		{
			double in = time - port_test_words[word][0], out = port_test_words[word][1] - time;
			if (in > 0 && out > 0)
				loud = in < 30 ? in / 30 : out < 60 ? out / 60 : 1;
		}
		phase += (120 + 30 * sin(time / 190)) / PORT_TEST_RATE;
		if (phase >= 1)
			phase -= 1;
		pulse = phase < 0.6 ? (phase / 0.6) * (phase / 0.6) * (1 - phase / 0.6) * 6.75 : 0;
		value = (pulse - before) * loud;
		before = pulse;
		for (j = 0; j < 3; j++)
		{
			double r = exp(-M_PI * widths[j] / PORT_TEST_RATE), c, next;
			place[j] += (vowel[j] - place[j]) * 0.004;
			c = 2 * r * cos(2 * M_PI * place[j] / PORT_TEST_RATE);
			next = (1 - c + r * r) * value + c * memory[j][0] - r * r * memory[j][1];
			memory[j][1] = memory[j][0];
			memory[j][0] = next;
			value = next;
		}
		sound[i] = value;
		if (fabs(value) > most)
			most = fabs(value);
	}
	file = fopen(name, "wb");
	if (!file)
		return -1;
	numbers[0] = 36 + 2 * (unsigned int)count;
	numbers[1] = (unsigned int)rate;
	numbers[2] = 2 * (unsigned int)rate;
	numbers[3] = 2 * (unsigned int)count;
	for (i = 0; i < 4; i++)
	{
		header[4 + i] = (unsigned char)(numbers[0] >> 8 * i);
		header[24 + i] = (unsigned char)(numbers[1] >> 8 * i);
		header[28 + i] = (unsigned char)(numbers[2] >> 8 * i);
		header[40 + i] = (unsigned char)(numbers[3] >> 8 * i);
	}
	fwrite(header, 1, sizeof(header), file);
	for (i = 0; i < count; i++)
	{
		int value = (int)floor(sound[i] / most * 12000 + 0.5);
		unsigned char bytes[2];
		bytes[0] = (unsigned char)value;
		bytes[1] = (unsigned char)(value >> 8);
		fwrite(bytes, 1, sizeof(bytes), file);
	}
	return fclose(file) ? -1 : 0;
}

static int port_test_sound(const char *name, int skip, short *samples, int room)
{
	FILE *file = fopen(name, "rb");
	int count = 0, low, high;
	if (!file)
		return -1;
	fseek(file, skip, SEEK_SET);
	while (count < room && (low = fgetc(file)) != EOF && (high = fgetc(file)) != EOF)
		samples[count++] = (short)(low | high << 8);
	fclose(file);
	return count;
}

/* how a word of a spoken file came out in a heard one (its header skip
   bytes long): the milliseconds it came later, how alike the two waves
   are there (in hundredths, 100 the same), and how loud (in hundredths of
   the spoken word). 0, or -1 without the files */
int PORT_TEST_CALL port_test_heard(const char *spoken, const char *heard, int skip, int word, int *later, int *alike, int *loud)
{
	static short a[PORT_TEST_RATE * 8], b[PORT_TEST_RATE * 12];
	int count_a = port_test_sound(spoken, 44, a, PORT_TEST_RATE * 8), count_b = port_test_sound(heard, skip, b, PORT_TEST_RATE * 12);
	int from = port_test_words[word][0] * (PORT_TEST_RATE / 1000), to = port_test_words[word][1] * (PORT_TEST_RATE / 1000);
	double best = -2, own = 0;
	int lag, i;
	if (count_a < to || count_b < 0)
		return -1;
	for (i = from; i < to; i++)
		own += (double)a[i] * a[i];
	*later = 0;
	*loud = 0;
	for (lag = 0; lag < PORT_TEST_RATE * 3 / 2 && to + lag <= count_b; lag++)
	{
		double across = 0, other = 1;
		for (i = from; i < to; i++)
		{
			across += (double)a[i] * b[i + lag];
			other += (double)b[i + lag] * b[i + lag];
		}
		if (across / sqrt(own * other) > best)
		{
			best = across / sqrt(own * other);
			*later = lag * 1000 / PORT_TEST_RATE;
			*loud = (int)(100 * sqrt(other / own));
		}
	}
	*alike = (int)(100 * best);
	return 0;
}

/* the pitch of what is said in a sound file, in hertz: the middle one of
   those of every loud 60 ms. The pitch of a piece is the shortest time
   after which it is nearly as alike as it ever gets. 0 when nothing is loud */
int PORT_TEST_CALL port_test_pitch(const char *name, int skip)
{
	static short b[PORT_TEST_RATE * 12];
	int found[PORT_TEST_RATE], count = port_test_sound(name, skip, b, PORT_TEST_RATE * 12), pieces = 0, at, i, j;
	const int piece = PORT_TEST_RATE * 60 / 1000, shortest = PORT_TEST_RATE / 260, longest = PORT_TEST_RATE / 38;
	for (at = 0; at + piece + longest <= count && pieces < PORT_TEST_RATE; at += piece)
	{
		double alike[PORT_TEST_RATE / 38 + 1], own = 0, most = 0;
		for (i = 0; i < piece; i++)
			own += (double)b[at + i] * b[at + i];
		if (own < 1.0e6 * piece)
			continue;
		for (j = shortest; j <= longest; j++)
		{
			double across = 0, other = 1;
			for (i = 0; i < piece; i++)
			{
				across += (double)b[at + i] * b[at + i + j];
				other += (double)b[at + i + j] * b[at + i + j];
			}
			alike[j] = across / sqrt(own * other);
			if (alike[j] > most)
				most = alike[j];
		}
		for (j = shortest; j < longest && !(alike[j] > 0.85 * most && alike[j] >= alike[j + 1]); j++)
			;
		if (most > 0.3)
			found[pieces++] = PORT_TEST_RATE / j;
	}
	for (i = 1; i < pieces; i++)
		for (j = i; j > 0 && found[j] < found[j - 1]; j--)
		{
			int other = found[j];
			found[j] = found[j - 1];
			found[j - 1] = other;
		}
	return pieces ? found[pieces / 2] : 0;
}

/* samples in a heard file, and how many of them are not 0 */
int PORT_TEST_CALL port_test_sound_size(const char *name, int skip, int *sounding)
{
	static short b[PORT_TEST_RATE * 12];
	int count = port_test_sound(name, skip, b, PORT_TEST_RATE * 12), i;
	*sounding = 0;
	for (i = 0; i < count; i++)
		*sounding += b[i] != 0;
	return count;
}

/* a name for a file of the test's, in the folder it runs in */
void PORT_TEST_CALL port_test_remove(const char *name)
{
	remove(name);
}

/* what the sound headset's threads have for a fault's report.
   On a POSIX host: the lines the test's stand-in for the sound library
   wrote to the file (its PORT_TEST_SERVER_STACKS: one for each stream, at
   its first read or write on the thread voice_sound.c started), counted,
   with the smallest alternate signal stack of the recording streams' and
   of the playing streams' threads in bytes (0: a thread had none, or no
   such stream wrote a line). On Windows there are no signal stacks: the
   host layer's thread start keeps the room on each thread's own stack
   when the program has the port's start-up, which the runtime's call
   says; -1 with it, -2 without. */
#ifdef _WIN32
#include "../runtime/host_faults.h"
#endif

#ifdef __aarch64__
typedef unsigned int port_test_size;
#else
typedef unsigned long port_test_size;
#endif

int PORT_TEST_CALL port_test_thread_stacks(const char *name, port_test_size *recording, port_test_size *playing)
{
#ifdef _WIN32
	(void)name;
	*recording = *playing = 0;
	return port_host_fault_stack() == 1 ? -1 : -2;
#else
	FILE *file = fopen(name, "r");
	char line[160], kind[16];
	int count = 0, seen[2] = { 0, 0 }, number;
	unsigned long least[2] = { 0, 0 }, bytes;
	*recording = *playing = 0;
	if (!file)
		return 0;
	while (fgets(line, sizeof(line), file))
	{
		int which;
		if (sscanf(line, "stream %d %15[a-z]: alternate signal stack %lu bytes", &number, kind, &bytes) != 3)
			continue;
		which = strcmp(kind, "recording") != 0;
		if (!seen[which] || bytes < least[which])
			least[which] = bytes;
		seen[which] = 1;
		count++;
	}
	fclose(file);
	*recording = least[0];
	*playing = least[1];
	return count;
#endif
}

/* the setting of a run whose only part is a stack overflow on one of the
   sound headset's threads (build_test.py's runs with the stand-in's
   PORT_TEST_SERVER_OVERFLOW): 1 when it is set */
int PORT_TEST_CALL port_test_overflow_run(void)
{
	const char *kind = getenv("PORT_TEST_SERVER_OVERFLOW");
	return kind && *kind;
}

#else

/* an empty file is not valid C */
typedef int port_online_native_test_host_offline;

#endif
