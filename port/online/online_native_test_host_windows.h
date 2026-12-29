/* port: This file supplies Windows sockets, settings and a second process
   for the native networking test. Start with port_test_ready to see how
   it finds system calls at run time without Windows headers. See
   docs/how_it_works.md, "On Windows". Start with port_test_bound for
   sockets and port_test_second for how the client runs this program again.
   Only online_native_test_host.c includes this file.
   online_native_test_host_posix.h is its POSIX counterpart. */
#ifndef PORT_ONLINE_ONLINE_NATIVE_TEST_HOST_WINDOWS_H
#define PORT_ONLINE_ONLINE_NATIVE_TEST_HOST_WINDOWS_H

#include <dlfcn.h>
#include <stdint.h>

/* the socket library's calls the test makes (standard calls), found by
   name at run time; a socket's address is 16 bytes: the family (2, the
   host's order), the port (2, network order), the address (4), 8 unused */
typedef uintptr_t port_test_socket;
#define PORT_TEST_NONE (~(port_test_socket)0)
#define PORT_TEST_WINSOCK_VERSION_2_2 0x0202
#define PORT_TEST_IPV4 2
#define PORT_TEST_IPV4_SOCKET_ADDRESS_BYTES 16
#define PORT_TEST_IPV4_ADDRESS_OFFSET 4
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

/* Find the calls in test_calls and start the socket library, at the first
   call only. Return 1 when every call is found and the library started, or 0
   when not. Later calls give the same answer without another try. */
static int port_test_ready(void)
{
	static int state;                      /* 0: not tried yet, 1: ready, -1: failed */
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
	if (test_startup(PORT_TEST_WINSOCK_VERSION_2_2, &answer))
		return 0;
	state = 1;
	return 1;
}

/* the 16 bytes of an address, from a host and a port in host order */
static void port_test_address(unsigned char *address, unsigned int host, unsigned int port)
{
	unsigned short family = PORT_TEST_IPV4;
	memset(address, 0, PORT_TEST_IPV4_SOCKET_ADDRESS_BYTES);
	memcpy(address, &family, 2);
	port_write_be16(address + 2, port);
	port_write_be16(address + PORT_TEST_IPV4_ADDRESS_OFFSET, host >> 16);
	port_write_be16(address + PORT_TEST_IPV4_ADDRESS_OFFSET + 2, host);
}

/* a socket as the number the test knows it by; -1 for none */
static int port_test_number(port_test_socket s)
{
	return s == PORT_TEST_NONE ? -1 : (int)s;
}

/* a socket bound to a free port on the loopback interface, and that port in host
   order */
static port_test_socket port_test_bound(int type, unsigned short *port)
{
	unsigned char address[PORT_TEST_IPV4_SOCKET_ADDRESS_BYTES];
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
	*port = (unsigned short)port_read_be16(address + 2);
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

/* Wait for the socket to become readable. Return 0 when it is ready
   or -1 if the wait times out or select fails. The library takes a set as
   a count and its sockets, and a limit as seconds and microseconds. */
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
	unsigned char address[PORT_TEST_IPV4_SOCKET_ADDRESS_BYTES];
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
	unsigned char address[PORT_TEST_IPV4_SOCKET_ADDRESS_BYTES];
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

/* Measure how many milliseconds port_net_wait takes on a socket with nothing
   to read. Return -1 if the wait fails or the socket becomes ready. This host
   has no signals to interrupt it. */
int PORT_TEST_CALL port_test_interrupted_wait(int s, int milliseconds)
{
	unsigned char wanted = PORT_NET_READ, ready = 0;
	unsigned int start = port_net_milliseconds();
	if (port_net_wait(1, &s, &wanted, &ready, milliseconds) != 0)
		return -1;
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

/* A second process. This host cannot split a process in two, so the second one is
   this program started again, with the state it needs in its environment as
   hexadecimal digits. After the overflow check, main asks port_test_is_second: a
   process started so gets the state back and does the second one's part */
#define PORT_TEST_SECOND "PORT_ONLINE_TEST_SECOND"
#define PORT_TEST_STATE_ROOM 256       /* the most bytes of state */

/* Start another copy of this program with up to PORT_TEST_STATE_ROOM
   bytes of state. Return its process handle as a positive int.
   Return -1 on failure or if the handle falls outside the range
   from 1 through 0x7ffffffe. */
int PORT_TEST_CALL port_test_second(const void *state, int size)
{
	static const char digits[] = "0123456789abcdef";
	static char path[1024], text[2 * PORT_TEST_STATE_ROOM + 1];
	const unsigned char *bytes = (const unsigned char *)state;
	intptr_t process;
	unsigned long length;
	int i;
	if (!port_test_ready() || size < 0 || size > PORT_TEST_STATE_ROOM)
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

/* Read one lowercase hexadecimal digit, returning -1 for any other character. */
static int port_test_hex_digit(char c)
{
	if (c >= '0' && c <= '9')
		return c - '0';
	if (c >= 'a' && c <= 'f')
		return c - 'a' + 10;
	return -1;
}

/* 1 in a process port_test_second started, with the state it was given;
   removes that state from the environment. A bad digit leaves the
   setting intact and the preceding digits written, even half a byte. */
int PORT_TEST_CALL port_test_is_second(void *state, int size)
{
	const char *text = getenv(PORT_TEST_SECOND);
	unsigned char *bytes = (unsigned char *)state;
	int i;
	if (!text || size < 0 || strlen(text) != 2 * (size_t)size)
		return 0;
	for (i = 0; i < size; i++)
	{
		int high = port_test_hex_digit(text[2 * i]);
		int low = port_test_hex_digit(text[2 * i + 1]);
		if (high < 0)
			return 0;
		bytes[i] = (unsigned char)(high << 4);
		if (low < 0)
			return 0;
		bytes[i] |= (unsigned char)low;
	}
	port_test_setenv(PORT_TEST_SECOND, NULL);
	return 1;
}

/* waits up to milliseconds for the second process to end: its exit
   status, -1 when the wait or the question about its status fails,
   -2 when time runs out; a negative time asks it to stop (-1) */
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

/* Flush all output and end the calling process at once with this exit status.
   The second process calls it when its part is done. */
void PORT_TEST_CALL port_test_exit(int code)
{
	fflush(NULL);
	_exit(code);
}

#endif
