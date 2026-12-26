/* port/runtime/host_player.h: a line the player must see, as plain C calls
   for the port's host code (player.c).

   The port writes its lines to the standard error. A player who started
   the game in a terminal reads them there. A player who starts it from
   a file manager or a menu may have only the log. These calls are for
   the few lines that tell the player what to do:
   the game cannot run, the disk is full.

   C calling convention on both sides and no platform type, so host code
   and a game object can include it alike. */
#ifndef PORT_HOST_PLAYER_H
#define PORT_HOST_PLAYER_H

#include "host_paths.h" /* PORT_HOST_CALL */

#ifdef __cplusplus
extern "C" {
#endif

/* One line for the player: PREFIX (who says it, "port runtime: drives: ")
   and TEXT, whole sentences with no end of line, both UTF-8 or the bytes
   of a file's name.

   It goes to the standard error, with an end of line, however long it is.
   On Windows it is shown in the text window too when the standard error
   goes elsewhere, and in a message window with HALO2_PORT_WINDOW=1
   unless HALO2_PORT_LOG=0 or HALO2_PORT_DATA_CHECK is set. On Linux, where
   nobody reads the standard error (player.c says when that is) and there is
   a desktop, TEXT is also shown in a message window, by the desktop's own
   program for that; the window stays there when the program ends. The call
   does not wait for the player to close it. Any thread may call it, but not
   a signal handler. */
void PORT_HOST_CALL port_host_player_say(const char *prefix, const char *text);

/* The same line with no message window: for what the player may want to
   know but need not act on at once. */
void PORT_HOST_CALL port_host_player_note(const char *prefix, const char *text);

/* 1 where nobody reads the standard error, so that the player has only the
   message windows and the log (Linux; on Windows 0, where a text window
   comes with the program). For code that would else go on with nothing to
   see: it can say why, and end the program. */
int PORT_HOST_CALL port_host_player_unread(void);

/* The game was to have a window (HALO2_PORT_WINDOW=1) and none could be
   opened; WHY says so, a part of a sentence. Where nobody reads the
   standard error, or with HALO2_PORT_WINDOW_NEEDED=1, which the start files
   set, a game nobody can see is of no use: the player is told, and the
   program ends with status 4 (on Windows it can wait ten minutes for
   the message window to close). Otherwise it
   returns and the game goes on without a window, as a test's does; on
   Windows the player is told that too. HALO2_PORT_WINDOW_NEEDED=0: it goes
   on in any case. */
#define PORT_NO_WINDOW_STATUS 4
void PORT_HOST_CALL port_host_player_no_window(const char *why);

#ifdef __cplusplus
}
#endif

#endif
