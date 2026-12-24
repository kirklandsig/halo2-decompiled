/* GAME_RESULTS_OBJECT.H: the game results object at 0x510ca0 (0xdce8
   bytes), in both builds: the enable, lock and 0x510ca2 bytes, then the
   results record at 0x510cb0 (0xdcd8 bytes). Retail keeps it as one object:
   0x195a40 clears the record whole, 0xb3e90, 0x196390, 0x196430, 0x196470
   and 0x199460 take the record's base as the whole record, and 0x1ea5b0
   re-reads the enable byte after a store into the counters, which MSVC does
   only when the two are one object. g_game_results is that object, and the
   old names of its pieces (g_510ca0, g_510cb0 and the others,
   docs/object_at_510cb0.md) are macros over its fields. g_511000 is the one
   piece of the record that is not a macro in the check build: it keeps
   its own symbol there, because folding it into the object loses 0x196470
   (retail reaches its player records through a symbol that starts between
   0x510fa1 and 0x511034). In the game build it is the object's `input`
   field, so the whole record is cleared and filled in one place. */

#ifndef GAME_RESULTS_OBJECT_H
#define GAME_RESULTS_OBJECT_H

#include "globals.h"
#include "input_record.h"

struct s_game_results
{
	byte enabled;                         /* +0       g_510ca0 */
	byte locked;                          /* +1       g_510ca1 */
	byte unknown02;                       /* +2       g_510ca2 */
	byte unknown03;                       /* +3 */
	dword sample_index;                   /* +4       g_510ca4, the next slot of samples */
	dword event_time;                     /* +8       g_510ca8, the last type 2 event (0x1972a0) */
	byte unknown0c[0x10 - 0xc];
	byte valid;                           /* +0x10    g_510cb0, set last by 0x195a40 */
	byte final;                           /* +0x11    g_510cb1 */
	byte unknown12;                       /* +0x12    g_510cb2 */
	byte unknown13;
	long variant_index;                   /* +0x14    g_510cb4 */
	word names[9][0x10];                  /* +0x18    the variant's name in each language */
	bool flag138;                         /* +0x138   0x193470 of the variant */
	bool flag139;                         /* +0x139   0x1934b0 of the variant */
	bool flag13a;                         /* +0x13a   the variant is of type 5 */
	byte team_mode;                       /* +0x13b   g_510ddb */
	byte unknown013c[0x140 - 0x13c];
	long id_a;                            /* +0x140   g_510de0 */
	long id_b;                            /* +0x144   g_510de4 */
	union
	{
		struct
		{
			byte unknown0148[0x18c - 0x148];
			dword game_type;              /* +0x18c   g_510e2c */
			dword unknown0190;            /* +0x190   g_510e30 */
			byte unknown0194[0x360 - 0x194];
			s_input_device_globals input; /* +0x360   g_511000 */
		};
		/* what 0x195a40 fills in: the name runs into the bytes of input */
		struct
		{
			byte options[0x130];          /* +0x148   the options' +0x13c to +0x26b */
			long position_b;              /* +0x278 */
			char name[0x104];             /* +0x27c */
			byte unknown0380[0x394 - 0x380];
			s_input_device_view players[16]; /* +0x394 */
		};
	};
	s_input_entry teams[16];              /* +0xdd4   g_511a74 */
	s_input_counters counters;            /* +0xf54   g_511bf4 */
	byte samples[0xdc34 - 0x4f94];        /* +0x4f94  g_515c34: 1000 samples of 0x24 bytes */
	s_input_address addresses[16];        /* +0xdc34  g_51e8d4 */
	byte unknowndce4[0xdce8 - 0xdce4];
};
typedef char assert_game_results_sample_index[(offsetof(s_game_results, sample_index) == 4) ? 1 : -1];
typedef char assert_game_results_event_time[(offsetof(s_game_results, event_time) == 8) ? 1 : -1];
typedef char assert_game_results_valid[(offsetof(s_game_results, valid) == 0x10) ? 1 : -1];
typedef char assert_game_results_final[(offsetof(s_game_results, final) == 0x11) ? 1 : -1];
typedef char assert_game_results_unknown12[(offsetof(s_game_results, unknown12) == 0x12) ? 1 : -1];
typedef char assert_game_results_team_mode[(offsetof(s_game_results, team_mode) == 0x13b) ? 1 : -1];
typedef char assert_game_results_id_a[(offsetof(s_game_results, id_a) == 0x140) ? 1 : -1];
typedef char assert_game_results_id_b[(offsetof(s_game_results, id_b) == 0x144) ? 1 : -1];
typedef char assert_game_results_game_type[(offsetof(s_game_results, game_type) == 0x18c) ? 1 : -1];
typedef char assert_game_results_unknown0190[(offsetof(s_game_results, unknown0190) == 0x190) ? 1 : -1];
typedef char assert_game_results_input[(offsetof(s_game_results, input) == 0x360) ? 1 : -1];
typedef char assert_game_results_options[(offsetof(s_game_results, options) == 0x148) ? 1 : -1];
typedef char assert_game_results_players[(offsetof(s_game_results, players) == 0x10 + 0x384) ? 1 : -1];
typedef char assert_game_results_teams[(offsetof(s_game_results, teams) == 0xdd4) ? 1 : -1];
typedef char assert_game_results_counters[(offsetof(s_game_results, counters) == 0xf54) ? 1 : -1];
typedef char assert_game_results_samples[(offsetof(s_game_results, samples) == 0x4f94) ? 1 : -1];
typedef char assert_game_results_addresses[(offsetof(s_game_results, addresses) == 0xdc34) ? 1 : -1];
typedef char assert_game_results_size[(sizeof(s_game_results) == 0xdce8) ? 1 : -1];

extern s_game_results g_game_results;

#define g_510ca0 (g_game_results.enabled)
#define g_510ca1 (g_game_results.locked)
#define g_510ca2 (g_game_results.unknown02)
#define g_510ca4 (g_game_results.sample_index)
#define g_510ca8 (g_game_results.event_time)
#define g_510cb0 (g_game_results.valid)
#define g_510cb1 (g_game_results.final)
#define g_510cb2 (g_game_results.unknown12)
#define g_510ddb (g_game_results.team_mode)
#define g_510de0 (g_game_results.id_a)
#define g_510de4 (g_game_results.id_b)
#define g_510e2c (g_game_results.game_type)
#define g_510e30 (g_game_results.unknown0190)
#if GAME_BUILD // the game clears its results as one block, so this must be a part of them and no second copy
#define g_511000 (g_game_results.input)
#else
extern s_input_device_globals g_511000; /* its own symbol in the check build: folding it in loses 0x196470 */
#endif
#define g_511a74 (g_game_results.teams)
#define g_511bf4 (g_game_results.counters)
#define g_51e8d4 (g_game_results.addresses)

inline s_input_device_view *input_device(long index)
{
	return (s_input_device_view *)((byte *)g_511000.entries + 4) + index;
}

#endif
