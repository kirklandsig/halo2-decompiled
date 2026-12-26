/* port: the sound headset on a POSIX desktop whose sound server is not there
   at first, comes, goes away and comes back (headset_server_test.py), over a
   stand-in for the server's client library (headset_server_test_stand_in.c). */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include "online_host.h"
#include "voice_sound.h"

int main(void)
{
	/* what the stand-in counts */
	void *library = dlopen(getenv("PORT_ONLINE_HEADSET_LIBRARY"), RTLD_NOW);
	int (*blocks)[2] = library ? dlsym(library, "stand_in_blocks") : NULL;
	int *open = library ? dlsym(library, "stand_in_open") : NULL;
	int *asked = library ? dlsym(library, "stand_in_asked") : NULL;
	int i, wrong, bad, sent = 0;
	unsigned char frame[PORT_VOICE_HEADSET_SIZE];
	unsigned int before, waited;
	if (!blocks)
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
	printf("  20 ms blocks played %d, recorded %d before the sound server went; %d and %d after it came back; asked %d times; "
		"closed in %u ms with %d left open\n", blocks[0][0], blocks[1][0], blocks[0][1], blocks[1][1], *asked,
		port_net_milliseconds() - before, *open);
	bad = blocks[0][0] < 50 || blocks[1][0] < 50;
	printf("  %s: the headset plays and records once the sound server is there\n", bad ? "FAIL" : "ok  ");
	wrong = blocks[0][1] < 50 || blocks[1][1] < 50 || *open;
	printf("  %s: and again once it is back\n", wrong ? "FAIL" : "ok  ");
	bad = bad || wrong;
	wrong = waited > 400;
	printf("  %s: a server that takes 600 ms to answer holds the game up for %u ms\n", wrong ? "FAIL" : "ok  ", waited);
	bad = bad || wrong;
	printf("  %s: a room in which nobody speaks is not sent (%d frames)\n", sent ? "FAIL" : "ok  ", sent);
	bad = bad || sent;
	return bad;
}
