#ifndef NETWORK_VOICE_STATE_H
#define NETWORK_VOICE_STATE_H

#include "base_definitions.h"
#include <stddef.h>

struct s_loop_allocator;

/* the voice globals */
struct s_voice_globals
{
	long unknown00;
	long unknown04;
	long unknown08;
	long unknown0c;
	long mode;
	long session_kind;
	long type;
	long pool_mode;
	long unknown20;
	long unknown24[0x30];
	s_loop_allocator *pool;
	s_loop_allocator *pool2;
	bool use_pool2;
	byte unknownED;
	word unknownEE;
	word unknownF0[16];
	word unknown110[16];
	long port_states[4];
	bool initialized;
	byte unknown141[3];
};

typedef char assert_voice_mode_offset[(offsetof(s_voice_globals, mode) == 0x10) ? 1 : -1];
typedef char assert_voice_initialized_offset[(offsetof(s_voice_globals, initialized) == 0x140) ? 1 : -1];
typedef char assert_voice_globals_size[(sizeof(s_voice_globals) == 0x144) ? 1 : -1];

extern s_voice_globals g_4c9878;
/* Written by voice initialization at 0x5323f and 0x5327f. */
#define g_4c9888 (g_4c9878.mode)
#define g_4c99b8 (g_4c9878.initialized)

#endif
