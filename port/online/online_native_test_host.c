/* port: This file supplies the host calls that online_native_test.cpp
   needs and the game never makes itself. It builds like online_host.c.
   Start with port_test_free_base for network ports, port_test_codec_recovers
   for the voice decoder and port_test_clock for control of time.
   port_test_speech starts the group that makes and compares headset
   recordings. port_test_thread_stacks checks the space that headset
   threads have for reporting faults.

   What differs between the hosts is in online_native_test_host_posix.h and
   online_native_test_host_windows.h: free ports, the far end of a TCP
   connection (the game only ever connects out), datagrams that are not the
   port's or come from another loopback address, the settings in the
   environment, and the second process that the checks of a peer need. */

#ifdef PORT_ONLINE_NATIVE

#ifndef _WIN32
#define _GNU_SOURCE
#endif
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "online_bytes.h"
#include "online_host.h"
#include "voice_codec.h"

#define PORT_TEST_CALL __attribute__((cdecl))

/* the longest wait for a socket, in milliseconds: it is there for what never comes */
#define PORT_TEST_WAIT 60000
#define PORT_TEST_LOOPBACK 0x7f000001u

/* whether a UDP port on any address is free now (each host's part) */
static int port_test_udp_free(unsigned int port);
int PORT_TEST_CALL port_test_free_udp_port(unsigned short *port);

#ifdef _WIN32
#include "online_native_test_host_windows.h"
#else
#include "online_native_test_host_posix.h"
#endif

/* The port checks seven ports, 1000 through 1006, when it chooses a base. */
#define PORT_TEST_PORTS 7

/* Find a base that leaves all seven ports free. Store it in *base
   and return 0 on success. Return -1 if the search fails. Consecutive
   bases must share no ports because a test can give them to two copies
   that run together. */
int PORT_TEST_CALL port_test_free_base(unsigned int *base)
{
	static unsigned int last;
	int tries;
	for (tries = 0; tries < 100; tries++)
	{
		unsigned short port = 0;
		unsigned int found, i;
		if (port_test_free_udp_port(&port) || port <= 1000)
			continue;
		found = port - 1000u;
		if (found < last + PORT_TEST_PORTS && last < found + PORT_TEST_PORTS)
			continue;
		for (i = 0; i < PORT_TEST_PORTS && port_test_udp_free(port + i); i++)
			;
		if (i == PORT_TEST_PORTS)
		{
			*base = last = found;
			return 0;
		}
	}
	return -1;
}

/* a plain UDP datagram, with no header, to a port on the loopback
   interface; 0 when sent */
int PORT_TEST_CALL port_test_send_raw(unsigned short port, const void *data, int length)
{
	return port_test_send_from(PORT_TEST_LOOPBACK, port, data, length, 1);
}

/* Sum the squared samples in a decoder frame or a stretch of recorded sound. */
static double port_test_energy(const short *samples, int count)
{
	double energy = 0;
	int i;
	for (i = 0; i < count; i++)
		energy += (double)samples[i] * samples[i];
	return energy;
}

/* Check whether a voice decoder recovers after a minute of frames made to
   spoil it. Every bit in them is set. That picks the largest share of the
   sound one pitch period ago, which is more than all of it, so the sound
   grows and grows (voice_codec.c). Then feed the same encoded tone to
   this decoder and a fresh one. Return 1 if the fresh decoder produces
   sound and the energy of the other decoder's output in the last second
   is more than half and less than twice that of the fresh decoder. */
int PORT_TEST_CALL port_test_codec_recovers(void)
{
	static struct port_voice_encoder encoder;
	static struct port_voice_decoder spoiled, fresh;
	unsigned char frame[PORT_VOICE_CODEC_BYTES];
	short speech[PORT_VOICE_CODEC_SAMPLES], heard[PORT_VOICE_CODEC_SAMPLES];
	const int frames_per_second = PORT_VOICE_CODEC_RATE / PORT_VOICE_CODEC_SAMPLES;
	double spoiled_energy = 0, fresh_energy = 0;
	int i, n;
	port_voice_encoder_start(&encoder);
	port_voice_decoder_start(&spoiled);
	port_voice_decoder_start(&fresh);
	memset(frame, 0xff, sizeof(frame));
	for (n = 0; n < 60 * frames_per_second; n++)
		port_voice_decode(&spoiled, frame, heard);
	for (n = 0; n < 2 * frames_per_second; n++)
	{
		for (i = 0; i < PORT_VOICE_CODEC_SAMPLES; i++)
			speech[i] = (short)(8000 * sin((n * PORT_VOICE_CODEC_SAMPLES + i) * 6.28318530718 * 200 / PORT_VOICE_CODEC_RATE));
		port_voice_encode(&encoder, speech, frame);
		port_voice_decode(&spoiled, frame, heard);
		if (n >= frames_per_second)
			spoiled_energy += port_test_energy(heard, PORT_VOICE_CODEC_SAMPLES);
		port_voice_decode(&fresh, frame, heard);
		if (n >= frames_per_second)
			fresh_energy += port_test_energy(heard, PORT_VOICE_CODEC_SAMPLES);
	}
	return fresh_energy > 0 && spoiled_energy > fresh_energy / 2 && spoiled_energy < fresh_energy * 2;
}

/* ---- the test's clock ----
   The port reads the time by port_net_milliseconds, and in this program the link puts
   the function below in front of it (build_test.py; family_test.py on ARM). It gives the
   PC's time, until a part of the test takes the clock over. Then the time stands still,
   and port_test_sleep alone moves it: a pause is as long as it says on a busy PC too. */

unsigned int PORT_NET_CALL __real_port_net_milliseconds(void);

static int port_test_own_clock;
static unsigned int port_test_moment;  /* the test's time, or how far it is ahead of the PC's */
static int port_test_streams;          /* the streams of the stand-in sound server that go by the clock too */

unsigned int PORT_NET_CALL __wrap_port_net_milliseconds(void)
{
	unsigned int moment = __atomic_load_n(&port_test_moment, __ATOMIC_ACQUIRE);
	return __atomic_load_n(&port_test_own_clock, __ATOMIC_ACQUIRE) ? moment : __real_port_net_milliseconds() + moment;
}

/* 1: the clock is the test's from now on; 0: it goes on from there with the PC's */
void PORT_TEST_CALL port_test_clock(int own)
{
	unsigned int now = __wrap_port_net_milliseconds();
	__atomic_store_n(&port_test_moment, own ? now : now - __real_port_net_milliseconds(), __ATOMIC_RELEASE);
	__atomic_store_n(&port_test_own_clock, own, __ATOMIC_RELEASE);
}

/* a function of the stand-in for the sound server's library, which the headset loads by the same name */
static void *port_test_server_call(const char *name)
{
	const char *library = getenv("PORT_ONLINE_HEADSET_LIBRARY");
	return dlsym(dlopen(library ? library : "libpulse.so.0", RTLD_NOW), name);
}

/* From here on the stand-in sound server's streams go by the test's clock; call it before
   they are opened. 0: they go on with the PC's, and none is waited for */
void PORT_TEST_CALL port_test_server_clock(int own)
{
	void (*clock)(int);
	*(void **)&clock = port_test_server_call("stand_in_clock");
	clock(own);
	port_test_streams = 0;
}

/* Advance the stand-in sound server's clock by the given number of
   milliseconds. Return 0 when exactly port_test_streams streams have
   finished all work due. Other streams may still be working. If the
   count does not match within a minute, return -1 and stop waiting
   for streams on later calls to port_test_sleep. */
static int port_test_streams_go_on(int milliseconds)
{
	int (*go_on)(int, int);
	*(void **)&go_on = port_test_server_call("stand_in_go_on");
	if (!go_on(milliseconds, port_test_streams))
		return 0;
	printf("note: the headset's %d streams stand still\n", port_test_streams);
	port_test_streams = 0;
	return -1;
}

/* Wait for exactly the requested number of streams to finish all work
   due. Return 0 when the count matches. On the test clock, each later
   call to port_test_sleep waits for the same count. If a wait times
   out, later calls stop waiting. Return -1 if this first wait times out. */
int PORT_TEST_CALL port_test_server_streams(int streams)
{
	port_test_streams = streams;
	return port_test_streams_go_on(0);
}

/* Pause for the given number of milliseconds, as in the game's frame
   loop. On the test clock, advance time and wait for any sound streams
   the test tracks to catch up. On the PC's clock, call nanosleep. */
void PORT_TEST_CALL port_test_sleep(int milliseconds)
{
	struct timespec pause;
	if (port_test_own_clock)
	{
		__atomic_add_fetch(&port_test_moment, (unsigned int)milliseconds, __ATOMIC_RELEASE);
		if (port_test_streams)
			port_test_streams_go_on(milliseconds);
		return;
	}
	pause.tv_sec = milliseconds / 1000;
	pause.tv_nsec = (long)(milliseconds % 1000) * 1000000L;
	nanosleep(&pause, NULL);
}

/* ---- sound files for the sound headset ---- */

#define PORT_TEST_RATE PORT_VOICE_CODEC_RATE
#define PORT_TEST_WAV_HEADER_BYTES 44

/* words in the made speech: where each begins and ends, in milliseconds */
static const int port_test_words[2][2] = { { 400, 1300 }, { 2200, 3000 } };
#define PORT_TEST_SPEECH 3600          /* the length of the whole speech, in milliseconds */

/* Write a 16-bit mono WAV file with two spoken words and a pause
   between them. Generate the samples at 8000 samples per second.
   Use rate only in the file header. Pulses and three resonances
   imitate the throat and mouth as the voice moves between vowels.
   The pitch swings between 90 and 150 hertz. A pulse fills the first 0.6
   of its period, and the factor 6.75 makes its peak 1. With each sample
   the resonances go 0.004 of the way to the present vowel's. The loudest
   sample is written as 12000.
   Return 0 on success or -1 if opening or closing the file fails. */
int PORT_TEST_CALL port_test_speech(const char *name, int rate)
{
	static const double vowels[4][3] = { { 730, 1090, 2440 }, { 270, 2290, 3010 }, { 300, 870, 2240 }, { 530, 1840, 2480 } };
	static const double widths[3] = { 70, 100, 150 };
	static double sound[PORT_TEST_SPEECH * PORT_TEST_RATE / 1000];
	const int samples_per_vowel = PORT_TEST_RATE / 5;
	const int count = (int)(sizeof(sound) / sizeof(sound[0]));
	double resonances[3], memory[3][2];
	double phase = 0, last_pulse = 0, peak = 1e-9;
	unsigned char header[PORT_TEST_WAV_HEADER_BYTES] = {
		'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ', 16, 0, 0, 0, 1, 0, 1, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 16, 0, 'd', 'a', 't', 'a' };
	const unsigned int sample_bytes = 2 * (unsigned int)count;
	FILE *file;
	int i, j, word;
	memcpy(resonances, vowels[0], sizeof(resonances));
	memset(memory, 0, sizeof(memory));
	for (i = 0; i < count; i++)
	{
		double time = i * 1000.0 / PORT_TEST_RATE, loud = 0, pulse, value;
		const double *vowel = vowels[(i / samples_per_vowel) % 4];
		for (word = 0; word < 2; word++)
		{
			double in = time - port_test_words[word][0], out = port_test_words[word][1] - time;
			if (in > 0 && out > 0)
				loud = in < 30 ? in / 30 : out < 60 ? out / 60 : 1;
		}
		/* The pitch modulation advances one radian every 190 ms. */
		phase += (120 + 30 * sin(time / 190)) / PORT_TEST_RATE;
		if (phase >= 1)
			phase -= 1;
		pulse = phase < 0.6 ? (phase / 0.6) * (phase / 0.6) * (1 - phase / 0.6) * 6.75 : 0;
		value = (pulse - last_pulse) * loud;
		last_pulse = pulse;
		for (j = 0; j < 3; j++)
		{
			double r = exp(-M_PI * widths[j] / PORT_TEST_RATE), c, next;
			resonances[j] += (vowel[j] - resonances[j]) * 0.004;
			c = 2 * r * cos(2 * M_PI * resonances[j] / PORT_TEST_RATE);
			next = (1 - c + r * r) * value + c * memory[j][0] - r * r * memory[j][1];
			memory[j][1] = memory[j][0];
			memory[j][0] = next;
			value = next;
		}
		sound[i] = value;
		if (fabs(value) > peak)
			peak = fabs(value);
	}
	file = fopen(name, "wb");
	if (!file)
		return -1;
	port_write_le32(header + 4, sizeof(header) - 8 + sample_bytes);  /* RIFF size excludes the first eight bytes */
	port_write_le32(header + 24, (unsigned int)rate);
	port_write_le32(header + 28, 2 * (unsigned int)rate);
	port_write_le32(header + 40, sample_bytes);
	fwrite(header, 1, sizeof(header), file);
	for (i = 0; i < count; i++)
	{
		int value = (int)floor(sound[i] / peak * 12000 + 0.5);
		unsigned char bytes[2];
		port_write_le16(bytes, (unsigned int)value);
		fwrite(bytes, 1, sizeof(bytes), file);
	}
	return fclose(file) ? -1 : 0;
}

/* the samples of a sound file after its first skip bytes, at most room of
   them: how many, or -1 without the file */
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

/* Return the normalized correlation of two stretches of count samples:
   close to 1 when b is the same wave as a. own is the energy of a, which
   the caller already knows (port_test_energy). other receives the energy
   of b for the loudness test, unless it is NULL. That energy starts at
   one, so silence in b gives a zero correlation with a spoken word. */
static double port_test_correlation(const short *a, const short *b, int count, double own, double *other)
{
	double across = 0, energy = 1;
	int i;
	for (i = 0; i < count; i++)
	{
		across += (double)a[i] * b[i];
		energy += (double)b[i] * b[i];
	}
	if (other)
		*other = energy;
	return across / sqrt(own * energy);
}

/* Find the best match for a spoken word at delays from zero to just
   under 1.5 seconds. Skip the first skip bytes of the heard file.
   Report the delay in milliseconds, the similarity in hundredths and
   the loudness in hundredths of the spoken word's loudness. Even
   identical waves can score 99 because the calculation adds one to
   the heard energy and drops the fractional part of the score.
   Return -1 if either file cannot open or the spoken file ends before
   the word does. Otherwise return 0. If no whole word fits in the
   heard file, set alike to -200 and both later and loud to 0. */
int PORT_TEST_CALL port_test_heard(const char *spoken, const char *heard, int skip, int word, int *later, int *alike, int *loud)
{
	static short a[PORT_TEST_RATE * 8], b[PORT_TEST_RATE * 12];
	int count_a = port_test_sound(spoken, PORT_TEST_WAV_HEADER_BYTES, a, (int)(sizeof(a) / sizeof(a[0])));
	int count_b = port_test_sound(heard, skip, b, (int)(sizeof(b) / sizeof(b[0])));
	int from = port_test_words[word][0] * (PORT_TEST_RATE / 1000), to = port_test_words[word][1] * (PORT_TEST_RATE / 1000);
	double best = -2, own;
	int lag;
	if (count_a < to || count_b < 0)
		return -1;
	own = port_test_energy(a + from, to - from);
	*later = 0;
	*loud = 0;
	for (lag = 0; lag < PORT_TEST_RATE * 3 / 2 && to + lag <= count_b; lag++)
	{
		double other;
		double correlation = port_test_correlation(a + from, b + from + lag, to - from, own, &other);
		if (correlation > best)
		{
			best = correlation;
			*later = lag * 1000 / PORT_TEST_RATE;
			*loud = (int)(100 * sqrt(other / own));
		}
	}
	*alike = (int)(100 * best);
	return 0;
}

/* Return the median pitch in hertz of the loud 60 ms pieces of speech.
   Skip the first skip bytes of the file. Compare each piece with
   delayed copies of itself. Use the first peak above 85 percent of
   the best match to estimate the period. The delays tried range from
   30 to 210 samples. A piece is loud when its squared samples are
   at least 1,000,000 on average. Ignore pieces whose best
   correlation is 0.3 or less. Return 0 if the file cannot be opened
   or no pitch is found. */
int PORT_TEST_CALL port_test_pitch(const char *name, int skip)
{
	static short b[PORT_TEST_RATE * 12];
	int found[PORT_TEST_RATE], count = port_test_sound(name, skip, b, PORT_TEST_RATE * 12), pieces = 0, at, i, j;
	enum { shortest = PORT_TEST_RATE / 260, longest = PORT_TEST_RATE / 38 };
	const int piece = PORT_TEST_RATE * 60 / 1000;
	for (at = 0; at + piece + longest <= count && pieces < PORT_TEST_RATE; at += piece)
	{
		double alike[longest + 1], most = 0;
		double own = port_test_energy(b + at, piece);
		if (own < 1.0e6 * piece)
			continue;
		for (j = shortest; j <= longest; j++)
		{
			alike[j] = port_test_correlation(b + at, b + at + j, piece, own, NULL);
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

/* Return how many samples the first 12 seconds of a heard file have, or -1
   if the file cannot be opened. Store in *sounding how many are not 0. */
int PORT_TEST_CALL port_test_sound_size(const char *name, int skip, int *sounding)
{
	static short b[PORT_TEST_RATE * 12];
	int count = port_test_sound(name, skip, b, PORT_TEST_RATE * 12), i;
	*sounding = 0;
	for (i = 0; i < count; i++)
		*sounding += b[i] != 0;
	return count;
}

/* deletes a file of the test's, in the folder it runs in */
void PORT_TEST_CALL port_test_remove(const char *name)
{
	remove(name);
}

/* Check what stack space the headset threads have to report a fault.
   On POSIX, return the number of stream records read from the file
   named by PORT_TEST_SERVER_STACKS. The stand-in sound library writes
   one per stream on its first read or write on the thread that
   voice_sound.c starts. Store the smallest alternate signal stack size
   in bytes for recording and playback separately. Zero means a thread
   has no such stack or no stream of that kind reports a size.
   On Windows, set both sizes to zero. Windows has no signal stacks.
   With the port's startup code, the host layer asks Windows to reserve
   room on each thread's own stack when it starts the thread. It skips
   stacks smaller than 256 KB. Return -1 if the
   runtime reports that startup code is in use and -2 otherwise. */
#ifdef _WIN32
#include "../runtime/host_faults.h"
#endif

/* the game's unsigned long: 4 bytes on every host, where a 64-bit ARM
   host's own has 8 */
#ifdef __aarch64__
typedef unsigned int port_test_size;
#else
typedef unsigned long port_test_size;
#endif

#ifdef _WIN32
int PORT_TEST_CALL port_test_thread_stacks(const char *name, port_test_size *recording, port_test_size *playing)
{
	(void)name;
	*recording = *playing = 0;
	return port_host_fault_stack() == 1 ? -1 : -2;
}
#else
int PORT_TEST_CALL port_test_thread_stacks(const char *name, port_test_size *recording, port_test_size *playing)
{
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
}
#endif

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
