// @flags /O2 /arch:SSE /Gr
#include "projection_storage.h"
#include "view_context_storage.h"
struct short_rectangle2d;
void function_1fa50(short_rectangle2d const *bounds, word const *text, void const *clip, void const *position, long line_gap, real scale, long color, void const *shadow);
/* UNKNOWN_157450.CPP: the game engine globals: the lifecycle callbacks of
   entry 22 and the team bookkeeping */

#include "unknown_11c920.h"
#include "unknown_1e1f20.h"
#include "camera_storage.h"
#include "unknown_123b30.h"
#include "globals.h"
#include "unknown_440dd8.h"
#include "engine_peer.h"
#include "unknown_157450.h"
#include "input_record.h"
#include "game_engine_events.h"
#include "unknown_163110.h"
#include "slot_handler.h"
static __forceinline long real_to_long(real value);
#include <string.h>
#include "unknown_13fd90.h"
#include <math.h>

extern s_record_pool *g_509434;
struct s_location;
void function_ce520(long unit_index, long weapon_index, bool flag);
void function_b75a0(long object_index, point3f const *point, vector3f const *forward,
	vector3f const *up, s_location const *location, bool flag);
void function_b73b0(long object_index);
long __stdcall function_3ddd0(long object_index);

struct s_engine_item_flags
{
	byte unknown00[0x16c];
	word : 7;
	word held : 1;
	word : 8;
};

// @retail 0x15e360
void function_15e360(point3f const *point, long object_index)
{
	if (g_55e4d0[g_4e9ae8->engine_index])
	{
		byte *object = *(byte **)(g_4e0300->data + (object_index & 0xffff) * 12 + 8);
		if (TEST_FIELD_BIT(((s_engine_item_flags *)object)->held))
			function_ce520(*(long *)(object + 0x154), object_index, true);
		function_b75a0(object_index, point, g_4687a8, g_4687b0, NULL, false);
		function_b73b0(object_index);
		long cache_index = function_3ddd0(object_index);
		if (cache_index != NONE)
			g_509434->data[(cache_index & 0xffff) * 0x100 + 2] = 0;
		*(long *)(object + 0x150) = NONE;
		*(long *)(object + 0x14c) = NONE;
	}
}

/* the players (g_4e8c24, 0x21c bytes each) */
/* a player's recent marks: an identifier, its code and when it was made */
struct s_engine_player_mark
{
	short identifier;
	byte code;
	byte unknown03;
	long time;
};

struct s_engine_player
{
	short salt;
	word flags;
	byte unknown04[0x28 - 4];
	short local_index;
	byte unknown2a[2];
	long unit_index;
	byte unknown30[0x88 - 0x30];
	char appearance;
	byte unknown89[0xc0 - 0x89];
	char team;
	char value_c1;
	byte unknownc2[0x164 - 0xc2];
	long value164;
	byte unknown168[0x170 - 0x168];
	long value170;
	byte unknown174[0x180 - 0x174];
	short value180;
	byte unknown182[0x194 - 0x182];
	long value194;
	byte unknown198[0x1a7 - 0x198];
	bool flag1a7;
	char value1a8;
	byte unknown1a9[0x1ac - 0x1a9];
	short value1ac;
	byte unknown1ae[0x1d8 - 0x1ae];
	s_engine_player_mark marks[8];
	byte unknown218[0x21c - 0x218];
};

/* the iterator over the players of 0x19f240 */
struct s_engine_player_iterator
{
	s_engine_player *player;
	s_record_pool *data;
	long index;
	long absolute_index;
};

/* the tag the engine needs before it can run (g_4e034c->index) */
struct s_engine_tag
{
	byte unknown00[8];
	void *data;
};

/* the scenario's netgame entries (g_4e0350, the count at +0x120) */
struct s_scenario_netgame_view
{
	byte unknown00[0x120];
	long count;
};

/* the game options' view of the players (16 of 0xe4 bytes at +0x2dc) */
struct s_options_player
{
	bool valid;
	byte unknown01[0x98 - 1];
	char team;
	byte unknown99[0xe4 - 0x99];
};

struct s_engine_options
{
	byte unknown00[0xc];
	char mode;
	byte unknown0d[0x184 - 0xd];
	dword flags_bit0 : 1;
	dword flags_bit1 : 1;
	dword flags_bit2 : 1;
	dword flags_bit3 : 1;
	dword flags_bit4 : 1;
	dword flags_bit5 : 1;
	dword flags_bit6 : 1;
	dword flags_bit7 : 1;
	dword flags_bit8 : 1;
	dword flags_bit9 : 1;
	dword flags_bit10 : 1;
	dword : 21;
	byte unknown188[0x190 - 0x188];
	long value190;
	byte unknown194[0x1b8 - 0x194];
	long value1b8;
	long value1bc;
	byte unknown1c0[4];
	long value1c4;
	byte unknown1c8[0x1f0 - 0x1c8];
	long maximum_teams;
	byte unknown1f4[0x2dc - 0x1f4];
	s_options_player players[16];
};

dword g_502250[0x29];
s_local_engine_state g_4e9af0;

bool player_iterator_next(long *iterator);
void function_b58c0(long index, dword mask);
void function_1523c0();
void function_23aea0(void);
void teleporters_initialize(void);
void function_23f0a0(void);
void function_157790(void);
void function_157670(void);
void function_158140(void);

static inline s_engine_options *engine_options()
{
	return (s_engine_options *)g_4e6948;
}

static inline long local_player_next(long index)
{
	long result = NONE;
	long start = index == NONE ? 0 : index + 1;

	for (long i = start; i < 4; i++)
	{
		if (g_4e8c20->entries[i] != NONE)
		{
			result = i;
			break;
		}
	}
	return result;
}

// @retail 0x157450
void function_157450(void)
{
	s_mp_globals *data = (s_mp_globals *)function_123d40("unknown", "unknown", sizeof(s_mp_globals));

	memset(data, 0, sizeof(*data));
	memset(g_502250 + 2, 0, 0x27 * sizeof(dword));
	g_4e9ae8 = data;
	data->engine_index = NONE;
}

// @retail 0x15ace0
void function_15ace0(s_netgame_entry_state *entries)
{
	if (g_4e6948->mode != 4)
	{
		s_scenario_netgame_view *scenario = (s_scenario_netgame_view *)g_4e0350;

		memset(entries, 0, sizeof(s_netgame_entry_state) * 100);
		for (short i = 0; i < scenario->count; i++)
		{
			entries[i].index = NONE;
		}
	}
}

// @retail 0x157970
void function_157970(void)
{
	if (function_x340af0())
	{
		word teams = 0;

		for (long team = 0; team < 8; team++)
		{
			c_engine_peer *engine = game_engine_get();

			if (!engine || engine->p4(team))
			{
				if (!(teams & (1 << team)))
				{
					teams |= 1 << team;
				}
			}
		}
		function_xaee93d()->present_teams = teams;
	}
}

// @retail 0x1579f0
void function_1579f0(void)
{
	if (g_4e6948->mode != 4 && function_x340af0())
	{
		if (function_xaee93d()->field_c_2 == 0)
		{
			function_157790();
		}
		function_157670();
		function_158140();
	}
}

// @retail 0x1574c0
void function_1574c0(void)
{
	s_game_engine_globals *globals = function_xaee93d();
	s_statborg *statborg;
	long index;

	memset(globals, 0, sizeof(*globals));
	memset(&g_4e9af0, 0, sizeof(g_4e9af0));
	globals->engine_index = g_4e6948->mode_180;
	globals->index24 = NONE;
	globals->index28 = NONE;
	memset(globals->slots, NONE, sizeof(globals->slots));
	memset(globals->team_designators, NONE, sizeof(globals->team_designators));
	statborg = game_engine_statborg_inline();
	if (statborg)
	{
		memset(statborg, 0, sizeof(*statborg));
	}
	if (game_engine_get())
	{
		long tag_index = g_4e034c->index;

		if (tag_index == NONE || !((s_engine_tag *)g_4e3b44[tag_index & 0xffff].bytes)->data)
		{
			globals->engine_index = 0;
		}
	}
	if (game_engine_get())
	{
		function_23aea0();
		teleporters_initialize();
		function_23f0a0();
		function_15ace0(globals->netgame_entries);
		if (!game_engine_get()->p1())
		{
			function_xaee93d()->engine_index = NONE;
		}
		function_157970();
		function_1579f0();
	}
	statborg = game_engine_statborg_inline();
	if (statborg)
	{
		statborg->valid = true;
	}
	for (index = local_player_next(NONE); index != NONE; index = local_player_next(index))
	{
		if (index != NONE && g_4e8c20->entries[index] != NONE)
		{
			g_4e9af0.players[index].index = NONE;
		}
	}
}

// @retail 0x157670
void function_157670(void)
{
	long team = game_engine_get()->p26();
	s_game_engine_globals *globals;

	team = team == NONE ? 0 : team;
	globals = function_xaee93d();
	globals->assigned_teams = 0;
	globals->team_flags = 0;
	memset(globals->team_designators, NONE, sizeof(globals->team_designators));
	for (long count = 0; count < 8; count++, team++)
	{
		if (team == 8)
		{
			team = 0;
		}
		if (globals->field_c_2 & (1 << team))
		{
			long i;

			for (i = 0; i < 9; i++)
			{
				if ((globals->present_teams & (1 << i)) && !(globals->assigned_teams & (1 << i)))
				{
					break;
				}
			}
			if (i != 9)
			{
				globals->assigned_teams |= 1 << i;
				globals->team_flags |= 1 << team;
				globals->team_designators[i] = (short)team;
			}
		}
	}
	function_1523c0();
	if (game_engine_get() && function_xaee93d()->index24 != NONE)
	{
		function_b58c0(function_xaee93d()->index24, 1);
	}
}

// @retail 0x157790
void function_157790(void)
{
	s_engine_options *options = engine_options();
	s_game_engine_globals *globals;
	word teams = 0;
	long count = 0;
	long maximum;
	long present;
	long i;

	for (i = 0; i < 16; i++)
	{
		if (options->players[i].valid)
		{
			short team = options->players[i].team;

			if (team != -1 && !(teams & (1 << team)))
			{
				teams |= 1 << team;
				count++;
			}
		}
	}
	maximum = engine_options()->maximum_teams;
	if (!maximum)
	{
		maximum = 8;
	}
	globals = function_xaee93d();
	present = 0;
	for (i = 0; i < 8; i++)
	{
		if (globals->present_teams & (1 << i))
		{
			present++;
		}
	}
	if (maximum > present)
	{
		maximum = present;
	}
	if (count > 0 && count < maximum)
	{
		for (i = 0; i < 8; i++)
		{
			if (!(teams & (1 << i)))
			{
				teams |= 1 << i;
				count++;
				if (count == maximum)
				{
					break;
				}
			}
		}
	}
	globals->field_c_2 = teams;
	if (game_engine_get() && globals->index24 != NONE)
	{
		function_b58c0(globals->index24, 1);
	}
}

// @retail 0x157a40
word function_157a40(void)
{
	word result = 0;

	if (function_x340af0())
	{
		result = function_xaee93d()->team_flags;
	}
	return result;
}

// @retail 0x157a80
void function_157a80(void)
{
	s_engine_player_iterator iterator;

	iterator.data = g_4e8c24;
	iterator.absolute_index = NONE;
	iterator.index = NONE;
	while (player_iterator_next((long *)&iterator))
	{
		iterator.player->flag1a7 = false;
		iterator.player->value1a8 = NONE;
	}
}

// @retail 0x157bb0
void function_157bb0(void)
{
	c_engine_peer *object = g_55e4d0[g_4e9ae8->engine_index];

	if (object)
	{
		object->p2();
		g_4e9ae8->engine_index = NONE;
	}
}

void function_196780(void);

/* unknown_1967d0.cpp's 0x1968b0 (sets an input counter, clamped to its
   range), which retail inlines here; its own file is built /Ob1 */
static inline void input_counter_set_inlined(long c, long a, long b, long value)
{
	if (g_510ca0 && !g_510ca1)
	{
		long minimum = g_46ddc0[b].minimum;
		long maximum = g_46ddc0[b].maximum;
		if (a != NONE)
		{
			s_input_counter *counter = &g_511bf4.all[a * 0x1b5 + b];
			counter->value = value < minimum ? minimum : (value > maximum ? maximum : value);
		}
		if (c != NONE)
		{
			s_input_counter *counter = &g_511bf4.counters[0][c * 0x2d + b];
			counter->value = value < minimum ? minimum : (value > maximum ? maximum : value);
		}
	}
}

/* recomputes the teams that have players */
// score 23 (was 23): the word mask's one reload ahead of the first jne, and present's update in EBX remain.
// M3 lane 6 r223 (h2m fast; control 23): retail's change block ORs the reloaded word register with present read from
// memory (`or ecx, [esp+0x10]`) and compares present loaded into ESI, the pattern of a plain spilled local, while the
// playing update is a memory OR (`or [esp+0x14], edx`). Forms: the mask stored as one expression with present first
// (`present_teams | old_team_mask`) 77 (alignment `jmp` before the team loop); the team local as `char` 29 (byte compare);
// a plain present with the one-expression store and the engine read as `g_55e4d0[globals->engine_index]` 122 (375 B);
// a plain present, the one-expression store and the mask read and stored through `globals->team_mask` 139 (368 B), with
// the engine read through globals as well 143 (363 B). Diagnostic, restored at once: the volatile moved from present to
// playing 62 (frame 0xc, globals re-read after the loop; a volatile update is load/or/store, not retail's memory OR).
// MiniMax H (11-20): no new form, no lower score (23): the old team mask still reloads narrowly for the compare and
// once more for the change block where retail reloads its word spill once into ECX ahead of the first jne and shares
// that register with the OR for the store; a dword mask with a dword OR and a word store (33), the same with the
// compare narrowed on the mask side (82-83), the word mask with the OR uncast on the present teams (24) and with the
// present teams first (24), the word mask with the store written as one expression (77) and a dword mask stored
// inline (82) all score worse, so the body stays as it is.
// MiniMax G (11-19): 23 (was 32): the kept form was re-measured with a plain check (23, same 10774 matched) and the
// mask's type was tried once more around it: a dword mask with a dword OR and a word store (33), the same with the
// compare narrowed on the mask side (83), the same with the present teams cast to a word (83), the dword mask in one
// expression (32), the word mask without the cast on the present teams (24) and the word mask in one expression with no
// dword local (77) all score worse than the kept 23, so retail's one dword reload of the word spill is not reachable
// from the mask's type alone.
// MiniMax G (11-19): 23 (was 32): the old team mask is now a word local (retail's `mov cx` entry and its word
// spill) and the new mask is computed into a dword that the field pointer then stores, so retail's entry and the
// whole player loop match byte for byte. Left: the mask is still reloaded narrowly once for the compare and once
// for the change block where retail reloads its word spill once into ECX ahead of the first jne and shares that
// register with the OR for the store; the playing teams are still in EAX where retail keeps them in EDX; the
// engine index is still read after the two stores where retail reads it at the head of the change block; and the
// present update still lands in the accumulator register where retail puts it in the bit register.
// MiniMax G (11-19): no new form, no lower score (32): the old team mask is still loaded and spilled as a dword where
// retail loads it as a word (`mov cx, word [ebp+0xe]` and a word store) and reloads the spill once into ECX ahead of
// the first jne; the player's present update still lands in ESI where retail keeps it in EBX, and the playing teams
// are still in EAX where retail keeps them in EDX. A word mask gives retail's entry and word spill but reloads the
// spill twice (a narrow load for the compare and a wide one for the OR, 77); the dword mask with the compare
// narrowed on the mask side 82; the word mask with the OR widened by a cast 77 (same code); a two-use team-bit
// carrier 45 (one shift against retail's two) and the local team in the playing update 45. Body restored to main's.
// MiniMax S (11-17): no new form, no lower score (32, was 32); the old team mask is still loaded and spilled as a dword where retail loads and spills a word, and every re-spelling of that pair (word local, word store, dword OR, reversed compares) scores 77 or more, so the body stays as it is.
// MiniMax S (11-16): no new form, no lower score (32): the permuter over the four sources of the reduced image (3000 s, 60 tries) found nothing below the baseline, a bit local shared by the two accumulators scores 45 because the compiler folds the shift into the first use, and the only form below the baseline is a single-use bit local at 29, which the review drops as a one-use local; retail's changed block still stores the two masks before its not/and and reads the engine index at the head of the block.
// MiniMax S (11-16): no new form, no lower score (32): the old team mask is still loaded and spilled as a dword where retail loads and spills a word, it is still read from memory at each use where retail keeps it in ECX across the tail, the present accumulator's update still lands in ESI where retail keeps it in EBX, and the engine index is still read after the stores where retail reads it at the head of the change block; the word mask alone scores 77, the non-volatile accumulator alone 102 and the two together 63.
// MiniMax I (11-15): no new form, no lower score (32): the width-cast form MiniMax D measured (24) and the volatile word (24)
// were not retried, and the one-use team-bit carrier that reached 29 stays dropped as a one-use local under the bar; what
// is left is retail's word load and word spill of the old mask and its reload into ECX ahead of the first jne.
// MiniMax B (11-12): no lower score than 32 without the width cast MiniMax D's 11-11 round measured (24) or a volatile word
// present (24): the mask test placed first hoists the mask load into ECX ahead of the jne as retail does, but swaps the
// mask and old-playing stack slots (91-122), and a 32-bit OR of the mask with the present in the store still reloads the
// mask from memory instead of sharing ECX with the compare.
// MiniMax A (11-13): no new form, no lower score (32): the word old mask read through the pointer still gives retail's
// head exactly (77) but the tail drifts, the mask read straight off the field rematerialises it and drops the frame to
// 0xc (129), the same with an early engine-index read (129), and an early engine local only moves the index and the
// engine load above the stores (32). Left: the mask's word load and word spill, its one reload into ECX ahead of the
// first jne, the playing teams in EDX and the engine index read at the head of the change block.
// MiniMax E (11-15): no new form, no lower score (32): the word mask read through the pointer still gives retail's head and loop (77) but not its tail, the mask read off the field rematerialises it (129), and a one-use team-bit carrier (dword team_bit = 1 << team; present_teams |= team_bit;) is retail's loop and reaches 29 - not kept, it is a one-use local and 3 points is under the bar (MiniMax D's 11-14 form, dropped by the coordinator); what is left is the old mask's word load and word spill (retail's `mov cx` and a word store against our zero-extended ECX and a dword store), its one reload into ECX ahead of the first jne, the playing teams in EDX and the engine index read at the head of the change block.
// MiniMax B (11-19): no new form, no lower score (32): the old team mask is still loaded and spilled as a dword where retail loads and spills a word, its reload ahead of the first jne is still split between the compare and the change block, the playing teams are still in EAX where retail keeps them in EDX, and the present update still lands in ESI where retail keeps it in EBX; a word mask with a separate dword copy folds back to the same code, and the word mask alone (77), the plain present (102), the field paths (129), the guard orders (78, 91) and the store orders all score 63 or more.
// 32 before MiniMax G's dword update local.
// Retail shares one old-mask reload and holds the playing bitmap in EDX. The present update uses a different register.
// the word mask's one reload ahead of the first jne, and present's update in EBX remain.
// The score was 32 before MiniMax G's dword update local.
// D's form, not kept: score 29 (was 32): the old team mask is still zero-extended to a dword when it is loaded and spilled as a dword, where retail loads and spills a word; its reload into ECX ahead of the first jne also still differs.
// MiniMax D (11-14), NOT kept (coordinator: the gain is a one-use `dword team_bit` local, kept only with a
// byte match, and 3 points from 32 is under the keep bar; code back to main, 32): 29 (was 32), kept: a named team-bit carrier (dword team_bit = 1 << team; present_teams |= team_bit;) inside the team test makes the loop's bit build and the present update match retail's register choices and removes the loop's remaining differences; what is left is the old mask's word load and word spill, which retail does with `mov cx` and a word store while our build zero-extends into ECX and stores a dword, and the reload of that spill ahead of the first jne.
// MiniMax D (11-11): 24 (was 32), NOT kept (coordinator 11-11: lane 14 r55's width cast on one side of the compare; retail compares dword; body stays at 32): the old team mask as a word local (retail's `mov cx` entry and its
// word spill) with the present compare narrowed to a word (`(word)present_teams != old_team_mask`); the
// present mask's high bits are always zero, so the narrowing keeps the behaviour. The compare is still
// 16-bit where retail compares dwords (`mov esi, [present]; movzx eax, cx; cmp esi, eax`), and the mask
// is still read from memory twice (retail reloads it once into ECX before the first jne and shares that
// register with the OR for the store). Without the cast the word mask is 77 and the dword mask 32; a
// one-use team-bit local on top of this was 21 but a one-use local is kept only with a byte match.
// MiniMax C (11-06): no new form, no lower score; a word old-mask local is rematerialised from
// globals->team_mask at each use (129, frame 0xc), a named new-mask local (129) only moves the
// playing teams into EDX, and a volatile word mask (118) reloads the slot cleanly for the compare
// instead of retail's one shared dword reload into ECX.
// MiniMax C (11-04): the present-team bit in a named one-use local gives 29 (not kept, m3 review: a one-use local is kept only with a byte match); a word mask (77/78), a non-volatile present (63), a named new mask (30), swapped compares (88) and a dword-cast compare (78) are worse.
// Earlier: the old team mask is kept as a 32 bit value here and as a 16 bit one in
// retail; the comparison and the update of the two masks use different registers, and the input
// counter loop uses different ones too. Retail keeps the word mask in a register after the loop
// (reloaded into ecx before the first test, shared by the compare and the OR for the store);
// every word-mask form here reads it from memory at each use.
// Not kept (MiniMax R, 11-01, repeating C's trial above): the one-use present-team bit local 29
// (was 32), kept only with a match. Remaining: the old mask is a 32 bit value here and a 16 bit one
// in retail, and the post-loop compare and update read it from memory instead of one reload into ecx.
// Not kept (MiniMax C, 10-31): the present-team bit in a one-use local 29 (the loop's mask update
// becomes retail's load/or/store; retail spills the old mask as a word and reloads it into ecx for
// both the post-loop compare and the update). A 16 bit mask local gives retail's prologue and loop
// but splits the tail into a 16 bit load for the compare and a 32 bit one for the update; taking
// the present teams out of the volatile local gives the shared 32 bit reload, but the player loop
// then keeps them in a register and loses the load/or/store.
// Tried: team-bit carrier 29 (the loop then matches; below the keep threshold); carrier with the
// engine lookup hoisted 29; carrier with the mask compare swapped 29 (the mask load leads the
// compare but is still not shared with the update); two-width union view of the mask 90; union
// with a named wide copy 90; union plus carrier 91; word local with a promoted copy 134; updated
// mask computed before the branch 133; a plain `word old_team_mask` 77 (retail's entry: `mov cx`,
// word store); team-bit carrier on the word form 78/83; word mask with the field stored directly
// and the OR uncast (either operand order) 77; the word mask read straight from the field 129
// (re-read after the loop); the mask read and stored through globals 129; `*team_mask |=
// present_teams` (the old mask then only compared, word or dword, or the field re-read in the
// test) 130; present not volatile 102 (63 with the word mask); the loop as a force-inlined helper
// writing through mask pointers 139; the engine lookup named first on the word form 77; word mask
// with the tests' operands swapped 78, without the store's cast 77; word old playing mask too 59;
// `present = present | bit` 32 (identical); the bit from `player->team` 46; compares as old != new
// 33.
// Round 84: a word `team_mask` copy of the field, updated with `|=` and stored back 129 (375
// bytes: the copy folds into field reads, frame 0xc); the word mask read through the field
// pointer, updated with `|=` and stored through it 77; with that, compares as old != new 78, a
// bit local for the present update 78, a dword cast in the compare 77.
// counter loop uses different ones too.
// Team-bit carrier 29 (the loop then matches; below the keep threshold); carrier with the
// engine lookup hoisted 29; carrier with the mask compare swapped 29 (the mask load leads
// the compare but is still not shared with the update); two-width union view of the mask 90;
// union with a named wide copy 90; word local with a promoted copy 134; updated mask
// computed before the branch 133; union plus carrier 91; word mask with the field stored
// directly and the OR uncast (either operand order) 77, the word mask read straight from the
// field 129 (re-read after the loop), present not volatile 102 (63 with the word mask), the
// loop as a force-inlined helper writing through mask pointers 139, the engine lookup named
// first on the word form 77, carrier on the word form 78.
// Round 94: a plain `word old_team_mask` gives retail's entry (`mov cx`, word store), but the compare
// then reads the mask from memory where retail reloads it into ECX before the first branch and
// shares it with the update (one instruction short, the rest shifts) 77; with the team-bit carrier 83;
// the mask read and stored through globals 129; `*team_mask |= present` 130; compares as
// old != new 33.
// Retail reloads the word mask once into ecx before the first test and ORs present into
// it for the store. `*team_mask |= present_teams` (the old mask then only compared, word
// or dword; or the field re-read in the test) 130/130/130; word mask with the tests'
// operands swapped 78, without the store's cast 77; word old playing mask too 59; word
// mask with present non-volatile 63 (dword 102); `present = present | bit` 32 (identical);
// the bit from `player->team` 46.
// Lane 13 r14: the word mask (aligned 21 -> 19, one instruction long after the loop: its compare
// folds a movzx from memory and the update reloads it) 77; with the store's cast dropped 77;
// `old_team_mask != present_teams` 77; `old_playing_teams != playing_teams` 78; the store as
// `(word)(present_teams | old_team_mask)` 77, with the swapped compare 77; `present_teams |
// old_team_mask` uncast 77; the team mask pointer and word mask declared before the old playing
// mask 82, the pointer alone first 77.
// Round 116: the mask as a local copy updated in place (`mask |= present_teams;` then stored
// through the field pointer) 77, dword 102; that with present not volatile 63; the playing test
// before the present update 41; a bit local for the present update only 29. A non-volatile
// present gives retail's loop RMW, the mask reload before the first branch and the folded
// `or reg, [present]`, but 384/378 bytes (the entry and compare forms then differ).
// retail; after the loop retail reloads it once into ecx before the first test and shares it
// between the compare (`movzx eax, cx`) and the update (`or ecx, [present]`), where ours reads it
// from memory at each use; the comparison, the update and the input counter loop then take
// other registers.
// engine lookup hoisted 29; carrier with the mask compare swapped 29; two-width union view of the
// mask 90; union with a named wide copy 90; union plus carrier 91; word local with a promoted copy
// 134; updated mask computed before the branch 133; a plain `word old_team_mask` 77 (retail's entry,
// `mov cx` and word store, but the compare reads memory); with the carrier 78/83; the word mask with
// the field stored directly and the OR uncast (either operand order) 77; the word mask read straight
// from the field 129 (re-read after the loop); the mask read and stored through globals 129;
// `*team_mask |= present` (word or dword, or the field re-read in the test) 130; compares as
// old != new 33; word mask with the tests' operands swapped 78; word old playing mask too 59; present
// not volatile 102 (63 with the word mask: present takes edi for the loop and globals is re-read
// after it); `(void)&present` on a non-volatile present 102/63 (same); the loop as a force-inlined
// helper writing through mask pointers 139; the engine lookup named first on the word form 77;
// `present = present | bit` 32; the bit from `player->team` 46; an early return when nothing
// changed 32 (77 with the word mask); a char team local 32; signed long masks 32; a 600 s
// permuter run (50 variants), none below 32.
// counter loop uses different ones too. Retail keeps the word mask in a register after the loop
// (reloaded into ecx before the first test, shared by the compare and the OR for the store);
// every word-mask form here reads it from memory at each use.
// engine lookup hoisted 29; carrier with the mask compare swapped 29 (the mask load leads the
// compare but is still not shared with the update); two-width union view of the mask 90; union
// with a named wide copy 90; union plus carrier 91; word local with a promoted copy 134; updated
// mask computed before the branch 133; a plain `word old_team_mask` 77 (retail's entry: `mov cx`,
// word store); team-bit carrier on the word form 78/83; word mask with the field stored directly
// and the OR uncast (either operand order) 77; the word mask read straight from the field 129
// (re-read after the loop); the mask read and stored through globals 129; `*team_mask |=
// present_teams` (the old mask then only compared, word or dword, or the field re-read in the
// test) 130; present not volatile 102 (63 with the word mask); the loop as a force-inlined helper
// writing through mask pointers 139; the engine lookup named first on the word form 77; word mask
// with the tests' operands swapped 78, without the store's cast 77; word old playing mask too 59;
// `present = present | bit` 32 (identical); the bit from `player->team` 46; compares as old != new
// 33.
// Round 84: a word `team_mask` copy of the field, updated with `|=` and stored back 129 (375
// bytes: the copy folds into field reads, frame 0xc); the word mask read through the field
// pointer, updated with `|=` and stored through it 77; with that, compares as old != new 78, a
// bit local for the present update 78, a dword cast in the compare 77.
// Lane 3 r173 (fast): word mask read into a local but the field stored directly with no pointer
// local 129 (the copy folds into field re-reads; the engine-index load is then hoisted above the
// mask store as in retail, so retail stores both fields straight through `globals`); a dword
// `team_bit` for both updates 45 (the bit is shared where retail shifts twice); the mask pointer
// and copy declared before the old playing mask 34; word mask with present not volatile 63
// (present takes EDI); both accumulators declared before the old masks 42.
// Lane 14 r22 (fast): the change test as a named `bool changed` 32 (identical); a word copy read
// straight from the field with direct stores 129 (the copy folds into field re-reads, frame 0xc);
// the word copy through the mask pointer with the named test 77 (compare from memory, update
// reloads); the word copy from the field with the store through the pointer 129; the word copy
// through the pointer with direct stores 77 (the engine-index load then moves up past one store).
// Round 216: Final signed-char/byte/short/word counters 97 each; with word saved mask 93 each. Word mask read-only, signed present, both signed accumulators, and read-only/both signed 77 each. All restored; shared post-loop mask reload remains.
// Round 116 (lane 8, fast): word mask from the field with stores through `globals` 129 (375 bytes); word mask
// through the pointer with the mask stored through `globals` 77 (engine load moves up one store; playing stays in
// EAX); word mask with the OR uncast 77 (present still loaded first); added mask computed after both stores 32 / 77
// (word); `register` word mask 77; word mask and pointer declared after the accumulators 77; word mask with present
// not volatile 63 (present in EDI, `globals` re-read, mask still from memory). Retail reloads the spilled word once
// as a dword in the first test block; ours folds `movzx ecx, word [mask]` into the compare and reloads for the OR.
// Round 51 (lane 10, fast): the engine globals read through the getter at each use (no globals local), a word
// mask and a plain present 139 (368 bytes: the mask copy folds into field re-reads, present takes EDI and globals
// is re-read after the loop); the same with the mask read and stored through a field pointer 63; one `team` local
// declared at the top for both loops 32 (same code); the added mask computed after the two stores 32 (same code);
// the dword mask read and stored straight through globals 130 (374 bytes: even the zero-extended copy folds into
// field re-reads). Diagnostic, not kept: a present-only bit local with the engine lookup ahead of the stores 29
// (the player loop is then retail's; left: the word mask entry and its post-loop register).
// Round 39 (fast): the present update written `(1 << team) | present` 32 (same code), on the word mask 77; the
// word mask with `(flags & 2) == 0` 77, updated in place then stored through the pointer 77; the word mask read and
// stored straight through globals 129 (375 bytes, either test order, `|=` or the bit-first form), the dword mask
// read through globals 130 (374 bytes); present not volatile with the tests' operands swapped and direct stores 101
// (378 bytes). A compile-only screen (48 forms) ranks the non-volatile forms best, but the real build does not
// follow it here (the LTCG loop keeps present in a register).
// Round 36 (lane 15, fast): `present_teams = (1 << team) | present_teams` 32 (same code: the OR still lands
// in the bit's register and the store follows the flag test); the store as `(word)(old_team_mask |
// present_teams)` 32 (same code); a dword copy read from the field with the store through `globals` 130
// (374 bytes, the copy folds into field reads); the word mask declared before the old playing mask 82;
// a word copy read from the field with an uncast direct store 129 (375 bytes; the engine-index load
// then hoists as retail's); the volatile present declared first 39. Diagnostic: the word form keeps
// retail's entry but reloads the spilled word at each use (movzx in the compare, `mov esi` dword in
// the update), where retail reloads it once into ECX at the loop exit with playing in EDX.
// Round 496: Condition-scoped player, complete native iterator initializer and immutable globals
// receiver, seven nonempty combinations 32 each; all with the word old-mask slot 77. Original body restored.
// Round 39 (fast): the present update written `(1 << team) | present` 32 (same code), on the word mask 77; the
// word mask with `(flags & 2) == 0` 77, updated in place then stored through the pointer 77; the word mask read and
// stored straight through globals 129 (375 bytes, either test order, `|=` or the bit-first form), the dword mask
// read through globals 130 (374 bytes); present not volatile with the tests' operands swapped and direct stores 101
// (378 bytes). A compile-only screen (48 forms) ranks the non-volatile forms best, but the real build does not
// follow it here (the LTCG loop keeps present in a register).
// Round 232: Twice-used team-bit producer with the inherited present qualifier removed, saved
// team/playing masks in full/word storage: 107/136/72/147 with long team, 108/137/74/148 with
// signed-byte team. All original observations and qualifiers restored; word-mask head and shared
// post-loop reload remain.
// Round 496: Condition-scoped player, complete native iterator initializer and immutable globals
// receiver, seven nonempty combinations 32 each; all with the word old-mask slot 77. Original body restored.
// N295: Playing predicate before present-mask publication in bool/byte/short/long storage,
// with dword old mask 47/47/48/48 and word old mask 87/87/88/88. All exact-only copies
// restored; word entry storage and the shared post-loop old-mask reload remain.
// Round 314: Prior-playing field observations with dword/word old mask and original/plain
// present storage 135/131/136/139; post-iterator prior-playing snapshot with the same four
// graphs 135/131/136/139. Original entry snapshot, mask homes and qualifier restored.
// Round 196 (fast): present not volatile with the dword mask through the pointer 102 (378 bytes, aligned
// 14 against 21): EBP globals, EDI pool, present in memory with retail's `mov ebx; or ebx, esi; mov`
// update and retail's hoisted engine index, so the volatile is not what keeps present in memory; left
// are the word entry and its reload. The same with a word mask 63 (384 bytes, aligned 36): present
// takes EDI and globals is re-read, in each of five declaration orders 63/63/63/63/63, stored through
// the fields 63, as one masked store 63, a short mask 63, updated in place 63, a chained zero 63; the
// mask compared first 104; a word compare 68. Direct reads, dword/word mask 140/139 (368 bytes); both
// masks through one word pointer 139. The iterator in a scoped block: volatile 32, word pointer 63,
// word/dword direct 139/100, volatile word pointer 77, volatile word direct 129. Present and playing
// in a local struct or a two-element array, read through the pointer 61 (aligned 34), direct 139.
// The whole body in a scoped block, word direct/pointer 139/63; the accumulators and what follows in
// a scoped block with the masks outside it 139.
// Round 531: Final bitmap after notifications, right-shift membership and unsigned counter, seven
// subsets 39/96/96/85/92/103/103; complete native-word graph 97. Original body restored; shared old-mask
// reload remains.
// N331: Actual notification eligibility bool/byte/short/long on the saved-word graph,
// original site 77/77/77/77; before bitmap stores 106/106/106/106. NOT kept: one-use
// admission needs an exact match. Original body restored; shared old-mask reload remains.
// Lane 14 r53 (fast): both old masks word, through the pointer 59 (aligned 30), the second read direct 131
// (374 bytes), present not volatile 139, the OR uncast 59. Present not volatile on the word team mask, bit
// from the local 72, the flag test ahead of the present update 59 (aligned 46), the compare's operands
// swapped 63, a pointer to each mask 63. Fourteen declaration orders and widths (accumulators, iterator or
// present first, the pointer or team mask ahead of the playing mask, unsigned short, short, long
// accumulators) 63 each, the two tests swapped 104: declarations do not move present out of EDI. Getter
// for the playing store 63, the index field in a local 63, the added mask at entry 140 (368 bytes) or
// after the stores 65, the change test staged in a bool 110. The word team mask with the volatile keeps
// retail's entry through +0x60 (77, aligned 19): the block reload into ECX remains.
// Lane 14 r55 (fast): word mask control 77; on it, the mask stored through globals but read through the pointer
// 77 (the engine-index load stays after the playing store); `(word)present_teams != old_team_mask` 24 (retail's entry
// through +0x60, but a width cast on one side of a compare, and retail compares dword: `movzx eax, cx; cmp esi, eax`;
// not kept); a word new-mask local ahead of the change test 133 (375 B); the added mask declared ahead of the change
// test 130 (375 B), 59 on the word mask; the volatile present declared first on the word mask 86.
// N348: Sentinel-owned loop continue, saved-word/team-short/condition-player
// subsets 0..7: 32/77/107/64/32/77/107/64. Original nested guard, masks,
// qualifiers and body restored; native word entry and shared post-loop reload remain.
// Lane 13 r58 (fast): word mask, plain present and the post-loop stores/index24 through the getter 63 (384 B,
// the engine-index load then hoists as retail's); word mask with the added mask written into the second loop's test
// 90 (396 B); `word const` mask 77 (same as word); word mask with the change tests as XORs 86; word mask with the
// present test as `present & ~old` 86 (diagnostic, not equivalent).
// P314: Existing bitmap setters/membership, seven site subsets with a plain present and word
// saved mask, plus the complete dword graph: 105/72/117/497/121/134/132/140. All regress;
// original scalar bitmap operations, saved-mask width, inherited qualifier and body restored.
// DL255: Residual notification bitmaps, dword/byte carriers and dword/word saved masks,
// full eight-ordinal then bounded-exhaustion traversal: 97/81/97/81/92/79/92/79.
// NOT kept: all regress; the saved-word form still reloads for compare and update.
// Original iterator, masks, callbacks, qualifier and complete body restored.
// N351: Mask-field reference/immutable pointer, original/condition-owned immutable player, saved dword/word:
// 32/77/32/77/32/77/32/77. NOT kept: no exact match or qualifying gain; complete original body restored.
// Remaining: native word entry and shared post-loop mask reload.
// N357: Added-team set at playing producers, bit union/cumulative difference with full/word saved mask and signed/unsigned added set:
// 89/113/79/79/89/113/79/79. NOT kept: no byte match from these source forms.
// Original executable source restored; Native word entry storage and shared post-loop mask reload remain.
// N359: Left-shifting notification bit with long/dword/short/byte ordinals, full then word saved mask:
// 95/87/65/65/89/83/56/56. NOT kept: no byte match; complete original body restored.
// Native saved-word entry and shared post-loop mask reload remain.
// M393: Reusable playing-XOR set, mutable/read-only carrier and inherited/plain present, full then word saved mask:
// 130/130/131/131/58/58/140/140. NOT kept: no exact recovery; native saved-word entry and one shared post-loop reload remain.
// Original complete body restored.
// Round 152 (m3 lane 5, fast; [m, x] masked and exact aligned counts, body [14, 20]): the word mask's 77 is a one-line shift
// from a pad, [13, 18]: only the post-loop block and present's update differ. Plain present, dword mask 102 (378 B) [13, 17]: the
// loop is exact and old mask reloads ahead of the jne as retail. Plain present, word mask 63 (384 B) [21, 39]: present takes EDI. A
// width conversion at the compare on the dword mask 123 (384 B) [22, 39]: that conversion is what moves present to EDI (retail
// keeps it spilled with the conversion). On word and plain: in place 63, uncast OR 63, mask stored first 139, stored through
// globals 63, team local in the second update 72, compare order swapped 104, flag test first 59, unsigned shift 72, old playing
// word/long 139/63, pointer to either or both accumulators 63/63/63, test as its inverse 63, player declared in the condition 63,
// engine lookup direct 122, named ahead 120/104, index24 local 122, team_mask through the getter 63, `(word)` present at the compare 68
// (volatile present 24 [11, 16]; compare width cast, not kept). Const references on the old mask, plain present: word to a cast
// 130, word to the field 130, dword 100, word to a deref 130; volatile present 114/114/130/130; on old playing 63/77. Second reads
// that CSE removes (getter at the store 63, playing through the getter 63, unused mask/playing reads 63/63, index24 twice 112): none
// moves present out of EDI. In-place dword 128 (375 B).
// Round 70 (m3 lane 14, fast with 0x1584c0): retail's dword reload of the word mask before the first jne is a spill
// reload of a word register variable (it fills ECX, the compare zero-extends CX, the update ORs ECX); ours keeps the word
// in memory and fuses the zero-extension into the compare's load. On the word mask (77): the playing bit from the team
// local 83 (383 bytes), one function-scope team local 77, the flag test ahead of the present update 83 (392 bytes), the
// iterator declared first 77, a word playing accumulator 100 (391 bytes).
// MiniMax D (11-06): 21 (main 32), not kept: the present compare cast to a word (`(word)present_teams !=
// old_team_mask`, the old mask a word local) and the team bit in a one-use local before the present update. Retail
// compares the present teams as a dword against the zero-extended mask (`movzx eax, cx; cmp esi, eax`), so the
// word compare is not retail's; without the local 24, without the cast 77, and the flag test as an early
// `continue` alone stays at 32.
// Round 96 (m3 lane 9, fast; aligned counts in brackets, dword base [17]): word mask base 77 [15]: our word mask stays in memory
// (`movzx ecx, word [esp+0x18]` folded into the compare, a second dword load for the OR) where retail reloads it once into ECX
// ahead of the first jne, a split register variable like old_playing's EBX reload in both builds. On the word mask with main's
// volatile present: the playing store, plus index24, plus the mask store through function_xaee93d() 77/77/77 [15] (identical
// code); `*team_mask |= (word)present_teams` 130 (375 B); `old_team_mask != present_teams` 77; the OR as `(word)present_teams |
// old_team_mask` 77. A `long` mask 32 (same code as dword). Original body restored.
// Round 61 (m3 lane 2, fast; baseline 32): on the word mask with a plain present (63 control, 384 B: globals is rematerialised
// in EAX, the pool takes EBP and present EDI; the dword mask with a plain present, 102 at 378 B, has retail's loop and
// globals/pool homes, so the mask's width alone flips which of globals and present gets the last saved register): a 16-bit
// bit-field view of a dword mask 128 (396 B, the store becomes a masked merge); the mask in a small word flags type with
// inline get/set 59; `do { } while (false)` around the player loop 63, around the change block 179 (446 B); long
// accumulators 63; a signed-char team local 65 (383 B); the mask field through a reference instead of the pointer 63; both
// accumulators filled by a force-inlined routine through pointers with the masks stored through globals 139 (368 B, a repeat:
// inlining removes the address use, present still takes EDI). Original body restored.
// Round 142 (m3 lane 7, fast): the team test as an early `continue` in the player loop 77 on the word mask, 32 on the
// dword mask (same code each); the added teams as `playing & ~old_playing` 77/32 (same code); a `word *const` mask
// pointer 77; the early return when nothing changed with both field stores straight through `globals` 77; re-measured
// with the early `continue`: the mask stored through `globals` but read through the pointer 77 (lane 14 r55's form).
// M3 lane 5 r167 (fast; base 32, aligned 25, masked 16). New: on the word mask, `1 << team` in both updates with present
// declared before playing 85 (383 bytes); on the team-bit carrier with an early `continue` and the word mask (the listed
// carrier-on-word 78, aligned 13, masked 10: only the block after the loop and one alignment shift left), the OR uncast
// 78, a word old playing mask 56/56 (with and without the cast), the compare operands swapped 78. Re-measured:
// `player->team` at every use 46 (382 bytes), the carrier with an early `continue` 29 (same code as the carrier), the word
// mask with `(flags & 2) == 0` and a `continue` 77, with the compares and OR swapped 78, `1 << team` in both 83 (383 bytes). Retail reloads
// the spilled word once into ECX ahead of the first jne and keeps playing in EDX; ours reloads at each use. All restored.
// Lane 12 r105 (fast; on main / word+volatile / word+plain / dword+plain where given): reference forms re-measured: plain present
// with the word mask 63 (the mask is a spilled register variable reloaded at each use, `movzx eax, word [slot]` folded into the
// compare and a dword reload for the OR; present takes EDI and globals is rematerialised), plain present with the dword mask 102
// (its reload is hoisted ahead of the jne into EAX with playing in ECX; retail: mask ECX, playing EDX, present loaded into ESI for
// the compare), volatile word 77. New: the shared engine-globals tail (the game_engine_get and index24 tests, then 0xb58c0, written
// alike in 0x157670 and 0x157790) as one inline routine 32/77/63/102 (same code); the change test through `*team_mask` 32/77/63/102
// (same code); the team local declared inside a test on the field 40/81/74 (392/392/376 B); the iterator index set before its
// data 32/77/63; the added mask declared at function scope 32/77/63. Re-measured near repeats: the update as `globals->team_mask |=`
// 130 (main), 131 (dword+plain), 130 (word+plain); both tail stores through the getter 32/77/63/100; `*const` globals and mask
// pointer 77/63 (word bases). Renaming present or globals (diagnostic) 63 each.
// Round 69 (m3 lane 15, fast): the globals through the getter at each use with no local (0x1584c0's idiom) on this dword-mask,
// volatile-present body 32 (identical code); the real record-pool step function in place of the header iterator copy is ruled
// out (its file is /Ob1, so the link would keep a call where retail has the loop inline).
// M3 lane 11 r89 (fast; same code as the full check here; base 32, aligned 21, masked 16): the old team mask read through
// globals with the store still through the mask pointer 130 (374 bytes); the playing test held in a named bool 47 (396 bytes).
// Same code: the volatile present declared after the iterator and player; the old playing mask read and stored through its own
// field pointer. Re-measured as diagnostics: the word mask 77 (aligned 19: entry and loop exact; the post-loop block, where
// retail reloads the spilled word into ECX ahead of the jne, keeps playing in EDX and reads the engine index first, plus a
// one-line pad shift), the team-bit carrier on it 83 (383 bytes; retail shifts twice). No other untried natural form is left:
// widths, declaration and statement orders, pointer/getter/direct field paths, early exits, carriers and helper boundaries
// are all listed above.
// m3 lane 15 r72 (fast): the player loop through the file's datum iterator (`while (data_datum_iterator_next_inlined(&iterator))`,
// player from `iterator.datum`, 0x158c00's form) 32, on the word mask 77, present not volatile 102, both 63 (same code as each
// base). Re-measured: a const player pointer 32, on the word mask 77 (N351's immutable player); present not volatile with the dword mask 102
// (378 B: the loop is retail's, the compare folds present from memory) and with the word mask 63 (384 B: present takes EDI,
// globals reloaded). No untried natural source form is left in this list; the remaining causes are register choices.
// A 600 s permuter run (annealing, 53 variants) on the one-use present-bit carrier (29, match-only) found none below 29.
// Round 173 (m3 lane 5, fast; main 32, word mask 77, word mask with plain present 63 at 384 bytes, dword with plain 102 at
// 378 bytes, re-measured): with the word mask and plain present the pool takes EBP, present EDI and globals is
// rematerialised after the loop (frame 0xc); retail keeps globals in EBP and present in memory. New: the added mask
// declared after the two stores 32; the iterator by aggregate initializer 32; the playing update under its own `team !=
// NONE && !(flags & 2)` test 32 (threaded to the same code); the change test as `!(playing == old && present == old_mask)`
// 32; globals read straight from g_4e9ae8 with the cast 32. Re-measured listed forms: the getter at each use with no
// globals local on the word mask 77, on word and plain 63; the mask store as `(word)(old_team_mask | present_teams)` (the
// uncast OR's code) on main 32, word 77, word and plain 63; the playing bit from the team local on main 45 (383 bytes).
// P460: Original indexed added-team set in char/byte/short/word storage, dword then word saved mask: 82/82/83/83/77/77/78/78. NOT kept: native saved-word/shared-reload graph remains; original body restored.
// Round 83 (m3 lane 2, fast): both saved masks as word 59; the engine test evaluated into a bool ahead of the two
// field stores (retail loads the engine index first in that block) 110 (399 B); a 600 s permuter run on this body
// (54 variants) nothing below 32; the saved playing mask as long 32 (same code); the two accumulators zeroed by one
// chained assignment after their declarations 32 (same code).
// P498: Saved-to-published mask accumulator, dword/word, compound/explicit OR and changed-region/unchanged-exit forms. Dword forms shorten to 381/390; word forms recover the entry and native length but miss the shared post-loop reload. Inherited local qualification is preserved.
// Scores 100/100/100/100/77/77/77/77. NOT kept: no eligible exact native-frame/extent repair; original complete body restored.
// m3 lane 9 r124 (fast): one to seven unused locals at the top (diagnostic phase scan) 32 at every count, and on the
// word mask 77 at every count (inert); the team local as `short` 107 (400 B), with the word mask 64 (400 B), with the word
// mask and a plain present 116 (398 B), with a plain present 106 (383 B). On the word mask the entry and loop are exact (first
// difference +0x60): retail's present update is a spilled plain local (OR into the reloaded register, stored at once), its
// old mask a spilled word register variable reloaded once into ECX, with globals kept in EBP across the loop; every plain
// present form here rematerialises globals and gives present a register instead.
// P575: Per-team added-bit decisions, positive/complementary bool/long with dword/word saved mask:
// 32/32/32/32/77/77/77/77. NOT kept: native saved-word entry and shared post-loop reload remain;
// original complete body, observations, indexed callbacks and local qualifier restored.
// M3 lane 9 r131 (fast; base 32; re-measured: word mask with plain present 63 at 384 B, dword with plain present 102 at
// 378 B): retail's mask load between the first cmp and jne is a head merge (both successor blocks start with the same
// `mov ecx, [slot]` spill reload, and block 2 reloads present into ESI ahead of `movzx eax, cx`), so retail's present
// and old mask are plain spilled locals; the dword/plain form already gets the merge, and only the word mask moves present
// into EDI (globals rematerialised). New, on the word mask with plain present: present through a reference-bound name 63,
// playing through one 63, a one-use team bit for present 63, both accumulators zeroed after the iterator setup 63; on the
// word mask with the volatile present, the old mask through a reference-bound copy 77 (references fold away).
// Added/removed playing sets tested separately or as a union, saved dword/word
// 77/121 and 77/121. Pending word/dword mask seeded from the word snapshot
// and changed by compound OR or assignment 77/133 and 77/133.
// The word entry works, but the mask still reloads separately at the join.
// both changes evaluated eagerly with dword mask 120, both equalities evaluated eagerly with dword mask 120,
// conditional change guard with dword mask 94, unchanged early exit with dword mask 32, both changes evaluated
// eagerly with word mask 113, both equalities evaluated eagerly with word mask 113, conditional change guard with
// word mask 90, unchanged early exit with word mask 77. NOT kept: The dword early exit ties at 390 bytes. The
// word early exit recovers the opening mask spill but leaves the post-loop reload split. Eager comparisons and
// conditional selection regress.
// M3 lane 6 r201 (fast; main 32; re-measured: plain present with the dword mask 102 at 378 B, with the word mask 63 at
// 384 B, the word mask with main's present 77). On the dword mask with a plain present the player loop and every
// block after the engine test are retail's; left there are the word entry and the compare block. With the word mask
// and a plain present the engine globals lose EBP to the pool and present takes EDI. What keeps the globals in EBP on
// the dword mask is the engine getter reading the globals pointer again after the loop: with the engine read through
// the globals local (`g_55e4d0[globals->engine_index]`) the dword mask with a plain present gives 114 (378 B: pool EBP,
// globals ESI, count EDI) and the word mask 122 (375 B, frame 0xc), with the engine index named at the head of the
// change block 120 (377 B), with the mask also stored through the globals local 120 (377 B). More reads through the
// getter do not bring the globals back on the word mask with a plain present: the playing store and index24 through
// the getter 63, with the mask store as well 63, the saved playing mask read through the getter 63 (same code each).
// Also on the word mask with a plain present: an early return when nothing changed 63; the present update as
// `present_teams = present_teams | (1 << team)` 63, the playing update written the same way too 63 (same code each).
// M3 lane 16 r147 (one-file harness with src/unknown_0b58c0.cpp and src/unknown_1967d0.cpp linked, exact: main 21/21
// positional/aligned = 32; word mask 71/19 = 77; word mask with a plain present 384 bytes 49/43 = 63): the present update
// as `present_teams = (1 << team) | present_teams` 21/21 (same code), on the word mask 71/19; the word mask updated in
// place (`old_team_mask |= present_teams; *team_mask = old_team_mask;`) 71/19 (same code). Diagnostic (one-use local):
// the word mask with the team bit named before the present update 72/16, where the loop is retail's and only the block
// after it differs; on it the new mask named before the stores 375 bytes 111/21, the mask stored before the playing
// teams 375 bytes 111/22, the added teams computed after the stores 72/16, both change tests operand-swapped 73/16. On
// the word mask with a plain present: the team mask read and written through `globals->team_mask` (no pointer local)
// 368 bytes 113/39, also with a `*const` globals pointer 113/39; the index24 named for its test and call 375 bytes 102/45.
// M3 lane 16 r153 (fast; base 23, aligned 20): the post-loop block is what is left: retail reloads the word spill
// once into ECX (a full `mov` load, then `movzx eax, cx` for the compare), keeps playing in EDX, and the engine-index
// load is scheduled ahead of the not/and because EAX is free there; ours reloads the mask with `movzx` at each use and
// keeps playing in EAX, so the index load cannot rise above the OR's store of AX. New: the mask read and stored through
// `globals->team_mask` with no pointer local 131 (374 B); only the store through `globals` 23 (same code); the updated
// mask as a `word` local of the uncast OR 77 (the change block then reloads the spill with a full `mov`, but the loop
// moves); the OR's operands swapped 23 (same code); the mask pointer and old mask declared above the old playing teams
// 28. Re-measured on this base: the uncast present in the dword local 24; a plain present 63 (384 B); diagnostic, the
// one-use team-bit carrier 20 (aligned 17: the loop is retail's).
// Round 498: mask before both stores, low present first, mask before added teams, full present first, unsigned int
// update, immutable saved word and destination, shared player team, named low present within the update branch.
// Fast scores in order 129/25/129/78/23/23/37/78.
// NOT kept: Two forms tie at 23. Advancing the mask calculation shrinks the frame to 0xc and raises the score to 129.
// The other forms raise the score or shorten the body.
// The post-loop word mask still reloads separately for comparison and update. The present-mask OR/store schedule also
// differs.
// M3 lane 12 r158 (h2m fast with 0xb58c0 and 0x196780, both matched each time; control 23): the change test with both
// compares' operands swapped (`old_playing_teams != playing_teams || old_team_mask != present_teams`) 24; the added mask
// computed after the two field stores 23 (same code); an early return when neither mask changed, the change block
// unindented 23 (same code); no team local, the team field read at each use 42 (382 B); the team mask as a `word &`
// bound to the field in place of the pointer 23 (same code).
// Engine index before the first mask store or between the two 23/23 from the getter,
// 43/43 from the retained record. Engine table slot at the same two points 24/24
// and 44/44. NOT kept: the saved word still reloads separately, and using the retained
// record also moves the globals and pool registers.
// The saved word form was preceded by a 32-difference form.
// Present bitmap read/compound OR/store, explicit OR, bit-first OR, or a bit shared with the playing update:
// 23/23/23/114. With a full-width publication OR: 24/24/24/115.
// NOT kept: the completed present update and shared old-mask reload differ, and the shared bit changes the loop.
// M3 lane 12 r167 (h2m fast; control 23): `1 << team` in both updates 37 (383 B), with the one-use team-bit carrier 37;
// a plain present with the carrier 63 (384 B); a plain present with `1 << team` in both 72 (377 B); the change test as a
// forceinline by-value predicate (old playing, playing, old mask, present) 101 (393 B), with the carrier 102. Diagnostic:
// the carrier alone 20 (the loop exact, only the post-loop block left; a one-use local, match-only), with the mask pointer
// declared above the old playing mask 20 (same code). Body unchanged.
// M3 lane 5 r229 (h2m fast; control 23): retail's post-loop block treats the word mask as a register variable spilled only
// around the loop (one `mov ecx, [slot]` at the loop exit serves the compare's `movzx eax, cx` and the change block's `or
// ecx, [present]`); every form here folds the compare's reload into `movzx reg, word [slot]` (on the word-mask base the
// change block does reload it whole into a register). Forms: `present_teams |= 1u << team` 23; `1u <<` in both updates 23;
// the old mask `word const` 23 (same code each); on the word-mask base (77) `1u <<` in the present update 77, in both 77.
// Re-measured: word mask with a plain present 63 (384 B); the dword mask with a plain present and the one-expression
// store `(word)(old_team_mask | present_teams)` 128 (375 B).
// M3 lane 7 r213 (h2m fast with 0xb58c0/0x196780; control 23; screened on a multi-object LTCG harness that reproduces
// this function exactly): 320 random natural combinations (volatile or plain present; word, dword, unsigned short or
// long mask; pointer or field paths; all 24 orders of the saved/accumulator declarations; compare sides; six mask-store
// spellings; store order; added-mask place; engine through the getter or the table; early return; `continue`): with a
// word mask and a plain present every combination folds the saved mask into field re-reads. Forms: long mask, plain
// present, early return, mask stored first through the field 100 (378 B); the added teams assigned after the two field
// stores 23 (the engine-index load rises to retail's place); that with the OR uncast into the dword local 24; long mask,
// plain present, playing/mask/old playing/present declared in that order 108 (378 B); dword mask, plain present, a
// `continue` loop and `old | (word)present` 109 (378 B). Diagnostic (reverted at once): a compiler barrier after the
// entry reads on the word mask with a plain present keeps the word spill, but present still takes EDI and the globals
// pointer is re-read after the loop.
// M3 lane 7 r215 (h2m fast with 0xb58c0/0x196780; control 23; about 95 forms screened first on the multi-object LTCG
// harness, which reproduces this function): what decides the tail is how many reads each saved value has after the
// loop. With a plain present and the word mask, present takes EDI for the whole function whenever the change block
// reads it at full width; eleven spellings of the mask store (`old | (word)present`, present first, in place with or
// without the cast, a word or dword named result, `present & 0xffff`) are one and the same code (384 B). Diagnostics,
// restored at once: with the change block not reading present at all (`(word)(old_team_mask + 1)` stored) the frame,
// the word entry, the globals in EBP and the loop are retail's (98, 380 B); with a third read of the word mask (in
// the added-teams expression) the mask is reloaded once ahead of the first jne and the compare gets retail's
// `movzx reg, cx` (112, 384 B, present still in EDI); the same third read with the volatile present folds the mask
// into field re-reads. Forms: the mask compare through a two-argument inline predicate (dword teams, word mask) 85,
// with the one-expression store 77, with the predicate's parameters the other way round 77 (the compare block then
// loads the mask, then present, then compares registers, in retail's order, but the mask is still zero-extended from
// memory); the predicate with a plain present and the one-expression store 63 (384 B); both saved masks word with a
// plain present and the one-expression store 139 (368 B). Body unchanged.
// M3 lane 15 r134 (h2m fast with 0xb58c0/0x196780, both MATCH; control 23; on the one-use team-bit carrier, 20): the saved
// mask read through a `word const &` bound to it at both post-loop uses 20 (same code); the update as one uncast store
// `*team_mask = old_team_mask | present_teams;` 78; the dword local of the uncast OR 21; the mask compare first in the
// change test 129 (374 B); the added teams computed after the playing store 20 (same code). Body unchanged.
// M3 lane 5 r235 (h2m fast; control 23, aligned 17): the mask update as `old_team_mask |= present_teams;` then stored 77;
// one store `*team_mask = old_team_mask | (word)present_teams;` 77; a word local of the uncast OR 77 (each 390 B: like
// the uncast store, the OR then reloads the slot whole, but the compare still zero-extends it from memory and the loop
// below loses its padding); only the first compare's operands swapped 24; only the second's 23 (same code). Body unchanged.
// M3 lane 15 r136 (h2m fast with 0xb58c0/0x196780; control 23; all on the one-use team-bit carrier, 20, where only the
// post-loop block differs): the engine looked up into a local ahead of the two field stores 20; the playing store
// through the globals getter 20; index24's test and argument through the getter 20 (same code each); the old mask read
// from `globals->team_mask` with the pointer kept for the store 131 (374 B); only the mask compare's operands swapped
// (`old_team_mask != present_teams`) 20 (same code). Body unchanged.
// M3 lane 6 r236 (h2m fast with 0xb58c0/0x196780; control 23): the present accumulator `volatile long` 23; a `word *` to
// the playing field for its entry read and store (like the mask pointer) 23; the present update as `present_teams =
// present_teams | (1 << team)` 23 (the three the same code); the field read in the present update and the team local in
// the playing one 37 (383 B, the bits CSE); no volatile, the player loop in a forceinline collector taking both
// accumulators by address 63 (384 B: scalar-replaced, the plain-present code). Body unchanged.
// M3 lane 13 r151 (h2m fast with 0xb58c0/0x196780; control 23, the one-use team-bit carrier re-measured 20): the saved
// mask read and stored through `globals->team_mask` with no field pointer 131 (374 B, field re-reads); the mask read
// through the pointer and stored through the field 23 (same code); on the carrier the uncast update with present first
// 78 and with the compare's operands swapped 78 (both the listed uncast store's code: a dword reload of the mask, but
// only in the change block); on the carrier present read once into a local for the compare only 102 (393 B), with the
// uncast update 78. Body unchanged.
// M3 lane 1 r163 (h2m fast with 0xb58c0/0x196780, both MATCH; control 23; re-measured: the one-use team-bit carrier 20,
// the uncast store 77, the in-place `old_team_mask |= present_teams` 77, either with the carrier 78, a plain present 63
// at 384 B). Reading of the allocator's ranking: after the loop the saved word mask has two references, the compare's
// zero extension and the OR's source, and its post-loop piece is not coloured (no gain over reading the slot twice), so
// both fold the slot into `movzx reg, word [slot]`; retail reloads it once into ECX in the block ahead of the first
// branch and uses that register for the compare's `movzx eax, cx`, as the OR's destination and for the 16-bit store. The
// playing piece (30) then takes the first free register, EAX, where retail has EDX behind the mask's ECX. With a plain
// present the accumulator ranks 15 and takes EDI across the loop ahead of the pool pointer (11) and the globals pointer
// (2). Forms: on the carrier, the updated mask in its own word local copied from the saved mask ahead of the change
// test, compared and updated in place 78, with the compare on the saved mask 78, with the store as `new | present` 78
// (all the uncast store's code: the copy is forwarded); that local without the carrier 77; the team bit through a
// file-local forceinline helper at its three uses 23 (same code). Body unchanged.
// M3 lane 1 r166 (h2m fast with 0xb58c0/0x196780, both MATCH; control 23). Allocator reading of the plain present: it
// ranks 15 against the pool pointer's 11 and the globals pointer's 3 and takes EDI, because the change block computes
// the OR into present (three references there: OR source, OR result, the store); with present held out of the first
// pass (a forced decision, not source) the loop is retail's byte for byte and only the post-loop block differs, where
// present then also takes the OR result. Retail computes the OR into the mask (`or ecx, [present]`), which would leave
// present one reference in that block and rank it below both pointers. Every spelling keeps present as the OR's
// destination: plain present with `old_team_mask |= (word)present_teams` then stored 63, `word` local of the OR 63,
// `present_teams | old_team_mask` uncast 63, present declared first 63, present declared last 63, the old mask read
// from `globals->team_mask` 139 (368 B), `present_teams = playing_teams = 0` chained 63 (plain) / 23 (volatile, same
// code); 0..7 dead locals (diagnostic) 63 / 23 each (no operand-order phase).
// M3 lane 8 r236 (h2m fast with 0xb58c0/0x196780, both MATCH; control 23; all on a plain, non-volatile present, 63 at
// 384 B). Reading of the change block's OR: retail computes it into the saved mask's register (`or ecx, [present]`), so
// present has one reference there and never gets a register (retail even loads it into a scratch register only for the
// compare). Here the OR's two operands are the saved mask and a 16-bit copy of present that the compiler creates when it
// narrows the OR for the word store; that copy is always the newer symbol, so it sorts first, becomes the OR's
// destination and gives present three references in that block (present ranks 15 against the pool pointer's 11; with
// one reference it would rank below zero). Every spelling keeps that order (same code, 63, unless stated): the store as
// `old_team_mask | present_teams`, as `(word)(old_team_mask | present_teams)`, as `present_teams | old_team_mask`, in
// place (`old_team_mask |= present_teams;` then stored), into present (`present_teams |= old_team_mask;` then stored),
// into a dword local; through a file-local inline (teams, mask) or (mask, teams) helper returning the word, with the
// cast inside the helper or on the whole OR (its mask parameter folds back into the saved mask); the saved mask read
// through an inline getter of the field, with or without a named local inside it; present's low word in a named word
// local declared at the top or in the change block; the saved mask as a one-member word record with get/set members,
// with direct member access, or copied whole from the field 59 each; the saved mask as `short` with `(word)` casts at
// both uses. Diagnostic (a second read of the field after the loop as the OR's mask operand, restored): present then
// stays in memory through the loop with the pool in EDI and the globals in EBP as retail (130 at 374 B, the entry
// read folds away), which is the cause confirmed. Body unchanged.
// M3 lane GB r12 (52 fast trials with 0xb58c0, 0x196780, both MATCH; control 23 at 390/390 B, +0x60, al=17, mk=12; body unchanged): on plain (non-volatile) `present_teams`: `*team_mask = (word)(old_team_mask | (present_teams & ~(dword)old_team_mask))` (`B06`, semantically identical) gives `present_teams` only 1 ref in the change block and `old_team_mask` 3+ refs after the loop, matching retail's prologue, `0x10` frame, `globals` in `EBP`, `pool` in `EDI`, 100% byte-exact player loop (`or ebx, esi; mov [esp+0x10], ebx` with zero `volatile` and zero team-bit carrier), and pre-`jne` 32-bit reload of `[esp+0x18]` + `movzx` from register at **mk=8** (`87` at `391/390 B`, `+0x56`; only the extra `not`/`and` differs; without `word *team_mask` `74` at `381 B`, `+0x2`, loop still exact); ternary `present != old ? old | present : old` 117 (`404 B`, loop exact); De Morgan `~(~old & ~present)` 112 and `(old ^ present) | old` 110 (both keep `present` in `EDI`); `c_word_team_flags` 59 (also with `c_dword_team_flags` 59); `u_team_bits` union (`all`/`low`), `team_bit_or(dword *, long)`, `old | old | present`, `(old | present) | old`, `(old & 0xffff) | present`, `(old + 0) | present`, `dword`/`word` copy + `|=`, `mask_or_in_place(word &, dword)`, signed `long` / `unsigned int`, `(short)` casts, `old_team_mask` updated before `playing_teams`, `dword p = present_teams`, `present` declared first with `old_team_mask |=` all compile to `63` (`384 B`); both saved masks `word` with both pointers 139 (`368 B`). On main's `volatile` base (`23`): `team_masks_commit` inline helper 84 (`390 B`, `mk=9`, 32-bit `or eax, [esp+0x18]`; with `team_mask` ptr 84; `volatile dword &` 77); `B05` (`old | (present & ~old)`) 85 (`391 B`, `+0x56`, `mk=10`, `mov ecx, [esp+0x18]` + `movzx edx, cx`); De Morgan 86 (`391 B`, `mk=10`); nested `bool changed`, `goto changed`, `added_teams` after stores (with `(word)`), `engine` local, signed `long` 23 each; uncast `dword updated_team_mask` / `short old_team_mask` 24; `word` updated / `old | old | present` / `(old | present) | old` / `added_teams` after uncast store 77; `(playing != old) | (present != old)` 82 (`381 B`); `xor != 0` 84; `c_word_team_flags` 90 (`393 B`); both saved masks `word` 60/59; `two_bools` 105; `for` + `pool` local 169 (`426 B`).
// M3 lane 7 r229 (fast with 0xb58c0/0x196780, both MATCH; control 23). Allocator reading: after the loop the saved
// mask's pieces have two references (the compare's zero extension and the OR's source) and no net gain, so they are
// never given a register; retail's piece holds ECX because its OR takes the mask as the destination. Here the OR sorts
// the present side first in every spelling: with a plain present its narrowed 16-bit copy is the newest symbol, with
// the volatile one its load outranks the mask's widening (12 store spellings and all 24 orders of the four entry
// declarations checked, none mask-first). Forms: the uncast OR into the dword local with the declarations ordered old
// playing, playing, mask, present 24; plain present with the update as a word local copied from the mask, `|=`, then
// stored 63, as `(word)present_teams | old_team_mask` 63, through a `word &` bound to the saved mask 63 (384 B each).
// Diagnostic, restored at once (volatile reads, not keepable): the saved mask read through a volatile view at the
// compare and the OR with a plain present 115: the OR then takes the mask as its destination, present stays in memory
// through the loop and its update there is retail's load/or/store in EBX, so the OR's operand order is the cause.
// M3 lane 8 r239 (h2m fast with 0xb58c0/0x196780, both MATCH; control 23, the one-use team-bit carrier 20). Allocator
// reading on the carrier: after the loop the saved mask's piece ranks 16 with two references (the compare and the OR's
// source) and a cost of 0, so it is never coloured; retail's piece also carries the OR's result and the 16-bit store.
// Forms: present read into a dword local just ahead of the OR, with the OR stored through the existing dword local 78,
// stored in one expression 78, with the local narrowed in the OR 78 (on the carrier 79/79/79: the local's load is still
// the OR's destination); the OR into a dword copy of the saved mask made in the change block (`updated = old; updated |=
// present;`) 25, on the carrier 22 (the first form where the mask side is the OR's destination, but present is loaded
// into a register ahead of the playing store and the mask's piece still is not coloured); that copy OR-ed with the
// narrowed present on the carrier 20; that copy made ahead of the change test and compared there, OR-ed in place, on main
// 134 and on the carrier 134, compared through the saved mask 134, with the compare's operands swapped 134 (374 B: the
// compiler re-reads the field after the loop instead of keeping the word spill, though the OR then has retail's
// `or reg, [present]`); the compare's mask widened by a cast 23, on the carrier 20 (same code); the in-place
// `old_team_mask |= present_teams` on the carrier re-measured 78 (the narrowed OR keeps present as destination).
// M3 lane 2 r153 (h2m fast with 0xb58c0/0x196780, both MATCH; control 23): a forced-ranking search over 40 single
// decisions gives at best 22 (the playing teams EAX -> EDX), nowhere near a match. Forms: the playing store without its
// cast 23 (same code); the update as a word local of the cast OR stored uncast 77; a word copy of the saved mask in the
// change block OR-ed in place and stored 77; the present update as test-then-set (0x157970's idiom) 39 (398 B); the mask
// field through a `word &` reference instead of the pointer 23 (same code).
// M3 lane 14 r160 (fast screen with 0xb58c0/0x196780, both MATCH; control 23): present's update with the team re-read from
// the player 42 (382 B); as `present_teams = present_teams | 1 << team` 23 and `= 1 << team | present_teams` 23 (same
// code); the saved mask `word const` 23 and both saved values `const` 23 (same code).
// M3 lane 4 r267 (fast screen with 0xb58c0/0x196780, both MATCH; control 23): on the one-use team-bit carrier, the OR into
// a dword copy of the saved mask made in the change block with the engine pointer named at that block's head 21 (the
// copy is the OR's destination and the engine index loads first, but the table entry load moves up with it, the playing
// teams stay in EAX and the saved mask's post-loop piece is still uncoloured; a forced-ranking search over 40 single
// decisions on it gives 21 at best); the copy and the named engine pointer without the carrier 24; the field pointer
// dropped (entry copy and store through globals) 131 (374 B, the field is read again after the loop); the saved playing
// teams as a word 60; the added teams as `playing & ~old_playing` 23 (same code).
// M3 lane 3 r319 (h2m fast with 0xb58c0/0x196780, both MATCH; control 23): the mask stored through `globals->team_mask`
// (the field pointer then only read) 23 (same code), that with the uncast OR 24, with the engine read as
// `g_55e4d0[globals->engine_index]` 37; no added-teams local (the counter loop testing `~old_playing_teams &
// playing_teams & (1 << team)`) 94 (396 B); one function-scope `team` for both loops 23 (same code). Re-measured: the
// uncast OR into the dword local 24, stored in one expression 77, with a plain present 63 (384 B: the saved mask's reload
// there is retail's dword load of the word slot, but present takes EDI and is the OR's destination). Reading: retail's
// present stays in memory, so its OR can only be the source and the saved mask's post-loop piece (reload, zero
// extension, OR, store) is coloured ECX; the playing teams' EDX and the early engine-index load follow from that.
// M3 lane 15 r156 (h2m fast with 0xb58c0/0x196780, both MATCH; control 23). Allocator reading on main: after the loop the
// old mask's pieces are never coloured (no gain), and the playing teams take EAX behind the old playing teams' EBX. Forms,
// all on the in-place word OR (`old_team_mask |= present_teams; *team_mask = old_team_mask;`): with the second change
// compare written `old_team_mask != present_teams` 77; stored through `globals->team_mask` with no field pointer 129
// (375 B); the OR and its store ahead of the playing store 129 (375 B); the added teams computed after the stores 77; both
// change compares written saved value first with the mask widened 78. Body unchanged.
// M3 lane 7 r241 (fast screen with 0xb58c0/0x196780, both MATCH; control 23). Ledger on the plain present: present 15 (entry
// 18, loop update 20, compare 4, change block 42 for the OR's source, its destination and the store) against the pool
// pointer's 11, the globals pointer uncoloured; one reference in the change block would leave present at -13. Forms:
// the update as a read-modify-write of the field, `*team_mask |= (word)present_teams;`, 130 (375 B, the field is read
// again after the loop), with a plain present 130 (374 B), uncast 130; `*team_mask = *team_mask | present_teams;` with a
// plain present 130, with the volatile one 130; a plain present declared first (ahead of the globals pointer) with the
// uncast one-expression store 63 (384 B), with `(word)(present_teams | old_team_mask)` 63. Body unchanged.
// M3 lane 12 r202 (h2m fast with 0xb58c0/0x196780, both MATCH; control 23). Operand ranks of the change block's OR on
// main: the present side (cast 0x30215, uncast volatile load 0xd9) sorts ahead of the mask's widening (0x9c); leaf ranks
// follow declaration order. Forms: the volatile present with the mask declared after it and the uncast OR into the dword
// local 24 (the OR now sorts the mask first, but the volatile load is not folded: present is loaded into EDX ahead of the
// mask's movzx); the same with a plain present 63 (384 B, present takes EDI and its register becomes the OR's
// destination); a plain present with the mask declared last and the in-place `old_team_mask |= present_teams;` 63; that
// with the volatile present 77 (the mask is reloaded as a dword, as retail, but present stays the OR's destination); the
// volatile present, the mask declared last and the one-expression `(word)(old_team_mask | present_teams)` store 77.
// Body unchanged.
// M3 lane 14 r171 (fast screen with 0xb58c0/0x196780, both MATCH; control 23). Allocator reading on main: the saved mask's
// post-loop piece is referenced once in the compare block and once in the change block (one use per path), so its
// weighted cost is 0 and it is never coloured; retail's ECX piece needs three or more uses on one path (the OR's base,
// its result and the store), and every spelling here makes present the OR's base (the volatile load is the newer
// operand; on a plain present, present is the base and takes EDI for its whole range at 15 over the pool's 11).
// Re-measured: the uncast OR 24, the in-place word OR 77, the plain present with the in-place OR 63 and with the
// one-expression store 63, the one-use team-bit carrier 20 (the loop then matches; listed lead). Forms: a plain present
// defined first in the function with the in-place OR 63 (384 B); the mask defined after the volatile present with
// `old_team_mask |= (word)present_teams` 77; present copied to a dword local and a word copy of the mask OR-ed with it
// in the change block 78; a plain present declared ahead of the playing teams with the in-place OR 63; a plain present
// zeroed after the iterator set-up with the in-place OR 63. Body unchanged.
// M3 lane 8 r254 (h2m fast with 0xb58c0/0x196780, both MATCH; control 23). Operand-rank reading of the change block's
// OR on a plain present: the OR is narrowed to 16 bits for the word store, and the narrowing gives present a new
// 16-bit copy numbered after every named local (22 here), which always outranks the word mask's own number (4), so
// present's copy is the OR's destination in every word-mask spelling; with a dword saved mask both sides get copies,
// numbered in the order of their variables, so a present mentioned first puts the mask's copy on top and the OR is
// retail's `or reg, [present]` with present uncoloured and retail's loop update. Forms: a dword saved mask with a plain
// present declared first in the function 109 (378 B: the loop and the change block's OR are retail's, the entry
// zero-extends the mask and spills a dword); a `short` saved mask with present declared first 63 (no copy for the
// mask); the one-expression store with the mask widened by a cast 63 and with `present_teams & 0xffff` 63 (present's
// copy still first); a word present 68 (16-bit compare). Diagnostics: the mask declared after a plain present 63, a
// dword copy of the mask in the change block 63 (the copy folds into the mask). Body unchanged.
// M3 lane 15 r163 (fast screen with 0xb58c0/0x196780, both MATCH each run; control 23; all on a plain present): the saved
// pair as one local two-member aggregate (word mask, dword playing teams) with the one-expression store 59, with the OR
// in place on the member 59 (384 B each: the members are scalar-replaced, the one-member record's code); a dword copy
// of the mask made ahead of the change test, compared there and OR-ed in place 150 (358 B), compared through the word
// local 150 (the field and the globals pointer are read again after the loop and present, in EDI, is still the OR's
// destination). Diagnostic (not source, restored): the saved mask's address passed to a call added at the end, so the
// mask lives in memory: 156 (455 B) with the one-expression store, 180 with the in-place OR; the mask is then loaded
// from its slot at each use (a dword load at the OR) but present keeps EDI and stays the OR's destination, so a
// memory-resident mask is not what gives retail's operand order either. Body unchanged.
// M3 lane 8 r257 (reduced-image screen with 0xb58c0/0x196780, both MATCH each run; control 23). Operand-rank view of
// the change block's OR on a plain present, last sort: the two operands are plain symbols, the saved mask with its own
// number (4, or 5 with present defined first) and a 16-bit copy of present numbered where the OR statement stands (15,
// or 14), after the loop's locals; a higher number sorts first and becomes the destination, so the mask would need a
// number above the copy's although it is read at entry. Every way of reaching present's low word makes that same late
// copy, and every way of reaching the mask folds back to the entry symbol. Forms, all with a plain present, 63 at 384
// B each (present takes EDI over the whole function and `or edi, <mask>` is formed in it): present defined first with
// the store as `old_team_mask | *(word *)&present_teams`; that with present at its usual place; present first with
// `old_team_mask |= *(word *)&present_teams;` then stored; present as a two-view record (`all` / `low`) defined
// first, the OR on `low`, one statement or in place; the mask read through a file-local inline getter of the field
// pointer, with present first or at its usual place; the store inside a file-local inline helper taking (field, mask,
// teams) or (teams, mask, field). Body unchanged.
// @retail 0x158140
void function_158140(void)
{
	s_game_engine_globals *globals = function_xaee93d();
	dword old_playing_teams = globals->playing_teams;
	word *team_mask = &globals->team_mask;
	word old_team_mask = *team_mask;
	dword playing_teams = 0;
	volatile dword present_teams = 0;
	s_record_pool_iterator iterator;
	s_engine_player *player;

	iterator.data = g_4e8c24;
	iterator.index = NONE;
	while ((player = (s_engine_player *)data_iterator_next_inlined(&iterator)) != 0)
	{
		long team = player->team;

		if (team != NONE)
		{
			present_teams |= 1 << team;
			if (!(player->flags & 2))
			{
				playing_teams |= 1 << player->team;
			}
		}
	}
	if (playing_teams != old_playing_teams || present_teams != old_team_mask)
	{
		dword added_teams = ~old_playing_teams & playing_teams;
		long team;

		globals->playing_teams = (word)playing_teams;
		dword updated_team_mask = old_team_mask | (word)present_teams;
		*team_mask = (word)updated_team_mask;
		if (game_engine_get() && globals->index24 != NONE)
		{
			function_b58c0(globals->index24, 1);
		}
		function_196780();
		for (team = 0; team < 8; team++)
		{
			if (added_teams & (1 << team))
			{
				input_counter_set_inlined(team, NONE, 0, 1);
			}
		}
	}
}

// @retail 0x1584c0
void function_1584c0(long index)
{
	long player_index = NONE;

	if (index != NONE)
	{
		player_index = g_4e8c20->entries[index];
	}
	function_xaee93d()->timers[index] = 1.0f;
	function_xaee93d()->timer_flags |= 1 << index;
	if (player_index != NONE)
	{
		((s_engine_player *)g_4e8c24->data)[player_index & 0xffff].value170 = engine_options()->value1bc;
	}
}

// @retail 0x1587b0
long function_1587b0(long player_index)
{
	long result = 0;
	s_statborg *statborg = game_engine_statborg_inline();

	if (statborg)
	{
		result = statborg->players[player_index & 0xffff].score;
	}
	return result;
}

// @retail 0x1587f0
long function_1587f0(long team)
{
	long result = NONE;

	if (game_engine_statborg_inline() && function_x340af0() && game_engine_team_is_active(team))
	{
		result = game_engine_get_statborg()->teams[team].score;
	}
	return result;
}

// @retail 0x158850
void function_158850(long *type, long *count)
{
	if (engine_options()->value190)
	{
		*type = 2;
		short number = function_xaee93d()->value_e0;
		*count = number > 0 ? number : 0;
	}
	else
	{
		*type = 1;
		short number = function_xaee93d()->value_e0;
		*count = number > 0 ? number : 0;
	}
}

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : ((x) > (hi) ? (hi) : (x)))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define FLOOR(n, floor) ((n) < (floor) ? (floor) : (n))

/* the juggernauts (juggernaut.cpp) */
struct s_juggernaut_globals
{
	word players;
	word teams;
};

extern s_juggernaut_globals *g_510c9c;

bool juggernaut_is(short player_index);
bool function_15db30(long player_index);
long function_c8f60(long unit_index, short seat_index);

static inline s_engine_player *engine_player_get(long player_index)
{
	return (s_engine_player *)g_4e8c24->data + (player_index & 0xffff);
}

static inline bool engine_team_is_active(long team)
{
	bool result = false;

	if (function_x340af0() && team >= 0 && team < 8)
	{
		result = (function_xaee93d()->team_mask & (1 << team)) != 0;
	}
	return result;
}

// @retail 0x1588b0
real function_1588b0(long player_index, long type)
{
	player_index &= 0xffff;
	long index = player_index;
	s_engine_player *player = (s_engine_player *)g_4e8c24->data + index;
	real result = 1.0f;

	switch (type)
	{
	case 2:
		if (g_4e6948->mode_180 == 7 && juggernaut_is((short)player_index))
		{
			if (g_4e6948->flags22c & 2)
			{
				result = 3.0f;
			}
			else
			{
				switch (engine_options()->value1c4)
				{
				case 0:
					result = 1.0f;
					break;
				case 1:
					result = 0.0f;
					break;
				case 2:
					result = 1.0f;
					break;
				}
			}
		}
		else
		{
			switch (engine_options()->value1c4)
			{
			case 0:
				result = 1.0f;
				break;
			case 1:
				result = 0.0f;
				break;
			case 2:
				result = 3.0f;
				break;
			}
		}
		switch (player->value_c1)
		{
		case 0:
			result *= 1.0f;
			break;
		case 1:
			result *= 0.75f;
			break;
		case 2:
			result *= 0.5f;
			break;
		case 3:
			result *= 0.25f;
			break;
		}
		break;
	}
	return result;
}

static inline bool team_designator_is_assigned(long index)
{
	bool result = false;

	if (index >= 0 && index < 9)
	{
		result = (function_xaee93d()->assigned_teams & (1 << index)) != 0;
	}
	return result;
}

// @retail 0x158990
short function_158990(long team)
{
	long i;

	for (i = 0; i < 9; i++)
	{
		if (team_designator_is_assigned(i) && function_xaee93d()->team_designators[i] == team)
		{
			break;
		}
	}
	if (i == 9)
	{
		i = NONE;
	}
	return i;
}

// @retail 0x158a50
bool function_158a50(long player_index)
{
	s_engine_player *player = engine_player_get(player_index);
	word flags = player->flags;
	bool result = false;

	if ((flags & 1) && !(flags & 2) && player->team != NONE)
	{
		if (player->unit_index != NONE)
			result = true;
		else if (!(flags & 0x4000) && !function_15db30(player_index))
			result = true;
	}
	return result;
}

// @retail 0x158ab0
long function_158ab0(void)
{
	long count = 0;

	if (function_x340af0())
	{
		for (long team = 0; team < 8; team++)
		{
			if (engine_team_is_active(team))
			{
				count++;
			}
		}
	}
	else
	{
		s_record_pool_iterator iterator;

		iterator.data = g_4e8c24;
		iterator.index = NONE;
		while (data_iterator_next_inlined(&iterator))
		{
			count++;
		}
	}
	return count;
}

/* data_datum_iterator_next (data_iterator.cpp), which retail inlines here */
static inline bool data_datum_iterator_next_inlined(s_data_datum_iterator *iterator)
{
	s_record_pool *data = iterator->data;
	long index = data_next_absolute_index_inlined(data, iterator->index + 1);
	byte *datum;

	if (index != NONE)
	{
		datum = data->data + data->size * index;
		iterator->index = index;
		iterator->datum_index = (*(short *)datum << 16) | index;
	}
	else
	{
		iterator->index = data->maximum_count;
		iterator->datum_index = NONE;
		datum = 0;
	}
	iterator->datum = datum;
	return datum != 0;
}

// @retail 0x158c00
void function_158c00(long *player_index, long *active_count, long *team_count)
{
	dword field_c_2 = 0;
	dword teams = 0;
	long teams_counted = 0;
	long active_counted = 0;
	s_data_datum_iterator iterator;

	iterator.data = g_4e8c24;
	iterator.index = NONE;
	while (data_datum_iterator_next_inlined(&iterator))
	{
		s_engine_player *player = (s_engine_player *)iterator.datum;
		long team = player->team;
		long datum_index = iterator.datum_index;

		if (!(player->flags & 2) && team >= 0 && team < 16 && team != NONE)
		{
			dword bit = 1 << team;

			if (!(teams & bit))
			{
				teams |= bit;
				teams_counted++;
			}
			if (function_158a50(datum_index) || !(*(byte const volatile *)&player->flags & 3))
			{
				*player_index = datum_index;
				if (!(field_c_2 & bit))
				{
					field_c_2 |= bit;
					active_counted++;
				}
			}
		}
	}
	if (team_count)
	{
		*team_count = teams_counted;
	}
	if (active_count)
	{
		*active_count = active_counted;
	}
}

// @retail 0x158e20
void function_158e20(void)
{
	s_engine_player_iterator iterator;
	long count = 0;

	iterator.data = g_4e8c24;
	iterator.absolute_index = NONE;
	iterator.index = NONE;
	while (player_iterator_next((long *)&iterator))
	{
		count++;
	}
	if (count > 6)
	{
		function_xaee93d()->flags |= 2;
	}
	if (count >= 5)
	{
		function_xaee93d()->flags |= 4;
	}
	if (count >= 9)
	{
		function_xaee93d()->flags |= 8;
	}
}

/* the object header data's view of a unit (g_4e0300) */
struct s_engine_unit_header
{
	byte unknown00[8];
	long *object;
};

struct s_engine_unit_definition
{
	byte unknown00[0x1c8];
	long seat_count;
};

// @retail 0x158ff0
bool function_158ff0(long unit_index)
{
	long *unit = ((s_engine_unit_header *)g_4e0300->data)[unit_index & 0xffff].object;
	s_engine_unit_definition *definition = (s_engine_unit_definition *)g_4e3b44[*unit & 0xffff].bytes;
	long seat_count = definition->seat_count;
	long seat;

	for (seat = 0; seat < seat_count; seat++)
	{
		if (function_c8f60(unit_index, (short)seat) != NONE)
		{
			break;
		}
	}
	return seat != seat_count;
}

static inline real local_player_fraction(long local_index)
{
	real fraction = (real)g_4e9af0.timers[local_index] * g_510c54->rate * 4.0f;

	return PIN(fraction, 0.0f, 1.0f);
}

// @retail 0x159170
bool function_159170(long player_index)
{
	bool result = true;

	if (game_engine_get())
	{
		if (local_player_fraction(engine_player_get(player_index)->local_index) >= 1.0f)
		{
			result = false;
		}
	}
	return result;
}

// @retail 0x1591e0
real function_1591e0(long local_index)
{
	real result = 1.0f;

	if (game_engine_get())
	{
		result = 1.0f - local_player_fraction(local_index);
	}
	return result;
}


// score 14 (was 14): retail compares the timer as a float with SSE: it loads
// 1.0f into xmm1, copies it as the default and always runs comiss, even when
// g_4b9ed8 is NONE. Our build folds the NONE path past the comparison in
// every form. A float timer and 1.0f select SSE, but the shorter folded
// sequence shifts the rest of the function (score 31); the double form's x87
// sequence keeps it aligned (14), so it stays. A conditional expression, an
// inline function, a 1.0f local and const or mutable references to the timer
// or the constant all fold the same way; the 600 s permutation run found no
// match.
// @retail 0x159610
bool function_159610(void)
{
	bool result = false;

	if (game_engine_get())
	{
		real timer = 1.0f;

		if (g_4b9ed8 != NONE)
		{
			timer = function_xaee93d()->timers[g_4b9ed8];
		}

		long local_user = g_4b9ed8;

		if (timer >= 1.0f)
		{
			long player_index = NONE;

			if (local_user != NONE)
			{
				player_index = g_4e8c20->entries[local_user];
			}
			result = true;
			if (player_index != NONE && engine_player_get(player_index)->unit_index != NONE)
				result = false;
		}
	}
	return result;
}

static inline bool game_engine_respawn_flag()
{
	bool result = false;
	long mode = g_4e6948->mode_180;

	if (mode == 1 || mode == 9)
	{
		result = !g_4e6948->flags22c_bits.bit4;
	}
	else if (mode == 3)
	{
		result = !g_4e6948->flags22c_bits.bit0;
	}
	return result;
}

// @retail 0x159d40
bool function_159d40(void)
{
	return game_engine_respawn_flag();
}

// @retail 0x159d80
bool function_159d80(void)
{
	return !game_engine_respawn_flag();
}

// @retail 0x159dd0
bool function_159dd0(long player_index)
{
	bool result = false;

	if (game_engine_get() && g_4e6948->mode_180 == 7 && juggernaut_is((short)player_index) && (g_4e6948->flags22c & 0x20))
	{
		result = true;
	}
	return result;
}

// @retail 0x15dea0
bool function_15dea0(void)
{
	return game_engine_get() ? true : false;
}

// @retail 0x15fe50
void function_15fe50(long value)
{
	if (g_4e6948->mode != 4)
	{
		function_xaee93d()->value_c04 = value;
	}
}

// @retail 0x15ff50
bool function_15ff50(long a, long b)
{
	bool result = false;
	c_engine_peer *engine = game_engine_get();

	if (engine)
	{
		result = engine->p35(a, b);
	}
	return result;
}

// @retail 0x15fef0
bool function_15fef0(long player_index)
{
	bool result = true;

	if (game_engine_get())
	{
		if (g_4e6948->mode_180 == 7 && juggernaut_is((short)player_index))
		{
			result = g_4e6948->flags22c_bits.bit0;
		}
		else
		{
			result = g_4e6948->flags184.bit1;
		}
	}
	return result;
}

/* the multiplayer globals tag (g_4e034c->index): the tag references the
   engine picks its default equipment from (each reference's index at +4) */
struct s_tag_reference
{
	dword group_tag;
	long index;
};

struct s_multiplayer_equipment
{
	s_tag_reference references[12];
};

struct s_multiplayer_globals_data
{
	byte unknown00[0x74];
	s_multiplayer_equipment *equipment;
	byte unknown78[4];
	s_tag_reference *objects7c;
	byte unknown80[4];
	s_tag_reference *objects84;
};

struct s_multiplayer_globals_tag
{
	byte unknown00[0xc];
	s_multiplayer_globals_data *data;
};

static inline s_multiplayer_globals_data *multiplayer_globals_data()
{
	return ((s_multiplayer_globals_tag *)g_4e3b44[g_4e034c->index & 0xffff].bytes)->data;
}

static inline char random_option(short range)
{
	return (char)(random_index((dword *)&g_4e7408->unknown0, range) + 1);
}

/* the engine's netgame entries, with the chooser of their default equipment
   (the choosers ignore this) */
class c_engine_equipment
{
public:
	long choose_15a140(long default_value, char option, long *name);
	long choose_15a250(long default_value, char option, long *name);
	long choose_15a310(long default_value, char option, long *name);
	long choose_15a3d0(long default_value, char option, long *name);
	long choose(long default_value, long *name, char kind);
	void release_entry(long object_index, long index);

	s_netgame_entry_state entries[100];
};

// @retail 0x15a140
long c_engine_equipment::choose_15a140(long default_value, char option, long *name)
{
	long result = default_value;
	s_multiplayer_globals_data *data = multiplayer_globals_data();

	switch (option)
	{
	case 1:
		result = data->equipment->references[0].index;
		*name = 0;
		break;
	case 2:
		result = data->equipment->references[0].index;
		*name = 0x5000694;
		break;
	case 3:
		result = data->equipment->references[1].index;
		*name = 0;
		break;
	case 4:
		result = data->equipment->references[6].index;
		*name = 0;
		break;
	case 5:
		result = data->equipment->references[5].index;
		*name = 0;
		break;
	case 6:
		do
		{
			result = choose_15a140(default_value, random_option(5), name);
		}
		while (result == NONE);
		break;
	case 7:
		result = NONE;
		break;
	}
	return result;
}

// @retail 0x15a250
long c_engine_equipment::choose_15a250(long default_value, char option, long *name)
{
	long result = default_value;
	s_multiplayer_globals_data *data = multiplayer_globals_data();

	switch (option)
	{
	case 1:
		result = data->equipment->references[2].index;
		*name = 0xb00078b;
		break;
	case 2:
		result = data->equipment->references[3].index;
		*name = 0xb00078b;
		break;
	case 3:
		do
		{
			result = choose_15a250(default_value, random_option(2), name);
		}
		while (result == NONE);
		break;
	case 4:
		result = NONE;
		break;
	}
	return result;
}

// @retail 0x15a310
long c_engine_equipment::choose_15a310(long default_value, char option, long *name)
{
	long result = default_value;
	s_multiplayer_globals_data *data = multiplayer_globals_data();

	switch (option)
	{
	case 1:
		result = data->equipment->references[4].index;
		*name = 0;
		break;
	case 2:
		result = data->equipment->references[4].index;
		*name = 0;
		break;
	case 3:
		do
		{
			result = choose_15a310(default_value, random_option(2), name);
		}
		while (result == NONE);
		break;
	case 4:
		result = NONE;
		break;
	}
	return result;
}

// @retail 0x15a3d0
long c_engine_equipment::choose_15a3d0(long default_value, char option, long *name)
{
	long result = default_value;
	s_multiplayer_globals_data *data = multiplayer_globals_data();

	switch (option)
	{
	case 1:
		result = data->equipment->references[7].index;
		*name = 0;
		break;
	case 2:
		result = data->equipment->references[9].index;
		*name = 0;
		break;
	case 3:
		result = data->equipment->references[8].index;
		*name = 0;
		break;
	case 4:
		result = data->equipment->references[10].index;
		*name = 0;
		break;
	case 5:
		do
		{
			result = choose_15a3d0(default_value, random_option(4), name);
		}
		while (result == NONE);
		break;
	case 6:
		result = NONE;
		break;
	}
	return result;
}

/* the game options' equipment choices (+0x209..+0x20f) */
struct s_options_equipment
{
	byte unknown00[0x209];
	char options[7];
};

// @retail 0x15a4d0
long c_engine_equipment::choose(long default_value, long *name, char kind)
{
	switch (kind)
	{
	case 1:
		return choose_15a140(default_value, ((s_options_equipment *)g_4e6948)->options[0], name);
	case 2:
		return choose_15a140(default_value, ((s_options_equipment *)g_4e6948)->options[1], name);
	case 3:
		return choose_15a250(default_value, ((s_options_equipment *)g_4e6948)->options[2], name);
	case 4:
		return choose_15a310(default_value, ((s_options_equipment *)g_4e6948)->options[3], name);
	case 5:
		return choose_15a250(default_value, ((s_options_equipment *)g_4e6948)->options[4], name);
	case 6:
		return choose_15a3d0(default_value, ((s_options_equipment *)g_4e6948)->options[5], name);
	case 7:
		return choose_15a3d0(default_value, ((s_options_equipment *)g_4e6948)->options[6], name);
	default:
		__assume(0);
	}
}

// @retail 0x15a5b0
long function_15a5b0(long tag_index)
{
	s_multiplayer_globals_data *data = multiplayer_globals_data();

	if (tag_index == data->objects7c[0].index && !TEST_FIELD_BIT(engine_options()->flags_bit10) ||
		tag_index == data->objects7c[1].index && !TEST_FIELD_BIT(engine_options()->flags_bit10) ||
		tag_index == data->objects84[0].index && !TEST_FIELD_BIT(engine_options()->flags_bit9) ||
		tag_index == data->objects84[1].index && (!TEST_FIELD_BIT(engine_options()->flags_bit8) || engine_options()->value1c4 == 1))
	{
		return NONE;
	}
	return tag_index;
}

/* the objects (g_4e0300) as the game engine sees them */
struct s_engine_object
{
	long definition_index;
	byte unknown04[0x30 - 4];
	point3f position;
	byte unknown3c[0xaa - 0x3c];
	byte type;
	byte unknownab[0xaf - 0xab];
	char netgame_entry;
	byte unknownb0[0xd4 - 0xb0];
	long simulation_index;
	byte unknownd8[0x10a - 0xd8];
	word : 2;
	word flag10a_bit2 : 1;
	word : 13;
	byte unknown10c[0x12c - 0x10c];
	word flag12c_bit0 : 1;
	word flag12c_bit1 : 1;
	word : 14;
	byte unknown12e[0x13c - 0x12e];
	long value13c;
	byte unknown140[0x150 - 0x140];
	long value150;
	long value154;
	byte unknown158[0x16c - 0x158];
	union
	{
		byte flags16c;
		struct
		{
			word flag16c_bit0_5 : 6;
			word flag16c_bit6 : 1;
			word flag16c_bit7 : 1;
		};
	};
	byte unknown16e[0x17e - 0x16e];
	short value17e;
};

struct s_engine_object_header
{
	byte unknown00[8];
	s_engine_object *object;
};

static inline s_engine_object *engine_object_get(long object_index)
{
	return ((s_engine_object_header *)g_4e0300->data)[object_index & 0xffff].object;
}

/* marks an object's simulation entity dirty */
static inline void engine_object_mark_dirty(long object_index, dword mask)
{
	s_engine_object *object = engine_object_get(object_index);

	if (object->simulation_index != NONE)
	{
		function_b58c0(object->simulation_index, mask);
	}
}

static inline s_game_engine_object_entry *game_engine_object_entry(long object_index)
{
	s_game_engine_globals *globals = function_xaee93d();
	s_game_engine_object_entry *result = 0;

	for (long i = 0; i < globals->object_count; i++)
	{
		if (globals->objects[i].object_index == object_index)
		{
			result = &globals->objects[i];
		}
	}
	return result;
}

/* the scenario's netgame equipment (g_4e0350 + 0x124, 0x90 bytes each) */
struct s_scenario_netgame_equipment
{
	byte unknown00[0xe];
	short spawn_time;
	byte unknown10[0x58 - 0x10];
	dword group_tag;
	long tag_index;
	byte unknown60[0x90 - 0x60];
};

struct s_scenario_netgame_equipment_view
{
	byte unknown00[0x124];
	s_scenario_netgame_equipment *equipment;
};

struct s_item_collection
{
	byte unknown00[8];
	short spawn_time;
};

// @retail 0x15ac50
long function_15ac50(long index)
{
	s_scenario_netgame_equipment *equipment = &((s_scenario_netgame_equipment_view *)g_4e0350)->equipment[index];
	real seconds = 30.0f;
	if (equipment->spawn_time)
	{
		seconds = (real)equipment->spawn_time;
	}
	else if ((equipment->group_tag == 'itmc' || equipment->group_tag == 'vehc') && equipment->tag_index != NONE)
	{
		s_item_collection *collection = (s_item_collection *)g_4e3b44[equipment->tag_index & 0xffff].bytes;
		if (collection->spawn_time)
			seconds = (real)collection->spawn_time;
	}
	return real_to_long(seconds);
}

// @retail 0x15b1e0
void c_engine_equipment::release_entry(long object_index, long index)
{
	s_engine_object *object = (((s_engine_object_header *)g_4e0300->data) + (object_index & 0xffff))->object;

	if (g_4e6948->mode != 4)
	{
		entries[index].index = NONE;
	}
	object->netgame_entry = NONE;
}

// @retail 0x15b220
void function_15b220(long object_index, long index)
{
	s_engine_object *object = engine_object_get(object_index);

	if (g_4e6948->mode != 4)
	{
		function_xaee93d()->netgame_entries[*(long const volatile *)&index].index = NONE;
	}
	object->netgame_entry = NONE;
}

void function_1967d0(long a, long c, long b, long delta);

// @retail 0x15b930
void function_15b930(long player_index, bool by_team, long counter, long delta)
{
	long index = player_index & 0xffff;
	long const *counter_reference = &counter;
	long const *delta_reference = &delta;
	long team;

	if (by_team)
	{
		team = ((s_engine_player *)g_4e8c24->data)[index].team;
	}
	else
	{
		team = NONE;
	}
	function_1967d0(index, team, *counter_reference, *delta_reference);
}

long function_196ef0(byte code);
void function_196e60(long b, long a, long c, long delta);

/* the identifier of the next player mark */
short g_47ff84 = 42;

// @retail 0x15cca0
short function_15cca0(long player_index, byte code)
{
	short result = NONE;

	if (game_engine_get() && player_index != NONE)
	{
		long maximum_age = g_510c54->field_2_3 * 60;
		s_engine_player *player = engine_player_get(player_index);
		long slot = 0;
		long oldest_age = 0;
		long i;

		for (i = 0; i < 8; i++)
		{
			s_engine_player_mark *mark = &player->marks[i];
			long age = g_510c54->game_time - mark->time;

			if (mark->identifier == NONE || age > maximum_age)
			{
				slot = i;
				break;
			}
			if (age > oldest_age)
			{
				slot = i;
				oldest_age = age;
			}
		}
		long time = g_510c54->game_time;
		result = g_47ff84++;
		player->marks[slot].identifier = result;
		player->marks[slot].code = code;
		player->marks[slot].time = time;
		function_196e60(player_index & 0xffff, 4, function_196ef0(code), 1);
	}
	return result;
}

static inline bool game_engine_teams_friendly(short team, short other_team)
{
    bool result = false;
    c_engine_peer *engine = game_engine_get();

    if (engine)
    {
        result = engine->p27(team, other_team);
    }
    return result;
}

// @retail 0x15cd90
void function_15cd90(long player_index, short identifier, long other_player_index)
{
	s_engine_player *player = (s_engine_player *)datum_get_inlined(g_4e8c24, player_index);

	if (identifier != NONE && player && game_engine_get())
	{
		if (game_engine_teams_friendly(engine_player_get(other_player_index)->team, player->team))
		{
			for (long i = 0; i < 8; i++)
			{
				s_engine_player_mark *mark = &player->marks[i];

				if (mark->identifier == identifier)
				{
					function_196e60(player_index & 0xffff, 5, function_196ef0(mark->code), 1);
					mark->identifier = NONE;
				}
			}
		}
	}
}

// @retail 0x15db80
bool function_15db80(long team)
{
	bool result = false;

	if (function_x340af0() && g_4e6948->value1b8 > 0)
	{
		s_engine_player_iterator iterator;

		result = true;
		iterator.data = g_4e8c24;
		iterator.absolute_index = NONE;
		iterator.index = NONE;
		while (player_iterator_next((long *)&iterator))
		{
			s_engine_player *player = iterator.player;

			if (player->team == team && (player->unit_index != NONE || player->value1ac != 0))
			{
				result = false;
				break;
			}
		}
	}
	return result;
}

static inline void game_engine_player_mark_dirty(short absolute_index, dword mask)
{
	if (game_engine_get())
	{
		long index = function_xaee93d()->slots[absolute_index];

		if (index != NONE)
		{
			function_b58c0(index, mask);
		}
	}
}

void function_196470(void);

// @retail 0x158000
void function_158000(long previous_index, long player_index)
{
	c_engine_peer *engine = game_engine_get();

	if (engine)
	{
		long absolute_index = player_index & 0xffff;

		engine->p9(previous_index, player_index);
		game_engine_player_mark_dirty((short)previous_index, 0x7ff);
		game_engine_player_mark_dirty((short)absolute_index, 0x7ff);
		function_196470();
	}
}

// @retail 0x152140
void function_152140(long player_index)
{
	if (g_4e6948->mode != 4)
	{
		s_engine_player *player = engine_player_get(player_index);
		player->flags |= 0x800;
		real ticks = (real)g_510c54->field_2_3 * 2.0f;
		long rounded_ticks;

		__asm
		{
			fld ticks
			fistp rounded_ticks
		}
		player->value180 = (short)rounded_ticks;
		game_engine_player_mark_dirty((short)player_index, 0x100);
	}
}

// @retail 0x15dc40
void function_15dc40(void)
{
	s_engine_player_iterator iterator;

	iterator.data = g_4e8c24;
	iterator.absolute_index = NONE;
	iterator.index = NONE;
	while (player_iterator_next((long *)&iterator))
	{
		long absolute_index = iterator.index & 0xffff;

		iterator.player->value164 = 0;
		function_xaee93d()->players[absolute_index].value0 = 0;
		game_engine_player_mark_dirty((short)absolute_index, 1);
	}
}

// @retail 0x15e300
void function_15e300(long object_index)
{
	if (game_engine_get())
	{
		s_game_engine_object_entry *entry = game_engine_object_entry(object_index);

		if (entry->other_index != NONE)
		{
			entry->value0c = engine_object_get(entry->other_index)->value13c;
		}
	}
}

// @retail 0x15e250
void function_15e250(long object_index, long other_index)
{
	if (game_engine_get())
	{
		s_engine_object *object = engine_object_get(object_index);
		s_engine_object *other = engine_object_get(other_index);
		s_game_engine_object_entry *entry = game_engine_object_entry(object_index);

		entry->other_index = other_index;
		entry->value0c = other->value13c;
		object->flags16c |= 0x80;
		game_engine_get()->p23(object_index, other_index);
	}
}

// @retail 0x15e460
void function_15e460(long object_index, long value)
{
	s_engine_object *object = engine_object_get(object_index);
	s_game_engine_object_entry *entry = game_engine_object_entry(object_index);

	object->flag16c_bit7 = false;
	entry->other_index = NONE;
	entry->value0c = NONE;
	game_engine_get()->p24(object_index, value);
}

// Matched in a full build with stand-in SDK headers (was 26): the option compare is written in each arm (juggernaut
// arm and the other modes) instead of once after them.
// Before:
// score 26 (was 26): retail keeps one in EDX and saves ESI/EDI; ours keeps
// false in BL and one in EAX. False result after both guards 29, after engine
// guard 27, after player guard 28; narrowed scope with options record reference
// 29, mode field reference 29, flags field reference 29, final option reference
// 29, both record and final option references 29.
// True-first if/else with the compare in the else arm reproduces retail's branch
// skeleton (compare block out of line, setne al) 30; the same with no assignment
// on the special arm enregisters the one (shared by the shift and the compare)
// but in EAX with the options in EDX 32; the options record read before the
// guard moves the engine lookup to ESI/EDI (retail's) yet keeps one in EAX 29;
// that plus the assignment on the special arm 29; the special arm as an early
// return 30; a single || chain return 31. A permutation run's cold scratch
// build outran its timeout before searching. Result true first with the special
// arm returning true 30, returning result 30, setting true in an if/else 30;
// three returns 30; the compare returned under the negated special case 30;
// one guard with the negated special case 32. Compile-only screens (~110 forms,
// exact against ours): result types bool/byte/char/long/int/short/dword, bool or
// byte return, options local first/second/in the guard, all reads through
// engine_options(), a split result: none holds the one apart from the result.
// b13G (11-17) walk against retail, fast build on r846: no logic difference (jcc senses, 0x180/0x22c/0x1c4 fields,
// the juggernaut_is bit test inlined as in retail, no unconditional false anywhere in retail). The 26 is the register
// plan only: retail loads the one into EDX at 0x15eb37 and copies it to AL at 0x15eb3c and 0x15eb6e, before the first
// `je`, and keeps the engine in EDI; ours emits `mov al, 1` or `xor bl, bl` there. Re-measured on r846 with the same
// scores as above: single || chain assigned to a true-first result 31; true-first with the special arm negated 32;
// nested ternary return 31; three early returns 30; a local engine pointer with true-first 30; a `long one = 1`
// local compared against 30, and a long result reused as the comparand (103 bytes) 39: no form makes the early
// `mov edx, 1` appear ahead of the first branch.
// M3 lane 9 r142 (fast; a one-file compile-only screen of this body reproduces the fast build's code line for line,
// ~500 forms screened): matched 0x15b2f0 (src/unknown_15b2f0.cpp) is the only other retail body with `mov edx, 1` ...
// `mov al, dl`: a false-started result and three uses of 1 after its first test. Here retail's four uses (the
// entry-path true, the special-case true, the shift base and the compare) share EDX from the entry block, with the
// options record in EAX; every true-first form instead substitutes the result variable itself (EAX) for the shift
// base and the compare, with the options in EDX. New: an uninitialised result set in an if / else-if / else chain 33;
// `result = special || compare` under the guard with true in the else 33; one `||` guard for both trues with the
// compare in the else 33; true-first with `return result` for the guard and the special case and the compare
// returned 30; the options pointer declared first (re-measured) 29. Compile-only grid (no fit): five options
// spellings x eight arm shapes x two compare spellings x bool/char/byte/long result x declaration order.
// Round 636: EDX one and ESI/EDI saves still differ. Option first in the existing branch chain 27,
// as the gate for the role result 29, as a short-circuit return 30, as a restriction conjunction 40;
// flag before role 30, with role result 30, with the option gate 36; option-first assignment 31.
// @retail 0x15eb20
bool function_15eb20(long player_index)
{
	bool result = true;
	if (game_engine_get() && player_index != NONE)
	{
		if (g_4e6948->mode_180 == 7)
		{
			if (juggernaut_is((short)player_index) && (g_4e6948->flags22c & 2))
				result = true;
			else
				result = engine_options()->value1c4 != 1;
		}
		else
			result = engine_options()->value1c4 != 1;
	}
	return result;
}

/* the multiplayer globals' block at +0x68 (8 bytes per element, a tag index at +4) */
struct s_multiplayer_globals_blocks
{
	byte unknown00[0x68];
	long count;
	s_tag_reference *elements;
};

// @retail 0x15eb80
long function_15eb80(long tag_index)
{
	s_multiplayer_globals_blocks *data = (s_multiplayer_globals_blocks *)multiplayer_globals_data();
	long result = NONE;

	if (data->count > 0)
	{
		for (long i = 0; i < data->count; i++)
		{
			if (tag_index == data->elements[i].index)
			{
				result = i;
				break;
			}
		}
	}
	return result;
}

// @retail 0x1595d0
void function_1595d0(void)
{
	if (g_4b9ed8 != NONE)
	{
		long player_index = g_4e8c20->entries[g_4b9ed8];

		if (player_index != NONE)
		{
			c_engine_peer *engine = game_engine_get();

			if (engine)
			{
				engine->p13(player_index);
			}
		}
	}
}

// @retail 0x15ea50
void function_15ea50(long player_index)
{
	c_engine_peer *engine = game_engine_get();

	if (engine && player_index != NONE)
	{
		engine->p14(player_index);
	}
}

/* the weapon definitions (the type at +0x290) */
struct s_engine_weapon_definition
{
	byte unknown00[0x290];
	short value290;
};

// @retail 0x15e8e0
void function_15e8e0(long object_index, long value)
{
	c_engine_peer *engine = game_engine_get();

	if (engine)
	{
		s_engine_object *object = engine_object_get(object_index);

		if ((1 << object->type) & 4)
		{
			if (((s_engine_weapon_definition *)g_4e3b44[object->definition_index & 0xffff].bytes)->value290)
			{
				engine->p17(value, object_index);
			}
			else
			{
				object->value150 = g_510c54->game_time;
			}
		}
	}
}

// @retail 0x15e050
void function_15e050(long object_index, short value)
{
	s_game_engine_globals *globals = function_xaee93d();

	if (g_55e4d0[globals->engine_index])
	{
		s_engine_object *object = engine_object_get(object_index);
		long count = globals->object_count;

		if (count < sizeof(globals->objects) / sizeof(globals->objects[0]))
		{
			s_game_engine_object_entry *entry;

			globals->object_count = count + 1;
			object->flag16c_bit6 = true;
			entry = &globals->objects[count];
			object->value17e = value;
			engine_object_mark_dirty(object_index, 0x1000);
			entry->value04 = value;
			entry->object_index = object_index;
			entry->other_index = NONE;
			entry->value0c = NONE;
			g_55e4d0[globals->engine_index]->p21(object_index);
			if (object->value154 != NONE)
			{
				function_15e250(object_index, object->value154);
			}
		}
	}
}

// @retail 0x15e130
void function_15e130(long object_index)
{
	if (game_engine_get())
	{
		s_engine_object *object = engine_object_get(object_index);
		s_game_engine_object_entry *entry = game_engine_object_entry(object_index);
		long index;

		if (entry->other_index != NONE)
		{
			function_15e460(object_index, object->value154);
		}
		game_engine_get()->p22(object_index);
		object->flag16c_bit6 = false;
		object->value17e = NONE;
		engine_object_mark_dirty(object_index, 0x1000);
		index = entry - function_xaee93d()->objects;
		if (index < function_xaee93d()->object_count - 1)
		{
			function_xaee93d()->objects[index] = function_xaee93d()->objects[function_xaee93d()->object_count - 1];
		}
		function_xaee93d()->object_count--;
	}
}

void __stdcall function_b8540(long a);

// @retail 0x15e4d0
void function_15e4d0(void)
{
	s_game_engine_globals *globals = function_xaee93d();
	long objects[8];
	long count = 0;
	long i;

	for (i = 0; i < globals->object_count; i++)
	{
		objects[count++] = globals->objects[i].object_index;
	}
	for (i = 0; i < count; i++)
	{
		long object_index = objects[i];

		function_15e130(object_index);
		function_b8540(object_index);
	}
}

// @retail 0x15e7a0
void __stdcall function_15e7a0(long object_index)
{
	s_engine_object *object = engine_object_get(object_index);

	if (((1 << object->type) & 4) && TEST_FIELD_BIT(object->flag16c_bit6))
	{
		function_15e130(object_index);
	}
}

/* the object deletion callbacks: each is called with the index of an object
   being deleted */
void __stdcall function_bb880(long object_index);
void __stdcall function_c1670(long object_index);
void __stdcall function_1c9f30(long object_index);
void __stdcall function_152cf0(long object_index);
void __stdcall function_16651c(long object_index);
void __stdcall function_2095e0(long object_index);
void __stdcall function_17b3c0(long object_index);

void (__stdcall *g_468664[])(long object_index) =
{
	function_bb880,
	function_c1670,
	function_1c9f30,
	function_152cf0,
	function_16651c,
	function_15e7a0,
	function_2095e0,
	function_17b3c0,
};

// @retail 0x15ece0
void function_15ece0(void)
{
	if (g_4e6948->mode != 4)
	{
		s_game_time_globals *time = g_510c54;
		s_game_engine_globals *globals = function_xaee93d();

		if (time->game_time >= globals->update_time + time->field_2_3 * 3)
		{
			for (long i = 0; i < 16; i++)
			{
				game_engine_player_mark_dirty((short)i, 0x10);
			}
			globals->update_time = time->game_time;
		}
	}
}

// @retail 0x159460
void function_159460(long player_index, bool *leading, bool *tied)
{
	long absolute_index = player_index & 0xffff;
	s_engine_player *player = (s_engine_player *)g_4e8c24->data + absolute_index;
	bool is_tied = false;
	bool is_leading = true;

	if (function_x340af0())
	{
		long score = function_1587f0(player->team);

		for (long team = 0; team < 8; team++)
		{
			if (team != player->team && game_engine_team_is_active(team))
			{
				long difference = function_1587f0(team) - score;

				if (difference == 0)
				{
					is_tied = true;
				}
				else if (difference > 0)
				{
					is_leading = false;
					break;
				}
			}
		}
	}
	else
	{
		long score = function_1587b0(player_index);
		s_engine_player_iterator iterator;

		iterator.data = g_4e8c24;
		iterator.absolute_index = NONE;
		iterator.index = NONE;
		while (player_iterator_next((long *)&iterator))
		{
			if (iterator.index != player_index)
			{
				long difference = function_1587b0(iterator.index) - score;

				if (difference == 0)
				{
					is_tied = true;
				}
				if (difference > 0)
				{
					is_leading = false;
					break;
				}
			}
		}
	}
	if (is_leading)
	{
		*leading = true;
		*tied = is_tied;
	}
	else
	{
		*leading = false;
		*tied = false;
	}
}

#include "object_iterator.h"

// Re-binds every equipment object to its netgame entry, releasing the object the entry held before.
// @retail 0x15adb0
void function_15adb0(s_netgame_entry_state *entries)
{
	struct { s_engine_object *object; s_type_f1af8e iterator; } local;
	s_scenario_netgame_view *scenario = (s_scenario_netgame_view *)g_4e0350;

	function_15ace0(entries);
	function_bae80(&local.iterator, 0x1e, 0);
	while ((local.object = (s_engine_object *)function_baeb0(&local.iterator)) != 0)
	{
		long index = local.object->netgame_entry;

		if (index >= 0 && index < scenario->count)
		{
			if (entries[index].index != NONE)
			{
				((c_engine_equipment *)entries)->release_entry(entries[index].index, index);
			}
			entries[index].value04 = 0;
			entries[index].index = local.iterator.object_index;
		}
		else
		{
			local.object->netgame_entry = NONE;
		}
	}
}

bool function_15e020(short a, short b);

// @retail 0x15dec0
real function_15dec0(long player_index, long other_index)
{
	real result = 1.0f;

	if (game_engine_get() && player_index != other_index)
	{
		result = 1.0f;

		if (player_index != NONE)
		{
			switch (engine_player_get(player_index)->value_c1)
			{
			case 0:
				result *= 1.0f;
				break;
			case 1:
				result *= 0.75f;
				break;
			case 2:
				result *= 0.5f;
				break;
			case 3:
				result *= 0.25f;
				break;
			}
			if (other_index != NONE)
			{
				if (function_15ff50(player_index, 2))
				{
					result *= 1.5f;
				}
				if (function_15ff50(other_index, 3))
				{
					result *= 0.5f;
				}
				if (engine_player_get(other_index)->value194 > 0)
				{
					result *= 0.1f;
				}
				if (!TEST_FIELD_BIT(engine_options()->flags_bit7) && !function_15e020(engine_player_get(player_index)->team, engine_player_get(other_index)->team))
				{
					result = 0.0f;
				}
			}
		}
	}
	return result;
}

// @retail 0x15d6c0
void function_15d6c0(long player_index, long maximum, long minimum)
{
	s_engine_player *player = engine_player_get(player_index);
	s_engine_player_iterator iterator;

	iterator.data = g_4e8c24;
	iterator.absolute_index = NONE;
	iterator.index = NONE;
	while (player_iterator_next((long *)&iterator))
	{
		s_engine_player *other = iterator.player;

		if (other->value164 > 0 &&
			!game_engine_get()->p27(other->team, player->team) &&
			other->value164 >= minimum && other->value164 < maximum)
		{
			maximum = other->value164;
		}
	}
	player->value164 = maximum;
}

// @retail 0x15a090
long function_15a090(long type, long count, short const *types)
{
	long const *count_reference = &count;
	long result = NONE;
	long i;

	if (game_engine_get())
	{
		for (i = 0; i < *count_reference; i++)
		{
			short entry = types[i];
			bool match = entry == type;

			if ((type == 9 || type == 1) && (entry == 9 || entry == 1))
			{
				match = true;
			}
			if (entry == 12)
			{
				match |= true;
			}
			else if (entry == 13)
			{
				match |= type != 1 && type != 9;
			}
			else if (entry == 14)
			{
				match |= type != 1 && type != 9;
			}
			if (match)
			{
				result = i;
				break;
			}
		}
	}
	else
	{
		for (i = 0; i < *count_reference; i++)
		{
			if (types[i] == 0)
			{
				result = i;
				break;
			}
		}
	}
	return result;
}

// @retail 0x15ad30
void function_15ad30(s_netgame_entry_state *entries)
{
	if (g_4e6948->mode != 4)
	{
		s_scenario_netgame_view *scenario = (s_scenario_netgame_view *)g_4e0350;

		if (TEST_FIELD_BIT(engine_options()->flags_bit3) || function_xaee93d()->value6e == 0)
		{
			for (short i = 0; i < scenario->count; i++)
			{
				if (entries[i].index != NONE)
				{
					function_b8540(entries[i].index);
					entries[i].index = NONE;
				}
				entries[i].value04 = 1;
				entries[i].value06 = 0;
			}
		}
	}
}

void __stdcall function_15b650(long team, long delta);
void function_15b3a0(long player_or_team, bool value);

static __forceinline bool score_teams_enabled()
{
	bool result = false;

	if (game_engine_get())
	{
		result = TEST_FIELD_BIT(g_4e6948->flags184.bit0);
	}
	return result;
}

static __forceinline void add_clamped_score(short *score, short delta)
{
	*score = (short)PIN(*score + delta, -30000, 30000);
}

// @retail 0x15b7c0
bool function_15b7c0(long delta, long player_index)
{
	bool result = false;
	s_game_engine_globals *globals = function_xaee93d();

	if (game_engine_get() && globals->value6c == 1 &&
		(g_4e6948->mode == 4 || globals->value_c04 == 1) && player_index != NONE)
	{
		long index = player_index & 0xffff;
		s_engine_player *player = &((s_engine_player *)g_4e8c24->data)[index];
		add_clamped_score(&globals->statborg.players[index].score, (short)delta);
		if (game_engine_get() && globals->index28 != NONE)
		{
			function_b58c0(globals->index28, 1 << index);
		}
		result = true;
		if (score_teams_enabled() && player->team != NONE)
		{
			function_15b650(player->team, delta);
		}
		else if (!score_teams_enabled() && delta > 0 && g_4e6948->score_to_win &&
			globals->statborg.players[player_index & 0xffff].score >= g_4e6948->score_to_win)
		{
			function_15b3a0(player_index, 0);
		}
		function_xaee93d()->flags |= 0x20;
	}
	return result;
}

/* the unit fields used by a player's timed effects */
struct s_engine_unit_effect
{
	byte unknown00[0x134];
	union
	{
		dword flags134;
		struct
		{
			dword unknown134 : 3;
			dword flag3 : 1;
			dword flag4 : 1;
			dword : 27;
		};
	};
	byte unknown138[0x2b0 - 0x138];
	real value2b0;
	real value2b4;
	real value2b8;
};

static __forceinline s_engine_object *effect_object_get(long object_index)
{
	s_engine_object_header *headers = (s_engine_object_header *)g_4e0300->data;
	long index = object_index & 0xffff;
	return (headers + index)->object;
}

// @retail 0x152240
void function_152240(long player_index, short effect)
{
	short const *effect_reference = &effect;

	if (*effect_reference == 0)
	{
		long unit_index = engine_player_get(player_index)->unit_index;
		s_engine_unit_effect *unit = (s_engine_unit_effect *)effect_object_get(unit_index);

		unit->flag3 = true;
		unit->value2b8 = 0.25f;
		s_engine_object *object = effect_object_get(unit_index);
		if (object->simulation_index != NONE)
		{
			function_b58c0(object->simulation_index, 0x800000);
		}
	}
}

// @retail 0x1522b0
void function_1522b0(long player_index, short effect)
{
	if (effect == 0)
	{
		long unit_index = engine_player_get(player_index)->unit_index;
		s_engine_unit_effect *unit = (s_engine_unit_effect *)effect_object_get(unit_index);
		/* the same unit, looked up again for the second flag */
		s_engine_unit_effect *same_unit = (s_engine_unit_effect *)effect_object_get(unit_index);

		unit->flag3 = true;
		same_unit->flag4 = true;
		unit->value2b8 = 0.25f;
		s_engine_object *object = effect_object_get(unit_index);
		if (object->simulation_index != NONE)
		{
			function_b58c0(object->simulation_index, 0x800000);
		}
	}
}

void function_a7a30(long object_index, dword mask);

// @retail 0x15fe70
void function_15fe70(long player_index)
{
	if (player_index != NONE)
	{
		s_engine_player *player = engine_player_get(player_index);

		if (player->unit_index != NONE)
		{
			s_engine_unit_effect *unit = (s_engine_unit_effect *)engine_object_get(player->unit_index);

			if (TEST_FIELD_BIT(unit->flag3))
			{
				unit->value2b0 = unit->value2b0 > 0.5f ? 0.5f : unit->value2b0;
				function_a7a30(player->unit_index, 0x800000);
			}
		}
	}
}

void game_finish_countdown_start(void);

// @retail 0x15ba00
void function_15ba00(void)
{
	if (!g_4e6948->flag1128 && g_4e6948->mode != 4)
	{
		game_finish_countdown_start();
	}
}

void game_engine_format_time(long seconds, word *text);
word *function_1630e0(word *buffer, word const *format, ...);

__declspec(noinline) void function_159130(long value, word *text);

// @retail 0x159130
void function_159130(long value, word *text)
{
	switch (g_4e6948->mode_180)
	{
	case 3:
	case 4:
	case 8:
		game_engine_format_time(value, text);
		break;
	default:
		function_1630e0(text, (word const *)L"%d", value);
		break;
	}
}

long function_1ded60(void);
void function_1dedb0(long list_index, long object_index);

// @retail 0x15e730
long function_15e730(void)
{
	long list_index = function_1ded60();

	if (list_index != NONE)
	{
		s_game_engine_globals *globals = function_xaee93d();

		if (game_engine_get())
		{
			for (long i = 0; i < globals->object_count; i++)
			{
				function_1dedb0(list_index, globals->objects[i].object_index);
			}
		}
	}
	return list_index;
}

// @retail 0x15b980
void function_15b980(bool skip_event)
{
	bool const *skip_reference = &skip_event;
	s_event event;

	if (g_4e6948->mode != 4)
	{
		function_xaee93d()->value_c04 = 2;
		if (g_4e6948->mode != 4 && !g_4e6948->flag1128 && !*skip_reference)
		{
			game_engine_event_initialize_inline(&event, 0, 0x1f);
			function_a7c50(&event);
			function_19eb30(&event);
		}
	}
}

void function_1e9df0(long team, s_statborg *statistics, long field, long counter, short delta);
void function_1e9ce0(long player_index, long counter, s_statborg *statistics, long field, long delta, bool by_team);

/* sets a team's score from a delta (or, in the per-player modes, from its players' lowest or highest
   score), posts the change to the statistics and the counters, and tests the score to win */
// @retail 0x15b650
void __stdcall function_15b650(long team, long delta)
{
	s_statborg *statistics = game_engine_statborg_inline();
	long mode = *(long *)((byte *)g_4e6948 + 0x1e0);
	long old_score = statistics->teams[team].score;
	long score = (long)0x80000000;
	if (mode == 0)
		score = old_score + delta;
	else
	{
		s_engine_player_iterator iterator;
		iterator.data = g_4e8c24;
		iterator.absolute_index = NONE;
		iterator.index = NONE;
		while (player_iterator_next((long *)&iterator))
		{
			if (iterator.player->team == team)
			{
				long current = statistics->players[iterator.index & 0xffff].score;
				if (score == (long)0x80000000) score = current;
				else switch (*(long *)((byte *)g_4e6948 + 0x1e0))
				{
				case 1: if (score > current) score = current; break;
				case 2: if (score <= current) score = current; break;
				}
			}
		}
		if (score <= old_score) return;
	}
	if (score != old_score)
	{
		function_1e9df0(team, statistics, 0, NONE, score - old_score);
		switch (g_4e6948->mode_180)
		{
		case 1: function_1967d0(NONE, team, 0xe, score - old_score); break;
		case 3: function_1967d0(NONE, team, 0x17, score - old_score); break;
		case 9: function_1967d0(NONE, team, 0x12, score - old_score); break;
		}
	}
	if (score > old_score && g_4e6948->score_to_win && score >= g_4e6948->score_to_win)
		function_15b3a0(team, false);
}

struct s_round_limit_options
{
	byte unknown00[0x188];
	long limit_kind;
};

/* 0x1968b0's index half (the team half is dead here), clamped with the
   ternary the out-of-line function uses */
static __forceinline void input_counter_set_inlined_15b3a0(long a, long b, long value)
{
	if (g_510ca0 && !g_510ca1)
	{
		long minimum = g_46ddc0[b].minimum;
		long maximum = g_46ddc0[b].maximum;
		if (a != NONE)
		{
			s_input_counter *counter = &g_511bf4.all[a * 0x1b5 + b];
			counter->value = value < minimum ? minimum : (value > maximum ? maximum : value);
		}
	}
}

// @retail 0x15b3a0
void function_15b3a0(long player_or_team, bool value)
{
	s_game_engine_globals *globals = function_xaee93d();
	long wins = 0;

	if (player_or_team != NONE)
	{
		if (score_teams_enabled())
		{
			function_1e9df0(player_or_team, &globals->statborg, 7, 6, 1);
			s_engine_player_iterator iterator;

			iterator.data = g_4e8c24;
			iterator.absolute_index = NONE;
			iterator.index = NONE;
			while (player_iterator_next((long *)&iterator))
			{
				if (iterator.player->team == player_or_team)
				{
					s_statborg *statistics = game_engine_statborg_inline();
					long index = iterator.index & 0xffff;
					short *score = &((short *)&statistics->players[index])[7];

					add_clamped_score(score, 1);
					if (game_engine_get() && globals->index28 != NONE)
					{
						function_b58c0(globals->index28, 1 << index);
					}
					input_counter_set_inlined_15b3a0(index, 6, *score);
				}
			}
			wins = ((short *)&game_engine_statborg_inline()->teams[player_or_team])[7];
		}
		else if (record_pool_lookup(g_4e8c24, player_or_team))
		{
			function_1e9ce0(player_or_team, 6, game_engine_get_statborg(), 7, 1, false);
			wins = ((short *)&game_engine_get_statborg()->players[player_or_team & 0xffff])[7];
		}
	}

	long limit_kind = ((s_round_limit_options *)g_4e6948)->limit_kind;
	if ((limit_kind == 0 && (short)globals->value6e >= 0) ||
		(limit_kind == 1 && (short)globals->value6e >= 1) ||
		(limit_kind == 2 && (short)globals->value6e >= 3) ||
		(limit_kind == 3 && (short)globals->value6e >= 5) ||
		(limit_kind == 4 && player_or_team != NONE && wins >= 2) ||
		(limit_kind == 5 && player_or_team != NONE && wins >= 3) ||
		(limit_kind == 6 && player_or_team != NONE && wins >= 4))
	{
		value = true;
	}
	bool finished = (short)globals->value6e >= 31 || value;
	if (finished)
	{
		if (g_4e6948->mode != 4)
		{
			globals->value_c04 = 2;
		}
		if (!g_4e6948->flag1128 && g_4e6948->mode != 4)
		{
			game_finish_countdown_start();
		}
	}
	else
	{
		function_15b980(false);
	}
	function_xaee93d()->flags |= 0x20;
}

void unicode_string_snprintf(word *buffer, long maximum_count, word const *format, ...);

// @retail 0x15ea80
void function_15ea80(long code, word *buffer, long maximum_count)
{
	word text[0x100];

	if (code != 0xe423)
	{
		unicode_string_snprintf(buffer, maximum_count, (word const *)L"invalid game engine character");
	}
	else
	{
		short remaining = function_xaee93d()->value_e0;
		long seconds = 0;

		text[0] = 0;
		if (remaining > 0)
		{
			seconds = remaining;
		}
		game_engine_format_time(seconds, text);
		unicode_string_snprintf(buffer, maximum_count, (word const *)L"%s", text);
	}
}

bool player_iterator_next_with_unit(long *iterator);

static __forceinline real engine_distance_squared(point3f const *a, point3f const *b)
{
	real x = a->x - b->x;
	real y = a->y - b->y;
	real z = a->z - b->z;
	real result = z * z;
	result += x * x;
	result += y * y;
	return result;
}

// @retail 0x15f060
bool function_15f060(point3f const *position, real radius)
{
	s_engine_player_iterator iterator;

	radius *= radius;
	bool result = false;
	iterator.data = g_4e8c24;
	iterator.absolute_index = NONE;
	iterator.index = NONE;
	while (player_iterator_next_with_unit((long *)&iterator))
	{
		s_engine_object *object = engine_object_get(iterator.player->unit_index);

		result = engine_distance_squared(position, &object->position) < radius;
		if (result)
		{
			break;
		}
	}
	return result;
}

struct s_object_values;
void function_1e97b0(s_object_values *table);
bool function_15b2f0(void);

// @retail 0x15dd10
void function_15dd10(void)
{
	s_game_engine_globals *globals = function_xaee93d();
	s_statborg *statistics = game_engine_statborg_inline();
	if (statistics)
		function_1e97b0((s_object_values *)statistics);
	globals->flags |= 0x20;
}

void function_1520a0(long player_index, short effect, short ticks);

// @retail 0x15b270
void function_15b270(long player_index)
{
	c_engine_peer *engine = game_engine_get();
	if (engine && engine->p35(player_index, 1) && engine_player_get(player_index)->unit_index != NONE)
	{
		real ticks = g_510c54->field_2_3 * 0.5f;
		long rounded_ticks;
		__asm
		{
			fld ticks
			fistp rounded_ticks
		}
		function_1520a0(player_index, 0, (short)rounded_ticks);
	}
}

// @retail 0x15ba90
void function_15ba90(long team)
{
	if (g_4e6948->mode != 4 && function_15b2f0() && g_510c54->game_time % g_510c54->field_2_3 == 0)
	{
		s_engine_player_iterator iterator;
		iterator.data = g_4e8c24;
		iterator.absolute_index = NONE;
		iterator.index = NONE;
		while (player_iterator_next((long *)&iterator))
		{
			if (iterator.player->team == team && iterator.player->unit_index != NONE)
			{
				function_1967d0(NONE, team, 13, 1);
				break;
			}
		}
	}
}

struct s_damage_owner;
void function_dbfb0(long object_index, s_damage_owner const *owner, bool a, bool b, bool c);
void function_14cad0(long player_index, long unit_index);

// @retail 0x158090
void function_158090(long player_index, short old_team)
{
	long const *player_reference = &player_index;
	short const *team_reference = &old_team;
	if (function_x340af0() && g_4e6948->mode != 4)
	{
		s_engine_player *player = engine_player_get(*player_reference);
		if (*team_reference != player->team && player->unit_index != NONE)
		{
			function_dbfb0(player->unit_index, 0, false, true, true);
			if (player->unit_index != NONE)
			{
				function_14cad0(*player_reference, NONE);
				player->value164 = 2 * g_510c54->field_2_3;
			}
		}
	}
}

// @retail 0x157de0
void function_157de0(long player_index)
{
	if (game_engine_get())
	{
		if (g_4e6948->mode != 4 && function_x340af0())
			function_158140();
		game_engine_get()->p7(player_index);
		{
			s_event event;
			game_engine_event_initialize_inline(&event, 0, 11);
			event.cause_player_index = player_index;
			event.cause_team = engine_player_get(player_index)->team;
			function_19eb30(&event);
		}
		function_196470();
		game_engine_player_mark_dirty((short)player_index, 0x200);
	}
}

void function_1e9c90(long object_index, long column, s_object_values *table);

// @retail 0x1582d0
void function_1582d0(long player_index, short old_team)
{
	short const *old_team_reference = &old_team;
	if (function_x340af0())
	{
		s_statborg *statistics = game_engine_statborg_inline();
		if (g_4e6948->mode != 4)
			function_1e9c90(player_index, 0, (s_object_values *)statistics);
		game_engine_get()->p10(player_index);
		if (g_4e6948->mode != 4)
			function_158140();
		if (g_510c54->game_time > 1)
		{
			s_engine_player *player = engine_player_get(player_index);
			long previous_team = *old_team_reference;
			s_event event;
			game_engine_event_initialize_inline(&event, 0, 23);
			event.cause_player_index = player_index;
			event.cause_team = player->team;
			event.effect_team = previous_team;
			game_engine_event_send_inline(&event);
		}
	}
}

struct s_engine_health_object
{
	byte unknown00[0xf0];
	real shield;
	byte unknownf4[0x104 - 0xf4];
	short update_ticks;
};

void function_a7a30(long object_index, dword flags);

// @retail 0x1583d0
void function_1583d0(short old_value, short new_value, long player_index)
{
	if (game_engine_get() && g_4e6948->mode != 4 && old_value != new_value)
	{
		if (old_value > new_value)
		{
			s_engine_player *player = engine_player_get(player_index);
			if (player->unit_index != NONE)
			{
				s_engine_health_object *object = (s_engine_health_object *)engine_object_get(player->unit_index);
				if (object->update_ticks == 0)
					object->update_ticks = 1;
			}
		}
		else
		{
			s_engine_player *player = engine_player_get(player_index);
			if (player->unit_index != NONE)
			{
				s_engine_health_object *object = (s_engine_health_object *)engine_object_get(player->unit_index);
				real maximum = function_1588b0(player_index, 2);
				if (object->shield >= maximum)
				{
					object->shield = maximum;
					function_a7a30(player->unit_index, 0x80);
				}
			}
		}
	}
}

struct s_engine_seated_unit
{
	byte unknown00[0x13c];
	long player_index;
	byte unknown140[0x1fc - 0x140];
	short seat;
};

struct s_engine_seat_entry
{
	dword flags;
	byte unknown04[0xb0 - 4];
};

struct s_engine_seat_definition
{
	byte unknown00[0x1cc];
	s_engine_seat_entry *seats;
};

void function_1970a0(long player_index, long counter, long delta);

// @retail 0x15e7f0
void function_15e7f0(long unit_index, long vehicle_index)
{
	s_engine_seated_unit *unit = (s_engine_seated_unit *)engine_object_get(unit_index);
	if (g_4e6948->state == 2 && g_4e6948->mode != 4 && unit->player_index != NONE && unit->seat != NONE)
	{
		long definition_index = engine_object_get(vehicle_index)->definition_index;
		s_engine_seat_definition *definition = (s_engine_seat_definition *)g_4e3b44[definition_index & 0xffff].bytes;
		if ((bool)((definition->seats[unit->seat].flags >> 11) & 1))
		{
			s_event event;
			game_engine_event_initialize_inline(&event, 0, 44);
			game_engine_event_set_cause_player(unit->player_index, &event);
			function_19eb90(&event);
			function_1970a0(unit->player_index & 0xffff, 11, 1);
		}
	}
}

bool function_15eaf0(void);

struct s_engine_winner_view
{
	byte unknown00[0x2f0];
	long team;
};

struct s_engine_winner_options
{
	byte unknown00[0x240];
	long value240;
};

// @retail 0x158d20
bool function_158d20(long *winner, bool *few_teams)
{
	bool result = false;
	bool teams_result = false;
	bool *const *few_teams_reference = &few_teams;
	s_game_engine_globals *globals = function_xaee93d();
	if (game_engine_get())
	{
		long player_index = NONE;
		long active_count;
		long team_count;
		long total = (short)function_158ab0();
		function_158c00(&player_index, &active_count, &team_count);
		if (total > 1)
		{
			result = active_count < 2;
			teams_result = team_count < 2;
		}
		else
		{
			result = active_count <= 0;
			teams_result = team_count <= 0;
		}
		if (result && active_count == 1 && player_index != NONE)
		{
			if (function_15eaf0())
			{
				*winner = engine_player_get(player_index)->team;
				if (!teams_result && (g_4e6948->mode_180 == 1 || g_4e6948->mode_180 == 9) &&
					((s_engine_winner_options *)g_4e6948)->value240 == 1 &&
					((s_engine_winner_view *)globals)->team == *winner)
					*winner = NONE;
			}
			else
				*winner = player_index;
		}
	}
	if (*few_teams_reference)
		**few_teams_reference = teams_result;
	return result;
}

struct s_engine_round_clock
{
	byte unknown00[0x70];
	long start_time;
};

void __stdcall function_a7840(short player_index, dword mask);

// @retail 0x15dd40
bool function_15dd40(long player_index)
{
	bool result = true;
	if (game_engine_get())
	{
		s_engine_player *player = engine_player_get(player_index);
		if (function_158a50(player_index) && function_15b2f0())
		{
			if (player->value164 > 0)
			{
				long ticks = g_510c54->field_2_3;
				if (player->value164 == ticks * 3 || player->value164 == ticks * 2 || player->value164 == ticks)
				{
					s_event event;
					game_engine_event_initialize_inline(&event, 0, 20);
					event.cause_player_index = player_index;
					event.a = player_index;
					function_19eb90(&event);
				}
				else if (player->value164 == 1)
				{
					s_event event;
					game_engine_event_initialize_inline(&event, 0, 21);
					event.cause_player_index = player_index;
					event.a = player_index;
					function_19eb90(&event);
				}
				player->value164--;
				player->value170 = player->value164 / g_510c54->field_2_3;
				player->value170 = player->value170 < 0 ? 0 : player->value170 > 0x3ff ? 0x3ff : player->value170;
				function_a7840((short)player_index, 0x80);
			}
			result = player->value164 == 0;
			if (result)
			{
				long elapsed = g_510c54->game_time - ((s_engine_round_clock *)g_4e9ae8)->start_time;
				if (elapsed >= 0 && elapsed > 3 && elapsed % 32 != (player_index & 0xffff) % 32)
					result = false;
			}
		}
		else
			result = false;
	}
	return result;
}

/* the test of function_15b2f0, which 0x15ba20 inlines */
struct s_engine_running_state
{
	byte unknown00[0x6c];
	short w6c;
	byte unknown6e[0xc04 - 0x6e];
	long lc04;
	byte unknownc08[0xc14 - 0xc08];
	long engine_index;
};

static inline bool engine_running_inline()
{
	s_engine_running_state *g = (s_engine_running_state *)g_4e9ae8;
	bool mode_gate_open = false;

	if (g_55e4d0[g->engine_index] && g->w6c == 1 && (g_4e6948->mode == 4 || g->lc04 == 1))
		mode_gate_open = true;

	return mode_gate_open;
}

// @retail 0x15ba20
void function_15ba20(void)
{
	long winner = NONE;
	bool few_teams = false;
	if (engine_running_inline() && function_158d20(&winner, &few_teams))
		function_15b3a0(winner, few_teams);
}

// @retail 0x157ed0
void function_157ed0(long player_index)
{
	if (game_engine_get())
	{
		long index = player_index & 0xffff;
		if (g_4e6948->mode != 4 && function_x340af0())
			function_158140();
		game_engine_get()->p8(player_index);
		{
			s_event event;
			game_engine_event_initialize_inline(&event, 0, 24);
			event.cause_player_index = player_index;
			event.cause_team = engine_player_get(player_index)->team;
			game_engine_event_send_inline(&event);
		}
		function_196470();
		if (g_510ca0 && !g_510ca1)
		{
			long minimum = g_46ddc0[0].minimum;
			long maximum = g_46ddc0[0].maximum;
			if (index != NONE)
			{
				s_input_counter *counter = &g_511bf4.all[index * 0x1b5];
				counter->value = 1 < minimum ? minimum : 1 > maximum ? maximum : 1;
			}
		}
	}
}

struct s_engine_scaled_player
{
	byte unknown00[0x19c];
	real scale;
};

struct s_engine_dirty_slot
{
	byte unknown00[0xc];
	dword flags;
	byte unknown10[0x10];
};

struct s_engine_dirty_state
{
	byte unknown00[0x44];
	struct { byte flags; byte unknown01[7]; } entries[1024];
};

struct s_engine_dirty_pool
{
	byte unknown00[0xc];
	s_engine_dirty_state *state;
	byte unknown10[4];
	s_engine_dirty_slot slots[1024];
};

struct s_engine_dirty_data
{
	byte unknown00[0x2098];
	s_engine_dirty_pool pool;
};

struct s_engine_dirty_world
{
	byte unknown00[4];
	s_engine_dirty_data *data;
	long state;
};

/* The entity dirty update is inlined in the player scale update. */
static __forceinline void engine_player_scale_mark_dirty(short index)
{
	if (game_engine_get())
	{
		long identifier = function_xaee93d()->slots[index];
		if (identifier != NONE)
		{
			s_engine_dirty_world *world = (s_engine_dirty_world *)g_4cf77c;
			long state = world->state;
			if ((state == 4 || state == 5) && state != 3 && state != 5)
			{
				s_engine_dirty_pool *pool = &world->data->pool;
				if (pool->state->entries[identifier & 0x3ff].flags & 4)
				{
					s_engine_dirty_slot *slot = &pool->slots[identifier & 0x3ff];
					slot->flags |= 2;
				}
			}
		}
	}
}

// @retail 0x15c000
void function_15c000(void)
{
	s_engine_player_iterator iterator;
	iterator.data = g_4e8c24;
	iterator.absolute_index = NONE;
	iterator.index = NONE;
	while (player_iterator_next_with_unit((long *)&iterator))
	{
		s_engine_scaled_player *player = (s_engine_scaled_player *)iterator.player;
		real current = player->scale;
		real target = 1.0f;
		c_engine_peer *engine = game_engine_get();
		if (engine)
			target = engine->p19(iterator.index);
		if (current != target)
		{
			long index = iterator.index & 0xffff;
			if (current > target)
				current = target;
			else
			{
				current += 0.15f / g_510c54->field_2_3;
				current = current < 0.0f ? 0.0f : current > target ? target : current;
			}
			player->scale = current;
			engine_player_scale_mark_dirty((short)index);
		}
	}
}

void function_1628f0(long player_index, char state);

// @retail 0x15cbf0
void function_15cbf0(long attacker_index, long player_index, bool flags)
{
	if (!datum_get_inlined(g_4e8c24, attacker_index))
		attacker_index = NONE;
	if (!datum_get_inlined(g_4e8c24, player_index))
		player_index = NONE;
	if (player_index != NONE)
		function_1628f0(player_index, 3);
	c_engine_peer *engine = game_engine_get();
	if (engine && player_index != NONE)
		engine->p29(attacker_index, player_index, flags);
}

struct s_engine_border_state
{
	byte unknown00[0x90];
	s_short_rectangle bounds;
	byte unknown98[0xb4 - 0x98];
	color4f color;
	byte unknownc4[0x138 - 0xc4];
	bool flag138;
	byte unknown139[0x180 - 0x139];
	bool flag180;
	byte unknown181[0x1c0 - 0x181];
	bool flag1c0;
};

void function_36880(s_short_rectangle const *rectangle, color4f const *color);

// @retail 0x15ff80
void function_15ff80(s_engine_border_state const *state)
{
	s_short_rectangle bounds = state->bounds;
	color4f color = state->color;
	color.alpha = ((sinf((real)g_510c54->game_time * 3.1415927410125732f / g_510c54->field_2_3) + 1.0f) * 0.5f) * color.alpha;
	bounds.left -= 45;
	bounds.right += (state->flag1c0 ? 7 : 0) + (state->flag180 ? 54 : 0) + (state->flag138 ? 50 : 0);
	s_short_rectangle border;
	border.top = bounds.top - 1;
	border.left = bounds.left;
	border.right = bounds.right;
	border.bottom = bounds.top;
	function_36880(&border, &color);
	border.right = bounds.right + 1;
	short bottom = bounds.bottom + 1;
	border.left = bounds.right;
	border.top = bounds.top - 1;
	border.bottom = bottom;
	function_36880(&border, &color);
	border.left = bounds.left;
	border.top = bounds.bottom;
	border.right = bounds.right;
	border.bottom = bottom;
	function_36880(&border, &color);
	border.left = bounds.left - 1;
	border.top = bounds.top - 1;
	border.right = bounds.left;
	border.bottom = bottom;
	function_36880(&border, &color);
}

bool function_15d770(long player_index);
bool function_15d920(long player_index);

// @retail 0x15ed60
void function_15ed60(void)
{
	if (g_4e6948->mode != 4)
	{
		s_engine_player_iterator iterator;
		iterator.data = g_4e8c24;
		iterator.absolute_index = NONE;
		iterator.index = NONE;
		while (player_iterator_next((long *)&iterator))
		{
			long player_index = iterator.index;
			bool blocked = false;
			if (function_15d770(player_index) || function_15d920(player_index))
				blocked = true;
			s_engine_player *player = iterator.player;
			if (blocked != (bool)((player->flags >> 14) & 1))
			{
				if (blocked)
					player->flags |= 0x4000;
				else
					player->flags &= ~0x4000;
				game_engine_player_mark_dirty((short)player_index, 0x400);
			}
		}
	}
}

struct s_engine_player_fade
{
	byte unknown00[0x2c];
	long unit_index;
	byte unknown30[0x1a0 - 0x30];
	long target_index;
	byte unknown1a4[2];
	char shared_time;
	char death_time;
	byte unknown1a8[2];
	short target_time;
};

struct s_engine_unit_fade
{
	byte unknown00[0x2b0];
	real amount;
};

long function_baf80(long object_index);

// @retail 0x159690
real function_159690(long player_index, long target_index)
{
	s_engine_player_fade *player = (s_engine_player_fade *)engine_player_get(player_index);
	s_engine_player_fade *target = (s_engine_player_fade *)engine_player_get(target_index);
	real result = 0.0f;
	long target_unit = target->unit_index;
	if (target->unit_index != NONE)
	{
		long unit_index = player->unit_index;
		if (unit_index == NONE && player->death_time != NONE)
		{
			real amount = 1.0f - (real)player->death_time / g_510c54->field_2_3;
			amount = amount < 0.0f ? 0.0f : amount > 1.0f ? 1.0f : amount;
			result = powf(amount, 1.9f);
		}
		else
		{
			if (player->target_index == target_index)
			{
				long ticks = player->target_time < 256 ? player->target_time : 256;
				result = powf(ticks * 0.00390625f, 1.9f);
			}
			char shared_time = player->shared_time;
			if (shared_time != NONE && unit_index != NONE && function_baf80(unit_index) == function_baf80(target_unit))
			{
				real amount = (real)shared_time / g_510c54->field_2_3;
				amount = amount < 0.0f ? 0.0f : amount > 1.0f ? 1.0f : amount;
				result = powf(amount, 1.9f);
			}
		}
		if (result > 0.0f)
		{
			s_engine_unit_fade *unit = (s_engine_unit_fade *)engine_object_get(target_unit);
			real amount = unit->amount < 0.0f ? 0.0f : unit->amount > 1.0f ? 1.0f : unit->amount;
			result *= 1.0f - amount;
		}
	}
	return result;
}

void function_1e9f40(long player_index, s_object_values *table);

// @retail 0x157be0
void function_157be0(dword player_index)
{
	if (game_engine_get())
	{
		long index = player_index & 0xffff;
		if (engine_options()->mode != 4 && function_x340af0())
			function_158140();
		game_engine_get()->p5(player_index);
		s_statborg *statistics = game_engine_statborg_inline();
		if (engine_options()->mode != 4)
			function_1e9f40(player_index, (s_object_values *)statistics);
		if ((real)g_510c54->game_time * g_510c54->rate > 1.0f)
		{
			s_event event;
			game_engine_event_initialize_inline(&event, 0, 12);
			event.cause_player_index = player_index;
			event.cause_team = engine_player_get(player_index)->team;
			function_19eb30(&event);
		}
		if (engine_options()->mode != 4)
		{
			s_engine_player *player = engine_player_get(player_index);
			long lives = engine_options()->value1b8;
			player->value1ac = (short)(lives ? lives : NONE);
			game_engine_player_mark_dirty((short)index, 0x20);
		}
		s_engine_player *player = engine_player_get(player_index);
		if (player->local_index != NONE)
		{
			function_xaee93d()->timers[player->local_index] = 1.0f;
			function_xaee93d()->timer_flags |= 1 << player->local_index;
		}
		function_196470();
		if (g_510ca0 && !g_510ca1)
		{
			long minimum = g_46ddc0[0].minimum;
			long maximum = g_46ddc0[0].maximum;
			if (index != NONE)
			{
				s_input_counter *counter = &g_511bf4.all[index * 0x1b5];
				counter->value = 1 < minimum ? minimum : 1 > maximum ? maximum : 1;
			}
		}
	}
}

struct s_engine_notice_definition
{
	byte unknown00[4];
	short type;
	byte unknown06[2];
	long text;
	long team_text;
	byte unknown10[0x1c - 0x10];
};

struct s_engine_notice_settings
{
	byte unknown00[0x8c];
	long string_list;
	byte unknown90[0x538 - 0x90];
	long notice_count;
	s_engine_notice_definition *notices;
};

struct s_engine_notice_root
{
	byte unknown00[0xc];
	s_engine_notice_settings *settings;
};

struct s_engine_local_notice
{
	long type;
	long unknown04;
	long definition_index;
};

void function_161ef0(long string_handle, word *buffer);
void function_1a0180(long tag_index, long string_handle, word *buffer);
void function_19e0f0(word const *string, long size, word *buffer, s_event *event);

int unicode_string_vsnprintf(word *buffer, long maximum_count, const word *format, ...);

// @retail 0x15f120
bool function_15f120(long player_index, word *buffer, long size, long suppress_score)
{
	long user_index = engine_player_get(player_index)->local_index;
	bool result = false;
	if (game_engine_get())
	{
		short state = function_xaee93d()->value6c;
		if (state == 1)
		{
			if (g_4e9af0.players[user_index].index != NONE && g_4e9af0.players[user_index].value08 != NONE)
			{
				s_engine_notice_settings *settings = ((s_engine_notice_root *)g_4e3b44[g_4e034c->index & 0xffff].bytes)->settings;
				s_engine_notice_definition *definition = &settings->notices[g_4e9af0.players[user_index].value08];
				long string_handle = function_15eaf0() ? definition->team_text : definition->text;
				if ((!(byte)suppress_score || (g_4e9af0.players[user_index].index != 25 && g_4e9af0.players[user_index].index != 5 && g_4e9af0.players[user_index].index != 26 &&
					g_4e9af0.players[user_index].index != 6 && g_4e9af0.players[user_index].index != 27 && g_4e9af0.players[user_index].index != 7)) && string_handle != NONE && string_handle != 0)
				{
					word text[256];
					text[0] = 0;
					function_1a0180(settings->string_list, string_handle, text);
					function_19e0f0(text, size, buffer, 0);
					result = true;
				}
				else
				{
					buffer[0] = 0;
				}
			}
			else
			{
				buffer[0] = 0;
			}
		}
		else if (g_4e6948->flag1128)
		{
			word text[256];
			text[0] = 0;
			function_161ef0(0x0c000108, text);
			unicode_string_vsnprintf(buffer, size, text);
			result = true;
		}
		else if (state == 2)
		{
			word text[256];
			text[0] = 0;
			function_161ef0(0x0d000109, text);
			unicode_string_vsnprintf(buffer, size, text);
			result = true;
		}
		else if (state == 3)
		{
			word text[256];
			text[0] = 0;
			function_161ef0(0x1900010a, text);
			unicode_string_vsnprintf(buffer, size, text);
			result = true;
		}
	}
	return result;
}

bool function_15db30(long player_index);

// @retail 0x15ee30
long function_15ee30(long player_index)
{
	long const *player_reference = &player_index;
	struct { byte padding[2]; bool override_status; bool tied; } status;
	status.override_status = false;
	long result = game_engine_get()->p37(*player_reference, &status.override_status);
	if (status.override_status || result == NONE)
	{
		bool leading;
		if (g_4e6948->flag1128)
		{
			function_159460(*player_reference, &leading, &status.tied);
			if (leading)
				result = status.tied ? 9 : 8;
			else
				result = 10;
		}
		else
		{
			s_engine_player *player = engine_player_get(*player_reference);
			long countdown = function_xaee93d()->value_e0;
			if (player->unit_index == NONE)
			{
				if (player->team == NONE)
					result = 1;
				else if (function_15db30(*player_reference))
					result = 4;
				else if (player->flags & 0x4000)
					result = 3;
				else if (player->value164 >= 0)
					result = 2;
			}
			else
			{
				long duration = 3 * g_510c54->field_2_3;
				if (player->value1a8 < duration && g_4e6948->value1b8)
				{
					long lives = player->value1ac;
					if (lives == 1)
						result = 24;
					else
						result = lives == 2 ? 23 : 22;
				}
				else
				{
					long elapsed = g_510c54->game_time - ((s_engine_round_clock *)g_4e9ae8)->start_time;
					elapsed = elapsed < 0 ? 0 : elapsed;
					long const *elapsed_reference = &elapsed;
					if (*elapsed_reference < duration)
						result = 18;
					else if (countdown != NONE && countdown != 0 && countdown < 5)
						result = 17;
					else if (result == NONE)
					{
						bool unlimited = g_4e6948->score_to_win == 0;
						function_159460(*player_reference, &leading, &status.tied);
						if (leading)
							result = !status.tied ? (unlimited ? 25 : 5) : (unlimited ? 26 : 6);
						else
							result = unlimited ? 27 : 7;
					}
				}
			}
		}
	}
	return result;
}

// @retail 0x15ebd0
void function_15ebd0(void)
{
	for (long user_index = local_player_next(NONE); user_index != NONE; user_index = local_player_next(user_index))
	{
		if (user_index != NONE)
		{
			long player_index = g_4e8c20->entries[user_index];
			if (player_index != NONE)
			{
				long type = function_15ee30(player_index);
				if (type != g_4e9af0.players[user_index].index)
				{
					s_engine_notice_settings *settings = ((s_engine_notice_root *)g_4e3b44[g_4e034c->index & 0xffff].bytes)->settings;
					g_4e9af0.players[user_index].index = type;
					g_4e9af0.players[user_index].value04 = 0;
					g_4e9af0.players[user_index].value08 = NONE;
					for (long i = 0; i < settings->notice_count; i++)
					{
						if (settings->notices[i].type == type)
						{
							g_4e9af0.players[user_index].value08 = i;
							break;
						}
					}
				}
			}
		}
	}
}

/* the two ids of the game options (+0x10, +0x14), read as a pair */
struct s_seed_pair_15a640
{
	long a;
	long b;
};

// @retail 0x15a640
long function_15a640(long tag_index)
{
    long index = function_15eb80(tag_index);
    if (index != NONE)
    {
    long mode = *(signed char *)((byte *)g_4e6948 + 0x210);
    if (mode == 19)
    {
        s_seed_pair_15a640 ids = *(s_seed_pair_15a640 const *)&g_4e6948->id_a;
        dword seed = (ids.a ^ ids.b) * 1664525 + 1013904223;
        mode = (long)(seed >> 16) % 17 + 2;
    }
    switch (mode)
    {
    case 1:
        index = -1;
        break;
    case 2:
        index = 5;
        break;
    case 3:
        index = 2;
        break;
    case 4:
        index = 14;
        break;
    case 5:
        index = 12;
        break;
    case 6:
        switch (index)
        {
        case 1: index = 0; break;
        case 8: index = 7; break;
        case 10: index = 3; break;
        case 11: index = 2; break;
        case 12: index = 5; break;
        case 13: index = 4; break;
        case 14: index = 2; break;
        case 15: index = 5; break;
        case 16: index = 7; break;
        case 17: index = 5; break;
        }
        break;
    case 7:
        switch (index)
        {
        case 0: index = 1; break;
        case 2: index = 14; break;
        case 3: index = 10; break;
        case 4: index = 13; break;
        case 5: index = 12; break;
        case 6: index = 1; break;
        case 7: index = 10; break;
        case 8: index = 10; break;
        case 9: index = 1; break;
        }
        break;
    case 8:
        switch (index)
        {
        case 0:
        case 1:
        case 2:
        case 3:
            index = 5;
            break;
        case 4:
        case 9:
        case 13:
        case 16:
            index = 15;
            break;
        case 6:
        case 7:
        case 8:
        case 10:
        case 11:
        case 14:
            index = 12;
            break;
        }
        break;
    case 9:
        switch (index)
        {
        case 2: index = 0; break;
        case 3: index = 1; break;
        case 4: index = 0; break;
        case 5: index = 9; break;
        case 10: index = 7; break;
        case 11: index = 6; break;
        case 12: index = 9; break;
        case 13: index = 7; break;
        case 14: index = 6; break;
        case 15: index = 6; break;
        case 16: index = 7; break;
        case 17: index = 8; break;
        }
        break;
    case 10:
        switch (index)
        {
        case 0: index = 3; break;
        case 1: index = 3; break;
        case 6: index = 2; break;
        case 7: index = 10; break;
        case 8: index = 10; break;
        case 9: index = 10; break;
        }
        break;
    case 11:
        switch (index)
        {
        case 0:
        case 1:
        case 2:
        case 3:
        case 5:
            index = 3;
            break;
        case 6:
        case 7:
        case 8:
        case 9:
        case 10:
        case 11:
        case 12:
        case 14:
        case 15:
            index = 10;
            break;
        }
        break;
    case 12:
        switch (index)
        {
        case 0:
        case 1:
        case 2:
        case 3:
        case 4:
        case 5:
            index = 4;
            break;
        case 6:
        case 7:
        case 8:
        case 9:
        case 10:
        case 11:
        case 12:
        case 13:
        case 14:
        case 15:
        case 16:
        case 17:
            index = 13;
            break;
        }
        break;
    case 13:
        switch (index)
        {
        case 4: index = 3; break;
        case 13: index = 10; break;
        }
        break;
    case 14:
        switch (index)
        {
        case 0:
        case 1:
        case 2:
        case 3:
        case 4:
        case 5:
            index = 0;
            break;
        case 6:
        case 7:
        case 8:
        case 9:
        case 10:
        case 11:
        case 12:
        case 13:
        case 14:
        case 15:
        case 16:
        case 17:
            index = 6;
            break;
        }
        break;
    case 15:
        switch (index)
        {
        case 0: index = 6; break;
        case 1: index = 7; break;
        case 2: index = 7; break;
        case 3: index = 7; break;
        case 4: index = 8; break;
        case 5: index = 8; break;
        case 9: index = 7; break;
        case 10: index = 7; break;
        case 11: index = 7; break;
        case 12: index = 8; break;
        case 13: index = 7; break;
        case 14: index = 8; break;
        case 15: index = 8; break;
        case 16: index = 7; break;
        case 17: index = 8; break;
        }
        break;
    case 16:
        switch (index)
        {
        case 6: index = 0; break;
        case 7: index = 3; break;
        case 8: index = 3; break;
        case 9: index = 1; break;
        case 10: index = 3; break;
        case 11: index = 1; break;
        case 12: index = 5; break;
        case 13: index = 4; break;
        case 14: index = 2; break;
        case 15: index = 5; break;
        case 16: index = 3; break;
        case 17: index = 5; break;
        }
        break;
    case 17:
        switch (index)
        {
        case 0:
            index = 6;
            break;
        case 1:
        case 2:
            index = 9;
            break;
        case 3:
            index = 10;
            break;
        case 4:
            index = 13;
            break;
        case 5:
            index = 12;
            break;
        case 16:
            index = 7;
            break;
        case 17:
            index = 8;
            break;
        }
        break;
    case 18:
        switch (index)
        {
        case 0: index = 16; break;
        case 1: index = 16; break;
        case 2: index = 16; break;
        case 3: index = 16; break;
        case 4: index = 16; break;
        case 5: index = 16; break;
        case 6: index = 16; break;
        case 7: index = 16; break;
        case 8: index = 16; break;
        case 9: index = 16; break;
        case 10: index = 16; break;
        case 11: index = 16; break;
        case 12: index = 16; break;
        case 13: index = 16; break;
        case 14: index = 16; break;
        case 15: index = 16; break;
        }
        break;
    }
    long result = NONE;
    if (index != NONE)
    {
        s_multiplayer_globals_blocks *data = (s_multiplayer_globals_blocks *)multiplayer_globals_data();
        result = data->elements[index].index;
    }
    return result;
    }
    return tag_index;
}

#include "object_markers.h"
long function_1469f0(real seconds);
extern point3f g_468d18;

struct s_player_death_state
{
    byte active;
    byte unknown01[3];
    point3f position;
    short ticks;
    short initial_ticks;
    byte unknown14[4];
};

static inline long death_seconds_to_ticks(real seconds)
{
    real scaled = (real)g_510c54->field_2_3 * seconds;
    long result;
    __asm { fld scaled }
    __asm { fistp result }
    return result;
}

// @retail 0x15ce70
void function_15ce70(long attacker_index, long victim_index, bool betrayal, byte damage)
{
    if (!game_engine_get()) return;
    s_engine_player *victim = engine_player_get(victim_index);
    long award = NONE;
    long damage_type = damage & 0x3f;
    long damage_modifier = damage >> 6;
    bool special = damage_type == 3 || damage_type == 0x1a || damage_type == 0x18 || damage_type == 0x17 || damage_type == 0x14;
    *(long *)((byte *)victim + 0x1b4) = MAX(0, g_510c54->game_time - ((s_engine_round_clock *)g_4e9ae8)->start_time);
    if (attacker_index != NONE)
    {
        bool different = attacker_index != victim_index;
        bool same_team = game_engine_teams_friendly(engine_player_get(attacker_index)->team, victim->team);
        if (!different)
            *(long *)victim->unknown168 += death_seconds_to_ticks((real)*(long *)((byte *)g_4e6948 + 0x1c0));
        else if (!same_team && !victim->value164)
            *(long *)engine_player_get(attacker_index)->unknown168 += function_1469f0((real)*(long *)((byte *)g_4e6948 + 0x1e8));
    }
    if (g_4e6948->state == 2 && g_4e6948->mode != 4 && function_15b2f0() && victim->value1ac != NONE)
    {
        victim->value1ac = (short)MAX(victim->value1ac - 1, 0);
        function_a7840((short)victim_index, 0x20);
    }
    s_player_death_state *state = (s_player_death_state *)&function_xaee93d()->players[(short)victim_index];
    long interval = death_seconds_to_ticks((real)engine_options()->value1bc);
    long minimum = death_seconds_to_ticks(1.0f);
    long penalty = *(long *)victim->unknown168;
    long delay = MAX(penalty, minimum);
    long total = MAX(penalty + interval, minimum);
    long mode = 2;
    if (function_x340af0()) mode = *(long *)((byte *)g_4e6948 + 0x1e4);
    switch (mode)
    {
    case 0:
        function_15d6c0(victim_index, total, delay);
        break;
    case 1:
    {
        long now = MAX(0, g_510c54->game_time - ((s_engine_round_clock *)g_4e9ae8)->start_time);
        long next = (now / interval + 1) * interval;
        while (next < now + delay) next += interval;
        victim->value164 = next - now;
        break;
    }
    case 2:
        victim->value164 = total;
        break;
    }
    *(long *)victim->unknown168 = 0;
    if (victim->unit_index != NONE)
    {
        s_object_marker marker;
        state->active = 1;
        function_b8d30(victim->unit_index, 0x4000095, &marker, 1, false);
        state->position = marker.matrix.position;
    }
    else
    {
        state->active = 0;
        state->position = g_468d18;
    }
    state->ticks = (short)victim->value164;
    state->initial_ticks = (short)victim->value164;
    if (game_engine_get())
    {
        long object = function_xaee93d()->slots[(short)victim_index];
        if (object != NONE) function_b58c0(object, 1);
    }
    long subtype = NONE;
    if (damage_type != 0x29)
    {
        if (victim->flags & 2) subtype = 0xb;
        else if (attacker_index == NONE)
        {
            if (damage_type == 1) subtype = 0x22;
            else if (damage_type != 0x19) subtype = 0xd;
        }
        else if (attacker_index == victim_index) subtype = damage_type == 1 ? 0x22 : 1;
        else if (betrayal) subtype = 2;
        else
        {
            if (special)
            {
                award = 0;
                if (damage_modifier == 2) subtype = 0x2b;
                else subtype = 0x24;
            }
            else if (damage_type == 2 || damage_modifier == 3)
            {
                subtype = 0x23;
                award = 1;
            }
            else if (damage_type == 0x16 && damage_modifier == 2)
            {
                subtype = 0x29;
                award = 2;
            }
            else subtype = damage_type == 0xd || damage_type == 0xe ? 0x2a : 0;
            if (damage_modifier == 1) award = 0xe;
        }
    }
    long override_type = game_engine_get()->p31(attacker_index, victim_index, betrayal);
    if (override_type != NONE) subtype = override_type;
    if (subtype != NONE)
    {
        s_event event;
        game_engine_event_initialize_inline(&event, 0, subtype);
        if (attacker_index != NONE)
        {
            event.cause_player_index = attacker_index;
            event.cause_team = engine_player_get(attacker_index)->team;
        }
        game_engine_event_set_effect_player_inline(&event, victim_index);
        game_engine_event_send_inline(&event);
    }
    if (attacker_index != NONE && attacker_index != victim_index && !betrayal)
    {
        long index = attacker_index & 0xffff;
        long chain = *(short *)((byte *)&game_engine_get_statborg()->players[index] + 0x14);
        long streak = *(short *)((byte *)&game_engine_get_statborg()->players[index] + 0x12);
        long victim_streak = *(short *)((byte *)&game_engine_get_statborg()->players[victim_index & 0xffff] + 0x12);
        if (chain >= 7) function_1970a0(index, 5, 1);
        else if (chain == 6) function_1970a0(index, 4, 1);
        else if (chain == 5) function_1970a0(index, 3, 1);
        else if (chain == 4) function_1970a0(index, 2, 1);
        else if (chain == 3) function_1970a0(index, 1, 1);
        else if (chain == 2) function_1970a0(index, 0, 1);
        if (streak == 5) function_1970a0(index, 0xd, 1);
        else if (streak == 10) function_1970a0(index, 0xe, 1);
        else if (streak == 15) function_1970a0(index, 0xf, 1);
        else if (streak == 20) function_1970a0(index, 0x10, 1);
        else if (streak == 25) function_1970a0(index, 0x11, 1);
        if (damage_type == 0xd || damage_type == 0xe) function_1970a0(index, 6, 1);
        if (damage_type == 2 || damage_modifier == 3) function_1970a0(index, 7, 1);
        if (damage_type == 0x16 && damage_modifier == 2) function_1970a0(index, 0xc, 1);
        if (special)
        {
            if (damage_modifier == 2) function_1970a0(index, 9, 1);
            else function_1970a0(index, 8, 1);
        }
        long message = NONE;
        if (chain >= 7) { message = 9; award = 8; }
        else if (chain == 6) { message = 8; award = 7; }
        else if (chain == 5) { message = 7; award = 6; }
        else if (chain == 4) { message = 2; award = 5; }
        else if (chain == 3) { message = 1; award = 4; }
        else if (chain == 2) { message = 0; award = 3; }
        else if (streak == 5) { message = 3; award = 9; }
        else if (streak == 10) { message = 4; award = 10; }
        else if (streak == 15) { message = 10; award = 11; }
        else if (streak == 20) { message = 11; award = 12; }
        else if (streak > 20 && streak % 5 == 0) { message = 12; award = 13; }
        else if (victim_streak >= 5) message = 6;
        if (message != NONE)
        {
            s_event event;
            game_engine_event_initialize_inline(&event, 1, message);
            game_engine_event_set_cause_player(attacker_index, &event);
            game_engine_event_set_effect_player(&event, victim_index);
            function_19eb90(&event);
        }
    }
    game_engine_get()->p30(attacker_index, victim_index, betrayal, award);
}

#include "unknown_07f720.h"
#include <wchar.h>

extern color3f *g_468714;
dword __cdecl pack_color3f(color3f const *color);
bool function_15eaf0(void);
bool function_161e10(long team);
void game_engine_format_time(long seconds, word *text);
bool function_162b10(long object_index);
real function_242140(long object_index);

struct s_player_score_display
{
    long type;
    bool teams;
    byte unknown05[3];
    long limit;
    word name[32];
    bool timer;
    byte unknown4d;
    word timer_text[8];
    byte unknown5e[2];
    color3f color;
    bool leading;
    byte unknown6d[3];
    long player_index;
    long score;
    word score_text[8];
    bool rival;
    byte unknown89[3];
    long rival_index;
    color3f rival_color;
    long rival_score;
    word rival_text[8];
    bool charge;
    byte unknownb1[3];
    real charge_fraction;
    long zone_count;
    dword zone_colors[8];
    real zone_progress[8];
};

struct s_player_zone_progress
{
    byte unknown00;
    char zone;
    byte progress;
    byte unknown03[5];
};
struct s_score_zone_view
{
    byte unknown00[0x15c];
    short indices[8];
    long holders[8];
    byte unknown18c[4];
    s_player_zone_progress players[16];
    short count;
};
void function_15fe20(long team_index, color3f *color);
// Not kept (MiniMax R, 11-01): the two team-color copies through one-use named color3f locals plus
// the zone-presence shift count masked to a byte (`iterator.index & 0xff`, for retail's
// `mov cl, byte ptr` reload) measured 433 after the merge with main (the lane reported 45); the
// mask alone is 87 (was 88). One-use locals are kept only with a match.
// The remaining differences are register homes (the mode global in EDX against retail's EAX, the
// unit index and the -1 compares) and the zone-progress tail's byte load order.
long function_14de70(long local_player_index);

// @retail 0x15f3a0
bool function_15f3a0(long local_index, s_player_score_display *display)
{
    s_statborg *stats = game_engine_statborg_inline();
    long player_index = function_14de70(local_index);
    bool result = true;
    memset(display, 0, sizeof(*display));
    if (player_index != NONE && stats)
    {
        bool rounds = false;
        s_engine_player *player = engine_player_get(player_index);
        if (*(long *)((byte *)g_4e6948 + 0x18c) == 1) rounds = true;
        if (player->team != NONE)
        {
            unicode_string_snprintf(display->name, 32, (word const *)L"%s", (word *)((byte *)g_4e6948 + 0x140));
            c_engine_peer *engine = game_engine_get();
            if (engine)
            {
                switch (engine->p0())
                {
                case 1: display->type = 2; break;
                case 9: display->type = 3; break;
                default: display->type = 1; break;
                }
            }
            else display->type = 0;
            if (engine_options()->value190 == 0) display->timer = false;
            else
            {
                display->timer = true;
                function_15ea80(0xe423, display->timer_text, 8);
            }
            if (rounds)
            {
                switch (*(long *)((byte *)g_4e6948 + 0x188))
                {
                case 0: display->limit = 1; break;
                case 1: display->limit = 2; break;
                case 2: display->limit = 4; break;
                case 3: display->limit = 6; break;
                case 4: display->limit = 2; break;
                case 5: display->limit = 3; break;
                case 6: display->limit = 4; break;
                default: __assume(0);
                }
            }
            else display->limit = *(long *)((byte *)g_4e6948 + 0x18c);
            display->teams = function_15eaf0();
            if (display->teams)
            {
                long field = rounds ? 7 : 0;
                long score = ((short *)&stats->teams[player->team])[field];
                display->player_index = NONE;
                display->rival_index = NONE;
                long best_score = -32768;
                long best = NONE;
                for (long team = 0; team < 8; team++)
                {
                    if (team != player->team && function_161e10(team))
                    {
                        long candidate = ((short *)&stats->teams[team])[field];
                        if (candidate > best_score) { best = team; best_score = candidate; }
                    }
                }
                if (best != NONE)
                {
                    word text[256];
                    text[0] = 0;
                    function_159130(best_score, text);
                    unicode_string_copy(display->rival_text, text, 8);
                    display->rival_color = function_7f720((short)best);
                    display->rival_score = best_score;
                    display->leading = score > best_score;
                    display->rival = true;
                }
                else { display->rival = false; display->leading = true; }
                {
                    word text[256];
                    text[0] = 0;
                    long mode = g_4e6948->mode_180;
                    if (mode >= 3 && (mode <= 4 || mode == 8)) game_engine_format_time(score, text);
                    else function_1630e0(text, (word const *)L"%d", score);
                    unicode_string_copy(display->score_text, text, 8);
                }
                display->score = score;
                display->color = function_7f720(player->team);
            }
            else
            {
                long field = rounds ? 7 : 0;
                long score = ((short *)&stats->players[player_index & 0xffff])[field];
                long best = NONE;
                long best_score = -32768;
                display->player_index = player_index;
                s_engine_player_iterator iterator;
                iterator.data = g_4e8c24;
                iterator.absolute_index = NONE;
                iterator.index = NONE;
                while (player_iterator_next((long *)&iterator))
                {
                    if (iterator.index != player_index)
                    {
                        long candidate = ((short *)&stats->players[iterator.index & 0xffff])[field];
                        if (candidate > best_score) { best = iterator.index; best_score = candidate; }
                    }
                }
                if (best != NONE)
                {
                    word text[256];
                    text[0] = 0;
                    s_engine_player *other = engine_player_get(best);
                    function_159130(best_score, text);
                    unicode_string_copy(display->rival_text, text, 8);
                    color3f colors[4];
                    function_7f790(display->teams ? other->team : NONE, false, (s_player_appearance *)((byte *)other + 0x84), colors);
                    display->rival_color = colors[0];
                    display->rival_score = best_score;
                    display->rival_index = best;
                    display->leading = score > best_score;
                    display->rival = true;
                }
                else { display->rival = false; display->leading = true; }
                {
                    word text[256];
                    text[0] = 0;
                    function_159130(score, text);
                    unicode_string_copy(display->score_text, text, 8);
                }
                display->score = score;
                color3f colors[4];
                function_7f790(display->teams ? player->team : NONE, false, (s_player_appearance *)((byte *)player + 0x84), colors);
                display->color = colors[0];
            }
            if (!rounds && display->limit == 0)
            {
                display->limit = FLOOR(MAX(display->rival_score, display->score), 1);
            }
            if (g_4e6948->mode_180 == 8)
            {
                s_score_zone_view *zones = (s_score_zone_view *)g_4e9ae8;
                dword present = 0;
                display->zone_count = 0;
                s_engine_player_iterator iterator;
                iterator.data = g_4e8c24;
                iterator.absolute_index = NONE;
                iterator.index = NONE;
                while (player_iterator_next((long *)&iterator)) present |= 1 << (short)iterator.index;
                for (long zone = 0; zone < zones->count; zone++)
                {
                    if (zones->indices[zone] != NONE)
                    {
                        long holder = zones->holders[zone];
                        byte progress = 0;
                        if (holder != NONE)
                        {
                            s_engine_player *owner = engine_player_get(holder);
                            color3f color = *g_468714;
                            if (owner->team != NONE)
                                function_15fe20(owner->team, &color);
                            for (long p = 0; p < 16; p++)
                                if (((word)present & (1 << p)) && zones->players[p].zone == zone && progress <= zones->players[p].progress)
                                    progress = zones->players[p].progress;
                            display->zone_colors[display->zone_count] = pack_color3f(&color);
                            display->zone_progress[display->zone_count] = 1.0f - (real)progress * (1.0f / 63.0f);
                        }
                        else
                        {
                            long best = NONE;
                            for (long p = 0; p < 16; p++)
                                if (((word)present & (1 << p)) && zones->players[p].zone == zone && zones->players[p].progress > progress)
                                { best = p; progress = zones->players[p].progress; }
                            if (best != NONE)
                            {
                                s_engine_player *owner = 0;
                                if (best >= 0 && best < g_4e8c24->high_water_index)
                                {
                                    s_engine_player *entry = (s_engine_player *)(g_4e8c24->data + g_4e8c24->size * best);
                                    if (entry->salt) owner = entry;
                                }
                                color3f color = *g_468714;
                                if (owner->team != NONE)
                                    function_15fe20(owner->team, &color);
                                display->zone_colors[display->zone_count] = pack_color3f(&color);
                                display->zone_progress[display->zone_count] = (real)progress * (1.0f / 63.0f);
                            }
                            else
                            {
                                display->zone_colors[display->zone_count] = 0;
                                display->zone_progress[display->zone_count] = 0.0f;
                            }
                        }
                        display->zone_count++;
                    }
                }
            }
            else display->zone_count = 0;
        }
        else result = false;
        if (player->unit_index != NONE)
        {
            short slot = unit_weapon_view_get(player->unit_index)->current_weapon_index;
            s_unit_weapon_view *unit = unit_weapon_view_get(player->unit_index);
            long weapon = slot != NONE ? unit->weapon_indices[slot] : NONE;
            if (function_162b10(weapon))
            {
                real charge = function_242140(weapon);
                if (charge > 0.0f) { display->charge = true; display->charge_fraction = charge; }
            }
            else if (g_4e6948->mode_180 == 8)
            {
                s_player_zone_progress *progress = &((s_score_zone_view *)g_4e9ae8)->players[player_index & 0xffff];
                if (progress->progress && progress->zone != NONE)
                { display->charge = true; display->charge_fraction = (real)progress->progress * (1.0f / 63.0f); }
            }
        }
    }
    else result = false;
    return result;
}

struct s_input_state
{
    byte unknown00[0x10];
    byte values[0x38];
};
extern byte g_4e61b9;
extern s_input_state g_4e61dc[3];
extern s_input_state g_4e630c;
bool function_162c50(long player_index, long *spectated_player_index);

/* the fields of a player that 0x15bb20 reads and writes, typed */
struct s_player_view_15bb20
{
    short salt;
    word flags;
    byte unknown04[0x28 - 4];
    short local_index;
    byte unknown2a[2];
    long unit_index;
    byte unknown30[0x170 - 0x30];
    long value170;
    byte unknown174[0x194 - 0x174];
    long value194;
    byte unknown198[0x1a6 - 0x198];
    char seat_timer;
    char dead_timer;
    char alive_timer;
    byte unknown1a9[0x1b0 - 0x1a9];
    long value1b0;
    byte unknown1b4[0x218 - 0x1b4];
    short dead_count;
};


// @retail 0x15bb20
void __stdcall function_15bb20(long player_index)
{
    long absolute_index = player_index & 0xffff;
    s_player_view_15bb20 *player = (s_player_view_15bb20 *)engine_player_get(player_index);
    if (player->value194 > 0)
        --player->value194;
    if (g_4e6948->mode != 4 && player->unit_index != NONE && function_15b2f0() &&
        g_510c54->game_time % g_510c54->field_2_3 == 0)
        function_1967d0(absolute_index, NONE, 13, 1);

    long unit_index = player->unit_index;
    if (unit_index != NONE)
    {
        byte *unit = (byte *)engine_object_get(unit_index);
        if (*(long *)(unit + 0x14) != NONE && *(short *)(unit + 0x1fc) != NONE)
        {
            if (player->seat_timer == NONE)
                player->seat_timer = (char)(g_510c54->field_2_3 * 2);
            else if (player->seat_timer > 0)
                --player->seat_timer;
        }
        else
            player->seat_timer = NONE;
    }
    if (player->unit_index != NONE)
    {
        if (player->dead_timer != NONE && g_4e6948->mode == 4)
            ++player->dead_count;
        player->dead_timer = NONE;
        if (player->alive_timer == NONE)
        {
            player->alive_timer = 0;
            if (g_4e6948->mode != 4)
            {
                player->value1b0 = NONE;
                function_a7840((short)player_index, 0x40);
            }
        }
        else if (player->alive_timer < 0x7f)
            ++player->alive_timer;
    }
    else
    {
        if (player->dead_timer == NONE)
            player->dead_timer = (char)g_510c54->field_2_3;
        else if (player->dead_timer > 0)
            --player->dead_timer;
        player->alive_timer = NONE;
    }

    if (player->local_index != NONE && *(long *)((byte *)player + 0x24) != NONE)
    {
        s_input_state *input = NULL;
        short controller = (short)*(long *)((byte *)player + 0x24);
        if (g_4e61cc[controller] != 0)
            input = g_4e61b9 ? &g_4e630c : &g_4e61dc[controller];
        long ticks = g_510c54->field_2_3;
        long minimum_time = ticks * 3;
        bool active = input && input->values[0xd] != 0;
        if (!function_15b2f0())
        {
            long elapsed = (long)g_4e9af0.unknown04[0] + 1;
            g_4e9af0.unknown04[0] = (byte)(elapsed > ticks ? ticks : elapsed);
        }
        else
            g_4e9af0.unknown04[0] = 0;

        if ((active || g_4e9af0.unknown04[0] == ticks ||
            (player->unit_index == NONE && player->value170 <= 1 && !(player->flags & 0x4000) &&
                !function_15db30(player_index) && g_510c54->game_time > minimum_time && (player->flags & 1))) &&
            !function_162c50(player_index, &player_index))
        {
                long maximum = real_to_long((real)g_510c54->field_2_3 * 0.25f);
                g_4e9af0.timers[player->local_index] = (byte)((long)g_4e9af0.timers[player->local_index] + 1 > maximum ? maximum : (long)g_4e9af0.timers[player->local_index] + 1);
                if (input)
                {
                    short delta = (short &)input->values[0x36];
                    real change = (real)(-delta);
                    change *= 3.0518509447574615e-05f;
                    real scale = 240.0f / (real)g_510c54->field_2_3;
                    change *= scale;
                    (real &)g_4e9af0.unknown04[4 + player->local_index * 4] += change;
                }
        }
        else
        {
            g_4e9af0.timers[player->local_index] = (byte)((long)g_4e9af0.timers[player->local_index] - 1 > 0 ? (long)g_4e9af0.timers[player->local_index] - 1 : 0);
        }
    }
}

long function_23f360(long team, long mode);
long function_23f260(long player_index, long value, long mode);

// @retail 0x158e90
long function_158e90(long team)
{
    bool flag = g_4e6948->flag1128;
    return function_23f360(team, flag != 0) / 2;
}

// @retail 0x158eb0
bool function_158eb0()
{
    bool result = true;
    for (long team = 0; team < 8; ++team)
    {
        if (engine_team_is_active(team) && function_158e90(team) > 0)
        {
            result = false;
            break;
        }
    }
    return result;
}

// true when no player's halved 0x23f260 rank (no excluded team, mode from the options flag, passed last: retail
// evaluates the mode before the player, and sibling 0x158e90 passes 0x23f360 its mode last) is positive, and false
// when there is exactly one player
// @retail 0x158f50
bool function_158f50()
{
    long count = 0;
    bool result = true;
    s_engine_player_iterator iterator;
    iterator.data = g_4e8c24;
    iterator.absolute_index = NONE;
    iterator.index = NONE;
    while (player_iterator_next((long *)&iterator))
    {
        ++count;
        bool flag = g_4e6948->flag1128;
        if (function_23f260(iterator.index, NONE, flag != 0) / 2 > 0)
        {
            result = false;
            break;
        }
    }
    if (count == 1)
        result = false;
    return result;
}

void __stdcall function_19ef40(long unit_index, long *first_count, long *second_count);

// @retail 0x15e970
void function_15e970(long unit_index)
{
    byte *unit = (byte *)engine_object_get(unit_index);
    long first_limit, second_limit;
    if (function_xaee93d()->flags & 8)
    {
        first_limit = 1;
        second_limit = first_limit;
    }
    else
    {
        first_limit = 2;
        second_limit = first_limit;
    }
    long first_count = first_limit;
    long second_count = 0;
    function_19ef40(unit_index, &first_count, &second_count);
    if (!((bool)((*(dword *)((byte *)g_4e6948 + 0x184) >> 11) & 1)))
        second_count = first_count = 0;
    switch (*(char *)((byte *)g_4e6948 + 0x210))
    {
    case 15:
    case 17:
        second_count += first_count;
        first_count = 0;
        break;
    case 16:
        first_count += second_count;
        second_count = 0;
        break;
    }
    if (first_count > first_limit) first_count = first_limit;
    if (second_count > second_limit) second_count = second_limit;
    unit[0x23e] = (byte)first_count;
    unit[0x23f] = (byte)second_count;
    engine_object_mark_dirty(unit_index, 0x400000);
}

#include "font_loading.h"
#include "unknown_030290.h"
#include "text_style_clear.h"
extern long g_4ba04c;
extern real g_4e69c0[4];
extern point3f *g_468718;
void function_13edb0(long font, long style, long justification, dword flags,
    color4f const *color, color4f const *shadow);
void function_13ec70(color4f const *color);
class c_1fa50
{
public:
};
PRIVATE color3f const score_text_color = { 0.4588235318660736f, 0.729411780834198f, 1.0f };
PRIVATE color3f const alternate_score_text_color = { 0.8078431487083435f, 0.5607843399047852f, 0.8705882430076599f };

// @retail 0x15e530
void __stdcall function_15e530(c_1fa50 const *text, real alpha, point2f const *point)
{
    long font_index = (g_4ba04c <= 1) + 5;
    short_rectangle2d bounds = g_4b9dd8;
    s_font_header *font = font_get(g_4e28f4[font_index]);
    long height = 10;
    if (font)
        height = font->leading_height + font->descending_height + font->ascending_height;
    color3f const *rgb = &score_text_color;
    if (g_4b9ed8 != NONE)
    {
        long player_index = g_4e8c20->entries[g_4b9ed8];
        if (player_index != NONE)
        {
            s_engine_player const *player = engine_player_get(player_index);
            char appearance = player->appearance;
            if (player->appearance == 1 || appearance == 3)
                rgb = &alternate_score_text_color;
        }
    }
    color4f color;
    *(color3f *)&color.red = *rgb;
    color.alpha = ((g_4b9ed8 >= 0 && g_4b9ed8 < 4) ? g_4e69c0[g_4b9ed8] : 1.0f) * alpha;
    color4f shadow;
    *(point3f *)&shadow.red = *g_468718;
    shadow.alpha = ((g_4b9ed8 >= 0 && g_4b9ed8 < 4) ? g_4e69c0[g_4b9ed8] : 1.0f) * alpha;
    real x = point->x - g_4b9dd2;
    real y = point->y - g_4b9dd0;
    bounds.left = (short)(x - 300.0f);
    bounds.right = (short)(x + 300.0f);
    bounds.top = (short)(y - (short)height);
    bounds.bottom = (short)y;
    function_13edb0(font_index, NONE, 2, 0, &color, &shadow);
    function_13ec70(&color);
    function_1fa50(&bounds, (word const *)text, 0, 0, 0, 1.0f, 0, 0);
    text_style_clear();
}

bool function_15b2f0();
long function_162470(bool flag);
void __stdcall function_a7810(dword flags);
long function_15b330(bool teams);

// @retail 0x15be20
void function_15be20()
{
	s_game_engine_globals *globals = function_xaee93d();
	if (game_engine_get() && globals->value6c == 1)
	{
		/* the mode is read as a long for each test, as the matched 0x240d70 does */
		long const &first_mode = (long)g_4e6948->mode;
		if (first_mode == 4 || globals->value_c04 == 1)
		{
			long const &mode = (long)g_4e6948->mode;
			if (mode != 4)
			{
				if (engine_options()->value190)
				{
					long ticks = function_162470(true);
					long seconds = real_truncate((real)ticks * g_510c54->rate);
					if (seconds != function_xaee93d()->value_e0)
					{
						function_xaee93d()->value_e0 = (short)seconds;
						function_a7810(0x10);
						long subtype = NONE;
						if (seconds == 1800) subtype = 0xe;
						else if (seconds == 900) subtype = 0xf;
						else if (seconds == 300) subtype = 0x10;
						else if (seconds == 60) subtype = 0x11;
						else if (seconds == 30) subtype = 0x20;
						else if (seconds == 10) subtype = 0x21;
						if (subtype != NONE)
						{
							s_event event;
							game_engine_event_initialize_inline(&event, 0, subtype);
							function_19eb90(&event);
						}
					}
					if (ticks <= 0)
					{
						s_event event;
						game_engine_event_initialize_inline(&event, 0, 0x12);
						function_19eb90(&event);
						function_15b3a0(function_15b330(false), 0);
					}
				}
				else
				{
					long ticks = 0 > g_510c54->game_time - ((s_engine_round_clock *)globals)->start_time ? 0 :
						g_510c54->game_time - ((s_engine_round_clock *)globals)->start_time;
					long seconds = real_truncate((real)ticks * g_510c54->rate);
					if (seconds > 0x7fff) seconds = 0x7fff;
					if (seconds != globals->value_e0)
					{
						globals->value_e0 = (short)seconds;
						function_a7810(0x10);
					}
				}
			}
		}
	}
}

#include <wchar.h>
bool function_30710(s_camera const *camera, short_rectangle2d const *bounds, vector3f const *vector, point2f *point, s_view const *view);
void parse_text(word *text);

// @retail 0x159250
void function_159250(long player_index, real alpha)
{
	s_engine_player *player = 0;
	if (player_index != NONE)
	{
		s_record_pool *players = g_4e8c24;
		long index = player_index & 0xffff;
		if (index < players->high_water_index)
		{
			s_engine_player *entry = (s_engine_player *)(players->data + players->size * index);
			if (entry->salt && entry->salt == (player_index >> 16))
				player = entry;
		}
	}
	if (player && player->unit_index != NONE)
	{
		word text[0x100];
		point2f point;
		s_object_marker marker;
		function_b8d30(player->unit_index, 0x04000095, &marker, 1, false);
		point3f position = marker.matrix.position;
		position.z += 0.05f;
		real x = position.x;
		real y = position.y;
		real z = position.z;
		real scale = g_4b9e14.scale;
		if (scale != 1.0f)
		{
			x = scale * x;
			y = scale * y;
			z = scale * z;
		}
		vector3f transformed;
		transformed.i = g_4b9e14.forward.i * z;
		transformed.i += g_4b9e14.right.i * x;
		transformed.i += g_4b9e14.up.i * y;
		transformed.i += g_4b9e14.position.x;
		transformed.j = g_4b9e14.forward.j * z;
		transformed.j += g_4b9e14.right.j * x;
		transformed.j += g_4b9e14.up.j * y;
		transformed.j += g_4b9e14.position.y;
		transformed.k = g_4b9e14.forward.k * z;
		transformed.k += g_4b9e14.right.k * x;
		transformed.k += g_4b9e14.up.k * y;
		transformed.k += g_4b9e14.position.z;
		if (function_30710((s_camera const *)&g_4b9e14, 0, &transformed, &point, (s_view const *)&g_camera_storage))
		{
			text[0] = 0;
			wcsncpy((wchar_t *)text, (wchar_t const *)((byte *)player + 0x44), 0xff);
			text[0xff] = 0;
			parse_text(text);
			function_15e530((c_1fa50 const *)text, alpha, &point);
		}
	}
}


struct s_effect_owner;
void function_b7930(void *data, long tag_index, long object_index, s_effect_owner const *owner);
long __stdcall function_b7b40(void *creation);
void function_11df60(vector3f const *rotation, vector3f *forward, vector3f *up);
long weighted_choice_random(long tag_index, long *extra);
long weighted_choice_random_15aad0(long tag_index, long *extra);

/* retail calls 0x11df60 out of line here; its own file is built without /Ob1, so the call is kept out of line through a depth-0 helper */
#pragma inline_depth(0)
PRIVATE __forceinline void euler_vectors_get_15aad0(vector3f const *rotation, vector3f *forward, vector3f *up)
{
    function_11df60(rotation, forward, up);
}
#pragma inline_depth(255)

void __stdcall function_b9b90(long object_index, bool disable);
void __stdcall function_a7870(long object_index);

// @retail 0x15aad0
void function_15aad0(s_netgame_entry_state *entries, long index)
{
    s_netgame_entry_state *const *entries_reference = &entries;
    long const *index_reference = &index;
    byte *placement = *(byte **)((byte *)g_4e0350 + 0x124) + *index_reference * 0x90;
    long name = 0;
    long original = NONE;
    if (*(long *)(placement + 0x5c) != NONE)
    {
        /* the second case calls the folded twin of weighted_choice_random (src/unknown_19eda0.cpp) */
        switch (*(long *)(placement + 0x58))
        {
        case 0x69746d63:
            original = weighted_choice_random(*(long *)(placement + 0x5c), &name);
            break;
        case 0x76656863:
            original = weighted_choice_random_15aad0(*(long *)(placement + 0x5c), &name);
            break;
        }
    }
    long selected;
    if ((char)placement[0x14] >= 1 && (char)placement[0x14] <= 7)
        selected = ((c_engine_equipment *)*entries_reference)->choose(original, &name, (char)placement[0x14]);
    else if ((char)placement[0x14] == 8 || (char)placement[0x14] == 9)
        selected = function_15a5b0(original);
    else if ((char)placement[0x14] == 0)
        selected = function_15a640(original);
    else
        selected = original;
    if (selected != NONE)
    {
        byte creation[0xc4];
        function_b7930(creation, selected, NONE, NULL);
        *(long *)(creation + 0xc) = name;
        *(point3f *)(creation + 0x1c) = *(point3f *)(placement + 0x40);
        euler_vectors_get_15aad0((vector3f const *)(placement + 0x4c), (vector3f *)(creation + 0x28), (vector3f *)(creation + 0x34));
        if ((*entries_reference)[*index_reference].index != NONE)
            ((c_engine_equipment *)*entries_reference)->release_entry((*entries_reference)[*index_reference].index, *index_reference);
        long object_index = function_b7b40(creation);
        (*entries_reference)[*index_reference].index = object_index;
        (*entries_reference)[*index_reference].value04 = 0;
        (*entries_reference)[*index_reference].value06 = 0;
        if (object_index != NONE)
        {
            engine_object_get(object_index)->netgame_entry = (char)*index_reference;
            if ((placement[0] & 1) && selected == original)
                function_b9b90((*entries_reference)[*index_reference].index, true);
            function_a7870((*entries_reference)[*index_reference].index);
        }
    }
}


#include "object_iterator.h"
extern byte *g_4ed280;
void __stdcall function_b83b0(long object_index, bool flag);
void __stdcall function_b8460(long object_index, bool flag);
void function_17d520(void);
void contrails_delete_all(void);
void effects_delete_all(void);
void function_1073c0(void);
void function_c01c0(void);
void function_126400(void);
void function_d5560(bool skip_existing);
void function_c09c0(long mode);
void function_d5640(void);

// @retail 0x159e20
void function_159e20(void)
{
    bool clear_all = false;
    if (TEST_FIELD_BIT(engine_options()->flags_bit3)) clear_all = true;
    if (g_4e6948->mode != 4)
    {
        s_engine_player_iterator players;
        players.data = g_4e8c24;
        players.absolute_index = NONE;
        players.index = NONE;
        while (player_iterator_next_with_unit((long *)&players))
        {
            long unit = players.player->unit_index;
            function_b83b0(unit, true);
            function_b8460(unit, true);
        }
        struct { byte *object; s_type_f1af8e iterator; } state;
        dword type_mask = NONE;
        if (!clear_all) type_mask = 0xfffff83f;
        function_bae80(&state.iterator, type_mask, 0);
        while ((state.object = (byte *)function_baeb0(&state.iterator)) != NULL)
        {
            byte *object = state.object;
            long index = state.iterator.object_index;
            long current = index;
            long root = NONE;
            while (current != NONE)
            {
                root = current;
                current = *(long *)((byte *)engine_object_get(current) + 0x14);
            }
            bool remove;
            if (*(char *)(object + 0xaf) == NONE && engine_object_get(root)->netgame_entry == NONE)
            {
                switch (*(char *)(object + 0xaa))
                {
                case 2:
                    remove = *(short *)(g_4e3b44[*(long *)engine_object_get(index) & 0xffff].bytes + 0x290) == 0;
                    break;
                case 11:
                    remove = clear_all || (bool)((*(dword *)(object + 4) >> 14) & 1);
                    break;
                default:
                    remove = true;
                    break;
                }
            }
            else
                remove = clear_all;
            if (remove)
            {
                function_b83b0(index, true);
                function_b8460(index, true);
            }
        }
    }
    else if (clear_all)
    {
        struct { byte *object; s_type_f1af8e iterator; } state;
        function_bae80(&state.iterator, ~0UL, 0);
        while ((state.object = (byte *)function_baeb0(&state.iterator)) != NULL)
        {
            byte *object = state.object;
            if (*(long *)(object + 0x14) == NONE && *(long *)(object + 0xd4) == NONE)
            {
                function_b83b0(state.iterator.object_index, true);
                function_b8460(state.iterator.object_index, true);
            }
        }
    }
    if (clear_all)
    {
        function_17d520();
        memset(g_4ed280, 0xff, 0x4201);
        contrails_delete_all();
        effects_delete_all();
        function_1073c0();
        function_c01c0();
        if (g_55e4d0[g_4e9ae8->engine_index]) function_126400();
        function_d5560(false);
        function_c09c0(g_4e6948->state);
        function_d5640();
    }
}

bool function_100f00(long object_index);
bool function_161cd0(long object_index);
void __stdcall function_b8540(long object_index);
PRIVATE real const g_4448f8[2] = { 30.0f, 30.0f };
PRIVATE real const g_444900[2] = { 30.0f, 5.0f };
PRIVATE real const g_444908[2] = { 90.0f, 15.0f };
PRIVATE real const g_444910[2] = { 15.0f, 5.0f };
PRIVATE real const g_444918[2] = { 90.0f, 10.0f };

struct s_object_flags_159ac0
{
	byte unknown00[0x10a];
	word : 2;
	word bit_10a_2 : 1;
	word : 13;
	byte unknown10c[0x12c - 0x10c];
	word : 2;
	word bit_12c_2 : 1;
	word : 13;
};

// @retail 0x159ac0
void function_159ac0(void)
{
    if (g_4e6948->mode != 4)
    {
        long now = g_510c54->game_time;
        long mode = *(long *)((byte *)g_4e9ae8 + 0xc0c);
        struct { byte *object; s_type_f1af8e iterator; } state;
        function_bae80(&state.iterator, 0x81f, 0);
        while ((state.object = (byte *)function_baeb0(&state.iterator)) != NULL)
        {
            byte *object = state.object;
            long index = state.iterator.object_index;
            if ((index & 0xffff) % 30 != g_510c54->game_time % 30) continue;
            long type = *(char *)(object + 0xaa);
            if ((1 << type) & 0x1c)
            {
                bool available = true;
                long special = 0;
                if ((1 << *(char *)(object + 0xaa)) & 4)
                {
                    byte *definition = g_4e3b44[*(long *)engine_object_get(index) & 0xffff].bytes;
                    special = *(short *)(definition + 0x290);
                    available = function_100f00(index);
                }
                if (!special)
                {
                    if (*(char *)(object + 0xaf) != NONE && !TEST_FIELD_BIT(((s_object_flags_159ac0 *)object)->bit_12c_2) && available) continue;
                    if (function_161cd0(index) && available) continue;
                    if (object[0x12c] & 1) continue;
                    if (g_4448f8[mode] > (real)(now - *(long *)(object + 0x150)) * g_510c54->rate) continue;
                }
                else if (!g_55e4d0[g_4e9ae8->engine_index]->p38(index) || function_161cd0(index)) continue;
            }
            else if ((1 << type) & 1)
            {
                if (!TEST_FIELD_BIT(((s_object_flags_159ac0 *)object)->bit_10a_2)) continue;
                if (g_444900[mode] > (real)(now - *(long *)(object + 0xbc)) * g_510c54->rate &&
                    g_444908[mode] > (real)(now - *(long *)(object + 0x2e0)) * g_510c54->rate) continue;
            }
            else
            {
                if (!(bool)((*(dword *)(object + 4) >> 14) & 1) || now < *(long *)(object + 0x20)) continue;
                if (g_444910[mode] > (real)(now - *(long *)(object + 0xbc)) * g_510c54->rate &&
                    g_444918[mode] > (real)(now - *(long *)(object + 0x20)) * g_510c54->rate) continue;
            }
            function_b9b90(index, false);
            function_b8540(index);
        }
    }
}

__declspec(noinline) void function_15cba0(long mode);

// @retail 0x15cba0
void function_15cba0(long mode)
{
    switch (mode)
    {
    case 1:
        {
            s_game_engine_globals *globals = function_xaee93d();
            *(long *)globals->unknown70 = g_510c54->game_time;
            function_157a80();
            c_engine_peer *engine = game_engine_get();
            if (engine && g_4e6948->mode_180 == 4) engine->p3();
        }
        break;
    case 3: function_159e20(); break;
    }
}

// @retail 0x157ae0
void function_157ae0(void)
{
    s_game_engine_globals *globals = function_xaee93d();
    if (game_engine_get())
    {
        memset(globals->unknown70 + 4, 0, 0x6c);
        globals->value_e0 = *(short *)((byte *)g_4e6948 + 0x190);
        if ((short)globals->value6e > 0)
        {
            function_159e20();
            globals = function_xaee93d();
        }
        if (g_4e6948->mode != 4)
        {
            function_15dc40();
            function_15ad30(globals->netgame_entries);
            globals = function_xaee93d();
            s_statborg *table = game_engine_statborg_inline();
            if (table) function_1e97b0((s_object_values *)table);
            globals->flags |= 0x20;
        }
        if (g_4e6948->mode != 4 && g_510ca0) g_510ca1 = false;
        function_157a80();
        game_engine_get()->p3();
    }
}



#include "unknown_030290.h"
#include "unknown_163110.h"
#include <math.h>
extern long g_4e64a8;
void function_36580(void);
void function_36880(s_short_rectangle const *rectangle, color4f const *color);
void function_161420(long player_index, real alpha);

// MiniMax D (11-10): no new form, no lower score (2); retail stores the x87 power (fstp dword ptr
// [esp]) before the player copy (mov edx, ebx) in front of the 0x161420 call, and every argument
// form tried here leaves the copy first; the callee's declaration is in another file.
// MiniMax S (11-10): matches; the power is computed into a named real local (real power = pow(intensity, 1.9f);) and passed on, so the x87 argument store (fstp dword ptr [esp]) precedes the player copy (mov edx, ebx) before the 0x161420 call, as in retail; nothing differs any more.
// MiniMax C (11-10): no new form, no lower score (2); the player copy (mov edx, ebx) still precedes the x87 argument store (fstp dword ptr [esp]) before the 0x161420 call where retail stores the power first, and a double power expression with a cast to real measures 2; the callee's declaration in src/unknown_1600f0.cpp fixes the argument order.
// MiniMax D (11-06): no new form, no lower score (2); the only difference is still the order of the
// player copy (mov edx, ebx) and the x87 argument store (fstp dword ptr [esp]) in front of the
// 0x161420 call. This round a braced named power local (real and float), the power computed before
// the test, a cast on the power and a cast on the index all measure 2 and leave the copy first.
// MiniMax C (11-06): no new form, no lower score; a named power local still leaves the player copy
// (mov edx, ebx) ahead of the x87 argument store (fstp dword ptr [esp]), where retail stores the
// power argument first.
// MiniMax H (11-04): no new form, no lower score; the x87 store still comes after the player register.
// MiniMax R (11-01): no new form, no lower score; the single difference is that retail stores the
// x87 power argument (`fstp dword ptr [esp]`) before it loads the player index into EDX, while
// ours loads EDX first.
// MiniMax R (11-01): no new form, no lower score; the two-instruction order before the 0x161420 call
// stays as it is.
// score 2 (was 2): final player register setup precedes the x87 argument store; frame and other instructions agree.
// value-initialized iterator 158; entry workspaces 42; draw dimensions 24; immutable user 24;
// frame pointer 173; global optimization disabled 242; float consistency 42; force-inline fraction 24.
// Double power expression/result 24/51; shared RGB setter 130; alpha-last 24;
// rectangle-first 118; setter/power 130; branch-assigned intensity 62; combined output fill 130.
// Actual flag/tick/both lvalues, timer receiver/receiver with lvalues, shared mask,
// mask with lvalues/mask with receiver 24/24/24/24/24/164/164/164.
// Fade by if 127; nested target test 24; power into intensity 2; float pow overload 2;
// early return for no intensity 4; fraction straight into intensity 52; noinline
// 0x161420 declaration 2; a 600 s permuter run (39 tries), none below 2.
// Wide fraction/intensity/both 101/136/136; independent clamps 2; upper first 8; entry intensity/both scalars 2/2; wide upper-first 136.
// score 2 (was 2): final fstp/player order remains; force-inline panel declaration 2;
// power-base/fraction names 2/2; const alpha 2; intensity declared first 2; scoped power 2;
// power into alpha/assignment expression 2/2; terminal player guard 2; power declared first 2.
// @retail 0x159880
void function_159880(void)
{
    s_game_engine_globals *globals = function_xaee93d();
    if (game_engine_get())
    {
        long local_user = g_4b9ed8;
        long player_index = NONE;
        if (local_user != NONE)
        {
            player_index = g_4e8c20->entries[local_user];
            byte *ticks = (byte *)globals + 0xf5 + local_user;
            if (globals->timer_flags & (1 << local_user))
            {
                if (g_4e64a8 > 0)
                {
                    long limit = death_seconds_to_ticks(3.0f);
                    ++*ticks;
                    if (*ticks > limit) globals->timer_flags &= ~(1 << local_user);
                }
                else globals->timer_flags &= ~(1 << local_user);
            }
            else *ticks = 0;
            if (player_index != NONE)
            {
                s_engine_player_iterator iterator;
                iterator.data = g_4e8c24;
                iterator.absolute_index = NONE;
                iterator.index = NONE;
                while (player_iterator_next_with_unit((long *)&iterator))
                {
                    long target_index = iterator.index;
                    if (target_index == player_index) continue;
                    real alpha = function_159690(player_index, target_index);
                    if (alpha > 0.0f)
                    {
                        function_159250(target_index, alpha);
                    }
                }
            }
        }
        real fade = local_user == NONE ? 1.0f : function_xaee93d()->timers[local_user];
        if (fade > 0.0f)
        {
            color4f color;
            color.alpha = fade;
            *(point3f *)&color.red = *g_468718;
            s_short_rectangle bounds;
            bounds.left = 0;
            bounds.top = 0;
            bounds.right = (short)(g_4b9dd6 - g_4b9dd2);
            bounds.bottom = (short)(g_4b9dd4 - g_4b9dd0);
            function_36580();
            function_36880(&bounds, &color);
        }
        if (player_index != NONE)
        {
            real alpha = local_player_fraction(local_user);
            real intensity = alpha;
            if (intensity < 0.0f) intensity = 0.0f;
            else if (intensity > 1.0f) intensity = 1.0f;
            if (intensity > 0.0f)
            {
                real power = pow(intensity, 1.9f);
                function_161420(player_index, power);
            }
        }
    }
}



void __stdcall function_d6bc0(long object_index);

// score 29 (was 29; 52 before): the failed-schedule paths `continue` to the loop latch where retail falls into the countdown block
// (the extra 4 bytes are near jumps), the schedule's index test uses the local where retail compares entries[i].index,
// and case 1 reads into CL where retail uses AL. Earlier at 52 (was 52): native frame 0x18 and 869-byte length; initial
// scenario/rate stores, cached index test,
// case-1 CL versus AL (the same cause as the index test) and removal index reload remain; the kind admission order
// (kind == 0 first, then 1..7, one tail-merged dispatch) now agrees through the switch in each kind arm. Earlier at 60
// (was 97): case-1 CL versus AL, modifier admission order and removal index reload remained. Earlier at 112: timer at +0x20
// and entry-base reloads agreed, 872/869 bytes; scheduling materialized the case-1 Boolean.
// Match-only recipe, score 7 at retail's length: replace `bool schedule = true; if (index != NONE)` and case 1 below with
// `bool schedule; if (index == NONE) schedule = true; else { schedule = false; switch ... case 1: if (bit) schedule = true; break;
// case 0: if (mask && bits) schedule = true; else { ...; schedule = d > 1.0f; } break; }`, the modifier switch written out in each
// kind arm (or a forceinline helper taking &delay) and d6bc0 given `entries[i].index`. Then only two spots differ: the same index
// test, and `mov cl` for retail's `mov al` in case 1. It is a flag set by an `if` where `schedule = bit` is the direct form, so it is
// not kept without a byte match. The `if ... else schedule = false` spelling of case 1 is 21, `if (!bit) schedule = false` with
// d6bc0 given index 52 (861 B).
// MiniMax C (11-04): no new form, no lower score; a bool schedule (167), the timer pointer hoisted to the loop top with its store there (155) and split +0x12c bit tests (144) are worse.
// MiniMax R (11-01): no new form, no lower score; retail's extra frame slot for the timer pointer
// and its shift-then-test flag reads stay out of reach here.
// Earlier: Frame 0x14 versus 0x18; timer spill and entry-base reloads remain.
// Frame 0x14 versus 0x18 and timer/base homes remain; delay/reset/radius
// inline or noinline declarations, separately and together, all 167.
// Earlier: Frame 0x14 versus 0x18 and countdown/base homes remain; shared
// Frame 0x14 versus 0x18 and timer/base homes remain.
// Earlier at 167: Frame 0x14 versus 0x18 and countdown/base homes remain; shared
// reset/scheduling/both displacement producers 175/167/175; outer short index 167; outer countdown
// pointer 167; pointer with reset/scheduling/both 175/167/175.
// frame 0x14 versus 0x18; timer/base homes and scheduling layout differ.
// reset-counter pointer 198; scalar reset counter 204; two-mode if dispatch 172;
// nonpositive countdown skip 175; size optimization 298; if dispatch with bool schedule 195.
// Frame 0x14 versus 0x18; timer/base homes and scheduling joins remain. Native placement record 175; named time slice 175; mode case order 175; explicit real defaults 175; positive slice guard 175 (fast).
// frame 0x14 versus 0x18, timer/base homes and schedule joins remain;
// type result before engine 167f/plain; engine consumer scope 167f;
// timer reference / read-only object / scheduling handle / entry-test result / distance results / combined 175/175/175/175/175/175f.
// Round 173 on the retained query-result order: external entry reference 221; mode if dispatch
// 164 (three-point gain rejected); conditional reset counter 195; long modifier 184; byte kind 168.
// Frame 0x14 versus 0x18 and timer/base homes remain.
// Positive reset-count predicate 194 (frame 0x18); object-wait predicate 171;
// both predicates 194; reverse modifier cases 167; native word modifier 163 (plain).
// Word schedule 161 (two-point gain rejected); native rate with repaired query/modifier carriers
// 221; entry indices at use 163; direct countdown field 169; native kind byte with word modifier
// 164. Frame 0x14 versus 0x18 and timer/base homes remain.
// Round 201: Reset-only entry pointer 190; later timer after query recovery 166 (one-point gain rejected); native bool schedule after query recovery 184; type result before slice 223; scenario global at use 231.
// Native scheduling/activity/both bits 167/204/204; full native object fields 204;
// Boolean schedule with bits 216; bits with late timer 204; full fields/late timer 204; direct countdown/bits 214.
// Round 138: word kind 157 plain kept; native int delay 163; signed/unsigned byte schedule
// 180/180; word kind with either byte schedule 168/168; readonly preset 163; word kind and
// readonly preset 157. Frame 0x14 versus 0x18 and timer/base homes remain.
// Round 323: complete staged sums 166; all named squares 157; named squares with
// staged sums 168; displacement role names with sums 166; common sum workspace 166; common
// squares and sum 168; shared point differences with staged sums 153; common vector and sum
// 153. Independent vector/sum form kept after plain validation; frame and timer/base homes remain.
// Round 329: eligibility inline/noinline, creation inline/noinline, both inline/noinline,
// all five call boundaries inline/noinline: all 153; every declaration restored.
// Round 142: scheduling-scoped timer 148; eligibility-scoped timer 153; wide reset
// with those timer scopes 188/191; scheduling-scoped word/bool schedule 144/167;
// scheduling-scoped positive reset bool/long 201/198.
// Round 206: Nested expiry query/admitted removal 153/153; independent expiry index with either 153/153;
// nested removal eligibility alone/with query/with admission 153/153/153; independent index plus nested removal 153.
// Round 166: Complete entry/placement/both byte displacements 172/315/306;
// with direct countdown 175/325/324; both with later timer/native reset result 324/272.
// All fast versus unchanged 153; complete original body restored.
// Round 169: Countdown/spawn timer homes, each with independent displacement/accumulation
// role names in all four combinations, 153 each. Frame 0x14/0x18 and timer/base homes remain.
// Round 331: typed scenario/equipment views 153f; time-slice field at each use 243f;
// views plus field 243f; shared squared length at first/second/both tests 153f each;
// shared dot products 153f; views/field/length together 243f. All eight restored.
// Round 144, word-schedule/shared-displacement graph: native eligible entry 176f;
// external timer reference 144f; both 176f. Countdown-only timer pointer/reference,
// each with eligible entry, and earlier entry with countdown reference: all 176f.
// Original body restored; frame 0x14/0x18 and independent timer spill remain.
// Round 146: Reset short/word/byte/signed-byte carriers 195/195/144/144; with a complete retained radius
// 230/230/228/228. Original observations and body restored.
// Lane 3 r142: retail never keeps `entries` in a register and holds the timer pointer in edi (sixth
// frame slot); ours keeps `entries` in edi and folds the timer. A c_engine_equipment method 144;
// `entries` read through its address 144; timer pointer before the reset block (used there) 155;
// char kind with long modifier 178; timer pointer at the loop top 249.
// Round 295: true-default reset 151; complete distance/query result 144; both 144;
// entry storage for placement/object/index, all three, all plus schedule: 144 each.
// All original producers and body restored; frame and timer/base homes remain.
// Round 225: reset-counter pointer/reference, before query/at update,
// with ordinary/entry countdown declarations: 174/172/174/172/174/172/174/172.
// Original field reads and body restored; independent timer home remains missing.
// Round 129: retail decides the schedule by control flow (no 0/1 value), tests bits 0 and 1 of +0x12c
// separately (a bitfield-style read), compares the kind as a byte and switches on a long modifier.
// Bits 0/1 written as two tests, bit 2 as a shift and both 144/144/144 (VC folds them to `& 3`);
// bool schedule set by if/else or true-default 173/173 (860 B, aligned 84 -> 82: the schedule
// block then follows the distance test as in retail); on it long modifier with char kind / long
// modifier / char kind 188/181/184 (844/851/849 B, aligned 79/84/77).
// Lane 3 r173 (fast): the timer folds because `entries` stays re-derivable; a timer pointer formed
// from a volatile read of `entries` gives frame 0x18, the timer in EDI/[esp+0x20] and every
// reload as retail: 132 (873 B), plus `scenario` declared before the rate 130, leaving only the
// index test reloading `entries` (retail reuses the timer's load); the volatile read is kept
// only with a byte match. On the original timer: bool schedule `= index == NONE` with the two
// +0x12c bits and the +0x10a bit as TEST_FIELD_BIT 160 (879 B; retail's bit tests); default
// false with the index test as an arm 154; case 1 written first 154; case 1 and the distance as
// `if (...) schedule = true` 164 (869 B, retail's threaded decision); char kind + long modifier
// 177 (856 B); modifier switch in an inline helper 174 (inlined once), forceinline 178 (retail's
// tail-merged switch, `add eax, eax` for the shift), helper with a result local 178, helper
// writing the delay through a pointer 178 (`shl eax, 1`; 45 differing instructions once aligned,
// against 84 at the start); `entries` read once through its address 178, at every use 178; an
// entry pointer at the loop top 174; volatile reads at the three uses after the schedule 163
// (the timer is rematerialised from the stack argument); the volatile read into a named base
// local for the timer and the index test 133 (the base takes EDI and the timer folds again).
// Lane 14 r22 (fast): an entry pointer after the reset block for the timer and index reads 144
// (folded, identical); the timer as a reference 144; a long schedule 148; the timer pointer declared
// before the reset block but not used there 209 (882 B: frame 0x18 and the timer survives as a
// variable, but it is formed before the reset block where retail forms it at the zero test);
// that pointer declared ahead of the index read 209.
// Round 215: modifier cases (1, 3, 2) 144; modifier cases (2, 1, 3) 144; modifier cases (2, 3, 1)
// 144; modifier cases (3, 1, 2) 144; modifier cases (1, 3, 2), reversed scheduling cases 144;
// modifier cases (2, 1, 3), reversed scheduling cases 144; modifier cases (2, 3, 1), reversed
// scheduling cases 144; modifier cases (3, 1, 2), reversed scheduling cases 144.
// Round 266: eight dependency-safe initial tag/preset/rate/scenario declaration orders
// 233/231/231/233/233/231/231/231. Original input observations and full body restored;
// frame 0x14/0x18, independent timer spill and entry-base reloads remain.
// Round 232: Complete conditional modifier selection with short/short, short/long, signed-
// byte/short and signed-byte/long kind/modifier carriers 159/144/156/160; branch-defined default
// selection with the same carriers 159/144/156/160. Frame 0x14/0x18 and the independent timer
// home remain.
// Round 496: Countdown value owning both zero scheduling and positive expiry, short/long
// storage with word/Boolean schedule and short/byte-kind plus word/long modifier:
// 156/168/169/176/161/172/183/190. Original timer observations and body restored.
// M283: Retained divisor/scenario/preset lexical spill-home subsets 1-7 score 144 each; all three with the initial tag receiver renamed 144.
// Original names and body restored; frame 0x14/0x18, independent timer home and entry-base reloads remain.
// Round 153 (lane 4, fast): zero test and schedule store through the field with the timer pointer formed
// only for the countdown 176 (879 B; frame 0x18 but the new slot holds the index); the pointer defined before
// a field zero test 176 (879 B); object pointer at the top of the loop body 229 (878 B); index at function
// scope 144; countdown declared at the top of the loop body 144.
// N295: Multiply-used placement-point/object-point/live-radius pointers, subsets 1-7,
// 144/189/189/239/239/245/245; all with read-only point receivers 245. Original body restored;
// frame 0x14/0x18, independent timer spill and entry-base reloads remain.
// Object-point storage recovers frame 0x18 at 189/872 bytes but worsens the register lifetimes.
// N304: Unsigned-word schedule/kind/modifier domains, seven subsets then all
// with immutable kind, 144 in all eight forms. Original signed-word producers
// restored; frame 0x14/0x18, timer spill and entry-base reloads remain.
// Round 479: Independent long countdown after scheduling with short/bool schedule, short/signed-byte kind
// and short/long modifier combinations: 158/179/167/184/173/184/182/189. Original short countdown and selection
// domains restored; frame 0x14/0x18 and independent timer spill remain.
// M327: Native entry-record cursor with body/outer receiver and pointer/reference/direct/early-used timer:
// 242/242/242/246/242/242/242/246, frames 0x1c versus retail 0x18, extents 879/882 versus 869.
// Original indexed body restored; independent timer spill and entries-base reloads remain.
// N335: Complementary waiting decision, bool/byte/short/long with comparison default:
// 168/168/150/154; exhaustive branch default: 168/168/150/154. NOT kept: unmatched complementary
// result carriers all regress. Original schedule, timer observations and complete body restored;
// frame 0x14/0x18 and timer/base homes remain.
// Lane 14 r53 (fast, aligned counts in brackets; baseline 144 [84]). Applied together, not kept (score rises): the
// timer field read directly at every use (no pointer) gives retail's lea, its spill and frame 0x18: 176 [87]; with no
// schedule temporary in the block, schedule a bool defaulted true and threaded, 188 [79]; with a short modifier
// 184 [77], a signed char kind 188 [79], a short/long schedule 184/186 [80/81]. Direct timer plus that block 184 [71],
// short modifier 178 [69]; case 1 placed first or second, or the distance as assignment/if, 191/184/182/178
// [60/58/65/63]; word bitfields tested with TEST_FIELD_BIT on 0x12c/0x10a give retail's bit tests: 157 [53],
// through a const pointer 158 [49] (861 B), dword bitfields 158/152 [55/55], byte bitfields 188 [58]; modifier
// zero in an else arm [49] against an initializer [53]. On the 158 form: `(void)&entries` 158, entries read through
// its address at every use 158 [49], a second index local 158, the countdown forms 158, 158. Left: EDI holds
// entries across blocks where retail reloads it into a scratch at each use and holds the timer in EDI (8 bytes),
// the case 1 branch polarity, the modifier default's thread, the pool read ahead of the index.
// Lane 14 r55 (fast): the timer pointer formed from a const volatile read of the `entries` parameter with scenario
// declared before the rate 180 (884 B: frame 0x18, but the timer slot lands between object and preset where retail's
// sits between rate and scenario); the timer renamed 180 (no move); `if (*timer > 0) { if (--*timer == 0)` 144 (same
// code); the modifier as a nested ternary 159 (874 B); the object lookup indexed by `(word)index` 182 (movzx).
// M346: Actual eligibility-query outcome at its original admission test,
// bool/byte/char/signed-char/short/word/int/long: 144 each, exact 869-byte extent.
// Frame remains 0x14 versus 0x18; timer spill and entry-base reloads remain. Original body restored.
// Lane 13 r58 (fast): the schedule's two index tests written on the `index` local 159; d6bc0 given `index` 148;
// both 165 (863 B); the timer pointer formed with the index read and used for the reset block's `= 1` 155 (872 B);
// a bool schedule with the same initializer 167 (862 B). Retail's frame order (pre-push): object 0, preset 4, i 8,
// rate 0xc, timer 0x10, scenario 0x14; ours has no timer slot.
// B395: Actual reset-counter result feeds store/threshold, short/long conditional/branched
// producers with scheduling/expiry timer lifetimes: 172/175/172/175/159/181/159/181.
// NOT kept: all regress; original memory counter, timer observations and complete body restored.
// P314: Counter-increment waiting ownership instead of reset-success, bool/byte/short/long
// with branch-owned/short-circuit distance-query producers: 203/187/203/187/201/181/200/180.
// All regress and exceed retail length; original reset, timer observations and body restored.
// F360: Both squared-distance j/i tails as plain real-vector reverse loops, four signed for/while inductions:
// 265/265/199/199/265/265/199/199. NOT kept: no native frame/timer repair.
// Original complete body and helpers restored.
// N357: Positive mode/time-slice/eligibility admissions, seven subsets and complete graph with outer timer declaration:
// 144/144/144/144/144/144/144/144. NOT kept: no byte match from these source forms.
// Original executable source restored; Frame 0x14/0x18, independent timer spill and entries-base reloads remain.
// N359: Complete expiry-deferral/removal/creation join in bool/byte/char/signed-char/short/word/int/long:
// 144/144/144/144/144/144/144/144. NOT kept: no byte match; complete original body restored.
// Frame 0x14/0x18 and independent timer/entry-base ownership remain.
// B449: Independent entry/current phase remainders in long-long/short-long/long-short/short-short,
// current-first then entry-first: 144/157/151/151/144/157/151/151.
// NOT kept: no exact phase-lifetime repair; original divisions, loop, timer observations and body restored.
// Round 152 (m3 lane 5, fast; [m, x] masked and exact aligned counts, start 144 [84 exact]). Timer field read at each use with the
// schedule rebuilt from retail's map 184 (848 B) [20, 59]; scenario ahead of the rate, modifier zero in an else arm 179 [20, 55]; word
// bitfields on +0x10a, +0x12c 144 (871 B) [14, 48], byte bitfields 179 (fold to `& 3`). On that: true default, arms clearing it 156
// [6, 40], case 0 first 138 (869 B) [13, 47], false default, arms setting it 155 [5, 39]; forceinline modifier helper by value 172 (858 B)
// [6, 40] (`add eax, eax`), through a pointer 172 [5, 39] (`shl eax, 1`), the switch written out in each kind arm the same with no helper.
// Named timer ahead of a field zero test 172 [5, 39], through `*timer` 177 (854 B) [15, 41] (folds). The index test on the local is what
// flips the allocation: 7 [1, 4]. It needs one fewer `entries` use at that weight: `((long *)timer)[-1]` also flips (22, `[edi - 4]`);
// d6bc0 given index alone 175 [6, 38], both 45 (862 B) [3, 9], index read in both tests 171, no second index read 243 [28, 101].
// With the field test, none flip it: timer reads added 172/172/172, entry pointer at the zero test 172/177/177/172, reset count pointer
// 183, in each arm 172, read into a local 172, second lookups through index 172/288/279, `__assume` on index 197/197/197, two index
// variables 172, index or object at function scope 172/172. Grid on the 7 base (init, case 1, case 0): direct/if/if 156 (877 B) [11, 40],
// direct/if/assign 140 [13, 13], direct/assign/assign 137 [13, 16], direct/assign/if 110 (869 B) [8, 16], false/assign/if 124 [10, 10],
// false/assign/assign 129 [11, 11], false/if/assign 7, false/if/if 7, true/assign/assign 129 [11, 11] (kept), case order in any of five
// placements 129. Written-out body in a forceinline helper with one call per arm, no flag: 415 (1029 B). All callees matched.
// Kept form's spellings: the modifier switch in each kind arm 129 (877 B) [11, 11], one switch with the zero in an else arm 134 [13, 13],
// with an initializer 132 [12, 16]; d6bc0 given index on those 121/125/110 (872 B) [12, 19]. On that scenario read ahead of the rate is
// retail's store order but gains only 2: main's order kept, 112 (872 B) [12, 20]. Short modifier 128 (877 B) [13, 17], short kind 185 (869 B) [17, 52].
// T63: On the native-frame/signed-byte-kind graph, timer address at scheduling/index/
// entry/placement/eligibility, separate scheduling-expiry pointers, scheduling-only/expiry-only:
// 170/233/229/229/233/112/112/112. NOT kept: ties/regressions; original complete body restored.
// T65: Complete branch-owned scheduling without an entry initializer,
// bool/byte/char/signed-char/short/word/int/long: 112/112/112/112/133/133/130/130.
// NOT kept: ties/regressions; original complete body restored. Native frame/timer agree;
// initial scalar stores, scheduling branch ownership and entry observations remain.
// P363: Complete zero-timer scheduling rejection with real continues: original countdown, switch case 1/0 first
// 97/97, mode-if 1/0 first 102/126; countdown owning both zero/expiry samples 97/97/102/126.
// Kept the original-case-order switch and original countdown, 112 -> 97 plain/full, 869/869 bytes. No scheduling
// flag, new local, arithmetic or call-tuple change; rejected zero timers skip the expiry guard.
// P366: Native scheduling/removal entry observations 152/104, both 147; separate reset/expiry index scopes
// with scheduling field and cached/direct removal 93/147; complete direct index observations 147;
// scoped/native-observation metadata home names 93/147. NOT kept: the four-point scope gain is below margin,
// all other forms regress. Original complete body restored; native frame/length agree, index observation and
// scalar schedules remain.
// P368: Modifier exists only for admitted kinds 0..7; native long branch producer 60 plain,
// signed-byte/short/word 98/97/97; conditional long/byte/short/word 98/98/98/82. Keep only
// original-long branch scope: no default XOR, native ECX dispatch, frame 0x18 and 869-byte length.
// Zero-kind comparison order, initial stores, cached index/case test and removal reload remain.
// P370: Complete zero-first modifier with one shared dispatch, branch/conditional producer,
// signed-byte/short/int/long kind: 77/86/82/82/77/86/82/82. NOT kept: all regress and
// grow beyond native 869 bytes; original admitted-scope modifier and complete body restored.
// P372: Actual scheduling-mode selector in short/word/long/dword, declared at the switch
// or bare at iteration entry, observed at the original switch: 60/61/60/60 twice.
// NOT kept: no exact native selector/index recovery; complete original body restored.
// Native frame/length agree; initial stores, cached index and case-byte/dispatch layout remain.
// P375: On the admitted-long-modifier graph, complete scheduling rejection reaching the native countdown
// guard, bool/byte/char/signed-char/short/word/int/long: 109/109/109/109/132/132/129/129. NOT kept: no byte match;
// rejection-state transport regresses and grows from native length. Original complete body restored.
// P377: Pure eligibility boundary returning bool/byte/char/signed-char/short/word/long/dword,
// separate from delay production: 60/60/60/60/60/60/60/60. NOT kept: unchanged native index/byte-branch differences;
// the single-caller helper is disallowed. Original complete body restored.
// Round 96 (m3 lane 9, fast; aligned counts in brackets): the modifier switch in each kind arm, 60 -> 52 (869 B) [11], kept. On
// main's continue form: scenario read ahead of the rate 58; the tail reading the field at each use (test, 0x158ff0, 0xd6bc0) with
// the loop-top local kept for the first block and schedule test 37 (872 B), with the per-arm switch 31 (873 B) [5], plus scenario
// first 29 (873 B) [4: the index test and case 1 only; the extra bytes are near jumps, because a failed schedule `continue`s
// where retail falls into the countdown block, which the flag form gives]: not kept, a hand-reload mix (the schedule test still
// reads the loop-top local after the first block's calls); 0xd6bc0 given the field alone 37 (872 B), same mix; tail field with
// the per-arm switch but 0xd6bc0 on the local 206 (879 B); the field at every use 170 (862 B), with scenario first and the per-arm
// switch 167 (863 B); the local up to the first call and the field after it everywhere 169 (863 B). The 7 recipe rebuilt on this
// body (flag form, per-arm switch, 0xd6bc0 given the field, scenario first) gives 7 [1, 4] again. On it the schedule test on the
// field 172 (858 B) [39], no index local at all 172, the index as a `long const &` to the field 172 (forwarded), the tail reading
// the field 172; with the field test case 1 takes retail's AL, so only one allocation choice is left: our timer shares EBX with
// the index and a cross-block `entries` CSE takes EDI, where retail keeps the timer in EDI and reloads `entries` at each use.
// A grid on that field-test form: object, index, placement at function scope and a tail-only index local, each with and without
// scenario first: 172 with scenario first, 174 without, in every combination; scopes do not move it.
// P379: Admitted-scope zero-or-positive kind admission, signed-byte/short/int/long, then nested upper/lower
// admission: 68/71/69/69/103/98/103/103. NOT kept: no native admission/byte/index equality; all original
// dispatch, timer observations and complete body restored.
// T71: Native-frame/admitted-modifier rate/scenario/preset lexical homes, seven subsets and
// complete ordinal roles: eight 60s, 869/869 bytes. NOT kept: no initial-store or case-byte
// repair; original names and complete body restored.
// T73: Actual eight-kind switch with one shared modifier dispatch, zero/positive group first,
// signed-byte/byte/short/long selectors: 97/97/97/97/98/98/98/98, all native 869 bytes.
// NOT kept: no native admission/index repair; original admitted modifier and full body restored.
// P389: Complete positive scheduling admission from a once-observed if/else mode,
// bool/byte/char/signed-char/short/word/int/long on the per-kind modifier graph:
// 168/168/168/168/182/182/186/186. NOT kept: no exact native frame/home recovery;
// original complete body, observations, helper and call graph restored.
// P391: Abandonable initialization phase reaching the shared countdown, mode 1/0 first,
// short/word/int/long selectors: 57/57/51/51/94/94/95/95. NOT kept: no exact match;
// best gains one and every extent shortens away from 869. Original full body restored.
// Round 61 (m3 lane 2, fast; baseline 52): the 7 recipe rebuilt on this body is 7 again (869 B) and its field-test variant 172
// (858 B). 0x158ff0 takes its index in EBX, so the loop-top index and the tail's reload both sit there; in the 172 form the
// `entries` argument becomes a register variable in EDI (reloaded after each 0x15f060 call, which takes EDI) and the timer
// address takes EBX between the two index ranges, where retail never keeps `entries` in a register. On the 172 form: an entry
// pointer for the iteration declared at the loop top 172 (same code; on the 7 form 7, same code), the countdown through the
// field with no local 172, the schedule flag declared at the loop top 172, the tail as if/else arms without the continue
// 172, a `*const` parameter 172, a long loop counter 237 (877 B); diagnostic, the tail testing the field but passing the
// loop-top index to 0x158ff0 207 (878 B, frame 0x1c: the index goes to memory instead of holding EBX). Body unchanged.
// Round 142 (m3 lane 7, fast with 0x15c150 and the callees): the 7 recipe rebuilt is 7 again (left: the index test on the
// local where retail reloads the field, `cmp dword [eax+esi*8], -1`, and case 1 in CL). New on it: the flag started from
// the field test (`bool schedule = entries[i].index == NONE; if (!schedule) switch ...`) 154 (863 B); true-default
// cleared by the field test 172 (858 B); a named timer pointer from the zero test with the local test 178 (853 B);
// diagnostics `(void)&entries` and the field test read through the parameter's address 172 (same code: `entries` still
// becomes a register variable in EDI from the reset block on, the timer in EBX). Re-measured listed forms: the field
// test 172 (858 B); 0xd6bc0 given the local 175; the countdown's index in its own local 172; the timer through `*timer`
// with the field test 177 (854 B).
// Lane 12 r105 (fast): the 7 recipe rebuilt is 7 again (869 B; left the index test, `cmp ebx, -1` for retail's field compare, and
// case 1 in CL); without scenario first 9. With the field test 172 (858 B): `entries` takes EDI from the loop top (reloaded after
// the 0x15a090 and 0x15f060 calls, which take EDI) and the timer EBX, where retail keeps the timer in EDI. On the 7 form: the tail
// reading the field at each use with no reassignment 7 (same code), with the field test 172; 0x158ff0 given the field in the reset
// block 7, with the field test 172; the reset counter through one `short *` 182 (857 B), with the field test 183 (851 B); the field
// test with the tail on the loop-top index 201 (873 B, frame 0x1c). A permuter run on the 7 form (600 s, 16 tries on a loaded
// machine, full-image baseline 931 s): none below 7.
// Round 69 (m3 lane 15, fast): the 7 recipe rebuilt is 7 again, its field-test variant 172 (858 B); a 600 s permuter run on
// the 7 form (11 tries on a loaded machine) found nothing below 7. On the 7 form: the schedule test on the field with the
// expiry block testing the loop-top index without a re-read 201 (873 B, diagnostic); the schedule decision in a forceinline
// bool helper taking (entries, i, placement, object) and testing the field itself 172 (858 B: the inliner folds the helper's
// parameter into `entries`, which again takes EDI); that helper taking a const entry pointer 172; the field test with the
// arms the other way round 172; the field test with 0x15aad0's `*const *entries_reference = &entries` read once at the
// 0x15aad0 call 172 (same code). Left as before: only the index test on the local keeps `entries` out of a register.
// Lane 6 r167 (fast, base 52, aligned 14, masked 6: the scenario/rate store order, the schedule index test on the
// local where retail reads the field, case 1 in CL, 0xd6bc0 on the local): case 1 as `if (bit) break; continue;` 53;
// case 0 as an early `break` on the bits with the distance test after it 52 (same code); the countdown's removal as
// `if (type != 1 || !a && !b) d6bc0(index); else { ...; continue; }` 52 (same code), with the type test as a nested if
// 52 (same code); the reset distance as `reset = !(d > 100) || function_15f060(...)` 52 (same code).
// M3 lane 13 r81 (fast, base 52; the 7 recipe rebuilt is 7 again, its field-test variant 172 at 858 bytes): with the field
// test `entries` is loaded into EDI at the loop top's index read and kept there (reloaded after the EDI-argument calls), the timer
// moves to EBX; retail never enregisters `entries` and keeps the timer in EDI. On the field-test form: the reset counter as one
// conditional store `= reset ? 0 : value + 1` 182 (851 bytes); the countdown as `if (value04 > 0) { if (--value04 == 0)`,
// the object lookup given the field with the local kept for the test, the index re-read into the same local just before
// the schedule test: 172 each (the field test's code). On the 7 form: case 0 written before case 1 7 (same code). On the kept
// body: the reset counter as that conditional store 225; `long type = engine ? engine->p0() : NONE` 205; the 0x12c bits
// tested bit 1 first 116 (first difference +0x5a); the engine pointer declared before `type` 83; the countdown in place
// 52 (same code). Kept, same code: both squared distances through the existing dot3f 52. Re-measured: true default cleared
// by the field test 172, a named timer pointer for the zero test, delay, countdown and continue 178.
// MiniMax R (11-11), 52 -> 29: the countdown block reads entries[i].index at each use instead of a copy in a
// local (kept). With the switch's skip paths also jumping to the countdown block through a label (a goto; no behaviour
// change, value04 is 0 there) it scores 7: that form is match-only and not kept (coordinator 11-11). R on the 7 form: the
// scenario pointer is stored before the countdown period as retail does; left: the switch's index test compares the local
// with -1 where retail compares the field itself, and the case-1 bit test uses CL where retail uses AL.
// Round 110 (m3 lane 16, fast with 0x15c150 and the six callees, all matched each time; base 29): R's goto form
// re-measured 7 (869 B); on it the schedule test reading entries[i].index 172 (858 B, `entries` again taken into a register,
// as on the flag recipe); on it the 0x10a bit as a one-byte bitfield 125 (864 B: `test byte ptr [edx + 0x10a], 4`, so
// retail's shift-and-test needs the word field). The direct-assignment flag (`schedule = bit;`, `schedule = d > 1.0f;`,
// default `schedule = false`) re-measured on this base 129 (877 B, round 152's true/assign/assign). Every failed schedule
// in retail falls into the countdown block, so no `continue` spelling reaches it; the two non-continue shapes are the flag
// recipe and the goto, both match-only at 7.
// Round 237 (m3 lane 3, fast with 0x15c150 and the six callees, all matched each time unless noted; base 29): the label
// form re-measured 7, with the schedule test on entries[i].index 172 (858 B). In the 172 listing the timer address is
// coloured before `entries` and takes EBX (free once the loop-top index dies, still spilled to its slot), and `entries`
// then takes EDI; with EBX held (the local test, or a diagnostic where the object takes it) the timer takes EDI and
// `entries` stays in memory as in retail. On the label + field-test form: the countdown block re-reading the index into
// the loop-top local 172 (same code), with 0xd6bc0 given that local 175; the function as a c_engine_equipment method
// 172 (same code); the schedule test's index through a forceinline accessor returning the entry 181, the zero test and
// the index test both through it 172, an accessor returning the object index 172, that accessor at every index read
// 172. The zero test and the schedule decision in one condition around a forceinline bool predicate holding the mode
// switch 139 (869 B), with the index test on the loop-top local 129 (877 B), nested under the zero test 139.
// Diagnostics: without the 0x15aad0 call 179, without the `value04 = 1` reset store 200, without the 0xd6bc0 call 181
// (`entries` still in EDI, so no use-count threshold); `entries` in a by-value one-member parameter 172 (same code,
// 0x15c150 229); the index test evaluated into a bool in the zero test's own block 172. Left: what holds EBX, or favours
// EDI for the timer, between retail's first block and its countdown.
// Round 119 (m3 lane 9, fast with 0x15c150, matched each time; base 29): the schedule test on entries[i].index with the
// countdown block using the loop-top local (no re-read) 248 (887 B); the schedule test on the field with the object declared
// before the index 167 (863 B); the object declared before the index alone 29 (same code); the delay block as a forceinline
// called at each of the four schedule sites (index NONE, case 1 bit, case 0 bits, case 0 distance) 415 (1029 B: the four
// inlined copies are not tail-merged); the case-0 distance test as `d <= 1.0f` 110 (877 B).
// Round 201 (m3 lane 4, fast with 0x15c150 and the six callees, all matched each time; base 29): the schedule decision
// as one condition (index NONE, mode 1 bit, mode 0 bits or the distance through a two-use distance helper), so failed
// schedules fall into the countdown as in retail, 128 (869 B: retail's `movsx eax; sub eax, 0` switch lowering is lost);
// case 0's skip test by De Morgan 29, the countdown as `value04 > 0 && --value04 == 0` 29, `default: continue;` first 29
// (same code each); case 0's distance through the file's engine_distance_squared 38; re-measured the switch guard on
// entries[i].index 167 (863 B). A one-file LTCG harness of this file (+ damage.cpp) does not reproduce (227 at 871 B:
// 0x15f060's XMM3/EDI convention needs other files).
// Round 203 (m3 lane 4, fast with 0x15c150 and the six callees, all matched each time; base 29): on the label form
// (7): the index local declared `long const` 7 (same code); the schedule test on entries[i].index 172 (858 B; there
// case 1 takes AL as retail, so the whole gap is `entries` in EDI from the loop top and the timer in EBX, reloaded into
// EAX for the `= 1` store, where retail reloads it into EDI); that with the countdown's three index reads on the
// loop-top local 207 (878 B); case 1 as `if (bit) break; goto countdown;` 21; the reset counter's arms swapped
// (`if (reset) = 0; else ++`) 14, with the field test 172. On the kept body the field-test guard 167 (863 B).
// M3 lane 8 r173 (fast with 0x15c150, matched each time; base 29): on the kept body, the function as a `__stdcall` member of
// the existing c_engine_equipment (its first member is the entries array; the 0x15c150 call through it) 29 (byte-identical);
// a timer pointer `&entries[i].value04` from the loop top for the zero test, the delay store, the countdown and the `= 1`
// reset 173 (858 B); one scoped to the zero test and delay store 29 (same code); one for the countdown and its reset 29 (same
// code); an entry pointer for the countdown block 205 (869 B).
// Round 111 (m3 lane 1, fast with 0x15c150 and the six callees, all matched; base 29; label form re-measured 7, with the
// field test 172 at 858 B: timer EBX, `entries` EDI from the loop top): on the label + field-test form, a timer pointer
// `&entries[i].value04` declared after the loop-top index read and used from the zero test on 194 (869 B); declared ahead
// of the 0x15a090 call 209 (852 B); after the index read with the object block's `= 1` store through it too 178 (857 B);
// no loop-top index local (the field read at each use) 172, on the kept body 167 (863 B); `entries` as a const pointer
// parameter 172 (same code).
// Round 102 (m3 lane 13, fast): label form re-measured 7 (869 B), with the field test 172 (858 B). Reading the 172 listing:
// `entries` is not a whole-loop register; its reloads land in EDI and the loaded value is carried from the reset block into
// the zero and index tests (retail reloads into EAX there), and the timer takes EBX. On the label + field-test form: the
// loop-top index local at function scope 172; the object pointer declared before the index 172; `entries` copied into a
// function-scope local 172; the default arm first 172. On the label form: case 1's bit through a trivial forced-inline
// accessor 7 (same code; CL stays).
// M3 lane 9 r142 (fast; base 29, label form re-measured 7, label + field test 172 at 858 B): on the label + field-test
// form the 0x15aad0 call given another pointer (diagnostic) 12 (871 B): every line but that argument is then retail's
// (switch test on the field, case 1 in AL, the timer in EDI, `entries` never in a register), so the whole 172 gap is
// `entries` crossing the allocator's promotion point. Other single uses removed (diagnostics): the reset block's
// `value04 = 1` store 25 (874 B); `++value06` 169; 0x158ff0 given the loop-top index 207; the countdown's `= 1` store
// 186; 0xd6bc0 given the loop-top index 192. New forms: the reset counter in an inline helper taking `&entries[i]`
// 287 (810 B); the schedule decision as an inline bool predicate in the zero test's condition (returns, or a result
// set per case) 367 (724 B: not inlined, called), with the loop-top index test 349; the predicate `__forceinline`
// with returns 139 (869 B: `entries` in EDI, the delay block laid out before the case code, `and al, 1` for the
// returned bit), with a result set per case 172 (858 B).
// M3 lane 8 r188 (fast): the flag recipe re-measured 7 (869 B; left the index test on the local and case 1 in CL); on it,
// with the field test: the object pointer declared at function scope (assigned NULL at the loop top) 172 (858 B), no
// loop-top index local at all (every read through the field, the object block too) 172 (858 B), the schedule test on
// the object pointer (NULL when there is no entry) 204 (852 B); with the local test: case 1 as a direct assignment
// `schedule = bit;` 129 (877 B), the flag initialised from the index test (`bool schedule = index == NONE; if
// (!schedule) switch ...`) 130 (874 B).
// M3 lane 12 r150 (fast with 0x15c150 and the six callees, all matched each time; base 29): the flag form re-measured 7
// (869 B), with the field test 172 (858 B). On the flag + field-test form: a named timer pointer from the zero test through
// the delay store, the countdown and the `= 1` reset 177 (854 B: the pointer folds into `[edi + esi*8 + 4]`); the tail
// re-reading the index into the loop-top local, declared in the loop or at function scope, 172/172 (same code, so the
// two index ranges are separate and nothing holds EBX between them); the schedule decision in a forced-inline helper
// taking the index by value (given entries[i].index) with a result flag 172, with direct returns 139 (869 B, aligned 63).
// Locate-only (a volatile read of the parameter at every use, reverted at once): 198 at 880 B, the timer address is no
// longer shared at all. Left as before: with the field test `entries` is taken into EDI over the whole loop and the
// timer into EBX, where retail keeps the timer in EDI and reloads `entries` in each block.
// M3 lane 12 r152 (fast with 0x15c150; flag recipe 7, its field-test form 172 at 858 B): on the field-test form a redundant
// `if (0 < count)` guard around the loop 176; the guard on the 7 form 12; a second name for `entries` (`list = entries`)
// at the 0x15aad0 argument, for the whole countdown block or at the schedule test 172/172/172 (same code: the copy
// folds into the parameter); the reset counter as `value06 = reset ? 0 : value06 + 1;` 182 (851 B); the schedule test
// through `s_netgame_entry_state *const &kept = entries;` 172 (same code).
// M3 lane 14 r125 (fast with 0x15c150, matched each time; base 29; flag recipe rebuilt 7 at 869 B, its field-test form 172
// at 858 B): on the flag + field-test form, `schedule = false` at the declaration with the index test setting true 172 (same
// code; on the local test 7, same code); the countdown on the field as `if (value04 > 0) { if (--value04 == 0)` 172 (same
// code); case 1 as `schedule = bit;` 139 (869 B; `entries` still in EDI from the loop top, the timer in EBX); the object
// left uninitialised and set NULL in the index test's arm 159 (869 B), on the local test 190 (870 B). A 1500 s permuter
// run on the 7 form (62 tries) found nothing below 7.
// M3 lane 6 r206 (fast with 0x15c150, matched each time; base 29, label form re-measured 7, its field-test form 172 at 858 B):
// the two skip tests (rate slot, 0x15a090) as nested ifs around the rest in place of `continue` 7 / 172 (same code each);
// on the label + field-test form the countdown as `value04 > 0 && --value04 == 0` with no local 172; one displacement
// vector and distance shared by the reset and case-0 tests 172; the release test reading the object type into a named
// char used by both type tests 172 (7 on the label form); 1..6 dead locals (diagnostic) 172 each, so the EDI/EBX choice
// between `entries` and the timer is not a symbol-count tie.
// M3 lane 3 r277 (fast with 0x15c150, 0x15ac50 and 0x15aad0, all matched each time; base 29): the flag recipe rebuilt 7
// (869 B); on it with the field test 172 (858 B: the switch test on the field and case 1 in AL as retail, but `entries`
// held in EDI from the reset block through the zero and index tests and the timer in EBX); with no loop-top index local
// 172; a named `short *` timer for the zero test, delay store and countdown 172, with the countdown's `= 1` too 177 (854
// B); the timer as a `short &` 177 (854 B); the parameter read once through its address into a second pointer used for
// every access 172 (same code).
// M3 lane 11 r146 (h2m fast with 0x15c150, matched; base 29; flag recipe rebuilt 7 at 869 B, its field-test form 172 at
// 858 B): on the flag + field-test form, the 0x15aad0 call under one more `if` (diagnostic) 165; the release test's type
// checks as a switch (2 skips, 1 falls into the release after its keep test) 171 (859 B); the kind modifier as one switch on
// a selected modifier byte (0x211 for kind 0, 0x208 for kinds 1-7) 153 (861 B), with the reset counter's arms swapped 153;
// that shared switch on the local-test flag form 94 (872 B). `entries` still takes EDI with the field test.
// M3 lane 5 r224 (h2m fast; base 29; the flag form rebuilt: local test 21, field test 173 at 857 B, where `entries` is
// promoted to EDI from the loop top and the timer address takes EBX; retail loads `entries` into EAX at the zero test
// and keeps it across the `jne` for the index test): on the field-test flag form the object by a ternary at the loop top
// (first block testing the object) 192 (873 B); the flag started from the zero test with the index test joined by `&&`
// 154 (863 B), with the local test 131 (874 B); a block-scoped entry pointer for the zero test, index test and delay
// store 213 (861 B); the reset decision as one `||` condition with no reset bool 173 (857 B), on the kept body 29 (same
// code); a function-scope timer pointer assigned at the zero test for the delay store, countdown and `= 1` reset 178 (853 B).
// M3 lane 14 r140 (h2m fast; control 29, the 7 form rebuilt at 7): on the 7 form with the field index test (172, `entries`
// in EDI from the loop top, the timer in EBX): the reset counter bound by a `short &` 183 (851 B); the countdown block's
// index read once into a block local for its test, 0x158ff0 and 0xd6bc0 175 (855 B); the field test read through
// a const pointer to the parameter's address 172 (same code: the indirection folds before allocation); 0x15aad0 given
// `&entries[0]` 172 (same code). On the 7 form: case 0 written ahead of case 1, 7 (same code, CL stays). Reading: the
// timer only wins EDI while the loop-top index is live through the schedule test; no form here moved `entries` below it.
// M3 lane 6 r226 (h2m fast; base 29, label form 7, label + field test 172 at 858 B): the delay store written in each
// kind arm (kind 0, kinds 1-7, else) to add timer-address uses 133 (908 B, not tail-merged), on the label form 125 (904 B),
// on the label + field-test form 119 (904 B); the countdown stored as `countdown - 1` and tested by re-reading the field
// 29 (same code), on the label form 7, on the label + field-test form 172 (same code each). Timer-address use counts do
// not move `entries` out of EDI.
// M3 lane 14 r144 (h2m fast; control 29, the 7 form rebuilt at 7, its field-test form 172 at 858 B): with the field test
// case 1 already reads into AL, so both spots left on the 7 form come from `entries` taking EDI from the reset counter's
// join through the index test. The schedule decision as a forced-inline (object, placement) helper with direct returns
// called as `index == NONE || helper(...)` 129 (877 B), as `entries[i].index == NONE || helper(...)` 139 (869 B); on the
// field-test 7 form the reset limit named once for both uses 182 (869 B), the reset counter's arms swapped 172 (same
// code); on the 7 form the switch value named 7 (same code).
// M3 lane 15 r134 (h2m fast; base 29; flag recipe rebuilt 7 at 869 B, its field-test form 172 at 858 B): on the field-test
// form the countdown block (decrement, release, 0x15aad0) in a file-local forceinline helper taking entries, i, placement,
// object and preset 182 (858 B; the helper's parameter folds back into `entries`, still EDI), on the 7 form 17; the whole
// schedule block (zero test to the delay store) in such a helper 182 (858 B); the index test as `if (entries[i].index !=
// NONE) { schedule = false; switch ... } else schedule = true;` 172 (same code); the object declared ahead of the loop-top
// index local 172 (same code). Body unchanged.
// M3 lane 5 r235 (h2m fast; base 29; flag recipe rebuilt 7 at 869 B, its field-test form 172 at 858 B, where the
// `entries` load is shared across blocks in EDI from the loop top and the timer takes EBX). On the flag + field-test
// form: the parameter renamed (three names) 172 each; the parameter spelled as an unsized array 172; the test spelled
// `(entries + i)->index` 172; case 0 written ahead of case 1 172 (same code each). Body unchanged.
// M3 lane 15 r136 (h2m fast; base 29; flag recipe rebuilt 7 at 869 B, its field-test form 172 at 858 B, where `entries` is
// reloaded into EDI at the loop top, the reset join and the zero test and the timer address takes EBX): on the 7 form case 1
// as `if (!bit) break; schedule = true;` 7 (same code, CL stays); case 1 testing the bitfield without the bool cast, plain
// or `!= 0`, 125 / 125 (864 B: a direct `test byte` on the field); the delay computation and store in a forceinline
// helper called in each passing arm (index NONE, case 1, both case-0 exits) with no flag 415 (1029 B: the copies are not
// tail-merged); diagnostic, on the field-test form the countdown block given the loop-top index 244 (882 B).
// Re-measured listed forms: case 1 as `schedule = bit;` 129, the flag initialised from the field test 154, from the
// local test 130. Body unchanged.
// M3 lane 11 r159 (h2m fast with 0x15c150, MATCH each run; base 29; flag recipe rebuilt 7 at 869 B, its field-test form
// 172 at 858 B: there `entries` is loaded into EDI at the loop top and in both reset arms and that copy serves the
// `= 1` store, the zero test and the index test, where retail reloads it into a scratch register in each block): on
// the field-test form the countdown block re-reading the loop-top `index` local (`index = entries[i].index;`) for its
// test and 0x158ff0, 0xd6bc0 on the field 172, with 0xd6bc0 given `index` too 175 (855 B); the reset counter through a
// block-local `s_netgame_entry_state &` 183 (851 B); 0xd6bc0 given the loop-top `index` (live through the schedule
// block) 192 (870 B); on main the countdown re-reading `index` 29 (same code). Body unchanged.
// M3 lane 13 r151 (h2m fast with 0x15c150, MATCH each run; base 29; flag recipe rebuilt 7 at 869 B, its field-test form 172
// at 858 B): the function as a `__stdcall` member of c_engine_equipment on the flag + field-test form 172 (same code);
// the countdown block's index in a new block local for its test and 0x158ff0 only 172 (local test 7, both the same
// code); the flag as `long` 172 (local test 7, same code); an inverted skip flag set by each failing case and `default:`
// 173 (857 B), on the local test 21; the loop-top index local scoped to a block around the object block with the field
// test 172. Body unchanged.
// M3 lane 1 r163 (h2m fast with 0x15c150, MATCH each run; base 29; label form and flag form rebuilt 7 at 869 B, each with
// the field test 172 at 858 B, main's body with the field test 167 at 863 B). Reading of the allocator's ranking on the
// flag + field-test form: `entries` is one candidate over the whole loop body with eight references and ranks 8; the
// timer address ranks -6 there (it crosses the 28 blocks of the schedule switch and the tail without a reference), so
// `entries` is coloured first and takes EDI, the only register left, and the timer is cut down to the zero test..countdown
// range and takes EBX. With the test on the loop-top local `entries` has seven references and ranks -10, the timer goes
// first and keeps EDI as retail's, and each `entries` access is a fresh load. Retail has the eight references and still
// the fresh loads (the zero test's load reused by the index test in EAX), so its `entries` ranked below the timer: a
// 14-point gap (a tie goes to the timer). On the flag + field-test form, all 172 (same code): the flag started false
// and set true by the missing index; the countdown stored as `value04 = --countdown`; the countdown's zero test on the
// stored field; the object's NULL declared ahead of the loop-top index read; the tail's reset as `countdown = 1; value04
// = countdown`; the tail's index read once into a block local for its test and 0x158ff0; the delay through a named
// `short` before its store. Re-measured: the reset limit named once for both uses 182 (869 B). Body unchanged.
// M3 lane 7 r225 (H2M_FAST; base 29; flag recipe rebuilt 7 at 869 B, its field-test form 172 at 858 B). Allocator
// readings on the field-test form: `entries` is left uncoloured in the first pass (-203) and coloured in the fourth on
// its B6..B53 piece at 8 (+132 where referenced: the loop-top index read 24, the reset and countdown stores 16 each, the
// index test 12, the countdown block's index read 12, the 0xd6bc0 argument 8, the 0x15aad0 call 28; -124 where live and
// not referenced), so it takes EDI, the only register left, and the timer address, coloured in the next pass, gets EBX;
// with the local test the index-test block counts -6 instead of +12 and `entries` (-10) stays uncoloured, as retail's.
// One forced decision that keeps EDI busy in the object-lookup block gives 24 with retail's allocation everywhere else,
// so the field-test form needs `entries` at least 8 lower in that pass. On the field-test form: the object's NULL
// declared ahead of the index read 172; the countdown block's index read into the loop-top `index` for its test and
// 0x158ff0 172; the countdown decremented in the field (`if (--entries[i].value04 == 0)`) 172; 0x15aad0 given
// `&entries[0]` 172; the reset arms in the other order 172 (all the same code).
// M3 lane 3 r312 (h2m fast with 0x15c150, MATCH each run; base 29). Lead, not kept (a new helper with one caller): the
// whole schedule block (zero test, index test, mode switch, delay and its store) as a file-local forced-inline helper
// taking (entries, i, placement, index, object) with early `return`s where this body has `continue`, called in
// place of the block: 21 at 869 B, so every failed schedule falls into the countdown block as in retail with no
// flag or label. Left: the index test on the local (`cmp ebx, -1`, retail compares the field) with case 1's bit in
// CL, and the reset block's first squared distance now summed j, i, k where retail (and this body) sums k, j, i:
// with the helper inlined, that displacement's three members get other symbol numbers (k lowest). On the helper
// form: parameters as (entries, i, placement, object, index) 21, placement first 21, `static inline` 21, an entry
// pointer for the zero test and the store 21, the index test inside the helper on `entries[i].index` (no index
// parameter, `short` or `long` i) 21/21 (that read is merged with the loop-top read: still `cmp ebx, -1`), the
// helper's displacement declared at its top 21, the reset displacement declared at the object block's top 21,
// case 0's distance tested without the named local 21, the reset block's likewise 21, `kind` read ahead of the delay
// call 21; 1-7 unused locals in the helper or at the function's top 21 each (diagnostic).
// M3 lane 13 r163 (h2m fast with 0x15c150, MATCH each run; base 29; flag recipe rebuilt 7 at 869 B, its field-test form
// 172 at 858 B). Allocator reading on the field-test form: `entries` is coloured in the fourth pass at 8 (the loop-top
// index read 24, both reset arms 16 each, the zero test 16, the index test 12, the countdown's index read 12, the 0xd6bc0
// argument 8, the 0x15aad0 call 28; -124 over 37 blocks where it is live and not referenced) and takes EDI, so it has to
// fall to 0 or below to stay in memory as in retail; a forced-ranking search over 12 single decisions again found 24 at
// best (the object block's table pointer in EDI). New forms: the placement's kind byte read at each use with no `kind`
// local 29 on main's body, 172 on the field-test form (same code each); the object's NULL declared ahead of the engine
// lookup and the 0x15a090 call 207 (879 B) on main's body, 201 (864 B) on the field-test form; the field-test form with the
// flag declared false at the loop top 172 (same code). Body unchanged.
// M3 lane 11 r175 (h2m fast; base 29; the early-return helper lead rebuilt at 21, 869 B): on the helper form, the helper
// taking the countdown field by reference (`short &timer`: retail forms and spills that field's address) 26, by pointer
// 26 (both dots' term orders flip); the index test on `entries[i].index` inside the helper (no index parameter) 182
// (858 B), the index field passed by reference as well 182, the timer by reference with the field test 182. Allocator
// reading on the field-test helper form: `entries` is again coloured late at 8 (+132 over eight referencing blocks, -124
// over 37 live unreferenced ones) and takes EDI; a forced-ranking search over 16 single decisions found 43 at best.
// Body unchanged.
// M3 lane 8 r247 (fast reduced-image screen; base 29; flag recipe rebuilt 7 at 869 B, its field-test form 172 at 858 B;
// on the latter `entries` again ranks 8 in the fourth pass, +28 of it from the 0x15aad0 call block, which counts seven
// candidates). On the field-test flag form: the countdown block's index test on the loop-top local (0x158ff0 and
// 0xd6bc0 still on the field) 207 (878 B); the reset counter as one store `value06 = reset ? 0 : value06 + 1` 182 (851
// B). On main's body: the same countdown test on the local 254 (891 B); the same one-store reset counter 156 (861 B);
// the switch's `default: continue;` written first 29 (same code).
// M3 lane 5 r257 (h2m fast; base 29; flag recipe rebuilt 7 at 869 B, its field-test form 172 at 858 B). Allocator
// reading on the field-test form: `entries` is coloured in the fourth pass at 8 (+132 over eight referencing blocks:
// the loop-top index read at n6 24, the index test at n3 12, the 0x15aad0 call at n7 28; -124 over 37 live
// unreferenced blocks) and takes EDI, the only register left; the countdown address is coloured only in the fifth
// pass (6). So the field test needs `entries` 8 lower in the fourth pass (for example one candidate fewer referenced
// in both the loop-top block and the 0x15aad0 block). Forms: the countdown field's address in a named `short *timer`
// for the zero test, the delay store and the countdown (read, store, the reset to 1) on main's body 173 (858 B), on the
// flag recipe 178 (853 B), on the flag + field-test form 177 (854 B); on main the countdown decremented in the field
// (`if (--entries[i].value04 == 0)` under `if (entries[i].value04 > 0)`, no countdown local) 29 (same code); the flag +
// field-test form with no loop-top index local (the field read at each use) 172 (same code).
// M3 lane 3 r323 (fast with 0x15c150 MATCH; base 29; flag recipe re-measured 21, its field-test form 173 at 857 B):
// the schedule block inside `do { } while (false)` with each failing case as `continue` 7 (869 B: the failing cases
// fall into the countdown as in retail, a disguised jump, not kept; left the index test on the local and case 1 in
// CL); that with the field index test 172 (858 B, `entries` coloured in pass 4 at 8 and given EDI), with the test on
// the object pointer 204 (852 B); the zero test inside the do-while as `if (value04 != 0) break;` 7 (same code), with
// the field test 172. Body unchanged.
// M3 lane 15 r160 (h2m fast; base 29; flag recipe rebuilt 7 at 869 B, its field-test form re-measured 172). Allocator
// ledger on the field-test form: `entries` gets +132 over eight referencing blocks (the loop top 24, three reset-counter
// blocks 16 each, the 0x15aad0 block 28 with seven candidates) and -124 over 37 live unreferenced blocks, so 8, and
// takes EDI; on the 7 recipe the case-1 bit temporary takes CL from the scratch rotation. Forms on the 7 recipe: the
// flag declared at the loop body's top 7, the zero test as `!entries[i].value04` 7, the kind byte as plain `char` 7
// (same code each), the object fetched by a ternary at its declaration 194; on main the switch's `default: continue;`
// first re-measured 29. Body unchanged.
// M3 lane 6 r260 (h2m fast with 0x15c150, MATCH each run; base 29; flag recipe rebuilt 7 at 869 B, its field-test form
// 172 at 858 B). Ledger of `entries` on the field-test form, block by block: the loop-top index read 24 (six
// candidates there: entries, the index, its widened loop counter, the object, and the constants 0 and NONE, which
// count as candidates too), the reset counter's `= 0` arm 16, its `value04 = 1` store 16, the zero test 16, the index
// test 12, the countdown's index read 12, the 0xd6bc0 argument 8 and the 0x15aad0 call 28: that block also holds a
// copy of the loop latch (five more candidates), as the `value04 = 1; continue;` block does, the copies being merged
// only after allocation. So 132 - 124 = 8, and the call block alone decides it. A forced-ranking search over 14
// decisions on `entries` (earlier passes' ranks, two cut points) found nothing below 172. Forms on the field-test
// form: the 0x15aad0 call written in both arms of the release test (after 0xd6bc0, and in an else arm) 172 (same
// code), on the 7 form 152, on main's body 152; the countdown as early `continue`s (`<= 0`, then `!= 0`) with the
// release test and the call at the loop body's own level 172 (same code), on main's body 29 (same code); the kept
// entry as one `&&` condition with the release and the call in its else arm (no `continue`) 182 (886 B). Flag
// spellings on the field-test form that add assignment arms (to add blocks `entries` only crosses): no initialiser,
// case 1 as if/else, the distance as if/else, an explicit `default: schedule = false` 173 (857 B); that with the
// distance as an assignment 173; with `schedule = false` ahead of the switch as well 173; false ahead of the switch,
// case 1 a plain if, the distance if/else, no default arm 172; case 1 if/else, the distance a plain if 173; false at
// the declaration with every arm explicit 173; case 1 written failure first 172; plain ifs with an explicit default
// arm 172, without one 172 (the recipe). The flag's arms are threaded away before registers are chosen, so they
// do not move `entries`. Body unchanged.
// M3 lane 14 r172 (h2m fast with 0x15c150, MATCH each run; base 29; flag recipe rebuilt 7 at 869 B, its field-test form
// 172 at 858 B). Lead: on the field-test form, the object's NULL moved into its own arm (`s_engine_object *object; if
// (index == NONE) object = NULL; else { ... }`) gives 159 at 869 B, and from the reset counter on the code is retail's
// (the index test reads `[eax+esi*8]` through the zero test's EAX load, the timer address in EDI spilled to +0x20); left
// the NULL store in a block of its own where retail stores it ahead of the index test's branch, and case 1's bit in DL.
// Allocator reading: the loop-top block then counts four candidates (entries, index, the widened counter, NONE) where
// main's counts six (the object and its zero too), so `entries` falls from 8 to -6 in the fourth pass, stays in memory
// and gets only the B18..B19 piece in EAX, as retail. Retail keeps the NULL store in that block, so the 8 points have
// to come off elsewhere (for example a block `entries` is live across but does not reference). Forms: the object
// left uninitialised 200 (856 B) on both forms; the NULL arm on the 7 form 190 (870 B); the NULL as an else arm after
// the reset block (field-test form) 187 (869 B); the loop-top index `long const` 172; the object declared at function
// scope and set NULL in the loop 172 (same code). Body unchanged.
// M3 lane 15 r163 (fast screen with 0x15c150, MATCH each run; base 29; flag recipe rebuilt 7 at 869 B, its field-test form
// 172 at 858 B). Ledger of `entries` on the field-test form re-read: +132 over eight referencing blocks (each use costs
// 2 x 2 x the block's candidate count: the loop top 24 with six candidates, the release-call block 28 with seven, five
// of them the loop-carried values re-established at the back edge) and -124 over 37 live unreferenced blocks, so 8;
// at 0 or below it is left in memory as retail's. Forms on the field-test form, all 172 (same code: the added blocks
// are threaded away before registers are chosen): an explicit `default: break;` in both delay switches; the kind
// range test as nested ifs (`kind >= 1`, then `kind <= 7`); the reset flag's far arm as one expression (`reset =
// !(distance_squared > 100.0f) || function_15f060(...)`); that with no loop-top index local (the field read at each
// use); the release as a flag (`release = false` beside the `= 1` store, 0x15aad0 under `if (release)`, no
// `continue`). Diagnostic (a volatile local, restored at once): the object pointer volatile 218 (911 B) on the
// field-test form and 276 (918 B) on the 7 form, so the object is an ordinary candidate in retail. Body unchanged.
// M3 lane 8 r257 (reduced-image screen with and without 0x15c150, the same scores; base 29; flag recipe rebuilt 7 at
// 869 B, its field-test form 172 at 858 B; the true-default flag spelling 21 / 173). A forced-ranking search on the
// field-test form: ONE forced decision is a byte MATCH, `entries` ranked below zero in the pass that colours it (8 ->
// -7 or lower; 8 -> 1 is still 172, and no change of its rank in the earlier passes moves anything). So the flag
// recipe with the field test is retail's shape and the whole gap is those 8 points. Ledger of that pass, block by
// block (each use costs 2 x 2 x the block's candidate count, coloured candidates and other candidates' reload points
// included): the loop-top index read 24 (entries, index, counter, object, the zero and NONE constants), the reset
// counter's `= 0` arm 16, its `value04 = 1` store 16 (entries, counter and the reload points of the object and the
// zero constant, whose pieces start at the zero test's join), the zero test 16 (entries, counter, the timer address,
// zero), the index test 12 (entries, counter, NONE), the tail's index read 12, the 0xd6bc0 argument 8, the 0x15aad0
// call 28 (entries, counter and five reload points: scenario, the rate, the short counter, a constant piece and the
// game-time globals pointer, whose pieces end at that call), and -124 over the 37 blocks it only crosses (the
// schedule switch 8 blocks, the delay call 8, the two modifier switches 15 blocks before they are merged, the
// countdown 10, the release tests 12, nine edge blocks 26). The timer address has -6 there (+84 over five blocks,
// -90 over 31). Two fewer candidates in a block that reads `entries`, or four more in blocks it only crosses, is the
// match. Forms on the field-test form: an entry pointer declared ahead of the zero test for that test and the index
// test (the delay store on the field) 212 (862 B), the same as a const reference 212; the pointer declared inside
// the zero test's block for the index test only 172, `(&entries[i])->index` 172 (same code); the two modifier
// switches as one file-local two-call inline helper taking (delay, modifier) by value, with `break`s or with a
// return per case, 163 / 163 (862 B: `add eax, eax` for the doubling), taking the delay by pointer or by reference
// 170 / 170 (873 B, the delay then lives in memory), the pointer helper as a forceinline 172 (same code), the pointer
// helper with the local index test 121 (884 B). Body unchanged.
// M3 lane 3 r330 (reduced-image screen with 0x15c150, MATCH each run unless not listed; base 29; flag recipe rebuilt
// 7 at 869 B, its field-test form 172 at 858 B). HELD (a volatile parameter read, for the reviewer to decide; held as
// a patch): the field-test form with the `entries` argument of the 0x15aad0 call read through a volatile view of the
// parameter's own address is a byte MATCH in a whole-image check with nothing lost; the same read at the reset
// counter's `value04 = 1` store instead is a MATCH too. Either takes one reference off `entries` (28 or 16 points),
// so it falls from 8 to 0 or below and stays in memory as in retail. The read at any other single use: loop-top index
// 90, `++value06` 171, `value06 = 0` 171, the limit compare 171, the zero test 194, the index test 130 (aligned 3),
// the delay store 162, the countdown read 168, the countdown store 164, the tail's index read 167, 0x158ff0's
// argument 167, the tail's `= 1` 173, 0xd6bc0's argument 168. A plain read through the parameter's address at the
// 0x15aad0 argument, the `= 1` store, the loop-top index, `value06 = 0`, the zero test, the index test, the tail's
// index read or 0xd6bc0's argument 172 each (folded). Two extra copies of the delay store (one per kind arm and an
// else) put `entries` at exactly 0: the allocation is then retail's, index test and case 1's AL included, and only
// the two switch copies' tail merge differs (119, 904 B, aligned 32; on the local test 125); two copies leave it at 4
// (172). Forms on the field-test form, 172 unless given: the switch copies as a by-value inline 162, the whole delay
// computation as an inline returning it 250 (790 B, called), forceinline 172, with a return per case 250, as an
// inline that also stores 287; the schedule decision as a forceinline helper with returns or one result 139 / 139
// (869 B, aligned 62), plain inline 367; kinds 0..7 tested in one outer condition with the store shared or copied 171
// / 171 / 173; the 0x15aad0 argument or the `= 1` store through a const reference to the parameter or to a copy 172 /
// 172 / 172; the four countdown stores through an inline setter (entries and index, or the entry) or a forceinline
// one 172 each; the reset block's entry as a reference 171; the release type in a byte, the mode, modifier and spawn
// position named, the distance as an if, the object through a second local 172 each; `long kind` 171; a long
// countdown 178; the flag started from the index test 154; the kind as one switch 173 (855 B); a short delay 163 (874
// B). Body unchanged.
// @retail 0x15ae70
void __stdcall function_15ae70(s_netgame_entry_state *entries)
{
    if (g_4e6948->mode == 4) return;
    byte *globals_tag = g_4e3b44[*(long *)((byte *)g_4e034c + 0x16c) & 0xffff].bytes;
    byte *preset = *(byte **)(*(byte **)(globals_tag + 0xc) + 0x534);
    byte *scenario = (byte *)g_4e0350;
    long arg_642c39 = g_510c54->field_2_3;
    for (short i = 0; i < *(long *)(scenario + 0x120); ++i)
    {
        byte *placement = *(byte **)(scenario + 0x124) + i * 0x90;
        if (i % arg_642c39 != g_510c54->game_time % arg_642c39) continue;
        long type = NONE;
        c_engine_peer *engine = game_engine_get();
        if (engine)
            type = engine->p0();
        if (function_15a090(type, 4, (short *)(placement + 4)) == NONE) continue;
        long index = entries[i].index;
        s_engine_object *object = NULL;
        if (index != NONE)
        {
            object = engine_object_get(index);
            if (object->type == 1 && *(short *)(placement + 0x10) && ((byte *)g_4e6948)[0x208] != 1)
            {
                bool reset = function_158ff0(index);
                if (!reset)
                {
                    vector3f displacement;
                    vector3d_from_points3d(&object->position, (point3f *)(placement + 0x40), &displacement);
                    real distance_squared = dot3f(&displacement, &displacement);
                    if (distance_squared > 100.0f)
                        reset = function_15f060(&object->position, *(real *)(preset + 0x28));
                    else
                        reset = true;
                }
                if (!reset) ++entries[i].value06;
                else entries[i].value06 = 0;
                if (entries[i].value06 > *(short *)(placement + 0x10)) entries[i].value04 = 1;
            }
        }
        if (entries[i].value04 == 0)
        {
            if (index != NONE)
            {
                switch (*(short *)(placement + 0x12))
                {
                case 1:
                    if (!TEST_FIELD_BIT(object->flag10a_bit2)) continue;
                    break;
                case 0:
                {
                    if (!(((1 << object->type) & 0x1c) && (TEST_FIELD_BIT(object->flag12c_bit0) || TEST_FIELD_BIT(object->flag12c_bit1))))
                    {
                        vector3f displacement;
                        vector3d_from_points3d((point3f *)(placement + 0x40), &object->position, &displacement);
                        real distance_squared = dot3f(&displacement, &displacement);
                        if (!(distance_squared > 1.0f)) continue;
                    }
                    break;
                }
                default: continue;
                }
            }
            long delay = function_15ac50(i);
            signed char kind = *(signed char *)(placement + 0x14);
            if (kind == 0)
            {
                switch (*(signed char *)((byte *)g_4e6948 + 0x211))
                {
                case 1: delay = NONE; break;
                case 2: delay >>= 1; break;
                case 3: delay <<= 1; break;
                }
            }
            else if (kind >= 1 && kind <= 7)
            {
                switch (*(signed char *)((byte *)g_4e6948 + 0x208))
                {
                case 1: delay = NONE; break;
                case 2: delay >>= 1; break;
                case 3: delay <<= 1; break;
                }
            }
            entries[i].value04 = (short)delay;
        }
        short countdown = entries[i].value04;
        if (countdown > 0)
        {
            --countdown;
            entries[i].value04 = countdown;
            if (countdown == 0)
            {
                if (entries[i].index != NONE && (placement[0] & 2) && object->type != 2)
                {
                    if (object->type == 1 && (function_158ff0(entries[i].index) || function_15f060(&object->position, *(real *)(preset + 0x28))))
                    {
                        entries[i].value04 = 1;
                        continue;
                    }
                    function_d6bc0(entries[i].index);
                }
                function_15aad0(entries, i);
            }
        }
    }
}



#include "bitstream.h"
#include "unknown_067e10.h"
struct s_entry;

/* what an entity's update was last sent with (as src/unknown_0aa4d0.cpp
   defines it) */
struct s_relevance_observers;
struct s_update_state
{
	dword flags;
	long time;
	s_relevance_observers const *observers;
};

/* the observers an update is weighed for, as this code sees them */
struct s_update_observers
{
	byte unknown00[4];
	bool none;
};

/* a block an update carries: the creation data (type 0xc) or the state
   (type 0xd) of an entity */
struct s_update_block
{
	short size;
	short type;
	void *block;
};

/* the entity definitions, as this code calls them */
class c_entry_handler
{
public:
	virtual void slot0() {}
	virtual void slot1() {}
	virtual long get_state_size() { return 0; }
	virtual long get_data_size() { return 0; }
	virtual long get_bit_count() { return 0; }
	virtual dword get_update_mask() { return 0; }
	virtual bool v6(s_entry *entry) { return false; }
	virtual void slot7() {}
	virtual bool v8(s_entry *entry, s_update_observers const *observers) { return false; }
	virtual void v9(s_entry *entry, s_update_observers const *observers, long *bits) {}
	virtual void v10(s_entry *entry, long a, long b, long c) {}
	virtual void v11(s_entry *entry, s_update_state const *state, long *bits) {}
	virtual void v12(long data_size, void *data, long a, s_bitstream *stream) {}
	virtual bool v13(long data_size, void *data, s_bitstream *stream) { return false; }
	virtual bool v14(bool writing, dword mask, dword *written_mask, long state_size, void *state, long a, s_bitstream *stream, long b) { return false; }
	virtual bool v15(bool reading, dword *read_mask, long state_size, void *state, s_bitstream *stream) { return false; }
	virtual void slot16() {}
	virtual void slot17() {}
	virtual void v18(s_entry *entry, long data_size, void *data) {}
	virtual bool save(long, long, long, void *) { return false; }
	virtual bool load(void *entry, long *out, long size, void *buffer) { return false; }
	virtual void advance(void *entry) {}
	virtual bool v22(s_entry *entry, long data_size, void *data, long count, long state_size, void *state) { return false; }
	virtual bool v23(s_entry *entry, long a, long state_size, void *state) { return false; }
	virtual bool v24(s_entry *entry) { return false; }
	virtual bool is_valid(void *entry) { return false; }
};


struct s_entry
{
	dword identifier;
	short handler_index;
	byte unknown06;
	signed char unknown07;
	long unknown08;
	long unknown0c;
	long data_size;
	void *data;
	long state_size;
	void *state;
};

/* an update's state, as v12 of the replication interface reads it */
struct s_update_source
{
	long unknown00;
	void *state;
};

struct c_entry_table
{
	virtual bool slot0(long, long) { return true; }
	virtual bool write_busy(long a, s_bitstream *stream, long c, long d);
	virtual long read_busy(long a, s_bitstream *stream);
	virtual void slot3() {}
	virtual void slot4() {}
	virtual bool write_creation(dword identifier, dword flags, long a, s_bitstream *stream, long b, dword *written_mask);
	virtual long read_creation(long a, long *handler_index_out, dword *mask_out, long b, long *count, s_update_block *blocks, s_bitstream *stream);
	virtual void create(dword identifier, long handler_index, long a, long count, s_update_block *blocks);
	virtual void creation_relevance(dword identifier, dword flags, s_update_observers const *observers, real *relevance, long *bits);
	virtual void v9(dword identifier, long a, long b, long c);
	virtual bool write_update(dword identifier, dword flags, long a, s_bitstream *stream, long b, dword *written_mask);
	virtual long read_update(dword identifier, long *size_out, long a, long *count, s_update_block *blocks, s_bitstream *stream);
	virtual void apply_update(dword identifier, long a, long b, s_update_source const *source);
	virtual void update_relevance(dword identifier, dword flags, long time, s_update_observers const *observers, real *relevance, long *bits);
	virtual void deletion_relevance(dword identifier, long a, real *relevance);
	virtual void v15(dword identifier);
	virtual void slot16(long, long, long, long) {}
	virtual void v17(dword identifier);
	virtual bool function_08ad30(dword identifier);
	virtual void function_08ad70();
	virtual dword function_08add0(dword identifier);
	virtual bool slot21(long) { return true; }
	virtual bool slot22(long) { return true; }
	virtual bool function_0843e0(long a, long b);
	bool initialized;
	bool busy;
	byte unknown06[2];
	long unknown08;
	long unknown0c;
	struct { long count; c_entry_handler *handlers[1]; } *handlers;
	s_entry entries[1024];

	void function_08ae80(dword identifier, long handler_index, long a, long b, long c, long d);
	void function_08aed0(dword identifier);
	bool function_08af70(long handler_index, long *size, void **data);
	bool function_08b010(long handler_index, long *size, void **data);
	void function_08a030();
	void function_08a400(dword identifier);
};


long entity_table_new_entity(c_entry_table *table, long handler_index);
long function_b57d0(long handler_index, long object_index);
void function_15cba0(long mode);

static inline long local_user_next_158530(long index)
{
	long result = NONE;
	long start = index == NONE ? 0 : index + 1;

	for (long i = start; i < 4; i++)
	{
		if (g_4e8c20->entries[i] != NONE)
		{
			result = i;
			break;
		}
	}
	return result;
}

// @retail 0x158530
void function_158530(void)
{
    if (game_engine_get())
    {
        if (g_4e6948->mode != 4) function_157ae0();
        s_game_engine_globals *globals = function_xaee93d();
        for (long user = local_user_next_158530(NONE); user != NONE; user = local_user_next_158530(user))
        {
            globals->timers[user] = 1.0f;
            globals->timer_flags |= (byte)(1 << user);
        }
        globals->value6c = 1;
        globals->value_c04 = 1;
        if (g_4e6948->mode == 4) function_15cba0(1);
        c_engine_peer *engine = game_engine_get();
        if (engine)
        {
            long current = engine->get_current_id();
            if (current != NONE)
            {
                long handle = function_b57d0(current, NONE);
                if (handle != NONE)
                {
                    c_entry_table *entry_table = (c_entry_table *)&((c_class_6a600 *)g_4cf77c)->distribution->field_2098;
                    function_xaee93d()->index24 = handle;
                    entry_table->function_08a400(handle);
                }
            }
        }
        long mode = ((c_class_6a600 *)g_4cf77c)->state;
        if ((mode == 4 || mode == 5) && mode != 3 && mode != 5)
        {
            c_entry_table *table = (c_entry_table *)&((c_class_6a600 *)g_4cf77c)->distribution->field_2098;
            long handle = entity_table_new_entity(table, 7);
            if (handle != NONE)
            {
                table->entries[handle & 0x3ff].unknown08 = NONE;
                c_entry_table *entry_table = (c_entry_table *)&((c_class_6a600 *)g_4cf77c)->distribution->field_2098;
                function_xaee93d()->index28 = handle;
                entry_table->function_08a400(handle);
            }
        }
        for (long i = 0; i < 16; ++i)
        {
            c_class_6a600 *state_object = (c_class_6a600 *)g_4cf77c;
            mode = state_object->state;
            if ((mode == 4 || mode == 5) && mode != 3 && mode != 5)
            {
                c_entry_table *table = (c_entry_table *)&state_object->distribution->field_2098;
                long handle = entity_table_new_entity(table, 6);
                if (handle != NONE)
                {
                    table->entries[handle & 0x3ff].unknown08 = NONE;
                    table = (c_entry_table *)&state_object->distribution->field_2098;
                    function_xaee93d()->slots[(short)i] = handle;
                    s_entry *entry = &table->entries[handle & 0x3ff];
                    c_entry_handler *handler = table->handlers->handlers[entry->handler_index];
                    handler->v18(entry, entry->data_size, entry->data);
                    handler->save(entry->data_size, (long)entry->data, entry->state_size, entry->state);
                    entry->unknown06 = true;
                    entry->unknown0c = (1 << handler->get_bit_count()) - 1;
                }
            }
        }
        game_engine_get()->p12();
        function_158e20();
    }
}


// Retail callback records at 0x440dd8, traversed with a 0x24-byte stride.
void function_12560();
void function_141c0();
void function_22590();
void function_226a0(void);
void function_0226b0(void);
void function_226c0();
void function_2b4a0(void);
void function_2b540(void);
void function_02b5a0(void);
void function_2b5c0(void);
void function_03f2b0(void);
void function_67e30(void);
void function_067eb0(void);
void function_67ee0(void);
void function_67f60(void);
void function_8d690(void);
void transport_dispose(void);
void function_8d9f0();
void function_8dd70(void);
void function_b67c0();
void function_b68c0(void);
void function_b69d0(void);
void function_b6ab0(void);
void function_b6bb0();
void function_b6c50();
void __stdcall function_b6df0(dword const *previous, dword const *current, long count);
void function_d4de0(void);
void function_d4e20(void);
void function_d4e30(void);
void __stdcall function_d4e60(short bsp_index);
void object_list_initialize(void);
void object_list_dispose(void);
void object_list_initialize_for_new_map(void);
void object_list_dispose_from_old_map(void);
void function_10a980(void);
void function_10a9d0(void);
void function_10a9e0(void);
void function_10aab0(void);
void function_11be20(void);
void function_11be40(void);
void function_11cc10(void);
void function_123b30(void);
void function_123bf0(void);
void game_state_map_begin(void);
void game_state_bsp_begin(void);
void function_1253d0(void);
void function_125600(void);
void function_125690(void);
void function_1257b0(void);
void sound_update_locations(void);
void function_131ff0(void);
void function_1320b0(void);
void scenario_ramps_initialize(void);
void scenario_ramps_dispose(void);
void scenario_ramps_reset_for_map(void);
void function_13bf00(void);
void function_13bf60(void);
void function_13bfc0(void);
void function_13e5c7(void);
void interface_initialize_for_new_map(void);
void interface_dispose_from_old_map(void);
void random_initialize(void);
void game_time_globals_allocate(void);
void game_time_globals_initialize(void);
void game_time_stop(void);
void function_1476c7();
void function_14783f(void);
void function_14784e();
void function_147920(void);
void function_14b4b0(void);
void function_14b560(void);
void function_14b580(void);
void function_14b600(void);
void function_14b6a0();
void function_153870(void);
void function_1538b0(void);
void function_1552e0(void);
void function_155380(void);
void function_155490(void);
void function_155ea0(void);
void function_155ed0(void);
void function_157450(void);
void function_1574c0(void);
void function_157bb0(void);
void function_16efb0(void);
void function_16f0e0(void);
void function_16f120(void);
void function_175b50(void);
void effects_dispose(void);
void function_175c10(void);
void effects_dispose_from_old_map(void);
void function_175d70(void);
void function_175f40();
void function_17b7b0(void);
void function_17b850(void);
void function_17b870(void);
void function_17b8a0(void);
void contrails_update_locations(void);
void function_17d220(void);
void function_17d2a0(void);
void decals_initialize_for_new_map(void);
void function_17d330(void);
void decals_update_locations(void);
void function_17d440(void);
void __stdcall decals_render(long a, long b, long c);
void function_183e40();
void function_183ec0();
void function_183ee0(void);
void function_183f00(void);
void function_185ab0(void);
void function_185b00(void);
void object_looping_sounds_initialize(void);
void object_looping_sounds_dispose(void);
void object_looping_sounds_initialize_for_new_map(void);
void object_looping_sounds_dispose_from_old_map(void);
void object_looping_sounds_initialize_for_new_structure_bsp(void);
void level_handle_tables_initialize(void);
void level_handle_tables_dispose(void);
void function_19c190(void);
void function_19c1d0();
void function_1c25a0(void);
void function_1c2600(void);
void function_1c2670(void);
void function_1c2690();
void function_1c27a0();
void function_1c7790(void);
void function_1c79c0(void);
void function_1c79e0(void);
void ai_dispose_from_old_map(void);
void function_1c7bb0();
void function_1c7f60(void);
void function_1df460(void);
void function_1df4b0(void);
void player_request_state_initialize(void);
void player_request_state_initialize_for_new_map(void);
void player_request_state_dispose_from_old_map(void);
void function_1eb550(void);
void function_1eb5e0(void);
void function_1eb5f0(void);
void function_1ec420(void);
void function_1ec470(void);
void function_1ec480(void);
void function_1ec4b0(void);
void function_1fb2f0(void);
void function_1fb330(void);
void function_1fb350(void);
void hs_init(void);
void hs_map_begin(void);
void hs_map_end(void);
void script_nodes_dispose(void);
void function_20aee0(void);
void function_20af50(void);
void function_20af90(void);
void function_210db0(void);
void function_210df0(void);
void function_210e10(void);
void function_211030(void);
void saved_game_storage_initialize(void);
void function_215720(void);
void function_215730(void);
void function_217bc0(void);
void function_217c20(void);
void function_221850(void);
void function_2218a0(void);
void function_2218e0(void);
void function_2218f0(void);
void function_2229d0(void);
void function_222a10(void);
void function_222a60(void);
void function_225700(void);
void function_225a40(void);
void function_225a80(void);
void function_225f80(void);
void function_225fc0(void);
void function_3361a4();

s_subsystem_440dd8 const g_440dd8[68] =
{
    { function_8d690, transport_dispose, NULL, NULL, NULL, NULL, NULL, NULL, NULL },
    { function_175f40, function_175f40, NULL, NULL, NULL, NULL, NULL, NULL, NULL },
    { function_175f40, function_175f40, function_11cc10, function_175f40, NULL, NULL, NULL, NULL, NULL },
    { random_initialize, function_175f40, NULL, NULL, NULL, NULL, NULL, NULL, NULL },
    { function_8d9f0, function_8dd70, NULL, NULL, NULL, NULL, NULL, NULL, NULL },
    { function_175f40, function_175f40, NULL, NULL, NULL, NULL, NULL, NULL, NULL },
    { function_175f40, function_175f40, NULL, NULL, NULL, NULL, NULL, NULL, NULL },
    { function_175f40, function_175f40, NULL, NULL, NULL, NULL, NULL, NULL, NULL },
    { function_175f40, function_175f40, NULL, NULL, NULL, NULL, NULL, NULL, NULL },
    { saved_game_storage_initialize, function_215730, function_175f40, function_215720, NULL, NULL, NULL, NULL, NULL },
    { function_217bc0, function_217c20, NULL, NULL, NULL, NULL, NULL, NULL, NULL },
    { function_155ea0, function_155ed0, NULL, NULL, NULL, NULL, NULL, NULL, NULL },
    { function_175f40, function_175f40, NULL, NULL, NULL, NULL, NULL, NULL, NULL },
    { level_handle_tables_initialize, level_handle_tables_dispose, function_19c190, function_19c1d0, NULL, NULL, NULL, NULL, NULL },
    { function_131ff0, function_1320b0, NULL, NULL, NULL, NULL, NULL, NULL, NULL },
    { function_225700, function_175f40, NULL, NULL, NULL, NULL, NULL, NULL, NULL },
    { function_123b30, function_123bf0, game_state_map_begin, function_175f40, game_state_bsp_begin, function_175f40, NULL, NULL, NULL },
    { game_time_globals_allocate, function_175f40, game_time_globals_initialize, game_time_stop, NULL, NULL, NULL, NULL, NULL },
    { function_1df460, function_175f40, function_1df4b0, function_175f40, NULL, NULL, NULL, NULL, NULL },
    { function_14b4b0, function_14b560, function_14b580, function_14b600, function_175f40, function_175f40, NULL, NULL, NULL },
    { function_185ab0, function_175f40, function_185b00, function_175f40, NULL, NULL, NULL, NULL, NULL },
    { player_request_state_initialize, function_175f40, player_request_state_initialize_for_new_map, player_request_state_dispose_from_old_map, NULL, NULL, NULL, NULL, NULL },
    { function_157450, function_175f40, function_1574c0, function_157bb0, NULL, NULL, NULL, NULL, NULL },
    { function_67e30, function_067eb0, function_67ee0, function_67f60, NULL, NULL, NULL, NULL, NULL },
    { function_175f40, function_175f40, function_11be20, function_11be40, NULL, NULL, NULL, NULL, NULL },
    { function_1eb550, function_1eb5e0, function_1eb5f0, function_175f40, NULL, NULL, NULL, NULL, NULL },
    { function_175f40, function_175f40, NULL, NULL, NULL, NULL, NULL, NULL, NULL },
    { function_b67c0, function_b68c0, function_b69d0, function_b6ab0, function_b6bb0, function_b6c50, NULL, NULL, (t_subsystem_440dd8_callback_20)function_b6df0 },
    { object_list_initialize, object_list_dispose, object_list_initialize_for_new_map, object_list_dispose_from_old_map, NULL, NULL, NULL, NULL, NULL },
    { function_10a980, function_10a9d0, function_10a9e0, function_10aab0, NULL, NULL, NULL, NULL, NULL },
    { function_1ec420, function_1ec470, function_1ec480, function_1ec4b0, NULL, NULL, NULL, NULL, NULL },
    { function_12560, function_141c0, function_22590, function_226c0, function_226a0, function_0226b0, NULL, NULL, NULL },
    { function_2b4a0, function_2b5c0, function_2b540, function_02b5a0, NULL, NULL, NULL, NULL, NULL },
    { function_175f40, function_175f40, function_175f40, function_175f40, NULL, NULL, NULL, NULL, NULL },
    { function_183e40, function_175f40, function_183ec0, function_175f40, function_183ee0, function_183f00, NULL, NULL, NULL },
    { function_1552e0, function_175f40, function_155380, function_155490, NULL, NULL, NULL, NULL, NULL },
    { function_16efb0, function_175f40, function_16f0e0, function_175f40, function_16f120, function_175f40, NULL, NULL, NULL },
    { function_17d220, function_17d2a0, decals_initialize_for_new_map, function_17d330, decals_update_locations, function_17d440, NULL, (t_subsystem_440dd8_callback_20)decals_render, NULL },
    { function_175f40, function_175f40, function_175f40, function_175f40, NULL, NULL, NULL, NULL, NULL },
    { function_17b7b0, function_17b850, function_17b870, function_17b8a0, contrails_update_locations, function_175f40, NULL, NULL, NULL },
    { function_175b50, effects_dispose, function_175c10, effects_dispose_from_old_map, function_175d70, function_175f40, NULL, NULL, NULL },
    { function_175f40, function_175f40, function_175f40, function_175f40, function_03f2b0, function_175f40, NULL, NULL, NULL },
    { function_175f40, function_175f40, function_211030, function_175f40, NULL, NULL, NULL, NULL, NULL },
    { function_221850, function_2218f0, function_2218a0, function_2218e0, NULL, NULL, NULL, NULL, NULL },
    { function_1253d0, function_125600, function_125690, function_1257b0, sound_update_locations, function_175f40, NULL, NULL, NULL },
    { function_20aee0, function_20af50, function_20af90, function_175f40, NULL, NULL, NULL, NULL, NULL },
    { object_looping_sounds_initialize, object_looping_sounds_dispose, object_looping_sounds_initialize_for_new_map, object_looping_sounds_dispose_from_old_map, object_looping_sounds_initialize_for_new_structure_bsp, function_175f40, NULL, NULL, NULL },
    { function_225a40, function_175f40, function_225a80, function_175f40, NULL, NULL, NULL, NULL, NULL },
    { function_2229d0, function_175f40, function_222a10, function_222a60, NULL, NULL, NULL, NULL, NULL },
    { function_153870, function_175f40, function_1538b0, function_175f40, NULL, NULL, NULL, NULL, NULL },
    { function_1476c7, function_14783f, function_14784e, function_147920, NULL, NULL, NULL, NULL, NULL },
    { function_13e5c7, function_3361a4, interface_initialize_for_new_map, interface_dispose_from_old_map, NULL, NULL, NULL, NULL, NULL },
    { function_175f40, function_175f40, function_175f40, function_175f40, NULL, NULL, NULL, NULL, NULL },
    { function_13bf00, function_175f40, function_13bf60, function_13bfc0, NULL, NULL, NULL, NULL, NULL },
    { hs_init, script_nodes_dispose, hs_map_begin, hs_map_end, NULL, NULL, NULL, NULL, NULL },
    { function_1fb2f0, function_175f40, function_1fb330, function_1fb350, NULL, NULL, NULL, NULL, NULL },
    { function_175f40, function_175f40, function_175f40, function_175f40, NULL, NULL, NULL, NULL, NULL },
    { function_d4de0, function_175f40, function_d4e20, function_175f40, function_d4e30, function_175f40, (t_subsystem_440dd8_callback_18)function_d4e60, NULL, NULL },
    { function_1c7790, function_1c79c0, function_1c79e0, ai_dispose_from_old_map, function_1c7bb0, function_1c7f60, NULL, NULL, NULL },
    { function_1c25a0, function_1c2600, function_1c2670, function_175f40, function_1c2690, function_1c27a0, NULL, NULL, NULL },
    { function_175f40, function_175f40, function_175f40, function_175f40, function_14b6a0, function_175f40, NULL, NULL, NULL },
    { function_175f40, function_175f40, function_175f40, function_175f40, function_175f40, function_175f40, NULL, NULL, NULL },
    { function_175f40, function_175f40, function_175f40, function_175f40, function_175f40, function_175f40, NULL, NULL, NULL },
    { function_210db0, function_175f40, function_175f40, function_175f40, function_210df0, function_210e10, NULL, NULL, NULL },
    { scenario_ramps_initialize, scenario_ramps_dispose, scenario_ramps_reset_for_map, function_175f40, NULL, NULL, NULL, NULL, NULL },
    { function_175f40, function_175f40, function_175f40, function_175f40, function_175f40, function_175f40, NULL, NULL, NULL },
    { function_225f80, function_175f40, function_225fc0, function_175f40, NULL, NULL, NULL, NULL, NULL },
    { function_175f40, function_175f40, function_175f40, function_175f40, function_175f40, function_175f40, NULL, NULL, NULL },
};

// @retail 0x175f40
void function_175f40()
{
}
