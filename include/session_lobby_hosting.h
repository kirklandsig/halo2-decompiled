/* The lobby leaves the party and match together before hosting a new game. */

#ifndef SESSION_LOBBY_HOSTING_H
#define SESSION_LOBBY_HOSTING_H

/* Hosts an online game if is_online is set, whatever offline says, an offline one if only offline is set, and
   otherwise one on the system link. */
bool __fastcall session_lobby_host_new_game(bool offline, bool is_online);

/* A true close flag ends both sessions immediately. Otherwise each follows its normal exit process. */
void __fastcall session_lobby_leave_both(bool close);

#endif
