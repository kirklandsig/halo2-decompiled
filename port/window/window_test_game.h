/* The room and library close tests stand in for the game records read by
   window_room.c. The window sets QUIT to ask the game to leave a level. */
#include <string.h>

enum { GAME_MODE_OFFSET = 8, QUIT_OFFSET = 0x49 };
enum { BEFORE_PLAY, CAMPAIGN, MULTIPLAYER, MENUS };

static unsigned char options[0x200];
unsigned char test_requests[0x54] __asm__("?main_globals@@3Us_main_globals@@A");
#define QUIT test_requests[QUIT_OFFSET]

/* Set the mode the window sees in the current game's options. */
static void play(int mode)
{
	memcpy(options + GAME_MODE_OFFSET, &mode, sizeof(mode));
}
