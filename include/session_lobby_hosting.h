/* The lobby leaves the party and match together before hosting a new game. */

#ifndef SESSION_LOBBY_HOSTING_H
#define SESSION_LOBBY_HOSTING_H

/* The sign-in screen and squad browser pass true for system_link to select Xbox Live (mode 2), even when
   offline is set. With both flags clear, the browser hosts a system link game (mode 1). */
bool __fastcall session_lobby_host_new_game(bool offline, bool system_link);

/* A true close flag ends both sessions immediately. Otherwise each follows its normal exit process. */
void __fastcall session_lobby_leave_both(bool close);

#endif
