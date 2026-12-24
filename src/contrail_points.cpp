// @flags /O2 /arch:SSE /Gr
/* The contrails, the ribbons that attachments of moving objects draw behind them. A contrail adds points at
   up to four markers of its object, one ribbon for each; the points age through the states of the contrail's
   tag, move and disappear. contrail_rendering.cpp draws the ribbons. */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "object_markers.h"
#include "object_queries.h"
#include "physics_point_motion.h"
#include <string.h>

s_record_pool *g_contrail_points;
s_record_pool *g_contrails;

struct s_bsp3d;
extern s_bsp3d *g_structure_bsp3d;
long bsp3d_find_leaf(s_bsp3d *bsp, long index, point3f *point);
bool __stdcall object_find_named_value(long object_index, long name, real *value);
void contrail_emit_at_markers(long contrail_index, short count, bool force);
void __stdcall contrail_age_and_move_points(long contrail_index, real dt);

/* An element of g_contrails. scale is the value of the object's function named marker_name, which also
   switches the contrail on. point_indices has the newest point of each ribbon, u and v the scrolling of the
   texture, and attachment_update_time the part of the tick that contrail_update has dealt with already. */
struct s_contrail_datum
{
	short salt;
	word is_emitting : 1;
	word : 15;
	long tag_index;
	long object_index;
	short marker_index;
	byte unknown0e[2];
	long marker_name;
	real scale;
	short sequence_index;
	short frame_index;
	real u;
	real v;
	real point_delay;
	real frame_time;
	real attachment_update_time;
	short point_count[4];
	long point_indices[4];
};

/* An element of g_contrail_points. Bits of flags: 1 the point is new and has not moved yet, 2 it is changing
   from state_index to the next state, 4 its last state is over. state_time goes from 0 to 1 in each state or
   change, by state_rate per second. next_index is the point added before this one. */
struct s_contrail_point_datum
{
	short salt;
	byte flags;
	char state_index;
	real state_time;
	real state_rate;
	real scale;
	byte unknown10[4];
	s_location location;
	point3f position;
	vector3f velocity;
	long next_index;
};

/* The contrail tag. scale_flags tells which values the contrail's scale multiplies: 1 the rate of points, 2
   the lowest velocity, 4 the range of velocities, 8 the cone, 0x10 the inherited velocity, 0x20 the frame
   rate. In scroll_scale_flags 1 is the scrolling along u and 2 along v. */
struct s_contrail_definition
{
	byte unknown00[2];
	union
	{
		word flags;
		struct
		{
			byte scale_flags;
			byte scroll_scale_flags;
		};
	};
	real point_rate;
	real velocity_lower;
	real velocity_upper;
	real cone_angle;
	real inherited_velocity;
	byte unknown18[0x24 - 0x18];
	real u_scroll_rate;
	real v_scroll_rate;
	real frame_rate;
	byte unknown30[4];
	long bitmap_index;
	short sequence_first;
	short sequence_count;
	byte unknown3c[0xe8 - 0x3c];
	long state_count;
	struct s_contrail_point_state *states;
};

/* A state of the points: how long it lasts and how long the change to the next one takes, in seconds, each
   at random from a range. In flags 1 and 2 let the point's scale change the start and the width of the
   duration's range, 4 and 8 those of the transition's. */
struct s_contrail_point_state
{
	real duration_lower;
	real duration_upper;
	real transition_lower;
	real transition_upper;
	dword physics_group_tag;
	long physics_tag_index;
	real width;
	byte unknown1c[0x3c - 0x1c];
	dword flags;
};

struct s_contrail_bitmap_sequence
{
	byte unknown00[0x22];
	short frame_count;
	byte unknown24[0x3c - 0x24];
};

struct s_contrail_bitmap
{
	byte unknown00[0x3c];
	long sequence_count;
	s_contrail_bitmap_sequence *sequences;
};

struct s_contrail_object_marker
{
	byte unknown00[8];
	long marker_name;
	byte unknown0c[4];
	long name;
	byte unknown14[4];
};

struct s_contrail_object_definition
{
	byte unknown00[0x98];
	s_contrail_object_marker *markers;
};

struct s_contrail_object_header
{
	byte unknown00[8];
	long *object;
};

struct s_contrail_structure_leaf
{
	short cluster_index;
	byte unknown02[6];
};

struct s_contrail_structure_bsp
{
	byte unknown00[0x30];
	s_contrail_structure_leaf *leaves;
};

void object_root_read_velocities(long object_index, vector3f *linear_velocity, vector3f *angular_velocity);
void location_find_for_position(s_location *location, point3f const *point);
void random_vector_in_cone(dword *seed, vector3f const *forward, real min_angle, real max_angle, vector3f *result);

/* the leaf and cluster of the structure bsp a point is in */
static inline void contrail_location_from_point(s_location *location, point3f *point)
{
	long cluster_index;

	if (g_scenario_loaded_structure == NONE)
	{
		location->leaf_index = NONE;
		cluster_index = NONE;
	}
	else
	{
		long leaf_index = bsp3d_find_leaf(g_structure_bsp3d, 0, point);

		location->leaf_index = leaf_index;
		cluster_index = leaf_index != NONE ? ((s_contrail_structure_bsp *)g_loaded_level_section)->leaves[leaf_index].cluster_index : NONE;
	}
	location->cluster_index = (short)cluster_index;
	location->bsp_index = g_scenario_loaded_structure;
}

void contrails_pools_forget(void);
real contrail_random_value_scaled(dword flags, real scale, real lower, real upper, long bit);
void contrail_advance_bitmap_frame(s_contrail_datum *contrail);
short contrail_count_due_points(long contrail_index, real dt);
void contrail_delete_points(long contrail_index);

#define CONTRAIL(index) ((s_contrail_datum *)g_contrails->data + ((index) & 0xffff))
#define CONTRAIL_POINT(index) ((s_contrail_point_datum *)g_contrail_points->data + ((index) & 0xffff))
#define CONTRAIL_DEFINITION(index) ((s_contrail_definition *)g_tag_instances[(index) & 0xffff].bytes)

static inline void contrails_make_valid(s_record_pool *data)
{
	data->valid = true;
	record_pool_release_all(data);
}

// Allocates the pools: 256 contrails and 1024 points.
// @retail 0x17b7b0
void contrails_pools_allocate(void)
{
	g_contrails = data_new_inlined("contrail", 0x100, sizeof(s_contrail_datum), 0, g_game_state_allocator);
	g_contrail_points = data_new_inlined("contrail point", 0x400, sizeof(s_contrail_point_datum), 0, g_game_state_allocator);
	if (!g_contrails || !g_contrail_points)
		contrails_pools_forget();
}

// Forgets the pools; their memory belongs to the game state.
// @retail 0x17b850
void contrails_pools_forget(void)
{
	if (g_contrail_points)
	{
		g_contrail_points = 0;
	}
	if (g_contrails)
	{
		g_contrails = 0;
	}
}

// Empties the pools and marks them as usable for a new map.
// @retail 0x17b870
void contrails_pools_make_valid(void)
{
	contrails_make_valid(g_contrails);
	contrails_make_valid(g_contrail_points);
}

// Marks the pools as unusable when a map ends.
// @retail 0x17b8a0
void contrails_pools_make_invalid(void)
{
	g_contrail_points->valid = false;
	g_contrails->valid = false;
}

PRIVATE __forceinline long contrail_pool_find_used_slot(s_record_pool *data, long index)
{
	if (index >= 0)
	{
		long count = data->high_water_index;
		if (index < count)
		{
			dword const *bits = data->bitmap;
			do
			{
				if (bits[index >> 5] & (1 << (index & 31)))
					return index;
				++index;
			} while (index < count);
		}
	}
	return NONE;
}

PRIVATE __forceinline s_contrail_datum *contrail_iterator_next(s_record_pool_iterator *iterator)
{
	s_record_pool *data = iterator->data;
	long index = contrail_pool_find_used_slot(data, iterator->index + 1);
	if (index == NONE)
		return 0;
	s_contrail_datum *result = (s_contrail_datum *)(data->data + data->size * index);
	iterator->index = index;
	iterator->datum_index = (result->salt << 16) | index;
	return result;
}

// Removes every point, and every contrail that no object holds any more. The others go on without points.
// @retail 0x17b8c0
void contrails_delete_all(void)
{
	struct
	{
		s_contrail_datum *current;
		s_record_pool_iterator cursor;
	} iterator;
	iterator.cursor.data = g_contrails;
	iterator.cursor.index = NONE;

	for (;;)
	{
		iterator.current = contrail_iterator_next(&iterator.cursor);
		if (!iterator.current)
			break;

		if (iterator.current->object_index != NONE)
		{
			contrail_delete_points(iterator.cursor.datum_index);
		}
		else
		{
			contrail_delete_points(iterator.cursor.datum_index);
			record_pool_release(iterator.cursor.data, iterator.cursor.datum_index);
		}
	}
}

// Finds the leaf and cluster of every point again after another part of the level has been loaded. Points
// outside of any cluster are left as they are.
// @retail 0x17b940
void contrails_update_locations(void)
{
	long contrail_index = data_datum_index(g_contrails, record_pool_get_next_used_index(g_contrails, 0));

	while (contrail_index != NONE)
	{
		s_contrail_datum *contrail = CONTRAIL(contrail_index);

		for (long i = 0; i < 4; i++)
		{
			for (long point_index = contrail->point_indices[i]; point_index != NONE; )
			{
				s_contrail_point_datum *point = CONTRAIL_POINT(point_index);

				if (point->location.cluster_index != NONE)
				{
					if (g_scenario_loaded_structure == NONE)
					{
						point->location.leaf_index = NONE;
						point->location.cluster_index = NONE;
					}
					else
					{
						long leaf_index = bsp3d_find_leaf(g_structure_bsp3d, 0, &point->position);

						point->location.leaf_index = leaf_index;
						point->location.cluster_index = leaf_index != NONE ? ((s_contrail_structure_bsp *)g_loaded_level_section)->leaves[leaf_index].cluster_index : NONE;
					}
					point->location.bsp_index = g_scenario_loaded_structure;
				}
				point_index = point->next_index;
			}
		}
		contrail_index = data_datum_index(g_contrails, data_find_index(g_contrails, contrail_index == NONE ? 0 : (contrail_index & 0xffff) + 1));
	}
}

// Creates a contrail for an attachment of an object and adds its first points if it is switched on.
// @retail 0x17bab0
long contrail_create_for_attachment(long object_index, short marker_index, long tag_index)
{
	long contrail_index = NONE;

	if (tag_index != NONE && CONTRAIL_DEFINITION(tag_index)->bitmap_index != NONE)
	{
		contrail_index = record_pool_allocate(g_contrails);
		if (contrail_index != NONE)
		{
			s_contrail_datum *contrail = CONTRAIL(contrail_index);
			long *object = ((s_contrail_object_header *)g_object_headers->data)[object_index & 0xffff].object;
			s_contrail_object_marker *marker = &((s_contrail_object_definition *)g_tag_instances[*object & 0xffff].bytes)->markers[marker_index];

			*(word *)((byte *)contrail + 2) = 0;
			contrail->tag_index = tag_index;
			contrail->object_index = object_index;
			contrail->marker_index = marker_index;
			contrail->marker_name = marker->name;
			contrail->sequence_index = NONE;
			contrail_advance_bitmap_frame(contrail);
			contrail->u = 0.0f;
			contrail->v = 0.0f;
			for (long i = 0; i < 4; i++)
			{
				contrail->point_count[i] = 0;
				contrail->point_indices[i] = NONE;
			}
			if (object_find_named_value(contrail->object_index, contrail->marker_name, &contrail->scale))
			{
				contrail->is_emitting = true;
				contrail_emit_at_markers(contrail_index, 1, true);
			}
		}
	}
	return contrail_index;
}

// Adds the points of a part of a tick, at least one, between the updates of all contrails. With detach the
// contrail lets go of its object, adds nothing more and goes away with its last point.
// @retail 0x17bbd0
void contrail_update(long contrail_index, bool detach, real dt)
{
	s_contrail_datum *contrail = CONTRAIL(contrail_index);

	if (detach)
	{
		contrail->is_emitting = false;
		contrail->object_index = NONE;
	}
	if (contrail->is_emitting)
	{
		short count = contrail_count_due_points(contrail_index, dt);

		contrail_emit_at_markers(contrail_index, count < 1 ? 1 : count, false);
	}
	contrail->attachment_update_time += dt;
}

/* Updates every contrail once a frame: adds its points, steps its bitmap, scrolls its texture, ages its
   points and deletes it once it has no points and no object. When it is switched on or off it adds a point
   of scale 0, so that the ribbon narrows to nothing there. The bitmap steps only while the texture scrolls,
   as in the original. */
// @retail 0x17bc40
void contrails_advance_frame(real dt)
{
	long contrail_index = data_datum_index(g_contrails, record_pool_get_next_used_index(g_contrails, 0));

	while (contrail_index != NONE)
	{
		s_contrail_datum *contrail = CONTRAIL(contrail_index);
		real elapsed = dt - contrail->attachment_update_time;
		s_contrail_definition *definition = CONTRAIL_DEFINITION(contrail->tag_index);

		contrail->attachment_update_time = 0.0f;
		if (contrail->object_index != NONE)
		{
			bool active = object_find_named_value(contrail->object_index, contrail->marker_name, &contrail->scale);

			if (active != contrail->is_emitting)
			{
				real scale = contrail->scale;

				contrail->scale = 0.0f;
				contrail_emit_at_markers(contrail_index, 1, true);
				contrail->scale = scale;
			}
			if (active)
				contrail->is_emitting = true;
			else
				contrail->is_emitting = false;
			if (active)
				contrail_emit_at_markers(contrail_index, contrail_count_due_points(contrail_index, dt), true);
		}
		if (elapsed > 0.0f && (definition->u_scroll_rate > 0.0f || definition->v_scroll_rate > 0.0f))
		{
			real remaining = elapsed;
			real rate;

			if (definition->frame_rate > 0.0f)
			{
				rate = definition->frame_rate;
				if (definition->scale_flags & 0x20)
					rate = contrail->scale * rate;
			}
			else
			{
				contrail->frame_time += elapsed;
				remaining = 0.0f;
			}
			while (remaining > 0.0f)
			{
				real step = 1.0f / rate - contrail->frame_time;

				if (!(remaining >= step))
				{
					contrail->frame_time += remaining;
					break;
				}
				contrail_advance_bitmap_frame(contrail);
				remaining -= step;
			}

			real a = definition->u_scroll_rate;
			if (definition->scroll_scale_flags & 1)
				a = contrail->scale * a;
			contrail->u -= a * elapsed;

			real b = definition->v_scroll_rate;
			if (definition->scroll_scale_flags & 2)
				b = contrail->scale * b;
			contrail->v += b * elapsed;
		}
		contrail_age_and_move_points(contrail_index, dt);

		short i;
		for (i = 0; i < 4; i++)
		{
			if (contrail->point_indices[i] != NONE)
				break;
		}
		if (i == 4 && contrail->object_index == NONE)
		{
			contrail_delete_points(contrail_index);
			record_pool_release(g_contrails, contrail_index);
		}
		contrail_index = data_datum_index(g_contrails, data_find_index(g_contrails, contrail_index == NONE ? 0 : (contrail_index & 0xffff) + 1));
	}
}

__declspec(noinline) real contrail_random_value_scaled(dword flags, real scale, real lower, real upper, long bit);

// Draws a random value from a range. The scale multiplies the start of the range if the given bit of flags
// is set, and its width if the next bit is.
// @retail 0x17bef0
real contrail_random_value_scaled(dword flags, real scale, real lower, real upper, long bit)
{
	/* Written this way to match the original's code. */
	byte b = (byte)*(long const *)&bit;
	real base = lower;
	if (flags & (1 << b))
		base = scale * lower;
	real range = upper - lower;
	if (flags & (1 << (byte)(b + 1)))
		range = range * scale;
	return base + range * ((real)_random(&g_random_seeds->seed, __FILE__, __LINE__) * (1.f / 65535.f));
}

// Steps a contrail to its next bitmap frame, or to a random sequence when the current one ends.
// @retail 0x17bf80
void contrail_advance_bitmap_frame(s_contrail_datum *contrail)
{
	s_contrail_definition *definition = CONTRAIL_DEFINITION(contrail->tag_index);

	contrail->frame_time = 0.0f;
	if (definition->bitmap_index != NONE)
	{
		s_contrail_bitmap *bitmap = (s_contrail_bitmap *)g_tag_instances[definition->bitmap_index & 0xffff].bytes;
		short sequence_index;
		short frame_index;

		contrail->frame_index++;
		sequence_index = contrail->sequence_index;
		frame_index = contrail->frame_index;
		if (sequence_index < 0 || sequence_index >= bitmap->sequence_count || frame_index < 0 || frame_index >= bitmap->sequences[sequence_index].frame_count)
		{
			short first = definition->sequence_first;
			short last = first + definition->sequence_count;

			contrail->sequence_index = (short)(first + (((last - first) * random_next(&g_random_seeds->seed)) >> 16));
			contrail->frame_index = 0;
		}
	}
	else
	{
		contrail->frame_index = 0;
		contrail->sequence_index = 0;
	}
}

// Returns how many points a contrail must emit in a time step and keeps the time left over.
// @retail 0x17c040
short contrail_count_due_points(long contrail_index, real dt)
{
	s_contrail_datum *contrail = CONTRAIL(contrail_index);
	s_contrail_definition *definition = CONTRAIL_DEFINITION(contrail->tag_index);
	real rate = definition->point_rate;
	short count = 0;

	if (definition->scale_flags & 1)
		rate = contrail->scale * rate;

	real interval = 1.0f / rate;

	while (dt != 0.0f)
	{
		if (dt >= contrail->point_delay)
		{
			dt -= contrail->point_delay;
			count++;
			contrail->point_delay = interval;
		}
		else
		{
			contrail->point_delay -= dt;
			break;
		}
	}
	return count;
}

static inline real contrail_scale_if_enabled(word flags, word mask, real scale, real value)
{
	if (flags & mask)
		value = scale * value;
	return value;
}

// Adds count points at each marker of a contrail, spread evenly from the last point to the marker, or one if
// there is no last point. Without force a marker that has not moved since then gets none.
// @retail 0x17c0e0
void contrail_emit_at_markers(long contrail_index, short count, bool force)
{
	s_contrail_datum *contrail = CONTRAIL(contrail_index);
	s_contrail_definition *definition = CONTRAIL_DEFINITION(contrail->tag_index);

	if (count)
	{
		s_object_marker markers[4];
		long marker_name = ((s_contrail_object_definition *)g_tag_instances[*((s_contrail_object_header *)g_object_headers->data)[contrail->object_index & 0xffff].object & 0xffff].bytes)->markers[contrail->marker_index].marker_name;
		short marker_count = object_find_markers(contrail->object_index, marker_name, markers, 4, false);

		if (marker_count > 0)
		{
			real speed = contrail_random_value_scaled(definition->flags, contrail->scale, definition->velocity_lower, definition->velocity_upper, 1);
			real cone_angle = contrail_scale_if_enabled(definition->flags, 8, contrail->scale, definition->cone_angle);
			real inherited_velocity = contrail_scale_if_enabled(definition->flags, 0x10, contrail->scale, definition->inherited_velocity);

			for (short i = 0; i < marker_count; i++)
			{
				s_object_marker *marker = &markers[i];
				s_contrail_point_datum *previous;
				short point_count;

				if (contrail->point_indices[i] != NONE)
				{
					previous = CONTRAIL_POINT(contrail->point_indices[i]);
					point_count = count;
				}
				else
				{
					previous = 0;
					point_count = 1;
				}
				if (previous && !memcmp(&marker->matrix.position, &previous->position, sizeof(point3f)) && !force)
					continue;

				for (short j = 1; j <= point_count; j++)
				{
					long point_index = record_pool_allocate(g_contrail_points);

					if (point_index != NONE)
					{
						s_contrail_point_datum *point = CONTRAIL_POINT(point_index);
						vector3f direction;
						vector3f velocity;

						point->flags = 3;
						point->state_index = NONE;
						point->state_time = 0.0f;
						point->state_rate = 0.0f;
						point->scale = contrail->scale;
						random_vector_in_cone(&g_random_seeds->seed, &marker->matrix.forward, 0.0f, cone_angle, &direction);
						point->position = marker->matrix.position;
						contrail_location_from_point(&point->location, &point->position);
						object_root_read_velocities(contrail->object_index, &velocity, 0);
						point->velocity.i = inherited_velocity * velocity.i + direction.i * speed;
						point->velocity.j = inherited_velocity * velocity.j + direction.j * speed;
						point->velocity.k = inherited_velocity * velocity.k + direction.k * speed;
						if (j < point_count)
						{
							real t = (real)j / (real)point_count;
							real s = 1.0f - t;
							point3f position;

							point->scale = previous->scale * s + t * point->scale;
							position.x = previous->position.x * s + point->position.x * t;
							position.y = previous->position.y * s + point->position.y * t;
							position.z = previous->position.z * s + point->position.z * t;
							location_find_for_position(&point->location, &position);
							point->position = position;
							point->velocity.i = previous->velocity.i * s + point->velocity.i * t;
							point->velocity.j = previous->velocity.j * s + point->velocity.j * t;
							/* The weights are written out again to match the original's code. */
							point->velocity.k = previous->velocity.k * (1.0f - t) + point->velocity.k * ((real)j / (real)point_count);
						}
						point->next_index = contrail->point_indices[i];
						contrail->point_count[i]++;
						contrail->point_indices[i] = point_index;
					}
				}
			}
		}
	}
}

// Steps the points of a contrail through their states, moves them by their state's physics and frees the
// oldest ones whose last state is over. Such a point stays until the one after it is over too, because the
// ribbon still reaches to it.
// @retail 0x17c540
void __stdcall contrail_age_and_move_points(long contrail_index, real dt)
{
	s_contrail_datum *contrail = CONTRAIL(contrail_index);
	s_contrail_definition *definition = CONTRAIL_DEFINITION(contrail->tag_index);
	long point_list[1024];

	for (short i = 0; i < 4; i++)
	{
		long point_index = contrail->point_indices[i];
		short count = 0;

		while (point_index != NONE)
		{
			s_contrail_point_datum *point = CONTRAIL_POINT(point_index);

			if (!(point->flags & 4))
			{
				point->state_time += point->state_rate * dt;
				while (point->state_rate == 0.0f || point->state_time > 1.0f)
				{
					if (point->flags & 2)
					{
						s_contrail_point_state *state = &definition->states[point->state_index + 1];

						point->state_index++;
						point->state_time = 0.0f;
						real duration = contrail_random_value_scaled(state->flags, point->scale, state->duration_lower, state->duration_upper, 0);

						point->state_rate = duration;
						if (duration != 0.0f)
							point->state_rate = 1.0f / duration;
						point->flags &= ~2;
					}
					else
					{
						long state_index = point->state_index;

						if (state_index + 1 >= definition->state_count)
						{
							point->flags |= 4;
							break;
						}

						s_contrail_point_state *state = &definition->states[state_index];

						point->state_time = 0.0f;
						real duration = contrail_random_value_scaled(state->flags, point->scale, state->transition_lower, state->transition_upper, 2);

						point->state_rate = duration;
						if (duration != 0.0f)
							point->state_rate = 1.0f / duration;
						point->flags |= 2;
					}
				}
			}
			if (point->flags & 1)
			{
				point->flags &= ~1;
			}
			else if (!(point->flags & 4))
			{
				s_contrail_point_state *state = &definition->states[point->state_index];

				if (state->physics_tag_index != NONE)
					physics_move_point(0, g_tag_instances[state->physics_tag_index & 0xffff].bytes, &point->location, NONE, &point->position, &point->velocity, 0, 0, 0, state->width * 0.5f, dt);
			}
			point_list[count++] = point_index;
			point_index = point->next_index;
		}
		while (count > 1)
		{
			count--;

			long last_index = point_list[count];
			s_contrail_point_datum *last = CONTRAIL_POINT(last_index);
			s_contrail_point_datum *previous = CONTRAIL_POINT(point_list[count - 1]);

			if (!(last->flags & 4) || !(previous->flags & 4) || last->next_index != NONE)
				break;
			previous->next_index = NONE;
			contrail->point_count[i]--;
			record_pool_release(g_contrail_points, last_index);
		}
		if (contrail->point_count[i] == 1 && (CONTRAIL_POINT(contrail->point_indices[i])->flags & 4))
		{
			record_pool_release(g_contrail_points, contrail->point_indices[i]);
			contrail->point_indices[i] = NONE;
			contrail->point_count[i] = 0;
		}
	}
}

// Frees all points of a contrail.
// @retail 0x17c880
void contrail_delete_points(long contrail_index)
{
	s_contrail_datum *contrail = CONTRAIL(contrail_index);
	s_record_pool *points = g_contrail_points;

	for (long i = 0; i < 4; i++)
	{
		long point_index = contrail->point_indices[i];

		while (point_index != NONE)
		{
			long next_index = ((s_contrail_point_datum *)points->data + (point_index & 0xffff))->next_index;

			record_pool_release(points, point_index);
			point_index = next_index;
		}
		contrail->point_count[i] = 0;
		contrail->point_indices[i] = NONE;
	}
}
