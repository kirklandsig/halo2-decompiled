// @flags /O2 /arch:SSE /Gr
/* UNKNOWN_1F03E0.CPP: the state of a moving physics shape (0x74 bytes) and
   the side of a contact it touches */

#include "unknown_11c920.h"
#include "globals.h"
#include "unknown_1cec30.h"
#include "unknown_0259d0.h"
#include "normalize3d.h"
#include "vector_products.h"
#include "axis_rotation.h"
#include "data_array.h"
#include <math.h>
#include "object_list.h"
#include "object_tag_definitions.h"
#include "unknown_1efac0.h"
#include "point2f_normalize.h"
#include "vector2f_products.h"
real magnitude3d(vector3f const *v);
long function_146650(void);

struct s_table;
struct s_iterator
{
    s_table *table;
    signed char bytes[16];
    union
    {
        dword position;
        struct { byte first, item, sub, group; };
    };
    void *current;
    bool advance();
};

struct s_mix_output;
struct s_mix_source;
struct s_bsp3d;
struct s_1de2c1
{
    long field_0;
    long field_4[256];
};
struct s_1de2c2
{
    s_1de2c1 field_0;
    s_1de2c1 field_404;
    s_1de2c1 field_808;
    s_1de2c1 field_c0c;
};
struct s_245aa0;
struct s_source_245400;
struct s_collection_245270;
void function_1efbd0(dword id, s_mix_output *output, s_mix_source *source, signed char *indices);
void function_141590(transform4x3f const *in, transform4x3f *out);
bool function_1dde10(s_bsp3d const *bsp, short count, dword const *mask,
    point3f const *point, real radius, s_1de2c2 *hits);
void function_245aa0(s_245aa0 const *hits, s_source_245400 const *source,
    transform4x3f const *matrix, real height, real thickness,
    long object_index, long position, s_collection_245270 *collection);

// @retail 0x1f0230
bool __stdcall function_1f0230(s_lookup *lookup, point3f const *point, real radius,
    real height, real thickness, s_collection_245270 *collection)
{
    bool result = false;
    s_iterator iterator;
    function_1efbd0((dword)lookup->tag_b, (s_mix_output *)&iterator,
        (s_mix_source *)lookup->tag_a, (signed char *)lookup->pointer_a);
    while (iterator.advance())
    {
        dword position = iterator.position;
        transform4x3f const *matrix = (transform4x3f const *)lookup->pointer_b + (position & 0xff);
        transform4x3f inverse;
        function_141590(matrix, &inverse);
        real scale = inverse.scale;
        real scaled_x = point->x;
        real scaled_y = point->y;
        real scaled_z = point->z;
        if (scale != 1.0f)
        {
            scaled_x *= scale;
            scaled_y *= scale;
            scaled_z *= scale;
        }
        point3f local;
        local.x = inverse.up.i * scaled_z + inverse.left.i * scaled_y + inverse.forward.i * scaled_x + inverse.position.x;
        local.y = inverse.up.j * scaled_z + inverse.left.j * scaled_y + inverse.forward.j * scaled_x + inverse.position.y;
        local.z = inverse.up.k * scaled_z + inverse.left.k * scaled_y + inverse.forward.k * scaled_x + inverse.position.z;
        s_1de2c2 hits;
        if (function_1dde10((s_bsp3d *)iterator.current, 0, NULL, &local, scale * radius, &hits))
        {
            function_245aa0((s_245aa0 *)&hits, (s_source_245400 *)iterator.current,
                matrix, height, thickness, lookup->handle, position, collection);
            result = true;
        }
    }
    return result;
}

#define PIN(x, lower, upper) ((x) < (lower) ? (lower) : ((x) > (upper) ? (upper) : (x)))

struct s_shape_state
{
	point3f point;
	long unknown0c;
	byte unknown10[0x1c - 0x10];
	long unknown1c;
	long unknown20;
	transform4x3f matrix;
	long unknown58;
	long unknown5c;
	short material;
	bool unknown62;
	byte unknown63;
	vector3f normal;
	real unknown70;
};

transform4x3f *g_4687d0 = (transform4x3f *)&g_440b2c;
extern short g_47d8e0;
extern short g_54e898;

// @retail 0x1f03e0
void function_1f03e0(s_shape_state *state)
{
	*(volatile long *)&state->unknown0c = NONE;
	state->point = *(point3f *)g_4687a4;
	*(volatile bool *)&state->unknown62 = false;
	state->normal = *g_4687b0;
	*(volatile short *)&state->material = g_47d8e0;
	*(volatile long *)&state->unknown58 = NONE;
	*(volatile long *)&state->unknown5c = NONE;
	*(volatile long *)&state->unknown1c = NONE;
	*(volatile long *)&state->unknown20 = NONE;
	*(volatile real *)&state->unknown70 = 0.0f;
	state->matrix = *g_4687d0;
}

/* the contact at a surface and the side it faces */
struct s_shape_contact
{
	byte unknown00[0xdc];
	vector3f normal;
};

struct s_shape_side
{
	long unknown0;
	long side;
};

// @retail 0x1f1930
void function_1f1930(s_shape_side *side, s_shape_contact const *contact)
{
	if (contact->normal.i != 0.0f || contact->normal.j != 0.0f || contact->normal.k != 0.0f)
	{
		if (fabs(contact->normal.i) < fabs(contact->normal.j))
		{
			if (contact->normal.j < 0.0f)
				side->side = 2;
			else
				side->side = 3;
		}
		else
		{
			if (contact->normal.i < 0.0f)
				side->side = 5;
			else
				side->side = 4;
		}
	}
}

/* the havok components (g_51e9b8, 0xa0 bytes) and their materials */
struct s_component_material
{
	byte unknown00[0x12];
	short material;
	byte unknown14[0x48 - 0x14];
};

struct s_component
{
	byte unknown00[0x88];
	s_component_material *materials;
	byte unknown8c[0xa0 - 0x8c];
};

// @retail 0x1f1df0
void function_1f1df0(s_shape_state *state, long component_index, long material_index, vector3f const *normal)
{
	union { short field_0; word field_2; } local_0;
	local_0.field_0 = 0;
	s_component *component = (s_component *)(g_51e9b8->data + (component_index & 0xffff) * sizeof(s_component));

	state->normal = *normal;
	if (material_index != NONE)
		local_0.field_0 = component->materials[material_index].material;
	if (material_index == NONE)
		state->material = g_54e898;
	else
		state->material = (short)local_0.field_2;
}

struct s_shape_carrier_contact
{
	byte unknown00[8];
	byte *settings;
	byte unknown0c[4];
	long object_index;
	dword flags;
	byte unknown18[8];
	real speed;
	byte unknown24[0x58 - 0x24];
	transform4x3f transform;
	vector3f normal;
	real damping;
	vector3f facing;
	byte flag_a8;
	byte unknowna9[0xe8 - 0xa9];
	point3f point;
	vector3f forward;
	vector3f up;
	byte unknown10c[0x118 - 0x10c];
	vector3f basis;
	vector3f velocity;
	real gravity;
	byte unknown134[4];
	vector3f input;
	real acceleration;
	real direct_acceleration;
};
typedef char assert_shape_carrier_contact_normal[(offsetof(s_shape_carrier_contact, normal) == 0x8c) ? 1 : -1];
typedef char assert_shape_carrier_contact_point[(offsetof(s_shape_carrier_contact, point) == 0xe8) ? 1 : -1];
typedef char assert_shape_carrier_contact_up[(offsetof(s_shape_carrier_contact, up) == 0x100) ? 1 : -1];
typedef char assert_shape_carrier_contact_input[(offsetof(s_shape_carrier_contact, input) == 0x138) ? 1 : -1];
typedef char assert_shape_carrier_contact_direct_acceleration[(offsetof(s_shape_carrier_contact, direct_acceleration) == 0x148) ? 1 : -1];

struct s_shape_carrier_state
{
	vector3f previous_velocity;
	byte unknown0c[0x24 - 0xc];
	transform4x3f matrix;
};

bool function_182020(long component_index, vector3f *previous_velocity, point3f const *point,
	transform4x3f const *transform, transform4x3f *matrix, vector3f *velocity,
	vector3f *delta_velocity, matrix3x3 *rotation);

// @retail 0x1f1e50
bool function_1f1e50(s_shape_carrier_state *state, s_shape_carrier_contact const *contact,
	vector3f *velocity, vector3f *delta_velocity, matrix3x3 *rotation)
{
	bool result = false;
	long object_index = contact->object_index;
	if (object_index != NONE)
	{
		s_object_list_state *objects = g_5107f0;
		for (long i = 0; i < objects->object_count; i++)
		{
			if (objects->object_indices[i] == object_index)
			{
				struct s_carrier_header { byte unknown00[8]; byte *object; };
				byte *object = ((s_carrier_header *)g_4e0300->data)[object_index & 0xffff].object;
				result = function_182020(*(long *)(object + 0xb4), &state->previous_velocity,
					&contact->point, &contact->transform, &state->matrix, velocity, delta_velocity, rotation);
				break;
			}
		}
	}
	return result;
}

/* the surfaces' minimum and maximum heights: whether the shape stands at a
   height it can step to */
struct s_shape_ground
{
	byte unknown00[0x1c];
	point3f point;
	byte unknown28[0x34 - 0x28];
	real height;
};

// @retail 0x1f2e60
bool function_1f2e60(s_shape_ground const *ground, bool moving, vector3f const *velocity, point3f const *base, bool stepping, real height)
{
	point3f const *const *base_reference = &base;
	real base_height = (*base_reference)->z;
	real top = base_height + height;

	if (top - 0.001f > base_height)
	{
		point3f point = ground->point;
		point3f center;
		vector3f v;
		real distance;

		if (moving)
		{
			real rate = g_510c54->rate;
			point.x = velocity->i * rate + point.x;
			point.y = velocity->j * rate + point.y;
			point.z = velocity->k * rate + point.z;
		}
		center.x = (*base_reference)->x;
		center.y = (*base_reference)->y;
		center.z = height + (*base_reference)->z;
		vector3d_from_points3d(&center, &point, &v);
		distance = (real)sqrt(v.i * v.i + v.j * v.j + v.k * v.k) - height;
		if (PIN(distance, moving ? -0.25f : -0.1f, stepping ? 0.1f : 0.2f) == distance)
			return true;
		return false;
	}

	if (PIN(ground->height, -0.1f, 0.0328f) == ground->height)
		return true;
	return false;
}

struct s_havok_component;
void havok_component_rigid_body_point_velocity_get(vector3f *velocity, long rigid_body_index, s_havok_component *component, point3f const *point);
void function_141590(transform4x3f const *in, transform4x3f *out);
int __fastcall function_142a60(transform4x3f const *a, transform4x3f const *b, transform4x3f *result);
real function_f5e00(long vehicle_index);
// @retail 0x1f1ee0
bool function_1f1ee0(s_shape_carrier_contact const *contact, s_shape_state *state,
    vector3f *velocity, matrix3x3 *rotation)
{
    bool result = false;
    byte const *data = (byte const *)contact;
    byte *components = g_51e9b8->data;
    byte *component = components + (*(long *)(data + 0x18) & 0xffff) * 0xa0;
    real top = contact->point.z + *(real *)(*(byte **)(data + 8) + 0xc);
    long count = *(long *)(component + 0x8c);
    long best = NONE;
    real best_dot = -3.402823466e38f;
    for (long i = 0; i < count; i++)
    {
        byte *entry = *(byte **)(component + 0x88) + i * 0x48;
        if (top - 0.001f > *(real *)(entry + 0x24) &&
            function_1f2e60((s_shape_ground *)entry, false, NULL, (point3f const *)(data + 0xe8),
                ((*(dword *)(data + 0x14) >> 2) & 1) != 0, *(real *)(*(byte **)(data + 8) + 0xc)))
        {
            vector3f const *up = (vector3f const *)(data + 0x8c);
            vector3f *normal = (vector3f *)(entry + 0x28);
            real dot = normal->k * up->k + normal->i * up->i + up->j * normal->j;
            if (dot > 0.8660253882408142f && dot > best_dot)
            {
                best_dot = dot;
                best = i;
            }
        }
    }
    if (best != NONE)
    {
        byte *entry = *(byte **)(component + 0x88) + best * 0x48;
        long component_index = *(long *)(entry + 0x14);
        if (component_index != NONE)
        {
            s_havok_component *other = (s_havok_component *)(components + (component_index & 0xffff) * 0xa0);
            transform4x3f matrix;
            other->rigid_body_matrix_get(*(signed char *)(entry + 0x46), &matrix);
            if (component_index == *(long *)(data + 0x54))
            {
                long object_index = *(long *)(entry + 0x18);
                struct s_contact_object_header { byte unknown0[3]; byte type; byte unknown4[8]; };
                s_contact_object_header *headers = (s_contact_object_header *)g_4e0300->data;
                if (object_index == NONE || !( (1 << headers[object_index & 0xffff].type) & 2) || function_f5e00(object_index) != 1.0f)
                {
                    transform4x3f inverse;
                    transform4x3f relative;
                    function_141590(&matrix, &inverse);
                    function_142a60(&contact->transform, &inverse, &relative);
                    havok_component_rigid_body_point_velocity_get(velocity, *(signed char *)(entry + 0x46), other, &contact->point);
                    function_141590(&relative, &relative);
                    *rotation = relative.rotation;
                    result = true;
                }
            }
            state->matrix = matrix;
            state->unknown1c = component_index;
            state->unknown5c = *(long *)(entry + 0x18);
            state->unknown20 = *(signed char *)(entry + 0x46);
        }
    }
    return result;
}

real function_30bf0(vector3f *v);
real function_1201a0(vector3f *v, vector3f const *fallback);

PRIVATE inline void contact_cross(vector3f const *a, vector3f const *b, vector3f *out)
{
    out->i = a->j * b->k - a->k * b->j;
    out->j = a->k * b->i - a->i * b->k;
    out->k = a->i * b->j - a->j * b->i;
}

// @retail 0x1f2a80
void function_1f2a80(byte const *request, bool moving,
    vector3f const *desired, long const *indices, long count, vector3f *out, vector3f const *velocity)
{
    real lowest = 0.0f;
    long selected = NONE;
    byte *component = g_51e9b8->data + (*(long *)(request + 0x40) & 0xffff) * 0xa0;
    for (long i = 0; i < count; i++)
    {
        byte *entry = *(byte **)(component + 0x88) + indices[i] * 0x48;
        if (lowest > *(real *)(entry + 0x30) && *(real *)(entry + 0x30) > -0.999f &&
            function_1f2e60((s_shape_ground *)entry, moving, velocity, (point3f const *)(request + 0x1c),
                ((*(dword *)(request + 0x18) >> 1) & 1) != 0, *(real *)(*(byte *const *)request + 0xc)))
        {
            lowest = *(real *)(entry + 0x30);
            selected = i;
        }
    }
    *out = *g_4687b0;
    switch (count)
    {
    case 1:
        *out = *(vector3f *)(*(byte **)(component + 0x88) + indices[0] * 0x48 + 0x28);
        break;
    case 2:
        {
            vector3f const *a = (vector3f *)(*(byte **)(component + 0x88) + indices[0] * 0x48 + 0x28);
            vector3f const *b = (vector3f *)(*(byte **)(component + 0x88) + indices[1] * 0x48 + 0x28);
            if (selected != NONE)
            {
                vector3f const *normal = (vector3f *)(*(byte **)(component + 0x88) + indices[selected] * 0x48 + 0x28);
                vector3f axis;
                contact_cross(a, b, &axis);
                if (selected == 0)
                    cross3f_staged(&axis, normal, out);
                else
                    cross3f_staged(normal, &axis, out);
            }
            else
            {
                vector3f average;
                average.i = b->i + a->i;
                average.j = b->j + a->j;
                average.k = b->k + a->k;
                function_30bf0(&average);
                real dot_a = basis_dot_xzy(a, desired);
                real dot_average = basis_dot_xzy(&average, desired);
                if (dot_a < dot_average)
                    *out = *a;
                else
                    *out = average;
            }
        }
        break;
    case 3:
        if (selected != NONE)
        {
            vector3f const *normal = (vector3f *)(*(byte **)(component + 0x88) + indices[selected] * 0x48 + 0x28);
            real vertical = normal->k;
            vector3f_add_scaled(g_4687b0, normal, -vertical, out);
        }
        else
            *out = *g_4687b0;
        break;
    }
    function_1201a0(out, g_4687b0);
}

PRIVATE __forceinline byte function_1f1462(dword arg_0)
{
	return (arg_0 >> 3) & 1;
}

PRIVATE inline real shape_dot(vector3f const &a, vector3f const &b);

PRIVATE __forceinline bool contact_prepare_turn(vector3f const *old_up, vector3f const *normal,
    vector3f *up, vector3f *axis)
{
    *up = *normal;
    contact_cross(old_up, up, axis);
    if (function_30bf0(axis) == 0.0f)
    {
        if (shape_dot(*old_up, *up) > 0.0f)
            return false;
        *axis = *old_up;
    }
    return true;
}

PRIVATE __forceinline bool contact_project_forward(s_shape_carrier_contact const *state,
    vector3f const *normal, vector3f *forward)
{
    vector3f side;
    contact_cross(&state->forward, normal, &side);
    contact_cross(normal, &side, forward);
    if (function_30bf0(forward) != 0.0f)
        return true;
    contact_cross(normal, &state->up, &side);
    contact_cross(normal, &side, forward);
    return function_30bf0(forward) != 0.0f;
}

PRIVATE __forceinline void contact_limit_up(s_shape_carrier_contact const *state, vector3f const *normal,
    vector3f *up)
{
    vector3f const *old_up = &state->up;
    vector3f axis;
    if (contact_prepare_turn(old_up, normal, up, &axis))
    {
        vector3f limited = *old_up;
        real angle = g_510c54->rate * 5.235987663269043f;
        function_x84d9e8(&limited, &axis, (real)sin(angle), (real)cos(angle));
        vector3f cross;
        contact_cross(&limited, up, &cross);
        if (dot3f(&cross, &axis) > 0.0f)
            *up = limited;
    }
}

// @retail 0x1f1460
void function_1f1460(s_shape_state const *ground, vector3f *up_result, vector3f *forward_result,
    s_shape_carrier_contact const *state)
{
    byte *settings = state->settings;
    if (function_1f1462(*(dword *)settings))
    {
        vector3f up;
        contact_limit_up(state, &ground->normal, &up);
        vector3f forward;
        if (!contact_project_forward(state, &up, &forward))
        {
            up = *g_4687b0;
            forward = *g_4687a8;
        }
        *forward_result = forward;
        *up_result = up;
    }
    else
    {
        *forward_result = state->forward;
        *up_result = *g_4687b0;
        forward_result->k = 0.0f;
        if (function_30bf0(forward_result) == 0.0f)
            *forward_result = *g_4687a8;
    }
}

struct s_unknown_1eb550;
extern s_unknown_1eb550 *g_51e9c4;
real g_47ffb0 = 0.5f;
real normalize2d(point2f *v);
bool __stdcall function_a75d0(vector3f *vector, real maximum);

/* retail sums these dots (k + j) + i (0x1f1202-0x1f12be in 0x1f0870, 0x1f2981-0x1f29af in 0x1f2250); the
   parentheses keep that grouping, an unparenthesized k, j, i chain is regrouped (i + k) + j by the compiler */
PRIVATE inline real shape_dot(vector3f const &a, vector3f const &b)
{
    return (a.k * b.k + a.j * b.j) + a.i * b.i;
}


PRIVATE __forceinline void function_1f087b(vector3f const *arg_0, vector3f const *arg_1, vector3f *arg_2)
{
    real local_0 = arg_0->j * arg_1->k - arg_0->k * arg_1->j;
    real local_1 = arg_0->k * arg_1->i - arg_0->i * arg_1->k;
    real local_2 = arg_0->i * arg_1->j - arg_0->j * arg_1->i;
    arg_2->i = local_0;
    arg_2->j = local_1;
    arg_2->k = local_2;
}




// score 110 (was 198): plain-verified real-forms-only gain at 3047/3047 B (626/626 insns, aligned 60, masked 46) using uniform state->input and state->normal reads, component_time_step() at all four rate reads, function_146650() at both history tick reads, magnitude3d at both lengths, planar_scale in the direct arm, uniform contact_cross, dot_product2d in high-normal, dot3f with in-place vector3f_add_scaled in low-normal, three-object limiting with vector3f_scale/vector3f_add in the general arm, and vector3d_from_points3d/vector3f_add in history; Arm 1, input length, general arm (including vertical store tail-sharing), history and tail now match retail byte-for-byte. Left: damping extraction register (ECX vs EDX), direct arm step/direction schedule, flying cross/projection operand orders and speed-band scheduling. Earlier 198 (was 234): symmetric low-normal projection (`projected = normal * d1 + forward`, `desired = input.j * side + projected * input.i`) matches desired and both speed-band lerps at 3047/3047 B. Declaring `direct` ahead of `damping` then gives 194 (damping in EDX, as retail) but is declaration order, kept only with a byte match, so it is held as a patch. Left: damping's first extraction register, gravity store before input lea, first/flying cross operand sides, delta/limited homes, and vertical store sharing.
// MiniMax D (11-20, round 132): no new form, no lower score (234): the body is unchanged. The first cross still
// multiplies two of its six products with the arguments the other way round, and the shared cross helper compiles to the
// same code for all sixty-four operand spellings and is used by nine matched functions in this file, so that product
// order can only be reached by writing the cross out in place, which the earlier rounds measured at 529; the damping
// bit's first extraction still uses ECX where retail uses EDX, and the general arm's k row still ends in XMM2 where
// retail's ends in XMM0.
// MiniMax B (11-19): no new form, no lower score (234): the permuter over this body tried three rewrites in 363 s and left
// the baseline at 234. The shared out.k store does reproduce retail's tail - with the disabled arm's last row left in a
// register and the three arms ending in one shared store of out.k, the disabled arm jumps to retail's store and the
// direct arm keeps its own copy - but the direct and general arms' rows then take the other operand side and other
// register homes (the direct arm's speed product, the general arm's current add), so the body loses 24 bytes and the
// score rises to 596, and to 590 with the two arms left as they are and their k read back. Left: the damping bit's first
// extraction in ECX, the two cross products that keep up.k on the other side, and the general arm's k row ending in XMM2
// where retail's ends in XMM0.
// MiniMax B (11-20): no new form, no lower score (234): the first cross multiplies two of its six products with the arguments the other way round, and the shared cross helper compiles to the same code for all sixty-four operand spellings and is used by nine matched functions here, so that difference needs this one cross written out in place; the damping bit's first extraction also still uses ECX where retail uses EDX.
// MiniMax G (11-20): no new form, no lower score (234): the permuter reaches 230 only in a variant that casts the facing pointer to volatile, which is barred, and the four flag declarations in the order that puts the damping bit in EDX give 230 as well, under the keep bar; the first arm's cross still reverses only retail's two `a->j * b->X` products, which the shared helper cannot change without moving the functions that already match.
// MiniMax S (11-15): no new form, no lower score (234): the entry block still extracts the damping bit into ECX where
// retail uses EDX, the two cross products that take their operands the other way round belong to the shared cross helper
// (all sixty-four operand spellings of it compile to the same code), and the general arm's k row still ends in XMM2
// where retail's ends in XMM0, so the first arm's out.k store is not shared with it and the tail shift remains.
// MiniMax I (11-17): no new form, no lower score (234): the entry block still extracts the damping bit into ECX where retail uses EDX, and the two cross-product terms that involve up.k keep the other side in the register where retail keeps up.k (commuting the shared cross helper's six products leaves the code, and the file's nine matched functions, unchanged), and the general arm's k row still ends in XMM2 where retail's ends in XMM0, so the first arm's out.k store is not shared with it; the body is unchanged.
// m3 lane 8 r166 and m3 lane 1 r102 (347 -> 234) at the end; round 95 m3 lane 11 near the end, m3 lane 2 r79 and m3 lane 8 r164 at the end; before r723 358; retail inlines the existing magnitude3d (0x24590) for both lengths: its out-of-line
// frame 0x30 agrees. Damping allocation, delta homes and vertical store sharing differ.
// Earlier m3 lane 8 r166 and m3 lane 1 r102 (347 -> 234) at the end; round 95 m3 lane 11 near the end, m3 lane 2 r79 and m3 lane 8 r164 at the end; before r723 358; retail inlines the existing magnitude3d (0x24590) for both lengths: its out-of-line
// MiniMax G (11-12): the flag order flying, direct, damping, gravity reaches 343 (the damping bit then lands in ECX where
// retail uses EDX), the direct arm's product sides and its speed load, the crosses' operand sides and the general arm's
// history block are unchanged; a four-point gain is below the eight-point floor, so the body is restored.
// Earlier 347 (was 347): before r723 358; retail inlines the existing magnitude3d (0x24590) for both lengths: its out-of-line
// 33 bytes equal retail's input-length block, and `magnitude3d(&change) + g_47ffb0` alone makes the history block
// (0x1f0fd0-0x1f10ab) byte-exact, registers included: 573 (3038 B; aligned 152 -> 165, masked 64 -> 73), the product operand
// orders in the crosses and the low arm flipping instead. With the input length as `magnitude3d(&state->input)` too, the input
// block is exact as well, 583 (3027 B; aligned 177, masked 80; the low arm 18 B short); through the `input` pointer local the
// inlined sum moves the offset-0 term last, (j2 + k2) + i2, 585 (3027 B). On that both-sites form (r170, plain): the flags
// declared flying, direct, damping, gravity 579 (3027 B, first difference +0x31); no `input` local, every read through
// state->input, 573 (3033 B). Lead: keep both magnitude3d calls in any rewrite; the product operand order moves with each
// added inlined call, so look for what else retail inlines here.
// no lower form in round 170 (m3 lane 6); see that round's line at the end of this note.
// MiniMax C (11-06): the direct arm's magnitude and the history arm's maximum now add their three squares in
// retail's term order and grouping (344, 3052 bytes against retail's 3047). Left: the magnitude's x87 stack still
// shuffles differently (ours fmulp/faddp/fxch/fstp against retail's fmul/faddp/fstp), the direct arm's four
// products and its two vector homes sit in other registers and stack slots than retail's, and the crosses' product
// sides and the low-normal arm's homes remain as noted below.
// Earlier 234 (was 347): Damping extraction still uses ECX in place of EDX. The gravity store, input address and later vector homes also differ.
// Earlier 347 (was 347; before r723 358): shape_dot now sums its dots (k + j) + i as retail (#1102, r723). Before that, 358 (was 344): 3049
// Earlier 347 (was 347): shape_dot now sums its dots (k + j) + i as retail (#1102, r723). Before that, 358 (was 344): 3049
// bytes (retail 3047). Statement-by-statement walk against retail (b2K, 2026-11-06, fast): every
// arm, compare direction, field offset (flags 0x14, settings 0x8, speed 0x20, normal 0x8c, damping 0x98, facing 0x9c, flag 0xa8,
// up 0x100, basis 0x118, velocity 0x124, gravity 0x130, input 0x138, accelerations 0x144/0x148), constant (0.001, 0.234, 5.0, 1.0,
// 0.5 read from the XBE), callee and argument agrees with retail; what is left is operand/register/stack-slot scheduling (delta and
// limited homes swapped in both arms, arm 1's z store not tail-shared with the general arm). The one class of behaviour difference
// found was float summation order: VC re-associates an unparenthesised a + b + c, parentheses are kept, and retail's order is
// (i2 + j2) + k2 for the input length (0x1f0b07-0x1f0b22), (j2 + k2) + i2 for the history change length (0x1f0fe1-0x1f1047),
// (in.j*side.k + projected.k) + in.k for the low arm's desired.k (0x1f1327-0x1f1337); those three are now parenthesised
// (343 / 345 / 364 alone, 358 together; the history length costs the 14 points, ours came out (i2 + k2) + j2 before).
// Done in #1102 (r723, outside this function): the low arm's two plane dots go through shape_dot, whose a.k*b.k + a.j*b.j +
// a.i*b.i compiled as (i + k) + j where retail (0x1f1202-0x1f12be) sums (k + j) + i; shape_dot is now
// `(a.k * b.k + a.j * b.j) + a.i * b.i`, retail's order: 347 here, 0x1f0450 MATCH. Tried and dropped for the input
// length: magnitude3d(input) (0x24590 is exactly retail's block, inlines with the (j2 + k2) + i2 order, 403, 3038 bytes), dot3f 403,
// length_sq3f 403, six unparenthesised spellings 403, three scalar locals loaded k, j, i reproduce retail's x87 block exactly
// (3047 bytes) but are steering locals, 568. The (real) on the history sqrt rounds nothing in ours either: both keep the
// sqrt unrounded into the fadd, and the first sqrt and the maximum are stored once (fstp dword) as in retail.
// Earlier 416 (was 433): 3038 bytes (retail 3047), frame 0x30; left are product sides and register homes in the crosses, the
// direct arm's rows, the low-normal arm and the history row. Closest form so far: `input->i` for `state->input.i` in the direct
// arm's rows and the low arm's projected rows, one settings local for the ground compares: 433 at 3047 bytes, aligned 138 and the ground
// chain exact (mixed reads, not kept).
// This round (fast, positional, with aligned count stack-masked): two normalize calls and the ground arm after the return, as retail
// 616 (the listed separate normalization; aligned 624 in a compile-only harness from 853); flags read from the field at each
// use, one load 607; `(vector3f *)(out + 0xc)` at each use stops the store forwarding; 0xa75d0 inline, xmm and edx not kept
// across it 340 at 3047 bytes; `input` pointer declared first; rotated point2f 439 before the inline; shared rotate/combine
// helpers 638; speed declared before desired 500; `magnitude = speed * magnitude` as the scale 433 (ground chain exact).
// On that 433 form: all 24 parameter orders 433 or 552 (3040 bytes; sides do not move; half lose 0x1f0450); facing pointer in the
// direct arm 447, with the speed first 555, the speed first alone 549; every input read through the pointer 537 (2992 bytes),
// through the field 450 (3050); the direct arm's read through the field alone 461, the low arm's 449, both 423 with one settings
// local for the ground compares and field reads in the two interpolations (a mixed read, not kept); the settings local everywhere 464
// (3035, aligned 211); the field at each use 433 (3037, aligned 270, kept).
// On it: a new `speed` local for the scale 435 (3035), the scale as the helper's argument 473 (3031).
// Earlier 590 (was 590): frame 0x34 versus 0x30 and direct/vector homes remain; retail threads the
// flying test across the desired normalization (eight 0x30bf0 calls, the ground arm and the plain limited
// arm laid out after the return), ours does not (seven calls, all arms in place).
// Round 90: the body moved out of its one-caller forceinline wrapper, its volatile velocity stores, volatile
// gravity flag, size pragma and four one-caller vector helpers removed (582 -> 590, kept as clean-up: the
// casts alone 634, casts and flag 603, pragma alone 582). On that body: shift-form flags 614; the existing
// cross helper for the frame crosses 598. A from-scratch body in retail's map (basis copies, flags in
// retail's order, the magnitude through magnitude3d, settings read at each use) 699-720: the output
// pointer moves to the stack (ret 0xc) and the settings pointer stays in ebp across the normalizations.
// Earlier 582 (was 614): Frame 0x34 versus 0x30 and direct/vector homes remain.
// Earlier 621 from 625: frame 0x34 versus 0x30; direct-bit and vector homes still differ.
// Frame 0x34 versus 0x30; direct-mode carrier and original/limited vector homes remain.
// Earlier: frame 0x34 versus 0x30; direct-bit and vector homes still differ.
// Settings snapshot 631; common step 631; inline depth one 1367; scoped size 924; shared scale 630.
// Ordinary gravity with shared normalization 622; cached mode 648; limited-first 625;
// request bitfields 621; global optimization off 2562; direct scalar lifetimes 623; bitfields plus scalars 626.
// Request-record snapshot 625; inline depth two 621; ordinary gravity on native flags 621;
// shared direct/general delta 621; complete horizontal point copies 630.
// Earlier 614 from 621: frame 0x34 versus 0x30 and vector homes still differ.
// Native enabled test 626; byte flag view 619; low-normal first 618; current-velocity snapshot 625;
// repeated damping 624; native enabled/byte view 629; gravity first 616; byte view/low-normal 616;
// gravity/low-normal 614 kept; gravity/byte view 618.
// Earlier 614 from 614: Frame 0x34 versus 0x30; direct-bit and vector homes remain. Captured-word
// Earlier: frame 0x34 versus 0x30 and vector homes still differ.
// Earlier: Frame 0x34 versus 0x30; direct-bit and vector homes remain. Captured-word
// direct 626; damping 619; gravity 619; all predicates 627; later input magnitude 619 (fast).
// frame 0x34 versus 0x30; direct-mode register and vector homes still differ.
// Native enabled on gravity/low-normal body 624; direct before damping 618; direct distance result 619;
// general distance result 614; masked final gravity word 634.
// Earlier 614 from 614: frame 0x34 versus 0x30 and direct/general vector homes differ. Tried native damping
// Earlier: frame 0x34 versus 0x30 and direct/general vector homes differ. Tried native damping
// direct gravity 618; ordinary local output stores 634; native direct damping gravity 615; native direct
// gravity damping 615; history time snapshot 614; ground vertical value 614; ground vector arm first 629.
// frame 0x34 versus 0x30; direct-mode carrier and vector homes remain.
// Basis capture on current join 631; desired/delta scope 614; scale/subtract value helpers 681;
// later history maximum 614; shared lateral workspace 616.
// Earlier 614 from 614: Frame 0x34 versus 0x30 and direct/vector homes remain. Joint magnitude/desired scope
// 614; normal-only value 685; facing-only value 641; up-only value 632; damping/gravity/direct order 614
// (fast).
// Earlier 614 from 614: frame 0x34 versus 0x30; direct/vector homes remain. Ground-only basis
// 627; direct clipping scope 614; general clipping scope 614; scalar history change 741
// (frame 0x30, 2920 bytes); shared cross products 626 (fast).
// General/history/both value-add publications 659/641/690; disabled-input shared cross 582 (plain,
// kept); final direct reuse 620; final mode/direct reuse 631; per-use flight field 623; four Boolean-
// role names 614 (fast). Keep only the existing cross helper with the distinct local output.
// Earlier: Frame 0x34 versus 0x30 and direct/vector homes remain. Joint magnitude/desired scope
// Earlier: frame 0x34 versus 0x30; direct/vector homes remain. Ground-only basis
// Horizontal delta on retained join 614; signed-word direct/damping/gravity/flying 622/622/624/616.
// Unsigned-byte gravity/direct/damping/all states each 582; input squared-length helper 582;
// consistent active direct crosses 580; in-place history addition 641 (frame 0x30, 2981 bytes);
// byte states with direct crosses 580; flying-only/ground-only direct crosses 580/582.
// Two-point cross gain rejected; original private implementation and inherited qualifiers restored.
// Round 183 existing returned-vector cross for first flying / remaining flying / ground / all flying
// 607/659/590/694; first flying plus ground / remaining flying plus ground / all active / all paths
// 637/689/724/834 (fast). All restored; extra frame dword, direct bit and vector homes remain.
// Round 218, cleaned body: complete native flag observation 623; gravity conjunction 611;
// complete mode observation 625; flag/conjunction 645, flag/mode 605, conjunction/mode 652,
// all 628; all with byte step result 628. Original complete observations and result restored.
// Round 152: Disabled-input weighted forward/lateral/both axis scale helpers 590/610/610; vertical 590 at 3047 bytes, forward plus vertical 590, lateral plus vertical/all/all plus bounded-step helper 610/610/610. No score gain; original complete body and helper boundaries restored.
// Round 220: Separate flight-first/ground-first normalization and ground adjustment 616/607;
// separate normalization continuations 623; branch-produced gravity on those three graphs
// 616/607/623; single magnitude assigned in each mode arm with separate normalization,
// alone/with branch gravity, 647/647. Original clean shared-normalization body restored.
// Round 225: existing scaled-add producers for forward/lateral/both ground projections
// 590/590/590; complete parallel weighted sums in both motion modes 594, with forward/
// lateral/both projections 594/591/602; all with byte step result 602. Original body and
// helper boundaries restored; frame 0x34 and direct/vector homes remain.
// Round 179: direct initial/fallback/both eight-byte library copies 604/612/646; direct shared
// output setter 592; initial/fallback/both copies with that setter 595/600/641; native horizontal
// point with both copies and shared publication 641. Original clean body and helpers restored.
// Folded movement/history/both vector lifetimes 591/594/594; lateral shared across all three paths
// 590; movement/lateral 590; history/lateral 594; all 598; all with bounded declaration first 598.
// History reuse recovers frame 0x30 at 594/3060; captured flags/native enabled/both there 618/594/618.
// Round 235: Existing vector setters for disabled initial/lateral/vertical/initial+lateral/
// initial+vertical/lateral+vertical/all/all plus general output 627/590/600/627/628/600/628/629.
// All restored; the first three-axis forms reach 3047 bytes but retain the extra frame dword.
// Round 411: native setters at bounded initial/fallback/both/history copies
// 590/613/619/716; initial+history/fallback+history/all/all with direct output
// 710/692/686/680. Initial copy reaches retail length without a score gain;
// complete original body, copies, history publication and output receiver restored.
// Round 297: Native flying/ground basis values, shared staged flying crosses and
// their four combinations 646/642/591/666/646/631/666; all with the remaining
// crosses staged 666. Original basis observations, helpers and full body restored.
// Round 195: Native damping/direct consumers 633/612; two-component direct delta
// 589 (one-point gain rejected); both consumers 628; damping-delta/direct-delta/all
// 633/612/628; all with complete horizontal assignment 634. Original flags, vector
// types, copies, helpers and full body restored; frame 0x34 and direct/vector homes remain.
// Round 319: Complete rate/tick/time-receiver snapshots, seven subsets then early
// receiver 593/620/625/615/618/622/624/622; frames 0x34-0x3c versus 0x30.
// All restored; original flag/vector homes and normalization continuations remain.
// Round 48 (lane 9): flying through the mode-bit helper 0x1f1462 590; no `mode` local 592; flags dword and damping
// declared first 594; the enabled test through the flag view 591; one by-value flag-bits copy for all four tests
// 625; contact_cross as a function-like macro 621; 0x1f087b or shape_dot as macros 590/590.
// Round 248: complete native input/result-history/tuning-record field views, seven subsets
// and all with a twice-used history timestamp, 590 each. All types and executable body restored.
// J218: Output-pointer history change/offset/relative difference producers, seven subsets, then both named squared-length nodes: 659/647/723/611/687/672/743/748. Original complete body restored.
// Round 448: Shared direct/general, direct/history, general/history and all-phase
// maximum-change scalar 591/590/590/591; sole mode read at its test on those
// graphs 593/592/592/593. Original limits, mode, vector workspaces and body restored.
// Round 288: Continued magnitude/input squared sum/both/history squared sum/magnitude+history/input+history/all/all with entry magnitude,
// 593/590/593/590/593/590/593/593 (fast). Original complete body, observations, helpers and call roles restored.
// Round 296: Actual bounded-step result long/dword/short/word at its producer, then the same four entry
// declaration lifetimes. Scores 590/590/590/590/590/590/590/590. Original complete body restored.
// Round 232: Branch-owned initial gravity/general-only damping/general-only flying
// scope subsets and complete graph with early bounded-step declaration 610/629/638/626/628/634/637/637.
// All restored; original frame, flag observations and shared normalization retained.
// Round 235: complete movement-scale/history-anchor/both/current+scale/current+anchor/
// all/current/all with split anchor assignment: 623/665/672/627/661/666/621/666. Current-value
// forms revisit the clean store graph; original observations and full body restored.
// Round 296: Actual bounded-step result long/dword/short/word at its producer, then the same four entry
// declaration lifetimes. Scores 590/590/590/590/590/590/590/590. Original complete body restored.
// Round 257: Native coordinate consumers for general delta/bounded scale/publication, seven subsets,
// then all with history publication: 587/587/587/752/752/752/752/764. Individual loops reach
// retail length at 587; the three-point gains are rejected. Original complete body restored;
// frame 0x34 and direct/vector homes remain.
// Round 311: General movement through the existing output-pointer scale, plain/shared difference and
// ordinary/returned-output ownership 590 each; all four with native two-component direct delta 589 each
// (one-point gain rejected). Original body restored; frame, flag homes and normalization continuations remain.
// DL238: Native grounded/gravity-disabled/direct-disabled predicate subsets 1/2/3/4/5/6/7/all plus
// damping-disabled: 604/606/614/605/612/614/627/629. Mutable response-word gravity/plus
// damping/plus direct/all 631/646/645/669, each loses matched 0x1f0450 in reduced controls.
// Complete original body and helpers restored; frame 0x34/0x30, flag and vector homes remain.
// Round 534: complete predicate/direct raw-bounded/general raw-bounded roles, seven
// subsets then early uninitialized direct bounded workspace: 433/433/433/433/433/433/433/433.
// Original complete body restored; damping carrier, raw/bounded homes and product sides remain.
// DH297: Complete direct/positive-normal/low-normal product groups, subsets 1-7,
// then column-owned planar terms: 556/556/437/473/425/417/473/473. Best: the positive-normal and both
// low-normal product groups as ten one-use named product locals, 417 plain (3038 bytes; first difference
// at +0xd, damping in ECX/EDX). NOT kept: one-use temporaries that only steer evaluation order are kept
// only with a match; body restored at 433.
// DL249: Complete existing setters for projected-forward/projected-side/general raw-delta,
// subsets 1-7, then all with history difference: 473/473/431/463/413/411/465/463.
// NOT kept: joint projection gains two; pairs with raw setter gain only in combination
// while their parts regress. Exact-match-only steering; original body and helpers restored.
// F335: native direct clip predicate/direct fallback first/general fallback first, subsets 1/2/4/3/5/6/7
// 360/432/498/359/482/497/481; all with named normalization return 470. NOT kept: one-use
// predicate steers allocation; fallback alone gains one. Frame 0x30 agrees, raw/bounded homes still differ.
// B374: planar bounded producer with native/library raw backup before/after step, alone or
// with general producer: 393/385/388/398 twice; 3034-3035/3047 bytes, frame 0x30.
// NOT kept: reversed producer and length farther from retail; original raw-first body restored at 433.
// DH305: Complete state/settings words and mask predicates on the planar/eight-normalization
// graph, seven subsets then opposite complete-word declaration order: 526/610/562/495/573/609/559/560.
// NOT kept: retail reads both words again at history admission; unsupported observation/predicate
// steering needs a match. Original body restored; damping and raw/bounded homes remain.
// N334: Plain vector component loops at flying/paired ground projections/low-normal output,
// subsets 1-7 514/467/514/418/526/533/616; complete unsigned ordinals 616. NOT kept: the
// low-normal output loop alone 418 plain (frame 0x30, 3037 bytes) is one of seven subsets picked by
// score, the like rows beside it stay written out. Body restored at 433; damping and vector homes remain.
// AC492: Twice-used general normalization return, real/double at producer/entry
// 488/496/488/496; complemented clipping result 433; direct producer with general return 485;
// direct branch-owned result alone/with complemented general result 345/345 (3050/3047 bytes).
// NOT kept: one-use call-result carriers require a byte match. Original complete body restored;
// damping ECX/EDX and raw/bounded homes remain.
// DL251: Plain general bounded-scale/normal-correction/history-publication component loops,
// subsets 1/2/4/3/5/6/7, then unsigned ordinals: 433/433/435/499/433/433/500/500.
// Original complete source restored; no eligible gain.
// B389: Complete native aggregate producers: direct rotation/raw/working, general working/raw,
// direct raw+working, general raw+working and all: 433/433/497/551/433/497/551/584.
// Original raw-first body restored; damping and raw/bounded homes remain.
// DL253: Independent shared general/history output sums 473/435; history difference/offset/relative
// setters 431/433/433; flying desired setter 428; direct two-point difference 572; general unity
// scaled difference 463. NOT kept: gains two/five below the bar; flying setter also shortens away
// from retail. Original raw-first body restored; damping and raw/bounded homes remain.
// B391: Actual external normal/facing/input identities, subsets 1/2/4/3/5/6/7, then
// all with up identity: 346/509/533/477/511/587/513/511. NOT kept: the normal-field
// reference reaches 346 at 3052 bytes by changing existing product scheduling; retail
// does not show that new field-alias lifetime or its projection load pattern. Exact-only
// identities and complete body restored; damping and raw/bounded homes remain.
// Lane 18 r41 (fast): the direct arm's speed read from the field at each use 443 at 3047 bytes (x computed first as
// retail, register-masked aligned 234 -> 143, but speed loads twice where retail loads once), with the step computed
// before the delta 471; the speed local declared first in the arm 480 (3034); the delta products written rotated-first
// 433 (same code); the direct arm's limited renamed to sort before delta, or in both arms, 433/443 (no slot moves:
// retail keeps delta below limited in the direct arm and above it in the general arm, ours the reverse in each).
// Y562: Planar/eight-normalization branch-owned damping/flying/direct admission, subsets
// 1/2/4/3/5/6/7, then late damping: 574/530/629/658/633/639/652/659. Original entry observations and whole body restored.
// NOT kept: all regress; combined predicate scopes also lose the exact caller.
// Y564: Planar/eight-normalization initial/fallback/both scalar direct copies
// 497/593/594; initial/fallback/both library copies 433/433/433; both scalar
// copies with native raw aggregate 594; both overlap-safe copies 586. NOT kept:
// no gain; original full body, raw/bounded homes, helpers and observations restored.
// DL256: Existing cross/dot expansion pairs forced-inline/inline, inline/forced-inline, both forced,
// ordinary/inline, inline/ordinary, ordinary/forced-inline, forced-inline/ordinary and both ordinary:
// 433 each (3037/3047 bytes); every shared user unchanged. Original annotations and full body restored;
// damping ECX/EDX, raw/bounded homes and cross/history schedules remain.
// B409: Declared word-bit consumers for damping/direct/gravity/the three/enabled/
// all four/all with history/the three with history: 427/438/427/425/441/457/575/444.
// NOT kept: six-point leads below gate; combined 425 shortens away from retail to
// 3034/3047. Original word layout, flag producers and complete body restored.
// B411: Complete entry flying/damping/direct/gravity declaration orders on the planar graph
// 441/432/441/434/444/445/445/440; NOT kept: one-point reduction and order-only nonmatches.
// Original observations/body restored; damping ECX/EDX and raw/bounded homes remain.
// M354: Split damping extraction in byte/dword storage, mask at producer/entry/general/consumer:
// 427/412/627/532/464/451/630/557. NOT kept: split predicate transport needs byte equality.
// DH328: Existing staged force-inline cross at disabled/flying/ground subsets
// 436/473/429/436/431/479/431; shared staged cross at every remaining site 431.
// NOT kept: four/two-point leads fall below threshold; length regresses or ties. Full body restored.
// DL261: Ordinary/forced cross templates; native response/history views; actual response/history/both formals: 1135/1135/1135/1135/1135/1135/426/417/433/433/433.
// NOT kept: no exact native form; original complete body and all temporary contracts/types restored.
// M371: Existing coordinate-difference helper at history input/anchor/relative,
// subsets 1/2/4/3/5/6/7, then all with general raw delta: 423/433/435/423/435/441/441/465.
// NOT kept: 423 shortens farther from retail (3034/3047); remaining forms tie or regress.
// Original whole body and helpers restored; damping and raw/bounded homes remain.
// Lane 9 r87 (fast; aligned counts by sequence alignment, base 433/344): up, facing and the low arm's normal read from the field at each
// use, speed read first in the direct arm 416/311 (kept). Each alone 423/313, 424/308, 415/326; the same three with no speed local at
// all, 421/167 at 3050 bytes (the closest shape, retail's rotated roles in the direct arm; speed loads twice where retail loads once);
// speed local after rotated 460/356; speed alone removed 443/189 (3047). Identity pointer locals at the top, 1-7, on the base
// 428/427/431/559/420/473/423, repeating every 8, with no speed local 423/424/427/561/558/548/429 (548 is 3047 bytes, aligned 157), with
// speed first 416/496/593/583/502/499/492. rotated.x and y as scalars 581/560; product sides in delta or limited declared first 421.
// On the kept form: restoring up, facing, the low normal, up and facing 416/416/420/499; the low facing removed too 447.
// J254: Plain history input/anchor/relative component-array producer loops, subsets 1/2/4/3/5/6/7 then
// unsigned ordinals: 601/556/556/469/469/563/546/546. All preserve matches but grow to 3090-3103
// versus 3047. Original complete body restored; damping ECX/EDX, raw/bounded homes and
// cross/history scheduling remain.
// Lane 9 r89 (fast): the layout already follows retail's calls and arms line for line. Flags in all 24 orders: flying, direct, damping, gravity 412 (entry block retail's but
// one store; a gain of 4, not kept), flying, direct, gravity, damping 415, others to 500. On it: input pointer after the flags 417 (entry exact, 3037 bytes), first arm's cross through
// 0x1f087b 577, staged 573, up pointer 419, facing pointer 417; identity locals 1-7 415/490/584/574/493/493/491 (register-masked aligned 182/174/182/151/128/129/171 from 173); scaled before left 430;
// step after limited 412 in the direct arm, 422 in the general arm; desired before magnitude 412; scale expression as the helper's argument 493. Base identity locals 416/496/593/583/502/499/492.
// Round 91 (m3 lane 9, fast): the shared cross helper's products written with every operand pair swapped, only the
// second of each pair swapped, only the first swapped 416/416/416 (same code everywhere: VC orders the product
// operands itself; retail puts up.k ahead of facing.i/j where ours puts it after); the flags declared in retail's
// computation order (damping, direct, gravity, flying) 427; the input pointer declared after the flags 421 (3037
// bytes). The call sequence (eight 0x30bf0 calls, 0xa75d0, both `ret 8`) and the block layout agree with retail.
// Round 226 (lane 3, fast, base 347; 0x1f0450 matched in each): re-measured on the 347 body, the flags declared flying, direct,
// damping, gravity 343 (the flag block and damping's EDX become retail's; first difference +0x31, the input pointer's lea scheduled
// before the gravity spill, then the first cross's product sides; a gain of 4, not kept), flying, direct, gravity, damping 346; on
// the first order the input pointer declared after the flags 346 (3051 B; r89 had 417 on its form); the general arm's input length
// through magnitude3d 587 (3025 B; 403 on the 358-era body), with the first order 583.
// Round 178 (m3 lane 4, fast; aligned = difflib count with addresses masked, 152 here): left are product operand
// orders (retail loads the state field first in the crosses and the flying arm's 0x1f087b products), the input
// length's x87 load order (retail k, j, i), the low arm's two projections' schedule, the damping flag's register
// (retail EDX, computed first) and the delta/limited homes in both arms. Tried: `gravity = false` written in each arm
// of the general step test (no limited_step bool) 516 (aligned 278); that with the short-step arm first 517 (285); the
// general arm clamping delta from the normalized copy (no copy back, delta used after) 574 (285); the direct arm the
// same way 566 (3037 bytes, aligned 175); both 557 (297).
// Round 183 (m3 lane 4, fast; aligned = difflib count with addresses masked, 152 here, register-masked 98): retail
// tail-shares the first arm's out.k store with the general arm's (its first arm jumps to 0x1f0f58, the 5 bytes of the
// length gap); ours stores the gravity flag after that store, and the general arm's k sum commutes into xmm2 (`addss
// xmm2, [eax+8]`, retail `movss xmm0, [eax+8]; addss xmm0, xmm2`), so the tails differ. Retail's general limited shares
// desired's slot (0x20) and delta takes 0x2c; ours the reverse (and the direct pair is swapped too). Tried: `gravity =
// false` at the top of the first arm 346 (aligned 152; the flag store lands before the out.k store as retail, a
// statement order only, not kept); with the general output through vector3f_add 468 (3047 bytes, aligned 154; the
// history sum then takes retail's `addss xmm0, [edi+0x64]`, the k sum still commutes); delta written from desired with
// no scaled vector 391 (aligned 211, homes unchanged); vector3f_add(&difference, out + 0x64, &change) 346 (same code);
// desired reused as the bounded copy (diagnostic) 514 (general delta takes 0x2c but every other slot moves);
// vector3f_scale into delta, then `delta.i -= current->i` per row 351 (3053); on the first-arm form, the general
// arm's k row as `limited.k + current->k` 346 (same code: the sum still commutes into xmm2).
// MiniMax S (11-11): no new form, no lower score (347): the entry block still extracts the damping bit into ECX
// where retail uses EDX and is one `mov ecx, eax` short, retail stores the gravity byte before its `lea ebp` where
// ours stores it after, and the two cross products that take their operands the other way round belong to the
// shared contact_cross helper, which nine matched functions in this file use.
// MiniMax S (11-10): no new form, no lower score (347): the entry block still extracts the damping bit into ECX where
// retail uses EDX and is one `mov ecx, eax` short, and retail stores the gravity byte before its `lea ebp` where ours
// stores it after. The recorded flag-order sweep (412-500) and the flag widths recorded above never beat this body.
// Round 170 (m3 lane 6, fast, 0x1f0450 MATCH in each): the history parameter typed as the caller's `s_shape_state *` (its +0x10
// vector typed) 347 (same code); magnitude3d(input) with a `__forceinline` or an `inline` declaration in this file 587/587 (still
// called out of line, as the plain call: retail's input-length block is 0x24590's own code, ours never expands that function
// here; its file was held by another lane this round). On the 347 body: the direct arm's speed read from the field at each use
// 437 (3053 B), the ground arm's facing read from the field (no pointer local) 415 (3047 B), the low arm's normal read from the
// field 350, both 364, the direct arm's rotation rows through `input` 570 (3029 B). Diagnostics (not kept): 1-8 unused initialised
// locals at the top 347/478/579/575/490/479/474/474; magnitude3d with 0-7 of them 587/584/592/599/611/603/599/588. Seen in the
// listing: in the first cross retail makes up.k the loaded operand of both products it is in, ours the memory operand.
// m3 lane 4 r191 (fast with 0x1f0450/0x24590; aligned/masked 186/90 at 347): a new no-argument inline tick-step getter for
// the four `* g_510c54->rate` reads (a new helper, match-only): on this body 541 (3048 B, masked 77), with both magnitude3d
// lengths 356, with the input length only 346 (3052 B, masked 79), with the history length only 553 (3047 B); the existing
// game_ticks_to_seconds(1) instead, on the both-lengths form, 585 (2 lines from it); `getter * x`: same code. On the 346
// form: flags flying, direct, damping, gravity 342; `gravity = false` at the top of the first arm 345; both 341 (aligned
// 171, masked 79); on 341: the input pointer after the flags 344, the history length through magnitude3d 351,
// `flying || !limited_step` 523, the direct arm's speed per use 434, the low arm's normal from the field 421 (aligned 163).
// The masked residue stays: the crosses' and low arm's product sides and the history block's x87 order.
// M3 lane 11 r95 (fast with the file's functions and 0x24590; base 347, masked aligned 82): the flags declared flying, direct,
// damping, gravity with `input` declared after them and `gravity = false` at the top of the first arm, together, 345 (3051 B,
// masked 84; the entry block through the `lea ebp` is then retail's; a gain of 2, not kept); the general arm's step scaling
// through the existing vector3f_scale(&limited, step, &limited) 469 (3048 B, masked 71: the history block's change.i add
// becomes retail's in-place `addss xmm0, [edi+0x64]`, but the low arm's products reschedule); that with the three entry
// forms 467 (3047 B, masked 73; the first arm now stores the gravity byte before out.k as retail, but the general arm's k
// sum still commutes into xmm2, so the 5-byte k-store tail is not shared and the low arm is 5 B short); that plus
// magnitude3d(&change) for the history maximum 561 (3047 B, masked 110); the general arm's output rows through the existing
// vector3f_add(current, &limited, out + 0xc) 469 (3047 B, masked 86); the general delta through the existing
// vector3d_from_points3d(current, &scaled, &delta) 352 (3052 B, masked 82). Body restored.
// Round 425: multi-use direct/flying/positive-normal/low-normal input weights,
// mutable 528/527/477/405; immutable 528/527/477/405. NOT kept: no exact native result;
// original input observations and complete body restored. Damping carrier and
// raw/bounded homes remain.
// M3 lane 2 r79 (fast with the file's functions; base 347, register-masked aligned 127): the flying arm's desired vector
// through vector3f_scale(&forward, input.i) and vector3f_add_scaled(&desired, &left, input.j) with `desired.k += input.k` 564
// (3047 B but frame 0x28 for 0x30); the low-normal arm's projected and side vectors through vector3f_add_scaled (forward/left
// plus normal times the plane offset) and vector3f_scale 429 (3057 B); one `normal` pointer for both ground branches 352 (3049
// B); the final gravity bit as one ternary store 355 (3049 B); the flying arm's first cross through contact_cross in place of
// function_1f087b 469 (3048 B, masked 120). Re-measured on this base, same code (347): the general arm's bounded vector declared
// before delta, or renamed to sort before it; retail's delta/bounded slots (0x2c/0x20, ours 0x20/0x2c) follow neither. Both
// lengths through magnitude3d via the `input` pointer, re-measured, 585 (3027 B; the low arm then reschedules).
// m3 lane 8 r164 (fast with 0x1f0450, MATCH each time; base 347): one `vector3f *velocity` for out + 0xc at all 15 uses 592
// (3035 B); the general arm's three output rows as `limited.x + current->x` 347 (same code); the step read before the scaled
// vector 360; the step test as `step < length` 347 (same code); `magnitude *= state->speed` 347 (same code). Diagnostic (reverted): without the gravity subtraction the
// general arm's k row still adds into XMM2 (520, 3019 B), so the commuted `addss xmm2, [eax + 8]` is not caused by that
// block. Retail computes that row into XMM0 like the j row, which lets the first arm's `movss [edi + 0x14], xmm0` jump into
// it (0x1f09dc -> 0x1f0f58); ours keeps the store in each arm, and the one-instruction shift covers about 170 lines.
// P472: Independent immutable rotation/planar raw/spatial raw/ground basis/projected/side/history difference/history offset producers
// 347/347/347/347/347/347/347/347. NOT kept: no exact native producer ownership; original complete body restored. Damping carrier and raw/bounded homes remain.
// m3 lane 1 r102 (fast unless marked; masked = aligned count with registers and offsets masked, base 68), kept 347 -> 234
// (plain, 3047 B = retail's length): the direct and general arms' output rows through the existing vector3f_assign (the
// existing real_point3d_set at the same sites gives the same 234). Masked rises to 80: retail stores each row as it is
// formed in both arms, ours now forms the three sums first; the drop is the arms reaching retail's lengths, which realigns
// the rest. Retail's first arm still shares its out.k store with the general arm's (retail's k row in XMM0). Tried: the
// general arm only 543, the direct arm only 559 (3037 B); on 234: the flying arm's desired rows through vector3f_assign
// 371 (3051 B), the history difference 505 (3057 B), the final output rows 234 (same score); magnitude3d(input) for the
// input length 297 (3036 B, masked 109), magnitude3d(&change) for the history maximum 509 (3057 B), both 488 (3047 B,
// masked 122).
// m3 lane 8 r166 (fast with 0x1f0450 and 0x24590, both MATCH; base 234, aligned 194, registers and offsets masked 90): the
// direct arm's rotation written into the two delta rows (no `rotated` local) 457 (3053 B); the low arm's side vector through the
// existing vector3f_add_scaled(&left, normal, d2, &side) 504 (3056 B); the low arm's desired rows through
// vector3f_add_scaled(&projected, &side, input.j, &desired) with the k row finished as `(desired.k + input.k) * 5.0f` 255 (3037 B);
// the flying arm's desired as vector3f_scale(&left, input.j), then vector3f_add_scaled(&desired, &forward, input.i) and
// `desired.k += input.k` 514 (3054 B); the first arm's three terms scaled at each use (`input->i * state->speed`, no `scaled`
// vector) 275. Same code (234): the second rotation row with its terms the other way round (`facing.i * input.j + facing.j *
// input.i`) in the ground arm or the direct arm (retail computes that product first in both, but VC orders the sum itself);
// the flying arm's two zero tests as `!function_30bf0(&left)`.
// M3 lane 14 r95 (fast with the file's 13 functions, all unchanged): on this base the existing vector3f_add(current, &limited,
// out + 0xc) for the general arm's output 540 (3047 B) makes that arm's tail retail's row by row (XMM3, XMM0, XMM0) and the
// first arm then tail-merges into its k store as in retail, but the direct arm's vector3f_assign k store merges there too;
// with the direct arm's rows as three assignments as well (the listed 469 form, re-measured) the direct arm's k row is retail's
// and x/y take XMM1/XMM0 for retail's XMM2/XMM1 with the delta/limited homes swapped; on that 469 form: both lengths through
// magnitude3d 580 (3031 B), the direct arm's speed read from the state at its uses 545. On this body: speed read at its uses
// 429; the speed products as `rotated.x * speed` 234 (same code). Lead: the 469 form's direct arm (speed loaded after the
// facing.i * input.j product, the speed register scaled by a copy, delta below limited) is what still shifts the rest.
// P503: Independent general initial/fallback, history and paired basis copies, memcpy then memmove:
// 234/554/234/546/232/339/234/614. NOT kept: The native-sized memcpy copies tie 234; history memcpy gains only two
// at 3050 bytes, and all overlap-safe copies regress. No native damping or raw/bounded home recovery. Original
// complete executable body restored.
// P513: Actual history admission positive/complement/nested/branch-produced, then prior-tick validity
// positive/complement/nested/branch-produced: 484/484/234/508/484/484/234/499. NOT kept: no exact damping/vector
// recovery; original observations, copy boundaries, helpers and complete body restored.
// P515: Independent canonical damping/direct/flying/gravity enumerations, positive then complementary:
// 313/235/237/337/623/635/630/626. NOT kept: no exact native flag/vector residence; original
// observations, helpers, arithmetic and complete executable body restored.
// P518: Direct raw/bounded library initial/fallback/both, scalar initial/fallback/both,
// overlap-safe initial/fallback on the native-length setter graph: 234/234/555/561/588/597/576/574.
// NOT kept: no exact raw/bounded residence; original complete body restored.
// P520: Standard general delta/history-input/anchor/relative/reconstruction/history-copy/bounded-copies/complete history coordinate providers:
// 565/523/375/636/633/341/551/698. NOT kept: no exact native storage/provider recovery; original complete body and helpers restored.
// P522: Immutable damping/direct/flying/bounded-step/all decisions, real input/history/both root APIs:
// 234/234/234/234/234/305/234/313. NOT kept: no exact damping/vector recovery; original complete body and helpers restored.
// M3 lane 4 r202 (fast with 0x1f0450/0x24590, both MATCH; base 234): the damping factor written at its two uses 433
// (3049 B); the first arm clearing gravity just before its last add-scaled (retail stores the byte before the out.k store
// it shares with the general arm) 233 (3047 B, a gain of 1), with the flags declared flying, direct, damping, gravity 229
// (first difference +0x31), with the general arm's rows as three statements 559 (3037 B), with both arms' rows as
// statements 346 (3052 B); the direct arm's limit test as `<= step` with the arms swapped 237; the direct arm's step
// computed before delta 577 (3031 B). Compile-only: all 64 operand orders of contact_cross's six products give the same
// code. Left: the general arm's k sum ends in XMM2 (retail XMM0), so the first arm's out.k store is not tail-shared.
// P524: Actual full-width contact flags dword/unsigned-int/long/int, admission byte byte/signed-char/char, both native fields:
// 234/234/557/557/234/234/234/234. NOT kept: no exact native storage recovery; original record declarations, helpers and full body restored.
// P526: Entry damping/direct/flying/gravity values from full Boolean arms, then false-initialized true arms:
// 580/576/576/576/582/634/631/584. NOT kept: unmatched entry-result transport; no native damping/vector recovery.
// Original complete executable source restored.
// M3 lane 14 r100 (fast with 0x1f0450 and 0x24590, both MATCH; base 234): re-measured r95's 469 form (the general arm's
// output through vector3f_add, the direct arm's rows as three statements) 469; on it the first arm clearing gravity before
// its last add-scaled 468: the first arm still keeps its own out.k store, because the general arm's k row commutes into the
// limited register (`addss xmm2, [eax + 8]`; retail `movss xmm0, [eax + 8]; addss xmm0, xmm2`), so there is no common tail
// to cross-jump into. The direct arm's speed declared after the rotation rows (retail loads it after the third product)
// 558 (3050 B), on the 469 form 318 (3048 B; the rotation products then load facing.i first); the direct arm's `limited`
// declared before `delta` 234 (same code: the delta/limited homes 0x14/0xc stay, retail 0xc/0x14).
// P540: Complete scalar-SSE planar rotation, planar/general deltas and additive setter inputs, 701/698/681/747/750/749/792/893.
// NOT kept: changed prologue and larger frame/extent; original complete source restored.
// P559: Actual planar/general raw-bounded pair records, both field orders independently and all four pairs:
// 506/506/487/487/503/503/503/503. NOT kept: unmatched grouped workspaces; frame 0x30 agrees but native
// damping and raw/bounded/output-tail residence remains unresolved; original independent workspaces and
// complete body restored.
// P572: Paired slope interpolation numerator/denominator/complete-adjustment nodes, seven
// subsets, then a complete ground-adjusted magnitude result: 481/481/479/363/363/373/370/520.
// NOT kept: all regress; native damping and raw/bounded homes remain. Original arithmetic,
// observation boundaries, helper calls and complete body restored.
// M3 lane 1 r113 (fast with 0x1f0450/0x24590, both MATCH; base 234): the general arm's `limited` declared, uninitialised, above
// `desired` and assigned from delta later 234 (same code, homes unchanged); desired scaled in place with delta taken from it (no
// `scaled`) 501 (3057 B); the low arm's cross taken from the `forward` copy 380 (3053 B); the direct arm's delta through the existing
// vector2d_from_points2d from a speed-scaled 2-D `desired` 491 (3056 B); the low arm's cross written ahead of the forward copy 348
// (3070 B). Seen in the listing: retail's general delta shares the flying arm's forward slot (0x2c) and limited shares desired's
// (0x20), ours the reverse; the history block's change/relative/offset slots agree; the direct arm's `speed * rotated.x` keeps speed
// as the destination in retail (`movaps xmm2, xmm3; mulss xmm2, xmm0`) where ours multiplies into the dying rotated.x.
// M3 lane 8 r175 (fast with 0x1f0450/0x24590/0x2b400/0x30bf0/0xa75d0, all MATCH; control 234, difflib-aligned 158, register-
// masked 59): the direct arm's output as three statements, i, j, then k (retail computes and stores them in that order, ours
// evaluates vector3f_assign's arguments k first) 543 (aligned 191, masked 81: that arm and the first arm's shared out.k store
// become retail's, but the flying arm's second cross block moves); with the general arm's output through the existing
// vector3f_add(current, &limited, out) 469 (aligned 153, masked 55; only its k row still commutes into limited's register,
// `addss xmm2, [eax + 8]`, so the first arm keeps its own out.k store); vector3f_add(&limited, current, out) there 469 (same
// code); on the body, the first arm clearing gravity as its first statement 233 (a one-point gain); all three together 468
// (aligned 153, masked 55). Body unchanged.
// M3 lane 2 r95 (fast with 0x1f0450/0x24590/0x30bf0/0x1f1e50/0x1f1ee0, all MATCH; base 234): the contact flags word as
// 1-bit fields beside the dword (bits 0, 1, direct, gravity, damping) read through TEST_FIELD_BIT for the three entry
// flags 232 (3050 B, entry unchanged: damping still in ECX); every flags test through the bits 599 (3025 B, first +0x6);
// the bits with `gravity = false` ahead of the first arm's last add-scaled 231 (3050 B); the bits with the flags declared
// flying, direct, damping, gravity 228 (3050 B, first difference +0x31: the damping bit then takes EDX as retail; under the
// bar, a declaration order, not kept). On the 469 form (re-measured 469): the direct arm's `limited` renamed `bounded`
// 469 (identical listing: names do not place the delta/limited slots, retail delta +0xc, limited +0x14, ours the reverse).
// Flag mask before the shift for damping, direct movement and gravity, singly and in each pair,
// then all three and all four including flying: eight at 234. NOT kept: the compiler emits the opening
// comparison with damping in ECX, the same gravity spill order and the same raw and limited homes.
// one vertical store across all motion arms 545;
// all-arm vertical store with vector sum 419;
// shared disabled/general vertical store 627;
// direct-first shared vertical store 630;
// shared store with earlier disabled vertical value 597;
// shared disabled/general store with vector sum 322;
// all-arm vertical store with earlier disabled vertical value 547;
// direct-first shared store with vector sum 622;
// Original body restored.
// P599: Damping ECX/EDX, gravity-spill order and the reversed raw/bounded homes remain.
// planar selected pointer by branch 321.
// planar selected pointer by conditional 572.
// planar selected whole value 536.
// planar component selection 586.
// spatial selected pointer by branch 586.
// spatial selected pointer by conditional 576.
// spatial selected whole value 610.
// spatial component selection 491.
// NOT kept: All eight selection forms raised the score. Both original workspaces and fallback copies are restored.
// N408: Separate gravity delta or selected gravity delta 486/486. Current vertical speed accumulated
// after those two forms 495/495. In the general/direct/both branches 486/485/241.
// Gravity branch owns the accumulated vertical output 558. NOT kept: all regress.
// First and general arms still use separate vertical stores.
// M3 lane 13 r107 (fast with 0x1f0450/0x24590, both MATCH in each; base 234, difflib-aligned 194, masked 109): what places the
// delta/limited homes. The general delta through the existing vector3d_from_points3d(current, &scaled, &delta) 485 (3052 B, homes
// unchanged: an out-parameter of an inlined helper does not move it); the general copy/normalize/scale-or-restore block as a new
// three-argument inline helper 244 (same homes, a new one-caller helper); the general output through vector3f_add with the direct
// rows as statements, re-measured, 469 (aligned 190, masked 89), with the flags flying, direct, damping, gravity, input after them
// and the first arm clearing gravity first 469 (masked 92), those with both lengths through magnitude3d 567 (3033 B, masked 140);
// 1-7 unused locals on the last two (diagnostic) 413/489/505/496/496/485/582 and 465/469/568/565/469/472/484: no count comes near.
// The direct delta as two real scalars 591 (3024 B): the scalars take retail's 0xc/0x10 and limited retail's 0x14, but the copies
// then go through XMM where retail copies through EAX/ECX (an aggregate copy). The direct arm's limited as a 12-byte vector filled
// and normalized through its first two members 482 (3053 B): delta takes retail's 0xc, limited 0x2c (retail 0x14). One function-
// scope vector serving as limited in both arms 496 (3058 B, aligned 185): the direct delta 0xc and limited 0x14 and the general
// delta 0x2c are retail's, the general limited sits at 0x14 (retail 0x20, desired's slot). Two function-scope vectors in either
// order, or one at function scope and one in its arm, 482 each (same code as the in-arm 12-byte form: scope and declaration order
// place nothing, sharing one variable between the arms does). The general arm reusing desired as the working copy 439 (3051 B:
// desired then takes 0x14 and the flying left 0x20), with the 12-byte direct vector 441. Lead: the 8-byte slot at 0xc goes to the
// only 8-byte aggregate when the other one is 12 bytes, and a variable live in more arms sorts to the lowest 12-byte slot; retail's
// general limited shares desired's slot without being desired. Body unchanged.
// M3 lane 11 r116 (fast with 0x1f0450/0x24590/0x30bf0/0xa75d0, all MATCH; base 234, difflib-aligned 158 with addresses
// masked): the direct arm's rotated.y with its two terms the other way round (`facing.i * input.j + facing.j * input.i`:
// retail computes the facing.i product first and adds it into the facing.j one) 234; the positive-normal arm's desired.j the
// same way 234; both 234 (same code each: VC orders the sum's operands itself); the direct arm's output as three statements
// i, j, k, re-measured, 543 (aligned 193); that with the flags declared flying, direct, damping, gravity, the input pointer
// after them and the first arm clearing gravity first 543 (aligned 192; the first difference moves to +0x3d, the entry
// block exact). Body unchanged.
// MiniMax G (11-18): no new form, no lower score (234); `contact_cross` writes its three products in the operand order the
// other matched functions in this file use, while retail's first arm reverses only the two `a->j * b->X` products, and the
// shared helper cannot be changed without moving the functions that already match; the damping's first extraction, the
// vector homes and the vertical output tail also still differ.
// MiniMax A (11-18): no new form, no lower score (234); what still differs is the damping's first extraction (ours keeps it in
// ECX), the vector homes and the vertical output tail; the homes only move when the arms' shapes change, which raises the
// score, so the body stands.
// gravity result assigned in each motion path 604; gravity defaults off until an active path selects it 660;
// gravity result selected with the bounded step 597; gravity admitted by the enabled and gravity flag mask
// 558; named enabled decision shared with gravity admission 628; gravity selection at the final vertical sum
// 236; gravity and plain vertical values selected before the output sum 486; bounded vertical value with an
// optional gravity correction 486. The final vertical conditional is closest at 236 and retains retail length
// and the same entry mismatch. The other forms score 486 to 660. All four matched controls hold. Opening
// executable source restored.
// Entry contact-word snapshot 610; scoped settings/contact reads 630; shared motion mask
// with disabled/direct first 614/650; three-way motion selection 628; general before direct 612;
// enabled-input dispatch 635; gravity retained from bounded-step admission 453. NOT kept: all
// scores rise and the original damping extraction and vector-home differences remain.
// M3 lane 7 r184 (fast with 0x1f0450 and 0x24590, both MATCH; control 234, aligned 158): 1..12 dead locals (diagnostic)
// 358-561, never below 234 (this body already sits in the best symbol state); the four flag declarations in all 24
// orders, with the input pointer before or after them (47 forms): best flying, direct, damping, gravity 230 (the damping
// bit then takes EDX as retail; first difference +0x31, the gravity spill store after the input lea), flying, direct,
// gravity, damping 233, the rest 235-265; that best order with the input pointer after the flags 246 (the entry block
// exact to +0x3d, but the cross and scale product sides flip); 1..10 dead locals on either of those two 352-562.
// Not kept: a declaration order picked by score, four under the bar.
// M3 lane 11 r120 (fast; base 234, difflib-aligned 192): K initialised dead locals at the top (diagnostic, reverted),
// K=score: 1=484 (3053 B), 2=481, 3=364, 4=366, 5=358, 6=362, 7=560 (3040 B), 8=561, 9=477, 10=481, 11=364, 12=366, 13=358,
// 14=362, 15=560, 16=565, 18=481, 20=500, 22=497, 23=429, 24=555, 26=501, 28=500, 30=497, 31=429: no count comes near, so the
// operand orders and homes that differ are not a symbol-count offset (the current numbering is the best state).
// Trials (fast with 0x1f0450 and 0x24590, both MATCH): the first arm's left through the shared cross3f 234 (same code);
// through cross3f_staged 501 (3057 B); through this file's function_1f087b 505 (3057 B); the first arm's three output rows
// through a `vector3f *` local for out + 0xc 589 (3027 B); the direct arm's rotation and the positive-normal arm's desired.i/j
// (the same planar rotation of the input by the facing) through one two-caller file-local helper writing a point2f, plain
// `inline` or forceinline, 489 each (3047 B: the helper's bound parameters shift the numbering as K = 2 does).
// M3 lane 12 r143 (fast with 0x1f0450 and 0x24590, both MATCH; control 234). Retail's tail structure: the first arm clears
// gravity and cross-jumps into the general arm's `movss [edi + 0x14], xmm0`; the direct arm stores i, j, then k from XMM1
// and jumps past it; the general arm stores each row as formed (XMM3, XMM0, XMM0, current loaded first). The cross-jump
// needs the general k row in XMM0; ours commutes it into the dying limited.k (`addss xmm2, [eax + 8]`) whenever both arms
// are row statements. Forms: a `vector3f const *up` for the first arm's cross and last add-scaled 429 (3052 B); a facing
// pointer for its cross and scale 429 (3052 B); one `vector3f *velocity` for its three helper calls 591 (3027 B); the
// general arm as three row statements 559 (3037 B: its tail is retail's, but the direct arm's k store merges as well);
// both arms as row statements 347 (3052 B; 1-8 unused locals on it 347/478/579/575/490/479/474/474, the k row commutes at
// every K); output-form grid, direct rows / vector3f_assign / real_point3d_set by general rows / vector3f_assign /
// vector3f_add either order / real_point3d_set: 234-559, retail's merge pattern only with direct rows and general
// vector3f_assign or real_point3d_set (543 each, general rows not interleaved). LEAD: both arms as row statements and the
// direct arm's speed read at each use (no `speed` local) 437 (3053 B), with the speed-scaled point named `desired` and the
// delta through the existing vector2d_from_points2d 398 (3049 B): first arm merged, direct not, general rows retail's, and
// the direct arm after the normalize call retail's but for the delta/limited homes; left is speed loaded twice (retail
// loads it once into XMM3 and copies it), two bytes that shift the rest. Every `speed` local brings the commuting k row
// back: declared first 347, after rotated 456, assigned late 456, function scope assigned in the arm 456, const 347,
// renamed 347, scoped around the two products 569, with the 2-D helper 445, products written rotated-first 347; with the
// one-use `maximum` passed straight 442 (347 on the plain both-statements form). Also: step before delta 560, limited
// declared before delta 347, the rotation's second row written the other way 347.
// M3 lane 13 r118 (fast with 0x1f0450 and 0x24590, both MATCH; control 234): retail's direct arm loads speed once and
// scales through a copy (`movaps xmm2, xmm3; mulss xmm2, xmm0`, then `mulss xmm3, xmm1`), the shape of a scale passed as
// an expression to an inline scale helper. On the direct arm's output as three row statements (re-measured 543), a new
// file-local 2-D scale helper (result = s * v per row, no speed local): into a `scaled` point with delta as two rows 442
// (3035 B); scaling `rotated` in place, delta from it, 423 (3051 B: that arm is then retail's instruction for instruction,
// but for its delta/limited homes, +0x14/+0xc against retail's +0xc/+0x14, and the rate pointer in EAX for EDX); into
// `scaled` with delta through vector2d_from_points2d 427 (3051 B); the helper with the arm's vector3f_assign kept 469 (3051
// B). On the in-place form, the flags declared flying, direct, damping, gravity with the input pointer after them 422 (3050
// B, entry block exact, first difference +0x3d), with gravity cleared first in the first arm too 422 (same code).
// Diagnostic dead initialised locals (reverted), 1-8 on the in-place form 425/425/570/437/495/493/383/369, 1-15 on the 422
// form 422/419/557/435/484/486/378/372/375/368/557/435/483/378/486. Left on the 422 form: the first and flying crosses'
// operand sides, the input length's x87 loads (retail k, j, i), the general arm's limited registers (XMM1/2/0, retail
// XMM0/1/2) and homes, the history add's side. LEAD: a 2-D counterpart of vector3f_scale for the direct arm (new, so match-only).
// M3 lane 15 r106 (fast with 0x1f0450/0x24590/0x30bf0/0xa75d0, all MATCH; base 234, aligned 194, stack- and register-masked
// 119): the four flag bools as `(bool)((x >> n) & 1)` 232 (3050 B; two points, not kept); the contact flags read once into a
// `dword flags` local 614; both lengths through magnitude3d (`&state->input`, `&change`) re-measured 485 (3047 B, masked 186);
// only the history maximum 509 (3057 B, masked 125); only the input length, through `input`, 297 (3036 B, masked 144).
// Diagnostic: 1-16 initialised dead locals on the both-magnitude3d form 594-617 (2994-3013 B), none near. All restored.
// M3 lane 13 r123 (fast with 0x1f0450 and 0x24590, both MATCH; control 234, difflib-aligned 194, register-masked 109): what
// places the two delta/limited pairs. The general arm's fallback copy written member by member (`limited.i = delta.i` ...) 461
// (3026 B): the three fallback reads then come straight from delta and the homes become retail's (delta +0x2c, limited +0x20),
// but retail's fallback is the aggregate copy with a reload, so that is not its source; the initial copy member by member 460
// (3038 B, homes unchanged); either fallback copy removed (diagnostic) 295/593, homes unchanged. One function-scope vector for
// the general delta and the history change 488 (3053 B: it takes +0x20, the bounded copy stays +0x2c); delta declared at
// function scope 234 (same code). The general delta scaled into place and then reduced by the current velocity 501, written
// from desired with no scaled vector 499, desired scaled in place 501, desired serving as the delta too 523 (each 3057 B, the
// bounded copy still +0x2c). The small helpers retail expands here, together: a file-local tick-length getter for the four
// rate reads 568 (3030 B, aligned 199, masked 91); the getter with the input length through magnitude3d 557 (aligned 185),
// through the input pointer 560, with the history length 568, with both 566/560 (aligned 227/246); both lengths without the
// getter, re-measured, 485 (aligned 280). Body unchanged.
// M3 lane 15 r109 (fast with 0x1f0450/0x24590/0x30bf0/0xa75d0, all MATCH; control 234): retail's low-normal arm loads the
// basis side first in four of the cross's six products (state->basis.k read as [esi + 0x120], the rest through the lea),
// ours the up side; the input length is magnitude3d's inlined block. The low arm's cross through the shared cross3f 234
// (same code: helper text order does not reach the products); the low arm's cross on the `forward` copy 380 (3053 B); the
// basis copied after the cross 348 (3070 B); the input pointer declared after the four flags 250; no input pointer, every
// read through state->input, 543. Body unchanged.
// Velocity binding throughout/in history 589/495; carrier contribution binding 474; returned scale
// destination 587; gravity clear before both additions 233; velocity binding with clear before
// vertical add 590; staged disabled velocity 635; returned scaled input 617.
// NOT kept: the one-point gain is below the keep threshold. The staged disabled result changes caller
// 0x1f0450, and the bindings and returned pointers leave the damping register and shared vertical
// store unresolved.
// M3 lane 7 r193 (fast with 0x1f0450 and 0x24590, both MATCH; control 234): the input pointer between the flag
// declarations (untried middle positions; f = flying, d = direct, m = damping, g = gravity, i = input): f i d m g 244,
// f d i m g 230 (the r184 best's code: damping in EDX, first difference +0x31, the first arm's two `up.k` products and
// its last scale row still load the other side first), f d m i g 262; the first arm's scale reading `&state->input` in
// place of the pointer 486 (3055 B), that on f d i m g 482. Body unchanged.
// M3 lane 11 r134 (fast with 0x1f0450, 0x24590, 0x30bf0 and 0xa75d0, all MATCH; control 234, aligned 194): the direct arm's
// bounded pair renamed `bounded` or `clamped`, or its delta renamed `velocity_change` 234 each (same code: names do not swap
// the delta/bounded homes, retail +0xc/+0x14, ours +0x14/+0xc); the input as a `vector3f const &` in place of the pointer 234
// (same code); the general arm without the step flag (gravity cleared in the fallback arm and under `if (flying)` in the
// bounded arm) 549 (3049 B).
// M3 lane 12 r159 (fast, control 234 at 3047 B): the flags read through a `dword const &` bound to the field 484 (3053 B);
// the damping bit named and read through a `bool const &` 484 (3053 B); a redundant `gravity = false;` at the top of the
// first arm as well as at its end 234 (same code: the store is dropped); kept: the flying bit through the existing
// forceinline 0x1f1462 mode-bit helper (re-measured on this body; 590 on round 48's) 234, same code, in place of its body
// written out; that without the `!= 0` 234 (same code). Left as before: the damping bit's first extraction in ECX (retail
// EDX), the crosses' operand sides, the expanded input length, and the general arm's k row in XMM2.
// MiniMax A (11-20): no new form, no lower score (234); the first arm's cross still differs in one product's operand order (retail reads facing.j * up.k where ours reads up.k * facing.j), and writing the six products out gives 529.
// M3 lane 6 r217 (fast with 0x1f0450 and 0x24590, both MATCH; control 234, aligned 158, masked 73): the contact flags word
// read once into a dword local for its five uses 553 (3054 B); the first arm's scaled input computed before its cross 252;
// both step products written rate first 234 (same code); the 469 form (general output through vector3f_add, direct rows as
// statements; re-measured 469, aligned 154, masked 65, its k row still `addss xmm2, [eax + 8]`) with that flags local 611;
// the first arm's up vector through a pointer local used by the cross and the last add-scaled 429 (3052 B). Body unchanged.
// Separate requested and effective gravity 604, step-first condition 590,
// positive admission arm 584, direct completion 597, disabled branch entry
// 603, general-branch damping 632, direct dispatch test 639, and request as
// effective default 523. These still miss the damping register and enlarge
// the retail-length body.
// M3 lane 11 r142 (fast with 0x1f0450/0x24590, both MATCH; control 234, aligned 194, masked 149): gravity through the
// file's existing bit-3 helper (`function_1f1462(state->flags)`, with or without `!= 0`) 234/234 (same code); the first arm's
// cross through cross3f 234 (same code), through cross3f_staged 501 (3057 B); the first arm's output named once as a
// `vector3f *` for its five uses 589 (3027 B). Body unchanged.
// M3 lane 16 r165 (fast with 0x1f0450, 0x1f1460, 0x1f03e0; control 234), the four flag declarations reordered on the
// current body: flying, direct, damping, gravity 230 (first difference +0x31: the flag block and damping's EDX are then
// retail's, left the gravity store after the input lea; a gain of 4); flying, direct, gravity, damping 233; flying,
// gravity, direct, damping 235; direct, damping, gravity, flying 246; flying, direct, damping, gravity with the input
// pointer declared after the flags 246 (the entry block exact to +0x3d, the speed load then scheduled after the cross's
// first products).
// M3 lane 2 r128 (H2M_FAST with 0x1f0450/0x24590/0x1f03e0, all MATCH; control 234, aligned 194, masked 119): the damping
// bit as a `byte` 590 (3025 B); as a `(bool)` cast of the masked shift 590 (3025 B); declared ahead of flying 238 (first
// difference +0x5); the general arm's delta through the existing vector3d_from_points3d(current, &scaled, &delta) 485
// (3052 B); its step computed ahead of the limited copy 244. Body unchanged.
// M3 lane 8 r219 (h2m fast with 0x1f0450 and 0x24590, both MATCH; control 234): the general arm's input components read into
// three named reals (i, j, k declared in either order) for the length 506/506 (3026 B); the direct arm's limited pair computed
// first with the delta copied from it 433; the step computed ahead of the delta 577 (3031 B); the general arm's length through
// the existing magnitude3d 297 (3036 B). Retail loads the length's components k, j, i; ours j, i, k. Body unchanged.
// M3 lane 2 r131 (H2M_FAST with 0x1f0450/0x24590/0x1f03e0, all MATCH; control 234): the damping, direct and gravity flags
// as mask tests (`(state->flags & 0x10) != 0` and so on) one at a time and all three 234 each (same code); the history
// test's second half as `!direct` 622 (3052 B: retail reads the flags byte again there). Body unchanged.
// M3 lane 16 r168 (h2m fast with 0x1f0450, 0x24590 and 0x1f03e0, all MATCH; control 234): every input read through the
// `input` pointer (the direct and flying arms too) 640 (2971 B); the ground-bit test as `!((flags >> 0) & 1)` 234 (same
// code); the direct bit tested at its use with no `direct` local 620; the gravity clear's test as `flying ||
// !limited_step` 445 (3053 B); the direct arm's fallback copy member by member 588 (3020 B). Body unchanged.
// M3 lane 13 r140 (H2M_FAST; control 234): the direct arm with no `speed` local (state->speed read at both products, the
// output still through vector3f_assign) 429; the history add as `vector3f_add(&difference, out + 0x64, &change)` 371 (3051 B);
// `gravity = false;` moved to the first arm's top 233 (one point, under the bar); the history test as `stored ==
// game_time - 1` 235; the general output through the existing pointer `vector3f_add(current, &limited, out + 0xc)` with
// the direct arm's vector3f_assign kept 540 (rows then stored as formed, but the k row still commutes), with the moved
// gravity clear 540. Body unchanged.
// M3 lane 2 r134 (H2M_FAST; main 234): redundant parenthesis pairs (1, 2, 3) as a float operand-side shift: around the
// first arm's speed argument 234 each (same code); around the general arm's final `current->k + limited.k` 236/232 (3050 B)
// /234 (they move the low arm's 0x4687b0 cross, two pairs giving its first product retail's side, and the flying arm's
// normal products, never the first arm's cross); around `state->up` in the first cross's argument or the damping bit's
// shift and mask 234 each (same code); around the direct arm's `speed * rotated.x` 576/575/585 (3020-3024 B); around the
// high-normal arm's `normal.i * desired.i` 251/241 (3050 B)/320 (3040 B). Body unchanged.
// M3 lane 16 r175 (H2M_FAST; control 234): delta/limited homes are swapped in both arms (retail's general limited shares
// desired's cell, delta the flying forward's). `limited` renamed to sort before `delta` in the direct, general or both arms
// 234/234/234 (diagnostic, same code: names do not order these homes); `limited` declared ahead of `delta` in the general,
// direct or both arms 234/234/234 (same code); flags flying, direct, damping, gravity re-measured 230, with both arms'
// `limited` declared first 230. Body unchanged.
// M3 lane 12 r177 (H2M_FAST with 0x1f0450/0x24590, both MATCH; control 234): the damping factor read at each use (no
// `fraction` local) 433 (3049 B); the history maximum passed straight to the clamp call 431 (3049 B); the general arm's
// speed product passed straight to vector3f_scale (no reassignment of `magnitude`) 236; the three together 491 (3054 B);
// the normal push rows as `0.234f * normal` 234 (same code). Body unchanged.
// M3 lane 1 r160 (H2M_FAST with 0x1f0450, 0x24590 and 0x1f03e0, all MATCH; control 234). Retail's 12-byte homes: +0x14 the
// flying left / history offset (and the direct arm's bounded pair), +0x20 desired / the general bounded copy / the history
// relative vector, +0x2c the flying forward / the general delta / the history change; ours swaps the general pair and the
// direct pair. One function-scope vector for the general bounded copy and the history's clamped relative vector 488 (3053
// B: the shared vector takes +0x14, as lane 13 r107's two-arm vector did); the first arm's last add-scaled as three `+=`
// rows on `state->up` 602 (3007 B, that arm's code unchanged); `up` and `facing` pointer locals together for the first
// arm's cross, scale and last add 358 (the i row's up.k product becomes retail's, three others flip); the first arm's
// scaled input as three `state->speed * input->i` rows 614 (3035 B); its scale and both adds as rows through a velocity
// pointer 503 (3049 B); the direct arm with the speed folded into the two rotation rows 575 (3024 B), `rotated.x *=
// state->speed` in place with no speed local 440 (3053 B), `rotated.x *= speed` in place with the local 232 (3050 B; two
// points, not kept); gravity cleared ahead of the first arm's last add-scaled re-measured 233. Reading: in the first
// arm's cross retail loads up.i and up.k and leaves up.j as the memory operand (ours loads only up.i), and its last
// add-scaled loads up.i where ours copies the scale; 0x1faf80 shows the same up.k tie on its evidenced parameter order
// (see 0x1197b0's note in src/unknown_118e80.cpp). Body unchanged.
// M3 lane 2 r145 (H2M_FAST with 0x1f0450, 0x24590 and 0x1f03e0, all MATCH; control 234; body unchanged). Entry block
// read from the allocator and the scheduler: the damping bit takes EDX only when the direct bit's ECX is already live
// across it, so retail computes direct ahead of damping (flags declared flying, direct, damping, gravity: 230,
// re-measured, a declaration order and four points); the gravity store and the input lea tie in the scheduler and fall
// back to source order, so retail's store-then-lea says the input pointer is set after the flags. With both (input
// declared last) the entry block is exact to +0x3d, 246: the first scaled product then copies the speed and multiplies
// by [input] where retail (and main) load [input] and multiply by the speed register, which lifts the speed load two
// rows early. On that order: the first arm's scale reading `&state->input` 480 (3055 B); the input pointer declared
// between damping and gravity 262; right after flying 244. No placement gives both the entry order and the product side.
// M3 lane 8 r234 (H2M_FAST with 0x1f0450, 0x24590, 0x30bf0, 0xa75d0 and 0x1f03e0, all MATCH each run; control 234, aligned 194,
// masked 119; body unchanged). The input length at 0x1f0b07 is 0x24590's own body instruction for instruction (k, j, i loaded,
// used in place on the x87 stack, three pops after the root), so retail expands magnitude3d there. `magnitude3d(input)` re-measured
// 297 (3036 B: the loads and pops are then retail's, but the squares sum j, k, i for retail's i, j, k: the zero-offset load ranks
// below the other two here and not in retail), with the flags declared flying, damping, direct, gravity and the input pointer
// declared at each of the five positions among them 297 / 311 / 297 / 325 / 309, with flying, direct, damping, gravity 293 / 307 /
// 293 / 321 / 305; 1-7 unused locals ahead of the input pointer on the 297 form (diagnostic) 483 / 499 / 431 / 434 / 430 / 430 /
// 573. The direct arm: speed declared after the rotated pair 558 (3050 B); the rotated pair as two reals declared ahead of speed
// or after it 449 / 449 (3055 B).
// Shared planar scale 234; named direct clip length and spatial scale 401; both scales 234.
// Planar, spatial or both scales with direct mode ahead of damping 230/230/230.
// Both scales with input after the flags 246, planar vectors for the two clip values 234.
// NOT kept: the EDX damping forms gain at most four points. The raw/bounded homes and vertical join still differ.
// Shared bit test for damping, direct, gravity, entry/history tests, or all saved flags:
// 234/234/234/597/234. All contact reads 599, with direct declared first 596,
// and with the input address after the flag reads 599. The saved-flag forms leave the
// first extraction unchanged. Using the helper at the gates shortens the body.
// M3 lane 16 r187 (h2m fast with 0x1f0450, 0x1f1460, 0x24590 and 0xa75d0; control 234, aligned 194, register-masked 119;
// body unchanged). First-arm forms, each worse: an `up` pointer local for the cross and the last add-scaled 429 (3052 B);
// a `facing` pointer local for the cross and the first scale 429 (3052 B); the input scaled ahead of the cross 252
// (aligned 217: the two up.k products do not turn and the speed load moves); the cross moved after the facing scale 268
// (aligned 236); the output vector named once for the arm's three calls 621 (3050 B).
// M3 lane AO r1 (fast; control 234): the state flags read once into a named `dword flags` for the four bits, the first
// test and the history gate 553 (3054 B), that with direct declared ahead of damping 553; the bits as mask tests
// (`(state->flags & 0x10) != 0`) 234 (same code); the general arm's gravity cleared inside the two arms of the length
// test (no `limited_step` flag) 549 (3049 B); the speed-band reads through one `real const *` to the settings at +0x4c
// 466; `magnitude *= state->speed` 234, the low arm's offsets as `-shape_dot(...)` 234, the flying arm's length tests
// as `!function_30bf0(&left)` 234 (same code each). Body unchanged.
// The damping register, gravity store order and both raw/bounded vector homes differ.
// Fixed declarations before the input pointer 246; constant planar rotation 234;
// constant planar delta 234; raw spatial delta setter 505; history offset/relative
// setters 234/234, both 234; in-place scaled normal correction 232.
// NOT kept: the last form gains two points and adds three bytes.
// M3 lane 12 r190 (h2m fast with 0x1f0450, 0x30bf0 and 0xa75d0; control 234). Reading: in the general arm's side cross
// retail loads up.k ahead of facing.j and facing.i (the operand ranks of offset loads), ours the reverse; its last k row
// leaves the out.k store to the shared join. Forms: the direct arm's speed read at each use (no `speed` local) 429; the
// three flag bits as `(state->flags >> n) & 1` without `!= 0` 232 (not kept: two points), only damping so 590, only direct
// and gravity so 594; the input pointer declared after the flying test 248; the side vector through the existing cross3f
// 234 (same code), through cross3f_staged 501; cross3f on the 232 form 232. Body unchanged.
// M3 lane GA r19 (36 fast trials with 0x1f0450/0x24590/0x30bf0/0xa75d0/0x1f03e0, all MATCH; 234 -> 194 plain, 3047/3047 B, +0x31; kept 198, see below):
// low-normal arm symmetric projection (`projected = normal * d1 + forward`, `desired = input.j * side + projected * input.i`) 208 (-26),
// dropping the extra inner parens on `desired.k` 198 (-36; also fixes all 8 speed-band lerp lines), plus declaring `direct` ahead of
// `damping` (use order, damping in EDX) 194 (-40; declaration order, held as a patch, not kept). Tried and not kept: low-normal in-place forward/left 507; `dot3f` in low arm
// 215; `vector3f_add_scaled` on projected/side/both 500/504/483; flying 2nd cross `function_1f087b` 371 (`cross3f` 234), both 384;
// `sqrt(length_sq3f(input))` 297; `sqrt(dot3f)` + history `length_sq3f` 488; typed output struct 495; `gravity = false` at first-arm
// top 193; flags without `!= 0` 192 (3050 B); dropping parens on `magnitude`/`maximum` 293/215; 2-caller `project_onto_plane` helper
// (inline/forceinline/dot3f/add_scaled) 494/494/483/449; direct `state->normal` 549; both dots before projections 286.
// GB24 (62 fast trials across 4 batches with 0x1f0450/0x24590/0x30bf0/0xa75d0/0x1f03e0 MATCH; 198 unchanged): Arm 3 direct
// member stores (`T02`, al=122, 3037 B) or `vector3f_add(&limited, current, ...)` (`T04`, al=131, 3047 B) trigger retail's
// exact Arm 1 `jmp 0x1f0f58` tail-share and Arm 3 output; `real drop` + Arm 2 direct stores + Arm 3 `vector3f_add` (`D06`)
// reaches al=114 (3052 B, 273) matching Arm 2's `movaps xmm1, xmm0` and `movss [edi+0x14], xmm1` verbatim, but whenever Arm 2
// ends in xmm1 VC commutes Arm 3's out.k to `addss xmm2, [eax+8]` (suppressing Arm 1 tail-share, +5 B), while whenever Arm 2
// ends in xmm0 (`T02`, `C01` real_point3d_set 562, `C02` vz first 390 al=127 at 3047 B) Arm 2 also tail-shares (-5 B). Also
// tried: Arm 2 direct stores 545 / both direct 311 (3052 B) / +direct-first 307 / +vector3f_add 471/469; Arm 3 no scaled 499 /
// in-place desired 501 / reuse desired 442 / norm delta+original 428; high-norm / rot.y / cross3f swaps 198; low-norm
// cross(up,forward) 379, 1f087b 383, cross before forward copy 351 (3070 B), no forward copy 497, dot kji 352, side.j first
// 200; Arm 1 cross written out 545; mag kji 198; Arm 2 vx/vy 321/311, pluseq 448/275, drop last 543, k first 389, step<norm 471.
// M3 lane 13 r162 (h2m fast with 0x1f0450, 0x24590 and 0x1f03e0, all MATCH; control 198, masked-aligned 143): the earlier
// existing-helper forms re-measured on the 198 body: the input length through magnitude3d 297 (3036 B); both lengths
// through magnitude3d 487; the general arm's output through vector3f_add(current, &limited, out) 542; the direct arm's
// output as three statements (i, j, then k, retail's store order) 545; those two together 471 (masked-aligned 127, the
// closest structure, but every row after the direct arm shifts). Body unchanged.
// M3 lane GA r24 (30 fast trials across 2 batches with 0x1f0450, 0x24590, 0x30bf0, 0xa75d0, 0x1f03e0 all MATCH unless noted;
// control 198 at 3047/3047 B, 626/626 insns, al=142, mk=95; body unchanged): renaming delta/limited in Arm 2 (raw_delta/
// clamped_delta), Arm 3 (applied/unclamped), or both, or declaring limited before delta in Arm 3 / both, all 198 (same code:
// multi-word struct homes do not follow alphabetical name order here); commuting rotated.y and high-normal desired.j 198;
// magnitude as (j2+i2)+k2 or k2+(j2+i2) 198; low-normal side computed j, i, k 200 (al=141); flying 3rd cross / all flying
// crosses / low-normal cross via function_1f087b 370/477 (al=134, mk=92)/383; 3-statement output stores in Arms 2 and 3
// 311 (3052 B, 626/626 insns, al=127, mk=79: Arm 2 output store order and Arm 3 i/j stores exact, Arm 3 k commutes to
// addss xmm2,[eax+8] preventing Arm 1 tail-merge; commuted limited+current 311, vel ptr 323, Arm 2 k-first 389, Arm 2 len
// local 552, Arm 2 step before delta 563 at 3047 B matching rotated lines 84-96, Arm 2/3 field copy 574/508, Arm 2
// point2f_set 647 breaking 0x1f0450, Arm 3 vector3f_add either arg order 471 at 3047 B, Arm 2 only 3 stores 545); Arm 3
// only 3 stores 562 (3037 B: reproduces Arm 1 + Arm 3 exact movss [edi+0x14],xmm0 tail-merge verbatim, but Arm 2 also
// tail-merges; with Arm 2 real_point3d_set 562, with Arm 2 limited+=current 564).
// M3 lane 11 r174 (h2m fast with 0x1f0450, 0x24590 and 0x1f03e0, all MATCH; control 198): a function-scope `facing`
// pointer used by the first arm's cross and scale, the direct arm's rotation and the high-normal arm 561 (3034 B), with a
// function-scope `up` pointer as well for the first arm's cross and last add-scaled 578 (3038 B), the facing pointer
// declared ahead of the input pointer 511 (the first cross keeps its two up.k products on the other side in all three);
// the first arm's speed read into a one-use local 197 (one point, a one-use local: not kept); `scaled` declared ahead of
// `left` 198 (same code).
// M3 lane GA r27 (34 fast trials across 2 batches with 0x1f0450/0x24590/0x30bf0/0xa75d0/0x1f03e0 all MATCH; control
// 198, al=142, mk=95; body unchanged): `magnitude` via existing `shape_dot(*input, *input)` or `(k^2+j^2)+i^2` /
// `(j^2+k^2)+i^2` / `i^2+(j^2+k^2)` hits 190 (`3047/3047 B`, `al=135, mk=88`, matching retail's `fld k,j,i` and
// `fstp st(3)` pops; NOT kept: changes float sum grouping from retail's `(i^2+j^2)+k^2` to `(j^2+k^2)+i^2`);
// `(i^2+k^2)+j^2` 197; `dot3f(input, input)` or any bare 3-term chain (`kji`/`kij`/`jki`/`jik`/`ikj`) 297 (`3036 B`,
// still sums `(j^2+k^2)+i^2`); `k^2+(i^2+j^2)` 198; `basis_dot_xzy` 562; low-normal `shape_dot(left, *normal)` /
// `shape_dot(forward, *normal)` / both / commuted `projected`/`side` adds all 198 (same code), + `side` j,i,k 200
// (`al=141`), `dot3f(&left, normal)` 206; flying cross #4 `function_1f087b`/`cross3f_staged`/`cross3f` 370/370/198,
// cross #2/#3/#234 `cross3f_staged` 490/490/477 (`al=134, mk=92`), low-normal cross `cross3f_staged` 370, flying
// `normal` ptr 496 (`al=134`); history `offset` before `maximum` 198, `maximum` via `shape_dot` 505; Arm 2 `drop` +
// Arm 3 rows + early Arm 1 gravity clear 542 (`al=127, mk=72`: Arm 3 k still commutes into `xmm2`); Arm 2 `vz` +
// `vector3f_assign` + Arm 3 rows 558; Arm 3 `delta` inline scale / `vector3f_add_scaled` / split `limited` assign
// 499/482/198.
// M3 lane 6 r252 (fast screen with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0 and 0xa75d0, all MATCH; control 198). Reading
// of the first cross by operand age (younger operand loaded first): retail needs the facing i and j fields older than
// the up vector's k, which no order inside the cross gives, since the i row reads up.k before any use of facing.i.
// Forms: the first arm's cross after the facing scale 232, between the input scale and the facing scale 216; the
// magnitude read through `state->input` instead of the input pointer 550 (3040 B), the first arm's input scale through
// `&state->input` 485 (3055 B), both 316 (3051 B). All restored.
// M3 lane GB r29 (38 fast trials across 3 batches with 0x1f0450/0x24590/0x30bf0/0xa75d0/0x1f03e0 all MATCH; control
// 198, al=155, mk=203; body unchanged): low-normal `cross3f` / all `cross3f` 198; high-normal direct `state->facing`
// 494; low-normal `d1/d2*normal` + `side` j,i,k (both `d2` orders) 200; early `delta` (before `if (flying)` or before
// `desired`) / Arm 2 early `limited` / both all 198; Arm 3 `vector3f_scale(&desired, mag, &delta)` 501; history
// `vector3d_from_points3d`+`vector3f_add` 501; Arm 2 direct + Arm 3 `vector3f_add` (both arg orders) 471 (3047 B,
// Arm 2 output and Arm 3 i/j exact, Arm 3 k commutes to `addss xmm2,[eax+8]`), + Arm 2 split `k -=` 384 (3047 B,
// 626/626, al=132, mk=102: phase flip matches all 48 lines of flying crosses #2-#4 and low-normal cross verbatim);
// `real length = normalize2d(&limited); if (length > step)` alone 564 (3030 B, al=144, mk=116: reproduces retail's
// `movaps xmm1,xmm0; movss xmm0,[esp+0x40]; comiss xmm1,xmm0` and Arm 1 `jmp 0x1f0f58` tail-share verbatim), with Arm 2
// direct + Arm 3 `vector3f_add` 561 (3047 B, al=139, mk=124; + `direct` before `damping` 557, +0x31, al=135), with
// Arm 3 direct 552; Arm 2 `bool limited_step` 567/569; typed `s_shape_output` 198/471/311; Arm 2 `rate` 367; Arm 2
// `step <` 198/471; Arm 2 `step` after `limited` 210/471; Arm 3 `step` before `limited` 208/481; Arm 3 `vector3f_scale`
// on `limited` 198/471; Arm 3 `vector3d_from_points3d` for `delta` 484/476; Arm 3 `real length` on `t06` 469 (al=146);
// `magnitude3d` (both/change) on `t06` 580/568.
// M3 lane GB r32 (76 fast trials + 7 diag across 4 batches with 0x1f0450/0x24590/0x30bf0/0xa75d0/0x1f03e0 MATCH unless
// noted; control 198, al=155, mk=203; body unchanged): existing `planar_scale` from vector2f_normalize.h on Arm 2
// `rotated` + `limited`, `step` after `limited = delta`, `real length = normalize2d(&limited)`, direct `state->normal`
// in low-normal arm, `vector3f_scale(&limited, step, &limited)`, and direct member output stores in Arms 2 and 3
// reaches 348 (`626/626` insns, `3049/3047 B`, al=87, mk=43; + `direct` before `damping` 344, `+0x31`, al=83, mk=43):
// matches all 59 Arm 2 insns/regs (save delta/limited slot swap), 120/124 flying lines, 112/116 ground lines, and 89/91
// history lines; only Arm 3 `out.k` commuting to `addss xmm2,[eax+8]` blocks Arm 1 `jmp 0x1f0f58` tail-share (shifting
// lines 74-360 by 1). Isolated cause: binding `state->speed` into a `real` local/param (including `planar_scale`'s
// by-value `scale`) always commutes Arm 3 `out.k` (confirmed across `K=1..7` dead-long phases 390-571, `point2f` vs
// `vector2f`, `vector3f_add`, `drop`, no `fraction`, `result` ptr, `velocity` copies 573/586, `limited+=`/`result`
// locals 668 breaking 0x1f0450), whereas reading `state->speed` directly (no local/helper) always keeps retail's
// `movss xmm0,[eax+8]; addss xmm0,xmm2` + Arm 1 tail-share (351-547, loading speed twice in Arm 2). Also tried:
// `planar_scale` into `desired` 567 (`3047 B`, al=109, mk=53, matching 167 consecutive high/low-normal lines), backup
// `delta = limited` in Arm 2/3/both 247/508/453 (base both 579), `magnitude3d` input/both on `t09` 571/358, Arm 2
// 2-use `rate` local 566-576, `vector2f_normalize.h` on `198` `vector3f_assign` base 554/462, typed speed-bands 465.
// M3 lane 14 r166 (h2m fast with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0 and 0xa75d0, all MATCH; control 198). Reading: retail's
// first arm ends `mov byte [esp+0xa], 0; jmp` into the general arm's last store `movss [edi+0x14], xmm0`; ours keeps
// that store in the first arm because the general arm computes its output k, j, i and stores i, j, k from XMM1-XMM3
// (retail computes and stores each row in turn, the last through XMM0). Forms: the direct arm's speed read at each use
// 393; gravity declared first of the four flags 210 (first +0x5); the first arm's output through a `vector3f *` local
// 588 (3027 B); the direct arm's k as `current->k + (0.0f - gravity * rate)` 569 (3027 B); the damping flag as a bool
// cast 592 (3025 B). Restored.
// M3 lane GA r34 (14 fast trials with 0x1f0450/0x24590/0x30bf0/0xa75d0/0x1f03e0/0x1f2a80/0x1f1e50/0x1f1ee0 all MATCH;
// control 198, 3047/3047 B; body unchanged): on `198` base, Arm 3 damping through `planar_scale` 547 (`3047 B`),
// function-scope `speed = state->speed` across all 3 arms 598 (`3047 B`), `rate * state->gravity` 198 (same code),
// Arm 3 `vector3f_add_scaled(&limited, &state->normal, -0.234f, &limited)` 196 (`3050 B`, -2 under bar), `planar_scale`
// at all 3 sites (`rotated`, Arm 2 `limited`, Arm 3 damping) 549 (`3026 B`), Arm 3 `vector3f_scale` + `planar_scale`
// damping 547 (`3047 B`). On GB32's 348 lead (`al=44, mk=31` addr-masked, `kC=1, ts=0`): Arm 3 damping `planar_scale`
// 355 (`3048 B`, `kC=1`), `rate * state->gravity` 348 (same code), function-scope `speed` across all 3 arms 530 (`3047 B`,
// `kC=1`), Arm 3 gravity `drop` + `planar_scale` damping 542 (`3056 B`, `kC=1`), `vz` local + `planar_scale` damping 542
// (`3056 B`, `kC=1`), `vector3f_add` + `planar_scale` damping 533 (`3049 B`, `kC=1`), direct `state->speed` in Arm 2
// delta while keeping `planar_scale` on Arm 2 `limited` and Arm 3 damping 361 (`3047 B`, `kC=0, ts=1`: matches all 51
// Arm 3 lines 311-361 and Arm 1 `jmp 0x1f0f58` tail-share verbatim, confirming only dropping Arm 2's `state->speed`
// binding uncommutes Arm 3 `out.k`).
// M3 lane 11 r179 (H2M_FAST with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0 and 0xa75d0, all MATCH; control 198). Rank
// reading of the first cross: the state's field loads weigh up.i 0xc008, up.j 0x4008, up.k 0x0008 (wrapped), facing.i
// 0xa008, facing.j 0x4008, facing.k 0x8008, so the two up.k products load the facing field; the input pointer declared
// after the flags and cross3f for the cross leave every weight as it is. Forms: the three flag bits without `!= 0` 196
// (3050 B); as mask tests 198 (same code); with `flying` also without `!= 0` 196; without `!= 0` and `direct` declared
// ahead of `damping` 192 (3050 B, a declaration order); without `!= 0` and the direct arm's rotated pair scaled in
// place 198.
// M3 lane 5 r260 (reduced-image screen with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0 and 0xa75d0, all MATCH; control 198): the first
// arm's input scale ahead of its cross 216; the direct arm reading the input through the `input` pointer 605 (3005 B);
// the flying arm's desired rows through it 223 (3038 B); the high-normal ground rows through it 210 (3037 B); all three
// arms through it 619 (2992 B).
// M3 lane 6 r257 (fast screen with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0 and 0xa75d0, all MATCH; control 198, aligned 153).
// Forms: the first arm's up axis through a two-use `vector3f const *up` local 393 (3052 B); its facing axis through a
// two-use local the same way 393 (3052 B); the first arm's input scale from `&state->input` instead of the input
// pointer 485 (3055 B); one function-scope `left` for the three arms 205; one function-scope `scaled` for the first and
// general arms 501 (3057 B).
// M3 lane 13 r174 (reduced-image screen with 0x1f0450, 0x24590, 0x30bf0, 0xa75d0 and 0x1f03e0, all MATCH; control 198).
// Frame reading: the packer orders objects by size, then by reference count, and tries the newest slot first. Retail's
// direct arm keeps delta in the magnitude's slot and its limited vector in the next one, and its general arm keeps the
// limited vector in desired's slot and delta in the flying forward's; both follow only when the normalised copy and the
// limited result are two objects (the copy is then packed after delta). Lead, held as a patch (match-only forms): both
// arms as `direction = delta; length = <normalise>(&direction); limited = direction scaled by step, or delta` with the
// existing planar and vector scales, the general arm's delta built in place (`vector3f_scale(&desired, magnitude,
// &delta)`, then `-= current`, no `scaled`), member stores for both outputs, the low-normal arm reading state->normal
// directly, the input length as sqrt(shape_dot(*input, *input)) and `direct` declared ahead of `damping`: 67 (3048 B,
// first difference +0x31; both limiting arms and their slots are retail's; left are the first cross (five of six
// products), one flying-cross product, the history sum, the high- and low-normal rows and the speed bands' registers).
// The same without the declaration order 71; with the general arm's test unnamed (`bool limited_step =
// function_30bf0(&direction) > step;`), a two-use history time local and main's flag order 91 (3047 B; its only
// match-only form is the direct arm's one-use `length`). Steps: GB r32's lead rebuilt 348; + the general arm's in-place
// delta 297; + three objects in both arms 267; + one unused local anywhere ahead of the history block (diagnostic) 93;
// + the general arm's length named 79; + the flag order 75; + the shape_dot length 67. Not kept: every form without the
// direct arm's named length is worse than main (three objects in the general arm 505/468, in both arms 580/457, with
// main's direct arm 329-573; the direct arm's test unnamed 538-572, as `step < normalize2d(...)` 569; as a one-use
// bool 85). Also on the lead: the outputs through vector3f_assign 541-581, the general arm's through vector3f_add 87-99;
// magnitude3d for the input or history length 256-428; a settings pointer local 602-633, a flags word local 629, a
// flying-arm normal pointer 428, an output pointer 433, a first-arm up pointer 246; the direct arm's speed as a local
// ahead of or after `rotated` 546/386, read from the field in both products: compiler hang; an 8 x 4 diagnostic grid of
// unused locals and no-op float chains no better than 75; the flying cross through contact_cross or cross3f 263; the
// high-normal rows read from state->facing directly 249; the history sum regrouped 88, through shape_dot 250; the
// input pointer declared after the flags 90. On main: one, two or three of the damping, direct and gravity bits
// without `!= 0` 592-600/589-600/196; 1-7 unused locals (diagnostic) 316-563.
// M3 lane 5 r264 (reduced-image screen with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0 and 0xa75d0, all MATCH; control
// 198): the output's gravity bit as one masked store 340 (3037 B); the history tick test as `previous + 1 == now` 209;
// gravity cleared as one conjunction 467 (3066 B); the ground push test as `expiry <= now` 427; the history block's
// settings bit as a mask test 405. Body unchanged.
// M3 lane 3 r329 (H2M_FAST with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0 and 0xa75d0, all MATCH; control 198). Rank
// reading of the first cross (the second reassociation pass's operand sort): its j and k reads rank by a level that
// moves with the float values created ahead of them, its i reads by the helper's pointer-parameter symbol number mod 8
// (every caller local shifts those). Ours: up 6, 2, 0 and facing 5, 2, 4; retail's six orders need the j/k levels one
// float value further on. Forms: the speed named at the top of the first arm (`real speed = state->speed;`, as the
// direct arm has it) and passed to the input scale 197 (all six cross products and the arm's last add-scaled product
// as retail; the speed load is then scheduled one product pair early, a scheduler tie at equal priority broken by code
// order; a one-use local, match-only); the same as `real const` 197; with the scale reading `&state->input` 488 (3056
// B); the speed named after the cross 198 (the j/k levels unchanged); `scaled` declared ahead of `left` 198 (same
// code); the scale ahead of the cross re-measured 216. On lane 13 r174's held lead (re-measured 67, 3048 B): plus the
// named first-arm speed 56; plus the input pointer declared after the flags 54 (the entry block as retail); plus the
// direct arm's speed named as on main 52. Singles on the 54 form: main's explicit input length 62, damping declared
// ahead of direct 58, the general arm's length unnamed 275, the low-normal arm through a `normal` pointer 256, a
// two-use history time local 83, the history maximum through shape_dot 247, the flags without `!= 0` 72 (3047 B), the
// general output through vector3f_assign 569, the high-normal rows from state->facing 271, the first arm's output
// named once 401, a named gravity drop 83. Diagnostic (not source): one to seven alias locals added at the end shift
// every helper's pointer symbols: 56, 46, 269, 260, 476, 250, 256 on the 52 form; without the named first-arm speed no
// shift fixes the first arm (best 74). Left on the 52 form: the first arm's speed load one slot early, the x87 input
// length order, one flying-cross product, the history block's faddp/fsqrt order, the low-normal rows, both speed
// bands' products (the sort ranks (k - s58) over (s4c - 1) and (s50 - 1) over (k - s60); retail needs the reverse in
// both) and one byte. Main's body unchanged.
// M3 lane 12 r208 (fast screen with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0 and 0xa75d0, all MATCH; control 198; lane 3's
// held 52 form rebuilt 52 at 3048 B). Scheduler reading of the history block on the 52 form: retail issues the second
// add of the squared length and the square root one slot later than ours (each behind an SSE load of the stored
// input), which is our schedule with the second add ready one cycle later; one float conversion step sits between the
// two adds, one ahead of the root and two behind it (the root goes through the float math entry). The root's
// spelling also renumbers symbols (each float entry's parameter is one), which flips cross products elsewhere. On the
// 52 form: the history root through the float entry by name 74 (3047 B, retail's length, two cross products flip),
// through the double root 72 (3047 B), the double root with the tolerance added inside the cast 52 (same code); the
// input length through the float entry by name 402 (3050 B), through the double root 351 (3055 B); both by name 402,
// both double 338, mixed 348 and 404; the planar part of the history sum named 56, with the float entry by name 78,
// with the double root 76; the whole sum named 83 (3051 B); a `(real)` cast on the planar part 52 (same code); the
// length named ahead of the tolerance 83. None moves the history spot. On main: the input length through the float
// entry by name 305 (3036 B), through the double root 540; the history root by name 198 (other code, aligned
// worse), double 196 (3050 B); both by name 313, both double 530. Main's body unchanged.
// M3 lane GA r46 (48 untried fast trials across 3 batches with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0 and 0xa75d0
// all MATCH throughout; control 198 at 3047/3047 B; body unchanged). Tested clean rule-compliant three-object
// limiting forms (no one-use `length` local, main flag order) with multi-use locals and existing helpers: without
// `planar_scale` 465 (`length_sq3f(input)` 474, `dot3f` 474, `shape_dot` 466, 6-use `slope = desired.k` 458,
// `normal_k` 467, 4-use direct `facing` 456, 10-use ground `settings` 465, `vector3f_add_scaled` in low-normal 567,
// `vector3d_from_points3d` on general delta 310, 2-use history `game_time` 417, `slope`+`length_sq3f` 467,
// `normal_k`+`length_sq3f` 471, direct `facing`+`shape_dot` 457, direct/general `dt` 380/540, `vector3f_add` in
// history/general 465/465); with `planar_scale` on both rotated and limited 538 (`shape_dot` 539, `slope` 572,
// `slope`+`shape_dot` 573, `vector2d_from_points2d` 570, `vector3d_from_points3d` 575, +`shape_dot` 576, both 538,
// `game_time` 574/+`shape_dot` 575, direct `facing`+`shape_dot`/`slope` 573/557); with `speed` local + `planar_scale`
// on limited only 550 (`shape_dot` 551, `slope` 329, `vector3d_from_points3d` 328, +`shape_dot` 329, `game_time`+
// `shape_dot` 340, swapped `<=` arms 550, `vector2f` types 550, `step` before `direction` 555/+`<=` 555). Confirmed
// omitting the direct arm's one-use `length` drops `movaps xmm1, xmm0` after `0x2b400`, shifting lines 108-627 by 1.
// On main: `slope` 485, `normal_k` 482, ground `settings` 465, `vector3d_from_points3d` 500, low-normal
// `vector3f_add_scaled` 479, direct `facing` 494, `planar_scale`+`vector3f_scale` 198, `vector3f_scale` alone 198.
// M3 lane GB r46 (57 untried fast trials across 5 batches with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0, 0xa75d0 and
// 0x2b400 all MATCH throughout; control 198 at 3047/3047 B; body unchanged). On the held 54/52 three-object lead
// (planar_scale on Arm 2 delta/limited, direction before step, direct speed after rotated -> 52 at 3048 B, 54 without
// Arm 2 speed): swapping both speed-band mul operands, swapping low-normal shape_dot/d*normal operands, cross3f at
// Arm 1/flying/low-normal, history offset/relative before maximum, vector3d_from_points3d on history offset, and
// input `i*i + (j*j + k*k)` or `i*i + (k*k + j*j)` all tie at 54 (same code: reassociation ignores source operand
// order); `(j*j+i*i)+k*k` / `k*k+(i*i+j*j)` / `k*k+(j*j+i*i)` / `(i*i+j*j)+k*k` / 2-param `dot_ijk` helper 62 (60 with
// Arm 2 speed); bare `i*i+j*j+k*k` / `dot3f` / `length_sq3f` / `magnitude3d(input)` 402 (3050 B, same j/k/i x87 sum
// order, phase shift); `magnitude3d(&change)` 267 at exact 3047 B (natural unparenthesized k/j/i x87 sum, phase shift;
// both `magnitude3d` 437; + history helpers 428-437); history `vector3d_from_points3d` diff/rel 247/74 (3047 B),
// `vector3f_add` out 74 (3047 B), all 4 256 (3052 B), inline max arg 283, manual `change` 263, `(k*k+j*j)+i*i` 74,
// double add 97, double terms 272; low-normal `vector3f_add_scaled` 410 (3040 B), 2-site plane-project helper 119
// (3047 B), inline d1/d2 248 (d2 only 250), `dot3f` d1/d2 72 (3047 B), `side.j` first 54; speed bands `+ 1.0f` 52
// (same code), `slope` local 350; Arm 3 `planar_scale` damping 87 (3047 B); flying/low-normal desired
// `vector3f_add_scaled` 374/160; Arm 1 `cross3f_staged` 247 (no Arm 1 speed 277, `function_1f087b` 277); 3-use top
// `speed` 611 (frame 0x38); +2 alias diag 46 (resolves all of d2's `normal.j`/`left.j`/`left.i` loads verbatim).
// M3 lane 15 r170 (fast screen with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0 and 0xa75d0, all MATCH; control 198): damping
// declared after gravity 197; `direct` declared ahead of `damping` 194 (the entry block is then retail's up to the
// first cross, +0x31: a declaration order, match-only); flying declared after the flag bits 209; the input pointer
// declared after the flags 214; the first arm's gravity cleared at the arm's start 197; `direct` first with that early
// clear 193, with the first arm's speed named ahead of the cross 193, with it named just before the input scale 194.
// Body unchanged.
// M3 lane 12 r215 (fast screen with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0 and 0xa75d0, all MATCH; control 198; the held
// 52 form rebuilt 52 at 3048 B; lead figures in brackets). Rank reading of the speed bands on the 52 form: each band's
// product takes the operand of higher weight as its destination, and the weights come from the band's own reload of the
// settings pointer (temporaries numbered 0x358 and 0x39a), wrapped at 0x10000: (k - s58) 0x9ede over (s4c - 1)
// 0x6c14, and (s50 - 1) 0x745c over (k - s60) 0x1ede; retail needs the reverse in both. Forms: the settings block typed
// as a record with named fields at +0x4c..+0x64 and the flag word at +0, in this function and 0x1f1460, 198 [52] (same
// code, 0x1f1460 unchanged at 235); the output typed as a record parameter (the call in 0x1f0450 cast) 198 [52] (same
// code); the same record through a cast pointer local (diagnostic) 494 [350]. On the 52 form: the first arm's speed
// declared at the arm's top and assigned after the cross 55 (its load then sits in retail's slot, but three cross
// products flip back: their order follows the speed's first reference, not its declaration); the speed declared after
// `left` 52 (same code). Body unchanged.
// M3 lane 16 r218 (fast screen with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0 and 0xa75d0, all MATCH; control 198; the held
// 52 form rebuilt 52 at 3048 B). On the 52 form: the speed bands' ten settings reads through one settings pointer
// declared ahead of the chain 388 (3040 B); main's explicit parenthesised input length 60 (3048 B: the x87 block still
// loads j, i, k and pops with fmulp, retail loads k, j, i and keeps all three on the stack until after the root, the
// shape of the inlined magnitude3d); the general arm's step test without the named length 248 (3049 B). On main: the
// 52 form's direct arm (rotation scaled in place through planar_scale, a separate direction copy, the bounded result
// from planar_scale, three row stores) alone 574 (3033 B); its general arm's three-object limiting alone 505 (3057 B).
// Reading: retail's input-length block is magnitude3d's own expansion, so the 52 form's symbol numbering (without that
// expansion) is not retail's; a faithful form keeps both magnitude3d calls and has to find its ranks around them.
// Re-measured on the 52 form: the input length through magnitude3d 402 (3050 B: the call expands with retail's k, j, i
// loads and stack pops, but its sum still comes out (j2 + k2) + i2 where retail's is (i2 + j2) + k2), both lengths 437
// (3052 B); diagnostic dead locals 1-3 on those 545/545/515 and 570/304/426 (304 at 3047 B, aligned 131 against the 52
// form's 37). Diagnostic (reverted): 1-32 unused initialised locals at the function's top on the 52 form 339/331/375/
// 390/553/472/379/550/550/548/375/394/553/507/379/550, then from 17 on repeating every eight 56/255/269/255/476/501/245/52:
// none below 52, so the 52 form already sits at its best symbol phase. Body unchanged.
// M3 lane 7 r259 (fast screen with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0 and 0xa75d0, all MATCH; control 198, aligned 153;
// the held 52 form rebuilt 52 at 3048 B, aligned 37: both speed bands' products take the second-written factor as the
// destination where retail takes the first, and the d2 dot's operand sides differ). On main: the damping rows through
// the existing planar_scale on the planar part of `limited` 547 (the header include alone 198); the low-normal arm
// reading state->normal with no `normal` pointer 549; the history copy from `state->input` 198 (same code); the general
// arm's step declared ahead of the `limited` copy 208; the low-normal arm's first cross from the `forward` copy 379
// (3053 B). Body unchanged.
// M3 lane 8 r268 (fast screen with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0, 0xa75d0 and 0x2b400, all MATCH; control 198):
// the direct arm's output as three member stores in place of vector3f_assign 545 (retail stores x, then y, then works
// out and stores z); the general arm's output the same way 562 (3037 B); both 311 (3052 B); the direct arm's rotation
// through a two-use facing pointer (the low-normal arm's idiom) 494 (3056 B); its rotation reading the input through
// the existing input pointer 605 (3005 B). Body unchanged.
// M3 lane GB r58 (20 fast trials with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0, 0xa75d0 and 0x2b400 MATCH except where noted;
// control 198, body unchanged): rebuilt the held 52 form at 52 (3048 B, +0x74). On the 52 form: keeping `scaled` before
// delta 472 (3047 B); `vector3f_add_scaled` ground push 560 (3047 B); `vector2d_from_points2d` direct delta 229 (3047 B);
// inline `1.0f - state->damping` 256 (3052 B); named band difference locals 388 (3049 B); `magnitude = (...) * magnitude`
// in bands 2/4 or `+ 1.0f` on right 68 each (exact 3047 B, Band 4 verbatim; Band 4 alone 79 at 3051 B); inverted outer
// `if (state->flags & 1)` 623 (3049 B); `d2` swapped + `side.j` first 54 (3048 B); `__forceinline` limiters 249 (3047 B),
// `__forceinline` slope-band helper by return/ref 108/153 (3047/3037 B), both 322, + `magnitude3d` 423 (plain `inline`
// stays out of line at 538-859 and breaks 0x1f0450 at 111).
// Damping still shifts through ECX. Separate horizontal correction after contact 381, with independent vertical
// change 546, both before contact 328. Planar scale to an output with an undamped fallback 557, in place on the
// horizontal pair 379. Positive normal impulse scaled before subtraction 501, split into planar and vertical
// changes 337, shared vector difference 499. Contact/free paths producing both changes 328, separate positive
// impulse, planar-scale output and vertical change 564. Both 328 forms are 3048 bytes.
// Carrying the lateral length across fallback axes scored 488, carrying acceptance 197 at 3047 bytes.
// Bounded fallback-axis scan 621, normalizing in the loop test 627, all three axes in one table 766,
// scanning while the preceding length is zero 640. Reusing the forward vector for retries 628,
// a separate candidate workspace 608. NOT kept: the 197 gains one and still extracts damping through ECX.
// A fused component walk for both ground tangents scored 462. Weighting the forward tangent in the
// destination before projecting the lateral scored 493 at retail length, weighting both before their
// dots 520. Blended motion with two dots and one correction scored 514, one dot 588, or separate
// corrections 518. A plane-projection matrix scored 708 and a steering basis with a lift axis 499.
// Every form still extracts damping through ECX. The single-dot body loses 104 bytes of retail code.
// AO r10 (fast with the file's 12 other markers; the matched ones MATCH, 0x1f1460 235 and 0x1f2250 413 unchanged each
// run; control 198). Forms: the direct arm's limited vector declared ahead of delta and assigned from it 198 (no slot
// moves); the three flag bits as mask tests 198 (same code); the direct arm's normalised length named 564 (3030 B);
// the general arm's gravity drop moved into the step test's else arm with a separate flying test 555 (3050 B); the
// input pointer declared after the flags 214.
// M3 lane GD r3 (79 real fast trials + 11 diag across 7 batches with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0, 0xa75d0,
// 0x2b400 MATCH and 0x1f1460 235 / 0x1f2250 413 unchanged except b6_t1; control 198 at 3047 B; body unchanged):
// rebuilt the held 52 lead (52 at 3048 B, +0x74, al=37, sb=8). Passing `&state->input` (not `input`) to existing
// `magnitude3d` matches all 17 x87 input-length instructions and both speed bands (0x1f1356-0x1f1454, sb=0) verbatim:
// `magnitude3d(&state->input)` alone 402 (al=97, sb=0); both `magnitude3d(&state->input)` and `magnitude3d(&change)`
// 427 (al=95, sb=0; no input ptr 445; input top 429; bands mul-right 428; push add_scaled 547; Arm 1 cross3f 427; no
// Arm 1 speed 420/432). Adding in-place `vector3f_add_scaled` in low-normal (dropping `projected`/`side`) drops the
// double-`magnitude3d` lead to 403 (`al=44`, 0 diffs in input length, Arm 2, Arm 3, all 91 history insns, high-normal,
// and both speed bands) and with existing `dot3f` in low-normal to 409 (`al=35`, beating the 52 lead's `al=37`, fixing
// 5/6 low-normal cross products); adding `function_1f087b` or existing `cross3f_staged` on all four flying crosses
// recovers exact 626/626 instruction count at raw score **67** (3049/3047 B, +0x74, al=38, hi=0, sb=0; held as a patch,
// match-only forms). Also tried on these bases: flying `normal` ptr + direct `facing` 410/429 (`+ add_scaled` 414,
// al=49; `+ dot3f` 423); in-place low-normal without `add_scaled` 260/268/337/418/420; `add_scaled` into `projected`/
// `side` 102/411/416/419/421/427; reused `d` 261/271/432; inline `d` 281/418; no `limited_step` / no Arm 3 `length`
// 354/424/435/484; swapped `dot3f` 415; `d1`/`d2` `dot3f`/`shape_dot` splits 405/405; `forward` before `left` 403;
// flying/low desired helpers 414/139; damping `planar_scale` 432; history helpers 419; all-6 `1f087b`/`cross3f_staged`
// 429/419; Arm-3 `normal` ptr 761 (breaks 0x1f0450 41); inline flying cross #4 414; per-band `settings` ptr 364; band
// `num` local 323; diagnostic K=1..7 phase scans on `al=35` (35/40/52/101) and `67` (67/415/431/418). Clean main
// (198) + both `magnitude3d` + push `add_scaled` 479, push `add_scaled` + history `add` 200, in-place low-normal
// `add_scaled` 509. Left on the 67 double-`magnitude3d` lead: Arm 1 `speed` load slot, flying cross #4 (`left` vs
// `state->normal` rank), 2 products in flying #2/#3, 1 product in low-normal cross, and `d2`/`side`. Body unchanged.
// M3 lane GD r5 (25 fast trials across b1-b2 with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0, 0xa75d0, 0x2b400 MATCH and
// 0x1f1460 235 / 0x1f2250 413 unchanged each run; control 198 at 3047 B, al=153; body unchanged): on the held 67
// double-`magnitude3d` + `cross3f_staged` lead (`al=38`, `hi=0`, `sb=0`): `point_offset_along_vector` in low-normal 67
// (same code), `cross3f` on Arm 1 + low-normal 67 (same code), `forward` before `left` 67 (same code), `speed` after
// Arm 1 cross 72 (`al=44`: fixes `speed` load slot at line 31 while flipping Arm 1 cross operand sides), dropping Arm 1
// `speed` (with `scaled` after/before/first) 87/87/87 (`al=50`); swapped `dot3f(&forward/&left, &state->normal)` (with
// `add_scaled` or `point_offset_along_vector`) 275/275 (`al=51`); low/flying `normal` ptr 398/422; `cross3f` on flying
// 4 / all 6 417/417; flying #1 `contact_cross` 417; flying #4 `cross3f_staged` only 411 (`al=37`); `vector3d_from_points3d`
// + `vector3f_add` on delta/Arm 3 or history 407/419; `vector3f_scale` + `add_scaled` desired 452; `if (!flying)` first
// 484; `normal.k <= 0.001f` first 161; shared `left`/`forward` 438; zero one-use locals on 67 lead 553 (`al=91`). Clean
// main + full existing-helper set 555 (`al=93`), keeping Arm 2 560 (`al=125`), keeping low-normal 569 (`al=189`).
// M3 lane 8 r277 (fast screen with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0, 0xa75d0 and 0x2b400, all MATCH; control 198,
// aligned 153). Frame reading: locals pack by size, then by reference count, so each arm's bounded copy (`limited`, 9
// and 13 references) is placed ahead of its `delta` (6 and 9); retail places delta first in both arms (direct arm: delta
// with the magnitude at +0x4, limited at +0xc; general arm: delta at +0x24, limited at +0x18). A forced-ranking search's
// best single decision is the damping bit's pick (194, the held declaration order's score). Forms: the output's gravity
// bit through the existing bit_vector_set 196 (3050 B, aligned 192); the general arm's two copies of delta member by
// member 480 (3017 B); the direct arm's two 597 (3015 B); the flying arm's desired rows read through `input` 223
// (3038 B), the low-normal arm's 242 (3038 B), both 274 (3029 B). Body unchanged.
// M3 lane 15 r194 (fast screen with 0x1f0450, 0x24590 and 0x1f03e0, all MATCH each run; control 198). Frame reading:
// the general arm's bounded copy ties the flying arm's forward copy at 13 counted references and the forward copy
// reaches that count first; a restated `limited.k = delta.k;` (14) gives retail's general-arm homes (limited +0x18,
// delta +0x24) but emits its own store, 560 (3040 B). Forms: an unread fifth parameter (the caller passing 0) at each
// of the five positions 483 each (3053 B); the general arm's delta started as a copy of `scaled` and reduced in place
// 579 (3117 B); the direct arm's delta started as a copy of `rotated` and scaled in place 611 (3088 B). The
// double-magnitude lead rebuilt on this body 67 (3049 B); a 128-form grid of its six cross sites (contact_cross or
// function_1f087b at each) and the first arm's speed local: flying cross 4 through contact_cross with the low-normal
// cross through function_1f087b 65 (3049 B, held as a patch), the next 67-73; on 65, cross3f_staged for flying crosses
// 2/3 and cross3f for 4 the same code, the first arm's speed read after its cross 70, the low-normal d2 dot with its
// arguments swapped 275-280 (3053 B). The 65 form with every match-only part taken out 566-569 (3052-3055 B); single
// clean-ups from 65: main's flag order 69, `input` first 67, the first arm's speed inline 85, the direct arm's 82, the
// direct length inline 459, the general length 435, the direct output through vector3f_assign 572, the general 566.
// Body unchanged.
// M3 lane GD r10 (23 compiled fast trials across 2 batches with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0, 0xa75d0, 0x2b400
// MATCH and 0x1f1460 235 / 0x1f2250 413 unchanged except b2_t08; control 198 at 3047 B; body unchanged): rebuilt the
// 67/65 double-`magnitude3d` leads (`67` al=47, `65` al=45, 626/626 insns, 3049/3047 B). On the 65 lead: reused `d`
// in low-normal 428 (`al=41`, fixes `d1 * normal.i` operand order); `vector3f_scale` + `vector3f_add` in low-normal
// 359; low-normal cross on `&forward` 192, with `forward` copied after cross 248, through `cross3f_staged` 67; `d2`
// before `d1` 94; `left.j` first in `d2` 284; `shape_dot` 95; flying #1..#3 `contact_cross` + #4 `cross3f_staged` +
// low `contact_cross` 411 (`al=39`); return-value cross helpers passed directly into `function_30bf0` (staged/plain)
// 67/417; flying `forward` assigned after decl or combined `&&` fallback 65/65 (same code); local `normal` copy in
// flying #4 685 (breaks `0x1f0450`); Arm 1 `vector3f_scale` return chained into `add_scaled` 503; Arm 1 in-place
// `scaled = *input` (no `speed` local) 611; 2-site `project_onto_plane` helper (inline/forceinline) 360/360; history
// `relative` via `vector3d_from_points3d` 88 (3047 B). On main (198): Arm 1 `vector3f_scale` return chained 614;
// 2-site `project_onto_plane` helper 444. Body unchanged.
// M3 lane 3 r356 (fast screen with the ten matched file peers, all MATCH; control 198, aligned 153, masked 113): the three
// flag bits without `!= 0` 196 (3050 B, aligned 192), with the flying test without `!= 0` as well 196; the three bits as
// `(bool)((state->flags >> n) & 1)` 196 (3050 B), with `(bool)` on the flying test 196; damping alone so 592 (3025 B).
// Reading the first arm's side cross: retail multiplies up.k first in both rows that use it (against facing.j and
// facing.i) and up.i first against facing.k and facing.j, facing first only against up.j, the order a symbol ranking of
// up.j, facing.k, facing.j/i, up.k/i gives; ours ranks up.k ahead of facing.j and facing.i. Body unchanged.
// M3 lane GC r12 (29 compiled fast trials across 2 batches with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0, 0xa75d0 and
// 0x2b400 MATCH unless noted, 0x1f1460 235 and 0x1f2250 413 unchanged; control 198 at 3047 B; body unchanged): rebuilt
// the 65 double-`magnitude3d` lead (`65`, 3049 B, `+0x74`, al=30, mk=21). Inlining `d1` into `vector3f_add_scaled`
// drops aligned diffs to al=23, mk=19 (429, 3054 B, snapping 59/60 low-normal `d1`/`d2` insns including `normal.j` in
// `xmm6` and `left.j` first, plus flying #4 `normal.i * left.k`, leaving only `d2 * normal.i` in low-normal), and
// dropping Arm 1's one-use `speed` local on it reaches al=22, mk=19 (430, 3054 B, also fixing Arm 1's speed load slot);
// inlining both `d1`/`d2` 418 (al=39; without Arm 1 speed 436, al=41; + flying #4 `cross3f_staged` 418, al=42); on the
// `d1`-inlined lead: flying #4 `cross3f` 429 (same), `cross3f_staged`/`function_1f087b` 432 (al=37), Arm 1 `cross3f` 429,
// low-normal `contact_cross` 434 (al=35), main flags 435 (al=28), reused `d` without Arm 1 speed 429 (al=30). Also on 65:
// swapped `d1` / `d2` `dot3f` 65 / 275; unary `-dot3f` 65; `d2` inlined 433 (al=40); `left` update j,i,k 284; low/flying
// desired `vector3f_scale`+`vector3f_add_scaled` 407/408; flying #1..#3 / #2..#3 `cross3f` 411 (al=28) / 413; push
// `vector3f_add_scaled` 329 (3047 B); `__forceinline` 2D/3D limiters 298 (3048 B); shared `normal` / `out_vel` pointers
// 758 / 641 (break `0x1f0450`). On main (198): shared `normal` / `out_vel` / `facing` pointers 776 / 617 (break
// `0x1f0450`) / 650; clean rule-compliant double-`magnitude3d` + inlined `d1`/`d2` + `planar_scale` 443 (3047 B, al=56,
// mk=33). Body unchanged.
// M3 lane 12 r235 (fast screen with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0, 0xa75d0 and 0x2b400, all MATCH; control 198,
// aligned 153, masked 113; the first arm's speed named ahead of its cross re-measured 197). Forms: the direct arm's speed
// bound by `real const &` to the state's field 560 (3032 B), with the first arm's speed named as well 559 (3032 B); the
// direct arm's delta pair, its rotated pair, or both, as aggregate initialisers 198 each (same code). Body unchanged.
// M3 lane 6 r296 (fast screen with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0, 0xa75d0 and 0x2b400, all MATCH; control 198,
// aligned 153, masked 113). Forms: the function as a member of the history record (the record as `this`, the caller's
// call changed with it) 198 (same code); the current velocity as a `vector3f const &` parameter 198 (same code); the
// direct arm with no speed local and its delta pair as one aggregate initialiser 393 (3047 B, aligned 227); the first
// arm's input scale ahead of its cross with the cross through the file's staged cross helper 519 (3057 B); the scale,
// the facing row, then the staged cross just ahead of its use 536 (3057 B). Reading of the first cross (operand ranks
// in the reassociation's last sort; a = up, b = facing): the loads at +0 rank by their pointer's symbol number, the
// loads at +4 and +8 by a count of the float values made ahead of them (four states); retail's six products need
// a.k >= b.j, a.k >= b.i, b.i > a.j, a.i >= b.k, a.i >= b.j and b.k > a.j, which is the state one step below main's
// (or three above). The first arm's speed named ahead of the cross (197, a one-use local) gives exactly that step but
// issues the speed load one product early. The held 65 form rebuilt on today's file 65 (3049 B, aligned 36). Body
// unchanged.
// M3 lane GA r84 (62 valid fast trials across 4 batches with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0, 0xa75d0 and
// 0x2b400 all MATCH and 0x1f1460 232 / 0x1f2250 413 unchanged; control 198 at 3047/3047 B; body unchanged). Rebuilt
// the held 65 (`3049 B`, `+0x74`, `626/626` insns, `al=36, mk=29`) and `d1`-inlined leads (`429` with Arm 1 speed,
// `al=31, mk=25`; `430` without Arm 1 speed, `al=35, mk=23`). On the `d1`-inlined lead: unary `-dot3f` / `dot3f`
// swapped / `point_offset_along_vector` 430 each (same code); `shape_dot` on `d2` or `d1` 435; `d1` `dot3f` swapped
// 424 (`al=48`); in-place `+=` on `left` 442; Arm 1 `scaled` first 445; Arm 2 no `speed` local 432; Arm 1 speed after
// cross 434 (`al=37, mk=23`); `projected` kept 275 (`+0x74`); flying #1/#2/#3 `contact_cross` 437/437/435; Arm 1
// `function_1f087b`/`cross3f_staged` 436/431; all-6 `cross3f_staged` 433; flying #1..#3 `contact_cross` + #4 `1f087b`
// 433/436; high-normal direct `state->facing` 444; `vector2d_from_points2d` Arm 2 302/305 (`626/626` insns);
// `vector3f_add` Arm 3 435 (+ `vector2d_from_points2d` 310 at `3047 B`); push `vector3f_add_scaled` 410 (all three
// 490 at `3047 B`); omitting `bool limited_step` moves the ground arm ahead of `ret 8` (365-489). On 65: dropping
// Arm 2 speed / both speeds 82 / 87 (`3048 B`, `626/626` insns); inlining `d2` 433/434; Arm 2 `vector2d_from_points2d`
// 422 (+ Arm 3 `vector3f_add` 423); Arm 3 `vector3f_add` 269; Arm 3 `vector3d_from_points3d` 431; damping
// `planar_scale` 434; Arm 1 `cross3f_staged` 419; history `vector3d_from_points3d` diff/offset 420/65, `vector3f_add`
// out 88 (`3047 B`), all four 419 (`al=40`). On HEAD (198): Arm 2 `planar_scale` on `rotated` 196 (`3050 B`, -2,
// under keep bar; + in-place Arm 3 delta 578); `d1`-inlined `dot3f` low-normal 501 (+ `1f087b` 504; + both
// `magnitude3d` 488). Confirms `d1` inlining shifts caller-local count by -1 (snapping 7/8 low-normal diffs to leave
// only `d2 * normal.i`, while flipping Arm 1 and flying #2/#4 operand ranks). Body unchanged.
// M3 lane GD r22 (29 compiled fast trials across 2 batches with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0, 0xa75d0 and
// 0x2b400 all MATCH and 0x1f1460 232 / 0x1f2250 413 unchanged; control 198 at 3047/3047 B, al 211, mk 113; body
// unchanged). Clean forms on HEAD: `point2f_normalize.h`'s `planar_scale` on rotated+limited 196 (3050 B, -2 under keep
// bar); 2-use `dt` in Arm 2 / Arm 3 / both 578 / 498 / 528; dropping `input` pointer local 542; `vector3f_scale` +
// `vector3f_add_scaled` for flying/low desired 515; `const &` bindings for `facing` and `normal` 198 (same code). On the
// held 65 lead: `point2f_normalize.h`'s `planar_scale` 65 (3049 B, +0x74, 626/626, same code); dropping `planar_scale`
// on Arm 2 rotated / limited / both 538 / 415 / 420; writing Arm 1's last `add_scaled` / `vector3f_scale` inline 549 /
// 309 (without Arm 1 speed 431); Arm 1 `cross3f_staged` + no Arm 2 rotated `planar_scale` 425; writing low-normal
// projection #1 / #2 / both inline 94 (fixes `normal.i * d1`) / 284 / 122; bare low-normal dots 101; writing flying #4
// inline 409 (mk 30, + `d1`-inlined 434); `const &` `normal` in flying / low / both 428 / 411 / 415. On `d1`-inlined:
// restoring caller-local count via 2-use Arm 2 `dt` / Arm 3 `dt` / history `game_time` 547 / 389 / 165 (`165` reverts
// low-normal back to `normal.i` in `xmm6`, proving `normal.j` in `xmm6` tracks caller-local count `N - 1` mod 8 rather
// than `d1`'s AST); without Arm 1 speed + no Arm 2 rotated `planar_scale` 235 (snaps low-normal `[510..540]` verbatim);
// + Arm 1 inline scale 426. Body unchanged.
// M3 lane 12 r239 (H2M_FAST with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0 and 0xa75d0, all MATCH; control 198; body
// unchanged): lane 13 r174's held leads re-applied 67 (3048 B) and 91 (3047 B). Retail keeps the direct arm's normalise
// result in its own register (`movaps xmm1, xmm0` at 0x1f0a86) and compares it with the reloaded step, as the named
// length does; the 91 lead with that test unnamed 573 (3055 B). On main: a two-use history-time local 485 (3053 B); the
// input length through shape_dot 190 (3047 B, re-measured; its x87 sum is (j2 + k2) + i2 where retail's is (i2 + j2) + k2,
// so not retail's arithmetic); the low-normal arm reading the state's normal in place 549; all three 228.
// M3 lane 5 r302 (H2M_FAST with 0x1f0450 and 0x24590 MATCH; control 198): the general arm's step computed ahead of its
// limited copy 208, ahead of the scaled vector 211; the direct arm's limited copy ahead of its step 210 (3048 B); the
// first arm scaling `&state->input` in place of the input pointer 485 (3055 B); the input pointer declared after the
// four flags 214. Body unchanged.
// M3 lane 11 r219 (fast screen with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0 and 0xa75d0, all MATCH; control 198): the held
// 52 lead re-applied 52 (3048 B). On it: the input length as `(i*i + j*j) + k*k` 60; `k*k + (j*j + i*i)` 60; `k*k +
// (i*i + j*j)` 60; a bare `k*k + j*j + i*i` 402 (3050 B); through dot3f 402 (3050 B; the x87 block keeps the lead's
// j2, k2, i2 order whatever the source tree); the first arm's named speed after the cross call or after the scaled
// vector's declaration 55 (the speed load moves after the products as retail, but the cross's operand sides flip); the
// speed as a `real const &` at the arm's top 96 (3047 B). Body unchanged.
// M3 lane GC r26 (65 compiled untried fast trials across 6 batches with 0x1f0450/0x24590/0x1f03e0/0x30bf0/0xa75d0/
// 0x2b400 MATCH and 0x1f1460 232 / 0x1f2250 413 unchanged; control 198 at 3047/3047 B, +0xd; body unchanged): zero-one-
// use-local double-magnitude3d + 3-object limiting with 2-use bool limited_step, 2-use reused d in low-normal,
// function_1f087b on flying #1-#3 and low-normal, contact_cross on flying #4, planar_scale(&rotated, state->speed,
// &rotated), inline Arm 2 `limited = direction * step` and direct member output stores reaches 448 (3048 B, 626/626
// insns, al=66, mk=39; + direct first 444 al=62; + input after flags 442 at 3047 B), matching Arm 1's cross and speed
// slot, all 60 Arm 2 insns, input magnitude3d, all 91 history insns, low-normal cross #6 and all 4 speed bands verbatim
// while planar_scale's by-value speed commutes Arm 3 out.k and blocks Arm 1's jmp 0x1f0f58 tail-share. Replacing
// planar_scale on rotated with inline `rotated.x *= state->speed; rotated.y *= state->speed;` + function_1f087b on
// flying #4 uncommutes Arm 3 out.k and restores Arm 1's tail-share at 305 (3054 B, 627/626, al=56, mk=40; + swapped
// history vector3f_add 305; + inline history change 305 / 301 direct-first / 306 fly4 contact_cross; without fly4 303);
// restoring 2-use `real speed = state->speed;` after rotated + swapped history vector3f_add returns to exact 3047 B and
// 626/626 (451 al=71 mk=44; fly4 contact_cross 450 al=68 mk=41; direct-first 447 al=67), confirming any binding of
// state->speed in Arm 2 re-commutes Arm 3 out.k. Also tried: omitting bool limited_step on double-magnitude3d bases
// 493-590 (shifts ground arm ahead of ret 8); 2-site rotate_planar helper 487 on main / 577 on clean double-magnitude3d;
// Arm 1 point_offset_along_vector 198 (same code); low-normal separate point_offset_along_vector 479; main
// magnitude3d(&change) alone 509; main history helpers 497 (+ magnitude3d 506, al=134, mk=92); 2-use Arm 2/3 dt and
// history game_time 488/315/530; Arm 3 vector3f_add 560/404, inline scale 567/407, add_scaled push 565/411. Body
// unchanged.
// M3 lane GD r33 (36 compiled untried fast trials across 2 batches with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0, 0xa75d0
// and 0x2b400 all MATCH and 0x1f1460 232 / 0x1f2250 413 unchanged; control 198 at 3047/3047 B, +0xd; body unchanged):
// on the zero-one-use-local double-magnitude3d + 3-object-limiting base (repro 448 at 3048 B, 626/626, al=108, mk=94):
// Batch 1 tested clean multi-use local/helper variations targeting Arm 3 out.k uncommutation and Arm 1 tail-share: inlined
// d1/d2 569 (+ flying #4 function_1f087b 569), inline Arm 3 limited scale 567 (+ inlined d1/d2 566, + scaled + fly4
// function_1f087b 448 at 3047 B), keeping vector3f scaled 400 at 3047 B (+ inlined d1/d2 443 at 3047 B), keeping low-normal
// normal ptr 467, keeping projected/side with inlined d1/d2 421 at 3047 B, Arm 2 facing ptr 479, dropping high-normal facing
// ptr 559 (+ inline Arm 3 limited 556), Arm 2 2-use speed + planar_scale on limited 567, vector2f_normalize.h planar_scale
// 448 (same code), Arm 3 swapped vector3f_add 560, Arm 2 <= swap 448, and Arm 1 7-use `vector3f *out_vel = (vector3f *)
// (out + 0xc)` 458 (al=94, uncommutes Arm 3 out.k to xmm0, restores Arm 1 tail-share and matches all 4 speed bands verbatim
// via out_vel store-forwarding of xmm2 across Arm 1's add_scaled). Batch 2 tested Arm 1/2/3/history pointer/scale splits:
// Arm 1 up/facing/both ptrs 557/561/412, out_vel in Arm 2 / Arm 3 / history / A2+A3 / A3+hist / A2+A3+hist 479/475/475/
// 561/561/567, A1 up+A2 out_vel 465, A1 facing+A3 out_vel 467, Arm 1 out_vel after vector3f_scale / on first two calls
// 449 / 502 (both 3047 B, both restore out.k=xmm0 and Arm 1 tail-share via xmm2 forwarding), Arm 1 3-use speed inline scale
// 562 / at top 557, Arm 1 inline facing scale 569, flying normal ptr 579, Arm 3 push normal ptr 475. Body unchanged.
// M3 lane GD r36 (38 compiled untried fast trials across 3 batches with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0, 0xa75d0
// and 0x2b400 all MATCH and 0x1f1460 232 / 0x1f2250 413 unchanged; control 198 at 3047/3047 B, +0xd; body unchanged):
// on the zero-one-use-local double-magnitude3d + 3-object-limiting base (`c00`, 448 at 3048 B): Batch 1 tested
// `vector2d_from_points2d` Arm 2 407 (3047 B), `vector3d_from_points3d` Arm 3 566, both 573, `planar_scale` on both
// Arm 2 rotated and limited 407, damping `planar_scale` 569, Arm 2 `vector2d_from_points2d` + Arm 3 `vector3f_add` 411
// / push `vector3f_add_scaled` 495, full history `vector3d_from_points3d`+`vector3f_add` 423 (3047 B), all-6 crosses
// through `function_1f087b` / `cross3f` / `cross3f_staged` 574 / 560 / 564, nested `if (state->flags & 1)` 617 (on
// HEAD 635), 1-bit `dword` flag bitfields via `TEST_FIELD_BIT` 462 (on HEAD 196 at 3050 B, -2 under keep bar), typed
// settings/out/history struct views 448 (on HEAD 198, same code), Arm 1 scale before cross 462, separate gravity `if`s
// 568, `magnitude3d(input)` 559, and Arm 1 in-place `scaled = *input` 635 (`ts=Y, ok=OK`). Batch 2-3 found that using
// `vector3f_assign` on Arm 2 output alone on `c00` drops `c00` from 448 to 282 (3049 B, 626/626 insns, `ts=Y, ok=OK`,
// matching Arm 1 tail-share and all of Arm 3 limiting/damping/gravity/output with zero one-use locals; Arm 3 alone 289
// `ts=Y`; both 572; + Arm 2/3 diff helpers 332; `grounded` bool 435 `ts=Y, ok=OK` / on HEAD 584; HEAD + `c00` low-normal
// / Arm 2 / Arm 3 limiting 496 / 450 / 505). On `282`: swapped history `vector3f_add` 282 (`real_point3d_set` 282 same
// code), + `planar_scale` on both Arm 2 sites 273 (3048 B, 626/626, al=101, mk=82), + flying #4 / Arm 1 `function_1f087b`
// 286 / 288 (3047 B), + inlined `d1`/`d2` 292 (3047 B), inline history `change` 476, Arm 2 `speed` local 512. None
// beats HEAD's 198 because Arm 2 `vector3f_assign` tail-merges its `out.k` store and shifts lines 132-255 by 1. Body
// unchanged.
// M3 lane GB r97 (21 compiled untried fast trials across 2 batches with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0, 0xa75d0
// and 0x2b400 all MATCH and 0x1f1460 232 / 0x1f2250 413 unchanged; control 198 at 3047/3047 B, +0xd; body unchanged):
// on HEAD 198: `vector3f_add` on history final output, `vector3f_scale(&limited, step, &limited)` in Arm 3, and
// `real_point3d_set` in Arm 2 / Arm 3 / both all tie 198 (`3047 B, 626/626`); 2-site `__forceinline shape_slope_lerp`
// helper 236 (`3035 B`, drops 2nd `state->settings` reload); `vector3f_add_scaled` on low-normal `projected`/`side`
// 479 (`3049 B`); `vector3d_from_points3d` on Arm 3 `delta` 484 (`3052 B`); `vector3d_from_points3d` on history
// `offset`/`relative` + `vector3f_add` 501 (`3056 B`); `planar_scale` on both Arm 2 sites 567 (`3054 B`). On the
// zero-one-use-local double-`magnitude3d` + 3-object-limiting base (`vector3f_scale(&desired, magnitude, &scaled)`,
// direct Arm 2 stores): base 565 (`3049 B`); `vector3f_assign` on Arm 3 ONLY + `planar_scale` on both Arm 2 sites +
// swapped history `vector3f_add` restores Arm 1 tail-share (`ts=Y`) at 307 (`3035 B`; identical with `real_point3d_set`
// or flying #4 `function_1f087b`; + history final `vector3f_add` 300 at exact `3047 B`; + `shape_slope_lerp` 303 at
// `3023 B`; + low-normal `vector3f_add_scaled` 318 at `al=188, mk=148`; + Arm 3 `vector3f_scale` 342; rotated-only
// `planar_scale` 413); inline `rotated *= state->speed` + `planar_scale` Arm 2 `limited` + `vector3f_scale` Arm 3
// `limited` + flying #4 `function_1f087b` hits 292 (`3052 B, ts=Y, al=181, mk=123`; + Arm 3 `vector3f_assign` 575).
// Body unchanged.
// M3 lane GD r41 (19 compiled untried fast trials across 2 batches with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0, 0xa75d0
// and 0x2b400 all MATCH and 0x1f1460 232 / 0x1f2250 413 unchanged throughout; control 198 at 3047/3047 B, +0xd,
// 626/626; body unchanged): function-scope multi-use locals on HEAD: 4-use / 5-use `dword flags = state->flags` 612
// (`3048 B, mk=96`, sinks `direct` into `else if`) / 552 (`3054 B, +0x2`), 3-use `real speed = state->speed` 598
// (`3047 B, +0x2`, hoists `[esi+0x20]` into prologue), 4-use `real dt = g_510c54->rate` 587 (`3009 B, mk=92`); HEAD +
// 3-object limiting in both arms 272 (`3050 B, 626/626, mk=84`), + direct member stores 574 (`3036 B, mk=70`; + `direct`
// before `damping` 571 at `+0x3d, mk=72`; + fn-scope `speed` 634; + fn-scope `flags` 627); HEAD + `function_1f087b` on
// flying #2/#3 and low-normal 490 (`3058 B, mk=88`). On clean zero-one-use-local double-`magnitude3d` + 3-object-
// limiting (`c00`): fn-scope 3-use `speed` 469 (`3047 B, +0x2`), 4-use `flags` 629 (`3034 B, mk=63`), both 626 (`3038 B`;
// on Arm 2 `vector3f_assign` `282` base 640 at `3029 B`), fn-scope `settings` pointer 510 (`3039 B, mk=64`, eliminates
// slope-band reloads), `direct` before `damping` + `input` after flags 563 (`3049 B, +0x3d, mk=64`), + inline
// `rotated *= speed` + fn-scope `speed` 470 (`3047 B`; + `planar_scale` on Arm 2 `limited` 468; + inlined `d1` 470).
// Body unchanged.
// M3 lane 3 r368 (H2M_FAST with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0, 0xa75d0 and 0x2b400, all MATCH; control 198).
// Frame reading from the allocator's packing view: objects pack by size, then by reference count, highest first, each
// joining the newest cell it does not interfere with. In the direct arm the bounded copy counts 9 references against
// the delta's 6, so it takes the lower cell (magnitude's); in the general arm the bounded copy counts 13 against 9 and
// joins the flying forward's cell, the delta desired's. Retail's homes are the reverse in both arms, so there the delta
// must count at least as many references as its bounded copy. Forms: the direct delta brace-initialised 198, the
// direct bounded copy declared and then assigned 198, the same in the general arm 198, the general arm's scaling
// written `step * limited.i` 198 (same code each); the direct step test on a named length 564 (3030 B); the input
// pointer declared after the four flags 214. Body unchanged.
// M3 lane GD r46 (25 compiled untried fast trials across 2 batches with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0, 0xa75d0
// and 0x2b400 all MATCH and 0x1f1460 232 / 0x1f2250 413 unchanged, 0 caveats; control 198 at 3047/3047 B, +0xd,
// 626/626, al 142, mk 95; body unchanged): on HEAD, direct bit-3 `flying` (no `function_1f1462`), `vector3f const &`
// `input`, Arm 1 `cross3f`, and `__forceinline` 2D limiter all tie 198 (same code); `__forceinline` 3D limiter 208
// (3047 B); Arm 2 3-object limiting alone (keeping `vector3f_assign`, with or without `direction = delta`) 302 (3047 B,
// al 134, mk 97); Arm 3 3-object limiting alone 310 (3047 B); Arm 2 `state->speed * rotated` (no `speed` local) 393
// (3047 B); Arm 2 direct stores alone 545 (3047 B), + 3-obj with/without `speed` 579 (3031 B, mk 73) / 542 (3047 B);
// Arm 3 direct stores alone 562 (3037 B), + 3-obj both arms 547 (3047 B, al 128, mk 92); scaling `desired` in place 501
// (3057 B), dropping `scaled` 499 (3057 B; + Arm 3 direct stores 414 at 3047 B); Arm 1 `function_1f087b` 505;
// `__forceinline` flag-bit helper on 3 / 4 flags 505 / 509 (3057 B). On zero-one-use-local double-`magnitude3d` +
// 3-object limiting: direct Arm 2 `state->speed * rotated` (no `planar_scale`, no `speed` local) 404 (3047 B, 627/626,
// al 131, mk 59, flying #4 `contact_cross`) / 403 (628/626, flying #4 `function_1f087b`), + 4-flag helper 560 (3047 B,
// al 121, mk 47); on `planar_scale` base, 4-flag / 3-flag helper 457 (mk 72) / 480 (3050 B, 626/626, al 116, mk 64).
// Body unchanged at 198.
// M3 lane GD r48 (36 compiled untried fast trials across 3 batches with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0, 0xa75d0
// and 0x2b400 all MATCH and 0x1f1460 232 / 0x1f2250 413 unchanged throughout; control 198 at 3047/3047 B, +0xd,
// 626/626; body unchanged): on clean HEAD (198): 2-object overwrite limiting (normalizing `direction` into `delta`,
// no `else`) Arm 2 / Arm 3 / both 574 / 471 / 561; in-place 2-param `limit_2d_inpl(&delta, step)` / `limit_3d_inpl` /
// both 402 / 424 / 583 (`+ direct` before `damping` `dd` 398 at `+0x31`, passes `+0xc` instead of retail `+0x14`);
// Arm 3 `vector3f_add` 542 (`+ push add_scaled` 543, `+ dd` 538 at `+0x31`); dropping `rotated` local in Arm 2 450
// (`3053 B`); 4-call `flag_bit` helper + `dd` 505 (`3057 B, +0x31`). On zero-one-use-local double-`magnitude3d` +
// 3-object limiting (`c00`) with `dd` (`+0x31` entry): `planar_scale` 564 (`al 125, mk 73`; `dgd` 567; `+ d1` inlined
// 564; `+ Arm 2 vector3f_assign` 545; `+ Arm 3 vector3f_add` 561; no `magnitude` reassign 553; in-place limiters 459);
// `state->speed * rotated` 400 (`3047 B, mk 59`; `+ d1` inlined 400; fly4 `function_1f087b` 399); dropping `rotated`
// with/without `speed` 566 / 573; 4-call `flag_bit` + `dd` with `state->speed * rotated` reaches `al=113, mk=43` (`555`
// at `3047 B`, matching Arm 1's cross/speed/tail-share, input `magnitude3d`, flying #1/#3/#4, Arm 3, history and
// high-normal verbatim with zero one-use locals; `+ input` after flags 557 at `+0x3d, mk 46`; `+ d1` inlined **553**
// at **`3047 B, al=100, mk=38`**; 3-flag helper 402 at `mk 60`), while binding Arm 2 `state->speed` on `flag_bit + dd`
// via `planar_scale` (`453`, 3-flag `476`, `+ input` after `455`, `+ d1` inlined `445`), `speed` before/after `rotated`
// (`574` / `400`, 3-flag `378`), or no-`rotated` `speed` (`546`) still re-commutes Arm 3 `out.k` or drops Arm 2's
// `movaps xmm1, xmm0`. Body unchanged at 198.
// M3 lane 2 r211 (fast screen with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0, 0xa75d0 and 0x2b400, all MATCH, and 0x1f1460
// 232 / 0x1f2250 413 / 0x23de50 45 unchanged in every run; control 198 at 3047/3047 B, 131 lines apart by a masked
// line alignment; body unchanged). Reading of the first cross in the reassociation's last sort: a field read at +4 or
// +8 ranks by the number of its address expression, and those numbers run on through every value-producing
// expression from the function's top, two per expression; the up vector's k read needs a number one expression
// earlier than main gives it. The one entry expression retail's listing lets go is the input pointer: retail's lea of
// the input sits after the gravity store, the last instruction ahead of the first test, which is where the compiler
// itself puts an address that every arm computes. Forms without the function-scope `input` pointer (the first arm
// scaling `&state->input`, the history record assigned from `state->input`): with the input length through the
// existing magnitude3d(&state->input) and the history difference read from the fields 478 (3047 B, aligned 190: the
// entry block is retail's but for the damping bit's register, the lea lands after the gravity store, all six products
// of the first cross and the whole x87 length block are retail's; left in the first arm are the speed load one row
// early, the input.i product copying the speed and the last add-scaled's first product, and the flying arm's crosses
// take the other operand sides); the history difference through vector3d_from_points3d 476 (aligned 211); a
// block-scope pointer for the history difference 472 (aligned 188); main's explicit length through a block-scope
// pointer 485 (3061 B, aligned 123); the length read from the fields 542 (aligned 147). On the first of those: the
// history length through magnitude3d 485 (3052 B); the direct arm's output as three member stores 552 (3038 B), the
// general arm's 561 (3036 B), both 407 (3047 B, aligned 187), both with the history length through magnitude3d 573
// (3033 B, aligned 178), that with the block-scope history pointer 485 (3035 B) or the points helper 489 (3031 B).
// A three-object limiting form rebuilt from lane 13 r174's description (direction copy, named length, planar_scale
// and vector3f_scale into `limited`, the general delta built in place, member stores, the low-normal arm reading the
// field): 565 (3038 B, aligned 87); with the shape_dot length and `direct` declared first 562 (aligned 79); with the
// first arm's speed named and the input pointer declared last 555 (aligned 71; not the held patch's 52, whose text
// this lane does not have). The rebuilt form without the input pointer 543 (3049 B, aligned 111); with `direct`
// first 539 (first difference +0x65: the entry block and the first cross exact); with the history length through
// magnitude3d 417 (3051 B); with the block-scope history pointer 553 or the points helper 552 (3047 B). None beats
// 198, so nothing is kept. Lead: retail most likely has no `input` local at all (pointer reads where a helper takes
// `&state->input`, field reads elsewhere, the address shared by the compiler); the held near-match forms were all
// built around the local and are worth re-measuring without it. A one-change-at-a-time search over that rebuilt form
// without the input pointer (39 more screens, ranked by the aligned count, then by length): main's explicit length
// read through a block-scope pointer in the general arm, the history difference from the fields, main's low-normal
// pointer, both limiting arms in the three-object form and member stores for both outputs 546 (3047 B, aligned 69:
// the whole first arm is retail's, its speed load, its input.i product, the last add-scaled and the shared out.k
// store included, with no declaration moved and no named speed; left are the damping bit's register, the direct
// arm, the x87 load order, two products of one flying cross, the history block's two pointer reads and its
// faddp/fsqrt slots, the low-normal rows and both speed bands' registers); that with `direct` declared first 542
// (aligned 65), with the length as sqrt(shape_dot(*input, *input)) too 543 (aligned 64, the best found). Singles
// from the 64 form: magnitude3d(&state->input) 544 (3050 B, aligned 81), magnitude3d through the block pointer 539
// (3051 B, 74), the length from the fields 489 (147); the history difference through a block pointer 562 or the
// points helper 558 (3036 B, 81/82); the history length through magnitude3d 555 (3039 B, 113); each of the four
// flying crosses switched between contact_cross and function_1f087b 534 (3051 B, 71-73), the low-normal cross
// switched 531 (3048 B, 75); the direct arm's length unnamed 297 (3055 B, 96), its speed unnamed 418 (166), the
// general arm's length unnamed 536 (86); the low-normal arm reading the field 549 (71). Singles from the 69 form:
// the general arm in main's two-object form 555 (125), main's direct arm 302 (3056 B, 103), three objects with
// `scaled` kept 558 (3048 B, 95), the direct output through vector3f_assign 453 (94), the general output through it
// 406 (97). Reading of the direct arm on these forms: retail's fallback copies delta into the normalised copy's own
// cell (+0x14) and loads from there, which is main's two-object form with the two cells the other way round, so the
// three-object form there is not retail's source even where its cells agree.
// M3 lane GD r54 (49 compiled untried fast trials across 4 batches with 0x1f0450/0x24590/0x1f03e0/0x30bf0/0xa75d0/
// 0x2b400 all MATCH and 0x1f1460=232, 0x1f2250=413 throughout; control 198 at 3047/3047 B, +0xd; body unchanged):
// in-place 2-step/3-step Arm 2 delta (scale + planar_add_scaled / + scale + sub) and in-place Arm 3 delta
// (vector3f_scale + -= current) on HEAD: 2-step Arm 2 506, 3-step Arm 2 501, in-place Arm 3 501, combined 494/493;
// plus direct member stores 305 (626/626i, al 114, mk 74) / 431 (al 104, mk 84); plus dropping function-scope `input`
// 311 / 441 (al 89, mk 67; Arm 3 only 397; Arm 2 only 550 at 3047 B; unnamed speed 392; vector3d_from_points3d Arm 2
// sub 434); plus `direct` first 307 / 437 (+0x3d, al 85, mk 67, entry + Arm 1 exact; unnamed speed 398; Arm 2
// vector3f_assign 549). On that 437 base: Arm 3 `vector3f_add` (either arg order) 265 (3052 B, 626/626i, +0x3d, al 85,
// mk 67, restores Arm 1 tail-share); reversed member stores 437; history pointer 426; `magnitude3d` history 427 (3035 B;
// + `vector3f_add` 437; + `function_1f087b` flying crosses 427); `limit` by-value helper 654 (3135 B), by-ref 437,
// declared before `delta` or renamed 437; 3-object limiting in both arms 423 (3047 B, a2=+0x14, a3=+0x20). On HEAD:
// Arm 3 `vector3f_add` 542 (3047 B); dropping `input` 485 (+ `direct` first 481); swapped history `desired` order 370.
// Structural finding on the 265 base: 3-object limiting in Arm 3 alone (keeping retail's 2-object limiting in Arm 2!)
// flips BOTH Arm 2 and Arm 3 stack homes to retail's exact +0x14 / +0x20 and ties 198 (3054 B, +0x3d, 626/626i, al 155,
// mk 125; identical to 3-object in both arms 198; without `direct` first 202; Arm 2 3-object alone stays 265 at
// +0xc/+0x2c; Arm 2 `vector3f_assign` 384 at +0x65; HEAD-style `noin` + Arm 3 3-object 470 at 3047 B, al 117, mk 66).
// Applying Arm 3 3-object limiting alone onto HEAD (`input` kept) also lands +0x14/+0x20 across all 10 variants:
// in-place Arm 3 + direct Arm 2 + Arm 3 `vector3f_add` 460 (3047 B, al 113, mk 71; + `direct` first 456 at +0x31, al
// 109; Arm 3 `vector3f_assign` 543), + direct Arm 3 279 (3049 B, 626/626i, al 120, mk 82), HEAD Arm 3 + direct Arm 2
// + `vector3f_add`/direct Arm 3 471/471 (3047 B; Arm 2 `vector3f_assign` 547), 3-step/2-step Arm 2 + in-place Arm 3
// 523/568/525. Body unchanged at 198.
// M3 lane GA r120 (30 compiled untried fast trials across 2 batches with all 6 matched peers 0x1f0450, 0x24590,
// 0x1f03e0, 0x30bf0, 0xa75d0 and 0x2b400 MATCH and 0x1f1460=232 / 0x1f2250=413 unchanged throughout, 0 caveats;
// control 198 at 3047/3047 B, +0xd, fr=0x30, 626/626, al=153, mk=78; body unchanged): on HEAD 198: existing `cross3f`
// on all 5 `contact_cross` sites or flying+low-normal, high-normal / both `j`-sum swaps, `shape_dot` argument swaps
// (`d2` or both), `delta`/`limited` renames, unary `-shape_dot`, LHS damping/step multiplies, and typed settings
// struct views all tie 198 (`3047 B`, same code); `cross3f` including flying #1 496 (`3056 B`); `cross3f_staged` on
// flying #4 / all sites 370 / 501; dropping `facing` or `normal` local 494 / 549 (each fixes Arm 1's last add-scaled
// product via expression numbering, `ins=629/626`; both + `d2` swap 498 at `al=169, mk=79`); `magnitude3d(input)` /
// both `magnitude3d` on `198` base 297 (`3036 B`) / 487 (`3047 B`); low-normal `dot3f` 205 (`3050 B, mk=74`); Arm 2
// `vector2d_from_points2d` 490 (`3056 B, al=141, mk=67`: fixes Arm 1 add-scaled, flying #3 and low-normal cross
// operand sides); 15-use `out_vel` pointer 586 (`3033 B`); dropping `bool limited_step` (moving `gravity = false` into
// `if`/`else`) inline-places Arm 3's `else` block at 549 (`al=428`, + 3-obj Arm 3 `500`, + direct stores `515`/`511`,
// without `input` `558`/`508`, + both `magnitude3d` `515`), confirming retail keeps the `limited_step` bool for the
// cold `else` block at `0x1f141d`. Body unchanged at 198.
// M3 lane 6 r305 (fast screens with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0, 0xa75d0 and 0x2b400 MATCH and 0x1f1460 232 /
// 0x1f2250 413 in every run; control 198 at 3047 B, 131 rows apart by a masked line alignment; body unchanged). Frame
// reading from the packing ledger: objects pack by size, then references, each joining the newest cell group it does
// not overlap. Among the 8-byte objects the direct arm's limited copy (9 references) is packed ahead of its delta (6)
// and joins the length's cell, so delta gets the next cell; retail has delta in the length's cell (+0xc) and the copy
// above it (+0x14). Among the 12-byte ones the order is the flying left 18, desired 15, forward 13, the general
// arm's limited copy 13 (it reaches 13 after forward) and its delta 9, so the copy joins forward's cell (+0x2c) and
// delta desired's (+0x20); retail has the copy in desired's and delta in forward's. Retail's own instructions give
// the same 6/9 and 9/13 reference counts, so its copies were packed behind their deltas for another reason than the
// counts read from the final code: one more reference on the general copy than forward has (14 or 15) would already
// give retail's cells there, and r54's three-object arm does it by replacing the copy with a 7-reference object.
// Forms: both outputs as three member stores in i, j, k order (retail stores each sum as it is formed; main forms k,
// j, i first) 311 (3052 B, aligned 125); with the direct arm's rotation written into delta and scaled in place 578
// (3033 B, aligned 140/144: the rotated pair is still substituted into the scaled rows); the in-place rotation alone
// 506 (3054 B, aligned 139/137); the direct arm's member stores alone 545 (aligned 166/164); the general arm's alone
// 562 (3037 B, aligned 141/143). Retail multiplies a copy of the speed by the finished rotated x (both rotated
// values are held in registers before the first scaled row), which none of these reproduces.
// M3 lane 6 r307 (reduced-image screens with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0 and 0xa75d0, all MATCH; control 198
// at 3047 B, aligned 153, masked 113). The general arm's `else limited = delta;` copy reads retail's delta home at
// +0x2c into +0x20; ours the reverse. Forms: the gravity clear as `gravity = gravity && limited_step && !flying;` 467
// (3066 B); the settings bit-2 test without its `(bool)` cast 405; the general arm's gravity cleared in the copy's
// `else` arm plus `if (flying) gravity = false;` with no step flag 555 (3050 B); the history time test as
// `history time == game_time - 1` 199; the result bit as one ternary store 200. Body unchanged.
// M3 lane 3 r373 (reduced-image screens with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0 and 0xa75d0, all MATCH; control 198
// at 3047 B, aligned 153, masked 113). Forms in the history block: the stored position read through a vector pointer
// local (difference and the store back) 360 (3050 B); the stored time named for its two reads 485 (3053 B); the
// change's length through the existing magnitude3d 509 (3057 B); the output velocity through a vector pointer local
// for the relative vector and the write back 494 (3056 B); the output's previous velocity through a const vector
// pointer for the sum and the offset 476 (3047 B). Body unchanged.
// M3 lane 14 r218 (reduced-image screens with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0, 0xa75d0 and 0x2b400, all MATCH;
// control 198 at 3047 B). The first arm's cross through the header's cross3f 198 (same code), through the file's staged
// cross helper 505 (3057 B); the direct arm's two bounded copies member by member 597 (3015 B); its step scale with y
// first 198 (same code); the three flag bits as bool casts of the shifted word 196 (3050 B: the head is unchanged, the
// damping bit still in ECX; the change is a longer sequence further on, not a gain). Body unchanged.
// M3 lane 5 r315 (reduced-image screens with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0, 0xa75d0 and 0x2b400, all MATCH;
// control 198 at 3047 B, aligned 153, masked 113). Forms: the direct arm's bound written back into delta (no fallback
// copy) 574 (3029 B), the general arm's 471 (3068 B), both 561 (3050 B); the direct arm's delta and bounded copy as
// one two-element local (delta first) 560 (3039 B), the general arm's (bounded copy first) 400 (3049 B: the pair then
// takes one 24-byte cell and every later home moves up), both 427 (3049 B); the general length through sqrtf 305
// (3036 B), the history length through sqrtf 198 (same code), both 313 (3033 B). Body unchanged.
// M3 lane 13 r222 (reduced-image screens with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0, 0xa75d0 and 0x2b400, all MATCH;
// control 198 at 3047 B, aligned 153). Retail's caller sets up the state pointer (ESI) ahead of its two pushes and the
// output (EDI) after them; parameter orders on that reading, definition and call together: (out, history, current,
// state) 198 and (history, current, out, state) 198 (both the same code: the output's place changes nothing); (out,
// state, history, current) 401 and (history, out, state, current) 401 (aligned 157: the state ahead of the current
// vector turns the products). The damping bit declared after the other two flag bits 197 (aligned 152; damping's
// extraction moves to EDX but the gravity spill and the input address still change places; declaration order, under
// the bar). Retail's first arm shares the general arm's out.k store (`jmp 0x1f0f58`), which needs that arm's k row to
// end in XMM0 as its i and j rows do. Body unchanged.
// M3 lane 11 r232 (reduced-image screens with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0, 0xa75d0 and 0x2b400, all MATCH;
// control 198 at 3047 B). The flag bits read as masks (`(state->flags & 0x10) != 0`) for damping, for damping and
// direct, and for all three 198 each (same code: the mask folds to the shift form, so the expression count ahead of
// the first cross does not move and its facing products keep the facing component first). Both speed-band products
// with their factors written the other way round 198 (other code, same count), and 60 on lane 11 r219's held lead,
// which re-measures 60 at 3048 B (was 52): retail puts the first factor of each band's product in XMM0, ours in
// XMM2 whichever way it is written. Body unchanged.
// M3 lane 13 r226 (reduced-image screens with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0, 0xa75d0 and 0x2b400, all MATCH;
// control 198 at 3047 B). Forms: the history's stored input copied from `state->input` 198 (same code); the first arm's
// gravity clear ahead of its cross 197 (statement order, one point: not kept); the input pointer declared `const`
// 198; the direct arm's gravity product written rate first 198 (same code); the result bit's test negated with its
// arms swapped 200. Body unchanged.
// M3 lane 5 r320 (reduced-image screens with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0, 0xa75d0 and 0x2b400, all MATCH; control
// 198 at 3047 B, aligned 153, masked 113). Lane 11 r219's held 52 lead rebuilt 52 (3048 B, 18 hunks left: the first arm's
// speed load, the input length's x87 order, one product's sides, two loads' schedule, the low-normal products and the
// speed bands' XMM0/XMM2); without its declaration moves 58, also without the first arm's speed local 63. On that 63 form
// each of its pieces is load-bearing: both one-use length locals folded into their tests 539, the direct arm's alone 575,
// the general arm's alone 261; the output rows through vector3f_assign 540; the direct arm's speed passed by value 71; the
// input length written out again 71. Each piece alone on main: the low-normal arm reading the normal through the state
// (no pointer local) 549; the general delta scaled into place and the current position subtracted in place 501 (3057 B);
// the direct arm through vector2f and planar_scale 567 (3054 B); the general bound through a direction copy and
// vector3f_scale 468; the last two together 505. The input length through length_sq3f or dot3f 297 (3036 B); the
// history maximum through shape_dot 505, with the input length through shape_dot as well 497. The input length through
// shape_dot alone re-measured 190 in the fast and the plain check (lane GA r27's form; not kept for its reason: it sums
// (j2 + k2) + i2 where retail sums (i2 + j2) + k2). Body unchanged.
// M3 lane 3 r381 (reduced-image screens with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0, 0xa75d0 and 0x2b400, all MATCH each
// run; control 198 at 3047 B). Lane 13 r174's held lead re-applied 67, with lane 3 r329's three steps 52 (3048 B; the
// direct arm's speed must be named just ahead of its planar scale: named at the arm's top 541). On 52: the first arm's
// speed named after its cross 55 (3048 B); the general input length through the existing magnitude3d 402 (3050 B);
// the low-normal arm's basis copy declared after its cross and normalisation 236 (3068 B); the history offset computed
// ahead of the maximum 52 (same code); the speed bands read through a `real const *` to the settings' band block
// 390 (3040 B). Body unchanged.
// M3 lane 11 r237 (reduced-image screens with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0, 0xa75d0 and 0x2b400, all MATCH each
// run; control 198 at 3047 B, aligned 153). The flag locals typed `byte` in place of bool: damping 592 (3025 B), direct
// 597 (3023 B, first +0x6), gravity 592 (3025 B), flying taking the bit helper's byte result 198 (same code), all four
// 196 (3050 B, aligned 192; two points, not kept). Body unchanged.
// M3 lane GA r127 (fast screens with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0, 0xa75d0, 0x2b400, 0x1f1460, 0x1f2a80,
// 0x1f19c0 and 0x146650, all MATCH each run; plain-verified 198 -> 110 at 3047/3047 B, 0x1f2250 unchanged at 410).
// Kept real-forms-only body (110): existing component_time_step(), function_146650(), magnitude3d, planar_scale,
// dot_product2d, dot3f, vector3f_add_scaled, vector3f_scale, vector3f_add, vector3d_from_points3d, uniform
// contact_cross, three-object limiting and uniform state->input/state->normal reads (main flag order and direct-arm
// step order preserved, no added one-use locals). Held leads (held as a patch, match-only parts named): declaring
// direct-arm `direction` ahead of `step` gives 91 (3047 B, aligned 52, masked 42; Arm 2 exact; match-only: moved
// declaration); adding one-use `length` locals in Arms 2 and 3 plus declaring `direct` ahead of `damping` gives 23
// (3047 B, aligned 21, masked 16; 9 of 12 sections byte-exact, leaving only Arm 1 up.i*facing.k/facing.i*up.j,
// high-normal facing.i*input.j and low-normal normal.i products; with main flag order 27, with direct-arm `speed`
// local 23 masked 18; match-only: flag declaration order, Arm 2 step/direction order and one-use length locals).
// Other trials on the 23 lead: function_146650() at push check 240; removing `limited_step` 321 (moves else block);
// removing history `maximum` 41; two-object direct limiting 426; `settings` local at entry/ground/bands 610/258/258;
// vector2d_from_points2d in Arm 2 414 (high-normal exact); Arm 3 `scaled` + vector3d_from_points3d 69; in-place
// Arm 3 vector3d_from_points3d + vector2d_from_points2d + inlined low-normal dots + no `maximum` 199 (all 160
// ground-branch insns byte-exact: high-normal, low-normal cross, low-normal projection and speed bands all 0 diffs,
// leaving Arm 1/flying/history); inlined low-normal dots on 23 397/403, single reused low-normal dot local 41;
// planar_scale for damping 41; dot_product2d_stepwise 251; Arm 2 vector3f_assign 330; manual Arm 2 rotation scale
// 249/549; helper-based flying/low-normal desired 444/287; shape_dot in low-normal 60; point_offset_along_vector 23;
// cross3f 23; Arm 1 function_1f087b/cross3f_staged 151/149; return-pointer inline helper signatures 23; void planar
// scale (vector2f_normalize.h) 23; file-local projection/rotation helpers 384/486; 11 other parameter orders (history
// before current) 23 (current before out) or 280 (out before current, Arm 3 +3); typed s_shape_state/output params 23;
// region-local pointers (Arm 1 up/facing 106/80, flying/Arm 3 normal 417/493, history tick/carrier/velocity 267/297/267);
// low-normal cross via &forward 72; manual Arm 1 scale 528; component_time_step() first 23.
// M3 lane GD r67 (65 untried compiled fast trials + 5 repros across 5 batches with 0x1f0450, 0x24590, 0x1f03e0,
// 0x30bf0, 0xa75d0, 0x2b400, 0x1f1460, 0x1f2a80, 0x1f19c0 and 0x146650 all MATCH except function-level output
// pointer breaking 0x1f0450; control 110 at 3047/3047 B, +0xd, aligned 69, masked 40; body unchanged). On HEAD (110):
// in-place Arm 2 direction 444 (both arms + split gravity 491, Arm 2 in-place + Arm 3 split gravity 510), dropping
// high-normal `facing` pointer 437, entry flag order damping/flying/gravity/direct 124, typed settings fields 110,
// file-local push-timer helper 110, damping `planar_scale` keeping `fraction` 110 (without `fraction` 422), Arm 3
// `vector3d_from_points3d` 434 (with `planar_scale` 434), Arm 2 `vector2d_from_points2d` 413 (both 294). On the held
// 23 lead (re-measured 23, 3047 B, +0x65, aligned 23, masked 13: 6 commutative `mulss` operand flips on `up.i`,
// `facing.i` and `normal.i` across Arm 1, high-normal and low-normal): direct bit-3 `flying` (no `function_1f1462`),
// `function_1f1462` for `gravity`, file-local push-timer helper, swapped `dot_product2d` args, damping `planar_scale`
// keeping `fraction`, swapped `vector3f_add` args in Arm 3/history, and non-const `current`/`state` all tie 23;
// Arm 3 `vector3d_from_points3d` alone 117 (3047 B, +0x2c0: clears Arm 1/2/3/input/bands to 0 diffs while shifting
// history/high-normal; with `planar_scale` 117, + inlined Arm 3 add 144, + inlined history difference/offset/relative
// 53/242/84, + `vector2d_from_points2d` 256); dropping only Arm 3 `length` 59 (only Arm 2 `length` 414); dropping
// high-normal `facing` pointer 55 (with inlined low-normal dots 58 at 3048 B, high-normal and bands 0 diffs; with no
// `maximum` 399; with Arm 3 `vector3d_from_points3d` 485; with inlined history difference 279); Arm 2 `facing` pointer
// 246 (Arm 1 drops 4 -> 2); function-level `facing` / output-velocity pointers 627/652; Arm 1 without `scaled` 450,
// inlined Arm 1 cross 567; Arm 2 `real_point3d_set` 330; Arm 3 push via `vector3f_add_scaled` 312 or `vector3f_scale`
// + `vector3d_from_points3d` 310; inlined Arm 3 `vector3f_add` 60; no `fraction` 61; inlined `d1`/`d2` dots
// (both/d1/d2) 65/62/84 (without `d1`/`d2` locals 397), inlined low-normal `vector3f_add_scaled` 65, flying+low-normal
// `vector3f_scale`+`vector3f_add_scaled` desired 421; in-place Arm 2/3 direction + split gravity 374/343; file-local
// 2-D rotation / speed-band interpolation / plane-projection helpers 313/250/377 (3024-3035 B). Body unchanged at 110.
// M3 lane GD r69 (34 untried compiled fast trials + 1 repro across 2 batches with 0x1f0450, 0x24590, 0x1f03e0,
// 0x30bf0, 0xa75d0, 0x2b400, 0x1f1460, 0x1f2a80, 0x1f19c0 and 0x146650 all MATCH, 0 caveats; control 110 at
// 3047/3047 B, +0xd, aligned 110, masked 40; body unchanged). On HEAD (110): `function_30bf0(&desired)` in both
// ground branches, history `offset`/`relative` before `maximum`, `cross3f` at all six crosses, and
// `point_offset_along_vector` in Arm 1, low-normal, or both all tie 110 (same code); `point_offset_along_vector` in
// the Arm 3 push 350 (3039 B); history `offset`/`relative` without `maximum` 422 (3050 B); dropping `limited`
// (`direction = delta` in `else`) in Arm 3 / Arm 2 / both / with split gravity / full combo 446/446/447/447/453;
// `(bool)((state->flags >> N) & 1)` or 1-bit `s_shape_carrier_contact` bitfields via `TEST_FIELD_BIT` for all three
// flags 97 (3048 B, masked 32; NOT kept: length 3048 B moves away from retail 3047 B and regresses the held 23 lead
// to 60; damping-only 511, direct-only 370). On the held 23 lead (re-measured 23 at 3047 B, +0x65, masked 13):
// `function_30bf0(&desired)` in both ground branches, history `offset`/`relative` before `maximum` (alone or with
// both `function_30bf0`), and `point_offset_along_vector` in Arm 1 / low-normal / both all tie 23; `(bool)` cast or
// 1-bit bitfields on all three flags 60 (3047 B); history `offset`/`relative` without `maximum` 41 (3048 B); dropping
// `limited` (`direction = delta` in `else`) in Arm 2 / Arm 3 / both 428/83/265; Arm 1 `scaled` before cross 205;
// flying / low-normal `desired` via `vector3f_scale` + `vector3f_add_scaled` 438/279; `point_offset_along_vector` in
// the Arm 3 push 312. Body unchanged at 110.
// M3 lane GA r132 (39 untried compiled fast trials + 1 repro + 16 tail symbol-phase diagnostics across 2 batches;
// control 110 at 3047/3047 B, +0xd, aligned 68, masked 37, 0 caveats, all 10 matched peers MATCH except Arm 1
// `vector3f_rotate_into_axes` breaking 0x1f0450 to 41; body unchanged). On HEAD (110): `sqrt(length_sq3f(...))` on
// input or history change and alphabetical local renames tie 110 (same code); manual Arm 2 scale/add-scaled
// 547/416/549, parenthesized `sqrt` 447, manual Arm 3 scale/add-scaled 129/413, Arm 1 `matrix3x3` +
// `vector3f_rotate_into_axes` 759, Arm 1 chained `vector3f_scale` + `vector3f_add_scaled` 497, typed pointers for
// settings/history/out/g_51e9c4 366, `game_time >= push_tick` 360, history `!direct` 622, Arm 2 2-use
// `component_time_step()` local 573. On the held 23 lead (re-measured 23 at 3047 B, +0x65, aligned 18, masked 10):
// `sqrt(length_sq3f(...))` on input, history change, or both, and alphabetical / z-prefix local renames tie 23 (same
// code); manual Arm 2 scale/mul-assign/add-scaled/both 249/561/468/429 (with Arm 2 add-scaled clearing Arm 1 to
// +0x16d), parenthesized `sqrt` 416, manual Arm 3 scale/add-scaled 96/266, manual history add/final add 496/482,
// Arm 1 `vector3f_rotate_into_axes` 757, `game_time >= push_tick` 325, `.n[0..2]` dot indexing 477, 2-use
// `component_time_step()` local in Arm 2 / Arm 3 / top 550/356/612, `basis_dot_xzy` in low-normal 240. Diagnostic
// tail symbol-count shift k=1..16 cycles period-8 (23, 246, 478, 117, 267, 60, 414, 41, 23, ...), proving no uniform
// symbol-order shift aligns all six remaining `mulss` operand flips simultaneously on the held 23 form. Body unchanged
// at 110.
// M3 lane GC r70 (37 untried compiled fast trials across 3 batches with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0, 0xa75d0,
// 0x2b400, 0x1f1460, 0x1f2a80, 0x1f19c0 and 0x146650 all MATCH, 0 caveats; control 110 at 3047/3047 B, +0xd; body
// unchanged). On HEAD (110): bitmask flag tests `(flags & N) != 0` (3 or all 4), Arm 2 `vector2f`, unary `-dot3f` in
// low-normal, typed `g_51e9c4->unknown18` and a typed output struct parameter all tie 110 (same code); flag order
// `damping, gravity, flying, direct` 125 (`+0x5`), low-normal cross with `&forward` 133 (`3049 B`), 2-site inline 2-D
// rotation helper 441, dropping high-normal `facing` + `damping/gravity/flying/direct` 452 or + Arm 3
// `vector3d_from_points3d` 446, direct `state->` fields at all 3 sites 572, and `const &` reference helpers at all 3
// sites 437. On the held 23 lead: bitmask flags (3 or all 4), typed output struct, and unary `-dot3f` tie 23 (same
// code); `damping, gravity, flying, direct` 42 (`+0x5`); 2-site 2-D rotation helper 315; dropping high-normal `facing`
// + typed output / bitmask flags / `const &` reference helpers 55 (`3048 B`, clearing high-normal, Arm 1
// `facing.i * up.j`, and low-normal `normal.i * d1` to 0 diffs), + 2-site plane-projection helper 202, all 3 sites
// direct 318 (306 with `(k+j)+i` dots). Replacing high-normal `facing` with a multi-use local elsewhere: Arm 2 `facing`
// pointer 25 (`3047 B, +0x65`, keeping flying, low-normal cross and speed bands at 0 diffs while moving the `facing->i`
// flip from high-normal into Arm 2); Arm 2 velocity / push normal / history velocity / history carrier / history
// previous-tick locals 43 each (`3047 B`); speed-bands settings 95; Arm 2 input 184; low-normal normal 248; Arm 1
// facing/up/velocity 420/440/526. Body unchanged at 110.
// M3 lane GD r75 (41 untried compiled fast trials + 1 repro across 2 batches with 0x1f0450, 0x24590, 0x1f03e0,
// 0x30bf0, 0xa75d0, 0x2b400, 0x1f1460, 0x1f2a80, 0x1f19c0 and 0x146650 all MATCH except the two Arm 3 `normal`
// pointer trials breaking 0x1f0450, 0 caveats; control 110 at 3047/3047 B, +0xd; body unchanged). On HEAD (110):
// `forward` before `left`, `dot3f` argument swaps (d2 or both), symmetric speed-band lerps, nested
// `s_shape_carrier_contact` sub-struct, Arm 1 `scaled` before `left`, forward-first `desired` (flying, low-normal,
// or both), `fraction * limited`, `component_time_step()`-first products, `magnitude *= state->speed`, and
// `0.234f * state->normal` all tie 110 (same code); swapped history `==` 111; Arm 3 inner-else `gravity` 362;
// removing `limited_step` 430; entry `input` pointer 473; entry `flags` local 635; Arm 3 `normal` pointer 757. On
// the held 23 lead (re-measured 23 at 3047 B, +0x65): `forward` before `left` (low-normal or both), `dot3f` swaps,
// nested `s_shape_carrier_contact`, Arm 1 `scaled` before `left`, forward-first `desired`, `fraction * limited`,
// `component_time_step()`-first, `magnitude *= state->speed`, and Arm 1 `cross3f` alone all tie 23 (same code);
// dropping high-normal `facing` + replacing with `desired.k`, Arm 3 `speed`, or Arm 2 output-velocity pointer all
// give 43 (`3047 B`, high-normal 0 diffs); entry `flags` 626 (without `facing` 628), `input` 472, `settings` 304,
// Arm 3 `normal` 756; Arm 1 written-out cross 567; Arm 3 inner-else `gravity` 316. Body unchanged at 110.
// M3 lane GA r137 (22 untried compiled fast trials + 1 repro + 7 phase diagnostics across 2 batches with 0x1f0450,
// 0x24590, 0x1f03e0, 0x30bf0, 0xa75d0, 0x2b400, 0x1f1460, 0x1f2a80, 0x1f19c0 and 0x146650 all MATCH, 0 caveats on
// free-function trials; control 110 at 3047/3047 B, +0xd, aligned 63, masked 40; body unchanged): on HEAD (110, 18
// trials): member function on `s_shape_state` (`(current, state, out)` or `(out, state, current)`), swapping both
// speed-band products, direct bit-3 `flying` (no `function_1f1462`), `function_1f1462` for `gravity`, Arm 3 push via
// `function_146650()`, swapped `vector3f_add` arguments in Arm 3 and history, typed `s_shape_state *history`, and
// input-first Arm 2 rotation all tie 110 (same code); `direct` before `damping` 106 (`3047/3047 B, +0x16d`, aligned 59,
// match-only declaration order, -4 under bar); `flying, damping, gravity, direct` 120; `damping, direct, gravity,
// flying` 123; Arm 2 `real_point3d_set` 283 (`3047 B`); inline history all / difference / offset+relative 340/418/434;
// Arm 3 push via `vector3f_add_scaled` 350 (`3039 B`); low-normal `vector3f_scale` + `vector3f_add` 383. On held 23
// lead (repro 23, `3047 B, +0x65`, aligned 22, masked 11) and its no-`facing` form (55, `3048 B`): member function in
// both orders ties 23 and 55 respectively; diagnostic tail-phase shifts on no-`facing` cycle period-4 (`55, 254, 135,
// 78`, with `135` matching through `+0x2c0` while low-normal still hoists `normal.i` into `xmm6`). Body unchanged at 110.
// M3 lane GC r77 (40 untried compiled fast trials + 2 repros + 2 tail diagnostics across 3 batches with 0x1f0450,
// 0x24590, 0x1f03e0, 0x30bf0, 0xa75d0, 0x2b400, 0x1f1460, 0x1f2a80, 0x1f19c0 and 0x146650 all MATCH, 0 caveats;
// control 110 at 3047/3047 B, +0xd; body unchanged). On HEAD (110): existing `shape_dot` in low-normal (either
// argument order, or with `point_offset_along_vector`) 97 (`3048/3047 B`, `d1` or `d2` alone 91 at `3048 B`; NOT
// kept: length 3048 B moves away from retail 3047 B and regresses held 23 to 60); settings 1-bit bitfields via
// `TEST_FIELD_BIT` and `+ 1.0f` on RHS in speed bands tie 110 (same code); `dot_product2d_stepwise` 124; `function_1f087b`
// on flying #4 / all 6 287/434; `cross3f_staged` all 6 431; flying / low-normal `vector3f_scale` + `vector3f_add_scaled`
// 429/437; `shape_dot` without high-normal `facing` 425 / without `d1`/`d2` 437; Arm 3 `real_point3d_set` 568. On held
// 23 (repro 23, `3047 B`) and no-`facing` 55 (repro 55, `3048 B`): settings bitfields tie 23/55; `shape_dot` reversed on
// 23 scores 60 (`3047 B`, `d2` alone 68; `point_offset_along_vector` 60; without `d1`/`d2` 403; staged `left.i * normal.i`
// 91); `shape_dot` reversed on no-`facing` 55 scores 51 (`3048 B, mk 38`, matching `L500..L541` -- `d1`, `normal.j` `xmm6`
// hoist and `left.i * normal.i` -- verbatim for the first time; `dot3f` `d1` + `shape_dot` `d2` reaches 41 at `3048 B, mk
// 26` with speed bands also verbatim; `d1` `shape_dot` + `d2` `dot3f` 49; forward `shape_dot` 59; without `d1`/`d2` 95;
// multi-use local replacements on 51 score 43 Arm 2 output pointer, 56 Arm 3 push normal / history output / Arm 3 speed,
// 62 Arm 2 `facing`, 270 history carrier; tail diagnostics +1/+2 score 253/139); no-`facing` 91 / Arm-2-length-only /
// Arm-3-length-only score 426/403/81 (`81` + `shape_dot` 86); no-`facing` 55 + `function_1f087b` flying #4 246. Body
// unchanged at 110.
// M3 lane GA r141 (29 untried compiled fast trials across 2 batches with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0,
// 0xa75d0, 0x2b400, 0x1f1460, 0x1f2a80, 0x1f19c0 and 0x146650 all MATCH, 0 caveats; control 110 at 3047/3047 B,
// +0xd, aligned 162, masked 37; body unchanged). On HEAD (110, 19 trials): `magnitude = (...) * magnitude` or
// `magnitude = magnitude * (...)` at all four speed bands 93 (`3048/3047 B`, masked 37, same with `shape_dot` +
// `-d1`/`-d2`; NOT kept: length 3048 B moves away from retail 3047 B and regresses held 23 to 64); low-normal
// `-d1`/`-d2` or `0.0f - d1`/`0.0f - d2` passed into `vector3f_add_scaled` 97 (`3048/3047 B`, masked 37; NOT kept:
// moves length to 3048 B and regresses held 23 to 238; combined with speed-band `* magnitude` 106 at `3047 B`, -4
// under keep bar); `shape_dot` + `-d1`/`-d2` in `vector3f_add_scaled`, `5.0f * (...)`, high-normal input-first
// rotation (alone or with Arm 2), `desired.k` LHS in bands 1-2, and flag order `flying, direct, gravity, damping`
// (`+0x10`, masked 40) all tie 110 (`3047 B`); `damping, flying, direct, gravity` 114 (`+0x5`); Arm 2 `<= step`
// 125; 1-statement Arm 3 `delta` (`desired * magnitude - current` or `magnitude * desired - current`) 129 (`3048 B`);
// swapped `normal.k <= 0.001f` 194 (`3049 B`); Arm 3 `<= step` 375; Arm 3 push via `vector3f_scale` +
// `vector3d_from_points3d` 418. On held 23 lead (6 trials): high-normal input-first ties 23 (`3047 B`, masked 9);
// speed-band `magnitude = (...) * magnitude` or `magnitude * (...)` 64 (`3047 B`); 1-statement Arm 3 `delta` 96;
// `-d1`/`-d2` in `vector3f_add_scaled` 238 (`3048 B`) / with `shape_dot` 242 (`3051 B`). On GC r77's 41 lead
// (no-`facing` + `dot3f` `d1` + `shape_dot` `d2`, 4 trials): speed-band `* magnitude` 47 (`3047 B`, masked 12);
// Arm 2 output pointer 48 (`3047 B`, masked 15); `-d1`/`-d2` in `vector3f_add_scaled` 239 (`3048 B`); history
// carrier velocity pointer 265 (`3036 B`). Body unchanged at 110.
// M3 lane GD r82 (18 untried compiled fast trials + 2 repros with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0, 0xa75d0,
// 0x2b400, 0x1f1460, 0x1f2a80, 0x1f19c0 and 0x146650 all MATCH, 0 caveats; control 110 at 3047/3047 B, +0xd; body
// unchanged). On HEAD (110, 11 trials): `dword` 1-bit flag bitfields directly on `s_shape_carrier_contact` tie 110
// (`3047 B`); flag orders `damping, gravity, direct, flying` and `direct, gravity, damping, flying` 124 each (`+0x5`);
// `vector3f_assign` on flying and low-normal `desired` 286; a grounded flag local 314; shared `left`+`forward` 343
// (shared `left` alone 431); Arm 3 push `vector3f_add_scaled(..., -0.234f)` 350 (`3039 B`); reversed push-timer
// subtraction (`game_time - tick >= 0`) 361; a speed-band ratio local 432; Arm 1 in-place `scaled` 625. On held
// `23` / `55` / `51` leads (7 trials + 2 repros confirming `51`'s +1 B is `movss`/`mulss` vs `movaps`/`mulss` on
// `normal.i * d2`): shared `left` 262 (`51`) / 485 (`23`); Arm 3 push `vector3f_add_scaled` 311 (`51`) / 312 (`23`);
// a grounded flag local 603 (`23`) / 586 (`55`) / 599 (`51`). Body unchanged at 110.
// M3 lane GD r85 (40 untried compiled fast trials + 2 repros across 3 batches with 0x1f0450, 0x24590, 0x1f03e0,
// 0x30bf0, 0xa75d0, 0x2b400, 0x1f1460, 0x1f2a80, 0x1f19c0 and 0x146650 all MATCH except Arm 1 local velocity breaking
// 0x1f0450, 0 caveats; control 110 at 3047/3047 B, +0xd; body unchanged). On HEAD (110, 22 trials): explicit
// high-normal 2D dot (j-first or i-first, replacing `dot_product2d`) 107 (`3047 B`, -3 under bar, NOT kept); swapped
// Arm 2/high-normal `+` terms, `desired.k *= 5.0f` separate store, `left` LHS in flying/low-normal `desired`, nested
// `else` speed bands, brace-initialized Arm 2 `delta`, swapped `dot_product2d` args, and swapped Arm 2 output `+` all
// tie 110 (`3047 B`); `input.k` first in flying/low-normal `desired.k` 112; both low-normal dots before projections
// 194; inline `(k+j)+i` low-normal dots 282 (`3049 B`); explicit `d * normal` low-normal projection 296 (`3053 B`);
// `((settings >> 2) & 1) == 0` 328 (`3040 B`); two separate `gravity` `if`s 374; pre-initialized `limited = delta` in
// Arm 3 / Arm 2 383/545; in-place Arm 3 `vector3d_from_points3d` 434 (`3055 B`); combined no-`facing`/inner-gravity/
// Arm-2-`direction`-first forms 451/433 (`3060 B`); explicit Arm 1 `scaled` 473 (`3058 B`); Arm 1 local `velocity` 641
// (breaks `0x1f0450`). On held `23`/`55`/`41` leads (repros 23 / 41; 18 untried trials): explicit high-normal 2D dot
// (j-first or i-first) reaches 31 on `41` (`3047/3047 B, +0x65`, same with forward `shape_dot` on `d2` or swapped
// `dot3f` on `d1`; 53 with Arm 2 `facing` ptr; 54 with `shape_dot` on `d1`; 58 on `55`; 63 on `23`); on `41`, swapped
// high-normal `+`, separate `*= 5.0f`, and `point_offset_along_vector` (left or both) tie 41 (`3048 B`); reversed
// `shape_dot` on `d1` 51; explicit `d2 * normal` on `left` 51 (`3047 B`); Arm 2 `facing` ptr 70 (`3047 B`); both dots
// before projections 139 (`3047 B`); in-place Arm 3 `vector3d_from_points3d` on `23` 117 (`+0x2c0`); inner-gravity on
// `41` 400 (`3047 B`). Body unchanged at 110.
// M3 lane GC r84 (36 untried compiled fast trials + 1 repro across 2 batches with 0x1f0450, 0x24590, 0x1f03e0,
// 0x30bf0, 0xa75d0, 0x2b400, 0x1f1460, 0x1f2a80, 0x1f19c0 and 0x146650 all MATCH every run, 0 caveats; control 110
// at 3047/3047 B, +0xd; body unchanged). On HEAD (110, 25 untried): explicit high-normal 2D dot (j-first or i-first)
// combined with `-d1`/`-d2` in `vector3f_add_scaled` reaches 83 (`3048/3047 B, +0xd`, clearing low-normal cross #1 and
// both speed bands to 0 diffs; NOT kept: length 3048 B moves away from retail 3047 B and regresses held `23`/`31` to
// 242/54; adding `shape_dot` on both gives 106 at `3047 B`, -4 under bar; `shape_dot` on `d1` or `d2` alone 112;
// speed-band `* magnitude` or `magnitude *` 110; `-d1` or `-d2` alone 114/115); explicit high-normal 2D dot +
// `shape_dot` on both 95 (`3049 B`), + speed-band `* magnitude` 99 (`3049 B`), + `shape_dot` on `d2` + `* magnitude`
// 109 (`3047 B`), + `shape_dot` on `d2` (either arg order) 115 (`3047 B`); existing `bit_vector_test` on `state->flags`
// and Arm 3 `function_146650()` tie 110 (`3047 B`); flag order `direct, flying, damping, gravity` 114 (`+0x5`); low-
// normal `forward = state->basis` after `contact_cross` 270 (`3068 B`); Arm 2 `input` ptr 426; history `carrier`+`vel`
// ptrs 432; flying+low-normal left-first `vector3f_scale`+`vector3f_add_scaled` `desired` 516; Arm 1+2 `out_vel` ptrs
// 531 (Arm 1 alone 593); flipped top-level `if (state->flags & 1)` 622. On held `31`/`23` leads (repro `31` at
// `3047/3047 B, +0x65`; 11 untried): flag order `flying, direct, gravity, damping` scores 27 on `23` and 35 on `31`
// (`+0x10`); `damping, flying, direct, gravity` 39 on `31` (`+0x5`); `-d1`/`-d2` scores 54 (`dot3f`) / 64 (`shape_dot`
// `d2`) on `31` and 242 on `23` (`3051 B`); Arm 2 `input` ptr 201 on `31`; low-normal `forward` after cross 230 (`31`) /
// 226 (`23`); Arm 1 `out_vel` ptr 394 (`31`) / 409 (`23`). Body unchanged at 110.
// M3 lane GB r149 (27 compiled untried fast trials + 1 repro across 2 batches with 0x1f0450, 0x24590, 0x1f03e0,
// 0x30bf0, 0xa75d0, 0x2b400, 0x1f1460, 0x1f2a80, 0x1f19c0 and 0x146650 all MATCH every run, 0 caveats; control 110
// at 3047/3047 B, +0xd; body unchanged). On HEAD (110, 16 trials): existing `cross3f_staged` on low-normal cross
// alone 287 (`3050 B`), on flying #2-#3 / #1-#3 / #2-#4 430 / 419 / 417 (`3051-3055 B`, with #2-#4 reaching `mk=29`);
// `function_1f087b` on flying #1-#3 + low-normal 433; low-normal `normal` ptr 387 (`3048 B`); speed-band `settings`
// ptr 415 (`3048 B`); inline Arm 2 / Arm 3 `limited` scale 416 / 413 (`3050/3047 B`, Arm 2 `mk=29`); history
// `out_vel` ptr, speed-band `slope`, and history `prev_tick` locals 435 each (`3054 B, mk=33`); Arm 1 `facing` / `up`
// ptrs 438 / 452; Arm 2 `facing` ptr 439; flying `normal` ptr 445. On held `23` lead (repro 23 at `3047 B, +0x65,
// al=18, mk=10`, 11 trials): flag orders `direct, flying, damping, gravity` / `direct, damping, flying, gravity` /
// `direct, damping, gravity, flying` 31 / 35 / 41 (`3047 B, +0x5`); `cross3f_staged` on low-normal cross 243 (`23`),
// 246 (no-`facing`), 249 (`31` lead); inline Arm 3 `limited` scale 266; Arm 1 `facing` / `up` ptrs without high-normal
// `facing` 420 / 440 (`3047 B, +0x3d`); inline Arm 2 `limited` / `rotated` scale 468 (`3047 B, +0x16d`, clearing Arm
// 1 to 0 diffs) / 561 (`3061 B`). Body unchanged at 110.
// M3 lane GA r149 (26 compiled untried fast trials + 1 repro across 2 batches with 0x1f0450, 0x24590, 0x1f03e0,
// 0x30bf0, 0xa75d0, 0x2b400, 0x1f1460, 0x1f2a80, 0x1f19c0 and 0x146650 all MATCH unless noted, 0 caveats; control
// 110 at 3047/3047 B, +0xd; body unchanged). On HEAD (110, 12 trials): Arm 3 explicit `delta = delta - *current`
// ties 110 (`3047 B`, same code); Arm 2 `delta.y` before `delta.x` 112 (`3047 B`); high-normal `desired.j` before
// `desired.i` 123 (`3047 B`); Arm 2 `speed` + explicit 2D dot + `shape_dot` `d2` 123 (`3047 B`); history `settings &
// 4` 325 (`3047 B`); single reused low-normal `d` local 422 (`3050 B`); Arm 3 push `vector3f_scale` 423 (`3049 B`);
// `dword *out_flags` local 435 (`3054 B`); flying `0.0f == function_30bf0(&left)` 467 (`3047 B`); speed-band `scale`
// local 469 (`3006 B`); Arm 2 `rotated.y` before `rotated.x` 555 (`3038 B`); Arm 1 local `result` 641 (`3059 B`,
// breaking `0x1f0450` to 41). On held `23` lead (repro 23 at `3047 B, +0x65`, 14 trials): Arm 2 `delta.y` before
// `delta.x` and high-normal `vector3f const &facing` tie 23 (`3047 B`); dropping high-normal `facing` + Arm 2 `speed`
// + explicit 2D dot + `shape_dot` `d2` reaches 29 (`3047 B`, without explicit 2D/`shape_dot` 53 at `3048 B`); Arm 2
// `facing` ptr + no high-normal `facing` + `shape_dot` `d1` & `d2` + explicit 2D dot 45 (`3048 B`), `d2` only 61
// (`3047 B`, + Arm 2 `speed` 59, with `dot_product2d` 70); `23` + explicit 2D dot + `shape_dot` `d2` 59 (`3047 B`);
// explicit `(k+j)+i` low-normal dots 79 (`3047 B`); history `settings & 4` 286 (`3039 B`); Arm 3 push `vector3f_scale`
// 414 (`3047 B`); flying `0.0f == norm` 455 (`3047 B`); Arm 1 local `result` 648 (`3064 B`, breaking `0x1f0450` to
// 41). Body unchanged at 110.
// M3 lane GB r153 (21 compiled untried fast trials + 1 repro across 2 batches with 0x1f0450, 0x24590, 0x1f03e0,
// 0x30bf0, 0xa75d0, 0x2b400, 0x1f1460, 0x1f2a80, 0x1f19c0 and 0x146650 all MATCH unless noted, 0 caveats; control
// 110 at 3047/3047 B, +0xd; body unchanged): on HEAD (110, 11 trials): `__stdcall`, `bool`-returning `function_1f1462`,
// reversed `step < normalize2d/function_30bf0`, and `bool flag_a8` in `s_shape_carrier_contact` all tie 110 (`3047 B`,
// same code); parameter orders `(current, history, state, out)` and `(state, current, history, out)` score 115 each
// (`3047 B`, breaking caller `0x1f0450`); Arm 2 `bool limited_step = normalize2d(&direction) > step;` drops 110 -> 75
// (`3047/3047 B, +0xd`, clearing flying cross #4, low-normal `basis` copy+cross, and both speed bands via a +1 symbol
// shift; NOT kept: one-use local is match-only; + dropping high-normal `facing` ptr 422); removing history `(bool)`
// cast 328 (`3040 B`), history `bit_vector_test` 327 (`3052 B`), and direct `g_510c54->rate` in place of
// `component_time_step()` 565 (`3056 B`). On the held `23` lead (repro 23 at `3047 B, +0x65`; 10 trials): `__stdcall`,
// `step < length`, and `vector2f const *facing` in high-normal all tie 23 (`3047 B, +0x65`); adding Arm 2
// `limited_step` on `23` scores 338 (`3052 B`); `direct` before `damping` + Arm 2 `direction` before `step` + Arm 2
// `limited_step` (no `length` locals) scores 41 (`3048 B, +0x65`; + Arm 3 `length` 60 at `3047 B`; + `31` ground
// branch 394 at `+0x16d` / 64 with Arm 3 `length`); `23` + Arm 3 `vector3d_from_points3d` + inlined history
// `difference` scores 53 (`3053 B, +0x65`; + `31` ground branch 256 at `3057 B`). Body unchanged at 110.
// M3 lane GA r155 (15 untried compiled fast trials + 1 repro with all 10 matched peers 0x1f0450, 0x24590, 0x1f03e0,
// 0x30bf0, 0xa75d0, 0x2b400, 0x1f1460, 0x1f2a80, 0x1f19c0 and 0x146650 MATCH and 0x1f2250 410 unchanged every run, 0
// caveats; control 110 at 3047/3047 B, +0xd; body unchanged): on HEAD (110, 12 trials): existing `cross3f` on flying
// #4 or flying #1-#4, reversed `0 >= push_tick - game_time`, and explicit `limited.i = limited.i * fraction` all tie
// 110 (`3047 B`, same code); manual Arm 3 output `i/j/k` and ternary gravity bit store `*(dword *)out = gravity ? ...`
// give 99 each (`3048/3047 B`, NOT kept: moves length away from retail `3047 B`, regresses held `23` to `60`, and
// Arm 3 manual output writes out `vector3f_add` by hand); Arm 2 output `vector3f_assign` 283 (`3047 B`); existing
// `copy_vector` on flying and low-normal `basis` 407 (`3078 B`); manual history `final add`, `relative`, and `change`
// 434 / 434 / 438 (`3053-3057 B`); Arm 1 `up` row via `vector3f_scale` + `vector3f_add` 592 (`3061 B`). On the held
// `23` lead (repro 23 at `3047 B, +0x65`; 3 trials): `cross3f` on flying #4 ties 23 (`3047 B`); ternary gravity bit
// store scores 60 (`3047 B`); `copy_vector` on `basis` scores 493 (`3065 B`). Body unchanged at 110.
// M3 lane GC r95 (30 untried compiled fast trials + 1 repro across 2 batches with all 10 matched peers 0x1f0450,
// 0x24590, 0x1f03e0, 0x30bf0, 0xa75d0, 0x2b400, 0x1f1460, 0x1f2a80, 0x1f19c0 and 0x146650 MATCH and 0x1f2250 410
// unchanged every run, 0 caveats; control 110 at 3047/3047 B, +0xd; body unchanged): on HEAD (110, 14 trials): entry
// flag tests without `!= 0` score 97 (`3048/3047 B`, NOT kept: length 3048 B moves away from retail `3047 B` and
// regresses held `23` to `60`); high-normal `vector2f const *facing`, Arm-3 push nested `if`, and outer/inner history
// nested `if`s all tie 110 (`3047 B`, same code); inverted `if (!gravity)` bit store 112 (`3047 B`); damping
// `limited -= limited * state->damping` 200 (`3049 B`); high-normal `point2f rotated` keeping `facing` 330 (`3048 B`)
// or replacing `facing` 438 (`3055 B`); Arm-3 separate `scaled` + componentwise subtract 436 (`3053 B`); damping
// without `fraction` 440 (`3053 B`); flying `<= 0.0f` fallback tests 473 (`3035 B`); flying cross #1 directly on
// `&state->basis` 510 (`3028 B`); low-normal `d1` on `&state->basis` 599 (`3047 B`). On held `23` lead (repro 23 at
// `3047 B, +0x65`, 8 trials): nested history `if`s tie 23 (`3047 B`); inverted `if (!gravity)` 26 (`3047 B`); entry
// flags without `!= 0` 60 (`3047 B`); high-normal `point2f rotated` replacing `facing` 139 (`3047 B, +0x2c0`, clearing
// entry, Arm 1, Arm 2 and input magnitude to 0 diffs); damping `limited -= limited * state->damping` 299 (`3047 B`);
// Arm-3 separate `scaled` + subtract 414 (`3047 B, +0x3d`); flying cross #1 on `&state->basis` 489 (`3036 B`); low-
// normal `d1` on `&state->basis` 544 (`3047 B, +0x26`). Follow-up batch (8 trials on `direct`-before-`damping` +
// Arm-2 `direction`-before-`step` with high-normal `point2f rotated` replacing `facing`): both `length` locals +
// explicit 2D dot + `shape_dot` `d2` 236 (`3048 B, +0x2c0`), Arm-3 `length` only 322 (`3052 B`) / 305 (explicit 2D dot
// or + `shape_dot` `d2`), no `length` 417 / 413, Arm-2 `length` only 478 / 477. Body unchanged at 110.
// M3 lane GC r97 (24 untried compiled fast trials + 1 repro across 2 batches with all 10 matched peers 0x1f0450,
// 0x24590, 0x1f03e0, 0x30bf0, 0xa75d0, 0x2b400, 0x1f1460, 0x1f2a80, 0x1f19c0 and 0x146650 MATCH and 0x1f2250 410
// unchanged every run, 0 caveats; control 110 at 3047/3047 B, +0xd; body unchanged): on HEAD (110, 15 trials):
// dropping high-normal `facing` with a one-use `dot` or `projected` local 95 each (`3048/3047 B`, NOT kept: +1 B
// longer and one-use local is match-only); existing `dot3f_kij` on `d2` alone 102 (`3049/3047 B`, NOT kept: +2 B
// longer and regresses held `23` to `50`) and on both `d1`/`d2` 116 (`3049 B`); branch-assigned `limited_step` ties
// 110 (`3047 B`); `j`-before-`i` damping 122 (`3047 B`); existing `basis_dot_xzy` on `d2` alone 126 (`3049 B`); 2-use
// history previous-input pointer 296 (`3051 B`); a file-local bit-test helper at all 5 flag sites 338 (`3047 B`);
// Arm-3 push via `vector3f_scale` + `vector3d_from_points3d` 418 (`3047 B`); in-place `vector3f_scale` +
// `vector3f_add` `desired` in flying / low-normal / both 432 / 434 / 516 (`3033-3047 B`); Arm-3 `delta` via
// `vector3f_negate_ab` + `vector3f_add_scaled` 463 (`3077 B`); Arm-1 `scaled` via `scale_particle_vector_2b` 625
// (`3074 B`). On held `23` lead (repro 23 at `3047 B, +0x65`, 9 trials): `j`-before-`i` damping 35 (`3047 B`);
// dropping `facing` with `dot3f_kij` on `d2` 50 (`3047 B`, hoisting `normal.j` to `xmm6`), with `dot` local 58
// (`3047 B`), with explicit 2D dot + `dot3f_kij` on `d2`/`d1` 64 / 73 (`3047 B`), or with 2-use history previous-input
// pointer 209 (`3047 B`); `dot3f_kij` on both `d1`/`d2` 239 (`3049 B`); a file-local bit-test helper on entry flags 267
// (`3050 B`); low-normal in-place `vector3f_scale` + `vector3f_add` `desired` 328 (`3038 B`). Body unchanged at 110.
// M3 lane GC r99 (19 untried compiled fast trials + 1 repro with all 10 matched peers 0x1f0450, 0x24590, 0x1f03e0,
// 0x30bf0, 0xa75d0, 0x2b400, 0x1f1460, 0x1f2a80, 0x1f19c0 and 0x146650 MATCH and 0x1f2250 410 unchanged every run, 0
// caveats; control 110 at 3047/3047 B, +0xd; body unchanged): on HEAD (110, 11 trials): typed `s_biped_movement` field
// reads for `state->settings` tie 110 (`3047 B`, same code); explicit `j,i,k` low-normal `left` projection 103
// (`3049/3047 B`, -7 under keep bar and +2 B longer, NOT kept); `function_146650() - prev == 1` 113 (`3050 B`);
// explicit `k,j,i` Arm-3 push 114 (`3047 B`); swapped history guard `!(state->flags & 4) && ...` 116 (`3047 B`);
// explicit `j,k,i` low-normal `d2` 130 (`3049 B`); masked exit bit store `(*(dword *)out & ~1) | (dword)gravity` 262
// (`3029 B`); `cross3f_staged` on flying cross #4 alone 287 (`3050 B`); `gravity = gravity && limited_step && !flying`
// 397 (`3067 B`); dropping `limited` in Arm 3 / Arm 2 465 / 500 (`3081 / 3035 B`). On held `23` lead (repro 23 at
// `3047 B, +0x65`, 8 trials): typed `s_biped_movement` fields tie 23 (`3047 B`); explicit `j,k,i` `d2` + `j,i,k`
// `left` projection 59 (`3047 B`; `j,i,k` projection alone 70, `j,k,i` `d2` alone 77, without high-normal `facing` 81);
// `function_146650() - prev == 1` 68 (`3047 B`); `cross3f_staged` on flying #4 alone 243 (`3052 B`); dropping Arm-3
// `limited` 496 (`3063 B`). Body unchanged at 110.
// AC785: 110 at 3047 bytes with the movement fields at each read. Damping still uses
// ECX and the direct step uses EAX for time. Planar cross and dot with exchanged
// input components in direct, high-normal or both 513/445/563, exchanged facing
// 578/436/582. Ground record pointer 410, falloff limits 404, speed factors 429.
// Distinct planar target 336, through vector2d_from_points2d 118 (chained 118),
// subtracting in place 110. Both ground projections with a horizontal dot 128,
// stepwise 135. Last two components 102 (held as a patch, changes float grouping
// and fixes only the speed bands), stepwise 133. Accumulating the interpolation
// adjustment from the numerator or first factor 432/418.
// M3 lane 5 r329 (about 60 fast trials with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0, 0xa75d0, 0x2b400, 0x1f1460,
// 0x1f2a80, 0x1f19c0 and 0x146650 MATCH every run; control 110 at 3047/3047 B, +0xd): the held 23 lead re-measures 23
// (+0x65). Its six product flips follow the inline pointer symbols' phase: in Arm 1's cross, `a->i * b->k` and
// `a->j * b->i` sort by symbol phase (a.i 1 below b.k 2; a.j and b.i both 0, stable). Unused padding locals on the
// lead (diagnostic only, top or bottom alike) give K=1 246, 2 478, 3 117 (+0x2c0, the same block pattern as Arm 3
// through vector3d_from_points3d), 4 267, 5 58, 6 414, 7 41; K=3 plus a five-local always-inline probe at Arm 3's head
// 17 (+0x9c1, only the low-normal block left), at the ground branch's start 19, at the tail 168. On HEAD: the contact
// flags as a bitfield record 99 (3048 B, the same code as the earlier form without `!= 0`); a two-site file-local
// planar rotation helper 441 (313 on the lead); a low-normal `normal` pointer local 387 (3048 B); a low-normal `-d`
// from a named dot 97 (3048 B, a sign flip where retail subtracts from 0.0f); swapped low-normal dot operands,
// `-dot3f(...)`, `forward` before `left`, Arm 3 `desired` before `magnitude`, Arm 1 `scaled` before `left` and the
// low-normal add through point_offset_along_vector all tie 110. Body unchanged at 110.
// M3 lane 5 r333 (fast screen with 0x1f0450, 0x24590, 0x1f03e0, 0x30bf0 and 0xa75d0, all MATCH; control 110, the held
// 23 lead re-measures 23): the 23 lead's Arm 1 and high-normal product flips come from its two `length` locals, not
// from the flag order (direct ahead of damping alone 106, entry exact; the two length locals with main's flag order
// 27). The direct arm's copy as chained stores (`direction.x = delta.x = rotated.x - current->i;`, no separate copy)
// 539 (3047 B); with direct ahead of damping 535, plus the direct arm's length local 543 (3036 B), plus both length
// locals 548 (3028 B); the chained direct arm plus Arm 3's copy as chained compound stores (`direction.i = delta.i -=
// current->i;`) 565 (3040 B). On the 23 lead, natural locals that add symbols: a two-use time-step local in the
// direct arm 550 (3060 B, +0x2), in Arm 3 356 (3051 B), in both 558 (3064 B), both plus a three-use `speed` local at
// entry 575 (3063 B), the speed local alone 628 (3040 B). Body unchanged at 110.
// @retail 0x1f0870
void function_1f0870(byte *history, vector3f const *current, s_shape_carrier_contact const *state, byte *out)
{
    bool flying = function_1f1462(((s_biped_movement const *)state->settings)->flags) != 0;
    bool damping = ((state->flags >> 4) & 1) != 0;
    bool direct = ((state->flags >> 2) & 1) != 0;
    bool gravity = ((state->flags >> 3) & 1) != 0;
    if (!(state->flags & 1))
    {
        vector3f left;
        contact_cross(&state->up, &state->facing, &left);
        vector3f scaled;
        vector3f_scale(&state->input, state->speed, &scaled);
        vector3f_scale(&state->facing, scaled.i, (vector3f *)(out + 0xc));
        vector3f_add_scaled((vector3f *)(out + 0xc), &left, scaled.j, (vector3f *)(out + 0xc));
        vector3f_add_scaled((vector3f *)(out + 0xc), &state->up, scaled.k, (vector3f *)(out + 0xc));
        gravity = false;
    }
    else if (direct)
    {
        point2f rotated;
        rotated.x = state->facing.i * state->input.i - state->facing.j * state->input.j;
        rotated.y = state->facing.j * state->input.i + state->facing.i * state->input.j;
        planar_scale(&rotated, state->speed, &rotated);
        point2f delta;
        delta.x = rotated.x - current->i;
        delta.y = rotated.y - current->j;
        real step = state->direct_acceleration * component_time_step();
        point2f direction = delta;
        point2f limited;
        if (normalize2d(&direction) > step)
            planar_scale(&direction, step, &limited);
        else
            limited = delta;
        ((vector3f *)(out + 0xc))->i = current->i + limited.x;
        ((vector3f *)(out + 0xc))->j = current->j + limited.y;
        ((vector3f *)(out + 0xc))->k = current->k - state->gravity * component_time_step();
    }
    else
    {
        real magnitude = magnitude3d(&state->input);
        vector3f desired;
        if (flying)
        {
            vector3f left;
            vector3f forward = state->basis;
            contact_cross(&state->normal, &forward, &left);
            if (function_30bf0(&left) == 0.0f)
            {
                contact_cross(&state->normal, g_4687b0, &left);
                if (function_30bf0(&left) == 0.0f)
                {
                    contact_cross(&state->normal, g_4687a8, &left);
                    function_30bf0(&left);
                }
            }
            contact_cross(&left, &state->normal, &forward);
            function_30bf0(&forward);
            desired.i = state->input.j * left.i + forward.i * state->input.i;
            desired.j = state->input.j * left.j + forward.j * state->input.i;
            desired.k = state->input.j * left.k + forward.k * state->input.i + state->input.k;
            function_30bf0(&desired);
        }
        else
        {
            if (state->normal.k > 0.001f)
            {
                vector3f const *facing = &state->facing;
                desired.i = facing->i * state->input.i - facing->j * state->input.j;
                desired.j = facing->j * state->input.i + facing->i * state->input.j;
                desired.k = state->input.k - dot_product2d((vector2f const *)&state->normal, (vector2f const *)&desired) / state->normal.k;
            }
            else
            {
                vector3f left;
                vector3f forward = state->basis;
                contact_cross(g_4687b0, &state->basis, &left);
                function_30bf0(&left);
                real d1 = 0.0f - dot3f(&state->normal, &forward);
                vector3f_add_scaled(&forward, &state->normal, d1, &forward);
                real d2 = 0.0f - dot3f(&state->normal, &left);
                vector3f_add_scaled(&left, &state->normal, d2, &left);
                desired.i = state->input.j * left.i + forward.i * state->input.i;
                desired.j = state->input.j * left.j + forward.j * state->input.i;
                desired.k = (state->input.j * left.k + forward.k * state->input.i + state->input.k) * 5.0f;
            }
            function_30bf0(&desired);
            if (((s_biped_movement const *)state->settings)->ground_physics.negative_sine_downhill_falloff_angle >= desired.k)
                magnitude *= ((s_biped_movement const *)state->settings)->ground_physics.downhill_velocity_scale;
            else if (((s_biped_movement const *)state->settings)->ground_physics.negative_sine_downhill_falloff_angle > desired.k)
                magnitude *= 1.0f +
                    (((s_biped_movement const *)state->settings)->ground_physics.downhill_velocity_scale - 1.0f) *
                    (desired.k - ((s_biped_movement const *)state->settings)->ground_physics.negative_sine_downhill_falloff_angle) /
                    (((s_biped_movement const *)state->settings)->ground_physics.negative_sine_downhill_cutoff_angle -
                     ((s_biped_movement const *)state->settings)->ground_physics.negative_sine_downhill_falloff_angle);
            else if (desired.k >= ((s_biped_movement const *)state->settings)->ground_physics.sine_uphill_cutoff_angle)
                magnitude *= ((s_biped_movement const *)state->settings)->ground_physics.uphill_velocity_scale;
            else if (desired.k > ((s_biped_movement const *)state->settings)->ground_physics.sine_uphill_falloff_angle)
                magnitude *= 1.0f +
                    (desired.k - ((s_biped_movement const *)state->settings)->ground_physics.sine_uphill_falloff_angle) *
                    (((s_biped_movement const *)state->settings)->ground_physics.uphill_velocity_scale - 1.0f) /
                    (((s_biped_movement const *)state->settings)->ground_physics.sine_uphill_cutoff_angle -
                     ((s_biped_movement const *)state->settings)->ground_physics.sine_uphill_falloff_angle);
        }
        magnitude = state->speed * magnitude;
        vector3f delta;
        vector3f_scale(&desired, magnitude, &delta);
        delta.i -= current->i;
        delta.j -= current->j;
        delta.k -= current->k;
        vector3f direction = delta;
        real step = state->acceleration * component_time_step();
        bool limited_step = function_30bf0(&direction) > step;
        vector3f limited;
        if (limited_step)
            vector3f_scale(&direction, step, &limited);
        else
            limited = delta;
        if (!limited_step || flying)
            gravity = false;
        if (!state->flag_a8 && *(long *)((byte *)g_51e9c4 + 0x18) - g_510c54->game_time <= 0)
        {
            limited.i -= state->normal.i * 0.234f;
            limited.j -= state->normal.j * 0.234f;
            limited.k -= state->normal.k * 0.234f;
        }
        if (damping)
        {
            real fraction = 1.0f - state->damping;
            limited.i *= fraction;
            limited.j *= fraction;
        }
        if (gravity)
            limited.k -= state->gravity * component_time_step();
        vector3f_add(current, &limited, (vector3f *)(out + 0xc));
    }
    if (!(bool)((((s_biped_movement const *)state->settings)->flags >> 2) & 1) && !(state->flags & 4))
    {
        if (*(long *)(history + 0xc) != NONE && function_146650() - 1 == *(long *)(history + 0xc))
        {
            vector3f difference;
            vector3d_from_points3d((point3f const *)(history + 0x10), (point3f const *)&state->input, &difference);
            vector3f change;
            vector3f_add((vector3f *)(out + 0x64), &difference, &change);
            real maximum = magnitude3d(&change) + g_47ffb0;
            vector3f offset;
            vector3d_from_points3d((point3f const *)(out + 0x64), (point3f const *)&state->velocity, &offset);
            vector3f relative;
            vector3d_from_points3d((point3f const *)&offset, (point3f const *)(out + 0xc), &relative);
            function_a75d0(&relative, maximum);
            vector3f_add(&relative, &offset, (vector3f *)(out + 0xc));
        }
        *(vector3f *)(history + 0x10) = state->input;
        *(long *)(history + 0xc) = function_146650();
    }
    if (gravity)
        *(dword *)out |= 1;
    else
        *(dword *)out &= ~1;
}


PRIVATE inline void shape_rotate_vector(matrix3x3 const *matrix, vector3f const *input, vector3f *out)
{
    vector3f copy;
    if (input == out)
    {
        copy = *input;
        input = &copy;
    }
    vector3f const *left = &matrix->left;
    out->i = (input->j * left->i + input->k * matrix->up.i) + input->i * matrix->forward.i;
    out->j = (input->j * left->j + input->k * matrix->up.j) + input->i * matrix->forward.j;
    real k = input->j * left->k;
    k += input->k * matrix->up.k;
    k += input->i * matrix->forward.k;
    out->k = k;
}

/* one step of the shape against its contact, in the frame of a moving carrier or support when it has one */
// @retail 0x1f0450
void __stdcall function_1f0450(s_shape_state *history, byte *out, s_shape_carrier_contact const *contact)
{
    byte const *data = (byte const *)contact;
    vector3f current = *(vector3f *)(data + 0x124);
    byte *component = g_51e9b8->data + (*(long *)(data + 0x18) & 0xffff) * 0xa0;
    history->unknown1c = NONE;
    history->unknown5c = NONE;
    history->unknown20 = NONE;
    matrix3x3 rotation = *(matrix3x3 *)((byte *)g_4687d0 + 4);
    vector3f velocity = *g_4687a4;
    vector3f carrier_velocity, delta_velocity;
    bool override_velocity = *(*(byte **)(component + 0x70) + 0x44) != 0;
    bool carrier = function_1f1e50((s_shape_carrier_state *)history, contact, &carrier_velocity, &delta_velocity, &rotation);
    bool support;
    if (!carrier && function_1f1ee0(contact, history, &velocity, &rotation))
        support = true;
    else
    {
        support = false;
        if (carrier)
        {
            velocity = carrier_velocity;
            *(dword *)out |= 8;
            *(matrix3x3 *)(out + 0x30) = rotation;
        }
    }
    if (override_velocity)
    {
        vector3f const *velocity_source = (vector3f const *)(*(byte **)(component + 0x70) + 0x30);
        real_point3d_set((point3f *)(out + 0x64), velocity_source->i, velocity_source->j, velocity_source->k);
        current.i -= *(real *)(out + 0x64);
        current.j -= *(real *)(out + 0x68);
        current.k -= *(real *)(out + 0x6c);
    }
    else if (support || carrier)
    {
        current.i -= velocity.i;
        current.j -= velocity.j;
        current.k -= velocity.k;
        *(vector3f *)(out + 0x64) = velocity;
        *(matrix3x3 *)(out + 0x30) = rotation;
        if (carrier && *(byte *)((byte *)history + 0x62) > 1)
        {
            current.i += delta_velocity.i;
            current.j += delta_velocity.j;
            current.k += delta_velocity.k;
        }
    }
    function_1f0870((byte *)history, &current, contact, out);
    if (override_velocity)
    {
        vector3f_add((vector3f *)(out + 0xc), (vector3f *)(out + 0x64), (vector3f *)(out + 0xc));
    }
    else if (support || carrier)
    {
        vector3f_add(&velocity, (vector3f *)(out + 0xc), (vector3f *)(out + 0xc));
        vector3f_rotate_into_axes(&rotation, (vector3f *)(out + 0x18), (vector3f *)(out + 0x18));
        shape_rotate_vector(&rotation, (vector3f *)(out + 0x24), (vector3f *)(out + 0x24));
    }
    long count = *(byte *)((byte *)history + 0x62) + 1;
    *(byte *)((byte *)history + 0x62) = (byte)(count > 0xfe ? 0xfe : count);
}


extern vector3f *g_4687bc;
bool function_109fd0(long object_index, vector3f *velocity);

PRIVATE inline real contact_normalize(vector3f *vector)
{
    /* grouped (j + i) + k as retail's 0x1f2250 sum at 0x1f251b-0x1f2535 (the unparenthesized chain compiles (k + j) + i) */
    real length = (real)sqrt((vector->j * vector->j + vector->i * vector->i) + vector->k * vector->k);
    if (fabs(length) < 0.0001f)
        return 0.0f;
    real inverse = 1.0f / length;
    vector->i *= inverse;
    vector->j *= inverse;
    vector->k *= inverse;
    return length;
}

// MiniMax H (11-11): no new form, no lower score (413); retail keeps the entry zero in a persistent XMM6 and puts the accepted
// count in the dead incoming request slot while ours does the opposite, and the direction components stay in different homes.
// score 410 (was 413; earlier 418): Frame 0x64 and the count/component homes agree; persistent zero and direction residency remain.
// Statement walk against retail (r721, b3B): every statement, offset, condition direction, callee, argument, loop and
// switch shape agrees; the only behaviour differences were float sum groupings, which compile differently for an
// unparenthesized chain (the compiler regroups it) than for a parenthesized one. Retail's groupings and ours now:
// desired length 0x1f251b-0x1f2535 (j² + i²) + k², now explicit 418 -> 413; candidate dot 0x1f2651-0x1f2671 (j + i) + k,
// now explicit (dot3f gave (k + j) + i) 413 -> 413; tangent length 0x1f2813-0x1f2823 (k² + j²) + i², by the existing
// normalize3d (same as the file's helper) 413; final-loop dot 0x1f2981-0x1f29af (k + j) + i, shape_dot (now
// parenthesized, same bytes here). NOT fixed: the tangent dot 0x1f2859-0x1f2879 is (j + i) + k in retail, dot3f gives
// (k + j) + i; the written-out sum scores 434 (named `along`), 478 inline, k-first grouping 510. The other candidates
// for a source-order fix, six term orders of the unparenthesized sums, change nothing (the compiler regroups them).
// Round 219 (lane 3, fast, 0x1f2a80 and 0x1f19c0 listed): both negations through vector3f_scale(normal, -1.0f, &desired) 425, the first
// loop's only 425, the fallback's only 418; the fallback's minimum/selected stores before the negation 418, its direction copy after
// them 418; one inline helper for the 0x1f2e60 request call (base point, stepping bit, height) at the three calls here and 0x1f2a80's
// loop, inline or forced inline, 425/425 (0x1f2a80 43 either way).
// Retail keeps zero in XMM6 and count at the frame bottom, component in the dead request slot;
// count initialization between the NONE stores 417, unqualified count 530; homes remain swapped.
// Contact-dot order and material-call expansion still differ.
// Frame 0x64 agrees; persistent zero and count/component homes remain.
// Frame 0x64 agrees; persistent zero and count/component homes remain.
// Frame 0x64 agrees; persistent zero, count/component homes and direction residency remain.
// Earlier 428 from 489: frame now 0x64; count/component and vector homes still differ.
// Frame 0x64 agrees; persistent zero, count/component homes and direction retention differ.
// Earlier: frame now 0x64; count/component and vector homes still differ.
// Three-pass countdown 490; preferred-contact cursor 527; search cursor 428;
// inline depth one 489; existing snapshot cross helper 488.
// Byte flag helper 471; shared adjustment join 437; final contact cursor 595;
// accepted-count pass bound 492; result publication 431.
// Ordinary count with search cursor 525; candidate countdown 474; fixed-pass do loop 427;
// snapshot projection helper 428; native relative-velocity subtraction 642.
// Frame pointer 692; depth zero 967; size preference 1011; moving arm first 449; native component subtraction loops 427 (one-point gain rejected).
// Earlier 428 from 428: Frame 0x64 agrees; persistent zero and count/component homes remain. Cursor-context entry count 427; entry result 425; entry desired/direction 428; short pass counter 428; final speed eligibility 430 (fast).
// Earlier 428 from 428: persistent zero and accepted-count/component homes still differ.
// Entry count/result interaction 528; contact-base field reference 428; count-field references 428;
// entry count/result plus base reference 528; entry count/result plus count references 528.
// Earlier 428 from 428: Frame 0x64 agrees; zero/count/component homes remain. Native component 428; stepping
// value subtraction 445; dual preferred/search cursors 434; response-scoped indices 428; native
// component/scoped indices 428; dual cursors with projection helper 454; dual cursors with entry count 433
// (fast).
// Earlier 421 from 428: frame 0x64 agrees; persistent zero and count/component homes remain.
// Two-contact response first 421 kept; entry index array 428; dynamic preferred bound 428;
// fallback-only shared negative scale 428; byte pass ordinal 434 (fast).
// Request flags once 494; flight once 531; preferred surface once 467; complete contact-base snapshot
// 587; signed contact-bound snapshot 496; flags/flight 596; base/bound 651; flags/flight/preferred 659
// (fast). All restored.
// Round 361: native contact records in preferred/candidate/response/final scans 421/421/421/421;
// preferred plus candidate, response plus final, all scans and all read-only records 421/421/421/421
// (fast). Existing record layout and complete body restored.
// Earlier: Frame 0x64 agrees; persistent zero and count/component homes remain. Cursor-context entry count 427; entry result 425; entry desired/direction 428; short pass counter 428; final speed eligibility 430 (fast).
// Earlier: persistent zero and accepted-count/component homes still differ.
// Earlier: Frame 0x64 agrees; zero/count/component homes remain. Native component 428; stepping
// Earlier: frame 0x64 agrees; persistent zero and count/component homes remain.
// Byte/unsigned-word accepted count 462/426; unsigned fixed pass 421; separate entry
// desired/direction storage 421/421.
// Round 163: Local speed/object/both/surface/speed+surface/object+surface/all
// scalar outputs and complete output/Boolean join 554/499/554/570/621/622/613/547.
// All regress; original direct publications, qualified count and cursor restored.
// Round 166: Whole squared/absolute/both magnitude names in both normalizations
// 421/422/422; desired-length result alone/with square/with absolute/with both
// 421/421/422/422 (one-use return forms match-only); existing squared-length helper 421;
// Boolean flight expressions at both tests 466. Original helper, expressions and body restored.
// Existing selection/tangent/speed dot inputs reversed independently, in all seven combinations,
// and together with the accepted-count lexical home: 421 each. Helpers and body restored.
// Round 152: Eight relative/desired/direction library-copy forms 421 each; complete accepted-count producer shared by insertion, increment, store and both tests 419, with one-contact-first 419 (2089 bytes). Two-point forms rejected; original copies, qualified count, cursor and response order restored.
// Round 225: actual accepted-index array traversal 423; response-scoped minimum/selected
// 421; both 423; index-first selection publication 421, with array/scope/both 423/421/423;
// all plus a final Boolean-result join 422 at retail length. Original body, qualified count,
// candidate cursor and response order restored; zero and count/component homes remain.
// Round 28: Existing query/support-output ordinary/inline/noinline declaration pairs:
// inline query with each support contract 434; the other five pairs 421.
// Original declarations, qualified count, candidate cursor and response order restored.
// Round 179: retained selected record 433; initial speed zero after other outputs 453; both 458;
// minimum-first acceptance 506; selected record/minimum 505; zero/minimum 490; all 498; all with
// explicit final result 499. Original selected ordinal, publications, count and body restored.
// Round 170: count initialized between surface/object publications 420; separate array store
// and increment 421; both 420; one-based pass alone/with initialization/with split producer/all
// 421/420/421/420; count initialized at the relative/desired boundary 520. One-point gains
// rejected; original full body restored, with persistent zero and count/component homes unresolved.
// Round 235: Existing vector setters for default/negated desired/projected direction/
// default+negation/default+projection/negation+projection/all/all with test-produced result
// 482/421/421/482/482/421/482/479; all restored; persistent zero and scalar homes remain.
// Round 411: existing setters at input/relative, relative/desired, both and
// desired/direction clones 584/511/615/428; input+direction/desired+direction/
// all/all plus fallback direction clone 585/509/616/615. All restored; original
// copies, qualified count, candidate cursor, outputs and arithmetic retained.
// Round 188: Single-exit desired/tangent normalization and existing in-place difference producers in subsets 1-7 score 422/421/422/421/422/421/422; all with test-produced success 523. Original helpers, count qualification, cursor and full body restored.
// N226: Complete preferred/fallback/one-contact normal snapshots, seven
// subsets 465/533/571/483/571/533/621; all with native-size default output copy 621.
// All regress; original complete body, qualified count and candidate cursor restored.
// Round 174 (on 418): the file's bit helper 0x1f1462 for the shape's bit-3 test (retail's
// `shr eax, 3; test al, 1`) at the first test 440, at both tests 464, also for 0x1f19c0's flying
// flag 464; one inline helper for 0x1f2e60's request argument pack at all three calls and
// 0x1f2a80's loop 425 (0x1f2a80 124); `count` without volatile 531; the stepping flag named before
// the final loop and tested there (retail keeps `(flags >> 1) & 1` in a stack byte for that test)
// 426, declared before the height 426 (the loop then lines up; retail hoists the zero for
// `0.0f - dot` into XMM6 where ours hoists 0.001).
// Round 48 (lane 9): ours already returns `ret 0x18` with velocity in EAX and input in ECX, as retail; input
// declared last 418 (same code). Final loop: height summed settings-first 418 (same code); the projection as unary
// minus 418 (same code: `xorps`/`subss` either way); the flag test as `((flags >> 1) & 1) != 0` 418; a named
// `height - 0.001f` 419; the flag named before the loop in shift form 426; contact_cross as a macro 508; shape_dot
// as a macro 418.
// Round 248: coherent complete-state first parameter with initial-point helper views, repeated
// normal observation and native request/tuning fields 418/418/460/460/418/418/460/460.
// Caller stays 230; all seven matched file controls survive. Original contract and body restored.
// Round 289: Response-only selected contact address, with preferred cursor/count-store phase/entry success
// result interactions masks 0..7, 430/456/429/455/524/521/525/522. All restored; original
// receiver, qualified count, copies, response order and arithmetic retained.
// Round 481: Independent preferred/candidate/final scan-ordinal identities, all seven subsets
// 418 each; all three with response-pass identity 418. Original full body and qualified count restored.
// Round 235: existing normalizer complete native/scalar/native-scale/scalar-setter
// input captures, original exits 555/425/555/419; single-result joins 555/567/555/567.
// Candidate-dot admission bool/byte/short/long 419 each; rejection 420 each.
// Original normalizer, comparisons and full body restored; zero/count homes remain.
// Round 481: Independent preferred/candidate/final scan-ordinal identities, all seven subsets
// 418 each; all three with response-pass identity 418. Original full body and qualified count restored.
// Lane 9 r89 (fast; register-masked in brackets, base 163): count without volatile, a switch on it (retail's `dec eax; je; dec eax; jne`) and the bit helper at both flying tests give retail's homes,
// count in the bottom slot and the component in the dead request slot, 433 [157]; each alone 531 [203] no volatile, 445 [173] switch, 464 [155] helper; switch and helper 425; switch without volatile 436 [160].
// On that form: negation through vector3f_scale 423, count store between the NONE stores 421 [159], list and count read in the loop heads 421 [156], stepping flag named before the final loop 424-426 (2096 bytes, [132]).
// What is left starts at one cause: the -1 constant is shared by both negation arms and held in XMM5 from the first loop, which recolours desired and pushes zero out of XMM6; distinct constants (diagnostic) 411 at
// 2080 bytes [113], with direction copied by fields 392, written-out scale 399. Natural spellings keep it: fallback through minimum set first 423, written out 423, a negate local 424, negation after the first loop with a
// found flag or match pointer 424-428; zero through a local 426; candidate from the list each iteration 519 (frame 0x60); shared velocity subtraction arm 455. None under 418, so the volatile stays.
// Input parameter at all 7 positions 418, on the rewrite 421; 0x1f2e60's register parameters in 24 orders 421 and 0x1f2a80 144 (base before stepping decides). Identity locals 1-7 418-419.
// Round 226 (lane 3, fast, base 413; aligned exact/stack/regs base 214/182/119): plain count, the bit helper at both flying tests and a
// switch on count (retail's dec/je/dec/jne) re-measured on today's body 423 (retail's count/component homes); with count declared
// between the surface and object NONE stores 421 (entry block exact but for the XMM6 zero); that with the flying test's arms swapped
// 427 (the velocity subtraction still merges into the flying copy, retail merges into the non-flying one); with the fallback
// negation through vector3f_scale 421 (aligned 203/176/110, -1 still in XMM5). Diagnostic: direction by fields with a named dot
// in the count-2 arm 435 (direction stays memory-only, so its address is not why retail's XMM6/7 hold it).
// On the 421 form: case 1 written before case 2 421 (same code), with the fallback helper 421; `selected` declared before `minimum` 421.
// Lane 10 r91 (fast; masked = aligned lines with registers and stack offsets masked, base 413 [118]): retail forms the selected contact
// from the list loaded before the `*surface` store (`lea edi, [edi + edx*8]`, edi = the inner loop's preheader load or the fallback's
// reload) and case 2 reloads the list after the stores; ours reloads it after the stores and case 2 reuses it. Plain count + switch +
// bit helper at both flying tests re-measured 423 [124]. New: non-flying defaults first and one stepping subtraction after both arms,
// `else if (!flying && no input)` 469 (2057 B; the flying bit stays in AL and is retested); `contact` formed before the two stores
// 437 (2057 B [117]: retail's contact base and case-2 reload appear), on the switch form 421 (2073 [114]); on that, the inner loop's
// candidate as `list + i * 0x48` each iteration (listed 519, new base) 400 (2089 [99]), with count declared between the two NONE
// stores 398 [97]: a lead, but it needs the moved `contact` declaration (the same body with `contact` after the stores 507 at
// 2084 and 0x1f19c0 103). On 398: the helper only at the fallback's flying test 436 [88] (the stepping subtraction still merges
// into the flying copy; the if-chain instead of the switch gets retail's merge but scores 498 and 0x1f19c0 11, so the switch
// flips it); case 2's normals read through the list at each argument, no `contacts` local, 398 [84] (both address computations in
// retail's order, three of the six x87 products load as retail); contact_cross with every product commuted 398 (identical code in
// all callers); counts read in the loop heads (listed, new base) 397 [78]; an if-chain testing `count == 1` first 550; the
// fallback reading the list at each use 507 (convention flip). Left on 397: the -1 constant held across the iteration loop
// (retail reloads it in the fallback), zero in XMM6, direction in XMM6/7, the stepping subtraction's merge and the final loop's
// stepping byte. Then on main's body: case 2's normals read through the list at each argument 435 (2105 B [102]), the bit
// helper only at the fallback's flying test 417 [101], the tangent through cross3f 413 (same code), the inner loop's count read
// in its head 413 [108].
// Lane 4 r186 (fast, 0x1f19c0 matched in each; control 413 [185/117]; variants of the listed `candidate from the list each iteration`
// 519 with the selected contact formed from the same base): one `list` base local for the inner loop's candidates (`list + i * 0x48`, no
// cursor) and the selected contact 556 (2019 B: the base stays in a register and the frame shrinks), the fallback's first contact through
// it too (same code), case 2's normals through it as well 557; plain count + switch + the bit helper at both flying tests re-measured 423
// (case 1 or case 2 first, same code), the list base on it 551 (2035 B); the first loop's negation through a named normal pointer 413
// (six lines move; the fallback's negation the same way is identical); the selected contact as a normal pointer for the one-contact arm 419.
// m3 lane 5 r192 (fast with the file's functions and 0x1201a0/0x30bf0/0x109fd0/0x1e5af0/0x23de50; masked = aligned rows with
// registers and esp offsets masked; control 413 [118]): retail's final loop saves `(flags >> 1) & 1` as a byte before the loop
// (in the dead surface parameter slot) for the stepping test only, and recomputes the flag for 0x1f2e60's argument. A
// `stepping` bool before the final loop used for both the call and the test 413 [126] (2088 B: the byte is stored as retail,
// the call then reads it); plain count + switch + the bit helper at both flying tests re-measured 423 [124], with that bool
// 422 [118]; on 422 count declared between the surface and object NONE stores 420 [116], the selected contact formed before
// the surface/index stores 419 (2072 B) [107]; the tangent as contact_cross(second, first) (sign-free under the projection)
// 413 [118]. Lead (match-only: the contact formed before the two stores is a statement move): lane 10 r91's 397 form (plain count,
// switch, bit helper, contact before the stores, count between the NONE stores, the inner loop's candidate as
// `list + i * 0x48`, counts read in the loop heads, case 2's normals through the list) plus the bool for call and test 384
// (2088 B) [85]; with the bool for the test only (retail's call) 391 (2096 B) [71: left are the velocity subtraction merging
// into the flying copy, the persistent zero, the fallback's -1 and the final loop's zero/0.001 hoisting]. Without the contact
// move 483/481 (with the count move), without the count move 386; on 384 the height summed settings-first 384 (same code),
// the flying arm second with the test inverted 388 [113]. Body unchanged.
// Round 96 (m3 lane 2, fast with 0x1f19c0 (MATCH in each) and 0x1f2a80; control 413, register/stack/global-masked aligned
// 118): on main's body (volatile count kept), the two flying tests through TEST_FIELD_BIT (retail's `shr eax, 3; test al, 1`)
// 464 (2105 B) [108]; the first only 440 [109]; the count tests as `switch (count)` with case 2 then case 1 (retail's
// `dec eax; je; dec eax; jne`) 439 [133]; switch + both bit tests 433 (2105 B) [119]; switch + the first bit test 448 [118].
// Retail's 0x109fd0 uses no XMM register and 0x1f2e60 only XMM0-5 (neither makes calls), so retail's entry zero survives
// both in XMM6 up to the normalize test and is materialised again after the 0x1f2a80 call for the final loop.
// M3 lane 16 r144 (fast, 0x1f19c0 matched in each): unused initialised locals at the top (diagnostic only) 1-7
// 413/413/413/412/412/412/413, so the homes are not a symbol-count phase. `count` and `indices` declared ahead of
// `component` 412; the four output stores ahead of `component` and `relative` 473 (2073 B); both negations through
// vector3f_scale(normal, -1.0f, &desired) 412 (425 on the 418 body); the preferred surface index named for the guard
// and the loop compare 419; the normalize result named and tested 413 (same code).
// M3 lane 1 r140 (fast with 0x1f19c0, 0x1f2a80, 0x1f2e60, all unchanged unless noted; control 413). Reading of retail's iteration
// loop: the list load sits in the inner loop's preheader (after the zero-trip test) with EDI left at the base, the candidate cursor
// and its +0x30 twin are stack induction variables, the fallback reloads the list (it is only partly available there) and the
// selected contact is `lea edi, [edi + selected * 0x48]` on that register, so the contact's list read comes ahead of the surface and
// index stores; direction.i/j live in XMM6/XMM7 across the inner loop's calls (the count-1 and count-2 arms assign them with no
// store, k stays in its home), desired.i/j are reloaded into XMM4/XMM5 after the inner loop, the fallback's -1 is loaded there
// (XMM3, which is also `minimum`, with an XMM1 copy for the j and k rows), and the entry zero is one value kept in XMM6 up to the
// normalize test and set again after the 0x1f2a80 call for the final loop's `0 - dot`. Ours keeps the normalized desired.i/j in
// XMM6/XMM7 across the whole loop, direction in memory, -1 in XMM5 from the first loop on and re-forms the zero at each use.
// Re-measured: plain count + switch + bit helper 423; that with the inner candidate read from the list each iteration 507 (0x1f19c0
// 103); with the contact formed ahead of the two stores, count between the NONE stores and case 2's normals through the list 398,
// plus a stepping bool for call and test 388, for the test only 395 (all three match-only: the contact's move). On the 395 form:
// the fallback's minimum and selected set ahead of the negation 395, its negation through vector3f_scale(normal, -1.0f, &desired)
// 395, through vector3f_scale(normal, minimum, &desired) after `minimum = -1.0f` 395, rows times `minimum` 395 (all four the same
// code: the constant propagates), the first loop's negation through vector3f_scale 396, both 396, the fallback writing direction
// first and copying it to desired 417; the count-2 arm by fields with the dot named and grouped (j + i) + k as retail sums it 318
// (2112 B, retail's 547 instructions; direction still read from memory in the inner loop), the same with dot3f 395, through
// vector3f_scale with the grouped dot 491, with direction initialised by fields too 471. Body unchanged.
// M3 lane 3 r297 (H2M fast with 0x1f19c0, MATCH unless noted; control 413, aligned [exact, stack masked, registers masked]
// 213/181/118; body unchanged). Lane 10 r91's lead rebuilt step by step: plain count + switch + the bit helper at both
// flying tests 423 [210/183/124]; with the selected contact formed ahead of the surface/index stores 421 (2073 B)
// [196/170/114]; with the inner candidate as `list + i * 0x48` 400 [173/154/99]; count declared between the NONE stores
// 398 [171/152/97]; case 2's normals through the list and the counts read in the loop heads 397 [162/140/78]; a stepping
// bool before the final loop for call and test 384 (2088 B) [149/151/85]; the same with the contact after the stores 481
// (2085 B); with an if-chain for the switch 510 (2110 B, 0x1f19c0 11). On the 384 form everything through the first loop
// is retail's; left are who holds XMM6/XMM7 over the iteration loop (retail: direction.i/j, loaded after the aggregate
// copy and assigned in the arms with no store, desired.i/j reloaded at the join; ours: the normalized desired.i/j,
// direction in memory), the entry zero that retail keeps in XMM6 up to the normalize test, the -1 constant, the flying
// arm's subtraction merge and the final loop. On 384: `direction` declared at the top, ahead of `desired` or after it
// (assigned at the loop) 384 each (same code); direction copied by fields 444; the fallback's minimum set ahead of its
// direction copy 384 (same code); the inner dot with direction first in each product 384 (same code), without the normal
// pointer 533 (2053 B); the count-2 arm by fields with the dot named and grouped (j + i) + k 383 (2104 B) [174/168/107],
// on the 397 form 401, through vector3f_scale with the grouped dot 485 (2124 B); the count-2 arm as a one-caller inline
// helper (desired, two normals, direction) 747 (1880 B: it stays out of line and 0x1f19c0 drops to 11). Nothing kept:
// the lead needs the contact's move ahead of the stores (retail's read order, but a statement move) and the switch.
// M3 lane 4 r247 (fast; aligned = instructions left after a masked sequence alignment, base 185): retail tests bit 3 of the
// settings word as `shr 3; test al, 1` at both sites (the file's forced-inline bit-3 helper gives that) and snapshots the
// stepping bit as a byte before the final loop (`and al, 1; mov [esp+0x84], al`, tested in the loop while the call recomputes
// its own); its count test after `indices[count++]` is a dec chain (switch lowering). Bit-3 helper at both tests 464 (aligned
// 173), first only 440, second only 417; stepping bool before the final loop 421 (aligned 157); both 375 (aligned 148, a
// one-use bool: match-only, not kept); on that, both negations through vector3f_scale 377, `-shape_dot` 375, height operands
// swapped 375, direction rows written out 468, scaled in place then copied 501; `switch (count)` 439, on helper+bool 412;
// count without volatile 531, on helper+bool 541, on helper+bool+switch 428 (aligned 136: count and component then in
// retail's homes); switch+plain count 442, with the helper 423, with the bool 435; helper+switch 433. Body unchanged.
// M3 lane 11 r156 (H2M fast with 0x1f19c0/0x1f2e60 MATCH, 0x1f2a80 31; control 413, aligned 213, masked 161): the count-2
// arm by fields (`along = dot3f(&tangent, &desired)`, three products into direction) 435 (2105 B); scaled into a temporary
// then copied to direction 481 (2112 B); scaled in place (`vector3f_scale(&tangent, ..., &tangent); direction = tangent;`)
// 412 (2121 B, under the bar); direction with no aggregate use (field-wise init, fallback copy and count-2 arm) 421 (2073
// B), the same on an unnamed three-real aggregate 421. Diagnostics (reverted): final loop removed 838, first contact loop
// removed 721, desired read through a volatile view in both arms 435, direction as three scalar locals 453; in all of them
// the inner loop still reads direction from the stack, so direction loses XMM6/7 to desired.i/j (and XMM5 to -1.0) across
// the inner loop, not to its address, its copies or the function's size. Body unchanged.
// M3 lane 2 r143 (h2m fast with 0x1f19c0/0x1f2e60 MATCH, 0x1f2a80 31; control 413): the zero compares retail makes
// against XMM6 written zero-first: `0.0f != contact_normalize(&desired)` 424 (2073 B; the zero test moves after the
// scale, aligned 213 -> 167), `0.0f > desired.k` 413 (same code), `0.0f == length_sq3f(...)` 448 (2073 B), all three 446
// (2073 B); the final loop's `*speed < projection` 413 (same code). Body unchanged.
// M3 lane 2 r145 (H2M_FAST with 0x1f19c0, 0x1f2e60 and 0x1f2a80, all MATCH unless noted; control 413 at 2089 B, aligned
// 185, 78 with registers masked; body unchanged). Allocator reading: the entry zero is one float candidate live from the
// entry to the final loop, ranked -100 (27 blocks crossed unreferenced), so it gets no register and is re-formed at each
// use; retail keeps it in XMM6 to the normalize test. Diagnostics: the final loop's `0.0f - dot` as `-0.0f - dot` 413
// (same code), as `1.0f - dot` (wrong code) 418, the zero still re-formed. Forms: the one-contact arm's scaled normal
// named (`vector3f along; vector3f_scale(normal, minimum, &along);` then the three subtractions) 435 at 2109 B, through
// vector3d_from_points3d 443. A 16-form grid on the named `along` of {`switch (count)` with case 1 first (retail's `dec
// eax; je; dec eax; jne` chain), the file's bit-3 helper at both settings tests, the stepping bit held in a bool before the
// final loop (retail's [esp+0x84] byte), `count` without volatile}: 414-575; on the 482 form (all four) the fallback
// setting `minimum = -1.0f; selected = 0;` ahead of the negation 283 at retail's 2084 B (aligned 80, masked 36; the entry
// zero then takes XMM6 as retail), the two stores after the negation and ahead of the copy 283, minimum used as the
// negation's factor 281 (aligned 83), the negation through vector3f_scale(normal, -1.0f, &desired) 481 (2116 B); without
// the named `along` (that 482 set and fallback order) 438-439 at 2077 B. LEAD, not kept (a switch for an if chain, a
// one-use bool and a statement order, all match-only; build/r145/lead-1f2250-279.patch): that 283 form with `long count
// = 0;` declared between the two NONE stores 281 and the first loop reading the contact count in its head 279 (aligned
// 78, masked 33). Each part dropped from the 279 form: the declaration place 281, volatile count 367, the first loop's
// local count 281, the bit-3 helper 420, the fallback order 477 (2116 B), the named `along` 423 (2096 B), the stepping
// bool 375 (2077 B), the switch 548 (2103 B). On 279: the inner loop's candidate computed from the list base per index
// 472 (2062 B, 0x1f19c0 lost, 103); unused initialised longs at the top (diagnostic) 1-7 give 279, 277, 279, 279, 279,
// 279, 279. Left on 279: desired.j and desired.k in each other's XMM1/XMM2 from the first loop to the normalize test (the
// k component ranks first, 72 against 61, from its `< 0` test and `*= 30` blocks; retail colours j first), the
// normalize's three scalings, the inner loop's candidate pointer (retail keeps it in [esp+0x20] and steps it in EBX), the
// dot's first product (retail's accumulator holds the j product), the count-2 arm's address forms and cross operand
// sides, the final loop's height sum (retail loads the request height first) and its projection's first product.
// M3 lane 15 r148 (h2m fast with 0x1f19c0, 0x1f2e60, 0x1f2a80, all MATCH unless noted; control 413). The keepable parts
// of lane 2 r145's 279 lead alone on this body: the file's bit-3 helper at both settings tests 464 (2105 B); the
// one-contact arm's scaled normal named through vector3f_scale 435 (2109 B, a re-measure); both 462; that arm as
// vector3f_add_scaled(&desired, normal, -minimum, &direction) 475 (2109 B); a plain `long count = 0;` between the two
// NONE stores 530 (2092 B; 0x1f19c0 drops to 11). Body unchanged.
// M3 lane 3 r325 (h2m fast with 0x1f19c0, 0x1f2a80, 0x1f2e60, all MATCH unless noted; control 413, aligned 213; body
// unchanged). Lane 2 r145's 279 lead re-measured on today's body: 279 at 2084 B (aligned 102). Reading of retail's inner
// loop (0x1f25c0-0x1f26c2): the index is a stack cell ([esp+0x1c]) and there are two stack induction pointers, the
// candidate for the 0x1f2e60 call ([esp+0x20]) and the candidate + 0x30 for the field reads at -0x1c, -8, -4 and 0
// ([esp+0x14]); the request's flags word and its `>> 1` are read once in the preheader into stack cells ([esp+0x34],
// [esp+0x30]) through EBX, and the component is reloaded from its home after the loop: the shape of a candidate indexed
// from the list each iteration and strength-reduced, not of one stepped cursor. On the 279 lead that candidate form
// 472 (2062 B; frame 0x60, velocity and input swap their EAX/ECX arrival registers, 0x1f19c0 103), with the normal's
// fields read off the candidate (no normal pointer) 557 (2027 B), through a list base local 535 (2046 B), the cursor
// kept with no normal pointer 529 (2046 B). Operand orders on the lead (same code, 279 each): the height summed
// settings-first, the final projection as shape_dot(relative, normal), the inner dot with direction first in each
// product; the inner dot with the i product written first 279 (aligned 98).
// M3 lane 7 r247 (H2M_FAST with 0x1f19c0, 0x1f2a80 and 0x1f2e60, all MATCH unless noted; control 413, aligned 213).
// Homes re-read: retail's count has the frame's bottom cell and the three indices its top 12 bytes (not one record), and
// the component is spilled into the dead home of the request argument. A plain `long count = 0;` declared first (ahead of
// the component lookup, the first read of `request`) 530 (2092 B; 0x1f19c0 drops to 11), with the index array first as
// well or ahead of it 530 (same code), with the bit-3 helper at both settings tests 549 (2108 B; 0x1f19c0 11); the
// volatile count declared first 412 (2089 B, aligned 212; one point, not kept). Every plain-count placement is coloured as
// one candidate and costs the matched caller. Body unchanged.
// M3 lane 16 r213 (H2M_FAST with 0x1f19c0, 0x1f2a80 and 0x1f2e60, all MATCH; control 413 at 2089 B). Lane 2 r145's 279 lead
// rebuilt on today's body: 279 at 2084 B, first +0x195, aligned 102. Allocator reading on it: desired's k outranks j and
// i (72 against 61 and 61) only through the `< 0` test and `*= 30` blocks (+4 each, and no unreferenced-live penalty
// there), so k takes XMM1 where retail gives it to j. Forms on the lead: the k test through a named `vertical` copy 279
// (it coalesces with k); `desired.k = desired.k * 30.0f` 279 and `30.0f * desired.k` 279 (same code); the first loop's
// negation through vector3f_scale(normal, -1.0f, &desired) 279; that with the named copy 277. A forced-ranking search
// (20 single decisions) finds none below 279; the nearest register picks move the contact pointer (EDX to EDI, 365).
// Body unchanged.
// M3 lane 6 r275 (h2m fast with 0x1f19c0, 0x1f2a80 and 0x1f2e60, all MATCH unless noted; control 413 at 2089 B). Lane 2
// r145's 279 lead re-measured 279 at 2084 B. Its parts without the switch and the one-use stepping bool (plain count
// between the NONE stores, the contact count in the first loop's head, the bit-3 helper at both tests, the named `along`,
// the fallback's minimum/selected set first with its rows times `minimum`) 524 (2096 B, 0x1f19c0 11); with the stepping
// bool used for the final loop's call and test (two uses) 540 (2098 B); that with the switch 365 (2077 B), the same with
// the rows times -1 365 (same code). Both stepping subtractions through the existing vector3d_from_points3d(velocity +
// 0x64, desired, desired): on the lead 277 (2084 B; lead held as a patch, match-only as the lead is), on main 412 (one
// point, under the bar), the flying arm's only 413, the other arm's only 413; with the two relative-velocity subtractions
// the same way 412, those alone 413. On the 277 lead the first loop's negation through vector3f_scale(normal, -1.0f,
// &desired) 279; on main with the subtractions 441 (2105 B). Body unchanged.
// M3 lane 5 r291 (H2M_FAST with 0x1f19c0, 0x1f2a80 and 0x1f2e60, all MATCH unless noted; control 413, aligned 185/141/78
// exact, stack-masked, fully masked). Frame reading: retail puts the count in the bottom cell (+0x10) and spills the
// component into the request argument's dead home (+0x78 after the pushes); this body has them the other way round.
// Lane 6 r275's 277 lead re-measured 277 at 2084 B (aligned 74/64/30). On main: the first loop reading the contact count
// in its head (no `contacts` local) 413; the iteration loop and its fallback test reading it at each use 413; both 412
// (one point, under the bar; aligned 177/131/66); both with `count` not volatile 532 (2092 B, 0x1f19c0 drops to 11);
// both with the two stepping subtractions through vector3d_from_points3d 413. Body unchanged.
// M3 lane 13 r203 (H2M_FAST with 0x1f19c0, 0x1f2a80 and 0x1f2e60, all MATCH each run; control 413, aligned 138, 118 with
// registers masked). A forced-ranking search on this body (20 single decisions) gets no lower than 411. Forms: both
// stepping subtractions through vector3d_from_points3d with the bit-3 helper at both settings tests 464 (2105 B); the
// subtractions with the one-contact arm's scaled normal named (`along`) 444 (2109 B); all three 418 (2109 B, retail's
// 547 instructions, aligned 114, masked 91); the non-flying arm without its repeated flag test (`if (flag) subtract;
// else { the defaults; the input-length default; }`) 455 (2073 B), with the bit-3 helper at both tests 409 (2089 B, four
// points, under the bar), that with `along` 475 (2109 B), with the subtractions through vector3d_from_points3d as well
// 463 (2109 B). Body unchanged.
// M3 lane 12 r238 (H2M_FAST with 0x1f19c0, 0x1f2a80 and 0x1f2e60, all MATCH unless noted; control 413, aligned
// 213/181/118 exact, stack-masked, register-masked). The height computed ahead of the normalize block 521 (2105 B,
// 0x1f19c0 drops to 11); the inner loop's admission test with the NONE test first 413 (aligned 216); the object velocity
// declared at function scope 413 (identical code); the candidate test with `dot < minimum` first 505 (2055 B); the first
// loop's list base read once ahead of the loop with the count read in the loop head 415. Body unchanged.
// M3 lane 13 r216 (H2M_FAST with 0x1f19c0, 0x1f2a80 and 0x1f2e60, all MATCH each run; control 413). Frame reading:
// the packer places 4-byte objects by reference count, and the first to try the argument homes takes the request's
// dead home; here the count (9 references, each source read of the volatile is one) beats the component pointer (7),
// where retail's count has 6 (it reads the count once at the increment, switches on that register through a dec chain
// and stores it once), so retail's component takes that home and the count the bottom cell. Forms: `switch (count)`
// (case 1 then 2, or 2 then 1) on the volatile count 439 and 439; with the bit-3 helper at both settings tests 433 (2105
// B); with both stepping subtractions through vector3d_from_points3d as well 427 (2105 B); the helper and the first
// loop's count read in its head 429 (2105 B); a plain count with the switch 442; a plain count with the switch, the
// helper, the head count and the subtractions 423. Body unchanged.
// M3 lane 4 r323 (fast screen with 0x1f19c0, 0x1f2a80 and 0x1f2e60, all MATCH unless noted; control 413 at 2089 B,
// masked aligned rows 118). A plain count with its address taken (`(void)&count;`) in place of the volatile one
// compiles exactly as the plain count does: alone 531 (2092 B, 0x1f19c0 11), with `switch (count)` 442, with the
// switch and the bit-3 helper at both settings tests 423, with the helper only 550 (2108 B, 0x1f19c0 11), declared
// between the two NONE stores with the switch and the helper 421. Float ledger on main's body: the two candidates
// that hold XMM6/XMM7 from the normalize to the end of the iteration loop (163 each, 8 references) are the
// normalized desired.i/j, carried across the inner loop's calls; direction's components are not candidates there and
// the entry zero's weighted cost is below zero. Diagnostics (not source forms): direction written by fields
// everywhere (no aggregate copy, the count-2 arm through a named dot) 421 (2073 B, a re-measure: the inner dot
// still reads direction from the stack); that with desired read through a volatile view in both count arms 468
// (2061 B): the inner dot then multiplies by XMM6 and XMM7 as retail's does and the entry zero is held in a
// register (XMM7); the fields form with an early call that takes &desired ahead of the iteration loop (wrong code)
// 524 (2055 B): the entry zero then takes XMM6 as retail, the inner dot still reads the stack. So retail's
// residency needs both at once: desired's components not carried in registers over the iteration loop, and
// direction free of address uses. Body unchanged.
// M3 lane 1 r229 (H2M_FAST with 0x1f19c0, 0x1f2a80 and 0x1f2e60, all MATCH; control 413 at 2089 B). A file-scope
// `static real const` -1 for the first loop's negation, for the fallback's, for both, and for both with `minimum`
// set from it: 413 each (identical code; the named value folds and stays one candidate held in XMM5); contact_normalize
// declared `__forceinline` 413 (identical code). Allocator reading on main: the entry zero is referenced in three early
// blocks and the final loop only (the `< 0` test takes a fresh `xorps`, the two `== 0` tests a memory operand), so it
// spans 27 unreferenced blocks, ranks -105 and is not coloured. Body unchanged.
// M3 lane 8 r301 (H2M_FAST with 0x1f19c0, 0x1f2a80 and 0x1f2e60, all MATCH each run; control 413 at 2089 B). The final
// loop's height read at its use (no `height` local) 414 at retail's 2084 B: the sum then loads the request point's z
// first, as retail's hoisted sum does, but it is computed in the loop and 0.001 takes XMM6 where retail hoists the
// zero; with a stepping bool before the loop for its test (one use) 411 (2087 B). The admission's stepping test as
// `!(flags & 2)` 413, the object index read from the contact at each use 413, the result's compare threshold-first
// 413, the height sum split into `height = z; height += settings` 413, the height through the request point's z 413
// (all the same code: the local's sum keeps the settings field first). Body unchanged.
// M3 lane 5 r315 (reduced-image screens with 0x1f19c0, 0x1f2a80 and 0x1f2e60, MATCH each run; control 413 at 2089 B).
// Lane 2 r145's lead (held as a patch) rebuilt on today's body: 277 at 2084 B (aligned 98, masked 51). Its count-2 arm's
// cross: retail multiplies the first contact's j by the second's k in written order, ours loads the second's k first.
// On the lead: the final loop's height summed at its use (no local) 347 (2087 B); the count-2 dot with its arguments
// swapped 277 (same code); both 347; the two contacts' normals named as const pointers ahead of the cross 273 (2084 B,
// aligned 112, masked 58: the cross rows move, others shift); that with the swapped dot 273. Body unchanged.
// M3 lane 15 r217 (H2M_FAST with 0x1f19c0, 0x1f2a80, 0x1f2e60, 0x1e5af0, 0x30bf0 and 0x1faa20, all MATCH each run;
// control 413 at 2089 B). Retail's final loop tests a byte computed once before the loop (`shr eax, 1; and al, 1`,
// stored to an argument home) after each 0x1f2e60 call, while the call's own argument is recomputed in the loop; it
// keeps the height in XMM7 and a fresh zero in XMM6 (0.001 from memory) where ours holds 0.001 in XMM7. Forms: the
// stepping test through a bool computed before the loop (one use) 421 (2096 B); that bool for both the call argument
// and the test 413 (2088 B); the final loop's projection dot through shape_dot 413 (same code); the speed zero stored
// after the vector and handle stores 444; the fallback's negated normal through vector3f_scale by -1.0f 413 (same
// code). Body unchanged.
// M3 lane 6 r313 (H2M_FAST with 0x1f19c0, 0x1f2a80 and 0x1f2e60, all MATCH each run; control 413 at 2089 B). Retail
// reads the count once where a contact is added (`mov ecx, [esp+0x10]`), stores the index, increments the register,
// stores it back once and tests that register through a dec chain. Kept: the count read once into `collected` for the
// index store, the store back and the two arm tests, with the count a plain long (the volatile dropped) 410 (2089 B:
// the count now takes the frame's bottom cell and the component the request's dead home, as retail; 0x1f19c0 still
// matches); with the volatile kept 410 as well. On that form: `switch (collected)` with case 1 first (retail's dec
// chain; volatile count) 444; the fallback's minimum and selected set ahead of the negation 410 (same code); the
// file's bit-3 helper at both settings tests 451 (volatile count), 449 (plain); the final loop's height summed at its
// use (no local) 411 at retail's 2084 B. Lane 6 r275's 277 lead re-measured 277 (its plain count already sits in the
// bottom cell).
// M3 lane 16 r263 (H2M_FAST with 0x1f19c0, 0x1f2a80 and 0x1f2e60, all MATCH each run; control 410 at 2089 B, aligned
// 119 with registers masked). Allocator reading: the normalized desired.i/j rank 163 each and hold XMM6/XMM7 over the
// iteration loop, the -1 constant (37) holds XMM5 from the first loop to the fallback and the entry zero is not coloured.
// Forms: direction declared at function scope and assigned at the normalize 410 (same score); tangent declared at the
// top of the iteration body 410; the one-contact arm through a named normal pointer (three uses) 410; the count arms
// tested one first (`if (collected == 1) ... else if (collected == 2)`) 417; the contact formed ahead of the count's
// store-back 410 (masked 113). Body unchanged.
// M3 lane 1 r238 (H2M_FAST with 0x1f19c0, 0x1f2a80 and 0x1f2e60, all MATCH each run; control 410 at 2089 B). On the
// `collected` body: `long count = 0;` declared between the surface and object NONE stores 408 (retail's store order
// there; a declaration move two points under the bar); that with the first loop's contact count read in its head 408;
// with `indices` declared beside it as well 408; `candidate` renamed `scan` 410 and `minimum` renamed `closest` 410
// (names do not move the inner loop's cursor and minimum cells). Allocator reading: the float colouring has no
// candidate for any of direction's components (the inner dot reads all three from the stack), so XMM6/XMM7 go to the
// normalized desired.i/j (163 each, referenced in the fallback and both count arms) without a contest. Body unchanged.
// The first projection subtracting from direction in place by fields / axis loop / named products 417 each,
// with a scaled normal 504/505. Scaling into direction before subtracting from desired 468/472 puts i,j
// in XMM6/7 but multiplies j first. Copying desired before that projection 460. Normalizing direction
// and saving desired from it 419 gets the inner dot's register order but k at +0x40 instead of +0x64.
// With desired / direction normalized, a projection input copy 517/514, a separate projected result
// 522/528, stopping on the third hit 470/454, projecting a fresh copy on the first two hits 444/423.
// The shared (j + i) + k dot for length and candidate 410, also for tangent 422, stepwise
// 424 (zero in XMM6), with the scaled normal and fallback 436 (direction in XMM6/7).
// On the 279 dispatch, three stepwise dots 363, typed contacts 363, indexed candidates 472,
// selecting the element before the output stores 72, both normals by index 81 (grouped 75).
// Separate plane / tangent / both projections 60/235/54, separating the search too 633.
// Reading every bound from the array with both projections 48 at 2084 B, held as a patch.
// The loop through the two projections agrees. At 0x1f23e2 desired.j/k swap XMM1/2, then
// an extra reciprocal copy, the height loads and the final i product differ. NOT kept: order,
// count dispatch, one-use step test, one-caller helpers and changed float grouping.
// On 48, step differences through vector3d_from_points3d 58, negative scales 77, closing
// dot3f 50, normalization by setter / input copy / components 79/469/54. Separate preferred
// search / adjustment / both 52/48/79. Last bound before height 163, base point 437,
// height on acceptance 362, stepwise speed 50, separate final scan 233, state normal 48.
// All vector subtractions through vector3d_from_points3d 58, vertical update in a scalar 67,
// length from the adjustment 54. On the opening branches, typed fields 410, indexed
// candidate 507, direct / cached array at all uses 525/538, all bounds from the array 523.
// The two projections still give 48 at 2084 B with 0x1f1460 matched. From 0x1f23e2 j/k
// use XMM2/1 instead of XMM1/2. The reciprocal is copied twice, and six loads and products
// differ after 0x1f290c. The 0x1f25c0-0x1f290c search and response agree throughout.
// On 48, division / vector3f_scale 52 each, single return 77/79, original length sum 77,
// looped division / scale 69/75, separate products 56, bool length test 73, zero first 48,
// scaling j-i-k / k-j-i / i-k-j 48 each, saved components 75, saved squares 58, normalize3d
// twice 83. Relative first in shape_dot / height before flag / settings first 48 each,
// adding to the point height 50, naming it 54, settings shared with the calls 151.
// Normalize direction / separate direction output / separate desired output 388/460/75,
// copy before normalization 474, separate unit direction then copy to desired 459.
// Settings for height alone 52, named rise 54, rise then add z 50, z then settings 54,
// base point for all calls and height 77. Descent speed before / inside / across the
// default choice 54 each, conditional weighting 48. Grounded / common step test 429/428,
// shifted bit 115. Zero motion by dot3f / horizontal-first dot 431 each, normalize_inline
// 81, length on success 54. Named dot terms 48 (last i product agrees, candidate k differs),
// horizontal pair 75, i first 63. Preferred search through length 71, including the relative
// copy 50, collecting contacts separately 589, with normalization and surface result 603.
// Length by magnitude3d / length_sq3f 83/81, dots by reference 48, direct normal 52,
// scaling both negative normals 77. Typed request / separate top 54 each, common step test
// 519, shared ground query 58. On the opening branches, typed request 410, shared scales /
// differences / both 468/468/423, positive fallback test 410.
// On 48, vector3f_assign with the factor before j / before i,k 79 each, initializing
// direction from the scale result / before the length return 76 each, after the zero
// test 58, direction copies by field 452. On 423, j/k agree and there is one reciprocal
// copy, but -1 in XMM3 shifts i to XMM4 and the length to XMM6.
// Shared scales and differences on the two projections 34, with just step / relative
// differences 34/75. Also scaling the unit vector 32, then cross3f / cross3f_staged 32
// each, function_1f087b 34, single result / return on success 14/32. Named dot terms 10.
// On 10, tangent inputs by list / contact pair / indices / array 38/14/36/14. cross3f /
// cross3f_staged 10 each, one length return 24. With function_1f087b 8 at 2084 B, held
// as a patch. The j and k registers and the one reciprocal copy now agree. Only the
// cross product at 0x1f27e4, height loads at 0x1f290f and i product at 0x1f29a4 differ.
// On 8, top inside the loop 397, shared height / settings 108/116, flags before top 12,
// base then step then rise 8, closing dot3f / direct candidate normal 10 each, step from
// s_shape_state / dots by reference 8 each.
// In-place inverse with function_1f087b / contact_cross 10/12. Count after height 123,
// typed point with the settings offset 14, then a saved count 121, also typed settings
// 121. Base and rise as height inputs 8, contact by reference 8, nested speed limit 8,
// height through the ground point 14, step shared with the query 111, masked step 8.
// NOT kept: order, count dispatch, one-use step test, one-caller projections and
// changed tangent dot grouping.
// On the staged 8, two normal pointers / contact pointers / index locals 20/10/10,
// two normal copies 591 (frame 0x84). Cross / normalized axis before projection 14 each,
// element lookup for pair / all 8/32, normal lookup for pair / all 8 each. Tangent in
// direction / scaled in place then copied / named distance 462/475/8.
// Closing point copy / raised copy / copy for queries too 401/401/134. Both heights
// named 12, point and settings pointers 10. Settings / rise / z / point before the
// step test 12/14/14/383. Closing array / count pointer / indexed while 14/12/8.
// Closing normal / point and normal pointers 12/10, signed relative dot 14, copied
// normal / both fields 109/147, negated relative dot3f 10. Separate signed speed from
// the contact and relative vector 6 at 2084 B (the last i product now agrees), with
// the maximum update 30. Plane / tangent / both directly in the cases 36/12/34.
// Pair / plane tested first 483/545, collected count 209, contact in case 1 445,
// count after both outputs 10.
// On 6, height from point and settings / rise address / scalars / common point lookup
// 6 each, from request 8. Shared rise / settings lookup 36/12. Base after relative
// motion / adjustment 349/12. Second normal address first 8, contacts / normal
// references 14/6. Component with indices / two slots 8/14, array with indices 12,
// list with indices / two slots 14 each, list then normal pointers 22.
// Separate last scan taking both limits / step / height / rise 14/14/14/16, including
// the final test with either local or passed limits 14 each. Step and height together
// returning either 6 each. Original relative adjustment / negative scaled add /
// separate adjustment / history fields 6/10/6/12.
// Plane by contact / returned scale / output scratch / seeded direction / negative
// scaled add 32/6/8/409/461. Held as a patch at 6. At 0x1f27e4 retail starts the
// second j term from the first normal's i. At 0x1f290f it loads the count ahead of
// settings and adds the rise to the point's z. NOT kept: order, count dispatch,
// single-caller projections and speed, one-use step test and tangent dot grouping.
// From the 6 held as a patch, separate unit axis / returning length / returning
// projected amount / inside the projection 12/12/8/6. Returning the amount gets the
// first five products but reverses the last at 0x1f27fa and the speed term.
// Latest slot / contact / normal first 12/12/8, both contacts / indices latest first 10/10.
// Size query at last scan / every use / on the array 8/14/14, upper-bound test on
// component / array 30/30. Base by value / z and settings 401/6, returning a lifted
// copy / upper point / set point / interval 439/440/440/583.
// Response on component / array / reloaded list 30/38/391, including the append /
// surface store / selection lookup 99/111/97. Second normal by selected index /
// last slot / last two slots 306/28/14. Step count after writing / reserve slot first 6/135.
// Adding saved z and rise at the test with the flag after / before / between 89/89/89.
// Rise then flag then z 87 loads count before settings at 0x1f290f but spills z.
// Sum before call / on acceptance / on step 87/87/87, eligibility by contact / point / z 89/89/89.
// Finishing that sum before the loop 12, into z / rise 14/14, both inputs before /
// after the flag or sum before it 12/12/12. Point / settings / both pointers 12/12/10.
// Top by point_offset_along_vector / vector3f_add / real_point3d_set / coordinates /
// interval 8/99/10/12/103. Walk taking z / both heights / z and settings / settings
// 12/12/12/10, point and settings / point and rise / live array 383/383/12.
// Dot with 0x1f19c0's accumulation / three in-place products 34/10, horizontal
// subtotal after / before k 8/8, running sum / plane sum 36/12. Product vector by
// setter / initializer 381/378, separate horizontal dot / component products 10/381.
// Vertical offset by setter / in-place sum / both 103/16/10, before the flag in place /
// by setter 16/103, vector3f_add_scaled 8. The component product
// got all six cross loads but added 16 bytes to the length calculation.
// Separate horizontal-first sum of direct / named terms 10/4, scalar outputs /
// vector sum / indexed products 34/379/392. Separate length by original sum /
// squares / accumulation 25/51/27. The three named terms passed to the
// sum give 4 at 2084 bytes, held as a patch. The cross and speed now agree.
// On 4, summing named elevations / rise first / fields / rise alone / z alone
// 12/12/10/12/12, into base / output 12/12, both reads in sum / point
// and rise / in place 8/12/12. Only 0x1f290f-0x1f291d remain on 4. Retail
// reads the count before settings, then adds the rise to the point z.
// NOT kept: one-caller sum, projections and speed, order, dispatch and dot grouping.
// On 410, tangent grouping alone / with separate signed speed 471/471. Signed speed from
// the normal field alone / with that grouping 410/471. Three horizontal-first dots
// with inline / separate / normal-field speed 422/438/422, speed alone 415. With vector
// scales, step and plane differences and staged cross 427 with either speed form.
// On the 4 held as a patch, step test on flags / request at the calls and snapshot
// 4 each, throughout 508 each. Bitfield / member query 12 each, throughout 508.
// Address of z at entry / before selection / via common point 36/36/345, typed
// early / late 32/12, paired with settings / rise address / rise 12 each.
// Shift across height / z / rise 10/12/12, mask across height 10, masked shift /
// mask equality / byte / word across height 4/103/4/10. Last index before / after
// step bit 115/4, live size / array addresses 10/12, range query / size query /
// size on left 4/6/6. Returning height or step from elevations / point and rise /
// point and settings / request and rise / request and settings 8/8/6/8/6 each.
// Typed base for z alone 4, shared with calls / flags / last scan 12 each.
// Settings fields for rise / both bounds / all reads / with point 4 each.
// Point setter / coordinates then raise z 16/12, before step bit 16/12, rise first
// 16/30. Vertical offset after rise / in place on set point / coordinates 10/10/12.
// Live settings member or address for last scan / all 12 each. Elevation references
// together / z / rise / split by step 16/12/12/16. Tolerance in sum / after /
// before step bit / rise first 114/116/114/120, in request or point calculation
// 114 each (2073 bytes), at iteration / acceptance / step 12 each.
// Input copy / count first 357/6, component index / lookup / array 10/4/239,
// settings per preferred contact / through flying test 383/337. Input first and
// per-contact settings cost 0x1f19c0. Object type by field / object_header_get,
// nested validity and either continuation 4 each. Ground calls from settings /
// rise / base / request and settings / step bit 8 each, request alone 36.
// Upper limit for steps only / conditional increment / raised or base / optional
// rise / zero otherwise / translate rise on step 104/106/106/106/106/106.
// Conditional increment loads z into XMM7 first but adds it to rise in XMM0
// after the branch. At 4 the 0x1f2a29 reload agrees, but 0x1f290f still reads
// settings before size and adds z to rise. NOT kept: order, count dispatch,
// one-use step flag, one-caller helpers and changed tangent grouping.
// On the held 4 with separate projection sums, rise first after / before the step
// test 4/4, adding into z 6, rise then point member 4. Reading z inside the point
// sum / accumulation / request sum 4/8/4, both fields inside the request sum 6.
// Rise from the preferred query onward, top on the settings record 4, with a
// shared record lookup / lookup alone 8/8. Height by value / address in the sum /
// by reference 36/4/4. All 2084 bytes. The size and settings still arrive in
// reverse order and XMM7 starts with the rise. Both loop reloads agree.
// NOT kept: order, one-caller helpers, count dispatch and tangent dot grouping.
// At 4, settings still precede the count and XMM7 starts with the rise. memcpy for rise /
// z / both / settings pointer / pointer and rise 37/36/126/49/27, into z then add 36,
// across the step bit rise / z first 125/126. A copy helper for rise / z / both / all
// rises 33/32/118/464. At 27 the count and z come first but the rise uses a stack slot.
// Sharing settings for height and slope / height and calls / calls and slope 113/109/115.
// The 109 adds the memory operand to z but drops the query reload. Saving slope at height /
// before the bit / with the calls 119/120/113. Refresh after object for both / query /
// slope 394/384/394. Settings from flight through the surface call with a fresh read after
// it 606, including fallback / queries 517/518, from normalization with fallback / queries
// 654 each. Fresh settings at query and return / return alone 10 each.
// Upward scale then vector3f_add separately / into the offset / using the returned vector
// 103/8/103. Downward scale with vector3d_from_points3d 122/108/122. Scaling the axis in
// place / setting it by vector3f_assign then adding into the offset 14/16.
// On 410, vector3f_negate_ab for both normals / preferred / fallback 479/469/450.
// vector3f_add_scaled on relative / step / both 410 each. Tangent by function_1f087b
// alone / with function_1f1462 410/449. Tangent directly in direction by contact_cross /
// function_1f087b / cross3f_staged 483/481/483, frame 0x58.
// At 4, request parameter address for z / rise / step 10 each, both heights / point
// including query / settings / last scan 12 each. In a height helper, point address with
// rise / settings address with point / point address with settings / request address
// 383/45/383/6. The 6 reverses the last speed product as well. NOT kept: parameter address.
// Settings by reference on the request, height by fields / on settings / on request /
// with a ground query method 10 each on the last scan, 12 each throughout. Held 4 and
// 6 as patches. NOT kept: order, count dispatch, one-use step bit, one-caller helpers
// and tangent grouping. The 6 also takes a parameter address.
// On 410, dot_product2d / dot_product2d_stepwise for desired length 416/414,
// candidate 410/410, both 416/414, tangent 425/425, all three 431/429,
// zero motion 421/418, all four 413/413. Zero still starts in XMM0.
// planar_scale for normalization 410, tangent 439, scaled normal with
// vector2d_from_points2d separately / in direction 416/416, with tangent
// 432/432. Negative normals 423, planar step / relative / both 410 each,
// all scales 432, scales and differences 434 with zero in XMM7.
// s_shape_state point and normal by fields, vector3d_from_points3d on
// relative / correction / both, axis loops or vector3f_add_scaled 410 each.
// On the held 4, double base / rise / both / accumulation narrowed to real
// 26/26/29/30. Double total / accumulation through test 430 each. Vertical
// distance from negative offset by local / direct / compound subtraction
// 25/19/19. From lower point by initializer / setter / setter result
// 21/29/29. The 19 loads z first but uses two subtractions.
// Live size refreshed after each contact, initialized before the step bit /
// between bit and height / after height / in the loop initializer 10 each.
// While with the index stepped at use 388 (caller 103), size / array
// reference 10/12. Scalar SSE add from memory / values 562 each (caller
// 191, 0x1f2a80 294 and 0x1f2e60 115). Step and height together by
// initializer / request / point or z with bit and rise, by fields or
// point test 431 each. All eight grow the frame to 0x68.
// Replacing the three-term sum on 4 with dot_product2d / dot_product2d_stepwise
// plus k in a common operation 36/51, directly 185/112, with a horizontal
// subtotal 10/51. Just the motion test 427/427. The 10 still reads settings
// before size and adds z to rise. Lower scores held as patches. NOT kept:
// one-caller projections and speed, order, count dispatch, one-use step bit,
// grouping and precision changes. The 4 remains closer.
// On 410, direction from the returned fallback scale alone / with both negative
// scales / also with both step differences 410/410/422. Desired from the returned
// direction 454. Subtracting the returned scale via vector3d_from_points3d with
// separate storage / in direction 468/468. Returned tangent scale 447, both
// projections 446, fallback and plane 468, all three 446, with both negative
// scales and step differences 530. The 454 and 468 give direction XMM6/7 but zero XMM7.
// On the held 4, pairing point / z with settings 386/111, rise address 380/62,
// rise value 379/25. Passing the settings pairs by value 381/492, both scalars
// by value 577. Returning point / z and rise addresses together 10/10, before
// the step test 10. Assigning both addresses or using reference members 380/62,
// constructing them 380/59, initializing both scalar addresses together 62.
// At 59 z loads first but the rise still needs an extra address add in EAX.
// Inline scalar SSE on request / values / addresses in either order 635 each.
// Constructing settings with z / request in either order 49/47, z first /
// settings then request before the step test 47/45. Step word / bit then
// settings 386/427, settings first 49/14, rise address last 383/424 or first
// 115/14. Returning the word / bit or settings from their common lookup 10 each.
// Reading the initial size with the step test and settings / rise address /
// height, returning any of the three inputs and refreshing size after each
// contact, 10 each. Size with the flags / bit in a record with settings
// 386/384 or the rise address 385/379. At 10 settings still load before size
// and z adds to the rise. NOT kept: order, count dispatch, one-use step test,
// one-caller helpers, grouped inputs and tangent grouping. The 4 held as a
// patch is closer.
// On 410, plane by vector3f_assign alone / after scale / with all scales /
// with function_1f1462 410/468/468/449. One step correction with separate /
// common defaults 476/508, with function_1f1462 477/492. Typed contacts using
// the accepted indices for both responses, direct / vector3f_add_scaled /
// scale and difference / setter 426/450/443/426, indexed search 500/500/509/500
// (caller 103). test_bit for flight / step / both / step with function_1f1462
// 580/516/518/518 gets zero in XMM6 but adds two calls. bit_vector_test for
// step / with function_1f1462 / both 523/510/510, TEST_FIELD_BIT for both /
// step with function_1f1462 510/510. Scaled correction on plane / throughout
// 409/474. Setter on relative / step / both / with plane / throughout
// 410/410/410/410/414. Projection by slot before / after increment 436/438,
// by pass with separate / derived total 531/457, count as slot and pass 540.
// Step-only height / increment / optional rise 416/415/341, with function_1f1462
// 457/456/474. At 341 the extra branch restores the last call's row but retail
// adds the rise unconditionally. Held as a patch. NOT kept: redundant step
// test and mixed flag reads. Entry zero stays in XMM0.
// On the held 4, pairing z with settings pointer or reference by initializer /
// constructor 111/107 each, point / z address with scalar rise 379/379 and
// 107/103, z value with rise address 62/58. Copying the settings pointer
// before / after the bit with z as accumulator 47/49. Axis loop with offset /
// base added to offset / offset by setter / offset first / unit vertical /
// copied point 103/101/107/103/12/402. Step word / bit with z 376/431,
// z address 411/431, point address 411/478, point copy 385/450 (frame 0x68).
// At 12 the size still follows settings and XMM7 starts with the rise.
// Held as patches. NOT kept: order, one-use step bit, count dispatch,
// one-caller helpers, grouped inputs and tangent grouping.
// On 410, lighting_normalize_ordered for desired / tangent / both 410/428/428.
// With particle_direction_squared_2b for tangent 425 (zero in XMM6 through
// 0x1f255d, then direction.i in XMM6 but j on the stack), function_29419d 410.
// function_294240 for plane / step / relative / all 417/410/410/417. Plane by
// point_offset_along_vector 474. Normal scaled by -minimum then vector3f_add
// with vector3f_scale / scripted_vector_scale 409 each, below threshold.
// scripted_vector_scale for both negative normals / tangent 410 each.
// Step word with bitfield for query / branches 410/522, with function_1f1462
// 449/510, with last eligibility saved 410/529. function_2274f1 for motion /
// desired / both 415/414/419. function_227811 for speed / tangent square with
// lighting_normalize_ordered / both 410 each. function_227812 for plane / step /
// relative / all 505/450/499/527. Tangent by cross_k_split_23de50, function_25a131,
// matrix_cross or cross_out_11ea30 410 each. With function_25a131 only products
// three and six are reversed in the cross, but the last speed product flips.
// On the held 4, step word and point in the request with ground and height
// methods taking the settings slot address / pointer / reference or scalar
// rise at the last scan 12 each, throughout 560 each. Methods on settings
// 10/38. Step bitfield for query / branches 12/508. Lift by function_272af3 /
// flock_move_point 28/401 (caller 103 on 401). Request header copied / passed
// to origin / copied with height method / returned 134/12/134/130, copy through
// the point 649 (caller 11). At 10 settings still precede size and z adds to
// rise. Held as patches. Order, dispatch, one-use step bit, one-caller helpers,
// record copies and tangent grouping require a match.
// The shared s_biped_movement flags, radius and ground slope limit keep 410.
// scaled_difference3f on step / relative / both 410 each, on the plane in
// direction / separately 466 each, throughout 472. scale_vector_by_double
// for the preferred / fallback / both negative normals 451/451/464. The
// fallback restores the XMM6 zero but shortens the body to 2061 bytes.
// scale_particle_vector_2b for desired / tangent / tangent in direction /
// plane / negations / projections / all 410/447/483/562/506/555/637.
// Motion square by particle_direction_squared_2b 414.
// On the held 4, the movement fields still give 4. Sphere base and radius
// together / by fields / constructed / returned / by coordinates 444/444/
// 445/588/15, center height / point by setter / offset 444/520/540.
// Coordinates with direct radius / movement last / first / slot / radius
// address / flags / step bit / in-place rise / movement reference
// 12/69/103/34/72/313/368/12/69. At 72 the count precedes movement and
// z adds the radius from memory, but in XMM0 with an extra address add.
// Held as patches. Order, dispatch, one-use step bit, one-caller helpers,
// tangent grouping and grouped inputs require a match.
// With count and collected split, both unsigned 410, short count / slot / both
// 415/410/415, byte slot / count 416/467. Array header with cursor / indices
// 495/555, live bounds 495/553, also function_1f087b 495/554. Horizontal pair by
// dot_product2d_components for desired square / candidate / tangent / all
// 414/410/425/428. function_293d31 for speed / tangent square / both 410 each,
// tangent projection / all 425 each. function_11c471 for preferred / fallback /
// both normals 410 each, tangent 425, plane / all 468 each. At 425 zero starts
// in XMM6 but direction.j stays on the stack.
// On the held 4, function_293d31 for direct / separate speed or tangent square
// alone 6 each, square with either speed 4 each. Horizontal pair throughout by
// dot_product2d_components 51. Typed state and request with fields / point / z
// address / movement reference / scalar references / point and radius 10/10/10/
// 14/10/10. Loop initializer sum / increment with index before the bit 115/117,
// after it 4/6. Header with saved z / movement / point / radius or bit in header
// 12/10/383/12/115. Bit read with z / radius / point returning either 12/12/383,
// updating z 6. Bit inside sum with z / radius / movement / either address
// 8/8/6/4. Live size between z and radius in either order around the bit 12,
// between pointer and sum 10. Center by point_out_11ea30 with unit axis /
// displacement / in place / separate scale 6/97/401/103. At 97 z reaches XMM7
// but radius goes through XMM0. At 4 movement still precedes size at 0x1f290f
// and XMM7 starts with radius. Held as patches. NOT kept: order, count dispatch,
// one-use step bit, one-caller helpers and tangent grouping.
// function_292220 on negative normals / desired scale / plane / tangent / both
// projections / all 410/410/468/425/468/468. At 425 zero reaches XMM6 but
// direction.j still comes from the stack. function_28f500 on desired / tangent /
// direction copied from tangent 410/447/516. function_28e774 on step / relative /
// both / plane 410/410/410/468. flock_add_direction on step / relative / both /
// plane / all 410/410/410/417/417. With function_292220 on tangent, plane by
// flock_add_direction / signed normal in direction / scaled normal subtracted
// in direction / separate signed correction 427/440/468/440. function_184442
// on tangent alone / with function_292220 415/362. The 362 adds x87 stack
// products and pops, 2093 bytes. NOT kept: both parts regress alone, changed
// precision and length. Held as a patch. With function_292220, function_29419d
// alone / with function_1f087b / function_1f087b with normalize3d 425/424/424.
// dot_product2d / dot_product2d_stepwise for tangent 425/425, all three
// horizontal-first sums 430/428.
// On the held 4, function_28f998 into center / offset by initializer 97/16,
// real_point3d_set 107/10 or function_28f9e1 97/14. Raising the set center
// in place 103/107/103, copied center with function_28f9e1 402. Vertical
// component after function_28f9e1 with direct / set / copied base 103/103/402.
// Pointers or references to the movement slot with point / point through
// query and slope / z 383/383/10 each. At 10 movement still precedes count
// and z adds to radius. Held as patches. NOT kept: order, count dispatch,
// one-use step bit, one-caller helpers, grouped inputs and tangent grouping.
// subtract_points3f for step / relative / both / plane / all differences
// 410/410/410/468/468. square_root for desired alone / with vector3f_scale /
// also subtract_points3f throughout 410/410/468. function_28e65d 410.
// Signed plane correction by function_28f521 with separate / output / returned
// scale 409 each, below threshold. function_28f500 on output / copy 446/515.
// Adding into direction 435 gets zero and direction.i/j in XMM6 and XMM6/7
// but negates the scale at 0x1f2897. In place, subtract_points3f /
// function_28e774 / scaled_difference3f on separate or returned scale 505
// each, frame 0x60. point_offset_along_vector / vector3f_assign 417/504.
// function_184441 on motion / desired / candidate / tangent / speed / tangent
// square with lighting_normalize_ordered 449/416/410/410/410/410, three
// horizontal sums / three projections / all six 416/410/447.
// On the held 4, radius member pointer at height / queries / both 10/12/12,
// z member pointer alone / with radius value / member / movement 10 each.
// Radius refreshed after publication / before query / saved 110/12/106,
// address 363/10/110. Both carried addresses load size before movement and
// z into XMM7 but add 0xc in EAX. The 363 costs the caller. function_28f521
// into center / offset by initializer 97/16, vector3f_assign 107/10,
// function_28f500 99/14, vector3f_scale 103/8. At 8 radius still precedes z.
// Elevation by function_184441 / dot3f / shape_dot / basis_dot_xzy /
// plane_distance_to_point 212/212/311/312/208, caller 103 each. Held as
// patches. NOT kept: order, count dispatch, one-use step bit, one-caller
// projections and sum, and tangent grouping.
// @retail 0x1f2250
bool function_1f2250(vector3f const *velocity, byte const *request, vector3f const *input,
    bool moving, vector3f *out, long *surface, real *speed, long *object_index)
{
    byte *component = g_51e9b8->data + (*(long *)(request + 0x40) & 0xffff) * 0xa0;
    vector3f relative = *input;
    *speed = 0.0f;
    *out = *g_4687b0;
    *surface = NONE;
    *object_index = NONE;
    /* retail keeps count in the bottom stack slot (0x1f22ce, 0x1f2791) and reads it once per added contact */
    long count = 0;
    long indices[3];
    if (!moving)
    {
        if (*(long *)(request + 4) != NONE)
        {
            vector3f object_velocity;
            if (function_109fd0(*(long *)(request + 4), &object_velocity))
            {
                relative.i -= object_velocity.i;
                relative.j -= object_velocity.j;
                relative.k -= object_velocity.k;
            }
        }
    }
    else
    {
        relative.i -= velocity->i;
        relative.j -= velocity->j;
        relative.k -= velocity->k;
    }
    vector3f desired = relative;
    if (*(long *)(request + 0x44) != NONE)
    {
        long contacts = *(long *)(component + 0x8c);
        for (long i = 0; i < contacts; ++i)
        {
            byte *contact = *(byte **)(component + 0x88) + i * 0x48;
            if (*(long *)(request + 0x44) == *(long *)(contact + 0x14) &&
                *(real *)(contact + 0x30) > (*(s_biped_movement const *const *)request)->ground_physics.cosine_maximum_slope_angle &&
                function_1f2e60((s_shape_ground *)contact, moving, velocity, (point3f const *)(request + 0x1c),
                    (((*(dword *)(request + 0x18) >> 1) & 1) != 0), (*(s_biped_movement const *const *)request)->radius))
            {
                desired.i = *(real *)(contact + 0x28) * -1.0f;
                desired.j = *(real *)(contact + 0x2c) * -1.0f;
                desired.k = *(real *)(contact + 0x30) * -1.0f;
                break;
            }
        }
    }
    if (((*(s_biped_movement const *const *)request)->flags >> 3) & 1)
    {
        if (((*(dword *)(request + 0x18) & 2) != 0))
            {
                desired.i -= *(real *)((byte *)velocity + 0x64);
                desired.j -= *(real *)((byte *)velocity + 0x68);
                desired.k -= *(real *)((byte *)velocity + 0x6c);
            }
    }
    else
    {
        if (!((*(dword *)(request + 0x18) & 2) != 0))
        {
            if (*(long *)(request + 8) == *(long *)(request + 4))
                desired = *g_4687bc;
            else if (desired.k < 0.0f)
                desired.k *= 30.0f;
        }
        if (((*(dword *)(request + 0x18) & 2) != 0))
            {
                desired.i -= *(real *)((byte *)velocity + 0x64);
                desired.j -= *(real *)((byte *)velocity + 0x68);
                desired.k -= *(real *)((byte *)velocity + 0x6c);
            }
        else if (length_sq3f((vector3f const *)(request + 0x34)) == 0.0f)
            desired = *g_4687bc;
    }
    if (contact_normalize(&desired) != 0.0f)
    {
        vector3f direction = desired;
        for (long iteration = 0; iteration < 3; ++iteration)
        {
            real minimum = 3.4028234663852886e+38f;
            long selected = NONE;
            long contacts = *(long *)(component + 0x8c);
            byte *candidate = *(byte **)(component + 0x88);
            for (long i = 0; i < contacts; ++i)
            {
                if (function_1f2e60((s_shape_ground *)candidate, moving, velocity, (point3f const *)(request + 0x1c),
                    (((*(dword *)(request + 0x18) >> 1) & 1) != 0), (*(s_biped_movement const *const *)request)->radius) &&
                    (!((*(dword *)(request + 0x18) & 2) != 0) || *(long *)(request + 0x44) == NONE || *(long *)(request + 0x44) == *(long *)(candidate + 0x14)))
                {
                    /* retail sums this dot (j + i) + k (0x1f2651-0x1f2671); dot3f compiles (k + j) + i */
                    vector3f const *candidate_normal = (vector3f *)(candidate + 0x28);
                    real dot = (candidate_normal->j * direction.j + candidate_normal->i * direction.i) +
                        candidate_normal->k * direction.k;
                    if (dot < -0.025f && dot < minimum)
                    {
                        minimum = dot;
                        selected = i;
                    }
                }
                candidate += 0x48;
            }
            if (selected == NONE)
            {
                if (count || !(((*(s_biped_movement const *const *)request)->flags >> 3) & 1) || !contacts)
                    break;
                byte *first = *(byte **)(component + 0x88);
                desired.i = *(real *)(first + 0x28) * -1.0f;
                desired.j = *(real *)(first + 0x2c) * -1.0f;
                desired.k = *(real *)(first + 0x30) * -1.0f;
                direction = desired;
                minimum = -1.0f;
                selected = 0;
            }
            *surface = selected;
            long collected = count;
            indices[collected++] = selected;
            count = collected;
            byte *contact = *(byte **)(component + 0x88) + selected * 0x48;
            if (collected == 2)
            {
                byte *contacts = *(byte **)(component + 0x88);
                vector3f tangent;
                contact_cross((vector3f *)(contacts + indices[0] * 0x48 + 0x28),
                    (vector3f *)(contacts + indices[1] * 0x48 + 0x28), &tangent);
                normalize3d(&tangent);
                vector3f_scale(&tangent, dot3f(&tangent, &desired), &direction);
            }
            else if (collected == 1)
            {
                direction.i = desired.i - *(real *)(contact + 0x28) * minimum;
                direction.j = desired.j - *(real *)(contact + 0x2c) * minimum;
                direction.k = desired.k - *(real *)(contact + 0x30) * minimum;
            }
        }
        function_1f2a80(request, moving, &desired, indices, count, out, velocity);
    }
    real height = *(real *)(request + 0x24) + (*(s_biped_movement const *const *)request)->radius;
    for (long i = 0; i < *(long *)(component + 0x8c); ++i)
    {
        byte *contact = *(byte **)(component + 0x88) + i * 0x48;
        if (function_1f2e60((s_shape_ground *)contact, moving, velocity, (point3f const *)(request + 0x1c),
            (((*(dword *)(request + 0x18) >> 1) & 1) != 0), (*(s_biped_movement const *const *)request)->radius))
        {
            real projection = 0.0f - shape_dot(*(vector3f *)(contact + 0x28), relative);
            if (((*(dword *)(request + 0x18) & 2) != 0) && height - 0.001f > *(real *)(contact + 0x24) && projection > *speed)
                *speed = projection;
        }
        long object = *(long *)(contact + 0x18);
        if (object != NONE && (*object_index == NONE || ((1 << g_4e0300->data[(object & 0xffff) * 12 + 3]) & 1)))
            *object_index = object;
    }
    return count && out->k > (*(s_biped_movement const *const *)request)->ground_physics.cosine_maximum_slope_angle;
}


real function_1201a0(vector3f *vector, vector3f const *fallback);
bool havok_component_any_rigid_body_active(s_havok_component *component);

/* one step of the shape against its contacts: picks the supporting contact or asks 0x1f2250 for a
   surface, and sets the shape's normal and material from it. The accumulated dots, the named velocity
   pointers, `material` and the selected `contact` give retail's operand sides, store order and `add
   eax, 0x28` (byte match); 0x1f1df0 takes state first because both calls here set ESI last. */
// @retail 0x1f19c0
void function_1f19c0(byte const *request, s_shape_state *history, byte *out)
{
    byte *component = g_51e9b8->data + (*(long *)(request + 0x40) & 0xffff) * 0xa0;
    dword flags = *(dword *)(request + 0x18);
    bool preserve = (flags & 4) || ((flags & 1) && !(flags & 2)) || (flags & 0x18);
    real movement = (real)sqrt(history->point.x * history->point.x + history->point.y * history->point.y + history->point.z * history->point.z);
    bool moving = movement != 0.0f;
    *(dword *)(out + 4) &= ~1;
    if (!preserve)
    {
        /* the velocity of the component's first rigid body */
        s_havok_component *typed_component = (s_havok_component *)component;
        s_havok_array60 const *rigid_bodies = &typed_component->rigid_bodies;
        s_havok_component_rigid_body const *rigid_body = rigid_bodies->data;
        vector3f const *velocity = &rigid_body->linear_velocity;
        history->normal = *g_4687b0;
        short *material = &history->material;
        *material = g_47d8e0;
        history->unknown58 = NONE;
        long selected = NONE;
        long highest = NONE;
        history->unknown70 = 0.0f;
        bool flying = ((**(dword **)request >> 3) & 1) != 0;
        bool best_supported = false;
        bool best_flag = false;
        real best_height = -3.4028234663852886e+38f;
        real best_speed = -3.4028234663852886e+38f;
        real highest_z = -3.4028234663852886e+38f;
        long i = 0;
        while (i < *(long *)(component + 0x8c))
        {
            byte *contact = *(byte **)(component + 0x88) + i * 0x48;
            vector3f *normal = (vector3f *)(contact + 0x28);
            real speed = normal->k;
            speed *= velocity->k;
            real speed_j = normal->j * velocity->j;
            speed += speed_j;
            speed += velocity->i * normal->i;
            speed = 0.0f - speed;
            real approach = normal->k * ((vector3f *)(request + 0x28))->k;
            approach += normal->j * ((vector3f *)(request + 0x28))->j;
            approach += ((vector3f *)(request + 0x28))->i * normal->i;
            approach = 0.0f - approach * *(real *)(request + 0x34);
            bool flag = ((*(byte *)(contact + 0x44) >> 1) & 1) != 0;
            bool supported = (flying || (*(byte *)(contact + 0x44) & 4)) ? approach >= -0.001f : false;
            if (normal->k > highest_z)
            {
                highest = i;
                highest_z = normal->k;
            }
            if (*(long *)(contact + 0x14) != NONE || speed > 0.0f)
            {
                if ((supported
                        ? (flying || !(normal->j * velocity->j + normal->i * velocity->i > 0.5f))
                            && (!best_supported || speed > best_speed)
                        : flag
                            ? (best_flag ? normal->k > best_height : true)
                            : !best_supported && !best_flag && normal->k > best_height)
                    && (!supported || !(fabs(*(real *)(contact + 0x38)) < 0.0001f)))
                {
                    selected = i;
                    best_height = normal->k;
                    best_supported = supported;
                    best_speed = speed;
                    best_flag = flag;
                }
            }
            ++i;
        }
        if ((short)selected != NONE && best_supported)
        {
            byte *contact = *(byte **)(component + 0x88) + (short)selected * 0x48;
            vector3f normal = *(vector3f *)(contact + 0x28);
            function_1201a0(&normal, g_4687b0);
            function_1f1df0(history, *(long *)(request + 0x40), (short)selected, &normal);
        }
        else
        {
            vector3f normal;
            long surface;
            if (function_1f2250((vector3f *)history, request, velocity, moving, &normal, &surface,
                &history->unknown70, (long *)(out + 0xc)))
            {
                function_1f1df0(history, *(long *)(request + 0x40), highest, &normal);
                if ((short)selected != NONE)
                {
                    if (history->unknown70 > 0.0f)
                        *(dword *)(out + 4) |= 2;
                    if (!best_supported)
                        *(long *)(out + 8) = (short)selected;
                }
            }
            else
                *(dword *)(out + 4) |= 1;
        }
    }
    else
    {
        flags = *(dword *)(request + 0x18);
        bool airborne = (flags & 8) || (flags & 0x10);
        if ((flags & 2) || airborne)
        {
            history->normal = *g_4687b0;
            history->material = g_47d8e0;
            history->unknown58 = NONE;
            history->unknown70 = 0.0f;
            if (airborne)
                *(dword *)(out + 4) |= 1;
        }
    }
    if (!havok_component_any_rigid_body_active((s_havok_component *)component))
        *(dword *)(out + 4) &= ~1;
    if (*(long *)(request + 8) == NONE)
    {
        *(vector3f *)history = *g_4687a4;
        if (!(*(byte *)(out + 4) & 1) && *(long *)(out + 8) != NONE)
        {
            byte *contact = *(byte **)(component + 0x88) + *(long *)(out + 8) * 0x48;
            if (*(long *)(contact + 0x18) == *(long *)(request + 4) && *(long *)(request + 8) == NONE)
            {
                *(long *)out = *(long *)(request + 4);
                *(vector3f *)history = *g_4687a4;
            }
        }
    }
}
