// Checks that the same location produces identical sound markers even when the buffers start with different contents.
// The game compares markers byte for byte.

#include "../../../src/sound/sound_play_requests.cpp"
#include "check.h"

static void port_test(void)
{
	short const node_index = 3;
	static byte const fill_bytes[] = { 0, 0xff, 0x3f, 0xcd };
	static point3f const position = { 1.0f, 2.0f, 3.0f };
	static vector3f const direction = { 0.0f, 0.0f, 1.0f };
	s_sound_source_description markers[NUMBEROF(fill_bytes)];

	for (int i = 0; i < NUMBEROF(markers); i++)
	{
		memset(&markers[i], fill_bytes[i], sizeof(markers[i]));
		markers[i].flags = 0; /* The caller clears the flags before initializing the marker. */
		sound_marker_initialize(node_index, &position, &direction, NONE, NONE, &markers[i]);
	}
	port_check(sizeof(markers[0]) == 0x28, "a marker is as long as the game's comparison of two");
	for (int i = 1; i < NUMBEROF(markers); i++)
	{
		int differ = 0;

		for (int j = 0; j < (int)sizeof(markers[0]); j++)
			differ += ((byte *)&markers[i])[j] != ((byte *)&markers[0])[j];
		printf("over %02x: %d of the marker's %d bytes differ\n", fill_bytes[i], differ, (int)sizeof(markers[0]));
		port_check(differ == 0, "the same place gives the same marker");
	}
}
