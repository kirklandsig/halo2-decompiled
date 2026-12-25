/* The session identifies the sender of a message by its observer channel. */

#ifndef NETWORK_SESSION_CHANNEL_H
#define NETWORK_SESSION_CHANNEL_H

class c_network_game_session;

long __fastcall network_session_find_member_by_channel(c_network_game_session *session, long channel_index);

#endif
