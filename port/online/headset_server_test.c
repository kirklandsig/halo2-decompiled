/* port: the sound headset on a POSIX desktop whose sound server is not there
   at first, comes, goes away, comes back and stands still for a while
   (headset_server_test.py), over a stand-in for the server's client library
   (headset_server_test_stand_in.c). Start at main. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include "online_host.h"
#include "voice_codec.h"
#include "voice_sound.h"
#include "headset_server_test_states.h"

enum { HUM_SAMPLES = 7 };    /* as many as stand_in_hum has (headset_server_test_stand_in.c) */

/* the stand-in's own numbers, which the headset does not see */
static struct
{
	int (*milliseconds)[PERIODS];
	const short *hum;
	int *open, *asked, *goes_on, *answers, *server, *waited_without_end;
} stand_in;

static int stand_in_find(void)
{
	void *library = dlopen(getenv("PORT_ONLINE_HEADSET_LIBRARY"), RTLD_NOW);
	if (!library)
		return 0;
	stand_in.milliseconds = dlsym(library, "stand_in_milliseconds");
	stand_in.hum = dlsym(library, "stand_in_hum");
	stand_in.open = dlsym(library, "stand_in_open");
	stand_in.asked = dlsym(library, "stand_in_asked");
	stand_in.goes_on = dlsym(library, "stand_in_game_goes_on");
	stand_in.answers = dlsym(library, "stand_in_answers");
	stand_in.server = dlsym(library, "stand_in_server");
	stand_in.waited_without_end = dlsym(library, "stand_in_waited_without_end");
	return 1;
}

static int seen(const int *number)
{
	return __atomic_load_n(number, __ATOMIC_ACQUIRE);
}

/* 1 when the stand-in counts a second each of playback and recording in this period, including recording gaps */
static int sounded(int period)
{
	return seen(&stand_in.milliseconds[PLAYBACK][period]) >= 1000 && seen(&stand_in.milliseconds[RECORDING][period]) >= 1000;
}

/* prints a check's line and returns 1 when it failed */
static int told(int good, const char *what)
{
	printf("  %s: %s\n", good ? "ok  " : "FAIL", what);
	return !good;
}

/* 1 when a second of the microphone's hum comes in the order in which the stand-in
   hummed it: its pieces are longer than the headset's blocks */
static int hum_in_order(const short *hum)
{
	struct port_voice_device *microphone = port_voice_device_open(1, "Voice microphone");
	short samples[PORT_VOICE_CODEC_SAMPLES];
	int block, i, wrong = 0;
	unsigned long heard = 0;
	if (!microphone)
		return 0;
	for (block = 0; block < 1000 / PORT_VOICE_FRAME_MILLISECONDS; block++)
	{
		port_voice_device_read(microphone, samples, PORT_VOICE_CODEC_SAMPLES);
		for (i = 0; i < PORT_VOICE_CODEC_SAMPLES; i++)
			wrong += samples[i] != hum[heard++ % HUM_SAMPLES];
	}
	port_voice_device_close(microphone);
	return !wrong;
}

/* Asks the headset for frames until it has played and recorded for a second after the server's standstill, or for two
   minutes when it never does. Stops sooner when the stand-in notes a wait without an end. Returns how many frames the
   headset wanted to send. */
static int use_the_headset(void)
{
	const unsigned int before = port_net_milliseconds();
	unsigned char frame[PORT_VOICE_HEADSET_SIZE];
	int sent = 0;
	while (!sounded(AFTER_STANDSTILL) && !seen(stand_in.waited_without_end) && port_net_milliseconds() - before < 120000)
	{
		usleep(10000);
		sent += port_voice_sound_capture(1, NULL, frame);
	}
	return sent;
}

/* Switches the headset off while the server stands still, and lets the server go on after it. Returns 1 when the
   headset closed every stream while the server still stood still, so the stand-in did not have to end a wait. */
static int switch_off_in_a_standstill(void)
{
	const unsigned int before = port_net_milliseconds();
	int good;
	__atomic_store_n(stand_in.server, STANDS_STILL, __ATOMIC_RELEASE);
	unsetenv("PORT_ONLINE_HEADSET_MICROPHONE");
	unsetenv("PORT_ONLINE_HEADSET_EARPIECE");
	port_voice_sound_settings();
	good = seen(stand_in.server) == STANDS_STILL && !*stand_in.open;
	__atomic_store_n(stand_in.server, GOES_ON, __ATOMIC_RELEASE);
	printf("  asked for the server %d times; closed in %u ms with %d left open\n", *stand_in.asked,
		port_net_milliseconds() - before, *stand_in.open);
	return good;
}

int main(void)
{
	int bad, sent, held_up, waited_without_end;
	char room[80];
	if (!stand_in_find())
		return 2;
	setenv("PORT_ONLINE_HEADSET_MICROPHONE", "host", 1);
	setenv("PORT_ONLINE_HEADSET_EARPIECE", "host", 1);
	port_voice_sound_settings();
	held_up = seen(stand_in.answers);
	__atomic_store_n(stand_in.goes_on, 1, __ATOMIC_RELEASE);
	sent = use_the_headset();
	waited_without_end = seen(stand_in.waited_without_end);
	printf("  %d ms played, %d recorded before the sound server went; %d and %d after it came back; %d and %d after it stood still\n",
		stand_in.milliseconds[PLAYBACK][BEFORE_OUTAGE], stand_in.milliseconds[RECORDING][BEFORE_OUTAGE],
		stand_in.milliseconds[PLAYBACK][AFTER_OUTAGE], stand_in.milliseconds[RECORDING][AFTER_OUTAGE],
		stand_in.milliseconds[PLAYBACK][AFTER_STANDSTILL], stand_in.milliseconds[RECORDING][AFTER_STANDSTILL]);
	bad = told(sounded(BEFORE_OUTAGE), "the headset plays and records once the sound server is there");
	bad |= told(sounded(AFTER_OUTAGE), "and again once it is back");
	bad |= told(!waited_without_end && sounded(AFTER_STANDSTILL),
		"a server that stands still is given up, and the headset plays and records once it goes on");
	bad |= told(switch_off_in_a_standstill(), "switched off while the server stands still, the headset closes all the same");
	bad |= told(!held_up, "a server that is slow to answer does not hold the game up");
	snprintf(room, sizeof(room), "a room in which nobody speaks is not sent (%d frames)", sent);
	bad |= told(!sent, room);
	bad |= told(hum_in_order(stand_in.hum),
		"what the microphone hears comes whole and in order, whatever the size of the server's pieces");
	return bad;
}
