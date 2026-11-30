// @flags /O2 /arch:SSE /Gr
/* UNKNOWN_146240.CPP: the global random seed, random unit vectors and the game
time globals */

#include "unknown_11c920.h"
#include "globals.h"
#include "unknown_123b30.h"
#include <xtl.h>
#include <time.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

vector3f g_4417f0[1026];

// @retail 0x146240
void random_initialize(void)
{
	s_random_globals *globals = (s_random_globals *)function_123d40("random", "random", sizeof(s_random_globals));

	g_4e7408 = globals;
	globals->unknown0 = 0x78a8;
	dword time_seed = (dword)time(0);
	dword seed = (dword)rand();
	seed ^= GetTickCount();
	g_4e7408->seed = seed ^ time_seed;
}

// @retail 0x1462b0
dword function_1462b0(void)
{
	dword seed = (dword)time(0);
	seed = (dword)rand() ^ GetTickCount() ^ seed;
	return seed;
}

// @retail 0x1462e0
vector3f *random_unit_vector(vector3f *result, dword *seed)
{
	*seed = 1664525 * *seed + 1013904223;
	short index = (short)(((*seed >> 16) * 0x402) >> 16);
	*result = g_4417f0[index];
	return result;
}

PRIVATE inline void rotate_scalars_146320(vector3f *v, real axis_i, real axis_j, real axis_k, real sine, real cosine)
{
	real projection = (v->k * axis_k + v->j * axis_j + v->i * axis_i) * (1.f - cosine);
	real cross_j = v->k * axis_i - v->i * axis_k;
	real cross_k = v->i * axis_j - v->j * axis_i;
	v->i = v->i * cosine + projection * axis_i - (v->j * axis_k - v->k * axis_j) * sine;
	v->j = v->j * cosine + projection * axis_j - cross_j * sine;
	v->k = v->k * cosine + projection * axis_k - cross_k * sine;
}

// score 66 (was 106): fast build on r848
// b15D (11-17) walk against retail, fast build on r848: no logic difference found. Checked against
// 0x146320-0x14653f: the seed advance (0x146339 once for the unit vector; 0x146422 once more, only on the rotated
// path, inside the inlined function_259d0), cross-product operand order, the x87 sum of squares (k, j, i at
// 0x1463b2-0x1463c8), the fabs test (0x1463dc `ja`: NaN falls through), the `> 0` test (0x1463f0 comiss, 0x14641c
// `jbe`: NaN skips), min + r * (max - min) at 0x146450-0x146470, the shared 1.0 (1/magnitude and 1 - cos), the (k,
// j, i) dot sum and each component's `v*cos + proj*axis - cross*sin` order all agree; constants 1.0, 0.0, 1e-4 and
// 1.5259022e-05 read back as expected. Left: retail loads the three axis values into xmm1-3 first and scales them in
// registers (0x1463f7-0x146418); ours folds each load into its multiply (scale copied first), so the axes take
// xmm3-5 after 1.0/magnitude in xmm1/xmm2 and the rotation differs only in register numbers (bytes 548, retail 546).
// Scores: scaled values as new locals (old form) 106 (0x20 frame, axis_k spilled); in place with a local scale 88
// (544 bytes; any operand order, `*=`, k-j-i order the same); scalars for the cross terms 91/97/77; in place with
// the division written per statement (kept) 66; same inside the `> 0` block 73; after the angle 81; helper taking
// the axis by pointer 66.
// M3 lane 15 r135 (the coordinator's rotation-family screen, h2m fast): rotate_scalars_146320 through include/axis_rotation.h's helper on the axis local 93 (552 B). Restored.
// M3 lane 7 r243 (fast with 0xf6060, 0xf62f0, 0x179fb0, 0xce6b0, all unchanged; control 66): product operand order
// here ignores spelling. vector3f_scale (normalize3d.h) for the scaling 66 and normalize3d for the length, the test and
// the scaling 66 (both the same code); cross3f (vector_products.h) with length_sq3f 66 (same code); that with a named
// `inverse = 1.0f / magnitude` and `axis.i *= inverse` per component 67 (551 B: retail's scaling, each axis loaded into
// a register and multiplied by the inverse, but in xmm3-5 where retail has xmm1-3: the rotation's cross_j/cross_k
// rank above the axes, 126 vs 108, and the rotation still copies the projection where retail multiplies each axis in
// place); with dot3f for the length 67 (same code); with the rotation taking the axis by pointer 67 (same code); with
// include/axis_rotation.h's helper 96 (554 B); cross3f + length_sq3f + vector3f_scale 107, with the pointer rotation 109;
// cross3f + normalize3d + the pointer rotation 100.
// M3 lane 16 r205 (reduced-image screen with 0xf6060, 0xf62f0, 0x179fb0, 0x17c0e0, all MATCH each run; control 66). Rank reading of
// the first difference: the axis components are scalar symbols ranked 0x10180/0x101e0/0x10220 (i/j/k) and the shared
// reciprocal temporary ranks 0x15380, so each scaling product puts the reciprocal first; retail loads each axis value
// first. Forms: a named `inverse` with `axis.i *= inverse` 88 (544 B), `axis.i /= magnitude` 88, `axis.i = axis.i /
// magnitude` 88 (both the same code as the named inverse); lane 7's cross3f + length_sq3f + named inverse re-measured
// 67 (551 B), with cross_i also named ahead of the updates 67 (same code). A forced-ranking search on the 67 form: the
// best single decision (one cross term below the axes, 126 -> 107) gives 63, so several decisions remain.
// M3 lane 12 r205 (reduced-image screen with 0xf6060, 0xf62f0, 0x179fb0, 0x17c0e0, all MATCH each run; control 66).
// HELD lead: a byte match (plain check; the four matched callers kept, 0xce6b0 2, 0xfaa60 1146 and 0x104150 1121
// unchanged), not kept because the full image then loses the layout-tie functions 0x1c4590 (5) and 0x24cf66 (2): the
// body newly expands cross3f, normalize3d, vector3f_scale and dot3f in this file, ahead of theirs. Held as a patch.
// The form has three parts. (1) The result pointer as the LAST parameter (definition, six declarations, seven calls;
// every caller's argument setup is the same for either order): the offset-0 loads through it then rank 0x12008
// (parameter symbol 1, was 3) and the rotation's dot comes out k, j, i as retail. (2) The body through the existing
// helpers with no direct mention of the axis members, `vector3f *unit = &axis; cross3f(forward, &random_vector, unit);
// if (normalize3d(unit) > 0.0f) { angle, s, c; rotate(result, unit, s, c); }`: the member symbols are then numbered
// late, above the rotation's projection (retail multiplies each axis by it in place) and, with the pointer local,
// above the reciprocal (retail's scaling). (3) The rotation helper taking the axis by pointer with `real dot = v->k *
// axis->k + v->j * axis->j + v->i * axis->i; real versine = 1.f - cosine; real projection = dot * versine;` and the
// three cross terms named: the scaled k component is then the function's 33rd symbol, which ranks above the
// offset-0 load, so `axis.k * result->i` copies the axis (0x146488) while every other product loads the vector first.
// Scores, old parameter order: helpers only with the dot written k, j, i 100 (550 B, aligned 14 rows); with dot3f 18
// (546 B; cross_i named or not, the factors either way round); cross_k ahead of cross_j 27; the crosses ahead of the
// projection 72 to 76; the existing cross-file rotate_vector_170d70 68; axis_rotation.h's helper 75; normalize_inline
// 71; cross3f_staged 100; a hand length with vector3f_scale 109; the scale into a second vector 89; the axis by value
// 157, by const reference 18; the scalar helper fed after normalize3d 107; cross3f inside the rotation 73 to 89; sine
// and cosine unnamed 68; the length named 123; the copy of forward after the cross 117; a const reference to the axis
// inside the test 16; the pointer local 16 (547 B), with the dot written out 12. Result last: main's body 66; helpers
// only with dot3f 12; the pointer local with the written dot 6 (only the 0x146488 product left), with cross_i named
// 10, with dot3f 10, with a second pointer local for the random vector 6 (full image 6 at +0x12f with one more
// symbol: the vector's offset loads then rank 0x18008 and the dot's k term wraps below the others), the length named
// 115; dot and versine named without cross_i, or versine alone, 6 or 10. Diagnostics (unused locals, not kept): on
// main's body 0 to 7 of them with 0 to 2 extra float parentheses 66, with 3 parentheses 88 (544 B); on the 18 form 1
// to 5 give 18, 6 to 8 give 16; on the 6 form 68 or 69 match in the reduced image and exactly 3 in the full image (1,
// 2, 4, 5, 6 stay 6), which is how the 33rd-symbol reading was found.
// M3 lane 6 r262 (fast screen with 0xf6060, 0xf62f0, 0x179fb0, 0x17c0e0 MATCH and 0xce6b0 2 throughout; control 66): the
// rotation helper taking the axis by pointer with the dot, the versine and all three cross terms named 66; that with a
// named reciprocal and `axis.i *= inverse` per component 66; the axis built by an aggregate initialiser after the
// random-vector call 66; the axis declared ahead of the random vector 66 (all four the same code as this body); the
// length through sqrtf 88 (544 B). Rank reading: each scaling product sorts the shared reciprocal (0x15380) above the
// plain axis members (0x10180, 0x101e0, 0x10220); retail's axis-first order needs the axis read through a helper's
// pointer parameter at read level 3 or more (0x16008 up), as only the held helper form gives. All restored.
// @retail 0x146320
void random_vector_in_cone(dword *seed, vector3f const *forward, vector3f *result, real min_angle, real max_angle)
{
	vector3f random_vector;
	vector3f axis;

	*result = *forward;

	random_unit_vector(&random_vector, seed);

	axis.i = random_vector.k * forward->j - random_vector.j * forward->k;
	axis.j = random_vector.i * forward->k - random_vector.k * forward->i;
	axis.k = random_vector.j * forward->i - random_vector.i * forward->j;
	real magnitude = (real)sqrt(axis.k * axis.k + axis.j * axis.j + axis.i * axis.i);

	if (!(fabs(magnitude) < 0.0001f))
	{
		axis.i = axis.i * (1.0f / magnitude);
		axis.j = axis.j * (1.0f / magnitude);
		axis.k = axis.k * (1.0f / magnitude);
		if (magnitude > 0.0f)
		{
			real angle = function_259d0(seed, __FILE__, __LINE__, min_angle, max_angle);
			real s = (real)sin(angle);
			real c = (real)cos(angle);

			rotate_scalars_146320(result, axis.i, axis.j, axis.k, s, c);
		}
	}
}

// @retail 0x146550
void game_time_globals_allocate(void)
{
	s_game_time_globals *globals = (s_game_time_globals *)function_123d40("game time", "game time", sizeof(s_game_time_globals));

	g_510c54 = globals;
	memset(globals, 0, sizeof(s_game_time_globals));
}

// @retail 0x1465b0
void game_time_globals_initialize(void)
{
	s_game_time_globals *globals = g_510c54;

	memset(globals, 0, sizeof(s_game_time_globals));
	short ticks = g_4e6948->field_2_3;
	globals->field_2_3 = ticks;
	globals->rate = 1.0f / (real)ticks;
	globals->scale = 1.0f;
	globals->active = true;
}

// @retail 0x146610
void game_time_stop(void)
{
	s_game_time_globals *globals = g_510c54;

	if (globals && globals->active)
	{
		globals->active = false;
	}
}

// @retail 0x146630
real game_time_get_seconds(void)
{
	s_game_time_globals *globals = g_510c54;

	if (globals && globals->active)
	{
		return (real)globals->game_time * globals->rate;
	}
	return 0.0f;
}

// @retail 0x146650
long function_146650(void)
{
	return g_510c54->game_time;
}

static inline long game_time_speed_to_ticks(s_game_options_view *options, real speed)
{
	real ticks = (real)options->field_2_3 / speed;
	volatile long result;

	__asm
	{
		fld ticks
		fistp result
	}
	return result;
}

/* sets the game speed: the ticks per second follow from it */
static __forceinline void game_time_apply_speed(real speed)
{
	s_game_options_view *options = g_4e6948;
	real rate = (speed > 0.01f) ? speed : 0.01f;
	long ticks = game_time_speed_to_ticks(options, rate);
	s_game_time_globals *globals = g_510c54;

	globals->rate = 1.0f / (real)ticks;
	globals->field_2_3 = (short)ticks;
	globals->scale = (real)options->field_2_3 / (real)ticks;
}

/* the fields of the game options and the 0x510c50 state read here */
struct s_game_time_options_view
{
	byte unknown00[0xc];
	char mode;
	byte unknown0d[0x1120 - 0xd];
	bool field_1120;
};

struct s_510c50_time_view
{
	byte unknown00[5];
	bool unlimited;
};

struct s_unknown_13bf00;
extern s_unknown_13bf00 *g_510c50;

#include "slot_handler.h"
static __forceinline long real_to_long(real value);

/* the number of ticks the network simulation allows (sets synchronous) */
long function_680c0(bool *synchronous);
PRIVATE void game_time_set_speed_internal(real speed);

/* advances the game time by a frame: the speed ramp, then the whole ticks
   due, the fraction carried to the next frame */
// Each case that lets the candidate through takes the count itself: retail's asynchronous compare jumps into the
// synchronous chain's last branch, two copies of that assignment merged with the branch ahead of them.
// @retail 0x146660
void function_146660(real seconds, real *elapsed, long *ticks_due)
{
	s_game_time_globals *globals = g_510c54;
	s_game_time_options_view *options = (s_game_time_options_view *)g_4e6948;
	long ticks = 0;
	real elapsed_seconds = 0.0f;
	real leftover = 0.0f;

	if (options && options->field_1120)
	{
		if (globals->speed_duration > 0.0f)
		{
			globals->speed_timer += seconds;
			if (globals->speed_duration > globals->speed_timer)
			{
				real t = globals->speed_timer / globals->speed_duration;

				game_time_set_speed_internal((1.0f - t) * globals->speed_initial + globals->speed_final * t);
			}
			else
			{
				game_time_set_speed_internal(globals->speed_final);
				globals->speed_duration = 0.0f;
			}
		}
		if (options->field_1120 && !globals->unknown01 && globals->scale > 0.0f)
		{
			bool synchronous = false;
			bool unlimited = false;
			long maximum_ticks;
			real ticks_elapsed;

			if (g_510c50 && ((s_510c50_time_view *)g_510c50)->unlimited)
			{
				unlimited = true;
			}
			long mode = options->mode;
			/* modes 2 to 5 run on the network's ticks (the test function_138840 makes) */
			bool networked = false;
			if (mode >= 2 && mode <= 5)
			{
				networked = true;
			}
			if (!networked)
			{
				maximum_ticks = globals->field_2_3 * 5;
			}
			else
			{
				maximum_ticks = function_680c0(&synchronous);
				globals = g_510c54;
			}
			if (!synchronous && !unlimited)
			{
				real scale = globals->scale < 1.0f ? 1.0f : (globals->scale > 5.0f ? 5.0f : globals->scale);
				long limit_ticks = real_to_long(scale * 2.0f);

				if (maximum_ticks > limit_ticks)
				{
					maximum_ticks = limit_ticks;
				}
			}
			elapsed_seconds = globals->scale * seconds;
			ticks_elapsed = (real)globals->field_2_3 * elapsed_seconds + globals->leftover_ticks;
			long candidate_ticks = real_truncate(ticks_elapsed);
			/* a synchronous game runs the candidate only when it is one tick short of the network's count */
			bool limited = true;
			if (synchronous)
			{
				if (candidate_ticks <= maximum_ticks && candidate_ticks + 7 >= maximum_ticks &&
					candidate_ticks + 1 >= maximum_ticks && candidate_ticks + 1 <= maximum_ticks)
				{
					ticks = candidate_ticks;
					limited = false;
				}
			}
			else if (candidate_ticks <= maximum_ticks)
			{
				ticks = candidate_ticks;
				limited = false;
			}
			if (limited)
			{
				elapsed_seconds = (real)maximum_ticks * globals->rate;
				ticks = maximum_ticks;
			}
			else
			{
				leftover = ticks_elapsed - (real)candidate_ticks;
			}
		}
	}
	globals->leftover_ticks = leftover;
	if (elapsed)
	{
		*elapsed = elapsed_seconds;
	}
	if (ticks_due)
	{
		*ticks_due = ticks;
	}
}

// @retail 0x146840
long function_146840(void)
{
	s_game_time_globals *globals = g_510c54;

	if (globals->active && globals->unknown01)
	{
		return true;
	}
	return false;
}

PRIVATE void game_time_set_speed_internal(real speed);

// @retail 0x146860
void function_146860(real initial_speed, real speed, real duration)
{
	if (initial_speed < 0.2f)
	{
		initial_speed = 0.2f;
	}
	else if (initial_speed > 5.0f)
	{
		initial_speed = 5.0f;
	}

	if (speed < 0.2f)
	{
		speed = 0.2f;
	}
	else if (speed > 5.0f)
	{
		speed = 5.0f;
	}

	if (duration > 0.0f)
	{
		s_game_time_globals *globals = g_510c54;

		globals->speed_final = speed;
		globals->speed_timer = 0.0f;
		globals->speed_duration = duration;
		globals->speed_initial = initial_speed;
		game_time_apply_speed(initial_speed);
	}
	else
	{
		game_time_apply_speed(speed);
	}
}

// @retail 0x146980
PRIVATE void game_time_set_speed_internal(real speed)
{
	game_time_apply_speed(speed);
}
