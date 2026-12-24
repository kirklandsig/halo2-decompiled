#ifndef NETWORK_VOICE_STATE_H
#define NETWORK_VOICE_STATE_H

#include "base_definitions.h"
#include <stddef.h>

struct s_loop_allocator;

/* the voice globals */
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

/* Written by voice initialization at 0x5323f and 0x5327f. */
extern s_voice_globals g_voice_globals;

#endif
