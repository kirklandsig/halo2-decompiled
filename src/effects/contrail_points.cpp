// @flags /O2 /arch:SSE /Gr
// A contrail leaves a ribbon of points behind each attachment marker, a named position and orientation on a model.
// A parent or holder can supply the markers.
// The map's contrail definition (tag) lists the states the points pass through as they move and age.
// Projectiles can add points during a tick with contrail_update. The frame update also scrolls and animates the texture.
// contrail_rendering.cpp queues the ribbons for drawing. Start at contrails_advance_frame.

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
#include "object_tag_definitions.h"
#include "structure_geometry.h"
#include "structure_location.h"
#include "structure_cluster_portals.h"
#include "object_function_lookup.h"
#include "data_slot_walk.h"
#include "random_numbers.h"
#include "random_fraction.h"

// Gives the attachment array of an object definition. The object tag stores the array untyped.
// Contrails read the tint index as a signed short.
// An attachment selects up to four visible markers of the same name. An unmatched empty name uses the first node.
#define CONTRAIL_ATTACHMENTS(definition_index) \
	((s_contrail_attachment *)((s_object_definition *) \
		g_tag_instances[(definition_index) & k_tag_index_mask].bytes)->attachments.address)

s_record_pool *g_contrail_points;
s_record_pool *g_contrails;

void contrail_emit_at_markers(long contrail_index, short count, bool allow_coincident_points);
void __stdcall contrail_age_and_move_points(long contrail_index, real dt);

// Finds the leaf and cluster of the level that contain the marker and records the loaded structure.
// A leaf is a region at the end of a branch in the level's partition tree. Its cluster selects the local wind.
// All three are NONE if no structure is loaded. Interpolated points call location_find_for_position instead.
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
		long leaf_index = bsp3d_find_leaf(g_structure_bsp3d, 0 /* root */, point);

		location->leaf_index = leaf_index;
		cluster_index = leaf_index != NONE ? g_loaded_level_section->leaves[leaf_index].cluster_index : NONE;
	}
	location->cluster_index = (short)cluster_index;
	location->bsp_index = g_scenario_loaded_structure;
}

void contrail_advance_bitmap_frame(s_contrail_datum *contrail);
short contrail_count_due_points(long contrail_index, real dt);

// The contrail, the point and the definition that an index names. The low word selects the slot in the pool or the tag.
#define CONTRAIL(index) ((s_contrail_datum *)g_contrails->data + ((index) & k_record_pool_index_mask))
#define CONTRAIL_POINT(index) ((s_contrail_point_datum *)g_contrail_points->data + ((index) & k_record_pool_index_mask))
#define CONTRAIL_DEFINITION(index) ((s_contrail_definition *)g_tag_instances[(index) & k_tag_index_mask].bytes)

// Marks a pool as usable and releases all its records.
static inline void contrails_make_valid(s_record_pool *pool)
{
	pool->valid = true;
	record_pool_release_all(pool);
}

// Allocates the pools of the contrails and of their points.
// Neither pool needs extra alignment. If either allocation fails, both pointers are cleared.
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

// Returns the next contrail in use and moves both iterator indices to it. At the end of the pool it returns null
// and both indices keep their last values.
PRIVATE __forceinline s_contrail_datum *contrail_iterator_next(s_record_pool_iterator *iterator)
{
	s_record_pool *pool = iterator->data;
	long index = record_pool_find_used_index(pool, iterator->index + 1);
	if (index == NONE)
		return 0;
	s_contrail_datum *result = (s_contrail_datum *)(pool->data + pool->size * index);
	iterator->index = index;
	// The salt in the high word distinguishes successive contrails in the same slot.
	iterator->datum_index = (result->salt << k_record_pool_salt_shift) | index;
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

// Updates locations of points with a previous cluster when the level structure changes.
// With no structure loaded, their leaf, cluster and structure become NONE.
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
						long leaf_index = bsp3d_find_leaf(g_structure_bsp3d, 0 /* root */, &point->position);

						point->location.leaf_index = leaf_index;
						point->location.cluster_index = leaf_index != NONE ? g_loaded_level_section->leaves[leaf_index].cluster_index : NONE;
					}
					point->location.bsp_index = g_scenario_loaded_structure;
				}
				point_index = point->next_index;
			}
		}
		contrail_index = data_datum_index(g_contrails, data_find_index(g_contrails,
			contrail_index == NONE ? 0 : (contrail_index & k_record_pool_index_mask) + 1));
	}
}

// Creates a contrail for an attachment of an object. Returns its index, or NONE for a missing tag or bitmap or a
// full contrail pool. The attachment names an object function, a value of the object that is on or off and sets
// the scale of new points. If it is on, even at value zero, the contrail requests one point per marker at once.
// @retail 0x17bab0
long contrail_create_for_attachment(long object_index, short attachment_index, long tag_index)
{
	long contrail_index = NONE;

	if (tag_index != NONE && CONTRAIL_DEFINITION(tag_index)->bitmap_index != NONE)
	{
		contrail_index = record_pool_allocate(g_contrails);
		if (contrail_index != NONE)
		{
			s_contrail_datum *contrail = CONTRAIL(contrail_index);
			s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
			s_contrail_attachment *attachment =
				&CONTRAIL_ATTACHMENTS(object->definition_index)[attachment_index];

			contrail->flags = 0;
			contrail->tag_index = tag_index;
			contrail->object_index = object_index;
			contrail->attachment_index = attachment_index;
			contrail->scale_function_name = attachment->function_name;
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

// Updates a contrail at its attachment for dt seconds and records that time for the frame update.
// Emission requests at least one point per marker unless its position matches the newest
// point byte for byte. Detaching stops emission and leaves existing points to age.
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

/* Advances all contrails for one frame, emitting, aging and moving points and animating the ribbons.
   Emission uses the full frame time even if contrail_update already advanced the countdown.
   When the object's function switches emission on or off, each marker requests one point at
   scale zero. A full point pool can leave it out.
   Detaching adds no such point. The frame update frees empty detached contrails. */
// @retail 0x17bc40
void contrails_advance_frame(real dt)
{
	long contrail_index = data_datum_index(g_contrails, record_pool_get_next_used_index(g_contrails, 0));

	while (contrail_index != NONE)
	{
		s_contrail_datum *contrail = CONTRAIL(contrail_index);
		real remaining_frame_time = dt - contrail->attachment_update_time;
		s_contrail_definition *definition = CONTRAIL_DEFINITION(contrail->tag_index);

		contrail->attachment_update_time = 0.0f;
		if (contrail->object_index != NONE)
		{
			// A switch on or off requests a point at scale zero. It tapers the ribbon where the width scales with
			// the point. Only an active contrail adds the points due this frame.
			bool active = object_find_named_value(contrail->object_index, contrail->scale_function_name, &contrail->scale);

			if (active != contrail->is_emitting)
			{
				real saved_scale = contrail->scale;

				contrail->scale = 0.0f;
				contrail_emit_at_markers(contrail_index, 1, true);
				contrail->scale = saved_scale;
			}
			if (active)
				contrail->is_emitting = true;
			else
				contrail->is_emitting = false;
			if (active)
				contrail_emit_at_markers(contrail_index, contrail_count_due_points(contrail_index, dt), true);
		}

		/* Scrolling and bitmap animation use the remaining time if either unscaled scroll rate is positive. */
		if (remaining_frame_time > 0.0f && (definition->u_scroll_rate > 0.0f || definition->v_scroll_rate > 0.0f))
		{
			real remaining = remaining_frame_time;
			real rate;

			if (definition->frame_rate > 0.0f)
			{
				rate = definition->frame_rate;
				if (definition->scale_flags & k_contrail_scales_frame_rate_flag)
					rate = contrail->scale * rate;
			}
			else
			{
				contrail->frame_time += remaining_frame_time;
				remaining = 0.0f;
			}

			// Carry any partial frame into the next update.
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

			// Positive rates decrease U along the ribbon and increase V across it.
			real u_scroll_rate = definition->u_scroll_rate;
			if (definition->scroll_scale_flags & k_contrail_scales_u_scroll_flag)
				u_scroll_rate = contrail->scale * u_scroll_rate;
			contrail->u -= u_scroll_rate * remaining_frame_time;

			real v_scroll_rate = definition->v_scroll_rate;
			if (definition->scroll_scale_flags & k_contrail_scales_v_scroll_flag)
				v_scroll_rate = contrail->scale * v_scroll_rate;
			contrail->v += v_scroll_rate * remaining_frame_time;
		}

		// Live points past their first update age for the full frame, including time spent updating the attachment.
		contrail_age_and_move_points(contrail_index, dt);

		// A detached contrail lives until all its ribbons are empty.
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
		contrail_index = data_datum_index(g_contrails, data_find_index(g_contrails,
			contrail_index == NONE ? 0 : (contrail_index & k_record_pool_index_mask) + 1));
	}
}

// Returns a random value from a range whose start and width can scale independently.
// This declaration keeps each draw out of line, as in the original.
__declspec(noinline) real contrail_random_value_scaled(dword flags, real scale, real lower, real upper, long bit);

// Returns a random value from the range after scaling. The scale multiplies the start of the range if the given
// bit of flags is set, and its width if the next bit is.
// @retail 0x17bef0
real contrail_random_value_scaled(dword flags, real scale, real lower, real upper, long bit)
{
	// The original compiler reads the shift count from the low byte of the argument.
	byte base_bit = (byte)*(long const *)&bit;
	real base = lower;
	if (flags & (1 << base_bit))
		base = scale * lower;
	real range = upper - lower;
	if (flags & (1 << (byte)(base_bit + 1)))
		range = range * scale;
	return base + range * ((real)_random(&g_random_seeds->local_seed, __FILE__, __LINE__) * (1.f / k_random_word_maximum_real));
}

// Moves to the next frame of the bitmap sequence and resets the frame timer. After the last frame it starts
// a random sequence from the definition at frame zero. It also does this if the sequence or the incremented
// frame is invalid. A new contrail starts with sequence NONE. Without a bitmap, both indices become zero.
// @retail 0x17bf80
void contrail_advance_bitmap_frame(s_contrail_datum *contrail)
{
	s_contrail_definition *definition = CONTRAIL_DEFINITION(contrail->tag_index);

	contrail->frame_time = 0.0f;
	if (definition->bitmap_index != NONE)
	{
		s_bitmap_tag *bitmap = g_tag_instances[definition->bitmap_index & k_tag_index_mask].bitmap;
		short sequence_index;
		short frame_index;

		contrail->frame_index++;
		sequence_index = contrail->sequence_index;
		frame_index = contrail->frame_index;
		if (sequence_index < 0 || sequence_index >= bitmap->sequence_count ||
			frame_index < 0 || frame_index >= bitmap->sequences[sequence_index].bitmap_count)
		{
			short first = definition->sequence_first;
			short sequence_end_exclusive = first + definition->sequence_count;

			contrail->sequence_index = (short)(first + (((sequence_end_exclusive - first) * random_next(&g_random_seeds->local_seed)) >> (long)k_random_result_shift));
			contrail->frame_index = 0;
		}
	}
	else
	{
		contrail->frame_index = 0;
		contrail->sequence_index = 0;
	}
}

// Returns how many emissions fall due in dt seconds and advances point_delay to the time left until the next one.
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

// Returns the setting multiplied by scale when its flag is set, or the setting unchanged.
static inline real contrail_scale_if_enabled(word flags, word mask, real scale, real setting)
{
	if (flags & mask)
		setting = scale * setting;
	return setting;
}

// Requests count points per marker at evenly spaced positions from the newest point to the marker.
// A zero count emits nothing. Otherwise an empty ribbon starts with one point. If the marker's
// position matches the newest point's position byte for byte, the marker gets no points unless
// allow_coincident_points is set.
// Each failed allocation skips only that point.
// @retail 0x17c0e0
void contrail_emit_at_markers(long contrail_index, short count, bool allow_coincident_points)
{
	s_contrail_datum *contrail = CONTRAIL(contrail_index);
	s_contrail_definition *definition = CONTRAIL_DEFINITION(contrail->tag_index);

	if (count)
	{
		// Each marker found supplies a separate ribbon.
		s_object_marker markers[k_contrail_ribbon_limit];
		long marker_name = CONTRAIL_ATTACHMENTS(OBJECT_DATUM_AT(contrail->object_index)->definition_index)
			[contrail->attachment_index].marker_name;
		short marker_count = object_find_markers(contrail->object_index, marker_name, markers, k_contrail_ribbon_limit, false);

		if (marker_count > 0)
		{
			// All ribbons share this draw for launch speed.
			real speed = contrail_random_value_scaled(definition->flags, contrail->scale,
				definition->velocity_lower, definition->velocity_upper, _contrail_scales_velocity_bit);
			real cone_angle = contrail_scale_if_enabled(definition->flags, k_contrail_scales_cone_flag,
				contrail->scale, definition->cone_angle);
			real inherited_velocity_scale = contrail_scale_if_enabled(definition->flags, k_contrail_scales_inherited_velocity_flag,
				contrail->scale, definition->inherited_velocity);

			for (short i = 0; i < marker_count; i++)
			{
				s_object_marker *marker = &markers[i];
				s_contrail_point_datum *previous;
				short point_count;

				// A new ribbon starts with one point. Later batches fill the gap to the marker.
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
				if (previous && !memcmp(&marker->matrix.position, &previous->position, sizeof(point3f)) && !allow_coincident_points)
					continue;

				for (short j = 1; j <= point_count; j++)
				{
					long point_index = record_pool_allocate(g_contrail_points);

					if (point_index != NONE)
					{
						s_contrail_point_datum *point = CONTRAIL_POINT(point_index);
						vector3f direction;
						vector3f root_linear_velocity;

						// With state NONE, rate zero and the change flag set, the first update enters state zero.
						point->flags = k_contrail_point_is_new_flag | k_contrail_point_changes_state_flag;
						point->state_index = NONE;
						point->state_time = 0.0f;
						point->state_rate = 0.0f;
						point->scale = contrail->scale;
						random_vector_in_cone(&g_random_seeds->local_seed, &marker->matrix.forward, 0.0f, cone_angle, &direction);
						point->position = marker->matrix.position;
						contrail_location_from_point(&point->location, &point->position);
						// The root (the outermost parent or the object itself) contributes linear velocity only.
						object_root_read_velocities(contrail->object_index, &root_linear_velocity, 0);
						point->velocity.i = inherited_velocity_scale * root_linear_velocity.i + direction.i * speed;
						point->velocity.j = inherited_velocity_scale * root_linear_velocity.j + direction.j * speed;
						point->velocity.k = inherited_velocity_scale * root_linear_velocity.k + direction.k * speed;

						// Leave the last point at the marker. Interpolate the rest.
						if (j < point_count)
						{
							real marker_weight = (real)j / (real)point_count;
							real previous_weight = 1.0f - marker_weight;
							point3f position;

							point->scale = previous->scale * previous_weight + marker_weight * point->scale;
							position.x = previous->position.x * previous_weight + point->position.x * marker_weight;
							position.y = previous->position.y * previous_weight + point->position.y * marker_weight;
							position.z = previous->position.z * previous_weight + point->position.z * marker_weight;
							location_find_for_position(&point->location, &position);
							point->position = position;
							point->velocity.i = previous->velocity.i * previous_weight + point->velocity.i * marker_weight;
							point->velocity.j = previous->velocity.j * previous_weight + point->velocity.j * marker_weight;
							/* The weights are written out again to match the original's code. */
							point->velocity.k = previous->velocity.k * (1.0f - marker_weight) +
								point->velocity.k * ((real)j / (real)point_count);
						}

						// Link newest first so the next batch starts here.
						point->next_index = contrail->point_indices[i];
						contrail->point_count[i]++;
						contrail->point_indices[i] = point_index;
					}
				}
			}
		}
	}
}

// Advances point states and removes expired points from the tail of each ribbon.
// A new point enters its first state without moving. Later updates apply physics
// to live points whose state has a physics tag.
// An expired tail stays until its newer neighbor also expires.
// If the ribbon has just one point left and it has expired, free it immediately.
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

		// Save the walk from newest to oldest so the tail can be trimmed in reverse.
		while (point_index != NONE)
		{
			s_contrail_point_datum *point = CONTRAIL_POINT(point_index);

			// Alternate between holding a state and blending into its successor. Skip zero durations.
			// Each new interval starts at zero, discarding any time beyond the end of the last one.
			if (!(point->flags & k_contrail_point_is_over_flag))
			{
				point->state_time += point->state_rate * dt;
				while (point->state_rate == 0.0f || point->state_time > 1.0f)
				{
					// A new point enters its first state by the same path as a completed blend.
					if (point->flags & k_contrail_point_changes_state_flag)
					{
						s_contrail_point_state *state = &definition->states[point->state_index + 1];

						point->state_index++;
						point->state_time = 0.0f;
						real duration = contrail_random_value_scaled(state->flags, point->scale,
							state->duration_lower, state->duration_upper, _contrail_state_scales_duration_bit);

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
						real duration = contrail_random_value_scaled(state->flags, point->scale,
							state->transition_lower, state->transition_upper, _contrail_state_scales_transition_bit);

						point->state_rate = duration;
						if (duration != 0.0f)
							point->state_rate = 1.0f / duration;
						point->flags |= k_contrail_point_changes_state_flag;
					}
				}
			}

			// Leave a newly emitted point at its initial position for one update.
			if (point->flags & k_contrail_point_is_new_flag)
			{
				point->flags &= ~k_contrail_point_is_new_flag;
			}
			else if (!(point->flags & k_contrail_point_is_over_flag))
			{
				s_contrail_point_state *state = &definition->states[point->state_index];

				// Physics uses half the current state's unscaled width as the radius, even during a blend.
				// With zero flags the point moves in air and samples wind by location. The cell_slot argument is
				// unused.
				// The physics tag can still enable collisions. No external force is supplied and the caller
				// needs neither the hit normal nor the material type.
				if (state->physics_tag_index != NONE)
					physics_move_point(0, g_tag_instances[state->physics_tag_index & k_tag_index_mask].bytes, &point->location, NONE,
						&point->position, &point->velocity, 0, 0, 0, state->width * 0.5f, dt);
			}
			point_list[count++] = point_index;
			point_index = point->next_index;
		}

		// Keep one expired endpoint as long as the adjacent point is still alive.
		while (count > 1)
		{
			count--;

			long last_index = point_list[count];
			s_contrail_point_datum *last = CONTRAIL_POINT(last_index);
			s_contrail_point_datum *previous = CONTRAIL_POINT(point_list[count - 1]);

			if (!(last->flags & k_contrail_point_is_over_flag) ||
				!(previous->flags & k_contrail_point_is_over_flag) || last->next_index != NONE)
				break;
			previous->next_index = NONE;
			contrail->point_count[i]--;
			record_pool_release(g_contrail_points, last_index);
		}

		// A single point cannot form a segment.
		if (contrail->point_count[i] == 1 && (CONTRAIL_POINT(contrail->point_indices[i])->flags & k_contrail_point_is_over_flag))
		{
			record_pool_release(g_contrail_points, contrail->point_indices[i]);
			contrail->point_indices[i] = NONE;
			contrail->point_count[i] = 0;
		}
	}
}

// Frees all points of a contrail and leaves its ribbons empty. The contrail itself stays.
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
			long next_index = ((s_contrail_point_datum *)points->data + (point_index & k_record_pool_index_mask))->next_index;

			record_pool_release(points, point_index);
			point_index = next_index;
		}
		contrail->point_count[i] = 0;
		contrail->point_indices[i] = NONE;
	}
}
