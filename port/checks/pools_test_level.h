/* port/checks/pools_test_level.h: where the parts of a made-up level lie, for the cases "level" of pools_test.cpp and for
   the stand-ins in pools_test_state.cpp that fill them. The table comes first, then the room of the one structure that is
   loaded, then the tags. Each part is filled to the end of its last 512 bytes, since the game reads a file in whole sectors.
   So the room begins there and not where the table ends. */

#ifndef PORT_CHECKS_POOLS_TEST_LEVEL_H
#define PORT_CHECKS_POOLS_TEST_LEVEL_H

enum
{
	LEVEL_SECTOR = 0x200,
	LEVEL_TABLE_SIZE = 0x300,
	LEVEL_ROOM = 0x400,
	LEVEL_ROOM_SIZE = 0x1800,
	LEVEL_TAGS = LEVEL_ROOM + LEVEL_ROOM_SIZE,
	LEVEL_TAGS_SIZE = 0x900,
	LEVEL_SIZE = LEVEL_TAGS + LEVEL_TAGS_SIZE,
	LEVEL_PAGES_SIZE = 0x3000	/* the console's pages that the level lies in */
};

/* the byte that fills each part: a case reads it to see that it has the right part */
enum { TABLE_BYTE = 1, TAGS_BYTE = 2, STRUCTURE_BYTE = 3 };

#endif
