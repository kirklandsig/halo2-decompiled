// @flags /O2 /arch:SSE /Gr
#include "shader_cache.h"
#include "render_state_cache.h"
#include "projection_storage.h"
/* UNKNOWN_23D970.CPP: a view state and its default direction, player and
   object searches, and the vertex shader constant table / full screen quad
   push buffer writers (batch 55-1) */

#include "unknown_11c920.h"
#include "vector_angles.h"
#include "vector_products.h"
#include "frame_storage.h"
#include <xtl.h>
#include <math.h>
#include <string.h>
#include "globals.h"
#include "data_array.h"
#include "object_iterator.h"
#include "effects.h"
#include "slot_handler.h"

__declspec(noinline) long function_1366d0(short width, short height, short depth, short format, short alignment, long mipmap_count);

PRIVATE const dword g_4507c8[24] =
{
	31, 19, 27, 32, -1, -1, 17, -1, 16, 29, 30, 18,
	-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 23, 23
};

typedef void *(__stdcall *texture_allocate_proc)(long size, long alignment);

// @retail 0x23e340
D3DTexture *function_23e340(long width, long height, short format,
	texture_allocate_proc allocate, long *size, void **data, D3DTexture *header)
{
	long bytes = function_1366d0((short)width, (short)height, 1, format, 0x40, 0);
	long aligned = (-bytes & 0x7f) + bytes;
	D3DTexture *result = header;
	void *buffer = allocate(aligned, 0x80);
	if (header && buffer)
	{
		dword texture_format = g_4507c8[format];
		header->Lock = 0;
		header->Size = (((((dword)width * 4) >> 6) - 1) << 24) | ((height - 1) << 12) | (width - 1);
		header->Format = (texture_format << 8) | 0x10029;
		header->Data = (dword)buffer & 0x0fffffff;
		header->Common = 0x40001;
	}
	else
	{
		buffer = 0;
		result = 0;
	}
	*size = aligned;
	*data = buffer;
	return result;
}

/* ---- types ---- */

/* where a camera is and which way it faces */
struct s_view_point
{
	point3f position;
	real yaw;
	real pitch;
};

/* the yaw and pitch that face along a direction */
static __forceinline void view_face_direction(s_view_point *view, vector3f const *direction)
{
	view->yaw = (real)atan2(direction->j, direction->i);
	view->pitch = (real)atan2(direction->k, sqrt(direction->j * direction->j + direction->i * direction->i));
}

struct s_view_state : s_view_point
{
	real unknown14;
	real unknown18;
};

struct s_view_globals
{
	s_view_state state;
	dword unknown1c;
	s_view_state output;
	byte valid;
};

struct s_player
{
	short identifier;
	byte unknown02[0x2a];
	long value2c;
	byte unknown30[0x90];
	char team;
	byte unknownc1[0x21c - 0xc1];
};

struct s_object
{
	byte unknown00[0x14];
	long parent_index;
	byte unknown18[0x14];
	short value2c;
};

void __stdcall function_23d970(s_view_state *state);
bool function_015d00(dword **out, long count);

/* ---- globals ---- */

s_view_globals g_51ec40;
/* the camera the director flies (0x54 bytes) */
struct s_director_camera
{
	point3f position;
	byte unknown0c[0x20 - 0xc];
	vector3f forward;
	vector3f up;
	real value38;
	byte unknown3c[0x54 - 0x3c];
};

s_director_camera g_5022f8;
byte g_51ec11;
byte g_51ec13;
/* the free camera's start */
s_view_point g_51ec14;
short g_51ec3c;
byte g_470a20 = 2;
extern real g_54e854;
extern point3f *g_51ec28;
byte g_485af0;
long g_470a3c = NONE, g_470a40 = NONE, g_470a44 = NONE, g_470a48 = NONE, g_470a4c = NONE, g_470a50 = NONE, g_470a54 = NONE, g_470a58 = NONE;
byte g_470a38 = 1;

void __stdcall function_23d260(void *a, void *b, void *c);
void __stdcall function_23d790(void *a, void *b, void *c);
void __stdcall function_23d8e0(s_view_state *state);

/* the director's cameras by type (0 is the default, 1 flies freely): their
   updates, and the callbacks that hand their state over (.rdata 0x44ab7c
   and 0x44ab84) */
typedef void (__stdcall *camera_update_proc)(void *, void *, void *);
typedef void (__stdcall *camera_state_proc)(s_view_state *);

struct s_camera_state_procs
{
	camera_state_proc set_state;
	camera_state_proc report_state;
};

camera_update_proc const g_44ab7c[2] =
{
	function_23d260,
	function_23d790
};

s_camera_state_procs const g_44ab84[2] =
{
	{ 0, 0 },
	{ function_23d8e0, function_23d970 }
};

struct s_camera_start_23cea0
{
	point3f position;
	real yaw;
};

struct s_camera_scenario_23cea0
{
	byte unknown00[0x100];
	long count;
	s_camera_start_23cea0 *points;
};

// @retail 0x23cea0
void function_23cea0(s_view_state *state, long temporary)
{
	if (!g_51ec13)
	{
		s_camera_scenario_23cea0 *scenario = (s_camera_scenario_23cea0 *)g_4e0350;
		if (scenario->count && scenario->points)
		{
			s_camera_start_23cea0 const *start = scenario->points;
			g_51ec14.position = start->position;
			g_51ec14.yaw = start->yaw;
		}
		else
			memset(&g_51ec14, 0, sizeof(g_51ec14));
	}
	g_51ec13 = 1;
	vector3f forward;
	direction_from_angles(&forward, g_51ec14.yaw, g_51ec14.pitch);
	state->position.y = 0.f;
	state->position.x = 0.f;
	state->yaw = 0.f;
	state->pitch = 0.f;
	state->unknown14 = 0.f;
	state->unknown18 = g_54e854;
	state->position = g_51ec14.position;
	view_face_direction(state, &forward);
	if (!temporary)
		g_51ec28 = (point3f *)state;
	if (g_51ec3c)
		g_44ab84[g_51ec3c].report_state(state);
	g_51ec11 = g_470a20;
	memset(&g_5022f8, 0, sizeof(g_5022f8));
	g_5022f8.forward = *g_4687a8;
	g_5022f8.up = *g_4687b0;
}

/* the object the camera keeps its point relative to (unknown_23d030.cpp) */
extern long g_470a28;
void function_23d030(long object_index);

extern byte g_51ec10;
struct s_observer_command;
void __stdcall function_16c840(long user_index, long unused, s_observer_command *command);

// @retail 0x23d090
void __stdcall function_23d090(void *state, void *input, s_observer_command *command)
{
	if (g_51ec10)
	{
		if (!((byte *)input)[4])
		{
			function_16c840(0, (long)input, command);
			s_director_camera const *start = 0;
			if (g_4686c4 != NONE)
				start = (s_director_camera const *)&g_4e9bd4[0].state;
			g_5022f8 = *start;
			goto finished;
		}
		s_view_state *kept = (s_view_state *)g_51ec28;
		kept->position = g_5022f8.position;
		view_face_direction(kept, &g_5022f8.forward);
		function_23d030(g_470a28);
		if (g_51ec3c)
			g_44ab84[g_51ec3c].report_state(kept);
	}
	g_44ab7c[g_51ec3c](state, input, command);
	if (g_51ec10)
	{
		dword flags = *(dword *)command | 9;
		*(real *)((byte *)command + 0x88) = 0.f;
		*(dword *)command = flags;
	}
	g_5022f8.position = *(point3f *)state;
	g_5022f8.forward = *(vector3f *)((byte *)command + 0x2c);
	g_5022f8.up = *(vector3f *)((byte *)command + 0x38);
	g_5022f8.value38 = *(real *)((byte *)command + 0x28);
finished:
	g_51ec14.position = g_5022f8.position;
	view_face_direction(&g_51ec14, &g_5022f8.forward);
}

#define PLAYER(array, index) ((s_player *)((array)->data + sizeof(s_player) * (index)))

/* ---- functions ---- */

/* takes the camera's state: remembers it, and places the camera where it
   was with its forward direction */
// @retail 0x23d8e0
void __stdcall function_23d8e0(s_view_state *state)
{
	s_view_globals *globals = &g_51ec40;

	globals->output = *state;
	globals->valid = true;
	state->position = g_5022f8.position;
	view_face_direction(state, &g_5022f8.forward);
	function_23d030(g_470a28);
}

// @retail 0x23d970
void __stdcall function_23d970(s_view_state *state)
{
	g_51ec40.state = *state;
	if (g_51ec40.valid)
	{
		*state = g_51ec40.output;
		return;
	}

	state->position.x = 0.f;
	state->position.y = 1.f;
	state->position.z = 0.f;
	view_face_direction(state, &g_5022f8.forward);
}

PRIVATE __forceinline bool observer_next_index_23dba0(s_record_pool *players, long *index)
{
	++*index;
	if (*index >= 0 && *index < players->high_water_index)
	{
		long limit = players->high_water_index;
		dword *bits = players->bitmap;
		do
		{
			if (bits[*index >> 5] & (1 << (*index & 0x1f)))
				return true;
			++*index;
		} while (*index < limit);
	}
	return false;
}

PRIVATE __forceinline s_player *observer_next_player_23dba0(s_record_pool *players, long *index, long *datum)
{
	if (!observer_next_index_23dba0(players, index) || *index == NONE)
		return NULL;
	s_player *player = (s_player *)(g_4e8c24->data + players->size * *index);
	*datum = (player->identifier << 16) | *index;
	return player;
}

// @retail 0x23dba0
bool function_23dba0(long player_index)
{
	s_record_pool *players = g_4e8c24;
	long team = PLAYER(players, player_index & 0xffff)->team;
	long index = NONE;
	bool result = false;

	long datum;
	s_player *player;
	while ((player = observer_next_player_23dba0(players, &index, &datum)) != NULL)
	{
		if (datum != player_index && player->team == team)
		{
			result = true;
			break;
		}
	}
	return result;
}

// @retail 0x23dc40
long function_23dc40(long player_index, long last_index, bool same_team)
{
	s_record_pool *players = g_4e8c24;
	long team;

	if (same_team)
		team = PLAYER(players, player_index & 0xffff)->team;
	else
		team = NONE;
	long result = NONE;
	long index = NONE;

	for (;;)
	{
		if (!observer_next_index_23dba0(players, &index))
			break;
		if (index == NONE)
			break;
		s_player *player = (s_player *)(players->data + players->size * index);
		long datum = (player->identifier << 16) | index;
		if (datum != player_index && player->value2c != NONE && (!same_team || player->team == team))
		{
			if (result == NONE)
				result = datum;
			else if ((datum & 0xffff) > (last_index & 0xffff))
			{
				result = datum;
				break;
			}
		}
	}

	if (result == NONE)
		result = last_index;
	return result;
}
// @retail 0x23dd30
long function_23dd30(void)
{
	struct
	{
		s_object *object;
		s_type_f1af8e iterator;
	} state;
	long result = NONE;

	state.iterator.signature = 0x86868686;
	state.iterator.type_mask = 0x40;
	state.iterator.flags = 0;
	state.iterator.index = 0;
	state.iterator.object_index = NONE;
	while ((state.object = function_baeb0(&state.iterator)) != 0)
	{
		if (state.object->parent_index == NONE && state.object->value2c != NONE)
			result = state.iterator.object_index;
	}
	return result;
}

/* the state of the observer camera that follows another player */
struct s_observer_state
{
	point3f position;
	byte unknown0c[0x18 - 0xc];
	real yaw;
	real pitch;
	real distance;
	real field_of_view;
	real timer;
	long player_index;
	long target_player_index;
	long target_unit_index;
	real delay;
	byte reset;
	char local_index;
};

void function_23dda0(s_observer_state *observer);

PRIVATE inline real camera_random_23da00(real minimum, real maximum)
{
	real random = function_x82e52f(&g_4e7408->seed, 0, 0);
	return minimum + (maximum - minimum) * random;
}

// @retail 0x23da00
void function_23da00(s_observer_state *observer, long local_index, long target)
{
	point3f const *position = 0;
	if (local_index != NONE && g_4686c4 != NONE)
		position = &g_4e9bd4[local_index].state.position;
	observer->position = *position;
	observer->field_of_view = g_54e854;
	observer->distance = camera_random_23da00(2.f, 6.f);
	observer->yaw = camera_random_23da00(0.f, 6.2831855f);
	observer->pitch = (real)(-(double)camera_random_23da00(0.47123894f, 1.0995574f));
	observer->timer = 3.f;
	real delay = 3.f;
	if (target != NONE)
		delay = 3.402823466e+38f;
	else if (g_4e6948->state == 2)
		delay = 15.f;
	observer->delay = delay;
	long player_index = NONE;
	if (local_index != NONE)
		player_index = g_4e8c20->entries[local_index];
	observer->player_index = player_index;
	observer->target_player_index = player_index;
	observer->target_unit_index = NONE;
	observer->reset = 0;
	observer->local_index = (char)local_index;
	if (player_index != NONE)
	{
		s_player *player = PLAYER(g_4e8c24, player_index & 0xffff);
		if (player->value2c != NONE)
			observer->target_unit_index = player->value2c;
		else if (*(long *)player->unknown30 != NONE)
			observer->target_unit_index = *(long *)player->unknown30;
		else
			function_23dda0(observer);
	}
}

struct s_game_options_flags_view
{
	byte unknown00[0x184];
	byte flag0 : 1;
};

PRIVATE inline bool observer_team_mode_23dda0(s_game_options_view *options)
{
	bool result = false;
	if (g_55e4d0[g_4e9ae8->engine_index])
		result = TEST_FIELD_BIT(((s_game_options_flags_view *)options)->flag0);
	return result;
}

// @retail 0x23dda0
void function_23dda0(s_observer_state *observer)
{
	s_game_options_view *options = g_4e6948;
	long unit_index = NONE;
	bool same_team;

	if (options->state == 2)
	{
		same_team = observer_team_mode_23dda0(options);
	}
	else
	{
		same_team = function_23dba0(observer->player_index);
	}

	observer->target_player_index = function_23dc40(observer->player_index, observer->target_player_index, same_team);
	if (observer->target_player_index != NONE)
		unit_index = PLAYER(g_4e8c24, observer->target_player_index & 0xffff)->value2c;

	real delay = 3.f;
	if (unit_index != observer->target_unit_index && unit_index != NONE)
	{
		observer->timer = delay;
		observer->target_unit_index = unit_index;
		observer->reset = false;
	}
	if (options->state == 2)
		delay = 15.f;
	observer->delay = delay;
}

s_object *function_badc0(long object_index, dword type_mask);
__declspec(noinline) s_player_state *function_16f3a0(long index);
real function_30bf0(vector3f *vector);
vector3f *function_11d090(vector3f const *vector, vector3f *out);
void function_172520(s_observer_command *command);
void function_1f087b(vector3f const *a, vector3f const *b, vector3f *result); /* inline in src/unknown_1f03e0.cpp */

struct s_follow_output_23de50
{
	dword flags;
	point3f position;
	vector3f offset;
	byte unknown1c[8];
	real distance;
	real field_of_view;
	vector3f forward;
	vector3f up;
	vector3f velocity;
	byte unknown50[0x88 - 0x50];
	real timer;
	byte modes[8];
	real value94;
	byte unknown98[8];
	real valuea0;
};

PRIVATE __forceinline long camera_round_23de50(real value);

PRIVATE inline long camera_round_23de50(real value)
{
	long result;
	__asm fld value
	__asm fistp result
	return result;
}

PRIVATE inline s_player_state *local_player_state(long local_index)
{
	s_player_state *result = NULL;

	if (local_index != NONE && g_4686c4 != NONE)
	{
		s_player_4e9bd4 *player = &g_4e9bd4[local_index];
		result = &player->state;
	}
	return result;
}

// score 45 (was 45): earlier 45 (was 45); the second product through the existing staged helper of src/unknown_1f03e0.cpp
// (function_1f087b, every component computed before the stores, i first) gives retail's previous_up
// loads (j, i, then k into xmm0 after the distance store) and folds forward's loads in the second
// product. Left: the first product's right.i/right.j colours (ours xmm1/xmm2, retail xmm2/xmm1), the
// second product's schedule (retail computes k, j, i) and the else branch's forward stores (through
// edi here, ecx in retail).
// MiniMax H (11-12): no new form, no lower score (45): what is left is the register colour of the first
// product's operands (ours xmm1/xmm2, retail xmm2/xmm1), the second product's schedule and the else arm's
// forward stores, all of them inside the shared helpers (include/vector_products.h and
// src/unknown_1f03e0.cpp), whose bodies are not mine to change.
// MiniMax R (11-11): no new form, no lower score (45); the reduced image the fast check builds compiles
// this function differently from the full program (255 with 1224 bytes against the full build's 45 with
// 1262 bytes), so the fast number no longer agrees with the full build and the plain check is the one to
// trust when ranking variants here. A permuter run (198 tries in 2407 s, 10 sources in its reduced image)
// confirms it: it scored the original 227 on the reduced image and 44 in the full image, and none of its
// 198 rewrites beat 44 in the full image.
// MiniMax E (11-10): no new form, no lower score (45); the first cross product loads its two operands into the other pair of registers than retail (here xmm1/xmm2, there xmm2/xmm1), which moves the result of every later product of the second cross, and in the else arm retail keeps the three forward components on one pointer where this build stores the last two from the command pointer.
// MiniMax C (11-09): no new form, no lower score (45); the first cross product still takes its two temporaries in the other pair of registers (ours xmm1/xmm2, retail xmm2/xmm1) and retail keeps the k term in xmm4 with a movaps where this build reloads it from memory.
// MiniMax C (11-06): no new form, no lower score.
// MiniMax R (11-04): no new form, no lower score.
// MiniMax C (11-09): no new form, no lower score (45); the first cross product still takes its two temporaries in the other pair of registers (ours xmm1/xmm2, retail xmm2/xmm1) and retail keeps the k term in xmm4 with a movaps where this build reloads it from memory.
// MiniMax C (11-06): no new form, no lower score.
// MiniMax R (11-04): no new form, no lower score.
// Before round 127: camera-basis register allocation differed. Retail loads previous_up.k into
// xmm0 after storing the distance and holds right.i/j/k in xmm2/xmm1/xmm0 (ours loads it before
// the store, into xmm1, and right lands in xmm2/xmm0/xmm1); retail computes the second cross
// product staged (all products, then the stores through eax), copying right's components
// (movaps, then a memory multiply). The else branch stores forward.j/k through ecx in retail and
// through edi here. Kept: cross3f for the second product 57 (was written out by hand).
// Tried: cross3f_staged for the second product 217 (1270 bytes; aligned 37 from 44, retail's
// reads and stores, u.k/right.i colours swapped); both products staged 221; previous_up read
// after the forward copy 268, before the distance 241; direction_from_angles in the else branch
// 224 (angles read once), with cross3f_staged 220; a forward pointer local in the else branch 55
// (the else branch is then retail's), 225 aligned 43 in an earlier build, with the staged
// product 217 [35: only previous_up.k's register is left], in both branches with the staged
// product 221, on that right or direction declared first 217/217, both products staged 221, the
// first product reading direction 223; staged first product 222; direction declared before
// previous_up 57; the first product taken from the direction local 217 (1261 bytes); the
// distance in a named local stored after the forward copy or after the first product 227/233,
// the same on the staged/pointer form 221/232; previous_up copied after the direction
// difference 99, on the staged/pointer form 241.
// Round 22 (one-file harness with the callee files, exact: 58 for the build's 57): the first
// product's operand order in each component, all 8 orders, 58 each and 217 each with the staged
// second product (identical code: the products are canonicalised); first product from the
// direction local with the staged second product 223, with both products from direction (cross3f
// or staged second) 229/229; up staged into a local, then copied 253 (1290 bytes).
// Lane 17 r1: right declared first 57; const previous_up 57; a forward pointer in both branches with
// cross3f 325 (1268 bytes); previous_up copied after the direction difference 98; staged second product
// with the else-branch forward pointer 217 (1270 bytes): retail's staged order (k, j, i, then the stores)
// but right's colours follow previous_up.k, which ours loads into a free register before the distance
// store where retail loads it into xmm0 after that store.
// Lane 13 round 18 (base: staged second product + forward pointer in the else branch, 217 at
// 1270 bytes, 35 aligned): both products staged 221; previous_up copied after the direction 241;
// first product from the direction local with a plain second product 217 (1261 bytes, 47
// aligned); the distance stored after the products 224 (it then holds xmm0 across them). A
// compile-only build of the file reproduces the first product's colours (u.k in xmm2 even with
// the distance on x87); there u.k takes retail's xmm0 only when no distance store sits between
// the call and the products (dropped or moved after them: 19-21 differing SSE lines against 33);
// none of 48 helper/operand/copy-placement combinations does better than the base.
// Round 322: Complete scalar up snapshot i/j/k permutations all 107; memcpy snapshot 57; memmove 327 at retail length. Original aggregate copy, products and body restored; up K/distance scheduling remains.
// Round 127 (lane 4): cross3f_staged for the second product 217 again (1270 bytes; aligned, only
// the first product's colours (right.i/k swapped), the second product's operand order (ours loads
// forward's component and multiplies right's register, retail copies right's register and
// multiplies forward from memory) and the else branch's stores remain); on it: a force-inline
// helper reading the angles through the observer and writing through the output pointer (as the
// matched 0x23d790 builds its forward vector) 221, alone 222; a forward pointer local for the copy
// and both products 221; the distance in a named local 217 (same code). Diagnostic only: one no-op
// product on the distance before the staged products 55 at 1262 bytes (the staged code shrinks by
// 14 bytes), two/three 203/223: the operand orders follow VC's tuple numbering, as in 0x293130.
// Round 46 (lane 9): a forward pointer in the camera branch only (copy and both products through it) 221
// (1273 bytes), with the staged second product 221 (1272); the second product reading the direction local 224
// (1268), staged 224; the player state named before the previous_up copy 57 (identical). On the base the first
// product is retail's sequence with up.k in xmm1 (loaded before the distance store) where retail loads it into
// xmm0 after the store, so right's j/k colours swap and the second product is not staged.
// Round 111 (lane 6, fast): command declared before observer 57; the staged second product reading forward through
// a second view of the command (`((s_follow_output_23de50 *)output)->forward`) 55 (1262 B: the second product then has
// retail's operand order and stores), with the view for the first product only 55; that plus a forward pointer in
// the else branch 53 (else branch retail's; only previous_up.k in xmm2 loaded before the distance store, retail xmm0
// after it, swapping right.i/right.k, remains); on 53: previous_up copied after the direction difference 96, after
// the forward copy 128, between the distance and the copy 100, right declared first 55, const previous_up 53, staged
// first product 54 (1264 B), first product from direction 220, the up output through the view 53, five declaration
// orders of previous_up/direction/right 53 each.
// Round 33 (lane 10): retail's second product is exactly cross3f_staged's order (k, j, i, then the stores),
// 217 at 1270 bytes again (up.k then in xmm2); the field-of-view copy moved to the start of the camera
// branch 248 (1261 bytes), with the staged product 114 (1262); the else-branch forward pointer 55 again,
// with the staged product 217; the distance in a named local stored at once 57 (identical). A compile-only
// /FAs build reproduces our camera colouring but returns the distance on x87 (xmm0 stays free there).
// Round 114 (lane 6, fast): right or direction declared at function scope 57/57; the second product's
// output through the output view (plain cross3f) 57; the forward copy as memcpy 57; the else branch's
// cosine declared at function scope 57 (all identical code).
// Round 133 (fast): the direction through the existing scaled_difference3f with a 1.0f scale 223 (1266
// bytes); the forward copy field by field 232 (1274 bytes), as memcpy 57 (identical); memcpy with
// cross3f_staged for the second product 217 (1270 bytes), for both products 221 (1272). The 3 extra bytes are
// the second product's three `movss x, [forward]; mulss x, right` pairs, where retail copies right's register
// and multiplies forward from memory (one byte shorter each). A one-file harness with the callee files gives
// 362 at 1246 bytes here (not exact).
// Round 137 (lane 4): else branch through a named forward pointer 55 (else branch retail's); the second product as
// cross3f_staged through a `vector3f const *forward` local 221 (1272 bytes), with the else pointer 221; on the else
// pointer: a named up pointer for the second product and its normalize 222 (1273), the first product staged 222.
// Round 59 (lane 12, fast): the first product reading the direction local with the forward copy
// after it 217 (1261 bytes, every product register moves), with cross3f_staged for the second
// product 223 (1266); either with a forward pointer in the else branch 217/223; the else branch
// without the cosine local (cos(pitch) at both uses) 238 (1284 bytes).
// Round 28 (m3 lane 2, fast): the right local renamed to sort first 57 (names do not move the
// colours); previous_up declared at function scope 57, with cross3f_staged for the second product
// 217 (1270 bytes: our colours are then retail's with xmm0 and xmm2 exchanged, right.i in xmm0 and
// previous_up.k/right.k in xmm2); the first product written into the up output, then cross3f_staged
// in place 252 (1291 bytes, the first product's stores stay); the second product into an up local
// then copied 253 (as listed); right, both products and the up normalize in a force-inline helper
// (staged second product) 221 (1272 bytes).
// Round 42 (lane 11, fast): the side vector built in command->up and crossed in place with
// cross3f_staged (cross3f/staged first product) 252/243 (1291/1289 bytes: the first product's stores
// stay and the second reloads them); the staged second product with each product's operands swapped
// (b * a) 217 (1270, canonicalised like cross3f_staged); the first product from the direction local
// 217 (1261, again); a forward pointer for the copy and the first product with the staged second
// product reading command->forward 217 (1270), the pointer taken after the copy 217 (propagated).
// Retail's second product treats forward's loads as values newer than right's (as the listed second
// view of the command gives), so something between the products separates them; no plain form did.
// Round 65 (lane 12, fast): the second product in place on the output (first product into command->up,
// then cross3f_staged from it into it, no right local) 252 (1291 bytes); a cross returning its output
// pointer passed straight to the normalize 57 (same code); the first product as a cross returning the
// vector by value 303 (1332 bytes); the second product staged in place on right, then copied to the
// output 260 (1296 bytes); the distance stored through a pointer to its field 57 (same code).
// Round 58 (lane 16, fast): both products cross3f_staged through command->up (first into up, second
// in place) 243 (1289 bytes: up stored and reloaded); `cross3f(&forward, &previous_up, &right)` then
// `cross3f(&right, &forward, &up)` (the same up) 57: previous_up's loads become retail's (j xmm3, i
// xmm4, k xmm0 after the distance store), but the first product's subtractions are then negated;
// that with cross3f_staged for the second product 59 (1262 bytes); the cross3f body behind a (b, a)
// parameter order (diagnostic) 57 (identical: only the formula's load order moves previous_up.k);
// right negated after the forward-first product (diagnostic) 256 (the negation is not folded); on the
// forward-first form: the first product as cross3f_staged 57, previous_up copied after the direction
// difference 249 (1272 bytes).
// Round 15 (lane 17, fast): a cross helper returning its result pointer, the second product passed
// straight to the normalize 57 (same code), both products through it nested with staged components
// 221 (1272 bytes), plain components nested 57; a player-state pointer local for the previous_up copy
// 57; previous_up declared at function scope 57. Diagnostics: the first product's components in j, i,
// k order (up.k named first) with the staged second product, written out 218 (forward read through
// edi), through a pointer helper 219 (up.k then in xmm2, loaded before the distance store).
// Round 17 (lane 17, fast): both products staged with the first in place into the previous_up copy 222
// (1270 bytes); the else branch through a force-inline helper reading the angles through the observer and
// writing through its forward pointer (0x23d790's form) 222 (1273 bytes: the else branch is retail's, but
// the first product recolours, up.k xmm2, and the second loses its memory operands), with cross3f_staged
// for the second product 221 (1272); the camera basis as a force-inline helper with pointer parameters 296
// (1267, frame differs); `right` renamed `left` 57 and previous_up/direction renamed up/a_direction 57
// (identical code: local names do not move these registers).
// Round 127 (lane 5, fast): diagnostic, round 111's second-view staged product with the else-branch
// forward pointer re-measured 53 (1262 bytes; up.k and right.i swap xmm0/xmm2), and on it the first
// product written out in each statement order ijk/ikj/jik/jki/kij/kji 54/54/216/217/56/217; `advance`
// declared at its block 340 (1261 bytes; retail clears it as a stack byte at entry); the gamepad delay
// as a ternary 57 (same code); the delay update through a named remaining local 111 (1261 bytes).
// Then (plain unless noted), existing out-of-file cross helpers for the second product: function_1f087b
// 45 (kept), scripted_cross_product 57, cross_11e130 57, function_25a131 229 (1277), vector_basis_cross
// (staged k first) 217 (1270); for both products scripted_cross_product 57, function_1f087b 49 (1264);
// with function_1f087b second, the first through scripted_cross_product 45, cross_11e130 45,
// function_25a131 215, vector_basis_cross second with function_1f087b/scripted first 221/217. Same-file
// staged second products by statement order (diagnostic, fast = plain): ijk/jik/jki 45, ikj/kij/kji 217
// (computing k before j recolours the first product); on 45 the first product written out in the five
// other plain orders 56-63 (1261-1262), staged in any order 49 (1264); on 45 right declared first,
// direction declared first, const previous_up 45 each; a forward pointer in the else branch 43 (the
// else branch is then retail's; one-use pointer, kept only on a match).
// Round 129 (lane 5, fast; `--fast` keeps the cross-file function_1f087b out of line (1224 B), so these use a
// same-file copy, which gives the base's 45): the existing direction_from_angles in the else branch 156 (1264 B).
// Second product as a staged helper, each row one expression (E) or accumulated (`x = p; x -= q;`, A), all six row
// orders x eight styles: ijk EEE/AEE, jik EEE/EAE, jki EEE/EEA 45; k-first or k-before-j orders with the k row
// accumulated 55 (1262 B: retail's own k, j, i order no longer recolours to 217, but previous_up.k loads into
// xmm2 before the distance store and right.i/right.k swap xmm0/xmm2); the rest 217/222. First product as a
// helper with per-row styles: on the base, direct ijk EEE 45, staged EEE 49, any accumulated row 214-225; jik
// EEE 59 (1261 B), jik AAE/AAA 61, jki EEE/EEA/EAE 63 (1261 B); on the kji/k-accumulated second product,
// direct EEE 55, staged EEE 56, the rest 203-221.
// Round 127 (lane 6, fast): the second product into a local up, then copied before the normalize 253 (1290
// bytes), normalized in the local and then copied 254 (1292); previous_up through the out-of-line player state
// getter 367 (1244: retail inlines it here); diagnostic: the distance not stored 218 at retail's 1261 bytes (the
// three bytes go, but the second product keeps our operand order: the store does not set it).
// Round 151 (lane 4, fast with 0x1f0870 listed so the helper inlines; without it fast builds 1224 bytes): the
// one extra byte is the second product's second `movss xmm, [forward.k]` load (retail loads forward.k once and
// copies right's registers). Products (first, second): function_1f087b then cross3f 222 (1273 bytes), then
// cross3f_staged 221 (1272); forward-first cross3f (forward x previous_up) then function_1f087b(right, forward)
// 224 (1270); the first product from the direction local with function_1f087b second 43 (1261 bytes, first
// difference +0x200, but the first product then reads the direction's stack copy and interleaves with the
// forward copy where retail reads command->forward after it: a different shape, not kept); both products from
// the direction local with function_1f087b second 229. On the 43 form: right declared first 43, const
// previous_up 43 (same code each); the second product through scripted_cross_product 217, through cross_11e130
// 217 (1261 bytes each).
// Round 24 (lane 17, fast with 0x1f0870's file, which the reduced image needs to inline function_1f087b; it then
// agrees with the full build at 45): diagnostic dead temps at the top (period 8, in pairs) on this body 45/45/49/49/
// 219/219/49/49 for 0-7 (219 at 1261 bytes is a shifted allocation that also loses previous_up's load order), on
// cross3f_staged for the second product 217/217/221/221/223/223/221/221, on the else-branch forward pointer 43/47/
// 47/219/219/47/47/43 (the pointer counts one), real-typed dead temps 45/49/49: the temp count has four states here
// and none gives retail's right.i/right.j colours. function_1f087b reading forward through a second view of the
// output 216 (1265 bytes). No existing direction-from-angles helper takes this observer through a pointer.
// Round 50 (lane 14, fast with 0x1f0870/0x23d790): `right` in a local two-field aggregate or as element 0 of a
// two-element array 45/45, element 1 216 (1265 bytes), the same with the staged second product 217/217/217; both
// products through named component locals in all 36 row orders 228 (1272 bytes each: the order does not reach the
// code); both products staged re-measured 221 (1272); the second product into a local vector copied to the output
// field by field, or a local two-field struct, through cross3f, staged or function_1f087b, 232 each (1272); the first
// product into a local copied to `right` field by field, through any of the three, 49 (1264), with the staged second
// product 221 (1272). A force-inline difference-of-products helper taking its operands by const reference: second
// product rows i, j, k 58 (1264), staged rows in either order 211 (1261 bytes, retail's length, aligned 35, but up.k
// goes to xmm2 and the rows interleave with the stores); first product through it with function_1f087b 219 (1261,
// aligned 53), with the staged second product 228 (1272).
// Round 510: whole-function forward/up receivers and native trig setter, seven subsets
// 354/349/354/159/354/346/354; all with position receiver 372. Original complete body restored;
// product colors, forward.k reuse and angle receiver stores remain.
// Round 512: Common field-of-view/offset/velocity output tail 228/208/207;
// field-of-view+offset/field-of-view+velocity/offset+velocity 219/219/238; all
// common stores, separate/chained vector copies 246/246. Original complete body
// restored; right i/j colors, forward.k reuse and ordinary-angle bases remain.
// Round 348: complete normalized-forward/offset/velocity setter subsets
// 231/233/265/197/243/244/279; all with prior-up setter capture 313.
// Original aggregate copies and products restored; right i/j carriers and forward.k reload remain.
// M297: Completed direction workspace reused for the first product, direct/staged; prior-up
// workspace reused with the existing staged producers; direct forward normalization with
// direct/staged/k-first first products and prior-up reuse [49, 45, 63, 56, 360, 360, 360, 364]. Original workspaces restored.
// Round 482: Native typed prior-up capture with unchanged/k-first/i-first first product,
// k-first second/both products, direction first input, forward setter and angle receiver
// gives 45/49/49/217/221/43/231/43. Typed layout and complete body restored; two-point
// forms rejected. Right i/j carriers, forward.k reuse and ordinary-angle stores remain.
// J239: prior-up setter 252; published-forward snapshot 226; both captures 258; forward setter 231; paired setters 245; paired aggregate capture with k-first product 258; paired setters with k-first product 245; paired setters with i-first product 245.
// Original input snapshots, products and body restored.
// M320: First product native/const/library/overlap-safe result copies 289/289/289/391;
// each with the existing staged second producer 301/301/301/400. NOT kept: native copies require a match.
// Original frame, product inputs and complete body restored; colors and forward.k reuse remain.
// Round 43 (m3 lane 2, fast with 0x1f0870): the second product from the direction local 224 (1268 B);
// previous_up copied after the normalize 94; right from the direction before the forward copy 45 (1261 B,
// both products then read stack copies), with the else-branch forward pointer 43; forward copy first, right
// from direction, else pointer 41 (1261 B; products read the stack copy where retail reads command->forward).
// None kept (gains under 3, different shape).
// Round 205 (m3 lane 3, fast with 0x1f0870): previous_up copied straight into `right` and crossed in place with
// cross3f_staged 56 (1262 B); in place with function_1f087b 63 at retail's 1261 bytes: the second product then has
// retail's form (copies of right's registers, forward multiplied from memory) but the first product starts with
// the j row and previous_up.k loads before the distance store; that copy made after the forward copy 130 (frame
// moves); the in-place first product with cross3f for the second 217; the in-place form with the else-branch
// forward pointer 216 (the camera colours move again).
// Round 64 (lane 10, plain): a forward pointer in the else arm 43 (retail's ecx-based j and k stores; two points, not kept without a match). On that form the second product k first, as retail schedules it:
// cross3f_staged 217 (1270, masked aligned 9), the global force-inline k-first helpers of src/unknown_2900b0.cpp and src/impacts.cpp 217 (1270, masked 9), the same with 0x1f087b's or the k-first helper for the first
// product 221 (1272, masked 13); written out k, j, i with retail's operand sides 225 (1270, masked 17), through a forward pointer 221 (1272, masked 15). All move up.k's load ahead of the distance store and rotate the first product's colours.
// Round 68 (m3 lane 10, fast with 0x1f0870 and each helper's own file listed): untried out-of-file cross helpers.
// Second product through 0x206090's k-first helper (copies the second operand, stores k, j, i as it goes) 218 (1270
// bytes: previous_up.k loads before the distance store again), through 0x441b0's staged k-first helper 217 (1270),
// through 0x2922b0's staged i-first helper 45 (same code as function_1f087b). First product (with function_1f087b
// second) through 0x1f2a80's, 0x1703f0's or 0xf4800's plain inline cross 45/45/45 (same code), through 0x441b0's
// staged helper 49 (1264). Original calls restored.
// Round 82 (m3 lane 16, fast with 0x1f0870): the distance named before its store 45 (same code); one function-scope
// forward pointer for both arms 322 (1266 bytes, prologue changes); named yaw/pitch locals in the else arm 157 (1264);
// right declared at function scope 45 (same code); the cosine computed before the distance store 49.
// DL258: Actual output-basis pair, saved-point overlay and input-step fields,
// all seven nonempty families, 45 each; direct native saved-point member alone 45.
// NOT kept: no gain. Right I/J colors, repeated forward K and ordinary-angle store
// bases remain. Original record layouts, snapshots, products and complete body restored.
// B417: Prior-up/normalized-direction/right last-consumer regions, seven subsets then complete
// geometric workspace names: 45/45/45/45/45/45/45/45 at 1262/1261. Original body restored;
// right i/j carriers, second-product forward.k reuse and ordinary-angle store bases remain.
// B419: Native geometric-basis ownership of prior-up/normalized-forward/perpendicular-left,
// seven role subsets then complete forward-setter graph: 70/77/45/70/70/77/70/249. NOT kept: grouped
// workspace does not match. Original scalar/vector owners, helpers and complete body restored.
// B423: Native reset-completion decision at the geometric branch, ready/waiting
// bool/byte/short/long, 45 each at 1262/1261. NOT kept: no exact match;
// original direct comparison, staged helper and complete body restored.
// B426: Existing reference direct/staged and pointer direct/staged cross producers,
// each at the first/second product: 45/57/49/45/45/57/49/217. Original shared producers and
// complete body restored; right i/j colors, forward.k reuse and angle stores remain.
// B428: Complementary input-result lifetime, bool/byte/short/long with conditional/total
// predicate producers: 74/75/74/75/95/96/89/103. NOT kept: no exact match; stack initialization
// and lengths regress. Original complete body restored; right i/j colors, forward.k reuse
// and ordinary-angle store bases remain.
// B430: Counted component-array prior-up/forward/default-vector transfers, masks
// 1/2/3/4/5/6/7: 106/233/272/259/275/254/286; all with chained equal defaults 300.
// NOT kept: no byte match; original aggregate transfers, products and body restored.
// M391: Normalized-distance/delay-subtraction/transition-clamp double receivers, seven subsets, then complete real receivers: 227/114/240/135/245/150/256/103.
// NOT kept: No exact product-color, forward-K reuse or angle-store-base repair; nonmatching result lifetimes are discarded. Original complete body restored.
// B432: Caller-visible inline declarations for the existing staged cross, normalizer
// and perpendicular producers, seven subsets, then staged-cross forceinline: eight 45s.
// Original declarations and callback restored; right i/j, forward.k and angle bases remain.
// B434: Missing-object/missing-target/ordinary-orientation arms first, seven
// subsets 361/219/222/250/367/333/337; nullable acquisition with common fallback 358.
// NOT kept: all regress; original branches, products and full body restored.
// F393: Masked target ordinal long/dword/int/word, then actual reset-capability decision bool/byte/short/long:
// 45/45/45/185/55/55/55/45. NOT kept: no byte match; original complete body/helpers restored;
// right i/j carriers, forward.k reuse and ordinary-angle store bases remain.
// Round 54 (m3 lane 15; a one-link harness with 0x30bf0, 0x11d090, 0x16f3a0, 0xbadc0, 0x172520, 0x1f0870's files and an address-taken
// entry is exact, 45/43/53/217 as listed, 4.6 s a form): first product written out 219 (1261 bytes), with `(real)` on row i's second, first
// or both products 219/216/224, on the whole row 219, with parentheses on all rows 224, row i as a negated sum or difference 219/232;
// first product through a local helper by row order ikj 57, jik 59 (1261), jki 63 (1261), kij 56, kji 56; no command local, no observer local,
// neither, crossed with function_1f087b, staged and plain second products and the else pointer: 43 to 222, none below 45 without that
// pointer. Diagnostic: 0-7 identity locals before the first product by 0-7 before the second, with function_1f087b or staged: best 45,
// best at 1261 bytes 64.
// B432: Caller-visible inline declarations for the existing staged cross, normalizer
// and perpendicular producers, seven subsets, then staged-cross forceinline: eight 45s.
// Original declarations and callback restored; right i/j, forward.k and angle bases remain.
// B434: Missing-object/missing-target/ordinary-orientation arms first, seven
// subsets 361/219/222/250/367/333/337; nullable acquisition with common fallback 358.
// NOT kept: all regress; original branches, products and full body restored.
// M391: Normalized-distance/delay-subtraction/transition-clamp double receivers, seven subsets, then complete real receivers: 227/114/240/135/245/150/256/103.
// NOT kept: No exact product-color, forward-K reuse or angle-store-base repair; nonmatching result lifetimes are discarded. Original complete body restored.
// Round 151 (harness, exact at 45): grid of 200 forms, second product (function_1f087b, cross3f_staged, staged through a view of the output, k accumulated, k accumulated through a view) by
// first product (cross3f, function_1f087b, written jik, kji, ikj) by the else-arm forward pointer by 0-3 dead temps ahead of the first product: best 43 at 1262 bytes (the else pointer alone), none lower.
// Random grid of 143 natural forms (those products, the else pointer, a named up or forward pointer, declaration orders, a named distance, advance and command placement): none below 45.
// Y610: Paired angle/forward/up field lvalue identities,
// subsets 1/2/4/3/5/6/7, then all with command-record identity:
// 230/354/349/354/348/354/377/377 (fast control 45).
// NOT kept: no exact identity-form match; original complete body restored.
// Round 57 (m3 lane 2, `--fast 0x23de50 0x1f0870`, 45 as the full check): a camera-arm forward pointer for the copy and
// both products 223 (1272 bytes), with the else-arm forward pointer too 223; an up pointer for the second product and its
// normalize 45 (same code), with the else-arm forward pointer 47 (1264 bytes); the else-arm forward pointer with direction
// declared before previous_up 43 (as the pointer alone).
// P386: Default offset / velocity / both via memcpy or std::copy; both memmove; complete std::copy forward:
// 45/45/45/197/192/238/249/259. NOT kept: ties or regressions; no exact native transfer result.
// Right i/j carriers, forward.k reuse and angle store bases remain; original body/includes restored.
// P398: Existing first-cross/difference complete scalar source ownership,
// prior-up/forward/difference subsets then immutable complete inputs:
// 49/226/223/226/222/220/70/70.
// NOT kept: all regress; no exact input-copy match. Original shared providers and body restored;
// right i/j carriers, forward.k reuse and ordinary-angle store bases remain.
// Round 100 (m3 lane 12, `--fast 0x23de50 0x1f0870`, 45 as the full check): forward copied first and normalized in place for the distance 331; the
// direction difference written out k, j, i 56 (1264 bytes); the velocity default copied before the offset in the camera arm 47; direction declared
// first with previous_up assigned after its declaration 45 (same code); the second product reading the direction local 224 (1268 bytes). All restored.
// Round 84 (m3 lane 1, `--fast 0x23de50 0x1f0870`, 45 as the full check; aligned count in brackets, base [20], else pointer 43 [18]):
// the second product's rows as the three by-value arguments of the existing vector3f_assign 223 (1265 bytes) [58], with the else
// pointer 80 (1264) [55] (the rows interleave as retail's do, each right register destroyed at its last use, but forward is read
// through edi and the first product recolours), the same with retail's operand sides 80; the first product through that setter
// with the else pointer 49 (1264) [23], both products 79 [55]; the setter rows read through a forward pointer local 221 (1272),
// with the else pointer 221 (the code of r137's const forward pointer form); a pointer-parameter cross built on that setter for the
// second product 217 (1270) [27], with the else pointer 217 [25], with retail's operand sides 217/217, for both products 221/221
// (1272) (cross3f_staged's code each time), for the first product only 49/47 (1264). Re-measured r205's in-place prior-up copy
// (one local for both products) 63 (1261) [28] and with the else pointer 216 (1261) [30]; new on it: the in-place first product
// staged with the else pointer 57 (1264) [28], through the setter cross 56 (1262) [28] (r205's staged 56), with the else pointer
// 57, with retail's operand sides and the else pointer 57. All restored.
// Round 87 (m3 lane 1, `--fast 0x23de50 0x1f0870`, 45 as the full check, aligned/masked 20/8): an inline identity function wrapped
// 1, 2 or 3 times round the target index before the products 45/45/45 (diagnostic, same code: the inline-expansion count does not
// move the product colours here); the target read through the existing object_get 45 (same code); previous_up copied after the
// distance store with cross3f_staged (retail's k, j, i schedule) for the second product 245 (1270 bytes, masked 25); both products
// through cross3f_staged 221 (1272, re-measure of round 84). No untried natural form of the
// two products is left; both differences sit in them (right.i/right.j colours, retail's k-first second product) and in the else
// arm's forward stores.
// Round 164 (m3 lane 6): no untried natural form found. What differs now: the first product's two temporaries swapped
// (right.i/right.j in xmm1/xmm2, retail xmm2/xmm1), the second product's rows scheduled j, k, i where retail does k, j, i with
// copies of right's registers (the extra byte), the else arm's forward.j/k stores through EDI (retail ECX), and address
// fields shifted by the length. Every form for these above is listed with its score. Body unchanged.
// Round 166 (m3 lane 6, `--fast 0x23de50 0x1f0870`; masked = register-masked aligned count, base 12): the else arm's facing
// through vector3f_assign 159 (round 510's trig setter again), through vector3f_assign on a named facing pointer that the
// up call also takes 159 (1270 bytes); the else-arm facing pointer with the first product read from the direction local 41
// at 1261 bytes (first difference +0x200), but masked 35, aligned 51: the first product then reads the stack copy ahead
// of the facing copy, so the lower count is positional only; on it a named up pointer for the second product and its
// normalize 215, the distance in a named local stored after the facing copy 215; a const facing pointer for both products
// (not the copy) 223 (1272 bytes), with the else-arm facing pointer 223; one up pointer ahead of the arms for the second
// product, its normalize and the else arm's up call 255 (1264 bytes).
// M3 lane 9 r109 (`--fast 0x23de50 0x1f0870`, 45 as the full check): no untried natural form of the products left (left: forward.k/forward.j
// in xmm1/xmm2 where retail has xmm2/xmm1, so right.i/right.j and the second product's schedule, and the else arm's forward
// stores through edi where retail forms the forward pointer in ecx first); diagnostic: the second product replaced by a copy of
// right 244 (1234 bytes; it reshapes the arm, so it does not isolate the colours). Kept: the target's position through the existing
// object_get and object_node_matrix (include/slot_handler.h) in place of the getter written out with a header type made up in the
// body 45 (same code; the file's other functions stay matched).
// M3 lane 11 r89 (`--fast 0x23de50 0x1f0870`, 45 as the full check): the first product through the existing contact_cross
// (src/unknown_1f03e0.cpp, cross3f's formula as an external inline) 45 (same code). No other untried natural form found: the
// product rows, staging, helper choice, pointers, copies, declaration orders and dead-temp periods are all listed above.
// M3 lane 13 r81 (fast with 0x1f0870, 45 as the full check; aligned exact/fully masked 88/8): of the 45, about 24 lines
// are calls and global loads after the products flagged only by the 1-byte shift; the masked diff is the first product's
// two temporaries (ours f.k -> xmm1 = right.i and f.j -> xmm2, retail xmm2/xmm1; right.k xmm0 in both), the second
// product's resulting reload of forward.k (`movss xmm4, [ecx+8]`, 5 bytes, where retail copies right.i with a 3-byte
// `movaps xmm4, xmm2`), and the else arm's j/k stores through edi. Retail's second product is cross3f_staged's k, j, i
// order; re-measured cross3f_staged there 217 (1270 bytes: previous_up.k then loads into xmm2 and every colour rotates).
// Retail reads input[2] three times and recomputes the reset bound three times, as this source does, so no form outside
// the products and the else arm keeps the rest of the body; every product and else-arm form found is listed above. Camera
// arm statement orders: the field of view copied before the products 216 (1265 bytes), after the offset/velocity copies 67;
// the timer cleared before the flags 47; velocity copied before offset 47; after the arms, modes[0] before value94 47, and in
// the timer-3 block valuea0 before the distance 47. Same code: velocity copied from command->offset 45; up through the
// existing normalize3d 44 (same instructions; it calls a local copy instead of 0x30bf0, so not kept).
// M3 lane 12 r115 (fast with 0x1f0230): the first product through function_1f087b too 49 (1264 bytes); the else arm's
// forward pointer re-measured 43; on it: the pointer also for the copy and both products 223 (1272), an up pointer
// for the second product, its normalize and the else arm's call 47 (1264), the forward copy through memcpy (listed) 43
// (same code); the else arm's distance copy after the 0x11d090 call 62, after the pitch cosine 49. 0xe3910 shows the same two-cross pattern: retail's second cross reads forward apart from the first.
// M3 lane 4 r190 (`--fast 0x23de50 0x1f0230`, 45 = the full check here): the one-use reset bound `maximum` written into
// its test 45 (same code); 0xe3910's two-cross pattern (Round 58's listed form, re-measured) 59,
// with the else arm's forward pointer 57; a grid of first product (previous_up x forward / forward x previous_up) x second
// (function_1f087b / cross3f_staged, operands to match) x the else pointer x `right` declared first: 45/43/43, 217 x4,
// 224 x4, 59/59/57/57 (best the listed else pointer, 43); the else pointer with the bound written in its test 43; the
// else pointer plus an up pointer for the 0x11d090 call 47 (1264 bytes; near r115's up pointer). New forms: the delay and
// timer clamps through the SDK's `max` 45 (same code); the controller index named once for its test and the slot 337
// (1263 bytes); `advance = delay > observer->delay + 1.f;` assigned directly 74 (1270 bytes); `observer->delay == 0.f` 46.
// Body unchanged.
// M3 lane 2 r77 (`--fast 0x23de50 0x1f0870`, control 45): no unlisted natural form found for what is left (the first
// product's colours, the second product's schedule and the else arm's stores through the forward pointer): product rows,
// staging, helper choices, pointers, copies, declaration orders and the existing angle helpers (by value, and the pointer
// form 0x23d790 builds its forward with) are all listed above. Body unchanged.
// Round 175 (m3 lane 6): no new trial. The else arm's forward stores through ECX are the listed forward-pointer form
// (43, one-use pointer); the existing direction_from_angles there is listed (156/224), as is 0x23d790's helper shape
// (221/222). The first product's colours sit in cross3f (shared include/vector_products.h) and function_1f087b
// (src/unknown_1f03e0.cpp, on this round's avoid list). Body unchanged.
// M3 lane 13 r89 (`--fast 0x23de50 0x1f0870`, control 45): the product colours and the second product's schedule sit in
// cross3f (shared include/vector_products.h) and function_1f087b (src/unknown_1f03e0.cpp, on lane 2's avoid list this
// round), so only the code around them was tried: the camera arm's flags set before the field of view 63, its timer
// cleared first 65; the else arm's k row first 56, its distance copied after the three rows (before 0x11d090) 64, the
// pitch cosine written at each use 169 (1275 bytes). Re-measured: the common field of view/offset/velocity stores once
// after the arms 246 (1211 bytes, Round 512's listed 246). Body unchanged.
// M3 lane 9 r120 (plain): the second product through cross3f 57 (1264 B); both products through function_1f087b 49
// (1264 B); the second through cross3f_staged 217 (1270 B); the first through function_1f087b with the second through
// cross3f_staged 221 (1272 B) or cross3f 222 (1273 B).
// P479: Standard prior-up/displacement/target/fallback/saved-position coordinate producers
// 322/250/329/324/333; paired angle multiply, complete time subtraction and reset multiply
// kernels 258/300/417. NOT kept: all regress; native right i/j, forward.k reuse and angle bases
// remain. Original copies, arithmetic, shared products and complete body restored.
// MiniMax H (11-14): no new form, no lower score (45): what still differs is the register colour of the first product's operands and the else arm's forward stores, both of them inside the shared helpers (include/vector_products.h and src/unknown_1f03e0.cpp), whose bodies this lane may not change.
// M3 lane 11 r100 (`--fast 0x23de50 0x1f0870`, 45 as the full check): the code ahead of the products is retail's; the
// first product's right.i/right.j land in xmm1/xmm2 where retail has xmm2/xmm1. The else arm's forward pointer (retail's
// `lea ecx` stores) re-measured 43; on it, `right` declared before `direction` 43, the cosine before the pointer 43, the
// pointer for the three stores only (the call through the field) 43, and `right` renamed to sort the other way 43 (same
// code: the name does not decide the colour tie). Body unchanged.
// m3 lane 8 r168 (`--fast 0x23de50 0x1f0870`): the first product from the `direction` local without the else pointer 43 (1261 B,
// first difference +0x200, positional only); direction_from_angles re-measured 156; the else arm through a forced-inline helper that
// reads yaw and pitch through the observer pointer at each use (one caller, diagnostic) 47 (1264 B): the else arm is then exactly
// retail's (`fstp [ecx + 4]`, `[ecx + 8]`, both angles re-read) and only the products differ; on it the product helper grid (first
// cross3f / function_1f087b / cross3f_staged by second function_1f087b / cross3f / cross3f_staged) 47/222/221 whatever the first
// helper; with the first product from `direction` 215; dead-local phases +1..+7 43/43/47/47/219/219/47 (+1/+2: else arm exact,
// products as main's). Body unchanged.
// m3 lane 15 r85 (`--fast 0x23de50 0x1f0870`, control 45, register-masked aligned 12; 0x1f0870 stays 234). Re-measured:
// cross3f_staged for the second product 217 (1270 B), function_1f087b reading forward through the output view 216 (1265 B).
// New, both the same code as that 216: the view for the first product only, and for both products; the else arm's trig
// results without the `(real)` casts 45 (same code); in the else arm the timer stored before the flags 51 and the velocity
// copied before the offset 47. Re-measured: velocity copied from command->offset in both arms 45 (same code). The first difference
// after the jump offsets is still the first product's right.i/right.j colours (xmm1/xmm2 for retail's xmm2/xmm1, the same
// operations), then the second product's schedule (retail k, j, i, copying right's registers) and the else arm's j/k
// stores through EDI (retail ECX). The k-first cross-module helpers, the setters and the angle helpers are listed above;
// no further untried natural form found.
// M3 lane 13 r95 (`--fast 0x23de50 0x1f0870`, control 45): no unlisted natural form of the two products is left (as
// rounds 87, 164, 77 and 85 found), so the trials went to the statements around them: the target arm's `if (!object)`
// with the arms swapped 361 (1219 bytes); the delay update as `observer->delay -= ...; if (0.f > observer->delay)
// observer->delay = 0.f;` 96 (1261 bytes, retail's length, the subtraction no longer recomputed as retail does); the
// delay update ahead of the timer update 108 (1261); `advance ||` tested first in the final condition 362 (1247); the
// timer-3 block's modes[3] store first 48. Same code (not counted): the gamepad choice as if/else (0x23e400's form), the
// else arm's products cosine-first. Body unchanged.
// M3 lane 9 r126 (`--fast 0x23de50 0x1f0870`, control 45): no `right` local, the first product written into command->up
// and crossed in place by the aliasing-safe cross3f_staged 252 (1291 B), by function_1f087b 251 (1290 B: right is stored
// and reloaded, not forwarded); `right` declared ahead of previous_up 45 (same code), that with cross3f_staged for the
// second product 217 (1270 B); `direction` declared ahead of previous_up with cross3f_staged 217. Body unchanged.
// P539: Native float trig API pitch-cosine/yaw-pair/pitch-sine families, seven nonempty subsets,
// then immutable reused cosine on the complete graph: eight at 45. NOT kept: no byte equality
// or native product/store-base repair; original full callback and shared producers restored.
// M3 lane 1 r109 (`--fast 0x23de50 0x1f0870 0x130f60`, control 45): the else arm through the existing angles helper of
// src/unknown_130f60.cpp (reads yaw and pitch through its pointer at each use and stores through the output pointer; the
// observer's yaw/pitch pair viewed as its two-real argument) 47 (1264 B, the else arm then retail's, as lane 8 r168's
// one-caller helper); on it: the first product from `direction` 215 (1261 B); cross3f_staged for the second product 221
// (1272 B); function_1f087b for both products 47; `right` declared ahead of previous_up 47. Body unchanged. Measured
// without 0x1f0870 in the image the second product is not inlined, so keep 0x1f0870 in every fast list here.
// MiniMax I (11-15): no new form, no lower score (45): the staged helper for the second product measures 217 (1270 B) and
// the staged helper for both products 49 (1264 B) again, so the plain cross for the first product and the staged helper
// for the second stay the best form. The else arm's forward through a named pointer measures 43, but it is a one-use
// pointer and the gain is under the floor, so the body is unchanged. What is left is the first product's right.i/right.j
// colours (ours xmm1/xmm2, retail xmm2/xmm1) and the second product's schedule.
// P571: Terminal timer ready/pending classification, bool/byte/short/long: 45/45/45/45/45/45/45/45. NOT
// kept: unmatched classification storage; right i/j registers, forward.k reuse and angle-store bases
// remain. Original timer comparison, shared products and complete body restored.
// M3 lane 10 r113 (`--fast 0x23de50 0x1f0870`, control 45): on the else arm through a forced-inline helper reading yaw and
// pitch through the observer at each use (the else arm then retail's, 47 at 1264 B as lane 8 r168): the first product in
// place on a copy of previous_up (`right = previous_up;`) through function_1f087b, second function_1f087b 292 (1261 B, the
// entry and frame change); in place through cross3f_staged with function_1f087b second 290 (1261 B); in place staged with
// cross3f_staged second 248 (1267 B); in place through function_1f087b with cross3f_staged second 247 (1265 B); the three
// camera locals declared together ahead of the arm in the orders p/d/r, d/r/p, d/p/r, r/d/p, p/r/d 47 each (same code).
// Body unchanged.
// b11G (11-17) walk against retail, fast build on r843 (`--fast 0x23de50 0x1f0870`, 45): every statement, field offset,
// jcc sense and callee argument agrees with retail, so no behaviour fix. Checked: the target repair (badc0 with -1
// 0x23de6a, dda0 0x23de7b/0x23de90, dd30 0x23de97), the reset byte (`test al,al; jbe` 0x23df28, three separate
// `field_2_3 * 0.33f` roundings, fistp 0x23df47/0x23df79/0x23dfc2), the player-state guard (0x23dfde), the camera arm's
// flags 0x19 and zero timer, the else arm's flags 1 and `0.f > timer` clamp (comiss/ja 0x23e1fa), the timer == 3.f NaN
// test (ucomiss 0x23e22d, `jp` skips), the delay clamp (comiss/jbe 0x23e26f), the 3.f/15.f delay choice (comiss; ja
// 0x23e2ff) and the final `0.f == delay` NaN test (ucomiss 0x23e30d, `jp`). Constants read from the XBE: 0.33f, 3.0,
// 0.5, 1.0, 15.0. The 45 left is register colour and schedule only: the first product's f.k/f.j temporaries in
// xmm1/xmm2 (retail xmm2/xmm1; the rows are cross3f's u.j*f.k - u.k*f.j, u.k*f.i - u.i*f.k, u.i*f.j - u.j*f.i), the
// second product's k, j, i schedule with copies of right's registers (retail up.k = r.j*f.i - r.i*f.j, stored after all
// three), and the else arm's forward.j/k stores through ecx. No form beyond the listed ones; the best match-only
// recipe is still the else-arm forward pointer, 43 (one-use pointer, not kept).
// M3 lane 4 r263 (`h2m fast 0x23de50 0x1f0870 0x130f60`, control 45, aligned 26, masked 12): cross3f_staged for the second
// product re-measured 217 (1270 B, aligned 37); the direction computed straight into the output's forward (no local)
// 360 (1231 B); the else arm's forward through one pointer for its three stores and the 0x11d090 call 43 (aligned 24,
// masked 10: the else arm is then retail's; two under the bar); that pointer at function scope for both arms 328; on
// the 43 form the first product through function_1f087b too 47 (1264 B). A forced-ranking search (14 decisions) finds
// nothing below 45; left are the first product's right.i/right.j colours and the second product's k, j, i schedule.
// M3 lane 12 r193 (H2M_FAST with 0x1f0870 and 0x130f60; control 45): the first product from the `direction` local in
// place of the copied output 43 (1261 B, but the product then reads the stack copy where retail reads the output
// through ECX, so not closer); with the else arm's forward through one pointer as well 41 (1261 B, the else arm
// retail's, the camera block as just described; under the bar for a non-match); the else-arm pointer alone
// re-measured 43; the camera arm's forward through one pointer for the copy and both products 223 (1272 B);
// previous_up bound by const reference to the player state 277 (1237 B: retail copies it before the length call).
// Body unchanged.
// M3 lane 15 r152 (h2m fast with 0x1f0870, 0x130f60 and 0x3c9a0, 0x130f60 and 0x3c9a0 MATCH; control 45). A forced-ranking
// reading: the first product's three components are colour candidates in one block, ranked right.k 162 > right.i 144 >
// right.j 108 here (retail's colours need right.j above right.i); with a staged second product all three tie at 108 and
// the tie order (right.i, j, k) is the reverse of retail's colours. Forms: the second product through the existing
// contact_cross of src/unknown_1f03e0.cpp 57 (1264 B), both products through it 57; the second product through the
// existing staged matrix_cross of src/unknown_03bcb0.cpp (k, j, i with retail's operand spelling) 217 (1270 B, the same
// code as cross3f_staged: operand order follows rank, not spelling), both products through it 221 (1272 B), the first
// product alone 49 (1264 B). Diagnostic (reverted at once): 1 to 7 unused locals on this body 45/49/49/219/219/49/49
// (219 at retail's 1261 B with the first product's loads moved), on the staged second product 217..223. Body unchanged.
// M3 lane 11 r177 (H2M_FAST with 0x1f0870 and 0x130f60; control 45, difflib-aligned 26). Allocator reading: the first
// product's components rank right.k 162 (11 references) > right.i 144 (9) > right.j 108 (7), so right.i takes XMM1;
// retail's colours need right.j above right.i, which follows from retail's second product consuming right.j in place
// (its k, j, i schedule) where ours consumes right.i. Diagnostics (dead initialised longs, restored): on cross3f_staged
// for the second product K = 0..31 at the function top gives 217/221/223 in a period of 8 (1267-1272 B), never retail's
// operand orders; on the else arm's forward pointer (re-measured 43) K = 0..15 gives 43/47/219, the 219 at 1261 B but
// aligned 38 against main's 26, and the same with the anchor just ahead of the first product; the pointer with the
// staged second product K = 0..7 217..223. Body unchanged.
// M3 lane GA r36 (`--fast 0x23de50 0x1f0870 0x130f60 0x23dda0 0x23dd30 0x23cea0 0x23e400`, control 45, 1262/1261 B,
// 355/355i, al=26, mk=12; 34 trials, all peers unchanged): staged second cross i,j,k (a*b-b*a, b*a-b*a, retail sides,
// return-ptr, j,i,k, out-first params) 45 each; staged k,j,i / i,k,j / partial k,j 217; both staged 49; alias-guarded
// second/both 358/404; existing fog_direction_from_angles in else arm 47 (1264 B: else arm byte-exact, perturbs second
// cross), with unstaged k,j,i 220; staged i,j,k store orders ikj 47, jik/jki 57, kij 56, kji 55 (moves right.i to xmm2
// via up.k reuse); staged k,j,i store ikj/kji 217/216; unstaged second cross ijk/ikj 57, jik 215, jki 219, kij 206,
// kji 218; local vector temp + aggregate assign ijk/kji 253/260; return-by-value 263; combined ortho_up helper with
// function_1f087b/cross3f_staged 223/221. Body unchanged.
// M3 lane 12 r200 (H2M_FAST with 0x1f0870 and 0x130f60; control 45, difflib-aligned 26). A forced-ranking search (40
// decisions): right.j's candidate lifted above right.i (108 -> 145), or right.i coloured XMM2, gives 38 with the second
// product's schedule still ours; nothing lower. Forms: `right` and both products in their own block 45 (same code);
// previous_up as a const copy 45 (same code); `advance` declared just ahead of the player block 343 (1261 B, the
// prologue and registers move); the two alias pointers declared command first 45 (same code); `right` declared at
// function scope 45 (same code). Body unchanged.
// M3 lane 4 r274 (fast screen with 0x1f0870 and 0x130f60; control 45). The else arm's facing built in a local vector and
// copied once 186 (1290 B), with its k row first 188; re-measured on this base: previous_up taken by memcpy 45, a
// player-state pointer local for the previous_up copy 45, the else arm's cosine declared at function scope 45 (the
// same code each). Body unchanged.
// M3 lane 6 r261 (fast screen with 0x1f0870 and 0x130f60; control 45; without 0x1f0870 in the image function_1f087b is not
// inlined and the body drops to 1224 B, so that peer is needed). Retail's second product computes up.k first (copies of
// right.i and right.j for the k row, right.j then consumed in place by the i row), ours up.j first; that decides which
// of right.i and right.j is consumed in place and so their colours. Forms: the else arm through include/vector_angles.h's
// direction_from_angles (the file already includes it) 156 (1264 B); the first product from the `direction` local
// re-measured 43 (it then reads the stack copy where retail reads the output through ECX); both 119 (1261 B); `right`
// declared between previous_up and direction 45; direction declared ahead of previous_up 45 (same code each). Body
// unchanged.
// M3 lane 4 r279 (fast screen with 0x1f0870 and 0x130f60; control 45). The second product through cross3f_staged
// re-measured 217 (1270 B: retail's k, j, i order, but each product then loads the memory operand and multiplies by
// the register where retail copies the register, the operand-rank order). Forms: the second product through the
// header's cross3f 57 (1264 B); one `vector3f const &` to the output's forward read by both products 223 (1272 B); the
// direction copied to the output first and normalised there 331 (1261 B); the else arm's yaw and pitch read once into
// named locals 157 (1264 B); the camera arm's default vector through one named pointer for both copies 45 (same code).
// Body unchanged.
// AC671: the first cross still puts forward.k in xmm1 instead of xmm2. Both products through the copy's
// returned destination 223; up or forward published after both camera modes 191/224 (forward gives 1261 B).
// The ordinary forward stores through a component cursor 158, a polar aggregate 186, or the angle helper's
// local result passed to the up calculation 189. A single missing-object fallback 358; a selected position
// source with one position write 414. Body unchanged.
// Forward construction with a pending reference up 93, a pending side 218, or normalization pending 212.
// Storing the reference up in the output 366. Correcting the saved up and normalizing before/after
// publication 262/261; correcting the displacement workspace and normalizing before/after publication
// 254/253. The extra transfers leave the second cross scheduled differently.
// M3 lane 1 r189 (fast screen with 0x1f0870 and 0x130f60; control 45). The saved up vector read in place from the player
// state, no local copy: straight in the first product's call 285 (1238 B), through a `vector3f const *` 277 (1237 B),
// through a `vector3f const &` 277 (1237 B); the first two with the else arm's forward pointer 287/279 (1236/1235 B).
// Retail copies it (the copy's three loads and stores are in its listing). Body unchanged.
// M3 lane GB r47 (26 fast trials with 0x1f0870, 0x130f60, 0x23dda0, 0x23dd30, 0x23cea0, 0x23e400; control 45 at 1262/1261 B,
// 0x1f0870 198, all 5 matched peers MATCH): second cross with `right` by value (ijk/kji) 289/301, `forward` by value (kji)
// 333, both by value 433, first cross with `previous_up` by value + function_1f087b/cross3f_staged 290/253; nested
// pointer-returning crosses passed straight into function_30bf0 (plain+staged ijk/kji) 45/217; vector3f `n[0..2]` array
// indexing in second/both crosses 217/217; k,j,i with b*a operand sides and k/i/j accumulated 55/217/217 (ijk i-acc 45),
// split k product temps 217, partial staged i-direct stored ijk/kji 217/216, unary-negated k/i 225/223; vsub returning ptr
// into function_30bf0 45; command-taking inline wrapper (0xe3910 style) with cross3f_staged/function_1f087b/cross-only
// 221/49/221; fog_direction_from_angles + k-acc k,j,i 54 (1264 B); diagnostic `/Ob1` 45 (function_1f087b) / 217 (staged).
// Body unchanged.
// M3 lane 1 r191 (fast screen with 0x1f0870 and 0x130f60; control 45): `right` initialised to zero at its declaration
// (diagnostic) 219 (1261 B: the first product's loads and colours move, none retail's); the second product read through
// a second view of the output (`((s_follow_output_23de50 *)output)->forward`): with cross3f_staged 55 (round 111's
// form re-measured on this base), with function_1f087b 216 (1265 B), with cross3f 211 (1261 B); the first product
// through that view with function_1f087b second 216 (1265 B). Body unchanged.
// M3 lane 8 r263 (fast screen with 0x23dda0, 0x1f03e0, 0x30bf0 and 0x11d090: with 0x1f03e0's file in the reduced image
// this body builds 45 at 1262 B like the full check, without it 255 at 1224 B). The allocator ranks the first product's
// right.i 144 over right.j 108 (right.i is the one consumed in place by the second product), so right.i takes XMM1
// where retail has XMM2. Forms: the first product through cross3f_staged 49, through function_1f087b 49 (1264 B each,
// the pair unchanged); re-measured: the second product through cross3f_staged 217 (1270 B), through function_1f087b
// reading forward through the output parameter's view 216, through cross3f_staged that way 55, the first product
// from the direction local 43. LEAD: the else arm's forward vector through a named `vector3f *forward` for its three
// stores and the 0x11d090 argument 43 (the else arm is then retail's; under the bar, not kept); on it the second
// product through cross3f_staged 217, through the view 53, the first product through cross3f_staged or function_1f087b
// 47 each, from the direction local 41. A forced-ranking search on the lead: right.i ranked under right.j alone gives
// 42, the only one of 24 colouring decisions that moves it; 30 scheduler decisions move nothing. Body unchanged.
// M3 lane 11 r196 (fast screen with 0x1f0870 and 0x1c3770 listed, which agrees with the full build at 45; without the
// closure it builds another body). Re-measured: the else arm's forward pointer 43; the second product through
// cross3f_staged reading the output parameter's view 55, with the else pointer 53. Reading of the allocator on the
// staged view form: the camera block's nine values all sit in one block, so their rank is cost x 9; right.i ranks
// first there (11 references) because the j row multiplies it in place (`right.i * forward.k`, its last use), then
// right.j (9) and right.k (7), and up.k is pushed to XMM2; retail's rows read right.i through a copy and then as the
// second factor of `forward.k * right.i`, so right.k (in place for the i row) ranks first and shares XMM0 with up.k.
// The operand order of those two products follows the rank of the forward reads: through the view they are new
// values numbered in the staged rows' order (j before k), where the first product numbered forward.k ahead of
// forward.j. On the else-pointer form: `right` and both products in a block of their own 43, direction declared
// ahead of previous_up 43 (the same code each). Body unchanged.
// M3 lane GA r58 (24 fast trials with 0x1f0870, 0x130f60, 0x23dda0, 0x23dd30, 0x23cea0, 0x23e400; control 45 at 1262/1261 B,
// al=26, mk=12; 0x1f0870 198, all 5 matched peers MATCH): second cross staged a*b-b*a i,j,k 45, k,j,i 217, k,j,i via output
// view 55 (with else forward pointer 53, al=33, mk=12; with fog_direction_from_angles 54 at 1264 B); retail-operand-side
// k,j,i with else pointer 217 (via view 53); swapped-param (b,a) staged k,j,i with else pointer 217; flipped crosses
// (forward x previous_up, right x forward) with staged a*b-b*a k,j,i + else pointer 57 (al=34, mk=24); first cross a*b-a*b
// (0x1dd290 style) or mixed sides (0x2483f0 style) with function_1f087b + else pointer 43 each (al=24, mk=10; 0x1dd290 style
// with fog_direction_from_angles 47); direction_from_angles alone 156 and crossed with staged ijk/kji/jki/retail-side/view/
// flipped forms 156-225. Left: first cross right.i/right.j colours (xmm1/xmm2 vs retail xmm2/xmm1), second cross k,j,i
// schedule, and else-arm forward stores through ECX. Body unchanged.
// M3 lane 11 r200 (fast screen with 0x1f0870, 0x1c3770, 0x130f60, 0x23dda0, 0x23dd30, 0x23cea0 and 0x23e400, the matched
// ones MATCH; control 45 at 1262 B). Reading: the else arm is the existing by-value direction_from_angles written out
// (listed 156 through the helper, whose by-value angles are loaded once); retail's re-read angles and forward-pointer
// stores are the pointer-taking helper shape listed above. Forms: the forward copy written member by member 227 (1269
// B); the forward copy through the existing vector3f_assign 231 (1272 B); `right` and both products in a block of
// their own 45 (same code); one `vector3f const &` to the output's forward for both products 223 (1272 B); `right`
// declared first in the camera block 45 (same code). Body unchanged.
// M3 lane 3 r344 (h2m fast with 0x1f0870, 0x1c3770, 0x130f60, 0x23dda0, 0x23dd30, 0x23cea0 and 0x23e400, the matched
// ones MATCH; control 45, aligned 26). Reading of retail's second product: it computes k, then j, then i; every
// subtracted product has the right component as its left operand (copied, then multiplied by the forward field), the
// i row consumes right.j and right.k in place, so the i row is their last use. Forms: the first product through
// function_1f087b and the second through cross3f 222 (1273 B); the first through cross3f_staged and the second through
// cross3f 222 (1273 B); the first from the direction local, the second through cross3f, with the else arm's forward
// pointer 217 (1261 B); the first through function_1f087b from the direction local with the else pointer 41 (1261 B,
// positional only: aligned 51 against 26, the first product moves ahead of the forward copy); both products from the
// direction local with the else pointer 229; the second through cross3f_staged re-measured 217 (1270 B). Body unchanged.
// M3 lane 7 r267 (fast with 0x1f0870 and 0x1c3770; control 45). A forced-ranking search on the else-pointer lead (43)
// re-found 42 as its best (right.i ranked under right.j) with three semantic rows left in the second product, so no
// colouring alone finishes it. Forms, each with the else arm's forward pointer: the second product through cross3f 55
// (1264 B); the first from the direction local through cross3f and the second through cross3f_staged 223 (1266 B); the
// first through cross3f_staged and the second through cross3f 222 (1273 B); both through function_1f087b, the first from
// the direction local, 41 (1261 B, first +0x200: the first product moves ahead of the forward copy); both through cross3f
// from the direction local 229. Body unchanged.
// M3 lane 13 r193 (reduced-image screens with 0x1f0870, 0x1c3770, 0x130f60, 0x23dda0, 0x23dd30, 0x23cea0 and 0x23e400;
// control 45; 71 new builds). Two-phase grid on main (diagnostic; 0-7 unused initialised locals at the top x 0-3
// redundant parenthesis pairs on the `* 0.33f` product ahead of the camera block): no pairs 45, 45, 49, 49, 219, 219,
// 49, 49; one pair 216, 216, 216, 216, 61, 61, 216, 216; two 222, 222, 223, 223, 223, 223, 223, 223; three 215, 215,
// 217, 217, 218, 218, 217, 217. Rank reading: the two products' values rank by symbol number (`right` 358, its j and k
// members 376 and 378, one unused local moves each by one) and forward's k load by expression level (one pair moves it
// from level 6 to level 2); retail's operand sides need forward.k between right.i and right.j. Larger counts
// (diagnostic): K unused locals with one pair measure 30 at K = 72, 80, 104, 112, 120, 136, 144, 152, 176 (1261 B,
// first difference +0x22f, aligned 15: the first product is retail's instruction for instruction, right.i in XMM2 and
// right.j in XMM1), 216 at K = 8-64, 88, 96, 128, 203 at 160 and 192, 210 at 140 and 148; with 2 and 3 pairs at 144/152
// 217 / 215. On the 30 state (K = 72, 80, 104, 144): the second product through cross3f_staged 55 each (1262 B, the
// first product's colours turn back); the else arm's forward through one named pointer (the listed 43 form) 28 / 216 /
// 28 / 28 (1261 B, aligned 13: the else arm is retail's too); both 53 each. A forced-ranking search on the 28 form (14
// single decisions) finds nothing lower: four rows are left, all in the second product (retail computes its k row
// first, ours the j row). So the first product's XMM1/XMM2 colours, long read as a ranking question, are a
// symbol-numbering state: they are retail's whenever the count of symbols ahead lands in the right state with one more
// float node ahead of the camera block. Unused locals and redundant parentheses are not source to keep, so this is a
// diagnostic lead only. Body unchanged.
// M3 lane GD r1 (reduced-image screens with 0x1f0870, 0x1c3770, 0x130f60, 0x23dda0, 0x23dd30, 0x23cea0 and 0x23e400;
// control 45 at 1262 B; 11 new builds): real_to_long on g_510c54->field_2_3 * 0.33f without cast 45; flipped multiply
// order 45; inline helper computing seconds * the ticks-per-second value into real_to_long 49 (1264 B, shifted symbol state); that
// helper with cross3f_staged for the second cross 221; dropping the maximum local with real_to_long 45; inlining
// local_player_state at previous_up (sibling 0x23da00 style) 65; inlining vector3d_from_points3d into direction
// fields 51; inlining object_node_matrix and object_get 45; the tick-rate helper with fog_direction_from_angles 47
// (1264 B); inlining local_player_state and direction with the tick-rate helper and fog_direction_from_angles 65;
// inlining local_player_state and direction with cross3f_staged 235. Body unchanged.
// M3 lane 11 r209 (fast screen with 0x1f0870 (198), 0x1c3770, 0x130f60, 0x23dda0, 0x23dd30, 0x23cea0 and 0x23e400, the
// matched ones MATCH, and one matched function from each helper's file; control 45 at 1262 B, aligned 26). Whether the
// link-time expansion of a cross helper from another file is what function_1f087b brings: the first product through
// the existing plain cross helpers of four other files (the contact, view-matrix, facing and vehicle ones, and the
// mixed-side one of src/unknown_11cb00.cpp) 45 each (same code); the second product through them 57 each (1264 B, as
// cross3f): so only the staged row shape matters, not where the helper lives. The flipped pair matched 0xb91d0 uses
// (`left` = forward x previous_up, then up = left x forward; the same values bit for bit): function_1f087b for the second
// 224 (1270 B), for both 224, cross3f for both 57 (1264 B), cross3f_staged for both 59 (1262 B, aligned 36), function_1f087b
// then cross3f_staged 59. Body unchanged.
// M3 lane 4 r309 (fast screen with 0x1f0870 (198), 0x1c3770, 0x130f60, 0x23dda0, 0x23dd30, 0x23cea0 and 0x23e400, the
// matched ones MATCH; control 45 at 1262 B, aligned 26): `right` declared first in the camera block 45; the saved up
// vector as a `vector3f const` copy 45 (same code each); the else arm's forward pointer re-measured 43, with the first
// product from the direction local 41 (1261 B, first +0x200), and with the second product from the direction local as
// well 229 (1261 B). Body unchanged.
// M3 lane GD r10 (12 compiled fast trials with 0x1f0870 198 and 0x1c3770/0x130f60/0x23dda0/0x23dd30/0x23cea0/0x23e400
// all MATCH; control 45 at 1262 B, al=26; body unchanged): `seconds_to_ticks` helper with local `ticks` 49 (al=31;
// + `cross3f_staged` 221; + `fog_direction_from_angles` 47, al=29; + both 221); `game_tick_rate` helper 45 (same code;
// + `cross3f_staged` 217); nested `game_tick_rate` + `seconds_to_ticks` 49 (+ `fog_direction_from_angles` +
// `cross3f_staged` 221); dropping the `command` alias local 49 (+ `cross3f_staged` 221); first cross `k,j,i` +
// `cross3f_staged` 222; first cross `j,i,k` + retail-side `k,j,i` second + `fog_direction_from_angles` 223. Body
// unchanged.
// M3 lane 3 r356 (fast screen with 0x1f0870, 0x1c3770, 0x130f60, 0x23dda0, 0x23dd30, 0x23cea0 and 0x23e400; control 45,
// aligned 26, masked 12): a forward pointer local in the else branch (`vector3f *forward = &command->forward;` for
// the three stores and the call) 43 (aligned 24, masked 10: retail's `fstp [ecx + 4]` / `[ecx + 8]`, only the two
// products left; two points, under the bar); the products reading `vector3f const &forward = command->forward` 223
// (1272 B), with the else pointer 223. On the else pointer: cross3f_staged for the second product 217 (1270 B),
// for the first 47 (1264 B; the first product's colours unchanged, so they do not follow its store order),
// for both 221 (1272 B), cross3f for the second 55 (1264 B). Body unchanged.
// M3 lane GC r12 (32 compiled fast trials across 2 batches with 0x1f0870 198 and 0x23dda0/0x23dd30/0x23cea0/0x23e400/0x23da00
// MATCH; control 45 at 1262/1261 B, al=26, mk=12; body unchanged): pointer-taking `camera_dir_angles_23de50` (matching
// 0x130f60/0x23d790) combined with typed `s_follow_input_23de50 *controls` (matching 0x23d790) and existing `real_to_long`
// (dropping duplicate `camera_round_23de50`, both `__forceinline` and `inline`, also with `maximum` inlined or
// `object_root_pos_23de50`) reaches 43 (1262 B, al=24, mk=10, fixing the else arm without a one-use forward pointer; -2
// under keep bar); `controls` alone 45; `real_to_long` + angle helper without `controls` 47 (al=29, mk=13); `seconds_to_ticks`
// with float temp / `double` param / `inline` 47-49 (221 with `cross3f_staged`); neighbor 23ef80-style inline `__asm` fld/fistp
// 219/223; a shared controller-input getter for 0x23de50 and 0x23e400 47/221; 32-bit unit query helpers 47/221 (byte-narrowed
// 35 at 1261 B is a 2-byte shift artifact, al=31, mk=13); `a*b-a*b` cross 1 + `cross3f_staged` 221; nested angles struct
// 47/221; member-wise forward copy + `cross3f_staged` 236. On `cross3f_staged` (`217`, al=39, mk=18), both `fwd.j` and `fwd.k`
// rank above `right`; diagnostic 1 extra paren on `* 0.33f` (`55`, al=35, mk=14) moves `fwd.k` below `right.i` while `fwd.j`
// stays above `right`, still missing retail's `right.k, right.j > fwd.k > right.i > fwd.j, fwd.i` rank order. Body unchanged.
// M3 lane 12 r235 (fast screen with 0x1f0870 (198), 0x1c3770, 0x130f60, 0x23dda0, 0x23dd30, 0x23cea0, 0x23e400 and
// 0x23da00, the matched ones MATCH; control 45, aligned 26, masked 12). Allocator reading on main: right.i carries nine
// references to right.j's seven because the second product multiplies right.i in place (`right.i * forward.j`, its last
// use), so it colours first and takes XMM1; retail multiplies right.j in place (`right.j * forward.k`) and copies
// right.i. In the operand sort forward.k is one load weighing 0xc008 in both of its rows, right.i 0x2cc0, right.j
// 0x2f00 and right.k 0x2f40, so retail's sides (right.j above forward.k, forward.k above right.i) are out of reach of
// one forward.k load with right's members as plain leaves. Forms: the target's type test as `object[0xaa] == 0` 324
// (1261 B); the 0x348 bit as a 0x8000 mask test 302 (1261 B); both 334 (1245 B); the frame time read once into a named
// local 137 (first +0x4); the delay clamp's difference named once 102 (1261 B: the clamp then computes it once where
// retail computes it in each arm; the camera block unchanged); the player's controller index named for its test and
// the slot 337 (first +0x4), with the else arm's forward pointer or a player-state pointer local 337 each; the second
// product through cross3f re-measured 57 (1264 B). Body unchanged.
// M3 lane GC r15 (18 compiled fast trials across 2 batches with 0x1f0870 198 and 0x1c3770/0x130f60/0x23dda0/0x23dd30/
// 0x23cea0/0x23e400/0x23da00 MATCH; control 45 at 1262/1261 B, +0x5f, al=20, mk=8; body unchanged): on the clean
// `controls` + `real_to_long` + pointer-taking `camera_dir_angles_23de50` base (`43`, al=18, mk=6): combined inline
// `orthonormal_up_23de50` (`cross3f` + `cross3f_staged` / `__forceinline` `function_1f087b` + `30bf0`) 221 / 223
// (1272 B); by-value `vector3f` cross returns (first alone + staged / `function_1f087b` / retail-side `k,j,i`, or both
// by value) 291..328 (1324..1350 B); `vector3f const &` cross helpers 217 (1270 B, al=25, mk=9); in-place `command->up =
// previous_up` 372 (1243 B); typed `s_player_state_up` + `cross3f_staged` 217 (1270 B, al=25, mk=9); out-of-line
// `camera_aim_23de50` 666 (949 B) and `observer_target_position_23de50` (alone or + `observer_reset_limit_23de50`) 637
// (958 B); diagnostic cross-TU LTCG `k,j,i` staged cross (both external helper and `function_1f087b` switched to `k,j,i`
// in its TU) 217 each (1270 B, al=25, mk=9: identical to same-TU `cross3f_staged`; `__forceinline` unreferenced cross-TU
// stayed out of line at 255, 1224 B). Body unchanged.
// M3 lane 3 r360 (H2M_FAST with 0x1f0870 and 0x1c3770; control 45): `direction` given a dead zero initialiser (both
// paths assign it through the difference call) 219 (1261 B: the first product's colours move, none retail's); the else
// arm's forward through a reference to the output's forward 43 (the listed pointer form's code, under the bar); that
// reference declared at the top of the else arm 48; the `advance` flag declared just ahead of its tail block instead of
// at the top 342 (the entry convention moves), with the reference 342. Body unchanged.
// M3 lane GB r81 (12 untried fast trials with 0x1f0870 (198) and 0x1c3770/0x130f60/0x23dda0/0x23dd30/0x23cea0/0x23e400/
// 0x23da00 all MATCH; control 45 at 1262/1261 B, +0x5f; body unchanged): on the clean `controls` + `real_to_long` +
// pointer-taking `camera_dir_angles_23de50` base (`43`, 1262 B): typed `saved_position` + `s_follow_object` (`TEST_FIELD_BIT`
// flag15) + `s_player_state_up` 43 (with `cross3f_staged` 217); `0.33f * field_2_3` swapped multiply 43 (with `cross3f_staged`
// 217); `__forceinline seconds_to_ticks` 47 (with `cross3f_staged` 221); `__forceinline game_ticks_per_second` returning `real`
// 43 (with `cross3f_staged` 217); `k`-accumulated `k,j,i` second cross 53 (1262 B); `ak = a->k` local inside `cross3f_staged`
// 220 (1268 B, holds `ak` in XMM5); `s_observer_state` `euler_angles2f` union passed to `camera_dir_angles_23de50` 43; full
// typed combo + `object_is_biped`/`biped_dead_flag` + `seconds_to_ticks` 35 (1261 B, +0xb5, byte-shift artifact from `bool`
// `object_is_biped`). Body unchanged.
// M3 lane 11 r216 (H2M_FAST with 0x1f0870 (198), 0x1c3770 and 0x130f60, the matched ones MATCH; control 45 at
// 1262/1261 B, +0x5f, aligned 26, register-masked 12; body unchanged). The operand sort's weights on main: in the
// second product forward.i and forward.j weigh 0x0008, forward.k 0xc008, right.i 0x2cc0, right.j 0x2f00 and right.k
// 0x2f40; retail's sides need forward.k between right.i and right.j. Diagnostic, dead initialised longs at the top,
// K = 136..156 (K = 0..31 is listed above): 45, 45, 22, 58, 219, 219, 219, 58, 56, 56, 56, 58, 219, 219, 219, 58, 56,
// 219, 219, 217, 224; the 22 at K = 138 is 1261 B but aligned 26, masked 15 (the first product's i row turns
// local-first and the length happens to fit; the second product is unchanged), 56 is aligned 35, 58 aligned 41, 219
// aligned 41 to 57. At K = 145 the weights read right.i 0x3ae0, right.j 0x4920, right.k 0x4960 with forward.k still
// 0xc008 and the other loads 0x0008 and 0x2008: the locals move (not evenly), forward.k's load does not, so no count
// of extra symbols in this range puts it between them. Source forms: both products written out, the second staged k,
// j, i, 228 (1272 B, aligned 39); with forward.k in a named local first read between right.i and right.j 228 (1268 B,
// aligned 53: the value is then held in a register where retail loads it four times); as a const reference there 228
// (1272 B, aligned 42), the reference used by the second product only 228 (the same code); cross3f for the first
// product with the written-out staged second 58 (1264 B, aligned 44), with the reference 216 (1267 B, aligned 44).
// M3 lane 11 r217 (H2M_FAST with 0x1f0870 (198), 0x1c3770 and 0x130f60, the matched ones MATCH; control 45). On
// the else arm through the existing forced-inline angle helper of src/unknown_130f60.cpp (the observer's yaw and
// pitch as its two-real argument) re-measured 47 (1264 B: that arm is retail's, the second product's j and k rows
// then trade their stores): with the first product from the `direction` local 215 (1261 B), with cross3f_staged
// for the second product 221 (1272 B), with `right` declared ahead of previous_up 47 (same code), with both 215
// (1261 B). Body unchanged.
// M3 lane 3 r363 (H2M_FAST with 0x1f0870 (198) and 0x1c3770 (MATCH); control 45, 22 real rows). Reading: the second
// product's six products are not re-sorted in this function's rank pass (the helper comes in from another file with
// its own operand order), while a same-file helper sorts them with this function's ranks (right.i 0x2cc0, right.j
// 0x2ea0, right.k 0x2ee0, forward.k on level 6), where no level falls between right.i and right.j. Forms: `vector3f
// right;` declared first in the function 45 (same code: its number follows first use, not the declaration); that with
// cross3f_staged for the second product 217 (1270 B), with cross3f 57 (1264 B), with the else arm's forward pointer
// 43; both products through function_1f087b 49 (1264 B), with the else pointer 47 (1264 B). The second product
// through other files' helpers: vector_basis_cross 255 (left a call, 1224 B), function_28e65d 217, initial_cross 57,
// cross_product_170c00 57, matrix_cross 217; a rank trace shows initial_cross is not re-sorted here either.
// function_1f087b's written operand order is inert (the second operand first in the subtrahends, in all six
// products, in local_0 only, or in the minuends: 45 each, same code); its statements in j-i-k or j-k-i order 45
// (same code), with k ahead of j (i-k-j, k-i-j) 217 (1270 B, cross3f_staged's code). Body unchanged.
// M3 lane GA r91 (16 compiled untried fast trials + 1 repro across 2 batches with 0x1f03e0, 0x130f60, 0x23dda0,
// 0x23dd30, 0x23cea0, 0x23e400 and 0x23da00 all MATCH throughout; control 45 at 1262/1261 B, +0x5f; body unchanged):
// on the clean `controls` + `real_to_long` + pointer-taking `camera_dir_angles_23de50` base (repro 43 at 1262 B):
// `cross3f_staged` via `((s_follow_output_23de50 *)output)->forward` 53 (1262 B: puts `fwd.j` above `right` and `fwd.k`
// below `right.i`, swapping `right.i`/`right.k` into `xmm0`/`xmm2`); inline `game_is_mp`, the game-time pause read, and
// `observer_check_advance` (wrapping the bottom player/gamepad block) all tie 43 with `function_1f087b` and 217 (1270 B)
// with `cross3f_staged`; inline `max_real` for both timer/delay clamps 104 (`1261 B`, `function_1f087b`) / 209 (`1261 B`,
// `cross3f_staged`, computes `observer->delay - dt` once); inline `observer_basis_23de50(previous_up, command)` 47 (1264 B,
// `function_1f087b`) / 221 (1272 B, `cross3f_staged`); `__forceinline cross_basis_23de50` (both crosses without `30bf0`)
// 221 (1272 B); `camera_follow_aim_23de50` wrapping the full reset arm stays out of line as plain `inline` (732 at 883 B
// either way) and as `__forceinline` gives 47 (`function_1f087b`) / 221 (`cross3f_staged`). None places `fwd.k` between
// `right.i` and `right.j` with `fwd.j` below `right.i`. Body unchanged.
// M3 lane 7 r284 (fast screen with 0x1f0870 (198), 0x1c3770, 0x130f60 and 0x23dda0, the matched ones MATCH; control 45 at
// 1262 B): a named `vector3f *up` for the second product's output and its normalize 45 (same code); that with the else
// arm's forward pointer 47 (1264 B); the second product from the `direction` local (the first from the output's
// forward) 224 (1268 B); the else arm's cosine computed ahead of its distance store 49; the up pointer with
// cross3f_staged for the second product 217 (1270 B). Body unchanged.
// M3 lane GD r33 (18 compiled untried fast trials with 0x1f0870 (198) and 0x1c3770/0x130f60/0x23dda0/0x23dd30/
// 0x23cea0/0x23e400/0x23da00/0x23e340 all MATCH; control 45 at 1262/1261 B, +0x5f, al=26, mk=16; body unchanged): on the
// clean `controls` + `real_to_long` + pointer-taking `camera_dir_angles_23de50` base (repro 43 at 1262 B, al=24, mk=14):
// moving 0x23e340 after 0x23de50 (retail order) 45 on HEAD / 43 on c43 / 217 with cross3f_staged (same code each);
// `c1a80`-style `(second, first, out)` cross helper k,j,i 217 / i,j,k 43; 0xb91d0-style flipped pair `object_cross_ab`
// 57 (1262 B); `vsub` returning `vector3f *` chained into `function_30bf0` 43 / staged 217; `orbit_direction_23d790`
// `s_observer_state const *` signature 43 / staged 217; local-free inline `seconds_to_ticks` 47 / staged 221; first cross
// `cross3f_staged` + second `function_1f087b` 47; second cross staged j,k,i 43; `(real)(g_510c54->field_2_3 * 0.33f)` cast
// after multiply 216 (1265 B) / staged 53 (1262 B, mk=13, moves forward.k below right.i while forward.j stays above);
// ternary `local_player_state` 43 (+ retail-side k,j,i 217). Body unchanged.
// M3 lane GD r36 (18 compiled untried fast trials with 0x1f0870 (198) and 0x1c3770/0x130f60/0x23dda0/0x23dd30/
// 0x23cea0/0x23e400/0x23da00/0x23e340 all MATCH; control 45 at 1262/1261 B, +0x5f, al=26, mk=12; body unchanged): on
// the clean `controls` + `real_to_long` + pointer-taking `camera_dir_angles_23de50` base (`43` at 1262 B): chaining
// pointer-returning `cross3f_ret` into `cross3f_stg_ret`+`function_30bf0` 217 (1270 B, c1=OK) / into `function_1f087b`
// 43 (1262 B); `0x142d10`-style split `-=` cross (`k -=`, `j`, `i -=`) for second cross 53 (1262 B, 355/355, c1=OK,
// el=OK, al=33, mk=12: puts `forward.k` below `right.i` while `forward.j` stays above `right`) / for both crosses 217
// (1267 B); by-value `vector3f` cross parameters 433 (1328 B); `c1a80`-style `(second, first, out)` for both crosses
// 217 (1270 B); first cross `k,i,j` + `function_1f087b` / `cross3f_staged` 54 / 222; local `up` temp copied into
// `command->up` with `cross3f_staged` / `cross3f` 254 / 253 (1292/1290 B); one-caller `max_real` on `command->timer`
// only 34 (1261 B, +0x5f, byte-shift artifact from `comiss xmm0, xmm1` in timer clamp; al=30, mk=16, worse than 43;
// + `cross3f_staged` 216); `controller_input` helper + ternary delay 337 / 361; `(real)(field_2_3 * 0.33f)` cast after
// multiply at site 3 only or sites 1+2 only 216 (`function_1f087b`) / 53 (`cross3f_staged`, 1262 B, al=33, mk=12).
// Body unchanged.
// M3 lane GC r36 (19 compiled untried fast trials + 1 repro across 2 batches with 0x1f0870 (198) and
// 0x1c3770/0x130f60/0x23dda0/0x23dd30/0x23cea0/0x23e400/0x23da00/0x23e340 all MATCH throughout; control 45 at
// 1262/1261 B, +0x5f; body unchanged): on the clean `controls` + `camera_dir_angles_23de50` base (repro 43 at 1262 B):
// `vector3f::n[0..2]` indexing in cross 2 / both crosses / cross 1 + `function_1f087b` 217 / 217 / 43; split `-=`
// second-cross sweep isolates the `k -=` step as sole trigger of the `53` (`1262 B`, `fwd.k < right.i < fwd.j`,
// `right.i`/`right.k` in `xmm0`/`xmm2`) state -- uniform `k-=,j-=,i-=`, `k-=,j-=,i` and `k-=,j,i` all 53 (also 53 with
// `real_to_long`, `a*b-a*b` cross 1, or nested `orientation` substruct), while `j-=`, `j-=,i-=` and `i-=` all stay
// 217 (`1270 B`); uniform 6-product temps (`minuend-first` / `subtrahend-first`) 217 / 217; untried cross-1 row orders
// `i,k,j` / `j,i,k` / `j,k,i` + `cross3f_staged` 224 / 219 / 225; `orientation` substruct or `vector3f axes[2]` inside
// `s_follow_output_23de50` + `cross3f_staged` 217 / 217. Body unchanged at 45.
// M3 lane 12 r243 (H2M_FAST with 0x1f0870 (198), 0x1c3770, 0x130f60, 0x23dda0, 0x23dd30, 0x23cea0, 0x23e400, 0x23da00
// and 0x23e340, the matched ones MATCH; control 45 at 1262/1261 B, aligned 20): the 0x348 bit as a sign test of the
// word read as `short` 300 (1264 B); the else arm's timer clamp spelled `observer->timer < 0.f ? 0.f : ...` 45; the
// 3/15 delay as one conditional initialiser 45; the target repair's two tests nested 45; the distance stored after
// the forward copy through a named length 45; `++observer->reset` 45 (the same code each); the gamepad's null test
// dropped 77 (1261 B only because the test's two instructions go: retail keeps `test eax, eax` there). Body
// unchanged.
// M3 lane GC r40 (31 compiled untried fast trials + 1 repro across 2 batches with 0x1f0870 (198) and
// 0x1c3770/0x130f60/0x23dda0/0x23dd30/0x23cea0/0x23e400/0x23da00/0x23e340 all MATCH throughout; control 45 at
// 1262/1261 B, +0x5f, al=26, mk=12; body unchanged): on the clean `controls` + `real_to_long` + pointer-taking
// `camera_dir_angles_23de50` base (repro 43 at 1262 B, al=24, mk=10): combining `k -=` split second cross (`k-=,j,i`,
// `k-=,j-=,i`, `k-=,j,i-=`, `k-=,j-=,i-=`, `b`-first subtrahends, or returning `vector3f *`) with `(real)(field_2_3 *
// 0.33f)` cast after multiply (all 3 sites, sites 1+2, site 1 only, or site 3 only) reaches 203 (1265/1261 B,
// 356/355i, al=19, mk=7: best aligned/masked state yet -- exact retail `k,j,i` second-cross schedule, `up.k/j/i` in
// `xmm3/4/0`, `previous_up.k`/`right.k` in `xmm0`, exact else arm, and 5 of 6 second-cross products in retail operand
// order, leaving only `fwd.k * right.j` reloading `fwd.k` instead of in-place `right.j * fwd.k`, plus swapped
// `right.i`/`right.j` in `xmm1`/`xmm2`; with Cross 1 staged 208 at al=21, mk=12; on HEAD without `c43` 203 at al=21,
// mk=9; with `output` view 217 at 1270 B, al=35, mk=14; without `k -=` (`j-=`, `i-=`, `j-=,i-=`) 53 at 1262 B, al=33,
// mk=12). Also on `c43` (`function_1f087b` / `cross3f_staged`): 4-use `point3f *out_pos = &command->position` 370 /
// 376 (1243/1238 B; 370 on HEAD; 370 with `k -=`), 2-use `point3f *saved_pos = (point3f *)observer->unknown0c` 72 /
// 227 (1261 B, +0x15), both 370 / 374; `local_player_state` without intermediate `player` local, `object_get_origin`
// out-param helper, `controls`-first + `if/else` gamepad + `function_172520((s_observer_command *)command)`, and
// `__forceinline` vector helpers all tie 43 / 217. Body unchanged at 45.
// M3 lane GD r46 (12 compiled untried fast trials + 1 repro with 0x1f0870 (198) and 0x1c3770/0x130f60/0x23dda0/
// 0x23dd30/0x23cea0/0x23e400/0x23da00/0x23e340 all MATCH throughout; control 45 at 1262/1261 B, +0x5f; body
// unchanged): on the `GC r40` `k -=` + `(real)(field_2_3 * 0.33f)` state (repro 203 at 1265 B, 356/355i, al 19,
// mk 7): swapped `(real)(0.33f * field_2_3)`, cast at site 2 only, cast at sites 2+3, and `b`-first `i` row all tie
// 203 (al 19, mk 7); inline `direction` subtraction 210 (1267 B, al 23, mk 14); Cross 1 via `function_1f087b` 208
// (1267 B, al 21, mk 12); Cross 1 from `&direction` 41 (1261 B, +0x200, positional only: al 50, mk 27, moves Cross 1
// ahead of forward copy); both crosses from `&direction` 229 (1261 B, al 72, mk 45); storing `out->k, j, i` 210
// (1261 B, al 44, mk 27); direct `out->k -=` without temp locals 224 (1275 B, al 47, mk 20). On `c43`: non-staged
// direct `k, j, i` second cross (`out->k/j/i`) 218 (1270 B, al 49, mk 18), identical with `(real)(field_2_3 * 0.33f)`.
// Body unchanged at 45.
// M3 lane GD r48 (18 compiled untried real source trials + 7 diagnostic probes across 2 batches with 0x1f0870 (198)
// and 0x1c3770/0x130f60/0x23dda0/0x23dd30/0x23cea0/0x23e400/0x23da00/0x23e340 all MATCH throughout; control 45 at
// 1262/1261 B, +0x5f; body unchanged): on the `GC r40` `203` base (`c43` + `k -=` split second cross + `(real)
// (field_2_3 * 0.33f)`, `al=19, mk=7`): Cross 1 `k -=` split 221 (`1272 B, mk=19`), Cross 1 row orders `j,k,i` /
// `i,k,j` / `j,i,k` / `k,i,j` / `k,j,i` 212 / 217 / 209 (`al=25, mk=13`) / 214 / 215, flipped pair (`0xb91d0` style)
// 212 (`mk=34`), split `k -=` + `i -=` (`b->j * a->k`) 203 (`al=19, mk=7`, same code), `__forceinline
// seconds_to_ticks` 208 (`mk=12`), inlining `maximum` 203 (same code), `right` at camera-block top 203 (same code),
// `previous_up` after `command->forward = direction` 258 (`fr=0x10`), inlining `local_player_state` 224 (`mk=15`),
// `max_real` timer/delay clamp 205 (`1261 B, mk=25`), tail split into four new file-local
// helpers (observer step, mode test, pause test, input read) 334 (`1261 B, fr=0x18`, + `seconds_to_ticks` + inline `max`
// 220 at `1262 B, fr=0x18`), moving `0x23de50` to TU end or before `0x23da00` 203 each (same code: file-scope order
// does not shift `right`'s symbol ID). Diagnostic proof (not kept, dead initialized locals `K`): on the `203` base,
// `K = 72, 136, 137, 145` (and `K = 145` at TU end) all hit **0 (`MATCH`, exact 1261/1261 B and 355/355 insns)** once
// `right.i < 0x4000 < right.j`, whereas `cross3f_staged` at `K = 145` stays `53` (`1262 B, mk=12`) and dropping
// `(real)(...)` at `K = 145` stays `54` (`1261 B, mk=17`) -- proving `c43` + `k -=` + `(real)(field_2_3 * 0.33f)`
// matches retail completely up to the ~68-symbol SROA boundary offset of `right.j`. Body unchanged at 45.
// M3 lane 2 r211 (reduced-image screens with 0x1f0870 (198), 0x1c3770, 0x130f60, 0x23dda0, 0x23dd30, 0x23cea0, 0x23e400,
// 0x23da00 and 0x23e340, the matched ones MATCH; control 45 at 1262 B; body unchanged). Rebuilt r40's form (typed
// input, real_to_long, the pointer-taking angle helper, the `k -=` split second product, the cast after the 0.33
// multiply): 203 at 1265 B; with 72 or 136 unused initialised locals it matches in the reduced image and in the plain
// check as well (diagnostic, restored), so the full image has the same state. What that state is, read from the
// operand ranks: symbol numbers are handed out in blocks of 32, in time order, to separate series (the function's
// locals followed by the locals of the helpers expanded into it and then the pieces of split vectors; the
// expression temporaries and labels; later temporaries). On the 203 form right.i is 326 (the locals' second block,
// block 10), right.j and right.k are numbered when the vector is split (346 and 348, same block), and the second
// product's forward.k load ranks as number 512. Retail's sides need right.i below 512 and right.j above it: the
// pieces have to open a new block, and that block has to be the 17th or later. Here 14 blocks are in use when the
// pieces are numbered (2 by locals, 12 by temporaries: about 284 temporaries when the helpers start to expand, 378
// when the pieces are numbered), and the locals' block has room for five more. So the state needs both: the locals
// overflowing between right.i and right.j (6 to 8 more; a multiple of 8 also keeps the pointer-load classes) and two
// more blocks used, in any of these splits: 8 more locals with 39 to 70 more temporaries, 40 with 7 to 38, or 72
// with none. Measured yields (diagnostics): an unused local 1 local; `observer->reset = 0;` 1 temporary; an unused
// `if (observer->reset > n) observer->reset--;` 7 temporaries (8 unused locals with six of them at the tail give
// retail's operand sides too); an inline copy helper 1 local and about half a temporary per expansion; the
// game-mode test as an inline at both sites about 7 temporaries; the pause test or the gamepad pick as an inline
// nothing measurable. Forms on the 203 form: the game-mode test as an inline helper at both sites 203; the pause
// test as an inline helper 203; the gamepad pick as an inline helper 203; all three 203; the field of view, offset
// and velocity stores of both arms as one inline helper 203, with the mode helper 203 (the same code each, 1265 B);
// the 0.33-second tick bound as an inline helper with a seconds parameter 208, without a parameter 208 (1267 B:
// three more locals rotate the pointer-load classes); an inline aggregate-copy helper for the two offset copies
// 203, for the offset and velocity copies 203 (same code; right.k then opens block 14 and right.j does not), with
// the forward copy as well 221, for the four position copies 220 (the classes rotate), for all nine copies 54
// (1264 B). No natural form found that supplies about 47 more symbols without changing the code; the 203 form
// stays the lead, match-only.
// M3 lane GD r54 (31 compiled untried fast trials + 1 repro across 2 batches with 0x1f0870 (198) and
// 0x1c3770/0x130f60/0x23dda0/0x23dd30/0x23cea0/0x23e400/0x23da00/0x23e340 all MATCH throughout; control 45 at
// 1262/1261 B, +0x5f; body unchanged): on the `GC r40`/`GD r48` `203` exact-schedule base (repro 203 at 1265/1261 B,
// al 19, mk 7), tested real engine-layer and section-level `__forceinline` helpers to see whether natural expansions
// push `right.j` across block 16 (512+) cleanly. Engine helpers alone: 2-layer `datum_get`/`object_header_get`/
// `object_get`/`object_get_node_matrix`/`player_get` 203, `object_try_and_get` + `object_get_origin` 203,
// `observer_get_previous_up` 203, `s_observer_state const *` `camera_dir_state` 203, `command_set_mode` 203,
// `input_get_gamepad_state` + `input_gamepad_button_pressed` 208 (1267 B, al 21, mk 12), nested
// `game_ticks_per_second` (`short` or `real`) + `game_seconds_to_ticks` 208/208, `camera_build_reset_basis` 208,
// `point_copy`/`vector_copy`/`vector_sub` (`vops`, alone or + `command_set_mode`) 63/63 (1261 B, al 36, mk 21);
// template `c_flags` outlined its `test` method (389/383/391/326 at +0x54, and 383 on `c43`). Clean non-template
// combinations without `c_flags`: `datum` + `obj_try` + `dword object_is_biped`/`bool biped_dead_bit` + `input` +
// `mp`/`pause` 208 (+ `s2t` 63 at 1262 B, 355/355i, al 32, mk 23; + `s2t` + `vops` / + `mode` 208/208). Section
// helpers: `observer_validate_target` 203, `observer_update_reset` 203, `observer_update_timers` 203,
// `observer_command_finish_arm` 203 (al 29, mk 17), `observer_should_advance` (`if (...) advance = true;`, keeping
// frame 0x1c) 63 (1262 B, 355/355i); all 5 section helpers combined without/with `s2t` 63 / 208, all sections +
// `basis` + `finish_arm` 86 (1262 B, 355/355i, al 42, mk 33), all sections + `vops` + `mode` 221 (1272 B, al 37,
// mk 19). Real helper wrappers cycle only through the mod-8 pointer-load classes without crossing `right.j`'s 512
// block boundary. Body unchanged at 45.
// M3 lane GA r120 (42 compiled untried fast trials + 1 repro across 3 batches with 0x1f0870 (198) and
// 0x1c3770/0x130f60/0x23dda0/0x23dd30/0x23cea0/0x23e400/0x23da00/0x23e340 all MATCH throughout; control 45 at
// 1262/1261 B, +0x5f, al=26, mk=9; body unchanged): on the `203` exact-schedule base (typed input, `real_to_long`,
// `(real)(field_2_3 * 0.33f)`, pointer-taking angle helper, `k -=` split second cross; repro 203 at 1265/1261 B,
// al=19, mk=7): (1) reducing pre-`right` helper symbols toward block 0: macro root-position lookup 208 (al=21, mk=12),
// + inline `local_player_state` 79 (1262 B, emits byte `cmp cl, bl` instead of retail `movsx eax`), + inline `maximum`
// 79, + direct `direction` subtraction 226 (emits `[edi+8]/[edi+0xc]` instead of `[edx+4]/[edx+8]`, same with inline
// `maximum` or without typed input; ternary `local_player_state` 251), without post-multiply cast 72/226, with
// `cross3f_staged` 72, with `function_1f087b` 234; existing `direction_from_angles` on `203` 204 (al=29, mk=17, loads
// angles by value); proving retail calls `local_player_state`, `vector3d_from_points3d`, and a pointer-taking angle
// helper. (2) Alias-safe `if (a == result)` / `if (b == result)` vector guards on Cross 1 / Cross 2 / both / + vsub
// 265 / 358 / 389 / 508 (fr=0x28/0x34: MSVC does not fold stack-vs-pointer alias tests); `__forceinline` template
// flag wrapper still outlines its test method (392 at +0x54; combos 642..648), whereas non-template `__forceinline`
// word/dword flag structs inline cleanly at 203. (3) 6-channel observer mode setter (`switch` or `if/else if`) 203,
// derived-struct `this` update method 203 (combined 203), 6-method class split 205 (al=20, mk=9; + seconds-to-ticks
// 72), bounds-checked datum/node/gamepad wrappers + `if` channel setter 63 (1261 B, mk=13), and combined Blam helper
// stacks 73 / 42 (byte-narrowed `bool` biped test at +0xb5, al=36, mk=18) / 75 / 222 (staged or no-cast), all staying
// below `right.j`'s 512 symbol block boundary. Body unchanged at 45.
// M3 lane 6 r305 (fast screens with 0x1f0870 (198) and 0x1c3770, 0x130f60, 0x23dda0, 0x23dd30, 0x23cea0, 0x23e400,
// 0x23da00 and 0x23e340, all MATCH each run; control 45 at 1262 B, 37 rows apart by a masked line alignment; body
// unchanged). Question: is main's own form one symbol-number state away from retail, as the 203 exact-schedule form
// is? Diagnostics on main's body, unused initialised locals declared after `advance`: 8, 24, 40, 72 and 136 of them
// give 45 each (the same code, 37 rows apart every time). So main's three differences (the first product's right.i
// and right.j colours, the second product's schedule, the else arm's two forward stores) do not move with the
// symbol numbers at all; only the 203 form does, and it stays the lead. Ranking read on main (one ledger): in the
// product block right.i's candidate ranks 144 with 9 references and right.j's 108 with 7, so right.i takes XMM1
// first; retail's second product (k, j, i, each right component copied once and destroyed once) gives the two the
// other order, which main's staged helper cannot produce.
// M3 lane 7 r289 (fast screens with 0x1f0870 (198) and 0x1c3770 (MATCH); control 45 at 1262 B; body unchanged). The
// exact-schedule 203 form rebuilt on today's file: 203 at 1265 B, and a match again with 72 unused initialised locals
// (diagnostic). Question: do calls of an empty inline (what a release build leaves of a debug draw) supply the local
// symbols that state needs? On the 203 form, an empty four-parameter inline called with the position, an axis, a
// length and a colour after the up normalize, 2, 8 and 18 calls: 203 each (the same code), and 24 calls at the
// function's tail 203: the arguments of an empty inline number no symbols, so such calls are not where retail's count
// comes from. Also on the 203 form: the tick length read once into a named local for its three uses 223 (1261 B,
// first difference +0x4: retail reads it from the input at each use); the remaining delay named once for the clamp
// 204 (1261 B, aligned 30 against the form's 19: retail computes the difference in both arms of the clamp).
// M3 lane 14 r215 (fast screen with 0x1f0870 (198) and 0x1c3770, 0x130f60, 0x23dda0, 0x23dd30, 0x23cea0, 0x23e400,
// 0x23da00 and 0x23e340, all MATCH; control 45 at 1262 B, 26 rows apart by a line alignment). Question: does `right`
// as a local of an inline helper (its symbols then numbered at the expansion, after all of this function's own) give
// the symbol state retail's colours need? The two products in a new file-local inline taking (previous up, forward,
// up) with `right` inside 223 (1272 B, 46 rows apart; `__forceinline` the same, with the up normalize moved inside it
// too 223). `right` and the two products in a `{}` block of their own 45 (the same code); a forward pointer local for
// the forward copy and both products 223 (1272 B). A forced-ranking search on this body (10 single decisions) found
// nothing below 45. Body unchanged.
// M3 lane 4 r324 (fast screens with 0x1f0870 (198) and 0x1c3770, 0x130f60, 0x23dda0, 0x23dd30, 0x23cea0, 0x23e400,
// 0x23da00 and 0x23e340, all MATCH; control 45 at 1262 B, aligned 26, masked 12). Ranking read on main: right.k ranks
// 162 (11 references), right.i 144 (9) and right.j 108 (7), so right.i takes XMM1 first. The two extra references
// are the second product's in-place multiply on right.i's last use; retail multiplies right.j in place there (and
// right.k), and only copies right.i, which would rank right.j above right.i. Forms: the second product through
// cross3f_staged (k, j, i) 217 (1270 B), with a forward pointer in the else arm 217; both products staged 221
// (1272 B); the first product through the file's staged helper and the second through cross3f_staged 221 (1272 B); the
// forward pointer in the else arm alone 43 (1262 B, retail's ECX-based j and k stores; 2 under, not kept). Body
// unchanged.
// M3 lane 13 r219 (fast screens with 0x1f0870 (198), 0x1c3770, 0x130f60, 0x23dda0, 0x23dd30, 0x23cea0, 0x23e400,
// 0x23da00 and 0x23e340, all MATCH; control 45 at 1262 B). Forms: a camera-arm forward pointer for the copy and the
// first product only 49; the first product the other way round into a left vector, with the second product as
// function_1f087b(&left, &command->forward, &command->up) 224 (1270 B); the camera test's rounded tick count named in
// a local 45 (same code); the else arm's forward bound by reference 43 (retail's ECX-based j and k stores, like the
// listed pointer; a steering form, match-only); the else-arm pointer for the three stores only, the call still taking
// &command->forward, 43. Body unchanged.
// M3 lane 14 r218 (fast screens with 0x1f0870 (198), 0x1c3770, 0x130f60, 0x23dda0, 0x23dd30, 0x23cea0, 0x23e400,
// 0x23da00 and 0x23e340, all MATCH each run; control 45 at 1262 B). The else arm's forward through a file-local
// pointer-taking direction helper reading the observer (the orbit form of 0x23d790) alone 47 (1264 B); the three
// rounding sites through the existing x87 rounding helper alone 45 (same code); both 47 (1264 B); the up output named
// once for the second product and its normalize 45 (same code); previous_up copied through a typed vector pointer to
// the player state's field 64 (1264 B). Body unchanged.
// M3 lane 14 r219 (fast screens with 0x1f0870 (198), 0x1c3770, 0x130f60, 0x23dda0, 0x23dd30, 0x23cea0, 0x23e400,
// 0x23da00 and 0x23e340, all MATCH each run; control 45 at 1262 B, aligned 26, masked 12). Forms: `right` declared
// ahead of previous_up 45 (same code); previous_up read after the forward copy, just ahead of the first product, 121
// (first +0x2); the player state's address in a named byte pointer for the previous-up read 45 (same code). On the
// else arm through the existing angle helper of the fog file (re-measured 47 at 1264 B): previous_up read after the
// forward copy 123; the byte pointer for the previous-up read 43 (1262 B, aligned 24: the else arm's stores are then
// retail's and only the two products' registers and the second product's schedule remain, the same 43 as the listed
// else-arm forward pointer; match-only). Body unchanged.
// M3 lane 6 r311 (fast screens with 0x1f0870 (198), 0x1c3770, 0x130f60, 0x23dda0, 0x23dd30, 0x23cea0, 0x23e400,
// 0x23da00 and 0x23e340, all MATCH; control 45 at 1262 B). Declaration placement on main's body, to move the function's
// own local numbering ahead of the products: `right` declared at the function's top after `advance` 45, as its first
// local 45; `direction` declared ahead of previous_up 45; the else arm's cosine declared at the top 45; the tail's
// delay bound as one conditional expression 45 (same code each). The existing include/vector_angles.h helper in the
// else arm re-measured 156 (1264 B). Body unchanged.
// M3 lane 11 r230 (fast screens with 0x1f0870 (198), 0x1c3770 and 0x23dda0, MATCH each run; control 45 at 1262 B,
// masked 12). A forced-ranking search (20 single decisions) gives 44 at best (right.i ranked below right.j), so the
// colours are one point and the second product's schedule and the else arm's stores the rest; with the staged second
// product (217, 1270 B) the three right components tie at 108 and none is multiplied in place. Forms: both products
// reading the `direction` local 229; the first product alone from it 43 (1261 B, masked 37: positional only); the else
// arm's distance store after the facing call 62; the else arm's facing written k, i, j 55; the up normalize after the
// field-of-view store 47 (1262 B); function_1f087b's rows computed k, j, i 217 (1270 B, the staged code; 0x1f0870
// stays 198); the else arm through the pointer-taking direction_from_angle_pair of src/unknown_0350e0.cpp on the
// yaw's address 47 (1264 B, the fog helper's code). Body unchanged.
// M3 lane 3 r377 (fast screens with 0x1f0870 (198), 0x1c3770, 0x23dda0 and 0x23dd30, MATCH each run; control 45 at
// 1262 B). Forms: the second product reading the `direction` local 224 (1268 B); the first product through
// function_1f087b with the second still through it 49 (1264 B); the first product through function_1f087b and the
// second through cross3f 222 (1273 B); the else arm's facing products written cosine first 45 (same code); `direction`
// declared ahead of previous_up 45 (same code). Body unchanged.
// AC676: the first cross still exchanges XMM1 and XMM2. With a forward pointer in the angle arm,
// cross_product2d for k and two planar_scale calls for i and j gave 224 on the up vector, 214 on
// the side vector and 230 on both. On up, vector3f_assign 224, both scales before the determinant
// 59 (1261 bytes, first +0x1f4), in-place planar copies 297, horizontal product pairs 232 and
// staged differences 230. The original two crosses remain closest.
// M3 lane 11 r234 (fast with 0x1f0870 (198), 0x1c3770, 0x23dda0 and 0x23dd30, the matched ones MATCH; control 45 at
// 1262 B): the camera block's forward copy as three component assignments 227 (1269 B); the else arm reading yaw and
// pitch through an angles pointer 45 (same code); the else arm's forward built in a local vector and copied 186 (1290 B);
// `right` with a zero initialiser 219 (1261 B); the pitch cosine as `double` 45 (same code). A forced-ranking search
// colouring right.j ahead of right.i gives 38 with the rest of the block unchanged; right.i's two extra references come from
// the shared second product multiplying it in place. Body unchanged.
// M3 lane 1 r240 (fast screens with 0x1f0870 (198), 0x1c3770, 0x23dda0 and 0x23dd30, MATCH each run; control 45 at
// 1262 B). Forms on main: the rounding helper taking the 0.33 seconds and reading the tick rate itself, at all three
// sites, 45 (same code); that with the second product through cross3f_staged 217 (1270 B); that with the else arm's
// forward written through a pointer that is also the facing call's argument 43 (1262 B, the else arm's stores
// retail's; under the bar); `advance` declared just ahead of the player block 342 (1261 B, first +0x2); the target
// typed as the existing object view with its type field read by name 45 (same code). The existing
// include/vector_angles.h helper in the else arm re-measured 156 (the stores go through ECX as retail's, but the
// angles are loaded once where retail reloads each after the store). Diagnostics, restored: 1 to 24 unused
// initialised locals at the top give only three states on main, 45, 49 (1264 B) and 219 (1261 B), with 4, 5, 12 and
// 20 at 219; on the else-arm pointer form 2, 4, 8 and 16 give 47, 219, 43, 43. Body unchanged.
// M3 lane 11 r237 (H2M_FAST with 0x1f0870 (198), 0x1c3770, 0x23dda0 and 0x23dd30, MATCH each run; control 45 at
// 1262 B): the observer's saved point typed as a point3f member, no cast at its two uses, 45 (same code); previous_up
// declared at function scope and assigned in the camera block 45 (same code); the typed saved point with the else arm's
// forward through a pointer that is also the facing call's argument 43 (the listed pointer form's code, under the bar);
// the player's controller index as a typed long member of the file's player view 45 (same code); the typed saved point
// with the typed controller index 45 (same code). Body unchanged.
// @retail 0x23de50
void __stdcall function_23de50(void *state, void *input, s_observer_command *output)
{
	s_observer_state *observer = (s_observer_state *)state;
	s_follow_output_23de50 *command = (s_follow_output_23de50 *)output;
	bool advance = false;
	if (observer->target_unit_index != NONE && !function_badc0(observer->target_unit_index, -1))
		observer->target_unit_index = NONE;
	if (observer->target_unit_index == NONE)
	{
		function_23dda0(observer);
		if (observer->target_unit_index == NONE)
		{
			if (g_4e6948->state == 2)
				function_23dda0(observer);
			else
				observer->target_unit_index = function_23dd30();
		}
	}
	if (observer->target_unit_index != NONE)
	{
		byte *object = (byte *)function_badc0(observer->target_unit_index, -1);
		if (object)
		{
			command->position = object_node_matrix(object_get(observer->target_unit_index), 0)->position;
			if ((1 << object[0xaa]) & 1)
			{
				if ((bool)(((dword)*(word *)(object + 0x348) >> 15) & 1) || observer->reset > 0)
				{
					long maximum = camera_round_23de50((real)g_510c54->field_2_3 * 0.33f);
					if (observer->reset < maximum)
						observer->reset++;
				}
				if (observer->reset == camera_round_23de50((real)g_510c54->field_2_3 * 0.33f))
					*(point3f *)observer->unknown0c = function_16f3a0(observer->local_index)->position;
			}
		}
		else
		{
			observer->reset = 0;
			command->position = observer->position;
		}
	}
	else
		command->position = observer->position;
	if (observer->reset == camera_round_23de50((real)g_510c54->field_2_3 * 0.33f))
	{
		vector3f previous_up = *(vector3f *)((byte *)local_player_state(observer->local_index) + 0x2c);
		vector3f direction;
		vector3d_from_points3d((point3f *)observer->unknown0c, &command->position, &direction);
		command->distance = function_30bf0(&direction);
		command->forward = direction;
		vector3f right;
		cross3f(&previous_up, &command->forward, &right);
		function_1f087b(&command->forward, &right, &command->up);
		function_30bf0(&command->up);
		command->field_of_view = observer->field_of_view;
		command->offset = *g_4687a4;
		command->velocity = *g_4687a4;
		command->flags = 0x19;
		command->timer = 0.f;
	}
	else
	{
		command->distance = observer->distance;
		real cosine = (real)cos(observer->pitch);
		command->forward.i = (real)cos(observer->yaw) * cosine;
		command->forward.j = (real)sin(observer->yaw) * cosine;
		command->forward.k = (real)sin(observer->pitch);
		function_11d090(&command->forward, &command->up);
		command->field_of_view = observer->field_of_view;
		command->offset = *g_4687a4;
		command->velocity = *g_4687a4;
		command->flags = 1;
		command->timer = 0.f > observer->timer ? 0.f : observer->timer;
	}
	command->value94 = 0.f;
	command->modes[0] = 3;
	if (observer->timer == 3.f)
	{
		command->distance = 0.5f;
		command->valuea0 = 0.f;
		command->modes[3] = 3;
	}
	observer->timer -= ((real *)input)[2];
	observer->delay = 0.f > observer->delay - ((real *)input)[2] ? 0.f : observer->delay - ((real *)input)[2];
	if (observer->player_index != NONE)
	{
		s_player *player = PLAYER(g_4e8c24, observer->player_index & 0xffff);
		if (*(long *)((byte *)player + 0x24) != NONE)
		{
			short slot = (short)*(long *)((byte *)player + 0x24);
			if (g_4e61cc[slot])
			{
				s_input_state *gamepad = g_4e61b9 ? &g_4e630c : &g_4e61dc[slot];
				if (gamepad && gamepad->values[0] == 1)
				{
					real delay = 3.f;
					if (g_4e6948->state == 2)
						delay = 15.f;
					if (delay > observer->delay + 1.f)
						advance = true;
				}
			}
		}
	}
	if ((0.f == observer->delay && (!g_510c54->active || !g_510c54->unknown01)) || advance)
		function_23dda0(observer);
	function_172520(output);
}

static inline long next_index(long index, long maximum)
{
	long result = NONE;
	if (index >= 0 && index < maximum)
		result = index + 1;
	return result;
}

// @retail 0x23e400
bool function_23e400(long index)
{
	bool result = false;

	for (long i = 0; i != NONE; i = next_index(i, 3))
	{
		short slot = (short)i;
		if (g_4e61cc[slot])
		{
			s_input_state *state;
			if (g_4e61b9)
				state = &g_4e630c;
			else
				state = &g_4e61dc[slot];
			if (state && state->values[index])
				result = true;
		}
	}
	return result;
}

// @retail 0x23e460
void function_23e460(void)
{
	if (g_485af0)
	{
		real constants[22][4] =
		{
			{ 53.f, 15.f, 0.f, 0.15915494f },
			{ (real)sin(0.f), (real)cos(0.f), 0.f, 0.f },
			{ (real)sin(0.41887903f), (real)cos(0.41887903f), 0.f, 0.f },
			{ (real)sin(0.83775806f), (real)cos(0.83775806f), 0.f, 0.f },
			{ (real)sin(1.2566371f), (real)cos(1.2566371f), 0.f, 0.f },
			{ (real)sin(1.6755161f), (real)cos(1.6755161f), 0.f, 0.f },
			{ (real)sin(2.0943952f), (real)cos(2.0943952f), 0.f, 0.f },
			{ (real)sin(2.5132742f), (real)cos(2.5132742f), 0.f, 0.f },
			{ (real)sin(2.9321532f), (real)cos(2.9321532f), 0.f, 0.f },
			{ (real)sin(3.3510323f), (real)cos(3.3510323f), 0.f, 0.f },
			{ (real)sin(3.7699113f), (real)cos(3.7699113f), 0.f, 0.f },
			{ (real)sin(4.1887903f), (real)cos(4.1887903f), 0.f, 0.f },
			{ (real)sin(4.6076694f), (real)cos(4.6076694f), 0.f, 0.f },
			{ (real)sin(5.0265484f), (real)cos(5.0265484f), 0.f, 0.f },
			{ (real)sin(5.4454274f), (real)cos(5.4454274f), 0.f, 0.f },
			{ (real)sin(5.8643064f), (real)cos(5.8643064f), 0.f, 0.f },
			{ (real)sin(6.2831855f), (real)cos(6.2831855f), 0.f, 0.f },
			{ g_4856c4[0], g_4856c4[3], g_4856c4[6], 0.f },
			{ g_4856c4[1], g_4856c4[4], g_4856c4[7], 0.f },
			{ g_4856c4[2], g_4856c4[5], g_4856c4[8], 0.f },
			{ 1.f, 0.f, 0.99f, 42.f },
			{ 2.f, 3.051851e-05f, 1.f, 42.f }
		};

		for (long i = 1; i < 17; i++)
		{
			long next = (i == 16) ? 1 : i + 1;
			constants[i][2] = constants[next][0] - constants[i][0];
			constants[i][3] = constants[next][1] - constants[i][1];
		}

		D3DDevice_SetVertexShaderConstant(52, constants, 22);
		g_485af0 = 0;
	}
}

/* retail calls it out of line */
__declspec(noinline) void function_23ecd0(void);

// @retail 0x23ecd0
void function_23ecd0(void)
{
	g_470a3c = 1;
	g_470a40 = 2;
	g_470a44 = 3;
	g_470a48 = 4;
	g_470a4c = 5;
	g_470a50 = 6;
	g_470a54 = 7;
	g_470a58 = 8;
}

struct s_shader_cache;
void function_1bbf0(long tag, long first, long second, long third, long fourth, real scale);
void function_1cf50(void);
void function_1c590(s_shader_cache *state, long tag, long index);
void function_1c6b0(void *state);
void __stdcall function_1c710(void *state);
void function_1ccb0(long format);
#define g_43f77a (g_43f408[42])
#if !GAME_BUILD
extern dword g_4b8348;
#endif
byte g_470a2c;
byte g_470a39 = 1;

/* Sets the material pass and matrix constants for an interface draw. */
// @retail 0x23ea80
bool function_23ea80(long tag, transform4x3f const *matrix, long variant, long stage, long pass)
{
	bool result = false;
	dword kind = ((dword *)g_4e3b44)[(short)tag * 4];
	long const *reference;
	if (kind == 0x5052544d || kind == 0x70727433)
		reference = function_137bd0(tag)->function_x947334();
	else
		reference = *(long const **)(g_4e3b44[tag & 0xffff].bytes + 0x24);
	byte *groups = *(byte **)(g_4e3b44[*reference & 0xffff].bytes + 0x5c);
	long first = **(word **)(groups + 4) & 0x1ff;
	long second = (*(word **)(groups + 0xc))[first + stage] & 0x1ff;
	long shader_tag = *(long *)(*(byte **)(groups + 0x14) + (second + pass) * 10 + 4);
	byte *shader = *(byte **)(*(byte **)(g_4e3b44[shader_tag & 0xffff].bytes + 0x20) + 4);
	g_470a2c = 1;
	g_4b8348 = 0;
	D3DDevice_SetRenderState(D3DRS_STIPPLEENABLE, 0);
	real constants[12];
	constants[0] = matrix->forward.i;
	constants[1] = matrix->left.i;
	constants[2] = matrix->up.i;
	constants[3] = matrix->position.x;
	constants[4] = matrix->forward.j;
	constants[5] = matrix->left.j;
	constants[6] = matrix->up.j;
	constants[7] = matrix->position.y;
	constants[8] = matrix->forward.k;
	constants[9] = matrix->left.k;
	constants[10] = matrix->up.k;
	constants[11] = matrix->position.z;
	D3DDevice_SetVertexShaderConstant(78, constants, 3);
	function_1bbf0(tag, 0, stage, pass, 0, 10000.0f);
	function_1cf50();
	long entry = variant + 7;
	long binding_tag = *(long *)(shader + 0x100);
	result = binding_tag != NONE &&
		(dword)entry < *(dword *)(g_4e3b44[binding_tag & 0xffff].bytes + 4) &&
		(dword)(*(long *)(*(byte **)(g_4e3b44[binding_tag & 0xffff].bytes + 8) + entry * 0x1c + 0xc) >> 4) > 0;
	if (result)
	{
		{
			function_1c590((s_shader_cache *)g_51f0f0, binding_tag, entry);
			if (g_470a38 && g_470a39)
				function_1ccb0(43);
			else
			{
				function_1c6b0(g_51f0f0);
				*(byte const **)(g_51f0f0 + 0x8c) = g_43f77a;
				if (*(byte const **)(g_51f0f0 + 0xcc) != g_43f77a)
					g_51f0f0[0x20c] = 1;
				function_1c710(g_51f0f0);
			}
			function_1c710(g_51f0f0);
			function_23e460();
			function_23ecd0();
		}
	}
	return result;
}

static inline void push_vertex_data4f(dword *&push, long slot, real a, real b, real c, real d)
{
	push[0] = D3DPUSH_ENCODE(0x1a00 + slot * 16, 4);
	((real *)push)[1] = a;
	((real *)push)[2] = b;
	((real *)push)[3] = c;
	((real *)push)[4] = d;
	push += 5;
}

static inline void push_vertex_data2f(dword *&push, long slot, real a, real b)
{
	push[0] = D3DPUSH_ENCODE(0x1880 + slot * 8, 2);
	((real *)push)[1] = a;
	((real *)push)[2] = b;
	push += 3;
}

static inline void push_vertex_data4ub(dword *&push, long slot, dword value)
{
	push[0] = D3DPUSH_ENCODE(0x1940 + slot * 4, 1);
	push[1] = value;
	push += 2;
}
static inline void push_begin(dword *&push, dword primitive, dword count)
{
	push[0] = D3DPUSH_ENCODE(D3DPUSH_SET_BEGIN_END, 1);
	push[1] = primitive;
	push[2] = D3DPUSH_ENCODE(D3DPUSH_INLINE_ARRAY, count) | D3DPUSH_NOINCREMENT_FLAG;
	push += 3;
}

static inline void push_end(dword *&push)
{
	push[0] = D3DPUSH_ENCODE(D3DPUSH_SET_BEGIN_END, 1);
	push[1] = 0;
	push += 2;
}

// @retail 0x23ed30
void function_23ed30(point3f *a, point3f *b, real c, real d, dword color, real e, real *f, real *h, real *g)
{
	dword *push;

	if (g_470a38 && function_015d00(&push, 0x2e))
	{
		push_vertex_data4f(push, g_470a3c, b->x, b->y, b->z, 1.f);
		push_vertex_data2f(push, g_470a40, e, 0.f);
		push_vertex_data4f(push, g_470a48, a->x, a->y, a->z, 1.f);
		push_vertex_data2f(push, g_470a4c, c, d);
		push_vertex_data4ub(push, g_470a58, color);
		push_vertex_data4f(push, g_470a44, f[0], f[1], f[2], f[3]);
		push_vertex_data4f(push, g_470a50, g[0], g[1], g[2], g[3]);
		push_vertex_data4f(push, g_470a54, h[0], h[1], h[2], h[3]);
		push_begin(push, 8, 8);
		*push++ = 0;
		*push++ = 0;
		*push++ = 1;
		*push++ = 0;
		*push++ = 0x10001;
		*push++ = 0;
		*push++ = 0x10000;
		*push++ = 0;
		push_end(push);
		D3DDevice_EndPush(push);
	}
}
