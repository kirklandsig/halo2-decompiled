/* The lobby leaves the party and match together before hosting a new game. */

#ifndef SESSION_LOBBY_HOSTING_H
#define SESSION_LOBBY_HOSTING_H

/* Closes both sessions, tries to host a new party and returns whether hosting succeeded.
   Online takes precedence over offline. With neither flag set the game uses System Link, the local network. */
bool __fastcall session_lobby_host_new_game(bool offline, bool is_online);

/* Leaves each active session, closing it immediately if close is true. */
void __fastcall session_lobby_leave_both(bool close);

#endif
