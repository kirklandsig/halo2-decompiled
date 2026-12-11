/* GAME_RESULTS_OBJECT.H: the game results object at 0x510cb0 (0xdcd8
   bytes), in both builds. Retail keeps it as one object: 0x195a40 clears
   it whole, and 0xb3e90, 0x196390, 0x196430, 0x196470 and 0x199460 take its
   base as the whole object. g_game_results is that object, and the old names
   of its pieces (g_510cb0 and the others, docs/unknown_510cb0.md) are macros
   over its fields. g_511000 is the one piece that is not a macro in the check
   build: it keeps its own symbol there, because folding it into the object
   loses 0x196470 (retail reaches its player records through a symbol that
   starts between 0x510fa1 and 0x511034). In the game build it is the object's
   `input` field, so the whole object is cleared and filled in one place. */

#ifndef GAME_RESULTS_OBJECT_H
#define GAME_RESULTS_OBJECT_H

#include "globals.h"
#include "input_record.h"

struct s_game_results
{
	byte valid;                           /* +0       g_510cb0, set last by 0x195a40 */
	byte final;                           /* +1       g_510cb1 */
	byte unknown02;                       /* +2       g_510cb2 */
	byte unknown03[0x12b - 0x3];
	byte team_mode;                       /* +0x12b   g_510ddb */
	byte unknown012c[0x130 - 0x12c];
	long unknown0130;                     /* +0x130   g_510de0 */
	long unknown0134;                     /* +0x134   g_510de4 */
	byte unknown0138[0x17c - 0x138];
	dword game_type;                      /* +0x17c   g_510e2c */
	dword unknown0180;                    /* +0x180   g_510e30 */
	byte unknown0184[0x350 - 0x184];
	s_input_device_globals input;         /* +0x350   g_511000 */
	s_input_entry teams[16];              /* +0xdc4   g_511a74 */
	s_input_counters counters;            /* +0xf44   g_511bf4 */
	byte samples[0xdc24 - 0x4f84];        /* +0x4f84  g_515c34: 1000 samples of 0x24 bytes */
	s_input_address addresses[16];        /* +0xdc24  g_51e8d4 */
	byte unknowndcd4[0xdcd8 - 0xdcd4];
};
typedef char assert_game_results_final[(offsetof(s_game_results, final) == 0x1) ? 1 : -1];
typedef char assert_game_results_unknown02[(offsetof(s_game_results, unknown02) == 0x2) ? 1 : -1];
typedef char assert_game_results_team_mode[(offsetof(s_game_results, team_mode) == 0x12b) ? 1 : -1];
typedef char assert_game_results_unknown0130[(offsetof(s_game_results, unknown0130) == 0x130) ? 1 : -1];
typedef char assert_game_results_unknown0134[(offsetof(s_game_results, unknown0134) == 0x134) ? 1 : -1];
typedef char assert_game_results_game_type[(offsetof(s_game_results, game_type) == 0x17c) ? 1 : -1];
typedef char assert_game_results_unknown0180[(offsetof(s_game_results, unknown0180) == 0x180) ? 1 : -1];
typedef char assert_game_results_input[(offsetof(s_game_results, input) == 0x350) ? 1 : -1];
typedef char assert_game_results_teams[(offsetof(s_game_results, teams) == 0xdc4) ? 1 : -1];
typedef char assert_game_results_counters[(offsetof(s_game_results, counters) == 0xf44) ? 1 : -1];
typedef char assert_game_results_samples[(offsetof(s_game_results, samples) == 0x4f84) ? 1 : -1];
typedef char assert_game_results_addresses[(offsetof(s_game_results, addresses) == 0xdc24) ? 1 : -1];
typedef char assert_game_results_size[(sizeof(s_game_results) == 0xdcd8) ? 1 : -1];

extern s_game_results g_game_results;

#define g_510cb0 (g_game_results.valid)
#define g_510cb1 (g_game_results.final)
#define g_510cb2 (g_game_results.unknown02)
#define g_510ddb (g_game_results.team_mode)
#define g_510de0 (g_game_results.unknown0130)
#define g_510de4 (g_game_results.unknown0134)
#define g_510e2c (g_game_results.game_type)
#define g_510e30 (g_game_results.unknown0180)
#if GAME_BUILD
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
