// @flags /O2 /arch:SSE /Gr
/* UNKNOWN_1F5560.CPP: small accessors of an actor's movement state */

#include "unknown_11c920.h"
#include "globals.h"
#include "unknown_1e3920.h"
#include "object_tag_definitions.h"
#include "slot_handler.h"
#include "unknown_2626b0.h"
#include "unit_requests.h"
#include "props.h"
#include "unknown_0259d0.h"
#include "unknown_11cc90.h"
#include "unknown_124f90.h"
#include <string.h>
#include <math.h>
#include <float.h>
#include "unknown_26c380.h"
#include "vector2f_products.h"
#include "vector2f_normalize.h"

struct s_slot_entry_list;
struct s_collision_bsp_test_vector_result
{
    real t;
    plane3f const *plane;
    long surface_reference[3];
    byte surface_flags[2];
    short surface_index;
    long leaf_count;
    long leaves[0x100];
};
extern s_slot_entry_list *g_4e0340;
extern vector3f *g_4687bc;
bool function_1de630(dword flags, s_slot_entry_list *bsp, s_collision_bsp_test_vector_result *result,
    real fraction, long count, byte const *mask, point3f const *origin, vector3f const *direction);

// @retail 0x1f5110
bool function_1f5110(long actor_index, point2f const *direction, real distance,
    real vertical_distance, bool *vertical_out, s_path_trace_result *trace)
{
    bool result = false;
    bool vertical = false;
    s_actor_moving *actor = actor_moving_get(actor_index);
    if (!actor->unknown229)
    {
        byte *structure = (byte *)g_4e0348;
        s_pathfinding_data *pathfinding = NULL;
        if (*(long *)(structure + 0xc4) > 0)
            pathfinding = *(s_pathfinding_data **)(structure + 0xc8);
        function_26c180(actor_index);
        vector3f horizontal = { direction->x, direction->y, 0.0f };
        if (pathfinding)
        {
            vector3f local;
            function_210770(actor->location.cluster_index, &horizontal, &local);
            long sector = actor->unknown28c;
            if (!function_26c590(pathfinding, (point3f *)&actor->location, sector,
                NONE, &local, distance, NULL, trace) && ((s_sector_trace_result *)trace)->sector_index != NONE)
            {
                result = true;
                goto done;
            }
        }
        if (vertical_distance > 0.0f)
        {
            point3f origin;
            origin.x = 0.5f * (actor->position.x + *(real volatile *)((byte *)actor + 0x22c));
            origin.y = 0.5f * (actor->position.y + *(real volatile *)((byte *)actor + 0x230));
            origin.z = 0.5f * (actor->position.z + *(real volatile *)((byte *)actor + 0x234));
            horizontal.i = direction->x * distance;
            horizontal.j = direction->y * distance;
            horizontal.k = 0.0f;
            s_collision_bsp_test_vector_result hit;
            s_slot_entry_list *bsp = g_4e0340;
            if (!function_1de630(0x1808c2d, bsp, &hit, FLT_MAX, 0, NULL, &origin, &horizontal))
            {
                result = true;
                vertical = true;
                if (vertical_distance < FLT_MAX)
                {
                    point3f end = { *(real volatile *)&horizontal.i + origin.x, *(real volatile *)&horizontal.j + origin.y, horizontal.k + origin.z };
                    vector3f down = { g_4687bc->i * vertical_distance, g_4687bc->j * vertical_distance, g_4687bc->k * vertical_distance };
                    if (!function_1de630(0x1808c2d, bsp, &hit, FLT_MAX, 0, NULL, &end, &down))
                        result = false;
                }
            }
        }
    }
done:
    if (vertical_out)
        *vertical_out = vertical;
    return result;
}

extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)
// @retail 0x1f5390
bool function_1f5390(point2f const *heading, long actor_index, real distance,
    short *mode, real vertical_distance, bool *vertical_out, s_path_trace_result *trace)
{
    bool local_0 = false;
    short attempts = 1;
    short selected = *mode;
    point2f direction;
    switch (selected)
    {
    case 0:
        direction.x = 0.0f - heading->y;
        direction.y = heading->x;
        break;
    case 1:
        direction.x = heading->y;
        direction.y = 0.0f - heading->x;
        break;
    case 2:
        direction.x = heading->x;
        direction.y = heading->y;
        break;
    case 3:
        direction.x = 0.0f - heading->x;
        direction.y = 0.0f - heading->y;
        break;
    case 4:
        {
            s_actor_moving *actor = actor_moving_get(actor_index);
            attempts = 2;
            if (*(byte *)((byte *)actor + 0x5d0))
            {
                real forward = heading->x;
                _ReadWriteBarrier();
                real side_direction = 0.0f - heading->y;
                real side = *(real *)((byte *)actor + 0x5f0) * forward;
                side += *(real *)((byte *)actor + 0x5ec) * side_direction;
                if (side > 0.5f)
                {
                    selected = 0;
                    direction.x = 0.0f - heading->y;
                    direction.y = heading->x;
                }
                else if (side < -0.5f)
                {
                    selected = 1;
                    direction.x = heading->y;
                    direction.y = 0.0f - heading->x;
                }
                else
                    attempts = 0;
            }
            else
            {
                dword value;
                dword *seed = &g_4e7408->unknown0;
                value = *seed * 0x19660d + 0x3c6ef35f;
                *seed = value;
                if ((value & 0x80000000) > 0)
                {
                    selected = 0;
                    direction.x = 0.0f - heading->y;
                    direction.y = heading->x;
                }
                else
                {
                    selected = 1;
                    direction.x = heading->y;
                    direction.y = 0.0f - heading->x;
                }
            }
        }
        break;
    }
    for (short attempt = 0; attempt < attempts; attempt++, selected ^= 1)
    {
        if (function_1f5110(actor_index, &direction, distance, vertical_distance, vertical_out, trace))
        {
            local_0 = true;
            goto local_1;
        }
        direction.x = 0.0f - direction.x;
        direction.y = 0.0f - direction.y;
    }
local_1:
    *mode = local_0 ? selected : NONE;
    return local_0;
}
#pragma function(_ReadWriteBarrier)

long function_1e4a50(long index);
real function_26f290(short type);

struct s_movement_speed_definition
{
	byte unknown00[0x1a];
	short type;
};

// @retail 0x1f8050
real function_1f8050(long actor_index, bool *fast)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	s_moving_object *object = moving_object_get(actor->unit_index);
	s_movement_speed_definition *definition = (s_movement_speed_definition *)function_1e4a50(actor->tag_index);
	real result = 1.5f;
	if (fast)
		*fast = false;
	if (definition && definition->type > 0)
	{
		short type = definition->type;
		result = function_26f290((type < 6 ? type : 6) - 1);
		if (fast)
			*fast = type >= 7;
	}
	else if (*(byte *)((byte *)object + 0xaa) == 0)
	{
		result = *(real *)(g_4e3b44[object->tag_index & 0xffff].bytes + 0x1f8);
	}
	return result;
}

/* takes the pending facing (+0x622) unless the actor rides a vehicle; the last
   argument goes unused (the link drops it, its caller still computes it) */
// @retail 0x1f5560
bool function_1f5560(long actor_index, vector3f *facing, bool unused)
{
	s_actor_moving *actor = actor_moving_get(actor_index);

	if (actor->unknown26c == NONE && actor->unknown622)
		vector3f_assign(facing, actor->unknown624 * actor->unknown62c, actor->unknown628 * actor->unknown62c, actor->unknown630);
	actor->unknown622 = false;
	return true;
}

// @retail 0x1f9450
void function_1f9450(long actor_index, long value)
{
	s_actor_moving *actor = actor_moving_get(actor_index);

	actor->unknown300 = value;
	actor->unknown304 = g_510c54->field_2_3 * 5;
}

/* asks the actor's unit (unless it rides a vehicle) to play an animation,
   request 0x19, aimed at a target when one is given */
// @retail 0x1f57f0
bool function_1f57f0(long actor_index, long animation, long const *target)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	bool result = false;

	if (actor->unknown26c == NONE)
	{
		s_unit_request request;

		memset(&request, 0, sizeof(request));
		request.type = 0x19;
		request.type19.animation = animation;
		if (target)
		{
			request.type19.target[0] = target[0];
			request.type19.target[1] = target[1];
			request.type19.field_x4d3867 = true;
		}

		switch (animation)
		{
		case 0x9000011:
		case 0x9000012:
		case 0xa000010:
		case 0xa000013:
		case 0xd00002b:
		case 0xe00002a:
			request.type19.mode = 1;
			break;
		default:
			request.type19.mode = 2;
			break;
		}

		result = function_e6900(actor->unit_index, &request);
	}

	return result;
}
/* the parts of the actor's unit that say where it is heading */
struct s_heading_unit
{
	byte unknown000[0x70];
	vector3f forward;
	byte unknown07c[0xaa - 0x7c];
	byte type;
	byte unknown0ab[0x344 - 0xab];
	short unknown344;
	short state_offset;
	byte unknown348[0x3dc - 0x348];
	byte movement_type;
	byte unknown3dd[0x3ec - 0x3dd];
	point3f unknown3ec;
};

struct s_heading_unit_header
{
	byte unknown00[8];
	s_heading_unit *object;
};

/* the actor's unit heading: the animation state it is in, the two values the
   animation state machine reports for it, and the point it is heading for */
struct heading_motion
{
	short animation_state;
	long first;
	long second;
	point3f target;
};

extern vector3f *g_4687bc;
real function_30bf0(vector3f *v);
bool function_10f630(long object_index, long *first, long *second);
point3f *function_210850(s_type_c3b527 const *point, point3f *out);

static inline short heading_unit_get_state(s_heading_unit *unit)
{
	return *(short *)((byte *)unit + unit->state_offset + 0x36);
}

/* where the actor's unit (a biped) is heading: backwards out of its current
   animation, or toward the actor's target point */
// MiniMax H (11-03): the animation state, the two values the state machine reports for it and the
// point it is heading for in one heading_motion record, all four members used; the state stays in a
// word on the stack and the record's frame is retail's. The plain check matches (0).
// MiniMax D (11-01): the state in a plain short local 90 and the same read written out in the
// initialiser 90: the load is zero-extended and the spill stays a dword; no lower score.
// Not kept (MiniMax R, 11-01): the state in a one-element unsigned short array (animation_state[1]) also
// matches (0, plain): an array of one steering the state's word stack home is the same form as the
// one-member struct below (Y201, MiniMax G), so it is reverted; the body stays at 11.
// Not kept (MiniMax G, 10-31): the state in a named one-member struct local matches (0); that is the
// one-member struct steering a stack home that Y201 already found here (held, ruled out).
// score 11 (was 11): the state is loaded with movsx and spilled as a dword;
// retail loads it into cx and keeps it in a word on the stack. Tried: the
// state through function_e70b0's out parameter 124; this helper with an out
// parameter and a short state 90.
// state is sign-extended and spilled as a dword; retail
// loads and spills a word. State 7 first 13; state before movement 86;
// animation first 19; promoted accessor return 11; unsigned accessor 11;
// indexed forward 11; indexed target 11; immutable long state 11.
// Round 34: the existing short-output helper with first/second hoisted, reversed or clustered
// with target 124 each; read-only unit and actor carriers on that form 124 each; cached unit
// index 127; initialized short output 124; initialized short assigned by the return accessor 90.
// @retail 0x1f55e0
bool function_1f55e0(long actor_index, point3f *point, vector3f *direction)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	s_heading_unit *unit = ((s_heading_unit_header *)g_4e0300->data)[actor->unit_index & 0xffff].object;
	bool result = false;

	if (unit->type == 0)
	{
		heading_motion motion;

		motion.animation_state = heading_unit_get_state(unit);

		if (motion.animation_state == 6 || motion.animation_state == 7)
		{
			if (unit->movement_type == 4)
			{
				point3f *position = &unit->unknown3ec;

				if (position)
				{
					*point = *position;
					*direction = *g_4687bc;
				}
			}
		}
		else
		{
			function_10f630(actor->unit_index, &motion.first, &motion.second);
			if (unit->movement_type == 5 || motion.animation_state == 5 || motion.first == 0x50000cb)
			{
				direction->i = unit->forward.i * -1.0f;
				direction->j = unit->forward.j * -1.0f;
				direction->k = unit->forward.k * -1.0f;
				result = true;
			}
			else if (actor->unknown264 && g_510c54->game_time < actor->unknown634)
			{
				function_210850(&actor->unknown638, &motion.target);
				direction->i = motion.target.x - actor->position.x;
				direction->j = motion.target.y - actor->position.y;
				direction->k = motion.target.z - actor->position.z;
				if (function_30bf0(direction) > 0.0f)
				{
					result = true;
				}
			}
		}
	}

	return result;
}
bool __stdcall function_110ab0(long unit_index);

/* asks the actor's unit to move to the point facing the given way (request
   0x25), once it is within half a world unit of it; when asked, only while
   it faces within 45 degrees of its prop */
// The facing is the last parameter: retail's body takes the actor in EAX and the facing in ECX with the
// other three on the stack, and both callers' argument setup (0x1afb30, 0x1b89d0) matches retail only
// with the facing declared last.
// @retail 0x1f4f40
bool function_1f4f40(long actor_index, short unknown, s_type_c3b527 const *point, bool face_prop, vector3f const *facing)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	bool result = false;

	long unit_index = actor->unit_index;
	if (!function_110ab0(unit_index))
	{
		point3f target;
		vector3f offset;

		function_210850(point, &target);
		vector3d_from_points3d(&target, &actor->position, &offset);
		if (!(length_sq3f(&offset) > 0.5f))
		{
			if (face_prop)
			{
				point3f const *prop_position = &function_25d690(prop_ref_get(actor->prop_index))->position;
				vector3f direction;

				vector3d_from_points3d(&actor->position, prop_position, &direction);
				direction.k = 0.0f;
				if (!(function_30bf0(&direction) > 0.0f) || dot3f(facing, &direction) < 0.70710677f)
					goto done;
			}

			{
				s_unit_request request;

				request.type = 0x25;
				request.type25.point = target;
				request.type25.facing = *facing;
				request.type25.unknown1c = unknown;
				result = function_e6900(actor->unit_index, &request);
			}
		}
	}

done:
	return result;
}

bool function_2105b0(short output_index, vector3f const *vector, vector3f *out);

static inline real heading_distance3d(point3f const *a, point3f const *b)
{
	vector3f v;

	v.i = b->x - a->x;
	v.j = b->y - a->y;
	v.k = b->z - a->z;
	return (real)sqrt(v.k * v.k + v.j * v.j + v.i * v.i);
}

/* while the actor's target point (+0x638) is fresh: faces it, and once
   within half a world unit of it asks the unit to stop there (request 0x2d) */
// @retail 0x1f58c0
bool function_1f58c0(long actor_index, vector3f *facing, short *unknown)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	bool result = false;

	long unit_index = actor->unit_index;
	if (!function_110ab0(unit_index) && g_510c54->game_time < actor->unknown634)
	{
		point3f target;
		vector3f direction;

		result = true;
		function_210850(&actor->unknown638, &target);
		vector3d_from_points3d(&actor->position, &target, &direction);
		if (function_30bf0(&direction) > 0.0f)
		{
			*facing = direction;
			*unknown = 0;
			actor->unknown6d1 = false;
		}

		if (heading_distance3d(&actor->position, &target) < 0.5f)
		{
			s_unit_request request;

			request.type = 0x2d;
			request.type2d.unknown4 = 2;
			request.type2d.point = target;
			if (!function_2105b0(actor->unknown638.output_index, &actor->unknown648, &request.type2d.vector))
				request.type2d.vector = actor->unknown648;
			if (function_e6900(actor->unit_index, &request))
				actor->unknown634 = NONE;
		}
	}

	return result;
}

bool function_e7020(long unit_index, bool *alternate, long name);
bool function_10f340(long unit_index, long mode, long set);
bool function_10f9b0(long unit_index, long mode, long set, long lookup_flags, transform4x3f *matrix, bool any_weapon);

// score 5 (was 5): retail reads the argument of the callee into EDX before it
// reads the field into EDI; here the field is read first. The registers the
// callee takes are its own choice, and function_e7020 in src/unknown_0a76b0.cpp
// is far from retail.
// @retail 0x1f57a0
bool function_1f57a0(long actor_index, long name)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	bool result = false;
	/* Retail keeps the animation name in its argument slot. */
	long const *name_reference = &name;

	if (actor->unknown26c == NONE)
	{
		bool alternate;
		result = function_e7020(actor->unit_index, &alternate, *name_reference);
	}
	return result;
}

// @retail 0x1f5a60
real function_1f5a60(long unit_index)
{
	real result = 0.92f;
	transform4x3f matrix;

	if (function_10f9b0(unit_index, 0x50000cb, 0x60000cd, 3, &matrix, false))
		result = 0.0f - matrix.position.z;
	return result;
}

// @retail 0x1f5ef0
bool function_1f5ef0(long actor_index, long mode)
{
	bool result = false;
	s_actor_moving *actor = actor_moving_get(actor_index);

	if (actor->unit_index != NONE)
		result = function_10f340(actor->unit_index, mode, 0x400000c);
	return result;
}

/* Chooses the unit animation mode from the actor's requested mode and state. */
// @retail 0x1f5f30
long function_1f5f30(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	long result;

	if (actor->unknown450 != NONE)
		result = actor->unknown450;
	else
	{
		result = 0x6000086;
		if (actor->unknown44b[1])
			result = 0x7000039;
		else if (actor->unknown44b[0])
			result = 0x4000089;
		else if (actor->unknown225 &&
			(*(long *)((byte *)actor + 0x7fc) == 0x700002c || function_1f5ef0(actor_index, 0x700002c)))
			result = 0x700002c;
		else
		{
			switch (actor->unknown084)
			{
			case 1: result = 0x6000084; break;
			case 2: break;
			case 3: result = 0x6000085; break;
			case 4: result = 0x6000086; break;
			case 5: result = 0x4000089; break;
			}
		}
	}
	if (result == 0x4000089 && !actor->unknown5d0 && actor->unknown024 != 1 && team_is_enemy(actor->unknown024, 1))
		result = 0x6000086;
	return result;
}

struct s_actor_move_request
{
	bool active;
	byte unknown01[3];
	s_path_point target;
	long target_index;
	real distance;
	s_path_point start;
	bool flag2c;
	bool flag2d;
	bool flag2e;
	byte unknown2f;
	short mode;
	short value32;
	long next_index;
	short value38;
	byte unknown3a[2];
	s_path_point next_target;
	byte unknown4c[0xa0 - 0x4c];
	long valuea0;
	short valuea4;
	byte unknowna6[0xc4 - 0xa6];
};

struct s_actor_move_target
{
	s_path_point point;
	long unknown10;
	long index;
};

/* Seeds a movement request from an actor location and a valid target. */
// @retail 0x1f9490
bool function_1f9490(long actor_index, s_reference reference, s_actor_move_request *request)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	s_actor_move_target *target = (s_actor_move_target *)function_262b40(reference);
	bool result = false;

	if (target)
	{
		function_26c180(actor_index);
		memset(request, 0, sizeof(*request));
		request->start = actor->location;
		request->target = target->point;
		request->target_index = target->index;
		request->distance = 0.0f;
		request->flag2c = true;
		request->flag2d = true;
		request->flag2e = false;
		request->value32 = 0;
		request->value38 = NONE;
		request->next_target = target->point;
		request->next_index = target->index;
		request->mode = 6;
		request->valuea0 = NONE;
		request->valuea4 = NONE;
		request->active = true;
		result = true;
	}
	return result;
}

struct s_1f9762
{
	byte field_0[0x1c];
	byte field_1c[0x11];
	char field_2d;
	char field_2e;
	byte field_2f;
	s_actor_point_entry field_30[4];
};

// MiniMax B (11-18): later still, ~170 spellings tried in total: VC7 gives EDX to whichever operand of the
// entry test carries the plus or minus one, so every spelling that increments the index (`index + 1 >=
// count`, the same with the index or the count in an int, long, short or char local, the increment folded
// into the local's initialiser, the test negated, both sides widened, either side cast to char or short,
// and the same test with an addend on each side) puts the index+1 in EDX and the count in EAX and so
// changes the load order as well (4 to 6). The one spelling that reproduces retail's entry test exactly
// (`inc eax; cmp eax, edx; setge al`, the count in EDX and the index+1 in EAX) reads the count through a
// function-scope path pointer at actor+0x50c: `actor->unknown53a + 1 >= path->field_2d` scores 2, because
// the second dot product's i term then takes the direction as multiplicand where retail takes the point;
// with the index read through the path as well (`path->field_2e + 1 >= path->field_2d`) the whole float
// block re-rotates (the j and k terms swap, score 10), and the path declared before the definition line
// scores 10 too. That i term does not move under the helper's argument order, under a named local for
// either pointer or under the two dot products in locals (2, 4), so the committed body (score 1) stands.
// MiniMax B (11-18): later still, ~140 spellings tried in total: the path-pointer entry test and the two
// dot products cannot both be right at once. With the path-pointer test `path->field_2e + 1 >=
// path->field_2d` and the current point still read through the actor (`unknown53c[unknown53a]`), retail's
// `inc eax` comes out but the whole float block re-rotates (the j and k terms swap, score 10); with the
// current point read through the path the float block keeps retail's shape and only the second dot
// product's i term flips (score 2). The second dot product's i term is invariant under the helper's
// argument order (`dot3f(point, direction)` and `dot3f(direction, point)` compile the same), under a
// named local for the input pointer and under `&point->n[0]`, so it is an allocator tie; the committed
// body (score 1) stands.
// MiniMax B (11-18): later, ~80 more spellings tried: a function-scope `s_1f9762 *path` (count, index and
// entries all read through actor+0x50c) with the entry test written `path->field_2e + 1 >= path->field_2d`
// reproduces retail's `inc eax`/`cmp eax, edx`/`setge al` exactly, but the second dot product's i term then
// takes the direction as multiplicand where retail takes the point (score 2, worse than the committed 1).
// A 16-way grid over arm/previous/approach/projection read through the path or the actor's own fields
// (`unknown53c`, `unknown539`, `unknown53a`) scores 2 at best and always differs in the same two
// instructions (`movss xmm2, [eax]`/`mulss xmm2, [ecx]` against retail's `movss xmm2, [ecx]`/
// `mulss xmm2, [eax]`); the `arm=actor` rows score 17-39 because retail folds the path base into
// `esi + 0x50c` (`lea eax, [ecx + esi + 0x50c]`) and the actor form loses that base. The i-term operand
// choice is an allocator tie that source-level reordering, named pointer locals and helper argument
// swaps do not move, so the body stands.
// MiniMax B (11-18): score 1 (unchanged): the entry test is the only difference (`dec edx` where retail has
// `inc eax`; every other byte agrees). Tried here (~30 spellings of that one test): `count <= index + 1` (4)
// and `count - 1 <= index` (3) put the count in EDX and the index in EAX exactly as retail does, but the
// adjustment then lands on the EDX side and the condition comes out setle; `index + 1 >= count` (4) and the same
// with the index or the count held in int/long/short/char locals, the increment folded into the local's
// initialiser, a pre-increment local and `index++` (6 each) hoist the index load ahead of the definition chain
// and fuse the increment into EDX (`inc edx; cmp edx, eax`), so the load order changes as well; the baseline
// (`index >= count - 1`) keeps retail's load order but decrements the count instead of incrementing the index.
// No spelling found puts the incremented index in EAX against the count in EDX, so the body stands.
// MiniMax A (11-18): score 1 (was 4): the entry test is written `index >= count - 1` (the same test as
// `index + 1 >= count`), which loads the count into EDX and the index into EAX as retail does; left: the
// test ends in `dec edx` where retail has `inc eax` (the count is decremented, the index is not).
// A function-scope path pointer (count, index and entries read through the path at actor+0x50c)
// makes the entry test load the count first and gives retail's `inc eax`/`cmp eax, edx` exactly, but the
// dot products then differ (score 2: the second dot's i term takes the direction as multiplicand) and the
// previous point still reads the actor's own fields; the projection's point read through the path gives 2,
// through the actor's own field with the path pointer live gives 10.
// Writing the test the other way round (`index + 1 >= count`, `count <= index + 1`, the same test negated and
// the same test with both sides widened) all measure 4: the increment moves to EDX with the index and the count
// takes EAX, so the compare and the load order change as well. The body stands.
// MiniMax A (11-19): score 1 (unchanged): the entry test reads the count through a function-scope path pointer at
// actor+0x50c (`actor->unknown53a + 1 >= path->field_2d`) and then reproduces retail's `inc eax`/`cmp eax, edx`/
// `setge al` byte for byte, leaving only the second dot product's i term taking the direction as multiplicand
// where retail takes the point (score 2). That multiply's operand order does not move under the helper's
// argument order, a subtract-assignment form, a named local for the input pointer, the current point read
// through the path or through the actor's own field, or the first dot's argument order; reading the index
// through the path instead rotates the whole float block (score 10). The committed body (score 1) stands.
// MiniMax D (11-19): no new form, no lower score (1): retail's `inc eax` needs the index in EAX and the count
// in EDX, and every spelling that increments the index puts it in EDX instead (`index + 1 >= count` 4, the same
// test as `count <= index + 1` 4 with `setle al`, the count and the index each through a one-use local 6 and 6,
// and the count through a one-use local minus one 3 which also rotates the two dot products), while every
// spelling that keeps the index in EAX decrements the count instead; the committed body (score 1) stands.
// MiniMax B (11-20): no new form, no lower score (1): the entry test is still the only difference (`dec edx` where retail has `inc eax`); this round's spellings of it - `index + 1 >= count` 4, `count <= index + 1` 4, `index + 1 > count - 1` 131, the same with one side widened 4, the count or the index through a one-use local 6 each and the same with a long local 6 - all leave the increment in EDX, and the permuter (34 tries) found nothing below the baseline.
// MiniMax I (11-20): no new form, no lower score (1): the entry test is still the only difference - this build decrements the count where retail increments the index; the path-pointer spelling that matches retail's entry test flips the second dot product's i term (score 2).
// MiniMax A (11-20): matches (0): the entry test compares the current index plus one against the path count through named locals, and the second dot product takes the origin point through a named local; retail's `inc eax`/`cmp eax, edx`/`setge al` and both dot products' operand orders now agree.
// score 4 (was 10): Frame and extent match. The entry swaps the homes of the path count and current index.
// The path block is read through the actor's own fields except in the not-last arm, which
// takes a pointer to it for the segment (the shape retail's 0x2967b0 shows: +0x50c-based segment points, direct
// count/index reads); left: the entry test loads the index before the count.
// Before that, 10 (was 12): the first dot product takes the projection vector first; left: the two dot
// products evaluate their j and k terms in opposite orders (ours j,k / k,j; retail k,j / j,k) and the
// second dot's i term keeps the projection vector in the register where retail has the point.
// Round 103: on the projection index read through the actor, a second projection pointer, input pointer,
// projection or input reference, direct comparison and subtract-assignment 2 each; current dot named first 4;
// input dot named first 2; input dot alone named 4; two-component input product 14. Original body restored.
// MiniMax G (10-31): the first dot written out by hand (i term projection-first, j and k terms
// point-first, an order the helper cannot express) 7: an existing helper's body by hand, kept only
// with a match; both dots projection-first 10 (same code).
// Earlier 12: layout, frame and code now as retail; left: both dot products evaluate their
// Frame and block layout agree; dot-product term/operand order remains.
// Earlier: layout, frame and code now as retail; left: both dot products evaluate their
// y and z terms in swapped order with each x term's operands swapped (ours y,z / z,y; retail z,y /
// y,z), a value-numbering tie that flips with the CSE sharing of the current-point address.
// Earlier state: approach as its own statement after the arms (no gotos), struct copy of the
// direction and `remaining <` on the left give retail's length and code (frame 0x1c and entry
// agree); left: retail lays the previous-point false arm and the approach call after the first
// return (a jump-threaded copy) with the last-path projection falling into the shared test; ours
// keeps them between the last arm (which jumps to the projection) and the projection. Tried:
// direction-first dots 67/67; `direction_valid && !last` 191 (also with the last arm's tests
// swapped or nested, or `&& !projection_direction`: the approach moves after the first return as
// retail does but the projection pointer stays in edi and the actor index in ecx); nested
// `direction_valid` then `!last` 198; `!last` then `direction_valid` nesting 67; per-path
// projections 320; the approach inside the not-last arm under its direction test 104;
// `!projection_direction &&` first 67; the last arm's `actor->unknown4d4 && direction_valid` 69
// and nested 67; permuter 56 tries, best 67. Normal admission first 111; admitted last result
// 125; combined forced/last result 208; path-defined validity 131; true-default validity 135;
// path-defined reached 149; path-defined projection 67; admitted last with complete validity
// 149; separate approach body: first/last/both normalized-result assignments 111/105/116; entry
// valid default 127; long validity/last/both 161/161/173; conditional last projection 67;
// reached word/native 110/111; short validity/last/both 163/164/178; direction-publication-first
// 67; publication-first with word reached 110; readonly actor/path receivers 67 (fast).
// Round 11: the previous point as if/else 67 (same code), as a default plus `if` 115 (623
// bytes); the last arm written before the not-last arm (`else if (last)`) 105; the approach
// after the direction test inside the not-last arm 104; `!reached &&` on the projection test 67.
// A compile-only layout screen moved the approach block with none of ~10 forms.
// Selected projection by value across four three-vector lexical orders, last/validity-first guards
// 133/264 in every order; extra vector storage grows the frame and does not recover native tails.
// Round 16: the approach call written in each arm of the previous-point choice 114 (arms swapped
// 118, the magnitude test in each arm too 114); `!last` then `direction_valid` nested 67; the
// reverse nesting 191; the approach inside the not-last arm under or after its direction test
// 104/104; the projection as a forced-inline test called from both paths 320 (not cross-jumped).
// Compile-only screens (~70 forms): the previous-point false arm and the approach call are
// compiler-made copies; a `direction_valid`-first approach test appends them before the final
// exit block as retail does, but the reached path then keeps a runtime projection test (pointer
// live from entry); a `last`-first test threads every path and keeps the copies in place.
// `!reached` or `!projection_direction` guards, the last arm's test as `<=` or nested, and the
// last arm written first change neither.
// Boolean result/home role names in four lexical orders 67/67/67/67; each with a shared
// output predicate used for both validity and vector publication 83/83/83/83 (616 bytes).
// Round 82: the unknown456 arm without its `direction_valid = false` 127 (retail keeps that store);
// an explicit `else direction_valid = false` in the not-last arm 111; validity assigned in every arm
// with no initializer 128; the projection test as one condition without `remaining` 67; the
// reached test inverted (`<= distance` arm first) 88; the output if/else inverted 67.
// Round 9: a bool `project` flag beside the pointer 67, with `direction_valid && !last` 152; the
// projection as an inline predicate on each path 320; the previous point picked inside the valid
// branch of the not-last arm 108; `if (!reached && direction_valid && unknown4d4)` in place of the
// last arm's else-if 67; `projection_direction = mag > 0.0f ? &approach : NULL;` 67. Compile-only
// screens: VC lays blocks out as fall-through runs in IL order, so retail's projection must be the
// IL successor of the last arm's pointer store, with the approach (false arm, join and call) placed
// just before the final return block, where VC puts blocks it creates late; no form moved it there
// with the pointer in EAX.
// Round 11 (lane 15): `bool use_approach = !last && direction_valid;` 67 (same code); the approach
// inside the not-last arm's valid branch with a ternary reversed, if/else or nested `if
// (direction_valid)` 104/104/104, with a default plus `if` 111. Compile-only: only `direction_valid
// && !last` (listed) moves the approach after the first return, and it keeps the pointer in EDI.
// Round 444: caller ordinary-inline difference/normalizer/query boundaries, seven
// subsets 67 each; all with direction-valid-first guard 191. All declarations and
// the complete body restored; native approach placement remains.
// Round 38 (lane 1): kept 12: the last arm keeps only the distance test and its pointer choice moves
// to `else if (!reached && direction_valid && unknown4d4)` after an `if (!last) { if (direction_valid)
// { approach } }` (VC pulls the projection/return chain up behind the last arm only when the
// approach's store is not the projection's IL predecessor). On that graph: the actor's own path
// fields with a typed 0x528 start 23 (loses the +0x50c base); the previous point or the projection
// index read through the actor's own fields beside `path` 4/4 (mixed views), with `dot3f(direction,
// point)` first 2/2, with the other argument orders 4/2, with both mixes 10; compile-only screens
// (~150 forms: else-if condition orders, declaration positions, names, previous-point if/else or
// two calls, the path-records layout at +0x50c, a typed 0x4d8 vector, operand orders, a one-use
// current-point pointer in the projection) keep y,z.
// Round 14 (lane 2; fast, aligned in brackets, 30 at the start): only the first dot direction first
// 67 [28] (retail's i product is direction first in the first dot, point first in the second; ours
// the reverse); only the second 67 [30]; `last` as `field_2d <= field_2e + 1` 69; the previous-point
// ternary with its arms reversed 92, with the first dot swapped 92; diagnostics, one-caller helpers
// (not keepable): the previous point as a forceinline accessor 67 [28], the approach computation
// as a forceinline helper returning whether it has length 67 [36].
// Round 101 (lane 8; exact one-link LTCG harness, fast-confirmed): the first dot's arguments
// reversed 10, the `next` local dropped 10, the projection as one condition 10 (each fixes only the
// first dot's x-term); field_1c typed as the point record x `next` x remaining/one condition/two
// named dots x both argument orders x `previous` local, 96 forms 10-12; the point's dot named first
// 12 (canonicalised); `field_2e >= field_2d - 1` 13, `field_2d <= field_2e + 1` 14, `field_2e >= 1`
// 14; path-point or current-point accessors 10-12; char/long/short index locals in the approach
// 12/45/8 (short flips y/z but loads a word, 19 fast), in the direction arm 137-140; renames 12; the
// projection as an inline helper in all parameter and argument orders 10. Diagnostic: the path read
// through an embedded member at the projection only, first dot reversed, 2 (a mixed read); the second
// dot's x-term never moved in 12 forms on that graph.
// Round 456: Native persistent path reference on recovered block graph, readonly path, actual point value at projection and first-dot operand graphs:
// 12/10/108/108/12/10/108/108. Original executable body and supporting declarations restored.
// Round 116 (m3 lane 10, fast unless marked; a compile-only screen reproduces the dot orders): the y/z order of both dots
// follows how the current point's address is formed: with only the projection's point read as
// `actor->unknown53c[actor->unknown53a]` beside main's `path` 2 (not kept: a mix of the two views in one scope) both
// dots take retail's y/z order. With no `path` local at all
// (actor fields everywhere) all three x/y/z orders are retail's, but the not-last arm loses retail's +0x50c base; that
// arm with its own arm-scoped `path` (as 0x2967b0's segment pointer) and actor fields elsewhere 4 (kept; left: the entry
// loads the index before the count). Computing a function-scope `path` before the entry test gives retail's count-first
// loads and flips the second dot's x term (2); computing it after the test keeps the x term and loads the index first
// (4); declared early but assigned after the locals 4, assigned just before the test 2. On the arm-scoped form: the
// test as `count <= index + 1` 4, `1 + index >= count` 4, either field through the +0x50c cast 4/4, through a block
// or an inline helper taking the block 6/6/6 (helper inline or forceinline), the test before the definition read 143.
// On the kept form or the function-scope-path form: the 32 combinations of `path` or actor fields at the entry test and
// the approach's three reads (ten at 2, all the same pair); the locals in five other orders 2 each (with the
// projection pointer before `path` the first dot's x term flips instead); `path` renamed route/actor_path/zpath/
// a_path/segment 2 each; `path` as the address of the +0x50c flag 2; the second dot's arguments swapped or
// non-const 2/2/2; the first dot named 2, the second named 4, both 4, the sum negated 37; a const current point 2;
// a non-const projection pointer 2; the three vector locals in all six orders 2; actor fields in the arm too 21.
// Lane N round 411 (fast control 4).
// Count before tag 6.
// Count after tag 6.
// Final ordinal test 1 (NOT kept: three-point gain with a decrement still differing).
// Points remaining test 135.
// Not before final 4.
// Count then successor 6.
// Final ordinal local 3 (NOT kept: one-point gain with count decrement and a dot operand order still differing).
// Count byte before tag 6.
// Object cull radius 4 (kept after plain check).
// Count branch result 4.
// Count first complement 4.
// Narrow next ordinal 29.
// Both end ordinals 131.
// Next ordinal increment 6.
// Reversed final ordinal 3 (NOT kept: one-point gain without a match).
// Typed tag final ordinal 1 (NOT kept: three-point gain with a decrement still differing).
// Terminal fields before tag 6.
// Referenced count field 6.
// Can advance result 107.
// tag index before count 6; tag index before count and successor 4; last between tag index and table
// 143; object header tag lookup 4; object receiver before count 6; scoped count and successor 6; count
// and prefix successor 6; index via point bound 18. NOT kept because the forms tie or raise the score.
// Tag entry pointer/reference across terminal test 143/143; table base local 6;
// entry pointer/reference with count before definition 6/6; table base then count 6; explicit
// successor/terminal result arms 4; named available successor 200. NOT kept: the count and index
// sign extensions, increment and compare still use the opposite registers.
// @retail 0x1f9760
bool function_1f9760(long actor_index, long object_index, point3f const *point, real distance,
	bool *last_out, bool *direction_valid_out, vector3f *direction_out)
{
	bool reached = false;
	s_actor_view *actor = actor_get(actor_index);
	s_object_definition const *definition = (s_object_definition const *)g_4e3b44[moving_object_get(object_index)->tag_index & 0xffff].bytes;
	s_1f9762 *path = (s_1f9762 *)((byte *)actor + 0x50c);
	char count = actor->unknown539;
	char index = actor->unknown53a;
	bool last = index + 1 >= count;
	bool direction_valid = false;
	vector3f direction;
	vector3f approach;
	vector3f const *projection_direction = NULL;
	if (actor->unknown456)
	{
		direction_valid = false;
		last = true;
	}
	else if (!last)
	{
		s_type_c3b527 *next = &path->field_30[path->field_2e + 1].point;
		function_210be0(&path->field_30[path->field_2e].point, next, &direction);
		if (function_30bf0(&direction) > 0.0001f)
			direction_valid = true;
	}
	else
	{
		if (actor->unknown4d5 || actor->unknown4d4)
		{
			direction = *(vector3f *)((byte *)actor + 0x4d8);
			if (function_30bf0(&direction) != 0.0f)
				direction_valid = true;
		}
		if (function_1e3920(actor_index) > distance)
			reached = true;
	}
	if (!last)
	{
		if (direction_valid)
		{
			s_type_c3b527 *previous = actor->unknown53a > 0 ? &actor->unknown53c[actor->unknown53a - 1].point : (s_type_c3b527 *)actor->unknown528;
			function_210be0(previous, &actor->unknown53c[actor->unknown53a].point, &approach);
			if (function_30bf0(&approach) > 0.0f)
				projection_direction = &approach;
		}
	}
	else if (!reached && direction_valid && actor->unknown4d4)
		projection_direction = &direction;
	if (projection_direction)
	{
		vector3f const *origin = (vector3f const *)point;
		real remaining = dot3f(projection_direction, (vector3f *)&actor->unknown53c[actor->unknown53a].point.point) - dot3f(origin, projection_direction);
		if (remaining < definition->cull_radius * 1.2f)
			reached = true;
	}
	*last_out = last;
	if (last && !actor->unknown4d5)
		*direction_valid_out = false;
	else
	{
		*direction_valid_out = direction_valid;
		*direction_out = direction;
	}
	return reached;
}

bool function_fa1a0(real speed, real gravity_scale, point3f const *origin, point3f const *target,
	real *minimum_speed, real const *time_scale, real const *forced_speed, bool high_arc, vector3f *direction,
	real *speed_out, real *time_out, real *distance, real *vertical_speed, real *horizontal_speed);

// @retail 0x1f8100
bool function_1f8100(long actor_index, point3f const *origin, point3f const *target)
{
	bool fast;
	real speed = function_1f8050(actor_index, &fast);
	if (fast)
		return true;
	vector3f direction;
	return function_fa1a0(speed, 1.0f, origin, target, NULL, NULL, NULL, false, &direction,
		NULL, NULL, NULL, NULL, NULL);
}

real normalize2d(point2f *v);

/* tries to launch the actor at a point on a ballistic arc: the trajectory at the given speed, then (when
   forced, or when the speed allows it) again at just above the minimum speed the first query reported. A
   unit in action state 5 gets the launch as a unit request; any other unit, unless the first movement
   type was chosen or the base speed already covers it, has the launch speeds and a planar facing stored
   on the actor. Retail inlines this into 0x1f8160 with its own result and exits: the caller's validity
   flag takes the returned value, which is why its invalid exit returns the flag itself, and the minimum
   is the caller's local (cleared at its entry), so it comes in by address. */
static __forceinline bool actor_try_ballistic_launch(s_actor_view *actor, point3f const *target, real speed, bool force,
    bool first_type, real *minimum)
{
    vector3f direction;
    real vertical;
    real horizontal;
    real chosen_speed = speed;
    bool result = function_fa1a0(speed, 1.0f, &actor->position, target, minimum, NULL, NULL, true,
        &direction, NULL, NULL, NULL, &vertical, &horizontal);
    if (force || speed * 1.25f > *minimum)
    {
        real retry_speed = *minimum + 0.03f;
        real retry_vertical;
        real retry_horizontal;
        if (function_fa1a0(retry_speed, 1.0f, &actor->position, target, minimum, NULL, NULL, true,
            &direction, NULL, NULL, NULL, &retry_vertical, &retry_horizontal))
        {
            result = true;
            horizontal = retry_horizontal;
            vertical = retry_vertical;
            chosen_speed = retry_speed;
        }
    }
    if (result)
    {
        byte *unit = (byte *)object_get(actor->unknown018);
        if (*(short *)(unit + *(short *)(unit + 0x346) + 0x36) == 5)
        {
            s_unit_request request;
            request.type = 0x2e;
            *(point3f *)((byte *)&request + 4) = *target;
            return function_e6900(actor->unknown018, &request);
        }
        if (!first_type)
        {
            real base_speed = 0.0f;
            byte *globals = (byte *)g_4e034c;
            if (globals && *(long *)(globals + 0xc8) > 0)
                base_speed = *(real *)(*(byte **)(globals + 0xcc) + 0x80);
            if (base_speed * 1.2f >= chosen_speed)
                return result;
            actor->unknown464 = true;
            actor->unknown466 = true;
            *(real *)((byte *)actor + 0x470) = horizontal;
            *(real *)((byte *)actor + 0x474) = vertical > 1.2f ? vertical : 1.2f;
            direction.k = 0.0f;
            if (normalize2d((point2f *)&direction) > 0.0f)
            {
                *(point2f *)((byte *)actor + 0x468) = *(point2f *)&direction;
            }
            else
            {
                vector3f facing = actor->unknown290;
                if (facing.k != 0.0f)
                {
                    facing.k = 0.0f;
                    if (normalize2d((point2f *)&facing) <= 0.0f)
                        facing = *g_4687a8;
                }
                *(point2f *)((byte *)actor + 0x468) = *(point2f *)&facing;
            }
            return result;
        }
    }
    return result;
}

// @retail 0x1f8160
bool function_1f8160(long actor_index, signed char const *types, point3f const *target, bool force)
{
    s_actor_view *actor = actor_get(actor_index);
    real minimum = 0.0f;
    bool fast = false;
    bool valid = false;
    bool first_type = false;
    real speed = function_1f8050(actor_index, &fast);
    if (!types)
        valid = true;
    else
    {
        s_movement_speed_definition *definition = (s_movement_speed_definition *)function_1e4a50(actor->unknown054);
        if (definition)
        {
            short selected_type = (definition->type < 6 ? definition->type : 6) - 1;
            if (force)
            {
                if ((short)(((1 << (selected_type + 1)) - 1) | *types))
                {
                    first_type = (*types & 1) != 0;
                    valid = true;
                }
            }
            else
            {
                for (short i = 0; i < 6; i++)
                {
                    if (*types & (1 << i))
                    {
                        if (i <= selected_type)
                            selected_type = i;
                        real selected_speed = 0.0f;
                        byte *globals = (byte *)g_4e034c;
                        if (selected_type >= 0 && selected_type < 6 && globals && *(long *)(globals + 0xc8) > 0)
                            selected_speed = *(real *)(*(byte **)(globals + 0xcc) + 0x80 + selected_type * 4);
                        speed = selected_speed;
                        first_type = i == 0;
                        valid = true;
                        break;
                    }
                }
            }
        }
    }
    if (fast)
        force = true;
    if (valid)
        valid = actor_try_ballistic_launch(actor, target, speed, force, first_type, &minimum);
    return valid;
}

long function_1fa7f0(void);
void function_b9fc0(long object_index, vector3f *forward, vector3f *up);
real function_210ac0(s_type_c3b527 const *a, point3f const *b);
bool function_1f8660(long actor_index);

// @retail 0x1f5ab0
void __stdcall function_1f5ab0(long actor_index, vector3f const *input, vector3f *facing_out,
    short *type_out, vector3f *movement_out, bool *blocked)
{
    byte *actor = (byte *)actor_get(actor_index);
    real distance = 3.402823466e38f;
    byte *entry = NULL;
    byte *surface = NULL;
    vector3f movement;
    vector3f facing = *(vector3f *)(actor + 0x290);
    movement = *g_4687a4;
    actor[0x6d1] = false;
    point3f position = *(point3f *)(actor + 0x238);
    if (*(long *)(actor + 0x18) != NONE)
    {
        byte *unit = (byte *)object_get(*(long *)(actor + 0x18));
        position.z = *(real *)(unit + *(short *)(unit + 0x116) + 0x30);
    }
    long const &unit_index = *(long *)(actor + 0x18);
    if (actor[0x5d0] && !actor[0x5d2] && *(signed char *)(actor + 0x53a) >= 0 && *(signed char *)(actor + 0x53a) < *(signed char *)(actor + 0x539))
    {
        if (function_1f8660(actor_index))
        {
            entry = actor + 0x53c + *(signed char *)(actor + 0x53a) * 0x1c;
            long surface_index = *(short *)(entry + 8);
            if (surface_index != NONE)
                surface = *(byte **)((byte *)function_1fa7f0() + 0x3c) + surface_index * 0x14;
            distance = function_210ac0((s_type_c3b527 *)(entry + 0xc), &position);
        }
        vector3f direction = *input;
        if (function_30bf0(&direction) == 0.0f)
            direction = *g_4687b0;
        if (surface)
        {
            facing = ((vector3f *)*(byte **)((byte *)function_1fa7f0() + 0x2c))[*(word *)(surface + 8)];
            facing.k = 0.0f;
            if (function_30bf0(&facing) == 0.0f)
            {
                facing = *(vector3f *)(actor + 0x290);
                facing.k = 0.0f;
                if (function_30bf0(&facing) == 0.0f)
                    facing = *g_4687a8;
            }
        }
        else
        {
            function_b9fc0(unit_index, &facing, NULL);
            facing.k = 0.0f;
            if (function_30bf0(&facing) == 0.0f)
            {
                facing = *(vector3f *)(actor + 0x290);
                facing.k = 0.0f;
                if (function_30bf0(&facing) == 0.0f)
                    facing = *g_4687a8;
            }
        }
        if (actor[0x5d0])
        {
            if (surface && *(short *)surface == 2)
            {
                if (*(short *)(surface + 0xa) == 2 && function_1f5a60(unit_index) > distance)
                {
                    point3f target;
                    function_210850((s_type_c3b527 *)(entry + 0xc), &target);
                    s_unit_request request;
                    request.type = 0x23;
                    *(point3f *)((byte *)&request + 0x14) = target;
                    *(vector3f *)((byte *)&request + 8) = facing;
                    function_e6900(unit_index, &request);
                    *blocked = true;
                    goto done;
                }
                if (function_1e3920(actor_index) > distance)
                {
                    *blocked = true;
                    goto done;
                }
            }
            else
            {
                s_unit_request request;
                request.type = 0x2d;
                *(short *)((byte *)&request + 4) = 2;
                *(point3f *)((byte *)&request + 8) = position;
                *(vector3f *)((byte *)&request + 0x14) = facing;
                function_e6900(unit_index, &request);
            }
        }
        if (!*blocked)
        {
            if (direction.k > 0.0f)
            {
                movement.j = movement.i = 0.0f;
                movement.k = 1.0f;
            }
            else if (direction.k < 0.0f)
            {
                movement.j = movement.i = 0.0f;
                movement.k = -1.0f;
            }
        }
    }
done:
    if (facing_out)
        *facing_out = facing;
    if (type_out)
        *type_out = 0;
    if (movement_out)
        *movement_out = movement;
}

real function_50650(real cosine);
#define MIN(a, b) ((a) > (b) ? (b) : (a))

/* how far an actor may push its speed along its path: the smallest of the facing, turning, approach and
   following scales, times the velocity and speed scales. Retail looks the actor up twice (its scaled index
   is formed in a scratch register before the pool is read, 0x1f9e73, and the two are joined with a lea),
   so each field is read through the view that declares it; the turn cosine is a float widened for the
   double clamp (fld st(0) / fld 1.0 / fxch at 0x1fa036). */
// @retail 0x1f9e70
real function_1f9e70(long actor_index, long object_index, point2f const *position,
    vector2f const *path_direction, vector2f const *facing, vector2f const *desired,
    vector2f const *next_direction, real distance, bool ignore_facing)
{
    s_actor_view *actor = actor_get(actor_index);
    s_actor_moving *moving = actor_moving_get(actor_index);
    s_slot_object_view *object = object_get(object_index);
    byte *settings = (byte *)function_1e5450(actor_index, object->tag_index);
    real speed_scale;
    real facing_scale = 1.0f;
    real turning_scale = 1.0f;
    real velocity_scale = 1.0f;
    real following_scale = 1.0f;
    speed_scale = actor->unknown4b4 != 0.0f ? actor->unknown4b4 : 1.0f;
    if (!ignore_facing)
    {
        real minimum = *(real *)(settings + 0x5c);
        real dot = facing->j * desired->j + facing->i * desired->i;
        if (dot < 0.0f)
            dot = 0.0f;
        facing_scale = (1.0f - minimum) * dot + minimum;
        vector2f velocity = *(vector2f const *)&object->velocity;
        planar_normalize(&velocity);
        velocity_scale = (dot_product2d_stepwise(desired, &velocity) + 2.0f) * 0.3333333432674408f;
    }
    real radius = *(real *)(settings + 0x1c);
    if (next_direction && radius * 2.0f > distance)
    {
        real minimum = *(real *)(settings + 0x58);
        real angle = function_50650((real)PIN_126660(desired->j * next_direction->j +
            desired->i * next_direction->i, -1.0, 1.0)) * 0.31830987334251404f;
        real fraction = 1.0f - (angle > 1.0f ? 1.0f : angle);
        real scale = (1.0f - minimum) * fraction * fraction + minimum;
        turning_scale = (1.0f - scale) * distance / (radius * 2.0f) + scale;
    }
    real approach_scale = 1.0f;
    if (!moving->unknown4ae)
    {
        real x = actor->unknown510.point.x - position->x;
        real y = actor->unknown510.point.y - position->y;
        real remaining = (real)sqrt(y * y + x * x);
        if (radius > remaining)
        {
            real minimum = *(real *)(settings + 0x54);
            approach_scale = (1.0f - minimum) / radius * remaining + minimum;
        }
    }
    else if (actor->unknown4b0 != 0.0f)
    {
        real x = actor->unknown510.point.x - position->x;
        real y = actor->unknown510.point.y - position->y;
        real remaining = (real)sqrt(y * y + x * x);
        if (radius > remaining)
        {
            real minimum = actor->unknown4b0 / speed_scale;
            approach_scale = (1.0f - minimum) / radius * remaining + minimum;
        }
    }
    if (moving->unknown50c && moving->unknown504 == 1 && actor->unknown5b0 == 7 &&
        actor->unknown5ac != NONE)
    {
        s_slot_object_view *other = object_get(actor->unknown5ac);
        real x = object->unknown030.x - other->unknown030.x;
        real y = object->unknown030.y - other->unknown030.y;
        real z = object->unknown030.z - other->unknown030.z;
        real gap = (real)sqrt(z * z + y * y + x * x) - (other->unknown03c + *(real *)(settings + 0x14));
        if (!(gap > 0.0f))
            gap = 0.0f;
        if (*(real *)(settings + 0x1c) > gap)
        {
            real closing = dot_product2d((vector2f const *)&object->velocity, path_direction) -
                dot_product2d(path_direction, (vector2f const *)&other->velocity);
            if (closing > 0.0f)
            {
                real fraction = (*(real *)(settings + 0x1c) - gap) / *(real *)(settings + 0x1c);
                fraction = fraction < 0.0f ? 0.0f : fraction > 1.0f ? 1.0f : fraction;
                following_scale = (real)pow(1.0f - fraction, closing * 0.5f);
            }
            if (gap < 2.0f)
            {
                real limit = 1.0f - (2.0f - gap) * 0.5f;
                if (following_scale > limit)
                    following_scale = limit;
            }
        }
    }
    real scale = MIN(facing_scale, MIN(turning_scale, approach_scale));
    scale = MIN(scale, following_scale) * velocity_scale;
    return scale * speed_scale;
}


#include "object_markers.h"
#include "unknown_1f9240.h"
bool function_26f2d0(point3f const *start, point3f const *end, s_path_settings const *settings);
bool function_26f360(point3f const *start, point3f const *end, s_path_settings const *settings);
bool function_26fe90(long actor_index, long object_index, real distance, s_object_marker *out, point3f *point);
bool function_26f990(long actor_index, long object_index, real distance, s_object_marker *out, point3f *point);

/* handles actor movement for transition types 3 and 5, selecting a target
   marker and either issuing the corresponding movement request or producing
   steering output toward the target. */
// @retail 0x1f7c70
bool __stdcall function_1f7c70(long actor_index, short type, bool allow_jump, vector3f *direction_out, short *type_out, vector3f *movement_out)
{
    s_actor_view *actor = actor_get(actor_index);
    long object_index = actor->unknown5ac;
    bool result = false;
    byte *character = (byte *)function_1e4a50(actor->unknown054);
    bool failed = false;
    transform4x3f animation;
    s_object_marker marker;
    point3f target;
    real minimum;
    switch (type)
    {
    case 5:
        if (!function_10f9b0(actor->unknown018, 0x5000534, 0x5000049, 3, &animation, false) ||
            !function_26fe90(actor_index, object_index, *(real *)(character + 4), &marker, &target))
            goto failed;
        minimum = 0.8660253882408142f;
        break;

    case 3:
        if (!function_10f9b0(actor->unknown018, 0x5000281, 0x5000049, 3, &animation, false) ||
            !function_26f990(actor_index, object_index, *(real *)(character + 4), &marker, &target))
            goto failed;
        minimum = 0.95f;
        break;

    default:
        goto failed;
    }

    {
        vector3f direction;
        vector3d_from_points3d(&actor->position, &target, &direction);
        direction.k = 0.0f;
        real distance = function_30bf0(&direction);

        if (distance > 0.0f &&
            animation.position.x * -1.3f > distance &&
            dot3f(&actor->unknown290, &direction) > 0.0f)
        {
            if (fabs(dot3f(&marker.matrix.left, &direction)) < minimum)
                goto failed;

            if (dot3f(&actor->unknown290, &direction) > 0.99f)
            {
                result = false;
                function_1f9450(actor_index, object_index);

                s_path_settings settings;
                function_1f9240(actor_index, &settings);

                s_unit_request request;
                bool can_move = false;

                switch (type)
                {
                case 5:
                    if (function_26f2d0(&actor->position, &target, &settings))
                    {
                        request.type = 0x2b;
                        can_move = true;
                    }
                    break;

                case 3:
                    if (function_26f360(&actor->position, &target, &settings))
                    {
                        request.type = 0x2a;
                        can_move = true;
                    }
                    break;
                }

                if (can_move)
                {
                    *(vector3f *)((byte *)&request + 0x10) = direction;
                    *(point3f *)((byte *)&request + 4) = target;
                    result = function_e6900(actor->unknown018, &request);

                    if (result)
                    {
                        actor->unknown5ac = NONE;
                        actor->unknown5b0 = NONE;
                        goto completed;
                    }
                }

                if (allow_jump && function_1f8160(actor_index, 0, &target, true))
                {
                    actor->unknown5ac = NONE;
                    actor->unknown5b0 = NONE;
                }

                if (!result)
                    failed = true;
            }
            else
            {
                *direction_out = direction;
                *type_out = 0;
                *movement_out = *g_4687a4;
                *((bool *)actor + 0x6d2) = true;
                *((bool *)actor + 0x6d1) = false;
                actor->unknown5d0 = false;
            }

completed:
            result = true;
            if (failed)
                goto failed;

            return result;
        }

        goto done;
    }

failed:
    *movement_out = *g_4687a4;
    actor = actor_get(actor_index);
    *(long *)((byte *)actor + 0x300) = object_index;
    *(short *)((byte *)actor + 0x304) = g_510c54->field_2_3 * 5;

done:
    return result;
}

struct s_pathfinding_data;
struct s_obstacle_list;
struct s_path_location;
struct s_avoidance_trace
{
    real distance;
    long sector;
    long edge;
    short obstacle;
    short group;
};
bool __stdcall function_26ccb0(s_pathfinding_data const *pathfinding, s_obstacle_list const *obstacles,
    short ignored_obstacle, point2f const *origin, long sector, long target_sector, point2f const *direction,
    real radius, real distance, bool first, bool stop_at_goal, bool ignore_flagged,
    s_path_location const *location, s_avoidance_trace *trace);
real normalize2d(point2f *v);

static inline void point_along_vector2d(point2f const *point, vector2f const *vector, real t, point2f *result)
{
    result->x = vector->i * t + point->x;
    result->y = vector->j * t + point->y;
}

static inline bool avoidance_trace_obstacles(s_pathfinding_data const *pathfinding, s_obstacle_list const *obstacles,
    short ignored_obstacle, point2f const *origin, long sector, long target_sector, point2f const *direction,
    real radius, real distance, bool first, bool stop_at_goal, bool ignore_flagged, s_avoidance_trace *trace)
{
    return function_26ccb0(pathfinding, obstacles, ignored_obstacle, origin, sector, target_sector,
        direction, radius, distance, first, stop_at_goal, ignore_flagged, 0, trace);
}

PRIVATE inline real movement_normalize2d(point2f *v)
{
    real length = (real)sqrt(v->x * v->x + v->y * v->y);
    if (!(fabs(length) < 0.0001f))
    {
        real inverse = 1.0f / length;
        v->x *= inverse;
        v->y *= inverse;
    }
    else
        length = 0.0f;
    return length;
}

// @retail 0x1f99d0
real function_1f99d0(long actor_index, long object_index, short type, point2f const *target,
    point2f const *origin, point2f const *facing, s_obstacle_list const *obstacles)
{
    point2f const *const *local_0 = &origin;
    point2f const *local_1 = *local_0;
    s_actor_view *actor = actor_get(actor_index);
    byte *entry = (byte *)function_1e5450(actor_index, object_get(object_index)->tag_index);
    real result = 0.0f;
    real radius = *(real *)(entry + 0x28);
    point2f direction;
    vector2d_from_points2d(local_1, target, &direction);
    movement_normalize2d(&direction);
    vector2f side = { 0.0f - direction.y, direction.x };
    bool left = dot_product2d((vector2f const *)facing, &side) > 0.0f;
    point2f center;
    if (type == 0)
    {
        vector2f perpendicular = { 0.0f - facing->y, facing->x };
        if (left)
            point_along_vector2d(target, &perpendicular, radius, &center);
        else
            point_along_vector2d(target, &perpendicular, 0.0f - radius, &center);
    }
    else if (type == 1)
    {
        point2f difference;
        vector2d_from_points2d(facing, &direction, &difference);
        normalize2d(&difference);
        point_along_vector2d(target, (vector2f const *)&difference, -radius, &center);
    }
    else goto done;
    point2f adjusted;
    if (left)
        point_along_vector2d(&center, &side, 0.0f - radius, &adjusted);
    else
        point_along_vector2d(&center, &side, radius, &adjusted);
    real lateral = dot_product2d((vector2f const *)&adjusted, &side) - dot_product2d((vector2f const *)local_1, &side);
    real forward = adjusted.y * direction.y;
    forward += adjusted.x * direction.x;
    forward -= dot_product2d_stepwise((vector2f const *)local_1, (vector2f const *)&direction);
    real forward_minimum = radius * 0.11f;
    if (forward > forward_minimum)
    {
        real fraction = forward > radius * 1.3f ? 1.0f : (forward - forward_minimum) / (radius * 1.189999938f);
        real offset = (fraction * 1.5f - 1.0f) * lateral;
        point2f waypoint;
        point_along_vector2d(&adjusted, &side, offset, &waypoint);
        point2f desired;
        vector2d_from_points2d(local_1, &waypoint, &desired);
        real distance = movement_normalize2d(&desired);
        vector3f local_direction = { desired.x, desired.y, 0.0f };
        point3f local_origin = { local_1->x, local_1->y, actor->position.z };
        function_210770(actor->unknown27c.point.output_index, &local_direction, &local_direction);
        function_210690(actor->unknown27c.point.output_index, &local_origin, &local_origin);
        long sector = *(long *)((byte *)actor + 0x28c);
        if (sector != NONE)
        {
            s_avoidance_trace trace;
            if (avoidance_trace_obstacles((s_pathfinding_data *)function_1fa7f0(), obstacles, NONE, (point2f *)&local_origin, sector, NONE,
                (point2f *)&local_direction, *(real *)(entry + 0x14), distance, false, false, false, &trace))
                goto done;
        }
        real cosine = dot_product2d((vector2f const *)&desired, (vector2f const *)&direction);
        cosine = (real)(cosine > 1.0f ? 1.0 : cosine);
        result = function_50650(cosine);
        if (left) result = 0.0f - result;
    }
done:
    return result;
}

struct s_collision_result_1697c0;
struct s_obstacle_collision
{
    long type;
    real fraction;
    byte field_8[0x24 - 8];
    short material;
    byte field_26[0x5c - 0x26];
};
bool __stdcall function_1697c0(long flags, point3f const *point, vector3f const *vector,
    long ignore_object_index, long ignore_unit_index, s_collision_result_1697c0 *result);
void function_caf90(long unit_index, point3f *position);
bool function_29d6c0(vector3f *direction, s_reference reference);
real normalize2d(point2f *vector);
long function_baf80(long object_index);

PRIVATE __forceinline real function_1f9581(point2f const *arg_0, point2f const *arg_1)
{
    real local_0 = 0.0f;
    local_0 = arg_0->x * arg_1->x + arg_0->y * arg_1->y;
    return local_0;
}

// @retail 0x1f9580
bool function_1f9580(long actor_index, s_reference reference)
{
    (void)&reference;
    s_actor_moving *actor = actor_moving_get(actor_index);
    s_type_c3b527 *target = (s_type_c3b527 *)function_262b40(reference);
    bool result = false;
    if (target && (*(word *)((byte *)target + 0xe) & 0x20) && actor->unit_index != NONE)
    {
        point3f origin, destination;
        function_caf90(actor->unit_index, &origin);
        function_210850(target, &destination);
        vector3f local_0;
        vector3d_from_points3d(&destination, &origin, &local_0);
        real distance_squared = local_0.i * local_0.i + local_0.j * local_0.j + local_0.k * local_0.k;
        if (distance_squared < 12.25f)
        {
            vector3f facing;
            function_29d6c0(&facing, reference);
            point2f direction;
            direction.x = facing.i;
            direction.y = facing.j;
            if (normalize2d(&direction) > 0.0f)
            {
                point2f local_1;
                local_1.x = origin.x - destination.x;
                local_1.y = origin.y - destination.y;
                if (function_1f9581(&direction, &local_1) > 1.2f && actor->unit_index != NONE)
                {
                    s_obstacle_collision collision;
                    collision.material = NONE;
                    vector3f ray;
                    vector3d_from_points3d(&origin, &destination, &ray);
                    if (!function_1697c0(0x1808c2d, &origin, &ray, function_baf80(actor->unit_index),
                        NONE, (s_collision_result_1697c0 *)&collision) || collision.fraction >= 1.0f ||
                        (1.0f-collision.fraction)*(1.0f-collision.fraction)*distance_squared < 0.1f)
                        result = true;
                }
            }
        }
    }
    return result;
}
