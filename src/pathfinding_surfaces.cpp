// @flags /O2 /arch:SSE /Gr
/* PATHFINDING_SURFACES.CPP: lookups in the structure's 2d trees and surfaces, and
   the surface a contact lies on */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "pathfinding_surfaces.h"
#include <math.h>
#include "slot_handler.h"
#include "normalize3d.h"
#include "vector_products.h"

void rotate_direction(vector3f *vector, vector3f const *axis, real sine, real cosine); /* src/biped_lunge_and_ragdoll.cpp */
void axes_from_forward_and_up(vector3f const *in, vector3f const *up, vector3f *forward, vector3f *left, vector3f *out);

struct s_motion_adjustment
{
	byte unknown00[0x20];
	real scale;
	byte unknown24[0xf4 - 0x24];
	vector3f forward;
	byte unknown100[0x124 - 0x100];
	vector3f current;
	byte unknown130[8];
	vector3f target;
	real rate;
};

struct s_motion_adjustment_result
{
	byte unknown00[0xc];
	vector3f velocity;
};

// Converts the flight command to world space and moves the current velocity toward it at a limited rate.
// @retail 0x1fa810
void __stdcall character_physics_compute_flight_velocity(long *ticks, s_motion_adjustment_result *out, s_motion_adjustment const *state)
{
	vector3f left;
	vector3f up;
	vector3f forward;
	axes_from_forward_and_up(&state->forward, g_real_math_up3d, &forward, &left, &up);
	vector3f target;
	vector3f_scale(&state->target, state->scale, &target);
	vector3f desired;
	vector3f_scale(&state->forward, target.i, &desired);
	desired.i += target.j * left.i;
	desired.j += target.j * left.j;
	desired.k += target.j * left.k;
	desired.i += target.k * up.i;
	desired.j += target.k * up.j;
	desired.k += target.k * up.k;
	vector3f offset;
	offset.i = desired.i - state->current.i;
	offset.j = desired.j - state->current.j;
	offset.k = desired.k - state->current.k;
	vector3f normalized = offset;
	real length = normalize3d(&normalized);
	real step = g_game_time_globals->rate * state->rate;
	vector3f motion;
	if (length > step)
		vector3f_scale(&normalized, step, &motion);
	else
		motion = offset;
	vector3f_add(&motion, &state->current, &out->velocity);
	*ticks = *ticks - 1 < 0 ? 0 : *ticks - 1;
}

/* a node of a 2d tree: a line and the two children (negative: a leaf) */
struct s_tree2d_node
{
	real i;
	real j;
	real d;
	long front;
	long back;
};

struct s_tree2d
{
	byte unknown00[0x10];
	long leaf_count;
	long *leaves;
	long node_count;
	s_tree2d_node *nodes;
};

/* the leaf of the tree the point is in, or NONE */
// @retail 0x1fa590
long pathfinding_find_sector_leaf(long index, point2f const *point, s_tree2d const *tree)
{
	while (index != NONE)
	{
		s_tree2d_node *node;

		if (!(index & 0x80000000))
			return index;

		index &= 0x7fffffff;
		if (index < 0 || index >= tree->node_count)
			break;

		node = &tree->nodes[index];
		if (node->i * point->x + node->j * point->y - node->d > 0.0)
			index = node->front;
		else
			index = node->back;
	}

	return NONE;
}

// Returns the tree root slot for a valid structure surface when no object is specified.
// @retail 0x1fa5e0
long *pathfinding_get_surface_root(s_tree2d const *tree, long index, long unknown)
{
	long *result = 0;

	if (unknown == NONE && index >= 0 && index < tree->leaf_count)
		result = &tree->leaves[index];
	return result;
}

/* the unit vector of the first axis direction set in the flags */
// @retail 0x1fa600
inline void pathfinding_get_sector_up(vector3f *vector, long flags)
{
	if (flags & 0x10)
	{
		vector->i = 0.0f;
		vector->j = 0.0f;
		vector->k = 1.0f;
	}
	else if (flags & 0x20)
	{
		vector->i = 0.0f;
		vector->j = 0.0f;
		vector->k = -1.0f;
	}
	else if (flags & 0x40)
	{
		vector->i = 0.0f;
		vector->j = 1.0f;
		vector->k = 0.0f;
	}
	else if (flags & 0x80)
	{
		vector->i = 0.0f;
		vector->j = -1.0f;
		vector->k = 0.0f;
	}
	else if (flags & 0x100)
	{
		vector->i = 1.0f;
		vector->j = 0.0f;
		vector->k = 0.0f;
	}
	else if (flags & 0x200)
	{
		vector->i = -1.0f;
		vector->j = 0.0f;
		vector->k = 0.0f;
	}
}

struct s_surface_flags
{
	byte unknown0[4];
	byte flags;
	byte bit;
	byte unknown6[2];
};

struct s_structure_view
{
	byte unknown00[0x2c];
	s_surface_flags *flags;
};

struct s_structure_pathfinding_view
{
	byte unknown00[0x18];
	s_structure_view *structure;
	byte unknown1c[0xc4 - 0x1c];
	long count;
	long first;
};

byte *breakable_surface_intact_mask(long index);

// Checks whether the breakable surface supporting a path sector has been destroyed.
// @retail 0x1fa6b0
bool pathfinding_sector_has_broken_surface(s_pathfinding_data const *pathfinding, s_pathfinding_node const *node)
{
	bool result = false;
	long index;

	for (index = node->first_surface; index != NONE; index = pathfinding->surfaces[index].next)
	{
		s_pathfinding_surface *record = &pathfinding->surfaces[index];

		if (record->type == 7)
		{
			s_surface_flags *flags = &((s_structure_pathfinding_view *)g_loaded_level_section)->structure->flags[record->index];

			if (flags->flags & 8)
			{
				dword bit = flags->bit;
				dword *bits = (dword *)breakable_surface_intact_mask(record->object_index);

				result = (bits[bit >> 5] & (1 << (bit & 31))) == 0;
			}
			break;
		}
	}

	return result;
}

// Returns the next edge from the surface chain or edge ring and sets its direction and starting vertex.
// @retail 0x1fa720
s_pathfinding_edge *pathfinding_edge_iterator_next(s_edge_iterator *iterator)
{
	s_pathfinding_edge *edge = 0;

	while (iterator->surface_index != NONE)
	{
		s_pathfinding_surface *surface;

		iterator->previous_surface_index = iterator->surface_index;
		iterator->edge_index = (word)NONE;
		surface = &iterator->pathfinding->surfaces[iterator->previous_surface_index];
		iterator->surface_index = surface->next;
		if (surface->type == 0)
		{
			iterator->edge_index = (word)surface->index;
			edge = &iterator->pathfinding->edges[iterator->edge_index];
			iterator->forward = edge->surface == iterator->surface;
			goto found;
		}
	}

	if (iterator->next_edge_index != (word)NONE)
	{
		iterator->edge_index = iterator->next_edge_index;
		iterator->previous_surface_index = NONE;
		edge = &iterator->pathfinding->edges[iterator->edge_index];
		iterator->forward = edge->surface == iterator->surface;
		iterator->next_edge_index = edge->next_edges[iterator->forward];
		if (iterator->next_edge_index == iterator->first_edge_index)
			iterator->next_edge_index = (word)NONE;
found:
		if (iterator->forward)
			iterator->vertex = edge->vertices[0];
		else
			iterator->vertex = edge->vertices[1];
	}

	if (++iterator->count > 2000)
		edge = 0;
	return edge;
}

// Returns the first pathfinding block of the current structure or null if none exists.
// @retail 0x1fa7f0
long pathfinding_get_current_block(void)
{
	s_structure_pathfinding_view *globals = (s_structure_pathfinding_view *)g_loaded_level_section;
	long result = 0;

	if (globals->count > 0)
		result = globals->first;
	return result;
}

/* the contact at a surface and its orientation (2..5 by the larger of i and j) */
struct s_contact
{
	byte unknown00[0xdc];
	vector3f normal;
};

struct s_contact_result
{
	long unknown0;
	long orientation;
};

// Chooses a flight animation direction from the stronger horizontal control axis or idle for no input.
// @retail 0x1faeb0
void character_physics_select_flight_direction(s_contact const *contact, s_contact_result *result)
{
	result->orientation = 1;
	if (fabs(contact->normal.i) < fabs(contact->normal.j))
	{
		if (contact->normal.j < -0.0001f)
			result->orientation = 2;
		else if (contact->normal.j > 0.0001f)
			result->orientation = 3;
	}
	else
	{
		if (contact->normal.i < -0.0001f)
			result->orientation = 5;
		else if (contact->normal.i > 0.0001f)
			result->orientation = 4;
	}
}

/* a timer of 1.5 seconds and a zero vector */
struct s_character_flight_recovery
{
	long ticks;
	vector3f vector;
};

// Gives a flying character 1.5 seconds to right itself after a fall and clears its angular velocity.
// @retail 0x1faf30
void character_physics_start_flight_recovery(s_character_flight_recovery *timer)
{
	timer->ticks = real_to_long((real)g_game_time_globals->ticks_per_second * 1.5f);
	timer->vector = *g_real_math_zero_vector3d;
}

struct s_contact_surface_range
{
    long key;
    long first;
    long last;
    long unknown0c;
};

struct s_contact_surface_owner
{
    long unknown00;
    long first;
    long last;
    long range_count;
    s_contact_surface_range *ranges;
    byte unknown14[8];
};

struct s_contact_surface_table
{
    long count;
    byte unknown04[0x30 - 4];
    long owner_count;
    s_contact_surface_owner *owners;
    byte unknown38[8];
    long mapping_count;
    short (*mapping)[2];
};

struct s_bsp3d;
struct s_slot_entry_list;
extern s_slot_entry_list *g_structure_collision_bsp;
plane3f *bsp3d_get_plane(s_bsp3d const *bsp, long plane_index, plane3f *plane);
short vector3f_get_dominant_axis(vector3f const *v);
real *point3f_project_along_axis(real const *point, short axis, byte side, real *out);
short path_get_object_owner_index(long object_index);

// Maps a hit on a structure, instance or object to its pathfinding sector, or returns -1.
// @retail 0x1fa3a0
long pathfinding_find_contact_sector(long structure_index, long surface_index, long object_index,
    long node_index, point3f const *point)
{
    long const *node_reference = &node_index;
    long result = NONE;
    long type = object_index != NONE ? 4 : (structure_index != NONE ? 3 : 1);
    byte *globals = (byte *)g_loaded_level_section;
    long table_count = *(long *)(globals + 0xc4);
    s_contact_surface_table *table = NULL;
    if (table_count > 0)
        table = *(s_contact_surface_table **)(globals + 0xc8);
    if (table)
    {
        switch (type)
        {
        case 4:
            {
                short owner_index = path_get_object_owner_index(object_index);
                if (owner_index >= 0 && owner_index < table->owner_count)
                {
                    s_contact_surface_owner *owner = &table->owners[owner_index];
                    for (short i = 0; i < owner->range_count; i++)
                    {
                        s_contact_surface_range *range = &owner->ranges[i];
                        if (range->key == *node_reference)
                        {
                            result = range->first;
                            if (result == NONE || surface_index < 0 || surface_index > range->last - result)
                                result = NONE;
                            else
                            {
                                result += surface_index;
                                if (result < 0 || result >= table->count)
                                    result = NONE;
                            }
                            break;
                        }
                    }
                }
            }
            break;
        case 3:
            if (structure_index >= 0 && structure_index < table->mapping_count)
            {
                short owner_index = table->mapping[structure_index][0];
                if (owner_index >= 0 && owner_index < table->owner_count)
                {
                    s_contact_surface_owner *owner = &table->owners[owner_index];
                    long first = owner->first;
                    if (first == NONE)
                        result = NONE;
                    else if (surface_index < 0 || surface_index > owner->last - first)
                        result = NONE;
                    else
                    {
                        result = first + surface_index;
                        if (result < 0 || result >= table->count)
                            result = NONE;
                    }
                }
            }
            break;
        case 1:
            {
                s_slot_entry_list *bsp = g_structure_collision_bsp;
                if (bsp && surface_index != NONE)
                {
                    long *leaf = pathfinding_get_surface_root((s_tree2d *)table, surface_index, object_index);
                    if (leaf)
                    {
                        byte *surfaces = *(byte **)((byte *)bsp + 0x2c);
                        plane3f plane;
                        short axis = vector3f_get_dominant_axis((vector3f *)bsp3d_get_plane((s_bsp3d *)bsp,
                            *(short *)(surfaces + surface_index * 8), &plane));
                        byte side = ((real *)&plane)[axis] > 0.0f;
                        point2f projected;
                        point3f_project_along_axis((real const *)point, axis, side, (real *)&projected);
                        long value = *leaf;
                        long const &kept = value;
                        result = pathfinding_find_sector_leaf(kept, &projected, (s_tree2d *)table);
                    }
                }
            }
            break;
        }
    }
    return result;
}

extern real const g_45e638;
real g_character_physics_flight_rest_turn_rate = g_45e638;
real vector3f_normalize_get_length(vector3f *v);
void unit_turn_direction_within_limits(transform4x3f const *frame, vector3f *current, vector3f const *desired, real rate,
    vector3f *velocity, real const *limits, real max_speed, real acceleration);

/* facing comes third, after the settings: biped_update_facing forms the facing address before it pushes the
   settings, and creature_update_facing only after the control address, the order a right-to-left evaluation of
   (object_index, settings, facing, control, ...) gives in both. The operand orders below are retail's with two
   named values ahead of the test (speed_squared, limit_squared), forward.i read through the forward pointer and
   the up pointer the older symbol */
// @retail 0x1faf80
bool character_physics_steer_flight(long object_index, void const *settings_pointer, vector3f *facing, vector3f const *control,
    real threshold, real *turn)
{
    s_slot_object_view *object = object_get(object_index);
    real const *settings = (real const *)settings_pointer;
    vector3f desired;
    real speed_squared = object->velocity.i * object->velocity.i + object->velocity.j * object->velocity.j +
        object->velocity.k * object->velocity.k;
    real limit_squared = g_character_physics_flight_rest_turn_rate * g_character_physics_flight_rest_turn_rate;
    if (speed_squared < 0.25f &&
        ((vector3f *)object->angular_velocity)->i * ((vector3f *)object->angular_velocity)->i + ((vector3f *)object->angular_velocity)->j * ((vector3f *)object->angular_velocity)->j + ((vector3f *)object->angular_velocity)->k * ((vector3f *)object->angular_velocity)->k < limit_squared &&
        control->i * control->i + control->j * control->j + control->k * control->k < 0.0001f &&
        object->forward.k * facing->k + object->forward.j * facing->j + object->forward.i * facing->i > threshold)
        desired = object->forward;
    else
    {
        real vertical = settings[3] * control->k;
        desired = *facing;
        if (vertical != 0.0f)
        {
            desired.k += vertical;
            if (vector3f_normalize_get_length(&desired) == 0.0f)
                desired = *facing;
        }
    }
    vector3f const *up = (vector3f const *)((byte *)object + 0x7c);
    vector3f *forward = &object->forward;
    vector3f left;
    left.i = forward->j * up->k - *(real const *)((byte *)object + 0x80) * forward->k;
    left.j = up->i * forward->k - up->k * forward->i;
    left.k = up->j * forward->i - up->i * forward->j;
    real value = (facing->k * left.k + facing->j * left.j + facing->i * left.i) * 3.3333332538604736f;
    value *= control->i;
    value -= control->j;
    if (value > 1.5f)
        value = 1.5f;
    real target = settings[0] * value;
    real fraction;
    if (*turn * target <= 0.0f)
        fraction = 1.0f;
    else if ((target >= 0.0f ? target : -target) > 0.001f)
    {
        real ratio = *turn / target;
        fraction = 1.0f - (ratio > 1.0f ? 1.0f : ratio);
    }
    else
        fraction = 0.0f;
    real duration = ((1.0f - fraction) * settings[2] + settings[1] * fraction) * (real)g_game_time_globals->ticks_per_second;
    if (duration > 0.0f)
        target = (target - *turn) / duration + *turn;
    *turn = target;
    real limits[4] = { -3.1415927410125732f, 3.1415927410125732f, -1.5707963705062866f, 1.5707963705062866f };
    if (settings[9] == 0.0f)
        *forward = desired;
    else
        unit_turn_direction_within_limits(NULL, forward, &desired, g_game_time_globals->rate, (vector3f *)object->angular_velocity, limits, settings[8], settings[9]);
    return true;
}

// Rotates a flying character upright during recovery or sets its up vector from the bank angle.
// @retail 0x1faa20
void character_physics_orient_flyer(vector3f *forward, vector3f *up, byte const *state, long *ticks)
{
    if (*ticks > 0)
    {
        *up = *(vector3f const *)(state + 0x100);
        *forward = *(vector3f const *)(state + 0xf4);
        vector3f const *global_up = g_real_math_up3d;
        byte *settings = *(byte **)(state + 8);
        real limits[4] = { -3.1415927410125732f, 3.1415927410125732f, -3.1415927410125732f, 3.1415927410125732f };
        vector3f *velocity = (vector3f *)(ticks + 1);
        unit_turn_direction_within_limits(NULL, up, global_up, g_game_time_globals->rate, velocity, limits,
            *(real *)(settings + 0x88), *(real *)(settings + 0x8c));
        vector3f axis = *velocity;
        real length = vector3f_normalize_get_length(&axis);
        real angle = length * g_game_time_globals->rate;
        real cosine = (real)cos(angle);
        real sine = (real)sin(angle);
        rotate_direction(up, &axis, sine, cosine);
        vector3f offset;
        vector3f_scale(up, dot3f(up, forward), &offset);
        forward->i -= offset.i;
        forward->j -= offset.j;
        forward->k -= offset.k;
        if (vector3f_normalize_get_length(forward) == 0.0f)
        {
            *up = *g_real_math_up3d;
            *forward = *g_real_math_forward3d;
        }
        if (angle == 0.0f)
            *ticks = 0;
    }
    else
    {
        vector3f axis;
        cross3f(forward, g_real_math_up3d, &axis);
        vector3f base;
        cross3f(&axis, forward, &base);
        if (vector3f_normalize_get_length(&base) == 0.0f)
        {
            base = *g_real_math_forward3d;
            axis = *g_real_math_left3d;
        }
        real cosine = (real)cos(*(real const *)(state + 0x28));
        real sine = (real)sin(*(real const *)(state + 0x28));
        vector3f_scale(&base, cosine, &base);
        vector3f_normalize_get_length(&axis);
        up->i = axis.i * sine + base.i;
        up->j = axis.j * sine + base.j;
        up->k = axis.k * sine + base.k;
        vector3f_normalize_get_length(forward);
        vector3f offset;
        vector3f_scale(forward, dot3f(up, forward), &offset);
        up->i -= offset.i;
        up->j -= offset.j;
        up->k -= offset.k;
        vector3f_normalize_get_length(up);
    }
}
