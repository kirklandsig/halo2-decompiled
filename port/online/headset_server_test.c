/* port: the sound headset on a POSIX desktop whose sound server is not there
   at first, comes, goes away and comes back (headset_server_test.py), over a
   stand-in for the server's client library (headset_server_test_stand_in.c). */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include "online_host.h"
#include "voice_codec.h"
#include "voice_sound.h"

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
	for (block = 0; block < 50; block++)
	{
		port_voice_device_read(microphone, samples, PORT_VOICE_CODEC_SAMPLES);
		for (i = 0; i < PORT_VOICE_CODEC_SAMPLES; i++)
			wrong += samples[i] != hum[heard++ % 7];
	}
	port_voice_device_close(microphone);
	return !wrong;
}

int main(void)
{
	/* what the stand-in counts */
	void *library = dlopen(getenv("PORT_ONLINE_HEADSET_LIBRARY"), RTLD_NOW);
	int (*heard)[2] = library ? dlsym(library, "stand_in_milliseconds") : NULL;
	const short *hum = library ? dlsym(library, "stand_in_hum") : NULL;
	int *open = library ? dlsym(library, "stand_in_open") : NULL;
	int *asked = library ? dlsym(library, "stand_in_asked") : NULL;
	int i, wrong, bad, sent = 0;
	unsigned char frame[PORT_VOICE_HEADSET_SIZE];
	unsigned int before, waited;
	if (!heard)
		return 2;
	/* the headset is switched on, asked for frames for eight seconds, and switched off */
	setenv("PORT_ONLINE_HEADSET_MICROPHONE", "host", 1);
	setenv("PORT_ONLINE_HEADSET_EARPIECE", "host", 1);
	before = port_net_milliseconds();
	port_voice_sound_settings();
	waited = port_net_milliseconds() - before;
	for (i = 0; i < 800; i++)
	{
		usleep(10000);
		sent += port_voice_sound_capture(1, NULL, frame);
	}
	unsetenv("PORT_ONLINE_HEADSET_MICROPHONE");
	unsetenv("PORT_ONLINE_HEADSET_EARPIECE");
	before = port_net_milliseconds();
	port_voice_sound_settings();
	printf("  %d ms played, %d recorded before the sound server went; %d and %d after it came back; asked %d times; "
		"closed in %u ms with %d left open\n", heard[0][0], heard[1][0], heard[0][1], heard[1][1], *asked,
		port_net_milliseconds() - before, *open);
	bad = heard[0][0] < 1000 || heard[1][0] < 1000;
	printf("  %s: the headset plays and records once the sound server is there\n", bad ? "FAIL" : "ok  ");
	wrong = heard[0][1] < 1000 || heard[1][1] < 1000 || *open;
	printf("  %s: and again once it is back\n", wrong ? "FAIL" : "ok  ");
	bad = bad || wrong;
	wrong = waited > 400;
	printf("  %s: a server that takes 600 ms to answer holds the game up for %u ms\n", wrong ? "FAIL" : "ok  ", waited);
	bad = bad || wrong;
	printf("  %s: a room in which nobody speaks is not sent (%d frames)\n", sent ? "FAIL" : "ok  ", sent);
	bad = bad || sent;
	wrong = !hum_in_order(hum);
	printf("  %s: what the microphone hears comes whole and in order, whatever the size of the server's pieces\n",
		wrong ? "FAIL" : "ok  ");
	return bad || wrong;
}
