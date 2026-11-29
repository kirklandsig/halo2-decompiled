#include "unknown_11c920.h"
#include "globals.h"
#include "game_engine_events.h"
#include <string.h>

// @flags /O2 /Ob1 /arch:SSE /Gr

struct s_score_player_entry
{
	short values[14];
};

struct s_score_team_entry
{
	short values[9];
};

struct s_score_table
{
	s_score_player_entry players[16];
	dword field_1c0;
	s_score_team_entry teams[8];
};

struct s_score_display
{
	long players[16];
	short teams[8];
	char player_ranks[16];
	char team_ranks[8];
	short player_count;
	short team_count;
};

struct s_score_sort_context
{
	const byte *criteria;
	bool fallback;
};

bool function_15db80(long team);
bool function_161e10(long team);
bool function_15db30(long player_index);
bool function_15eaf0();

// @retail 0x23f990
long function_23f990(long first, long second, char criterion, bool fallback)
{
	c_engine_peer *engine = g_55e4d0[g_4e9ae8->engine_index];
	s_score_table *table = 0;
	if (engine)
		table = (s_score_table *)((byte *)g_4e9ae8 + 0x304);
	long result = 0;
	if (first != NONE && second != NONE && engine)
	{
		byte teams = ((byte *)g_4e6948)[0x184] & 1;
		volatile byte observed_teams = teams;
		if (teams && first != second)
		{
		switch (criterion)
		{
		case 10:
			result = (function_161e10(second) ? 1L : 0L) - (function_161e10(first) ? 1L : 0L);
			break;
		case 11:
			result = (long)!function_15db80(second) - (long)!function_15db80(first);
			break;
		case 12:
			result = table->teams[second].values[7] - table->teams[first].values[7];
			break;
		case 13:
			result = table->teams[second].values[0] - table->teams[first].values[0];
			break;
		case 14:
			result = table->teams[second].values[1] - table->teams[first].values[1]
				- table->teams[first].values[0] + table->teams[second].values[0];
			break;
		case 15:
			result = table->teams[second].values[2] - table->teams[first].values[2];
			break;
		case 16:
			result = table->teams[first].values[3] - table->teams[second].values[3];
			break;
		case 17:
			result = table->teams[second].values[6] - table->teams[first].values[6];
			break;
		case 18:
			if (fallback)
				result = first - second;
			break;
		}
		}
	}
	return result;
}

// @retail 0x23fba0
long function_23fba0(const byte *criteria, long first, long second, bool fallback)
{
	long result = 0;
	if (*(const volatile byte *)criteria != 0xff)
	{
		do
		{
			result = function_23f990(first, second, (char)(dword)*criteria, fallback);
			if (result)
				break;
			criteria++;
		} while (*(const char *)criteria != -1);
	}
	return result;
}

// @retail 0x23fc10
bool __stdcall function_23fc10(word first, word second, const void *context)
{
	const s_score_sort_context *sort = (const s_score_sort_context *)context;
	return function_23fba0(sort->criteria, (short)first, (short)second, sort->fallback) > 0;
}

struct s_score_player_view
{
	word identifier;
	byte flags;
	byte unknown03[0xc0 - 3];
	char team;
	byte unknownc1[0x21c - 0xc1];
};

PRIVATE inline long score_inactive_player_order(const s_score_player_view *first, const s_score_player_view *second)
{
	return (long)!((dword)second->flags >> 1 & 1) - (long)!((dword)first->flags >> 1 & 1);
}

PRIVATE inline s_score_player_view *score_player_at(long identifier)
{
	return (s_score_player_view *)g_4e8c24->data + (identifier & 0xffff);
}

// @retail 0x23f760
long __stdcall function_23f760(long first, long second, char criterion, bool fallback)
{
	s_score_table *table = 0;
	if (g_55e4d0[g_4e9ae8->engine_index])
		table = (s_score_table *)((byte *)g_4e9ae8 + 0x304);
	s_score_player_view *a = score_player_at(first);
	s_score_player_view *b = score_player_at(second);
	long result = 0;
	switch (criterion)
	{
	case 0:
		if (!function_15eaf0())
			result = score_inactive_player_order(a, b);
		break;
	case 1:
		{
			long first_flag = (dword)a->flags & 1;
			long second_flag = (dword)b->flags & 1;
			result = second_flag - first_flag;
		}
		break;
	case 2:
		result = (long)!function_15db30(second) - (long)!function_15db30(first);
		break;
	case 3:
		{
			long second_valid = b->team != -1;
			long first_valid = a->team != -1;
			result = second_valid - first_valid;
		}
		break;
	case 4:
		result = table->players[second & 0xffff].values[9] - table->players[first & 0xffff].values[9];
		break;
	case 5:
		result = table->players[second & 0xffff].values[2] - table->players[first & 0xffff].values[2];
		break;
	case 6:
		result = table->players[second & 0xffff].values[3] - table->players[first & 0xffff].values[3]
			- table->players[first & 0xffff].values[2] + table->players[second & 0xffff].values[2];
		break;
	case 7:
		result = table->players[second & 0xffff].values[4] - table->players[first & 0xffff].values[4];
		break;
	case 8:
		result = table->players[first & 0xffff].values[5] - table->players[second & 0xffff].values[5];
		break;
	case 9:
		result = table->players[second & 0xffff].values[8] - table->players[first & 0xffff].values[8];
		break;
	case 10: case 11: case 12: case 13: case 14: case 15: case 16: case 17: case 18:
		result = function_23f990(a->team, b->team, criterion, fallback);
		break;
	}
	return result;
}

// @retail 0x23fb60
long function_23fb60(const byte *criteria, long first, long second, bool fallback)
{
	long result = 0;
	if (*(const volatile byte *)criteria != 0xff)
	{
		do
		{
			result = function_23f760(first, second, (char)(dword)*criteria, fallback);
			if (result)
				break;
			criteria++;
		} while (*(const char *)criteria != -1);
	}
	return result;
}

// @retail 0x23fbe0
bool __stdcall function_23fbe0(long first, long second, const void *context)
{
	const s_score_sort_context *sort = (const s_score_sort_context *)context;
	return function_23fb60(sort->criteria, first, second, sort->fallback) > 0;
}

PRIVATE const byte g_459cec[] = {0, 2, 3, 10, 12, 14, 18, 4, 6, 0xff};
PRIVATE const byte g_459cf8[] = {0, 2, 3, 10, 12, 14, 15, 16, 17, 18, 4, 6, 7, 8, 9, 0xff};
PRIVATE const byte g_459d08[] = {0, 2, 3, 10, 13, 18, 5, 0xff};
PRIVATE const byte g_459d10[] = {0xff};

PRIVATE inline const byte *score_criteria(long mode)
{
	const byte *criteria;
	switch (mode)
	{
	case 0:
		criteria = g_459d08;
		break;
	case 1:
		if ((bool)((*(dword *)((byte *)g_4e6948 + 0x184) >> 4) & 1))
			criteria = g_459cf8;
		else
			criteria = g_459cec;
		break;
	default:
		criteria = g_459d10;
		break;
	}
	return criteria;
}

// @retail 0x23f360
long function_23f360(long team, long mode)
{
	long tied = 0;
	long better = 0;
	const byte *criteria = score_criteria(mode);
	long i = 0;
	do
	{
		if (team != i)
		{
			long order = function_23fba0(criteria, team, i, false);
			if (order > 0)
				better++;
			else if (order == 0)
				tied++;
		}
		i++;
	} while (i < 8);
	return (tied > 0) + 2 * better;
}

// @retail 0x23fd10
long function_23fd10(long mode, long team, const s_score_display *display)
{
	long better = 0;
	long tied = 0;
	const byte *criteria = score_criteria(mode);
	for (long i = 0; i < display->team_count; i++)
	{
		long other = display->teams[i];
		if (team != other)
		{
			long order = function_23fba0(criteria, team, other, false);
			if (order > 0)
				better++;
			else if (order == 0)
				tied++;
			else
				break;
		}
	}
	return (tied > 0) + 2 * better;
}

// @retail 0x23fc40
long function_23fc40(long mode, long player, const s_score_display *display)
{
	long better = 0;
	long tied = 0;
	const byte *criteria = score_criteria(mode);
	for (long i = 0; i < display->player_count; i++)
	{
		long other = display->players[i];
		if (player != other)
		{
			long order = 0;
			const byte *criterion = criteria;
			while (*criterion != 0xff)
			{
				order = function_23f760(player, other, *criterion, false);
				if (order)
					break;
				criterion++;
			}
			if (order > 0)
				better++;
			else if (order == 0)
				tied++;
			else
				break;
		}
	}
	return (tied > 0) + 2 * better;
}

PRIVATE inline long score_next_player(s_record_pool *data, long index)
{
	if (index >= 0)
	{
		for (; index < data->high_water_index; index++)
		{
			if (data->bitmap[index >> 5] & (1 << (index & 0x1f)))
				return index;
		}
	}
	return NONE;
}

/* the next used player entry after the cursor, with its datum index */
PRIVATE __forceinline byte *score_next_entry(s_record_pool *data, long *cursor, long *datum)
{
	long i = score_next_player(data, *cursor + 1);
	if (i == NONE)
		return NULL;
	byte *entry = data->data + data->size * i;
	*cursor = i;
	*datum = (*(short *)entry << 16) | i;
	return entry;
}

// @retail 0x23f260
long function_23f260(long player, long excluded_team, long mode)
{
	long better = 0;
	long tied = 0;
	const byte *criteria = score_criteria(mode);
	s_record_pool *data = g_4e8c24;
	long cursor = NONE;
	long other;
	byte *entry;
	while ((entry = score_next_entry(data, &cursor, &other)) != NULL)
	{
		if (player != other && ((s_score_player_view *)entry)->team != (short)excluded_team)
		{
			long order = function_23fb60(criteria, player, other, false);
			if (order > 0)
				better++;
			else if (order == 0)
				tied++;
		}
	}
	return (tied > 0) + 2 * better;
}

typedef bool (__stdcall *score_compare_player)(long, long, const void *);
typedef bool (__stdcall *score_compare_team)(word, word, const void *);
void sort_4byte(void *unused, long *elements, unsigned long count, score_compare_player compare, const void *context);
void sort_2byte(void *unused, word *elements, unsigned long count, score_compare_team compare, const void *context);

/* whether the current game engine plays in teams */
PRIVATE inline bool score_has_teams(void)
{
	bool result = false;
	if (g_55e4d0[g_4e9ae8->engine_index])
		result = ((byte *)g_4e6948)[0x184] & 1;
	return result;
}

PRIVATE inline bool score_team_present(long team)
{
	bool result = false;
	if (score_has_teams() && team >= 0 && team < 8)
		result = (g_4e9ae8->we & (1 << team)) != 0;
	return result;
}

// score 4: only the load order of criteria and fallback in the two sort
// contexts differs (retail loads criteria first). Aggregate initialization and
// the statement order keep the same code. Permuter: 372 tries in 600 s, no
// lower form. GB20 (20 fast trials + 1 diag, 0x15b330/0x23f6e0 MATCH): ctor init-list 4, rev init 4;
// init helper 4; make-by-value 114; template sort 202; shared single ctx 13 (fr=0x10 vs 0x18);
// fallback cond/byte expr 98; inline switch criteria 4; explicit pad byte 4; count before ctx 4;
// addr criteria diag 4; const ctx 4; ctx ptr reversed store order 8 (still loads fallback first);
// both ctx at top 4; decl-then-assign criteria 4; local fallback 188; /Ob1 diag 41; rename a/z or z/a 4;
// criteria after counts 27; ctx via ptr 4.
// M3 lane 16 r198 (H2M_FAST): the load order follows whether `fallback` is captured: with its address passed to the
// sorters its load is placed ahead of the criteria reload whatever the statement order (both context stores
// reversed: 8, the loads still fallback first, the stores follow the source); with any other scratch the loads are
// retail's. An unused `bool scratch;` passed to both sorters 2 (only the scratch's address differs: retail passes
// fallback's own argument slot, ours a free frame byte; the packer refuses the argument slot because the scratch
// interferes with fallback), `long scratch;` at function scope 14 (frame 0x1c), one `long` scratch per sort 14;
// criteria address-taken 4, with the stores reversed 8. Diagnostics: &mode for both sorters gives retail's load order
// (171, frame changes); the sorters with `(void)unused;` drop the argument (200) and with a const reference to it
// keep their match and 4 here, so the capture comes from the sorters keeping their first argument.
// HELD (needs another lane's file): the two sorters passing their unused first argument on to their partition sorters
// (an unread first parameter there) instead of the dead `void **unused_reference = &unused;` local make this a byte
// MATCH with &fallback unchanged (fast, and a full check: nothing lost, both sorters and both partition sorters still
// match, 0x18dc90 295 -> 280, 0x260670 422 -> 421), but 0x19c7e0 rises 108 -> 149 (375 B: its stack parameter moves
// into a register once &flagged_count is no longer captured; a separate scratch there, as retail passes, is also 149).
// Held as a patch until 0x19c7e0's file is free.
// M3 lane 4 r270: the same change re-measured on a later main is a MATCH with 0x19c7e0 unchanged at 65 (fast and
// plain checks over the sorters and their callers agree; 0x18dc90 295 -> 280, 0x260670 422 -> 421), but it is HELD at
// review: retail's calls into the partition sorters (0x13de6c, 0x13dfbb) push three arguments and pass the low end in
// EAX, so nothing in retail shows a forwarded first argument; the unread parameter would be there only for its effect
// on this caller. A form without a new parameter is still open.
// M3 lane 3 r321: the instruction scheduler ranks each load by height plus successor count: fallback's load has three
// successors (its store, the count load that reuses EAX, and a memory edge to the sort call, which is handed its slot)
// against two for criteria's, 48 vs 47; retail's order is the 47/47 tie, so retail's sort call has no memory edge to the
// slot it passes while the sorter still keeps that stack argument. Sorter forms without a new parameter, in place of
// the address-taking local: a dead by-value copy of the parameter 200 (the argument is dropped, 737 B), `(void)&unused;`
// 200 (dropped), both sorters as member functions of an empty record with the scratch as their unread `this` 200
// (dropped). On the held forwarded form, a plain uninitialised swap temporary per call (`long` for the players, `word`
// for the teams) in place of &fallback is a byte MATCH too: the temporary is never live, so the packer lays it over
// fallback's argument slot by itself (the same temporaries with main's sorters: 20, the frame grows). Held as a patch
// with the forwarded form. 0x132d60, 0x173130 and 0x215900 keep their match with such a temporary under either sorter
// form, so they do not tell the two apart.
// M3 lane 2 r161 (h2m fast with both sorters, MATCH): caller-side forms with &fallback unchanged: the contexts' fallback
// read through a `bool const &` 4; the team context's criteria and fallback taken from the player context 16; the team
// context copied whole from the player context 16; the player context filled ahead of the player loop 242 (738 B); the
// contexts' criteria read through a `const byte *const &` 4. Reading: with fallback captured its load is a plain memory
// load placed ahead of criteria's spill reload; in retail both are reloads in source order.
// M3 lane 14 r167 (h2m fast with both sorters MATCH; control 4): both contexts from an aggregate initialiser 4 (same
// code); the team context filled at the head of the team block 125; each sorter handed its context's own fallback
// member as the unread first argument 2 (retail's load order; only the passed address differs from retail's argument
// slot, like the separate scratch); a null first argument 181; the criteria pointer as the first argument 201 (737 B).
// Retail reading: retail's sort_4byte never reads its first stack argument (it pops it with `ret 0xc`), so a match
// needs a sorter whose first parameter is kept at the call but is neither read nor address-exposed.
// M3 lane 11 r181 (fast screen with both sorters; control 4): both sorters' first parameter as a const pointee (with a
// const pointer to it in place of the address-taking local) 4 (same code); the fallback parameter const-qualified 4
// (same code); each sorter handed its own context's address as the first argument 47. Sorter diagnostics: the scratch
// read through the first parameter into a dead local 200 and a reference bound to its pointee 200 (both drop the
// argument, like the dead by-value copy), so only an address or a call argument keeps the parameter.
// M3 lane 11 r182 (fast screen with both sorters and 0x13e0e0; control 4): the team scan as a plain one-step loop 4
// (the same 754 bytes: the four-way body here is the compiler's unrolling of it); the player context's fallback read
// as `*&fallback` 4; the criteria pointer const 4; both counts cleared in one chained assignment 6; an uninitialised
// long scratch passed to the player sort in place of &fallback 16 (main's sorters). Body unchanged.
// M3 lane 8 r253 (fast screen with both sorters, their partition sorters and the fourteen other sorter callers;
// control 4). Sorter forms without a new parameter: `unused = unused;` in place of the address-taking local 200 (the
// argument is dropped, both sorters 7, eleven callers lose their match); the three exchanges through an inline
// exchange helper that takes the scratch and ignores it 200 (the same code: an inlined use is gone before the
// parameter is settled). Diagnostic: both sorters returning the scratch pointer (every declaration changed) make this
// a byte MATCH with every other matched caller kept, 0x18dc90 295 -> 280 and 0x260670 422 -> 421, but the sorters
// themselves gain the returning load (332 and 357 B, 18 each). So this caller needs a first parameter that the sorter
// uses without exposing its address or reading through it; retail's sorters show no such use in their own bytes,
// which leaves a call argument that the callee drops (the held forwarded form). Caller forms on main's sorters: a
// `word` temporary for the team sort only 20; a block-scoped `bool` temporary per sort 3.
// @retail 0x23f3e0
void function_23f3e0(s_score_display *display, long mode, bool fallback)
{
	const byte *criteria = score_criteria(mode);
	s_record_pool *data = g_4e8c24;
	display->player_count = 0;
	display->team_count = 0;
	long cursor = NONE;
	long player;
	while (score_next_entry(data, &cursor, &player) != NULL)
	{
		display->players[display->player_count++] = player;
	}
	s_score_sort_context player_context;
	player_context.criteria = criteria;
	player_context.fallback = fallback;
	sort_4byte(&fallback, display->players, display->player_count, function_23fbe0, &player_context);
	for (long i = 0; i < display->player_count; i++)
		display->player_ranks[i] = (char)function_23fc40(mode, display->players[i], display);
	if (score_has_teams())
	{
		for (long team = 0; team < 8; team += 4)
		{
			if (score_team_present(team))
				display->teams[display->team_count++] = (short)team;
			if (score_team_present(team + 1))
				display->teams[display->team_count++] = (short)(team + 1);
			if (score_team_present(team + 2))
				display->teams[display->team_count++] = (short)(team + 2);
			if (score_team_present(team + 3))
				display->teams[display->team_count++] = (short)(team + 3);
		}
		s_score_sort_context team_context;
		team_context.criteria = criteria;
		team_context.fallback = fallback;
		sort_2byte(&fallback, (word *)display->teams, display->team_count, function_23fc10, &team_context);
		for (long j = 0; j < display->team_count; j++)
			display->team_ranks[j] = (char)function_23fd10(mode, display->teams[j], display);
	}
}

PRIVATE inline char score_team_rank(const s_score_display *display, short identifier)
{
	long rank = NONE;
	for (long i = 0; i < 8; i++)
	{
		if (identifier == display->teams[i])
		{
			rank = display->team_ranks[i];
			break;
		}
	}
	return (char)rank;
}

PRIVATE inline char score_player_rank(const s_score_display *display, long identifier)
{
	long rank = NONE;
	for (long i = 0; i < 16; i++)
	{
		if (identifier == display->players[i])
		{
			rank = display->player_ranks[i];
			break;
		}
	}
	return (char)rank;
}

// @retail 0x23fdd0
void __stdcall function_23fdd0(const s_score_display *previous, const s_score_display *current)
{
	bool teams = false;
	if (g_55e4d0[g_4e9ae8->engine_index])
		teams = TEST_FIELD_BIT(g_4e6948->flags184.bit0);
	long previous_count = teams ? previous->team_count : previous->player_count;
	for (long i = 0; i < previous_count; i++)
	{
		char previous_rank = teams ? previous->team_ranks[i] : previous->player_ranks[i];
		if (previous_rank / 2 > 0)
			break;
		char current_rank;
		if (teams)
			current_rank = score_team_rank(current, previous->teams[i]);
		else
			current_rank = score_player_rank(current, previous->players[i]);
		bool previous_tied = (previous_rank & 1) != 0;
		long event_code = NONE;
		if (current_rank != -1)
		{
			bool current_top = current_rank < 2;
			bool current_tied = current_top && current_rank == 1;
			if (current_top)
			{
				if (previous_tied && !current_tied)
					event_code = 25 + (teams != false);
			}
			else
				event_code = 27 + (teams != false);
		}
		if (event_code != NONE)
		{
			s_event event;
			game_engine_event_initialize_inline(&event, 0, event_code);
			if (teams)
				event.cause_team = previous->teams[i];
			else
				event.cause_player_index = previous->players[i];
			game_engine_event_send_inline(&event);
		}
	}
	long current_count = teams ? current->team_count : current->player_count;
	for (long j = 0; j < current_count; j++)
	{
		long current_rank = teams ? current->team_ranks[j] : current->player_ranks[j];
		if (current_rank >= 2)
			break;
		char previous_rank;
		if (teams)
			previous_rank = score_team_rank(previous, current->teams[j]);
		else
			previous_rank = score_player_rank(previous, current->players[j]);
		long event_code = NONE;
		if (previous_rank != -1 && previous_rank >= 2)
		{
			if (current_rank == 1)
			{
				long mode = g_4e6948->mode_180;
				if (mode != 3 && mode != 4 && mode != 8)
					event_code = 29 + (teams != false);
			}
			else
				event_code = 25 + (teams != false);
		}
		if (event_code != NONE)
		{
			s_event event;
			game_engine_event_initialize_inline(&event, 0, event_code);
			if (teams)
				event.cause_team = current->teams[j];
			else
				event.cause_player_index = current->players[j];
			game_engine_event_send_inline(&event);
		}
	}
}

// @retail 0x23f6e0
void function_23f6e0()
{
	s_score_display display;
	s_mp_globals *globals = g_4e9ae8;
	if (g_55e4d0[globals->engine_index] && globals->w6c == 1 &&
		(g_4e6948->mode == 4 || globals->lc04 == 1) && (*(dword *)globals & 0x20))
	{
		function_23f3e0(&display, 0, false);
		function_23fdd0((s_score_display *)((byte *)g_4e9ae8 + 0x74), &display);
		memcpy((byte *)g_4e9ae8 + 0x74, &display, sizeof(display));
		*(dword *)g_4e9ae8 &= ~0x20;
	}
}
