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
#include "contrail_points.h"
#include "bitmap_sequences.h"
#include "object_datum.h"
#include "structure_geometry.h"
#include "structure_location.h"
#include "structure_cluster_portals.h"
#include "object_function_lookup.h"
#include "record_pool.h"
#include "game_time_and_random.h"

s_record_pool *g_contrail_points;
s_record_pool *g_contrails;

void contrail_emit_at_markers(long contrail_index, short count, bool force);
void __stdcall contrail_age_and_move_points(long contrail_index, real dt);

/* An object in a tag, as far as its attachments */
struct s_contrail_object_definition
{
	byte unknown00[0x98];
	s_contrail_object_marker *markers;
};

/* Finds the point's leaf and cluster in the loaded structure BSP. */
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
		cluster_index = leaf_index != NONE ? g_loaded_level_section->leaves[leaf_index].cluster_index : NONE;
	}
	location->cluster_index = (short)cluster_index;
	location->bsp_index = g_scenario_loaded_structure;
}

real contrail_random_value_scaled(dword flags, real scale, real lower, real upper, long bit);
void contrail_advance_bitmap_frame(s_contrail_datum *contrail);
short contrail_count_due_points(long contrail_index, real dt);

#define CONTRAIL(index) ((s_contrail_datum *)g_contrails->data + ((index) & 0xffff))
#define CONTRAIL_POINT(index) ((s_contrail_point_datum *)g_contrail_points->data + ((index) & 0xffff))
#define CONTRAIL_DEFINITION(index) ((s_contrail_definition *)g_tag_instances[(index) & 0xffff].bytes)

static inline void contrails_make_valid(s_record_pool *data)
{
	data->valid = true;
	record_pool_release_all(data);
}

// Allocates the pools of the contrails and of their points.
// @retail 0x17b7b0
void contrails_pools_allocate(void)
{
	g_contrails = data_new_inlined("contrail", k_contrail_limit, sizeof(s_contrail_datum), 0, g_game_state_allocator);
	g_contrail_points = data_new_inlined("contrail point", k_contrail_point_limit, sizeof(s_contrail_point_datum), 0, g_game_state_allocator);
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

// Returns the first used slot of the pool at or after the index, or NONE.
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

		for (long i = 0; i < k_contrail_ribbon_limit; i++)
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
						point->location.cluster_index = leaf_index != NONE ? g_loaded_level_section->leaves[leaf_index].cluster_index : NONE;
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
			s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
			s_contrail_object_marker *marker =
				&((s_contrail_object_definition *)g_tag_instances[object->definition_index & 0xffff].bytes)->markers[marker_index];

			contrail->flags = 0;
			contrail->tag_index = tag_index;
			contrail->object_index = object_index;
			contrail->marker_index = marker_index;
			contrail->scale_function_name = marker->scale_function_name;
			contrail->sequence_index = NONE;
			contrail_advance_bitmap_frame(contrail);
			contrail->u = 0.0f;
			contrail->v = 0.0f;
			for (long i = 0; i < k_contrail_ribbon_limit; i++)
			{
				contrail->point_count[i] = 0;
				contrail->point_indices[i] = NONE;
			}
			if (object_find_named_value(contrail->object_index, contrail->scale_function_name, &contrail->scale))
			{
				contrail->is_emitting = true;
				contrail_emit_at_markers(contrail_index, 1, true);
			}
		}
	}
	return contrail_index;
}

// During a tick, an emitting contrail requests at least one point per marker, skipping markers that
// coincide with their newest point. Detaching stops emission and leaves the existing points to age.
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

/* Emission and aging use the full frame time. A change in emission adds a zero-scale point, which
   tapers the ribbon if its width scales. Detached contrails disappear when their last point expires. */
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
			// New points while the object's function is on
			bool active = object_find_named_value(contrail->object_index, contrail->scale_function_name, &contrail->scale);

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
		/* Scrolling and bitmap animation use only the time left after attachment updates.
		   Both require at least one positive scroll rate. */
		if (elapsed > 0.0f && (definition->u_scroll_rate > 0.0f || definition->v_scroll_rate > 0.0f))
		{
			real remaining = elapsed;
			real rate;

			if (definition->frame_rate > 0.0f)
			{
				rate = definition->frame_rate;
				if (definition->scale_flags & k_contrail_scales_frame_rate_flag)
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

			// The scrolling
			real u_scroll_rate = definition->u_scroll_rate;
			if (definition->scroll_scale_flags & k_contrail_scales_u_scroll_flag)
				u_scroll_rate = contrail->scale * u_scroll_rate;
			contrail->u -= u_scroll_rate * elapsed;

			real v_scroll_rate = definition->v_scroll_rate;
			if (definition->scroll_scale_flags & k_contrail_scales_v_scroll_flag)
				v_scroll_rate = contrail->scale * v_scroll_rate;
			contrail->v += v_scroll_rate * elapsed;
		}
		contrail_age_and_move_points(contrail_index, dt);

		// Without an object and without points it is over.
		short i;
		for (i = 0; i < k_contrail_ribbon_limit; i++)
		{
			if (contrail->point_indices[i] != NONE)
				break;
		}
		if (i == k_contrail_ribbon_limit && contrail->object_index == NONE)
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
		s_bitmap_tag *bitmap = (s_bitmap_tag *)g_tag_instances[definition->bitmap_index & 0xffff].bytes;
		short sequence_index;
		short frame_index;

		contrail->frame_index++;
		sequence_index = contrail->sequence_index;
		frame_index = contrail->frame_index;
		if (sequence_index < 0 || sequence_index >= bitmap->sequence_count || frame_index < 0 || frame_index >= bitmap->sequences[sequence_index].bitmap_count)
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

	if (definition->scale_flags & k_contrail_scales_point_rate_flag)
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
// there is no last point. Without force, a marker at the newest point's current position gets none.
// @retail 0x17c0e0
void contrail_emit_at_markers(long contrail_index, short count, bool force)
{
	s_contrail_datum *contrail = CONTRAIL(contrail_index);
	s_contrail_definition *definition = CONTRAIL_DEFINITION(contrail->tag_index);

	if (count)
	{
		s_object_marker markers[k_contrail_ribbon_limit];
		long marker_name = ((s_contrail_object_definition *)g_tag_instances[
			OBJECT_DATUM_AT(contrail->object_index)->definition_index & 0xffff].bytes)->markers[contrail->marker_index].marker_name;
		short marker_count = object_find_markers(contrail->object_index, marker_name, markers, k_contrail_ribbon_limit, false);

		if (marker_count > 0)
		{
			real speed = contrail_random_value_scaled(definition->flags, contrail->scale, definition->velocity_lower, definition->velocity_upper,
				_contrail_scales_velocity_bit);
			real cone_angle = contrail_scale_if_enabled(definition->flags, k_contrail_scales_cone_flag, contrail->scale, definition->cone_angle);
			real inherited_velocity = contrail_scale_if_enabled(definition->flags, k_contrail_scales_inherited_velocity_flag,
				contrail->scale, definition->inherited_velocity);

			for (short i = 0; i < marker_count; i++)
			{
				s_object_marker *marker = &markers[i];
				s_contrail_point_datum *previous;
				short point_count;

				// The newest point of the ribbon, from which the new ones are spread to the marker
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

						// As if it were made at the marker now
						point->flags = k_contrail_point_is_new_flag | k_contrail_point_changes_state_flag;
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
						// All but the last one lie in between.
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
						// It becomes the head of the ribbon.
						point->next_index = contrail->point_indices[i];
						contrail->point_count[i]++;
						contrail->point_indices[i] = point_index;
					}
				}
			}
		}
	}
}

// Advances point states and applies physics to live points after their first update. The oldest expired
// point stays until its newer neighbor also expires. A lone expired point is freed immediately.
// @retail 0x17c540
void __stdcall contrail_age_and_move_points(long contrail_index, real dt)
{
	s_contrail_datum *contrail = CONTRAIL(contrail_index);
	s_contrail_definition *definition = CONTRAIL_DEFINITION(contrail->tag_index);
	long point_list[k_contrail_point_limit];

	for (short i = 0; i < k_contrail_ribbon_limit; i++)
	{
		long point_index = contrail->point_indices[i];
		short count = 0;

		// The state and the motion of each point, from the newest to the oldest
		while (point_index != NONE)
		{
			s_contrail_point_datum *point = CONTRAIL_POINT(point_index);

			// It stays in a state for a while, changes over to the next one, and so on to the last.
			if (!(point->flags & k_contrail_point_is_over_flag))
			{
				point->state_time += point->state_rate * dt;
				while (point->state_rate == 0.0f || point->state_time > 1.0f)
				{
					if (point->flags & k_contrail_point_changes_state_flag)
					{
						s_contrail_point_state *state = &definition->states[point->state_index + 1];

						point->state_index++;
						point->state_time = 0.0f;
						real duration = contrail_random_value_scaled(state->flags, point->scale, state->duration_lower, state->duration_upper,
							_contrail_state_scales_duration_bit);

						point->state_rate = duration;
						if (duration != 0.0f)
							point->state_rate = 1.0f / duration;
						point->flags &= ~k_contrail_point_changes_state_flag;
					}
					else
					{
						long state_index = point->state_index;

						if (state_index + 1 >= definition->state_count)
						{
							point->flags |= k_contrail_point_is_over_flag;
							break;
						}

						s_contrail_point_state *state = &definition->states[state_index];

						point->state_time = 0.0f;
						real duration = contrail_random_value_scaled(state->flags, point->scale, state->transition_lower, state->transition_upper,
							_contrail_state_scales_transition_bit);

						point->state_rate = duration;
						if (duration != 0.0f)
							point->state_rate = 1.0f / duration;
						point->flags |= k_contrail_point_changes_state_flag;
					}
				}
			}
			if (point->flags & k_contrail_point_is_new_flag)
			{
				point->flags &= ~k_contrail_point_is_new_flag;
			}
			else if (!(point->flags & k_contrail_point_is_over_flag))
			{
				s_contrail_point_state *state = &definition->states[point->state_index];

				if (state->physics_tag_index != NONE)
					physics_move_point(0, g_tag_instances[state->physics_tag_index & 0xffff].bytes, &point->location, NONE, &point->position, &point->velocity, 0, 0, 0, state->width * 0.5f, dt);
			}
			point_list[count++] = point_index;
			point_index = point->next_index;
		}
		// The points at the end that are no longer needed
		while (count > 1)
		{
			count--;

			long last_index = point_list[count];
			s_contrail_point_datum *last = CONTRAIL_POINT(last_index);
			s_contrail_point_datum *previous = CONTRAIL_POINT(point_list[count - 1]);

			if (!(last->flags & k_contrail_point_is_over_flag) || !(previous->flags & k_contrail_point_is_over_flag) || last->next_index != NONE)
				break;
			previous->next_index = NONE;
			contrail->point_count[i]--;
			record_pool_release(g_contrail_points, last_index);
		}
		if (contrail->point_count[i] == 1 && (CONTRAIL_POINT(contrail->point_indices[i])->flags & k_contrail_point_is_over_flag))
		{
			record_pool_release(g_contrail_points, contrail->point_indices[i]);
			contrail->point_indices[i] = NONE;
			contrail->point_count[i] = 0;
		}
	}
}

// @retail 0x17c880
void contrail_delete_points(long contrail_index)
{
	s_contrail_datum *contrail = CONTRAIL(contrail_index);
	s_record_pool *points = g_contrail_points;

	for (long i = 0; i < k_contrail_ribbon_limit; i++)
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
