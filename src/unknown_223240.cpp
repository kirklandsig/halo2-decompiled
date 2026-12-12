// @flags /O2 /arch:SSE /Gr
#include "unknown_11c920.h"
#include "unknown_0259d0.h"
#include "globals.h"
#include "local_players.h"
#include <string.h>
#include <math.h>

struct short_rect
{
	short v0, v1, v2, v3;
};

struct short_rect_pair
{
	short_rect a, b;
};

struct s_223240
{
	long field_0, field_4, field_8;
	byte field_c[0x74];
	byte field_80[0x30];
	short_rect field_b0, field_b8;
	byte field_c0[0xf4 - 0xc0];
	real histogram_range[2][3]; // current and smoothed low, high and average
	real *histogram;
	long histogram_index;
	dword frame_count;
};

struct s_2f800_source;
struct s_2f800_size;
struct s_2f800_view;
struct s_223080;
struct s_223081;
struct s_unknown_13bf00;
struct s_223241
{
	byte field_0[0x358];
};
/* retail 0x4e9c8c is g_4e9bd4 + 0xb8: the local players' view state (g_4e9bd4[i].state,
   0x358 bytes apart), read here as an array of its own. One object, so a name for it, not a
   second definition (a separate array is never written, so view 0's camera stays zero). */
#define g_4e9c8c ((s_223241 *)&g_4e9bd4[0].state)
extern s_unknown_13bf00 *g_510c50;
struct s_unknown_485a88
{
    byte flag;
    short_rect_pair rects;
};
extern s_unknown_485a88 g_unknown_485a88;
#define g_485a8a (g_unknown_485a88.rects)
extern long g_4e6470, g_4e64a0;
extern byte g_485ac2;
extern real g_5234dc;
typedef char assert_render_view_size[(sizeof(s_223240) == 0x118) ? 1 : -1];

#define INITIAL_RENDER_VIEW { 0, 0, 0, {0}, {0}, {0}, {0}, {0}, \
	{ { 0.0f, 0.75f, 0.4f }, { 0.0f, 0.75f, 0.4f } }, NULL, 0, 0 }
s_223240 g_47f0f8 = INITIAL_RENDER_VIEW;
s_223240 g_47f210[5] =
{
	INITIAL_RENDER_VIEW, INITIAL_RENDER_VIEW, INITIAL_RENDER_VIEW,
	INITIAL_RENDER_VIEW, INITIAL_RENDER_VIEW
};
#undef INITIAL_RENDER_VIEW

void function_2f800(s_2f800_view *, s_2f800_source const *, s_2f800_size const *, s_2f800_size const *);
void __stdcall function_2c8a0(byte const *);
void function_2b5d0(long mode, long count, long players, long layout, s_223240 const *source);
void function_223080(long, long, long, s_223080 *, long, long, s_223081 const *);
bool function_68290(void);
void main_time_wait_for_vblank(void);
void function_13f10(long, long);

// @retail 0x2232a0
void function_2232a0(void)
{
	function_223080(1, NONE, NONE, (s_223080 *)&g_47f0f8, 0, 0, 0);
	function_2c8a0((byte const *)&g_47f0f8);
}

// MATCH with 0x2b5d0 live (machine 3 lane 12 r242's body, in src/unknown_023540.cpp) and the standard-convention
// word on this marker. Without the word, 0x2b5d0's 8-byte alignment need climbs to 0x223240, 0x12b450, 0x12b690 and
// 0x137ed0 (their frames pad). Retail holds no absolute reference to this function, so the word has no address
// escape in retail behind it.
// @retail 0x2234e0 standard
void function_2234e0(void)
{
	long local_1 = NONE;
	long local_2;
	long local_3;
	if (g_4e6470 > 0)
		--g_4e6470;
	if (g_4e64a0 > 0)
		--g_4e64a0;
	if (g_510c50 && ((byte const *)g_510c50)[5])
		local_2 = 1;
	else
	{
		short local_4 = *(short const *)((byte const *)g_4e8c20 + 8);
		local_2 = local_4 < 1 ? 1 : local_4 > 4 ? 4 : local_4;
	}
	long local_0 = 0;
	if (local_2 > 1)
	{
		if (!(g_4e6948 && g_4e6948->flag && g_4e6948->index != NONE &&
			g_4e6948->state == 3) && g_485ac2)
			local_3 = 2;
		else
			local_3 = 1;
	}
	else
		local_3 = 0;
	long view_count = local_2 + 1;
	byte const *local_5 = 0;
	while (local_0 < local_2)
	{
		local_5 = 0;
		for (++local_1; local_1 < 4; ++local_1)
		{
			if (local_player_exists(local_1))
				break;
		}
		if (local_1 >= 4)
		{
			local_1 = NONE;
		}
		else
		{
			local_5 = 0;
			if (g_4686c4 != NONE)
				local_5 = g_4e9c8c[local_1].field_0;
		}
		function_223080(0, local_0, local_1, (s_223080 *)&g_47f210[local_0],
			local_2, local_3, (s_223081 const *)local_5);
		++local_0;
	}
	function_223080(1, NONE, NONE, (s_223080 *)&g_47f210[view_count - 1], 0, 0, 0);
	function_2b5d0(3, view_count, local_2, local_3, g_47f210);
}

// @retail 0x223240
void function_223240(void)
{
	if (g_4e6948 && g_4e6948->flag1120 && g_4e6948->index != NONE && !function_68290())
		function_2234e0();
	else
		function_2232a0();
	bool local_0 = g_4e6470 <= 0 && g_4e64a0 <= 0;
	main_time_wait_for_vblank();
	if (local_0)
		function_13f10(0, 0);
}
