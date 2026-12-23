/* GAME_VARIANTS.H: the 16 game variants at 0x551ae8 and the lookup of one of them */

#ifndef GAME_VARIANTS_H
#define GAME_VARIANTS_H

#include "unknown_11c920.h"

/* a game variant (0x614 bytes; the 16 of them are at 0x551ae8) */
struct s_surface_description
{
	long type;
	long field_4;
	dword field_8;
	char names[9][0x10];
	char descriptions[9][0x80];
	char field_51c[128];
	byte unknown59c[0x5a4 - 0x59c];
	long points[16];
	long field_5e4;
	bool flag_5e8;
	byte unknown5e9[3];
	long width;       // 0x5ec
	long height;      // 0x5f0
	long depth;       // 0x5f4
	long field_5f8;   // 0x5f8
	long field_5fc;
	long field_600;
	bool flag_604;    // 0x604
	byte unknown605[3];
	long field_608;   // 0x608
	long field_60c;   // 0x60c
	byte unknown610[4];
};

/* the game variant globals at 0x47d8f4 */
struct s_game_variant_globals
{
	dword unknown0;
	dword flags;
	word count;
	word state;
	/* the rest of the pending message request (include/pending_messages.h,
	   0x2c-byte prefix) that the online file calls read and write */
	long unknown0c;
	long unknown10;
	long values[3];
	long pending_index;
	void *data;
	long size;
	long capacity;
};

extern s_game_variant_globals g_47d8f4;
extern s_surface_description g_551ae8[16];

s_surface_description *function_192e60(long index);
bool function_1934f0(s_surface_description *variant);

static inline bool game_variants_available(void)
{
	return g_47d8f4.count && (g_47d8f4.flags & 2);
}

static inline bool game_variant_valid(long index)
{
	bool result = false;

	if (index >= 0 && index < 16 && game_variants_available())
	{
		result = function_1934f0(&g_551ae8[index]);
	}
	return result;
}

/* the text of 0x192e60: 0x65530, 0x74aa0 (three times), 0x75790 and 0x7e210 (inside the text of 0x63220) expand this
   lookup, while all other code calls function_192e60 (src/unknown_192e60.cpp) */
static inline s_surface_description *matchmaking_hopper_at(long index)
{
	s_surface_description *result = NULL;

	if (game_variant_valid(index))
	{
		result = &g_551ae8[index];
	}
	return result;
}

#endif
