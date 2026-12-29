// @flags /O2 /Ob1 /arch:SSE /Gr
/* Keeps sounds on their objects or around the listener, places looping sounds and tracks clusters within earshot.
   A cluster is a region of a level section (structure BSP). Portals join neighboring clusters, and doors can block them.
   A marker fixes a sound's position and direction relative to a moving part of its object.
   Start at sound_source_update_object and sound_source_update_directional for the source callbacks.
   Their tables are in sound_source_callbacks.cpp. For loops, start at object_looping_sound_get_location.
   For the animation of a unit making a sound, start at sound_source_on_voice_update or
   sound_impulse_update_unit_animations. Both call sound_animation_follow_time.
   sound_audible_clusters_update marks the clusters within earshot. The obstruction tests in
   sound_transmission_and_effects.cpp use sound_cluster_find_nearest_portal. */

#include "looping_sound_tag_lookup.h"
#include "base_definitions.h"
#include "object_kinds.h"
#include "string_handles.h"
#include "object_markers.h"
#include "object_queries.h"
#include "animation_graph_lookups.h"
#include "physlib_component_impact_list.h"
#include "unit_record.h"
#include "sound_spatialization.h"
#include "globals.h"
#include "sound_sources.h"
#include "sound_cluster_audibility.h"
#include "local_cameras.h"
#include "unit_script_functions.h"
#include "matrix_products.h"
#include "sound_animation_data.h"
#include "x87_round.h"
#include <limits.h>
#include <math.h>
#include <string.h>

#include "sound_source_updates.h"
#include "sound_class_definitions.h"
#include "vector3d_compression.h"
#include "structure_location.h"
#include "unit_animation_layer_sampling.h"
#include "sound_permutations.h"
#include "hs_game_evaluators.h"
#include "game_state_module_callbacks.h"
#include "effects.h"
#include "impacts.h"
#include "effect_instances.h"
#include "object_function_lookup.h"
#include "object_transforms.h"
#include "object_looping_sound_lifecycle.h"
#include "object_looping_sound_playback.h"
#include "looping_sounds.h"
#include "sound_playback.h"
#include "sound_permutation_timing.h"
#include "structure_geometry.h"
#include "bit_vector.h"

enum
{
	k_sound_marker_no_node = 0xff,	/* the marker is relative to the object's first node */
	k_portal_stride_in_shorts = (long)sizeof(s_structure_portal) / (long)sizeof(short)
};

#define k_sound_weight_step 0.3f	/* the most that a unit's overlay weight changes in one call */
#define k_sound_animation_tail_ticks 10.0f	/* ticks added to the calculated duration before testing for expiration */

CHECK_SIZE(s_effect_datum, 0x190);
CHECK_OFFSET(s_effect_datum, velocity, 0x30);

// The part of an object that this file reads. A machine's first portal reference selects its door in the audibility
// table (sound_cluster_audibility.h).
struct s_sound_object_view
{
	byte unknown00[0x10a];
	word : 2;
	word body_depleted : 1;
	word unknown10a : 13;
	byte unknown10c[0x1da - 0x10c];
	short first_portal_reference;
};
CHECK_OFFSET(s_sound_object_view, first_portal_reference, 0x1da);

/* The sound code reads the type and object pointer of s_object_header_datum.
   The skipped bytes hold the identifier and flags, then the cluster index and allocation size. */
struct s_sound_object_header
{
	byte unknown00[3];
	byte type;	/* e_object_kind */
	byte unknown04[4];
	s_sound_object_view *object;
};

/* Returns the object's header from the pool without checking whether the object is still there. */
static inline s_sound_object_header *sound_object_header(long object_index)
{
	return (s_sound_object_header *)g_object_headers->data + (object_index & k_object_pool_index_mask);
}

/* Rotates a direction by a matrix. The matrix's scale is left out. */
static inline vector3f *transform4x3f_apply_normal(transform4x3f const *matrix, vector3f const *vector, vector3f *out)
{
	real x = vector->i;
	real y = vector->j;
	real z = vector->k;
	out->i = matrix->up.i * z + matrix->left.i * y + matrix->forward.i * x;
	out->j = matrix->up.j * z + matrix->left.j * y + matrix->forward.j * x;
	out->k = matrix->up.k * z + matrix->left.k * y + matrix->forward.k * x;
	return out;
}

// Writes the cross product of axis and direction to result and returns result.
// The first two products have a different operand order from cross3f in vector_products.h.
static inline vector3f *cross3f(vector3f const *axis, vector3f const *direction, vector3f *result)
{
	result->i = direction->k * axis->j - axis->k * direction->j;
	result->j = axis->k * direction->i - axis->i * direction->k;
	result->k = axis->i * direction->j - axis->j * direction->i;
	return result;
}

/* Rotates the vector in place about a perpendicular unit axis and returns it.
   The two pointer locals are written this way to match the original's code. */
static inline vector3f *vector3d_rotate_about_axis(vector3f *vector_in, vector3f const *axis_in, real sine, real cosine)
{
	vector3f cross;
	vector3f const *axis = axis_in;
	vector3f *vector = vector_in;

	cross3f(axis, vector, &cross);
	vector->i = cosine * vector->i + sine * cross.i;
	vector->j = cosine * vector->j + sine * cross.j;
	vector->k = cosine * vector->k + sine * cross.k;
	return vector;
}

// Updates a sound's location from its object and applies the placement angle of its definition, if present.
// A failed object update skips angle placement. With neither an object nor an angle, the location stays unchanged.
// The angle, in radians from forward toward the left, sets a unit position vector, clears velocity and
// marks the sound ambient. Listener-relative playback takes that vector as an offset from the listener.
// Returns true for a sound without an object. Otherwise returns the result of the object update.
// @retail 0x18c250
bool __stdcall sound_source_update_directional(long object_index, long tag_index,
	s_sound_marker const *marker, s_sound_source_location *location)
{
	bool result = object_index == NONE || sound_source_update_object(object_index, tag_index, marker, location);

	if (object_index == NONE || result)
	{
		s_sound_definition *sound = (s_sound_definition *)g_tag_instances[tag_index & k_tag_index_mask].bytes;
		register long playback_bounds_index = sound->playback_bounds_index;
		s_sound_playback_bounds *playback_bounds = g_sound_globals_definition->playback_bounds;
		s_sound_spatialization_settings *placement = sound_bounds_get_spatialization(
			&playback_bounds[playback_bounds_index]);

		if (placement && (placement->flags & _sound_placement_angle_flag))
		{
			location->flags |= (long)_sound_location_ambient_flag;
			location->spatial.velocity = *g_real_math_zero_vector3d;
			location->spatial.position = g_real_math_forward3d->xyz;
			vector3d_rotate_about_axis((vector3f *)&location->spatial.position, g_real_math_up3d,
				(real)sin(placement->angle), (real)cos(placement->angle));
			result = true;
		}
	}
	return result;
}

// Moves a sound to its marker on an object. Updates the position, direction, velocity, location and spatialization
// mode and returns true. Returns false and changes nothing when the object is gone, it or an ancestor is hidden or
// pending deletion, its root has no cluster, or its body is depleted and the class of the sound stops with its source.
// @retail 0x18c3b0
bool __stdcall sound_source_update_object(long object_index, long tag_index, s_sound_marker const *marker, s_sound_source_location *location)
{
	bool result = false;
	s_sound_object_view *object = (s_sound_object_view *)object_try_get(object_index, k_object_all_bits_mask);

	if (object && !object_or_parent_hidden(object_index))
	{
		s_sound_definition *sound = (s_sound_definition *)g_tag_instances[tag_index & k_tag_index_mask].bytes;
		if (!TEST_FIELD_BIT(object->body_depleted) ||
			!TEST_FIELD_BIT(sound_class_by_index(sound->sound_class_index)->stops_on_source_death))
		{
			s_location object_location;
			object_get_root_location(object_index, &object_location);

			if (object_location.cluster_index != NONE)
			{
				long object_type = sound_object_header(object_index)->type;
				transform4x3f *matrix = object_node_transform(object_index, marker->node_index < k_sound_marker_no_node ? marker->node_index : 0);
				vector3f forward;

				transform4x3f_apply_point(matrix, &marker->position, &location->spatial.position);
				location->spatial.compressed_forward = vector3d_compress(transform4x3f_apply_normal(matrix, &marker->forward, &forward));
				object_root_read_velocities(object_index, &location->spatial.velocity, NULL);

				/* For a scripted base animation, find the location at the sound's position. */
				if ((1 << object_type) & k_object_unit_mask)
				{
					if (unit_has_scripted_base_animation(object_index))
					{
						location_find_for_position(&object_location, &location->spatial.position);
					}
				}
				// Use the door cluster on the first local player's side if the camera identifies it.
				else if (object_type == _object_kind_machine)
				{
					s_sound_object_view *machine = sound_object_header(object_index)->object;
					if (machine->first_portal_reference != NONE)
					{
						s_local_camera *camera = local_camera_get_first_player();
						if (camera && camera->active)
						{
							short listener_cluster_index = camera->cluster_index;
							if (listener_cluster_index != NONE)
							{
								s_structure_bsp_tag *bsp = g_loaded_level_section;
								long audibility_index = sound_find_door_by_portal_reference(bsp, machine->first_portal_reference);
								if (audibility_index != NONE)
								{
									long door_side = sound_door_get_cluster_side(listener_cluster_index, bsp, audibility_index);
									if (door_side != NONE)
									{
										// The first two fields of a portal are read as an array here. Side 0 is
										// back_cluster_index and side 1 is front_cluster_index.
										// Selecting a field by side changes the generated code.
										object_location.cluster_index = ((short const *)bsp->portals)[
											door_side + (long)k_portal_stride_in_shorts *
											bsp->portal_references->portal_indices[(word)machine->first_portal_reference]];
									}
								}
							}
						}
					}
				}

				location->spatial.location = object_location;
				location->spatialization = sound_get_object_spatialization_mode(tag_index,
					location->requested_spatialization, object_index, NULL);
				result = true;
			}
		}
	}
	return result;
}

// Moves the unit's default overlay weight toward the sound's target by at most 0.3 per call.
// Does nothing without a valid looping sound pool and a live unit. An overlay is an animation added to the unit's pose.
// The default one can supply lip poses when the unit has no periodic animation. The frames of a periodic animation are
// lip poses, and the curves of the sound select them.
// @retail 0x18c9b0
void unit_animation_smooth_sound_weight(long object_index, real target)
{
	if (g_object_looping_sounds->valid && object_try_get(object_index, k_object_unit_mask))
	{
		real *weight = &((s_unit_record *)sound_object_header(object_index)->object)->default_overlay_weight;
		real delta = target - *weight;

		if (delta < -k_sound_weight_step)
		{
			delta = -k_sound_weight_step;
		}
		else if (delta > k_sound_weight_step)
		{
			delta = k_sound_weight_step;
		}
		*weight += delta;
	}
}

// Finds the portal of a cluster whose center is nearest to a point. Returns its index and writes the distance to that
// center. A cluster without portals gives NONE and the largest float.
// @retail 0x18cfd0
long sound_cluster_find_nearest_portal(long cluster_index, point3f const *point, real *distance)
{
	long result = NONE;
	*distance = k_real_max;

	s_level_cluster *cluster = &g_loaded_level_section->clusters[cluster_index];

	for (long i = 0; i < cluster->portal_count; i++)
	{
		short index = cluster->portal_indices[i];
		point3f *position = &g_loaded_level_section->portals[index].center;
		vector3f vector;
		vector3d_from_points3d(position, point, &vector);
		real length = (real)sqrt(vector.j * vector.j + (vector.k * vector.k + vector.i * vector.i));
		if (*distance > length)
		{
			*distance = length;
			result = index;
		}
	}
	return result;
}

// Requests cached animation data for a unit's sound when its class allows voice sharing on the object.
// Requests the read without asking the cache to wait. The voice update can use the block once it is ready.
// @retail 0x18c630
void __stdcall sound_source_on_voice_start(long object_index, long tag_index, long sound_index, long marker_address)
{
	s_sound_definition *sound = (s_sound_definition *)g_tag_instances[tag_index & k_tag_index_mask].bytes;

	if (object_try_get(object_index, k_object_unit_mask) &&
		TEST_FIELD_BIT(sound_class_by_index(sound->sound_class_index)->shares_object_voice))
	{
		short animation_data_index = sound->animation_data_index;
		s_sound_animation_block *sound_animation_entry = NULL;
		if (animation_data_index != NONE)
			sound_animation_entry = &g_sound_globals_definition->sound_animations[animation_data_index];
		if (sound_animation_entry)
		{
			geometry_cache_block_acquire(&sound_animation_entry->block, k_geometry_block_read_flag);
		}
	}
}

// Moves a unit's lips with its speech. Passes the unit the animation curves for one variation of the sound, called a
// permutation. Only a periodic animation uses the curves and playback time in seconds. Requires a valid animation
// entry and loaded data. Does nothing if the curves are empty, the looping sound pool is invalid or the unit is gone.
// @retail 0x18ca20
void __stdcall sound_permutation_apply_unit_curves(long object_index, long tag_index,
	s_sound_permutation const *permutation, real playback_time)
{
	s_sound_definition *sound = (s_sound_definition *)g_tag_instances[tag_index & k_tag_index_mask].bytes;
	short animation_data_index = sound->animation_data_index;
	// Keep the separate lookups of the curve entry and its sample buffer for the original compiler.
	s_sound_animation_entry *entry = &g_sound_globals_definition->
		sound_animations[animation_data_index].data->entries[permutation->animation_entry_index];
	s_sound_animation_data *animation = g_sound_globals_definition->sound_animations[animation_data_index].data;
	long count = entry->data_count;

	if (count > 0 && g_object_looping_sounds->valid && object_try_get(object_index, k_object_unit_mask))
	{
		s_sound_animation_curve_bytes curves;

		curves.data = animation->samples + entry->data_offset;
		curves.count = count;
		// The animation code sees the same byte count and buffer as a set of curves.
		unit_animation_apply_sound_curves(object_index, tag_index, (s_sound_animation_curve_set *)&curves, playback_time);
	}
}

// Updates the unit's animation from playback time in seconds. Samples the target overlay
// weight at 30 samples per second and passes the time to the periodic animation curves.
// @retail 0x18c720
void sound_animation_follow_time(long tag_index, long object_index, long pitch_range_index, long permutation_index, real playback_time)
{
	s_sound_definition *sound = (s_sound_definition *)g_tag_instances[tag_index & k_tag_index_mask].bytes;

	if (!(sound->flags & _sound_definition_leaves_unit_still_flag) &&
		TEST_FIELD_BIT(sound_class_by_index(sound->sound_class_index)->shares_object_voice))
	{
		short animation_data_index = sound->animation_data_index;
		s_sound_animation_block *sound_animation_entry = NULL;
		if (animation_data_index != NONE)
			sound_animation_entry = &g_sound_globals_definition->sound_animations[animation_data_index];
		if (sound_animation_entry &&
			(geometry_cache_block_acquire(&sound_animation_entry->block, k_geometry_block_read_flag) || sound_animation_entry->count > 0))
		{
			s_sound_pitch_range *pitch_range =
				&g_sound_globals_definition->pitch_ranges[sound->pitch_range_base + pitch_range_index];

			unit_animation_smooth_sound_weight(object_index, sound_permutation_sample_weight(
				tag_index, (short)pitch_range_index, (short)permutation_index, real_to_long(playback_time * k_animation_frames_per_second)));
			sound_permutation_apply_unit_curves(object_index, tag_index,
				&g_sound_globals_definition->permutations[pitch_range->first_permutation + permutation_index],
				playback_time);
		}
	}
}

// Keeps a live unit's animation in time with the voice. Pass the floating-point bits of
// playback time in seconds and a permutation address in the given pitch range, or zero to skip.
// @retail 0x18c6a0
void __stdcall sound_source_on_voice_update(long object_index, long marker_address, long tag_index,
	long pitch_range_index, long permutation_address, long playback_time_bits)
{
	if (object_index != NONE && permutation_address && object_try_get(object_index, k_object_unit_mask))
	{
		s_sound_definition *sound = (s_sound_definition *)g_tag_instances[tag_index & k_tag_index_mask].bytes;
		s_sound_pitch_range *pitch_range =
			&g_sound_globals_definition->pitch_ranges[sound->pitch_range_base + pitch_range_index];
		s_sound_permutation *first = &g_sound_globals_definition->permutations[pitch_range->first_permutation];

		sound_animation_follow_time(tag_index, object_index, pitch_range_index,
			(s_sound_permutation *)permutation_address - first, *(real *)&playback_time_bits);
	}
}

/* The pragma keeps the calls below out of line, to match the original's code. */
#pragma inline_depth(0)
// Keeps the animation of units in time with their impulse sounds, by the time since each sound's starting game tick.
// Impulse sounds are the ones that scripts and dialogue play once. unit_or_sound_index of an animated slot
// holds the unit. Other slots hold the sound, or NONE on failure or when free.
// Frees the slot when the unit is gone or the sound is more than ten ticks past its calculated end.
// @retail 0x18bf90
void sound_impulse_update_unit_animations(void)
{
	for (long i = 0; i < k_impulse_sound_slot_count; i++)
	{
		s_impulse_sound_slot *slot = &g_object_looping_sound_globals->slots[i];

		if (slot->tracks_unit_animation)
		{
			if (object_try_get(slot->unit_or_sound_index, k_object_unit_mask))
			{
				real elapsed = (real)(g_game_time_globals->game_time - slot->start_time) * g_game_time_globals->seconds_per_tick;
				real duration = sound_permutation_choice_duration(slot->tag_index, &slot->permutation);

				sound_animation_follow_time(slot->tag_index, slot->unit_or_sound_index,
					slot->permutation.pitch_range_index, slot->permutation.permutation_index, elapsed);
				if (!(elapsed > g_game_time_globals->seconds_per_tick * k_sound_animation_tail_ticks + duration))
				{
					continue;
				}
			}
			slot->tag_index = NONE;
			slot->tracks_unit_animation = false;
			slot->unit_or_sound_index = NONE;
		}
	}
}
#pragma inline_depth(255)

/* a bit for each cluster within earshot of a listener, 32 to a dword */
dword g_sound_audible_clusters[k_game_cluster_mask_words];

// Marks each cluster whose travel distance to at least one active listener is below the
// out-of-reach distance. This test leaves blockage between clusters out of the calculation.
// @retail 0x18cb10
void sound_audible_clusters_update(void)
{
	s_structure_bsp_tag *bsp = g_loaded_level_section;
	s_local_camera *listener;
	long listener_index;

	memset(g_sound_audible_clusters, 0,
		((bsp->cluster_count + k_bit_vector_dword_mask) >> k_bit_vector_dword_shift) * sizeof(dword));
	for (listener_index = 0, listener = ((s_local_cameras *)g_sound_system_globals)->cameras;
		listener_index < k_sound_listener_count; listener_index++, listener++)
	{
		if (listener->active && listener->cluster_index != NONE)
		{
			for (long cluster_index = 0; cluster_index < bsp->cluster_count; cluster_index++)
			{
				if (sound_cluster_pair_distance(bsp, cluster_index, listener->cluster_index) < k_sound_out_of_reach_distance)
				{
					g_sound_audible_clusters[cluster_index >> k_bit_vector_dword_shift] |=
						1 << (cluster_index & k_bit_vector_dword_mask);
				}
			}
		}
	}
}

/* A sound scenery object (s_sound_emitter_datum), with what it overrides of its sound's distances and cone.
   Distances are in world units and angles in radians, and they count only if positive. The distance mode and height
   are copied without a sign test. Explicit control bypasses all these overrides. */
struct s_loop_location_object
{
	byte unknown00[0x12c];
	byte distance_mode;	/* e_sound_distance_mode */
	byte unknown12d[3];
	long height;	/* of the column above the object, as real bits */
	real minimum_distance;
	real maximum_distance;
	real inner_cone_angle;
	real outer_cone_angle;
	real outer_cone_gain;	/* decibels, used only if negative */
};

/* Returns the index of the object that the loop plays on, or NONE for any other kind of source. */
PRIVATE inline long loop_location_object_index(s_looping_sound_datum const *sound)
{
	return sound->type == _object_looping_sound_on_object ? sound->source_index : NONE;
}

/* Clears the position and scale when an impact or effect stops or the effect lookup fails. */
PRIVATE __forceinline void loop_location_clear(s_sound_source_location *location)
{
	location->flags |= (long)_sound_location_has_no_position_flag;
	location->scale = 0.0f;
	memset(&location->spatial, 0, sizeof(location->spatial));
	location_find_for_position(&location->spatial.location, g_real_math_origin3d);
	location->spatial.compressed_forward = vector3d_compress(g_real_math_up3d);
}

// Writes a loop's scale, gain and spatialization mode to location. Only ambient loops supply gain.
// Object, impact and effect loops also write a position. Ambient and detached loops leave the position untouched.
// Object loops use a named function for scale unless explicitly controlled.
// Ambient and detached loops need explicit control and a scale before their first update, because they have no object
// whose function could supply it.
// The references to copies of locals are written this way to match the original's code.
// @retail 0x18cbc0
void object_looping_sound_get_location(long looping_sound_index, s_sound_source_location *location)
{
	s_looping_sound_datum *sound = &((s_looping_sound_datum *)g_object_looping_sounds->data)[looping_sound_index & k_record_pool_index_mask];
	byte *definition_flags_low_byte = g_tag_instances[sound->tag_index & k_tag_index_mask].bytes;
	location->flags = 0;
	long gain_bits = *(sound->type == _object_looping_sound_ambient ? &sound->ambient_gain_bits : &g_sound_source_default_gain);
	long const &kept_gain_bits = gain_bits;
	location->gain = kept_gain_bits;
	byte *distance_mode = &location->distance_mode;
	*distance_mode = _sound_distance_from_point;

	// Ambient loops supply a BSP and cluster if known. Impacts and effects supply position and scale.
	switch (sound->type)
	{
	case _object_looping_sound_ambient:
	{
		long cluster = sound->type == _object_looping_sound_ambient ? sound->cluster_index : NONE;
		if (cluster != NONE)
		{
			location->spatial.location.cluster_index = cluster;
			location->spatial.location.leaf_index = NONE;
			long bsp_index = sound->type == _object_looping_sound_ambient ? sound->bsp_index : NONE;
			// Set location->attenuates_across_portals so doors can dampen the sound.
			// Only the high byte is written. Assigning the word bit field changes the generated code.
			((byte *)&location->flags)[1] |= (long)(1 << (_sound_location_attenuates_across_portals_bit - CHAR_BIT));
			location->spatial.location.bsp_index = bsp_index;
		}
		break;
	}
	case _object_looping_sound_on_impact:
		location->spatialization = _sound_spatialization_in_world;
		if (!TEST_FIELD_BIT(sound->is_stop_requested))
			impact_sound_location_get(
				(s_impact *)((byte *)g_impacts->data + (sound->source_index & k_record_pool_index_mask) * (long)sizeof(s_impact)),
				(s_impact_sound_location *)&location->spatial, &location->scale);
		else
			loop_location_clear(location);
		return;
	case _object_looping_sound_on_effect:
		{
			location->spatialization = _sound_spatialization_in_world;
			vector3f forward;
			bool missing_position = true;
			if (!TEST_FIELD_BIT(sound->is_stop_requested))
				missing_position = !effect_get_looping_sound_position(sound->source_index, &location->spatial.position, &forward, &location->scale);
			if (!missing_position)
			{
				location->spatial.compressed_forward = vector3d_compress(&forward);
				location->spatial.velocity = ((s_effect_datum *)g_effects->data)[sound->source_index & k_record_pool_index_mask].velocity;
				location_find_for_position(&location->spatial.location, &location->spatial.position);
			}
			else
				loop_location_clear(location);
			return;
		}
	}

	// Object functions set the scale of loops without explicit control.
	if (!(sound->flags & (1 << _object_looping_sound_explicit_control_bit)))
	{
		long object_index = loop_location_object_index(sound);
		// Sound scenery sets the distance mode and height and can override each distance and cone setting
		// independently.
		if ((1 << sound_object_header(object_index)->type) & k_object_sound_scenery_flag)
		{
			s_loop_location_object *object = (s_loop_location_object *)sound_object_header(sound->source_index)->object;
			location->distance_mode = object->distance_mode;
			location->spatial_overrides.height = object->height;
			if (object->minimum_distance > 0.0f)
			{
				location->flags |= (long)_sound_location_overrides_minimum_distance_flag;
				location->spatial_overrides.minimum_distance = object->minimum_distance;
			}
			if (object->maximum_distance > 0.0f)
			{
				location->flags |= (long)_sound_location_overrides_maximum_distance_flag;
				location->spatial_overrides.maximum_distance = object->maximum_distance;
			}
			if (object->inner_cone_angle > 0.0f)
			{
				location->flags |= (long)_sound_location_overrides_inner_cone_angle_flag;
				location->spatial_overrides.inner_cone_angle = sound_pack_source_angle(object->inner_cone_angle);
			}
			if (object->outer_cone_angle > 0.0f)
			{
				location->flags |= (long)_sound_location_overrides_outer_cone_angle_flag;
				location->spatial_overrides.outer_cone_angle = sound_pack_source_angle(object->outer_cone_angle);
			}
			if (object->outer_cone_gain < 0.0f)
			{
				location->flags |= (long)_sound_location_overrides_outer_cone_gain_flag;
				location->spatial_overrides.outer_cone_gain = object->outer_cone_gain;
			}
		}
		object_find_named_value(loop_location_object_index(sound), sound->function_name, &location->scale);
	}
	else
		location->scale = sound->scale;

	// Attach the loop to the selected marker and decide whether the local player needs a world position.
	// Marker name zero requests the default. A missing marker falls back to the object's first node.
	if (sound->type == _object_looping_sound_on_object)
	{
		long marker_name = _string_id_none;
		if (sound->attachment_index != NONE)
			marker_name = object_definition_attachment_marker(sound->source_index, sound->attachment_index);
		s_object_marker marker;
		long owner = sound->source_index;
		long const &kept_owner = owner;
		object_find_markers(kept_owner, marker_name, &marker, 1, false);
		location->spatial.position = marker.matrix.position;
		location->spatial.compressed_forward = vector3d_compress(&marker.matrix.forward);
		object_root_read_velocities(loop_location_object_index(sound), &location->spatial.velocity, NULL);
		object_get_root_location(loop_location_object_index(sound), &location->spatial.location);
		long audible_object_index = loop_location_object_index(sound);
		char spatialization = _sound_spatialization_in_world;
		sound_adjust_local_player_spatialization(audible_object_index, &spatialization, NULL);
		location->spatialization = spatialization;
		/* In first-person and follow views, the call above takes the position away from a loop on the local player's
		   own unit or on an object attached above or below it. The definition can keep the position there too. Only the
		   low byte of s_looping_sound_tag::flags is read, to match the original's code. */
		if ((*definition_flags_low_byte & _looping_sound_stays_positioned_flag) && !location->spatialization)
		{
			location->spatialization = _sound_spatialization_in_world;
			location->flags |= (long)_sound_location_ambient_flag;
		}
	}
	else
		location->spatialization = _sound_spatialization_none;
	if (TEST_FIELD_BIT(sound->is_active_for_tag))
		location->flags |= (long)_sound_location_unread_flag;
}
