/* The session identifies the sender of a message by its observer channel, the channel the network
   observer manages to each remote machine. */

#ifndef NETWORK_SESSION_CHANNEL_H
#define NETWORK_SESSION_CHANNEL_H

class c_network_game_session;

/* Return the index of the session member that uses channel_index, or NONE for a missing or unknown channel.
   Searches all initialized slots, even before the roster arrives. */
long __fastcall network_session_find_member_by_channel(c_network_game_session *session, long channel_index);

#endif
