// The game compares two sound markers byte for byte. Check that the same location produces identical markers
// even when the buffers start with different contents.

#include "../../../src/sound_play_requests.cpp"
#include "check.h"

static void port_test(void)
{
	static byte const fill_bytes[] = { 0, 0xff, 0x3f, 0xcd };
	static point3f const position = { 1.0f, 2.0f, 3.0f };
	static vector3f const direction = { 0.0f, 0.0f, 1.0f };
	s_sound_source_description markers[4];

	for (int i = 0; i < 4; i++)
	{
		memset(&markers[i], fill_bytes[i], sizeof(markers[i]));
		markers[i].flags = 0; /* The caller clears the flags before initializing the marker. */
		sound_marker_initialize(3, &position, &direction, NONE, NONE, &markers[i]);
	}
	port_check(sizeof(markers[0]) == 0x28, "a marker is as long as the game's comparison of two");
	for (int i = 1; i < 4; i++)
	{
		int differ = 0;

		for (int j = 0; j < (int)sizeof(markers[0]); j++)
			differ += ((byte *)&markers[i])[j] != ((byte *)&markers[0])[j];
		printf("over %02x: %d of the marker's 40 bytes differ\n", fill_bytes[i], differ);
		port_check(!memcmp(&markers[i], &markers[0], sizeof(markers[0])),
			"the same place gives the same marker");
	}
}
