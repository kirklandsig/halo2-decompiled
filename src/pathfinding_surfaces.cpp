// @flags /O2 /arch:SSE /Gr
/* Lookups in the pathfinding data of the structure: the sector at a point or under a collision hit, the edges
   of a sector, and sectors that lie on breakable surfaces. Also the movement of flying characters: their
   velocity, steering, bank and recovery after a fall. */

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

/* the movement input of a flying character (s_biped_physics_output in character_motion_and_contacts.cpp), as
   read here: target is the wanted velocity along forward, left and up, and rate the acceleration */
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

// Turns the wanted velocity of a flying character into world space and moves the current velocity toward it,
// by at most the acceleration in rate. Also counts down the ticks of a flight recovery.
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

/* a node of a 2d tree: the line i * x + j * y = d, and the children in front of it and behind it. A child
   with the top bit set is another node, one without it is a sector, and NONE is nothing. */
struct s_tree2d_node
{
	real i;
	real j;
	real d;
	long front;
	long back;
};

/* the 2d trees of the pathfinding data: leaves holds the root of the tree of each structure surface, nodes
   the nodes of all trees */
struct s_tree2d
{
	byte unknown00[0x10];
	long leaf_count;
	long *leaves;
	long node_count;
	s_tree2d_node *nodes;
};

/* the sector that holds the point, found by walking the tree down from index (a child as in s_tree2d_node),
   or NONE */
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

// Gets the place of the tree root of a structure surface, or null when there is no such surface. unknown is
// the index of the object that was hit: with an object the result is null too.
// @retail 0x1fa5e0
long *pathfinding_get_surface_root(s_tree2d const *tree, long index, long unknown)
{
	long *result = 0;

	if (unknown == NONE && index >= 0 && index < tree->leaf_count)
		result = &tree->leaves[index];
	return result;
}

/* the up direction of a sector, from its flags: 0x10 is up and 0x20 down, 0x40 and 0x80 are the two
   directions along y, 0x100 and 0x200 those along x. The first bit that is set counts; without one the vector
   is left as it is. */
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

/* a collision surface of the structure: flag 8 marks one that can break, and bit is its place in the mask of
   intact surfaces */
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

/* the loaded structure, as read here: first is the address of the pathfinding data, and count is 0 when
   there is none */
struct s_structure_pathfinding_view
{
	byte unknown00[0x18];
	s_structure_view *structure;
	byte unknown1c[0xc4 - 0x1c];
	long count;
	long first;
};

byte *breakable_surface_intact_mask(long index);

// Checks whether the breakable surface that a sector lies on is broken. Only the first entry of type 7 (a
// breakable surface) in the chain of the sector counts.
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

// Gets the next edge of a sector and sets its direction and start vertex: first the edges that entries of
// type 0 in the surface chain name, then those of the ring around the sector. Returns null at the end, and
// also after 2000 steps.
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

// Gets the address of the pathfinding data of the current structure, or 0 if it has none.
// @retail 0x1fa7f0
long pathfinding_get_current_block(void)
{
	s_structure_pathfinding_view *globals = (s_structure_pathfinding_view *)g_loaded_level_section;
	long result = 0;

	if (globals->count > 0)
		result = globals->first;
	return result;
}

/* the movement input of a flying character: normal holds the movement controls, i forward and j
   to the left */
struct s_contact
{
	byte unknown00[0xdc];
	vector3f normal;
};

/* the calculated move: orientation is the direction of the movement animation */
struct s_contact_result
{
	long unknown0;
	long orientation;
};

// Chooses the direction of the flight animation from the stronger of the two horizontal controls: 1 idle, 2
// right, 3 left, 4 forward, 5 back.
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

/* the recovery of a flying character: the ticks left, and the angular velocity of its turn upright */
struct s_character_flight_recovery
{
	long ticks;
	vector3f vector;
};

// Gives a flying character 1.5 seconds to right itself after a fall, starting without angular velocity.
// @retail 0x1faf30
void character_physics_start_flight_recovery(s_character_flight_recovery *timer)
{
	timer->ticks = real_to_long((real)g_game_time_globals->ticks_per_second * 1.5f);
	timer->vector = *g_real_math_zero_vector3d;
}

/* the sectors of one collision part of an object: the key of the part, and its first and last sector */
struct s_contact_surface_range
{
    long key;
    long first;
    long last;
    long unknown0c;
};

/* an object or a structure instance with sectors of its own: first and last are those of an instance, ranges
   those of the parts of an object */
struct s_contact_surface_owner
{
    long unknown00;
    long first;
    long last;
    long range_count;
    s_contact_surface_range *ranges;
    byte unknown14[8];
};

/* the pathfinding data, as read here: mapping starts with the owner of each structure instance */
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

// Finds the sector at a collision hit, or NONE. The sectors of an object or a structure instance
// (structure_index) follow the order of its collision surfaces, so the surface index is added to the first
// sector. On the structure itself, the tree of the surface is searched for the point, projected along the
// main axis of the surface's plane. The references to node_index and to the tree root are there to match the
// original's code.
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

extern real const g_character_flight_rest_threshold;
// The angular velocity below which a flying character counts as at rest: 2 degrees a second, in radians.
real g_character_physics_flight_rest_turn_rate = g_character_flight_rest_threshold;
real vector3f_normalize_get_length(vector3f *v);
void unit_turn_direction_within_limits(transform4x3f const *frame, vector3f *current, vector3f const *desired, real rate,
    vector3f *velocity, real const *limits, real max_speed, real acceleration);

/* Steers a flying biped or creature: turns its forward direction toward the wanted facing, and moves its bank
   angle (turn, positive to the right) toward the one that fits its turn and sidestep. A character that is
   nearly still, has no control input and faces within threshold (a cosine) keeps its direction. Always
   returns true. settings_pointer is an s_biped_movement_flying, read as reals: 0 is the bank angle, 1 and 2
   the seconds to apply and to end a bank, 3 the pitch ratio, 8 and 9 the largest angular velocity and
   acceleration; without an acceleration the turn is immediate. The local left points to the right. The bank
   to the right is limited to 1.5 times the bank angle, the one to the left is not. The order of the operands
   matches the original's code. */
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

// Orients a flying character. During a flight recovery (ticks, an s_character_flight_recovery) its up
// direction turns toward the world's up, and the recovery ends early when there is nothing left to turn.
// Otherwise the up direction follows from the forward direction and the bank angle. state is the movement
// input: 0x8 is the movement definition, 0x28 the bank angle, 0xf4 the forward and 0x100 the up direction.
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
