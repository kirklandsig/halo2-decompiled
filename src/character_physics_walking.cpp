// @flags /O2 /arch:SSE /Gr
/* The physics of walking characters, bipeds and creatures alike: which contacts carry a character, how it
   moves along with a platform or another body it stands on, and its velocity, upright direction and ground
   surface in each tick. One query of an object's collision model with a sphere is here too. */

#include "character_physics_records.h"
#include "base_definitions.h"
#include "object_datum.h"
#include "globals.h"
#include "havok_components.h"
#include "real_math_types.h"
#include "normalize3d.h"
#include "vector_products.h"
#include "axis_rotation.h"
#include "data_array.h"
#include <math.h>
#include "object_carrier_list.h"
#include "object_tag_definitions.h"
#include "havok_bsp_surface_keys.h"
#include "point2f_normalize.h"
#include "vector2f_products.h"
#include "layout_checks.h"

#include "fullscreen_passes.h"
#include "game_time_and_random.h"
#include "matrix4x3.h"
#include "collision_bsp_queries.h"
#include "collision_bsp_shapes.h"
#include "havok_bsp_surface_shapes.h"
#include "havok_contact_properties.h"
#include "matrix_products.h"
#include "vehicles.h"
#include "render_light_setup.h"
#include "polygon_clip_and_projection.h"
#include "physics_globals.h"
#include "view_projection_and_weather.h"
#include "real_math_validity.h"
#include "vector_basis_and_quaternion.h"
#include "moving_platform_velocity.h"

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
struct s_bsp_index_list
{
    long field_0;
    long field_4[256];
};
struct s_bsp_sphere_hits
{
    s_bsp_index_list field_0;
    s_bsp_index_list field_404;
    s_bsp_index_list field_808;
    s_bsp_index_list field_c0c;
};
struct s_collision_bsp_feature_hits;
struct s_collision_bsp_geometry;

// Tests a sphere against each BSP of an object's collision model, in the frame of the node that the BSP hangs
// on, and adds shapes for the surfaces, edges and vertices it touches to the collection. True if there are
// any.
// @retail 0x1f0230
bool __stdcall collision_model_gather_sphere_hits(s_lookup *lookup, point3f const *point, real radius,
    real height, real thickness, s_collision_shape_buffer *collection)
{
    bool result = false;
    s_iterator iterator;
    collision_model_bsp_iterator_initialize((dword)lookup->tag_b, (s_mix_output *)&iterator,
        (s_mix_source *)lookup->tag_a, (signed char *)lookup->region_permutations);
    while (iterator.advance())
    {
        dword position = iterator.position;
        transform4x3f const *matrix = (transform4x3f const *)lookup->matrices_by_node + (position & 0xff);
        transform4x3f inverse;
        matrix4x3_invert(matrix, &inverse);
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
        s_bsp_sphere_hits hits;
        if (collision_bsp_sphere_gather_hits((s_bsp3d *)iterator.current, 0, NULL, &local, scale * radius, &hits))
        {
            collision_bsp_expand_sphere_hits((s_collision_bsp_feature_hits *)&hits, (s_collision_bsp_geometry *)iterator.current,
                matrix, height, thickness, lookup->handle, position, collection);
            result = true;
        }
    }
    return result;
}

#define PIN(x, lower, upper) ((x) < (lower) ? (lower) : ((x) > (upper) ? (upper) : (x)))

/* What a walking character keeps between ticks. point is not a place but the velocity of the platform that
   carries the character. walk_ticks counts the movement steps since the reset, up to 254, though it is
   declared as a bool. The support fields and matrix belong to the body the character stands on. */
struct s_shape_state
{
	point3f point;
	long last_input_tick;
	vector3f input;
	long support_component_index;
	long support_rigid_body_index;
	transform4x3f matrix;
	long unknown58;
	long support_object_index;
	short material;
	bool walk_ticks;
	byte unknown63;
	vector3f normal;
	real landing_speed;
};

transform4x3f *g_real_math_identity_matrix4x3 = (transform4x3f *)&g_matrix4x3_identity_transform;
extern short g_surface_material_none;

// Clears support and movement history and restores the default surface normal, material and transform.
// The volatile stores are written this way to match the original's code.
// @retail 0x1f03e0
void character_physics_reset_walker(s_shape_state *state)
{
	*(volatile long *)&state->last_input_tick = NONE;
	state->point = *(point3f *)g_real_math_zero_vector3d;
	state->walk_ticks = false;
	state->normal = *g_real_math_up3d;
	*(volatile short *)&state->material = g_surface_material_none;
	*(volatile long *)&state->unknown58 = NONE;
	state->support_object_index = NONE;
	state->support_component_index = NONE;
	state->support_rigid_body_index = NONE;
	state->landing_speed = 0.0f;
	state->matrix = *g_real_math_identity_matrix4x3;
}

/* the input of a movement step as the next function reads it: normal holds the movement controls */
struct s_shape_contact
{
	byte unknown00[0xdc];
	vector3f normal;
};

/* the result of a movement step as the next function writes it: side is the direction of the movement */
struct s_shape_side
{
	long unknown0;
	long side;
};

// Chooses the direction for the movement animation from the larger horizontal component of the controls:
// 2 right, 3 left, 4 forward or 5 back. Without any input the direction stays as it was.
// @retail 0x1f1930
void character_physics_select_step_direction(s_shape_side *side, s_shape_contact const *contact)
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

/* a contact of a havok component and the component itself, as the next function reads them */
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

// Saves the ground's normal and material. material_index is the index of a contact, or -1 for the default
// material. The union and the repeated test are written this way to match the original's code.
// @retail 0x1f1df0
void character_physics_set_ground_surface(s_shape_state *state, long component_index, long material_index, vector3f const *normal)
{
	union { short motion_sample; word ground_material_index; } contact_material;
	contact_material.motion_sample = 0;
	s_component *component = (s_component *)(g_havok_components->data + (component_index & 0xffff) * sizeof(s_component));

	state->normal = *normal;
	if (material_index != NONE)
		contact_material.motion_sample = component->materials[material_index].material;
	if (material_index == NONE)
		state->material = g_havok_default_material_index;
	else
		state->material = (short)contact_material.ground_material_index;
}

/* The input of a movement step (character_physics_initialize_movement_input and
   character_physics_set_walking_input fill it). flags: bit 0 the body's physics is active, bit 2 the
   character is in the air, bit 3 it slips, bit 4 it is stunned. transform is the place of the supporting body
   in the last tick, normal the ground's, velocity the character's current one and input the velocity it wants
   in its own axes. damping is the part of the recovery from the stun that is left. */
struct s_shape_carrier_contact
{
	byte unknown00[8];
	s_biped_movement const *settings;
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
	byte has_external_force;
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
CHECK_OFFSET(s_shape_carrier_contact, normal, 0x8c);
CHECK_OFFSET(s_shape_carrier_contact, point, 0xe8);
CHECK_OFFSET(s_shape_carrier_contact, up, 0x100);
CHECK_OFFSET(s_shape_carrier_contact, input, 0x138);
CHECK_OFFSET(s_shape_carrier_contact, direct_acceleration, 0x148);

/* the start of s_shape_state as the platform code uses it */
struct s_shape_carrier_state
{
	vector3f previous_velocity;
	byte unknown0c[0x24 - 0xc];
	transform4x3f matrix;
};

/* The result of a movement step. flags: bit 0 the character slips, bit 3 it moves with a platform.
   carrier_velocity is the velocity of what the character stands on. */
struct s_shape_carrier_output
{
	dword flags;
	byte unknown04[0xc - 0x4];
	vector3f velocity;
	byte unknown18[0x30 - 0x18];
	matrix3x3 rotation;
	byte unknown54[0x64 - 0x54];
	vector3f carrier_velocity;
};

// Samples the velocity, its change since the last tick and the rotation of the moving platform that carries
// the character, at the character's position. False if nothing in g_object_carrier_list carries it.
// @retail 0x1f1e50
bool character_physics_sample_platform_motion(s_shape_carrier_state *state, s_shape_carrier_contact const *contact,
	vector3f *velocity, vector3f *delta_velocity, matrix3x3 *rotation)
{
	bool result = false;
	long object_index = contact->object_index;
	if (object_index != NONE)
	{
		s_object_carrier_list_state *objects = g_object_carrier_list;
		for (long i = 0; i < objects->object_count; i++)
		{
			if (objects->object_indices[i] == object_index)
			{
				struct s_carrier_header { byte unknown00[8]; byte *object; };
				byte *object = ((s_carrier_header *)g_object_headers->data)[object_index & 0xffff].object;
				result = havok_component_sample_point_motion(((s_object_common_datum *)object)->havok_component_index, &state->previous_velocity,
					&contact->point, &contact->transform, &state->matrix, velocity, delta_velocity, rotation);
				break;
			}
		}
	}
	return result;
}

/* a contact of a havok component as the next function reads it */
struct s_shape_ground
{
	byte unknown00[0x1c];
	point3f point;
	byte unknown28[0x34 - 0x28];
	real height;
};

// The bottom sphere has radius height and rests on base. A contact may lie 0.1 inside or 0.2 outside.
// With moving set, advance the contact one tick along velocity and allow 0.25 inside. In the air
// (stepping), allow only 0.1 outside. For negligible radii, test ground->height in [-0.1, 0.0328].
// @retail 0x1f2e60
bool character_physics_is_contact_reachable(s_shape_ground const *ground, bool moving, vector3f const *velocity, point3f const *base, bool stepping, real height)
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
			real rate = g_game_time_globals->rate;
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

// Below the bottom sphere's center, pick the reachable contact whose normal best matches the ground
// within 30 degrees. Record its support body if present. Return motion only if the support component
// matches the previous one and the vehicle parking brake, if any, is not fully on.
// @retail 0x1f1ee0
bool character_physics_track_support_body(s_shape_carrier_contact const *contact, s_shape_state *state,
    vector3f *velocity, matrix3x3 *rotation)
{
    bool result = false;
    s_biped_movement_input const *data = (s_biped_movement_input const *)contact;
    byte *components = g_havok_components->data;
    s_havok_component *component = (s_havok_component *)(components + (data->component_index & 0xffff) * 0xa0);
    real top = contact->point.z + data->definition->radius;
    long count = component->contacts.size;
    long best = NONE;
    real best_dot = -3.402823466e38f;
    for (long i = 0; i < count; i++)
    {
        s_havok_component_element48 *entry = (s_havok_component_element48 *)((byte *)component->contacts.data + i * 0x48);
        if (top - 0.001f > entry->position.z &&
            character_physics_is_contact_reachable((s_shape_ground *)entry, false, NULL, &data->position,
                ((data->flags >> 2) & 1) != 0, data->definition->radius))
        {
            vector3f const *up = &data->support_normal;
            vector3f *normal = &entry->normal;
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
        s_havok_component_element48 *entry = (s_havok_component_element48 *)((byte *)component->contacts.data + best * 0x48);
        long component_index = entry->component_b;
        if (component_index != NONE)
        {
            s_havok_component *other = (s_havok_component *)(components + (component_index & 0xffff) * 0xa0);
            transform4x3f matrix;
            other->rigid_body_matrix_get(entry->signed_rigid_body_index_b, &matrix);
            if (component_index == data->support_component_index)
            {
                long object_index = entry->object_index_b;
                struct s_contact_object_header { byte unknown0[3]; byte type; byte unknown4[8]; };
                s_contact_object_header *headers = (s_contact_object_header *)g_object_headers->data;
                if (object_index == NONE || !( (1 << headers[object_index & 0xffff].type) & 2) || vehicle_get_parking_brake_strength(object_index) != 1.0f)
                {
                    transform4x3f inverse;
                    transform4x3f relative;
                    matrix4x3_invert(&matrix, &inverse);
                    matrix4x3_concatenate(&contact->transform, &inverse, &relative);
                    havok_component_rigid_body_point_velocity_get(velocity, entry->signed_rigid_body_index_b, other, &contact->point);
                    matrix4x3_invert(&relative, &relative);
                    *rotation = relative.rotation;
                    result = true;
                }
            }
            state->matrix = matrix;
            state->support_component_index = component_index;
            state->support_object_index = entry->object_index_b;
            state->support_rigid_body_index = entry->signed_rigid_body_index_b;
        }
    }
    return result;
}

PRIVATE inline void contact_cross(vector3f const *a, vector3f const *b, vector3f *out)
{
    out->i = a->j * b->k - a->k * b->j;
    out->j = a->k * b->i - a->i * b->k;
    out->k = a->i * b->j - a->j * b->i;
}

// One contact supplies its normal. For two, use the first normal or the normalized sum, whichever
// opposes desired more. Three give the world up vector. A reachable overhang changes the result
// for two or three contacts by constraining it to the overhang's plane.
// request is cast at each use: with a typed local the original compiler makes other code.
// @retail 0x1f2a80
void character_physics_compute_support_normal(byte const *request, bool moving,
    vector3f const *desired, long const *indices, long count, vector3f *out, vector3f const *velocity)
{
    real lowest = 0.0f;
    long selected = NONE;
    s_havok_component *component = (s_havok_component *)(g_havok_components->data +
        (((s_biped_physics_input const *)request)->havok_component_index & 0xffff) * 0xa0);
    for (long i = 0; i < count; i++)
    {
        s_havok_component_element48 *entry = (s_havok_component_element48 *)((byte *)component->contacts.data + indices[i] * 0x48);
        if (lowest > entry->normal.k && entry->normal.k > -0.999f &&
            character_physics_is_contact_reachable((s_shape_ground *)entry, moving, velocity,
                &((s_biped_physics_input const *)request)->body_position,
                ((((s_biped_physics_input const *)request)->flags >> 1) & 1) != 0,
                ((s_biped_physics_input const *)request)->settings->radius))
        {
            lowest = entry->normal.k;
            selected = i;
        }
    }
    *out = *g_real_math_up3d;
    switch (count)
    {
    case 1:
        *out = ((s_havok_component_element48 *)((byte *)component->contacts.data + indices[0] * 0x48))->normal;
        break;
    case 2:
        {
            vector3f const *a = &((s_havok_component_element48 *)((byte *)component->contacts.data + indices[0] * 0x48))->normal;
            vector3f const *b = &((s_havok_component_element48 *)((byte *)component->contacts.data + indices[1] * 0x48))->normal;
            if (selected != NONE)
            {
                vector3f const *normal = &((s_havok_component_element48 *)((byte *)component->contacts.data + indices[selected] * 0x48))->normal;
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
                vector3f_normalize_get_length(&average);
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
            vector3f const *normal = &((s_havok_component_element48 *)((byte *)component->contacts.data + indices[selected] * 0x48))->normal;
            real vertical = normal->k;
            vector3f_add_scaled(g_real_math_up3d, normal, -vertical, out);
        }
        else
            *out = *g_real_math_up3d;
        break;
    }
    vector3f_normalize_or_default(out, g_real_math_up3d);
}

/* movement flag bit 3: the character turns its up vector to the surface it stands on */
PRIVATE __forceinline byte character_physics_can_follow_surfaces(dword movement_flags)
{
	return (movement_flags >> 3) & 1;
}

PRIVATE inline real shape_dot(vector3f const &a, vector3f const &b);

/* Gets the axis of the turn from the old up vector to the normal; false if the two already agree. For
   opposite vectors the axis is the old up vector itself. */
PRIVATE __forceinline bool contact_prepare_turn(vector3f const *old_up, vector3f const *normal,
    vector3f *up, vector3f *axis)
{
    *up = *normal;
    contact_cross(old_up, up, axis);
    if (vector3f_normalize_get_length(axis) == 0.0f)
    {
        if (shape_dot(*old_up, *up) > 0.0f)
            return false;
        *axis = *old_up;
    }
    return true;
}

/* Projects forward onto the surface. If that fails, projects the negative up vector instead.
   Returns false if neither projection gives a direction. */
PRIVATE __forceinline bool contact_project_forward(s_shape_carrier_contact const *state,
    vector3f const *normal, vector3f *forward)
{
    vector3f side;
    contact_cross(&state->forward, normal, &side);
    contact_cross(normal, &side, forward);
    if (vector3f_normalize_get_length(forward) != 0.0f)
        return true;
    contact_cross(normal, &state->up, &side);
    contact_cross(normal, &side, forward);
    return vector3f_normalize_get_length(forward) != 0.0f;
}

/* turns the up vector toward the normal by at most 300 degrees (5.236 radians) a second */
PRIVATE __forceinline void contact_limit_up(s_shape_carrier_contact const *state, vector3f const *normal,
    vector3f *up)
{
    vector3f const *old_up = &state->up;
    vector3f axis;
    if (contact_prepare_turn(old_up, normal, up, &axis))
    {
        vector3f limited = *old_up;
        real angle = g_game_time_globals->rate * 5.235987663269043f;
        vector3d_rotate_about_axis(&limited, &axis, (real)sin(angle), (real)cos(angle));
        vector3f cross;
        contact_cross(&limited, up, &cross);
        if (dot3f(&cross, &axis) > 0.0f)
            *up = limited;
    }
}

// Keeps the character upright, or turns it gradually toward the ground's normal if it can follow surfaces,
// and makes its forward vector fit.
// @retail 0x1f1460
void character_physics_orient_walker(s_shape_state const *ground, vector3f *up_result, vector3f *forward_result,
    s_shape_carrier_contact const *state)
{
    byte *settings = (byte *)state->settings;
    if (character_physics_can_follow_surfaces(*(dword *)settings))
    {
        vector3f up;
        contact_limit_up(state, &ground->normal, &up);
        vector3f forward;
        if (!contact_project_forward(state, &up, &forward))
        {
            up = *g_real_math_up3d;
            forward = *g_real_math_forward3d;
        }
        *forward_result = forward;
        *up_result = up;
    }
    else
    {
        *forward_result = state->forward;
        *up_result = *g_real_math_up3d;
        forward_result->k = 0.0f;
        if (vector3f_normalize_get_length(forward_result) == 0.0f)
            *forward_result = *g_real_math_forward3d;
    }
}

struct s_physics_globals;
/* see the end of character_physics_compute_walking_velocity */
real g_character_walking_accel_margin = 0.5f;

/* the dot product; the parentheses are written this way to match the original's code */
PRIVATE inline real shape_dot(vector3f const &a, vector3f const &b)
{
    return (a.k * b.k + a.j * b.j) + a.i * b.i;
}

PRIVATE __forceinline void vector3f_cross_product(vector3f const *a, vector3f const *b, vector3f *out)
{
    real cross_i = a->j * b->k - a->k * b->j;
    real cross_j = a->k * b->i - a->i * b->k;
    real cross_k = a->i * b->j - a->j * b->i;
    out->i = cross_i;
    out->j = cross_j;
    out->k = cross_k;
}

// Computes the velocity for the next tick. current is the velocity relative to what the character stands on,
// and flying tells that the character can follow surfaces. The single-use locals and the order of the flag
// reads are written this way to match the original's code.
// @retail 0x1f0870
void character_physics_compute_walking_velocity(s_shape_state *history, vector3f const *current, s_shape_carrier_contact const *state, s_shape_carrier_output *out)
{
    bool flying = character_physics_can_follow_surfaces(state->settings->flags) != 0;
    bool direct = ((state->flags >> 2) & 1) != 0;
    bool damping = ((state->flags >> 4) & 1) != 0;
    bool gravity = ((state->flags >> 3) & 1) != 0;
    if (!(state->flags & 1))
    {
        /* without active physics the character moves exactly as the input says */
        vector3f left;
        contact_cross(&state->up, &state->facing, &left);
        vector3f scaled;
        real speed = state->speed;
        vector3f_scale(&state->input, speed, &scaled);
        vector3f_scale(&state->facing, scaled.i, &out->velocity);
        vector3f_add_scaled(&out->velocity, &left, scaled.j, &out->velocity);
        vector3f_add_scaled(&out->velocity, &state->up, scaled.k, &out->velocity);
        gravity = false;
    }
    else if (direct)
    {
        /* in the air: a limited change of the horizontal velocity, and gravity */
        point2f rotated;
        rotated.x = state->facing.i * state->input.i - state->facing.j * state->input.j;
        rotated.y = state->facing.j * state->input.i + state->facing.i * state->input.j;
        real speed = state->speed;
        planar_scale(&rotated, speed, &rotated);
        point2f delta;
        delta.x = rotated.x - current->i;
        delta.y = rotated.y - current->j;
        point2f direction = delta;
        real step = state->direct_acceleration * component_time_step();
        point2f limited;
        real length = normalize2d(&direction);
        if (length > step)
            planar_scale(&direction, step, &limited);
        else
            limited = delta;
        out->velocity.i = current->i + limited.x;
        out->velocity.j = current->j + limited.y;
        out->velocity.k = current->k - state->gravity * component_time_step();
    }
    else
    {
        /* on the ground: the input is laid along the surface, and the slope changes the speed */
        real magnitude = magnitude3d(&state->input);
        vector3f desired;
        if (flying)
        {
            vector3f left;
            vector3f forward = state->basis;
            contact_cross(&state->normal, &forward, &left);
            if (vector3f_normalize_get_length(&left) == 0.0f)
            {
                contact_cross(&state->normal, g_real_math_up3d, &left);
                if (vector3f_normalize_get_length(&left) == 0.0f)
                {
                    contact_cross(&state->normal, g_real_math_forward3d, &left);
                    vector3f_normalize_get_length(&left);
                }
            }
            contact_cross(&left, &state->normal, &forward);
            vector3f_normalize_get_length(&forward);
            desired.i = state->input.j * left.i + forward.i * state->input.i;
            desired.j = state->input.j * left.j + forward.j * state->input.i;
            desired.k = state->input.j * left.k + forward.k * state->input.i + state->input.k;
            vector3f_normalize_get_length(&desired);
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
                vector3f const *basis = &state->basis;
                contact_cross(g_real_math_up3d, basis, &left);
                vector3f_normalize_get_length(&left);
                vector3f_add_scaled(&forward, &state->normal, 0.0f - dot3f(&forward, &state->normal), &forward);
                vector3f_add_scaled(&left, &state->normal, 0.0f - dot3f(&left, &state->normal), &left);
                desired.i = state->input.j * left.i + forward.i * state->input.i;
                desired.j = state->input.j * left.j + forward.j * state->input.i;
                desired.k = (state->input.j * left.k + forward.k * state->input.i + state->input.k) * 5.0f;
            }
            vector3f_normalize_get_length(&desired);
            /* The original compares with the downhill falloff angle twice, so the second arm is never taken
               and the full downhill scale starts at the falloff angle. */
            if (state->settings->ground_physics.negative_sine_downhill_falloff_angle >= desired.k)
                magnitude *= state->settings->ground_physics.downhill_velocity_scale;
            else if (state->settings->ground_physics.negative_sine_downhill_falloff_angle > desired.k)
                magnitude *= 1.0f +
                    (state->settings->ground_physics.downhill_velocity_scale - 1.0f) *
                    (desired.k - state->settings->ground_physics.negative_sine_downhill_falloff_angle) /
                    (state->settings->ground_physics.negative_sine_downhill_cutoff_angle -
                     state->settings->ground_physics.negative_sine_downhill_falloff_angle);
            else if (desired.k >= state->settings->ground_physics.sine_uphill_cutoff_angle)
                magnitude *= state->settings->ground_physics.uphill_velocity_scale;
            else if (desired.k > state->settings->ground_physics.sine_uphill_falloff_angle)
                magnitude *= 1.0f +
                    (desired.k - state->settings->ground_physics.sine_uphill_falloff_angle) *
                    (state->settings->ground_physics.uphill_velocity_scale - 1.0f) /
                    (state->settings->ground_physics.sine_uphill_cutoff_angle -
                     state->settings->ground_physics.sine_uphill_falloff_angle);
        }
        magnitude = state->speed * magnitude;
        vector3f delta;
        vector3f_scale(&desired, magnitude, &delta);
        delta.i -= current->i;
        delta.j -= current->j;
        delta.k -= current->k;
        vector3f direction = delta;
        real step = state->acceleration * component_time_step();
        real length = vector3f_normalize_get_length(&direction);
        bool limited_step = length > step;
        vector3f limited;
        if (limited_step)
            vector3f_scale(&direction, step, &limited);
        else
            limited = delta;
        if (!limited_step || flying)
            gravity = false;
        /* presses the character against the ground, unless an outside force acts on it or a script has
           switched this off for a time (ground_adhesion_resume_time of the physics globals) */
        if (!state->has_external_force && *(long *)((byte *)g_physics_globals + 0x18) - g_game_time_globals->game_time <= 0)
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
        vector3f_add(current, &limited, &out->velocity);
    }
    /* On consecutive grounded ticks without player movement settings (bit 2), limit the change
       in relative velocity to the length of the input change plus carrier velocity, taken as a
       vector sum, plus g_character_walking_accel_margin. */
    if (!(bool)((state->settings->flags >> 2) & 1) && !(state->flags & 4))
    {
        if (history->last_input_tick != NONE && game_time_clock_tick_count() - 1 == history->last_input_tick)
        {
            vector3f const *previous = &history->input;
            vector3f difference;
            vector3d_from_points3d((point3f const *)previous, (point3f const *)&state->input, &difference);
            vector3f change;
            vector3f_add(&out->carrier_velocity, &difference, &change);
            real maximum = magnitude3d(&change) + g_character_walking_accel_margin;
            vector3f offset;
            vector3d_from_points3d((point3f const *)&out->carrier_velocity, (point3f const *)&state->velocity, &offset);
            vector3f relative;
            vector3d_from_points3d((point3f const *)&offset, (point3f const *)&out->velocity, &relative);
            vector3f_limit_length(&relative, maximum);
            vector3f_add(&relative, &offset, &out->velocity);
        }
        history->input = state->input;
        history->last_input_tick = game_time_clock_tick_count();
    }
    if (gravity)
        out->flags |= 1;
    else
        out->flags &= ~1;
}

/* the vector turned by the matrix; the sums are written this way to match the original's code */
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

/* Computes velocity relative to the platform or support body, restores its velocity and rotates the
   character's forward and up vectors with it. A nonzero surface_velocity_mode on the first rigid body
   supplies the reference velocity instead and skips the turn.
   out is cast at each use: with a typed local the original compiler makes other code. */
// @retail 0x1f0450
void __stdcall character_physics_step_walker(s_shape_state *history, byte *out, s_shape_carrier_contact const *contact)
{
    s_biped_movement_input const *data = (s_biped_movement_input const *)contact;
    vector3f current = data->ground_velocity;
    s_havok_component *component = (s_havok_component *)(g_havok_components->data + (data->component_index & 0xffff) * 0xa0);
    history->support_component_index = NONE;
    history->support_object_index = NONE;
    history->support_rigid_body_index = NONE;
    matrix3x3 rotation = *(matrix3x3 *)((byte *)g_real_math_identity_matrix4x3 + 4);
    vector3f velocity = *g_real_math_zero_vector3d;
    vector3f carrier_velocity, delta_velocity;
    bool override_velocity = component->rigid_bodies.data->surface_velocity_mode != 0;
    bool carrier = character_physics_sample_platform_motion((s_shape_carrier_state *)history, contact, &carrier_velocity, &delta_velocity, &rotation);
    bool support;
    if (!carrier && character_physics_track_support_body(contact, history, &velocity, &rotation))
        support = true;
    else
    {
        support = false;
        if (carrier)
        {
            velocity = carrier_velocity;
            ((s_biped_physics_move *)out)->flags |= 8;
            ((s_biped_physics_move *)out)->rotation = rotation;
        }
    }
    if (override_velocity)
    {
        vector3f const *velocity_source = (vector3f const *)&component->rigid_bodies.data->conveyor_motion;
        real_point3d_set((point3f *)&((s_biped_physics_move *)out)->ground_velocity,
            velocity_source->i, velocity_source->j, velocity_source->k);
        current.i -= ((s_biped_physics_move *)out)->ground_velocity.i;
        current.j -= ((s_biped_physics_move *)out)->ground_velocity.j;
        current.k -= ((s_biped_physics_move *)out)->ground_velocity.k;
    }
    else if (support || carrier)
    {
        current.i -= velocity.i;
        current.j -= velocity.j;
        current.k -= velocity.k;
        ((s_biped_physics_move *)out)->ground_velocity = velocity;
        ((s_biped_physics_move *)out)->rotation = rotation;
        if (carrier && *(byte *)((byte *)history + 0x62) > 1)
        {
            current.i += delta_velocity.i;
            current.j += delta_velocity.j;
            current.k += delta_velocity.k;
        }
    }
    character_physics_compute_walking_velocity(history, &current, contact, (s_shape_carrier_output *)out);
    if (override_velocity)
    {
        vector3f_add(&((s_biped_physics_move *)out)->velocity, &((s_biped_physics_move *)out)->ground_velocity,
            &((s_biped_physics_move *)out)->velocity);
    }
    else if (support || carrier)
    {
        vector3f_add(&velocity, &((s_biped_physics_move *)out)->velocity, &((s_biped_physics_move *)out)->velocity);
        vector3f_rotate_into_axes(&rotation, &((s_biped_physics_move *)out)->forward, &((s_biped_physics_move *)out)->forward);
        shape_rotate_vector(&rotation, &((s_biped_physics_move *)out)->up, &((s_biped_physics_move *)out)->up);
    }
    long count = *(byte *)((byte *)history + 0x62) + 1;
    *(byte *)((byte *)history + 0x62) = (byte)(count > 0xfe ? 0xfe : count);
}

/* the order of the sum is written this way to match the original's code */
PRIVATE __forceinline real projection_sum(real i, real j, real k)
{
    return (j + i) + k;
}

/* how fast the velocity moves against the contact's normal */
PRIVATE __forceinline real approach_speed(s_havok_component_element48 const *contact, vector3f const *velocity)
{
    return 0.0f - shape_dot(contact->normal, *velocity);
}

PRIVATE __forceinline real contact_dot(vector3f const *a, vector3f const *b)
{
    real i = a->i * b->i;
    real j = a->j * b->j;
    real k = a->k * b->k;
    return projection_sum(i, j, k);
}

/* the desired direction less amount times the normal; amount is their dot product */
PRIVATE __forceinline void project_on_plane(vector3f const *desired, vector3f const *normal,
    real amount, vector3f *direction)
{
    vector3f along;
    vector3f_scale(normal, amount, &along);
    vector3d_from_points3d((point3f const *)&along, (point3f const *)desired, direction);
}

/* the part of the desired direction along the crease between two planes, given by their normals */
PRIVATE __forceinline void project_on_tangent(vector3f const *desired, vector3f const *a,
    vector3f const *b, vector3f *direction)
{
    vector3f tangent;
    vector3f_cross_product(a, b, &tangent);
    normalize3d(&tangent);
    vector3f_scale(&tangent, contact_dot(&tangent, desired), direction);
}

/* normalizes a vector and gives its old length; one shorter than 0.0001 stays as it is and gives 0 */
PRIVATE inline real contact_normalize(vector3f *vector)
{
    real length = (real)sqrt(contact_dot(vector, vector));
    if (fabs(length) < 0.0001f)
        return 0.0f;
    vector3f_scale(vector, 1.0f / length, vector);
    return length;
}

/* Finds up to three contacts opposing motion, first along the search direction, then along a plane
   and then a crease. Stores their combined normal in out and the last index in surface. Returns true
   if there is support and the slope is walkable.
   request is cast at each use: with a typed local the original compiler makes other code. */
// @retail 0x1f2250
bool character_physics_find_walkable_support(byte const *request, vector3f const *velocity, vector3f const *input,
    bool moving, vector3f *out, long *surface, real *speed, long *object_index)
{
    s_havok_component *component = havok_component_get(((s_biped_physics_input const *)request)->havok_component_index);
    /* The caller passes s_shape_state as velocity. It starts with platform velocity and holds
       the previous ground normal at +0x64. Bit 1 of s_character_physics_update_input_datum_a
       means the character is airborne. */
    vector3f relative = *input;
    *speed = 0.0f;
    *out = *g_real_math_up3d;
    *surface = NONE;
    long count = 0;
    *object_index = NONE;
    long indices[3];
    if (!moving)
    {
        if (((s_biped_physics_input const *)request)->support_object_index != NONE)
        {
            vector3f object_velocity;
            if (platform_get_velocity(((s_biped_physics_input const *)request)->support_object_index, &object_velocity))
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
    /* presses against the component that supported the character in the last step, while it has a contact
       there that is not too steep */
    if (((s_biped_physics_input const *)request)->support_component_index != NONE)
    {
        for (long i = 0; i < component->contacts.size; ++i)
        {
            s_havok_component_element48 *contact = &component->contacts.data[i];
            if (((s_biped_physics_input const *)request)->support_component_index == contact->component_b &&
                contact->normal.k > (*(s_biped_movement const *const *)request)->ground_physics.cosine_maximum_slope_angle &&
                character_physics_is_contact_reachable((s_shape_ground const *)contact, moving, velocity,
                    &((s_biped_physics_input const *)request)->body_position,
                    (((((s_biped_physics_input const *)request)->flags >> 1) & 1) != 0),
                    ((s_biped_physics_input const *)request)->settings->radius))
            {
                vector3f_scale(&contact->normal, -1.0f, &desired);
                break;
            }
        }
    }
    if (character_physics_can_follow_surfaces((*(s_biped_movement const *const *)request)->flags))
    {
        if (((((s_biped_physics_input const *)request)->flags & 2) != 0))
            {
                vector3d_from_points3d((point3f const *)((byte const *)velocity + 0x64), (point3f const *)&desired, &desired);
            }
    }
    else
    {
        if (!((((s_biped_physics_input const *)request)->flags & 2) != 0))
        {
            if (((s_biped_physics_input const *)request)->carrier_object_index ==
                ((s_biped_physics_input const *)request)->support_object_index)
                desired = *g_real_math_down3d;
            else if (desired.k < 0.0f)
                desired.k *= 30.0f;
        }
        if (((((s_biped_physics_input const *)request)->flags & 2) != 0))
            {
                vector3d_from_points3d((point3f const *)((byte const *)velocity + 0x64), (point3f const *)&desired, &desired);
            }
        else if (length_sq3f(&((s_biped_physics_input const *)request)->control) == 0.0f)
            desired = *g_real_math_down3d;
    }
    if (contact_normalize(&desired) != 0.0f)
    {
        vector3f direction = desired;
        for (long iteration = 0; iteration < 3; ++iteration)
        {
            real minimum = 3.4028234663852886e+38f;
            long selected = NONE;
            for (long i = 0; i < component->contacts.size; ++i)
            {
                s_havok_component_element48 *candidate = &component->contacts.data[i];
                if (character_physics_is_contact_reachable((s_shape_ground const *)candidate, moving, velocity,
                    &((s_biped_physics_input const *)request)->body_position,
                    (((((s_biped_physics_input const *)request)->flags >> 1) & 1) != 0),
                    ((s_biped_physics_input const *)request)->settings->radius) &&
                    (!((((s_biped_physics_input const *)request)->flags & 2) != 0) ||
                    ((s_biped_physics_input const *)request)->support_component_index == NONE ||
                    ((s_biped_physics_input const *)request)->support_component_index == candidate->component_b))
                {
                    vector3f const *candidate_normal = &candidate->normal;
                    real dot = contact_dot(candidate_normal, &direction);
                    if (dot < -0.025f && dot < minimum)
                    {
                        minimum = dot;
                        selected = i;
                    }
                }
            }
            if (selected == NONE)
            {
                if (count || !(character_physics_can_follow_surfaces((*(s_biped_movement const *const *)request)->flags)) || !component->contacts.size)
                    break;
                /* A surface follower can start with the first contact even if none passed the tests. */
                s_havok_component_element48 *first = component->contacts.data;
                minimum = -1.0f;
                selected = 0;
                vector3f_scale(&first->normal, minimum, &desired);
                direction = desired;
            }
            s_havok_component_element48 *contact = &component->contacts.data[selected];
            *surface = selected;
            indices[count++] = selected;
            switch (count)
            {
            case 1:
            {
                project_on_plane(&desired, &contact->normal, minimum, &direction);
                break;
            }
            case 2:
            {
                project_on_tangent(&desired, &component->contacts.data[indices[0]].normal,
                    &component->contacts.data[indices[1]].normal, &direction);
                break;
            }
            }
        }
        character_physics_compute_support_normal(request, moving, &desired, indices, count, out, velocity);
    }
    /* In the air, record the greatest approach speed at a reachable contact below the sphere center.
       The object search includes all contacts and prefers bipeds. */
    bool stepping = ((((s_biped_physics_input const *)request)->flags >> 1) & 1) != 0;
    real height = ((s_biped_physics_input const *)request)->body_position.z +
        ((s_biped_physics_input const *)request)->settings->radius;
    for (long i = 0; i < component->contacts.size; ++i)
    {
        s_havok_component_element48 *contact = &component->contacts.data[i];
        if (character_physics_is_contact_reachable((s_shape_ground const *)contact, moving, velocity,
            &((s_biped_physics_input const *)request)->body_position,
            (((((s_biped_physics_input const *)request)->flags >> 1) & 1) != 0),
            ((s_biped_physics_input const *)request)->settings->radius))
        {
            real projection = approach_speed(contact, &relative);
            if (stepping && height - 0.001f > contact->position.z && projection > *speed)
                *speed = projection;
        }
        long object = contact->object_index_b;
        if (object != NONE && (*object_index == NONE || ((1 << g_object_headers->data[(object & 0xffff) * 12 + 3]) & 1)))
            *object_index = object;
    }
    return count && out->k > (*(s_biped_movement const *const *)request)->ground_physics.cosine_maximum_slope_angle;
}

/* Updates the ground normal and material after physics. In s_biped_physics_result, bit 0 means
   no ground and bit 1 marks a landing. An inactive component always clears bit 0.
   The staged sums and named pointers match the original's code. */
// @retail 0x1f19c0
void character_physics_update_ground_contact(byte const *request, s_shape_state *history, byte *out)
{
    s_biped_physics_result *result = (s_biped_physics_result *)out;
    s_biped_physics_input const *test = (s_biped_physics_input const *)request;
    s_havok_component *component = (s_havok_component *)(g_havok_components->data + (test->havok_component_index & 0xffff) * 0xa0);
    dword flags = test->flags;
    /* Skip the search for bit 2, a resting body on the ground, or a jump (bit 3 just after
       takeoff or bit 4 on the jump tick). Airborne and jumping characters still clear the surface. */
    bool preserve = (flags & 4) || ((flags & 1) && !(flags & 2)) || (flags & 0x18);
    real movement = (real)sqrt(history->point.x * history->point.x + history->point.y * history->point.y + history->point.z * history->point.z);
    bool moving = movement != 0.0f;
    result->flags &= ~1;
    if (!preserve)
    {
        s_havok_component *typed_component = (s_havok_component *)component;
        s_havok_array60 const *rigid_bodies = &typed_component->rigid_bodies;
        s_havok_component_rigid_body const *rigid_body = rigid_bodies->data;
        vector3f const *velocity = &rigid_body->linear_velocity;
        history->normal = *g_real_math_up3d;
        short *material = &history->material;
        *material = g_surface_material_none;
        history->unknown58 = NONE;
        long selected = NONE;
        long highest = NONE;
        history->landing_speed = 0.0f;
        bool flying = ((**(dword **)request >> 3) & 1) != 0;
        bool best_supported = false;
        bool best_flag = false;
        real best_height = -3.4028234663852886e+38f;
        real best_speed = -3.4028234663852886e+38f;
        real highest_z = -3.4028234663852886e+38f;
        long i = 0;
        while (i < component->contacts.size)
        {
            s_havok_component_element48 *contact = &component->contacts.data[i];
            vector3f *normal = &contact->normal;
            real speed = normal->k;
            speed *= velocity->k;
            real speed_j = normal->j * velocity->j;
            speed += speed_j;
            speed += velocity->i * normal->i;
            speed = 0.0f - speed;
            real approach = normal->k * test->facing.k;
            approach += normal->j * test->facing.j;
            approach += test->facing.i * normal->i;
            approach = 0.0f - approach * test->control.i;
            /* Surface followers and contacts with surface bit 2 can provide direct support if
               the forward control does not pull away. Prefer faster approaches among those that
               pass the impulse and motion tests. A contact with bit 1 can override that choice. */
            bool flag = ((contact->surface_flags >> 1) & 1) != 0;
            bool supported = (flying || (contact->surface_flags & 4)) ? approach >= -0.001f : false;
            if (normal->k > highest_z)
            {
                highest = i;
                highest_z = normal->k;
            }
            if (contact->component_b != NONE || speed > 0.0f)
            {
                if ((supported
                        ? (flying || !(normal->j * velocity->j + normal->i * velocity->i > 0.5f))
                            && (!best_supported || speed > best_speed)
                        : flag
                            ? (best_flag ? normal->k > best_height : true)
                            : !best_supported && !best_flag && normal->k > best_height)
                    && (!supported || !(fabs(contact->impulse) < 0.0001f)))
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
            s_havok_component_element48 *contact = &component->contacts.data[(short)selected];
            vector3f normal = contact->normal;
            vector3f_normalize_or_default(&normal, g_real_math_up3d);
            character_physics_set_ground_surface(history, test->havok_component_index, (short)selected, &normal);
        }
        else
        {
            vector3f normal;
            long surface;
            if (character_physics_find_walkable_support(request, (vector3f *)history, velocity, moving, &normal, &surface,
                &history->landing_speed, &result->supporting_object_index))
            {
                /* Use the combined normal but take the material from the most upward-facing contact. */
                character_physics_set_ground_surface(history, test->havok_component_index, highest, &normal);
                if ((short)selected != NONE)
                {
                    if (history->landing_speed > 0.0f)
                        result->flags |= 2;
                    if (!best_supported)
                        result->contact_index = (short)selected;
                }
            }
            else
                result->flags |= 1;
        }
    }
    else
    {
        flags = test->flags;
        bool airborne = (flags & 8) || (flags & 0x10);
        if ((flags & 2) || airborne)
        {
            history->normal = *g_real_math_up3d;
            history->material = g_surface_material_none;
            history->unknown58 = NONE;
            history->landing_speed = 0.0f;
            if (airborne)
                result->flags |= 1;
        }
    }
    if (!havok_component_any_rigid_body_active((s_havok_component *)component))
        result->flags &= ~1;
    if (test->carrier_object_index == NONE)
    {
        *(vector3f *)history = *g_real_math_zero_vector3d;
        if (!(result->low_flags & 1) && result->contact_index != NONE)
        {
            s_havok_component_element48 *contact = &component->contacts.data[result->contact_index];
            if (contact->object_index_b == test->support_object_index && test->carrier_object_index == NONE)
            {
                result->object_index = test->support_object_index;
                *(vector3f *)history = *g_real_math_zero_vector3d;
            }
        }
    }
}
