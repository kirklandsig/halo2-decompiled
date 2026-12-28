/* port/longrun/host/stand_in_pads_windows.c: gamepads of the Windows program with nobody there.

   The runtime's Windows code (port/runtime/gamepad_windows.c) asks a library for the state of up to four gamepads.
   HALO2_PORT_GAMEPAD_LIBRARY names this one in the system's place. It answers from the file that STAND_IN_PADS names,
   which pads.py writes while the game runs: for each of the four a word that is 1 while it is plugged in, and its state
   in the library's own form. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NOT_THERE 1167 /* the system's own number for a gamepad that is not connected */
#define PADS 4

/* WindowsPads.PLACE in pads.py always writes the 16-byte Windows form of
   port_winpad_state. Its unsigned long packet is wider in the Linux host test. */
#define WINPAD_STATE_BYTES 16

struct place
{
	unsigned int there;
	unsigned char state[WINPAD_STATE_BYTES];
};

/* Copy the state of gamepad 0 to 3 into state and return 0 on success.
   Return NOT_THERE without changing state if the number is out of range,
   the gamepad is unplugged or its record cannot be read. */
unsigned long __stdcall stand_in_state(unsigned long number, void *state)
{
	const char *name = getenv("STAND_IN_PADS");
	FILE *file = name && number < PADS ? fopen(name, "rb") : NULL;
	struct place place = {0, {0}};
	if (!file)
		return NOT_THERE;
	if (fseek(file, (long)(number * sizeof(place)), SEEK_SET) || fread(&place, sizeof(place), 1, file) != 1)
		place.there = 0;
	fclose(file);
	if (!place.there)
		return NOT_THERE;
	memcpy(state, place.state, sizeof(place.state));
	return 0;
}

/* Return 0 to report success. The simulated gamepads have no motors,
   so the call ignores the gamepad number and both motor speeds. */
unsigned long __stdcall stand_in_motors(unsigned long number, void *speeds)
{
	(void)number;
	(void)speeds;
	return 0;
}
