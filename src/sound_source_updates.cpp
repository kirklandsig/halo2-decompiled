// @flags /O2 /Ob1 /arch:SSE /Gr
/* Where sounds play: the callbacks that keep a sound on its object or around the listener, the locations of
   looping sounds and the clusters within earshot. Also moves a unit's animation with the sounds it makes.
   The callback tables are in sound_source_callbacks.cpp. */

#include "object_kinds.h"
#include "base_definitions.h"
#include "sound_spatialization.h"
#include "globals.h"
#include "sound_sources.h"
#include "sound_cluster_audibility.h"
#include "local_cameras.h"
#include "unit_script_functions.h"
#include "matrix_products.h"
#include "sound_animation_data.h"
#include "x87_round.h"
#include <math.h>
#include <string.h>

#include "sound_source_updates.h"
#include "sound_class_definitions.h"
#include "vector3d_compression.h"
#include "structure_location.h"
#include "looping_sound_tag_control.h"
#include "unit_animation_layer_sampling.h"
#include "sound_permutations.h"
#include "hs_game_evaluators.h"
#include "effects.h"
#include "game_state_module_callbacks.h"
#include "impacts.h"
#include "effect_instances.h"
#include "object_function_lookup.h"
#include "object_transforms.h"
#include "object_looping_sound_lifecycle.h"
#include "object_looping_sound_playback.h"
#include "looping_sounds.h"
#include "sound_playback.h"
#include "sound_permutation_timing.h"

/* an object, as the sound source code reads it */
struct s_sound_object_view
{
	byte unknown00[0x10a];
	word flag0 : 1;
	word flag1 : 1;
	word body_depleted : 1;
	word unknown10a : 13;
	byte unknown10c[0x1da - 0x10c];
	short machine_index;
};

struct s_sound_object_header
{
	byte unknown00[3];
	byte type;
	byte unknown04[4];
	s_sound_object_view *object;
};

struct s_sound_tag_class
{
	byte unknown00[2];
	char sound_class_index;
};

struct s_unknown_5c;
s_object *object_try_get(long object_index, dword type_mask);

static inline s_sound_object_header *sound_object_header(long object_index)
{
	return (s_sound_object_header *)g_object_headers->data + (object_index & 0xffff);
}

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

static inline vector3f *cross3f(vector3f const *a, vector3f const *b, vector3f *result)
{
	result->i = b->k * a->j - a->k * b->j;
	result->j = a->k * b->i - a->i * b->k;
	result->k = a->i * b->j - a->j * b->i;
	return result;
}

/* Turns a vector about an axis at right angles to it. The two locals are written this way to match the
   original's code. */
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

// Updates a sound from its object, if it has one. A sound class can give an angle instead: the sound then
// plays one unit from the listener, at that angle in radians from forward toward the left, and counts as
// ambient.
// @retail 0x18c250
bool __stdcall sound_source_update_directional(long object_index, long tag_index, s_sound_marker const *marker, s_sound_source_location *location)
{
	bool result = object_index == NONE || sound_source_update_object(object_index, tag_index, marker, location);

	if (object_index == NONE || result)
	{
		s_sound_tag *sound = (s_sound_tag *)((s_tag_instance_view *)g_tag_instances)[tag_index & 0xffff].data;
		register long playback_bounds_index = sound->playback_bounds_index;
		s_sound_bounds_spatialization_view *playback_bounds = ((s_sound_globals_view *)g_sound_globals_definition)->playback_bounds;
		s_sound_spatialization_settings *class_spatialization = sound_bounds_get_spatialization(
			&playback_bounds[playback_bounds_index]);

		if (class_spatialization && (class_spatialization->flags & _sound_placement_angle_flag))
		{
			location->flags |= _sound_location_ambient_flag;
			location->spatial.velocity = *g_real_math_zero_vector3d;
			location->spatial.position = *(point3f *)g_real_math_forward3d;
			vector3d_rotate_about_axis((vector3f *)&location->spatial.position, g_real_math_up3d, (real)sin(class_spatialization->angle), (real)cos(class_spatialization->angle));
			result = true;
		}
	}
	return result;
}

// Places a sound at its marker on an object: position, direction, velocity, location and spatialization mode.
// Returns false when the object is gone, hidden or outside all clusters, or when its body is depleted and the
// class of the sound stops with its source.
// @retail 0x18c3b0
bool __stdcall sound_source_update_object(long object_index, long tag_index, s_sound_marker const *marker, s_sound_source_location *location)
{
	bool result = false;
	s_sound_object_view *object = (s_sound_object_view *)object_try_get(object_index, NONE);

	if (object && !object_or_parent_hidden(object_index))
	{
		s_sound_tag_class *sound = (s_sound_tag_class *)g_tag_instances[tag_index & 0xffff].bytes;
		if (!TEST_FIELD_BIT(object->body_depleted) || !TEST_FIELD_BIT(sound_class_by_index(sound->sound_class_index)->stops_on_source_death))
		{
			s_location object_location;
			object_get_root_location(object_index, &object_location);

			if (object_location.cluster_index != NONE)
			{
				long object_type = sound_object_header(object_index)->type;
				transform4x3f *matrix = object_node_transform(object_index, marker->node_index < 0xff ? marker->node_index : 0);
				vector3f forward;

				transform4x3f_apply_point(matrix, &marker->position, &location->spatial.position);
				location->spatial.compressed_forward = vector3d_compress(transform4x3f_apply_normal(matrix, &marker->forward, &forward));
				object_root_read_velocities(object_index, &location->spatial.velocity, NULL);

				/* For a unit in a scripted animation, the location is that of the sound itself. */
				if ((1 << object_type) & k_object_unit_mask)
				{
					if (unit_is_playing_scripted_animation(object_index))
					{
						location_find_for_position(&object_location, &location->spatial.position);
					}
				}
				/* A door counts as in the cluster on the first player's side of its portal. */
				else if (object_type == _object_kind_machine)
				{
					s_sound_object_view *machine = sound_object_header(object_index)->object;
					if (machine->machine_index != NONE)
					{
						s_local_camera *camera = local_camera_get_first_player();
						if (camera && camera->active)
						{
							short camera_index = camera->index;
							if (camera_index != NONE)
							{
								s_structure_bsp_view *bsp = (s_structure_bsp_view *)g_loaded_level_section;
								long audibility_index = sound_find_door_by_machine(bsp, machine->machine_index);
								if (audibility_index != NONE)
								{
									long row = sound_door_get_cluster_side(camera_index, bsp, audibility_index);
									if (row != NONE)
									{
										object_location.cluster_index = bsp->sound_clusters[row + 18 * bsp->cluster_map->indices[(word)machine->machine_index]];
									}
								}
							}
						}
					}
				}

				location->spatial.location = object_location;
				location->spatialization = sound_get_object_spatialization_mode(tag_index, location->requested_spatialization, object_index, NULL);
				result = true;
			}
		}
	}
	return result;
}

struct s_sound_unit_view
{
	byte unknown00[0x208];
	real sound_value;
};

// Moves the weight of a unit's sound animation toward a target by at most 0.3 for each call.
// @retail 0x18c9b0
void unit_animation_smooth_sound_weight(long object_index, real target)
{
	if (g_object_looping_sounds->valid && object_try_get(object_index, k_object_unit_mask))
	{
		real *value = &((s_sound_unit_view *)sound_object_header(object_index)->object)->sound_value;
		real delta = target - *value;

		if (delta < -0.3f)
		{
			delta = -0.3f;
		}
		else if (delta > 0.3f)
		{
			delta = 0.3f;
		}
		*value += delta;
	}
}

/* Each cluster lists the portals along its boundary. */
struct s_sound_cluster_view
{
	byte unknown00[0x8c];
	long portal_count;
	short *portal_indices;
	byte unknown94[0xb0 - 0x94];
};

/* a portal between two clusters, with its center */
struct s_sound_environment_view
{
	byte unknown00[8];
	point3f position;
	byte unknown14[0x24 - 0x14];
};

struct s_sound_bsp_view
{
	byte unknown00[0x60];
	s_sound_environment_view *portals;
	byte unknown64[0xa0 - 0x64];
	s_sound_cluster_view *clusters;
};

// Finds the portal of a cluster whose center is nearest to a point. Returns its index and its distance, or
// NONE and the largest float for a cluster without portals.
// @retail 0x18cfd0
long sound_cluster_find_nearest_portal(long cluster_index, point3f const *point, real *distance)
{
	long result = NONE;
	*distance = 3.4028235e38f;

	s_sound_cluster_view *cluster = &((s_sound_bsp_view *)g_loaded_level_section)->clusters[cluster_index];

	for (long i = 0; i < cluster->portal_count; i++)
	{
		short index = cluster->portal_indices[i];
		point3f *position = &((s_sound_bsp_view *)g_loaded_level_section)->portals[index].position;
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

static inline s_sound_animation_block *sound_animation_block_get(s_sound_animation_tag_view const *sound)
{
	short animation_data_index = sound->animation_data_index;
	s_sound_animation_block *result = NULL;

	if (animation_data_index != NONE)
	{
		result = &((s_sound_globals_animation_view *)g_sound_globals_definition)->sound_animations[animation_data_index];
	}
	return result;
}

// Requests cached animation data for a unit's sound when its class allows voice sharing on the object.
// The two unused arguments are the index of the playing sound and the address of its marker.
// @retail 0x18c630
void __stdcall sound_source_on_voice_start(long object_index, long tag_index, long a, long b)
{
	s_sound_animation_tag_view *sound = (s_sound_animation_tag_view *)g_tag_instances[tag_index & 0xffff].bytes;

	if (object_try_get(object_index, k_object_unit_mask) && TEST_FIELD_BIT(sound_class_by_index(sound->sound_class_index)->shares_object_voice))
	{
		short animation_data_index = sound->animation_data_index;
		s_sound_animation_block *animation_block = NULL;
		if (animation_data_index != NONE)
			animation_block = &((s_sound_globals_animation_view *)g_sound_globals_definition)->sound_animations[animation_data_index];
		if (animation_block)
		{
			geometry_cache_block_acquire(&animation_block->block, 2);
		}
	}
}

// Drives a unit's animation with the curves stored for a permutation of a sound, if it has any. scale is the
// time in the sound, in seconds.
// @retail 0x18ca20
void __stdcall sound_permutation_apply_unit_curves(long object_index, long tag_index, s_sound_permutation const *permutation, real scale)
{
	s_sound_animation_tag_view *sound = (s_sound_animation_tag_view *)g_tag_instances[tag_index & 0xffff].bytes;
	short animation_data_index = sound->animation_data_index;
	s_sound_animation_entry *entry = &((s_sound_globals_animation_view *)g_sound_globals_definition)->sound_animations[animation_data_index].data->entries[permutation->entry_index];
	s_sound_animation_data *data = ((s_sound_globals_animation_view *)g_sound_globals_definition)->sound_animations[animation_data_index].data;
	long count = entry->data_count;

	if (count > 0 && g_object_looping_sounds->valid && object_try_get(object_index, k_object_unit_mask))
	{
		s_sound_animation_state curves;

		curves.data = data->samples + entry->data_offset;
		curves.count = count;
		unit_animation_apply_sound_curves(object_index, tag_index, (s_sound_animation_curve_set *)&curves, scale);
	}
}

// Moves the animation of the unit that makes a sound to a time in it, given in seconds as scale: the weight,
// which is stored for each thirtieth of a second, and the curves.
// @retail 0x18c720
void sound_animation_follow_time(long tag_index, long object_index, long set_index, long permutation_index, real scale)
{
	s_sound_animation_tag_view *sound = (s_sound_animation_tag_view *)g_tag_instances[tag_index & 0xffff].bytes;

	if (!(sound->flags & _sound_definition_leaves_unit_still_flag) && TEST_FIELD_BIT(sound_class_by_index(sound->sound_class_index)->shares_object_voice))
	{
		short animation_data_index = sound->animation_data_index;
		s_sound_animation_block *animation_block = NULL;
		if (animation_data_index != NONE)
			animation_block = &((s_sound_globals_animation_view *)g_sound_globals_definition)->sound_animations[animation_data_index];
		if (animation_block && (geometry_cache_block_acquire(&animation_block->block, 2) || animation_block->count > 0))
		{
			s_sound_permutation_set *set = &((s_sound_globals_animation_view *)g_sound_globals_definition)->sets[sound->pitch_range_base + set_index];

			unit_animation_smooth_sound_weight(object_index, sound_permutation_sample_weight(tag_index, (short)set_index, (short)permutation_index, real_to_long(scale * 30.0f)));
			sound_permutation_apply_unit_curves(object_index, tag_index, &((s_sound_globals_animation_view *)g_sound_globals_definition)->permutations[set->first_permutation + permutation_index], scale);
		}
	}
}

// Moves the animation of a unit to where the voice of its sound is. permutation is the address of the
// permutation that plays, and scale holds the bits of the time in it, a float in seconds.
// @retail 0x18c6a0
void __stdcall sound_source_on_voice_update(long object_index, long unused, long tag_index, long set_index, long permutation, long scale)
{
	if (object_index != NONE && permutation && object_try_get(object_index, k_object_unit_mask))
	{
		s_sound_animation_tag_view *sound = (s_sound_animation_tag_view *)g_tag_instances[tag_index & 0xffff].bytes;
		s_sound_permutation_set *set = &((s_sound_globals_animation_view *)g_sound_globals_definition)->sets[sound->pitch_range_base + set_index];
		s_sound_permutation *first = &((s_sound_globals_animation_view *)g_sound_globals_definition)->permutations[set->first_permutation];

		sound_animation_follow_time(tag_index, object_index, set_index, (s_sound_permutation *)permutation - first, *(real *)&scale);
	}
}

/* The pragma keeps the calls below out of line, to match the original's code. */
#pragma inline_depth(0)
// Updates unit animations for active impulse slots. A slot is freed when the unit is gone or more than
// ten ticks have passed since the sound ended. The slot identifies its unit and starting game tick.
// @retail 0x18bf90
void sound_impulse_update_unit_animations(void)
{
	for (long i = 0; i < k_impulse_sound_slot_count; i++)
	{
		s_impulse_sound_slot *slot = &g_object_looping_sound_globals->slots[i];

		if (slot->active)
		{
			if (object_try_get(slot->source_index, k_object_unit_mask))
			{
				real elapsed = (real)(g_game_time_globals->game_time - slot->start_time) * g_game_time_globals->seconds_per_tick;
				real duration = sound_permutation_choice_duration(slot->tag_index, &slot->permutation);

				sound_animation_follow_time(slot->tag_index, slot->source_index, slot->permutation.pitch_range_index, slot->permutation.permutation_index, elapsed);
				if (!(elapsed > g_game_time_globals->seconds_per_tick * 10.0f + duration))
				{
					continue;
				}
			}
			slot->tag_index = NONE;
			slot->active = false;
			slot->source_index = NONE;
		}
	}
}
#pragma inline_depth(255)

/* a listener of the sound system */
struct s_sound_listener_view
{
	long leaf_index;
	short cluster_index;
	bool active;
	byte unknown07[0x48 - 7];
};

struct s_sound_system_listeners_view
{
	byte unknown00[0x88];
	s_sound_listener_view listeners[k_sound_listener_count];
};

struct s_sound_system_clock_view;

/* a bit for each cluster within earshot of a listener */
dword g_sound_audible_clusters[16];

// Marks the clusters from which sound reaches an active listener.
// @retail 0x18cb10
void sound_audible_clusters_update(void)
{
	s_structure_bsp_view *bsp = (s_structure_bsp_view *)g_loaded_level_section;
	s_sound_listener_view *listener;
	long listener_index;

	memset(g_sound_audible_clusters, 0, ((bsp->cluster_count + 31) >> 5) * sizeof(dword));
	for (listener_index = 0, listener = ((s_sound_system_listeners_view *)g_sound_system_globals)->listeners; listener_index < k_sound_listener_count; listener_index++, listener++)
	{
		if (listener->active && listener->cluster_index != NONE)
		{
			for (long cluster_index = 0; cluster_index < bsp->cluster_count; cluster_index++)
			{
				if (sound_cluster_pair_distance(bsp, cluster_index, listener->cluster_index) < k_sound_out_of_reach_distance)
				{
					g_sound_audible_clusters[cluster_index >> 5] |= 1 << (cluster_index & 31);
				}
			}
		}
	}
}

#include "object_markers.h"
#include "object_queries.h"

/* A looping sound (s_looping_sound). owner is the index of what it follows. An ambient sound keeps its gain there, in decibels as
   float bits, and a detached one the tick at which it ends. */
struct s_loop_location_datum
{
	short salt;
	byte playback_state;
	char type;	/* e_object_looping_sound_type */
	union
	{
		word flags;
		struct
		{
			word uses_explicit_control : 1;
			word stop_requested : 1;
			word unknown04_2 : 3;
			word is_active_for_tag : 1;
		};
	};
	short marker;
	real scale;
	long tag;
	long owner;
	union
	{
		long name;
		struct
		{
			char source;
			char bsp_index;
			short cluster;
		};
	};
};

/* a sound scenery object, with what it overrides of its sound's distances and cone */
struct s_loop_location_object
{
	byte unknown00[0x12c];
	byte distance_mode;
	byte unknown12d[3];
	long height;
	real minimum_distance;
	real maximum_distance;
	real inner_cone_angle;
	real outer_cone_angle;
	real outer_cone_gain;
};

PRIVATE inline long loop_location_object_index(s_loop_location_datum const *sound)
{
	return sound->type == _object_looping_sound_on_object ? sound->owner : NONE;
}

/* Clears the position and scale when an impact or effect stops or the effect lookup fails. */
PRIVATE __forceinline void loop_location_clear(s_sound_source_location *location)
{
	location->flags |= _sound_location_has_no_position_flag;
	location->scale = 0.0f;
	memset(&location->spatial, 0, sizeof(location->spatial));
	location_find_for_position(&location->spatial.location, g_real_math_origin3d);
	location->spatial.compressed_forward = vector3d_compress(g_real_math_up3d);
}

// Works out where a looping sound plays, its scale and gain, and its spatialization mode, from what it
// follows. The references to copies of locals are written this way to match the original's code.
// @retail 0x18cbc0
void object_looping_sound_get_location(long looping_sound_index, s_sound_source_location *location)
{
	s_loop_location_datum *sound = &((s_loop_location_datum *)g_object_looping_sounds->data)[looping_sound_index & 0xffff];
	byte *definition = g_tag_instances[sound->tag & 0xffff].bytes;
	location->flags = 0;
	long top = *(sound->type == _object_looping_sound_ambient ? &sound->owner : &g_sound_source_default_gain);
	long const &kept_top = top;
	location->gain = kept_top;
	byte *distance_mode = &location->distance_mode;
	*distance_mode = _sound_distance_from_point;
	/* An ambient loop is in a cluster. Those of impacts and effects know their place and are done here. */
	switch (sound->type)
	{
	case _object_looping_sound_ambient:
	{
		long cluster = sound->type == _object_looping_sound_ambient ? sound->cluster : NONE;
		if (cluster != NONE)
		{
			location->spatial.location.cluster_index = cluster;
			location->spatial.location.leaf_index = NONE;
			long bsp_index = sound->type == _object_looping_sound_ambient ? sound->bsp_index : NONE;
			/* The doors between this cluster and the listener dampen the sound. */
			((byte *)&location->flags)[1] |= 1 << (_sound_location_attenuates_across_portals_bit - 8);
			location->spatial.location.bsp_index = bsp_index;
		}
		break;
	}
	case _object_looping_sound_on_impact:
		location->spatialization = _sound_spatialization_in_world;
		if (!TEST_FIELD_BIT(sound->stop_requested))
			impact_sound_location_get((s_impact *)((byte *)g_impacts->data + (sound->owner & 0xffff) * 0xa0),
				(s_impact_sound_location *)&location->spatial, &location->scale);
		else
			loop_location_clear(location);
		return;
	case _object_looping_sound_on_effect:
		{
			location->spatialization = _sound_spatialization_in_world;
			vector3f forward;
			bool failed = true;
			if (!TEST_FIELD_BIT(sound->stop_requested))
				failed = !effect_get_looping_sound_position(sound->owner, &location->spatial.position, &forward, &location->scale);
			if (!failed)
			{
				location->spatial.compressed_forward = vector3d_compress(&forward);
				location->spatial.velocity = *(vector3f *)((byte *)g_effects->data + (sound->owner & 0xffff) * 0x190 + 0x30);
				location_find_for_position(&location->spatial.location, &location->spatial.position);
			}
			else
				loop_location_clear(location);
			return;
		}
	}
	/* the scale: a function of the object, unless it is under explicit control */
	if (!(sound->flags & (1 << _object_looping_sound_explicit_control_bit)))
	{
		long object_index = loop_location_object_index(sound);
		/* sound scenery */
		if ((1 << sound_object_header(object_index)->type) & k_object_sound_scenery_flag)
		{
			s_loop_location_object *object = (s_loop_location_object *)sound_object_header(sound->owner)->object;
			location->distance_mode = object->distance_mode;
			location->spatial_overrides.height = object->height;
			if (object->minimum_distance > 0.0f)
			{
				location->flags |= _sound_location_overrides_minimum_distance_flag;
				location->spatial_overrides.minimum_distance = object->minimum_distance;
			}
			if (object->maximum_distance > 0.0f)
			{
				location->flags |= _sound_location_overrides_maximum_distance_flag;
				location->spatial_overrides.maximum_distance = object->maximum_distance;
			}
			if (object->inner_cone_angle > 0.0f)
			{
				location->flags |= _sound_location_overrides_inner_cone_angle_flag;
				location->spatial_overrides.inner_cone_angle = sound_pack_source_angle(object->inner_cone_angle);
			}
			if (object->outer_cone_angle > 0.0f)
			{
				location->flags |= _sound_location_overrides_outer_cone_angle_flag;
				location->spatial_overrides.outer_cone_angle = sound_pack_source_angle(object->outer_cone_angle);
			}
			if (object->outer_cone_gain < 0.0f)
			{
				location->flags |= _sound_location_overrides_outer_cone_gain_flag;
				location->spatial_overrides.outer_cone_gain = object->outer_cone_gain;
			}
		}
		object_find_named_value(loop_location_object_index(sound), sound->name, &location->scale);
	}
	else
		location->scale = sound->scale;
	/* the place: a marker of the object, or none */
	if (sound->type == _object_looping_sound_on_object)
	{
		long marker_name = 0;
		if (sound->marker != NONE)
			marker_name = object_definition_attachment_marker(sound->owner, sound->marker);
		s_object_marker marker;
		long owner = sound->owner;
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
		/* The definition can ask for a position on the local unit and objects above or below it as well. */
		if ((*definition & _looping_sound_stays_positioned_flag) && !location->spatialization)
		{
			location->spatialization = _sound_spatialization_in_world;
			location->flags |= _sound_location_ambient_flag;
		}
	}
	else
		location->spatialization = _sound_spatialization_none;
	if (TEST_FIELD_BIT(sound->is_active_for_tag))
		location->flags |= _sound_location_unread_flag;
}
