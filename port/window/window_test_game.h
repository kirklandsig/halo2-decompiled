/* Stand-ins for the game records that window_room.c uses, shared by
   window_test_room.c and window_test_library_close.h. The file that includes
   this one must point the game's g_current_game at options.
   The window sets QUIT to ask the game to leave a level. */
#include <string.h>

enum { GAME_MODE_OFFSET = 8, QUIT_OFFSET = 0x49 };
/* the game's own numbers for its mode, 0 to 3, as window_room.c reads them */
enum { BEFORE_PLAY, CAMPAIGN, MULTIPLAYER, MENUS };

/* The current game's record extends past the cooperative campaign flag
   at offset 0x134, the last field a test sets. */
static unsigned char options[0x200];

/* The 0x54 bytes of test_requests match the size of port_room_requests
   in window_room.c. Both stand for the game's main_globals record.
   The game's s_main_globals is two bytes smaller (main_globals.h).
   The window uses only the quit_game byte at QUIT_OFFSET. */
unsigned char test_requests[0x54] __asm__("?main_globals@@3Us_main_globals@@A");
#define QUIT test_requests[QUIT_OFFSET]

/* Set the mode the window sees in the current game's options. */
static void set_game_mode(int mode)
{
	memcpy(options + GAME_MODE_OFFSET, &mode, sizeof(mode));
}
