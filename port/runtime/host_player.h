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

   It goes to standard error with an end of line if the line fits in memory.
   Windows also tries to show it in the text window when standard error
   goes elsewhere, and in a message window with HALO2_PORT_WINDOW=1
   unless HALO2_PORT_LOG=0 or HALO2_PORT_DATA_CHECK is nonempty. On Linux, when
   the program keeps standard error in its own log or in memory
   (port_host_player_unread) and there is a desktop, the program also
   tries to show TEXT in a message window or a desktop notification.
   The window can stay open after the program ends. The call does
   not wait for the player to close it. Any thread may call it, but not
   a signal handler. */
void PORT_HOST_CALL port_host_player_say(const char *prefix, const char *text);

/* The same line with no message window: for what the player may want to
   know but need not act on at once. */
void PORT_HOST_CALL port_host_player_note(const char *prefix, const char *text);

/* On Linux, return 1 if the program keeps standard error in its own
   log or in memory. The player then relies on the log and message
   windows. Return 0 otherwise, including when the program cannot
   redirect unread output to memory.
   On Windows, return 0 because the program has a text window.
   A caller that would otherwise leave the player with nothing to
   see can explain why and end the program. */
int PORT_HOST_CALL port_host_player_unread(void);

/* Decide whether to end the program when the requested game window
   cannot open (HALO2_PORT_WINDOW=1). WHY gives the reason as part of
   a sentence.
   HALO2_PORT_WINDOW_NEEDED=0 always lets the game continue.
   On Linux and Windows any other nonempty value requires a window.
   Without a setting, Windows continues. Linux ends the program if it
   keeps standard error in its own log or in memory.
   On the Mac the program ends only when the setting is exactly "1".
   The start files set it to 1.
   Before ending with status 4, tell the player why. On Windows the
   program can wait up to ten minutes for the message window to close.
   Otherwise return and let the game run without a window, as tests do.
   On Windows tell the player about that choice too. */
#define PORT_NO_WINDOW_STATUS 4
void PORT_HOST_CALL port_host_player_no_window(const char *why);

#ifdef __cplusplus
}
#endif

#endif
