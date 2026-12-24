/* The state of the voice chat (g_voice_globals): who relays voice, how many members it may reach, the voice
   mode, and what is known about each player and controller port. */

#ifndef NETWORK_VOICE_STATE_H
#define NETWORK_VOICE_STATE_H

#include "base_definitions.h"
#include <stddef.h>

struct s_loop_allocator;

/* The state of the voice chat.
   `mode`: 0 off, 1 in a running game, 2 outside a game, 3 outside a game with teams kept apart.
   `session_kind`: 0 none, 1 the party, 2 the match.
   `routing_restriction`: 1 and 2 send everything through the relay member if there is one; without it, 2 sends
   voice to one member at most.
   `pool_mode`: 0 no voice, 1 voice mail only, 2 full voice chat.
   `unknownEE`: a bit for each player whose voice can be used, local or remote.
   `unknownF0`: for each player, a bit for each player muted by that player.
   `player_port_flags`: for each player, 1 can talk, 2 has voice turned off, 4 may not use voice.
   `port_states`: the voice output setting of each controller: 0 headset if one can be used, otherwise the
   speakers, 1 always the speakers, 2 always the headset, 3 off. */
struct s_voice_globals
{
	long relay_member_index;
	long routing_restriction;
	long active_recipient_limit;
	long passive_recipient_limit;
	long mode;
	long session_kind;
	long type;
	long pool_mode;
	long previous_player_mask;
	long previous_player_ids[0x30];
	s_loop_allocator *pool;
	s_loop_allocator *pool2;
	bool use_pool2;
	byte unknownED;
	word unknownEE;
	word unknownF0[16];
	word player_port_flags[16];
	long port_states[4];
	bool initialized;
	byte unknown141[3];
};

typedef char assert_voice_mode_offset[(offsetof(s_voice_globals, mode) == 0x10) ? 1 : -1];
typedef char assert_voice_initialized_offset[(offsetof(s_voice_globals, initialized) == 0x140) ? 1 : -1];
typedef char assert_voice_globals_size[(sizeof(s_voice_globals) == 0x144) ? 1 : -1];

/* cleared and set up by voice_reset_globals */
extern s_voice_globals g_voice_globals;

#endif
