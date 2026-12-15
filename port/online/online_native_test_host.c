/* port: the host side of the native networking test
   (online_native_test.cpp): what the test needs and the game never does
   itself, on the host's sockets. It finds free loopback ports, plays the
   far end of a TCP connection (listen, accept, echo, close), since the
   game only ever connects out, and sends a datagram that is not the
   port's. It also sets the port's settings in the environment and starts
   and waits for the second process the peer checks need, and makes and
   compares the sound headset's files. Host code, built like
   online_host.c. */

#ifdef PORT_ONLINE_NATIVE

#define _GNU_SOURCE
#include <arpa/inet.h>
#include <math.h>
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
		fputc(value & 0xff, file);
		fputc(value >> 8 & 0xff, file);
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
