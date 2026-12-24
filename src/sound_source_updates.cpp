// @flags /O2 /Ob1 /arch:SSE /Gr
/* Where sounds play: the callbacks that keep a sound on its object or around the listener, the locations of
   looping sounds and the clusters within earshot. Also moves a unit's animation with the sounds it makes.
   The callback tables are in sound_source_callbacks.cpp. */

#include "base_definitions.h"
#include "globals.h"
#include "sound_sources.h"
#include "sound_cluster_audibility.h"
#include "local_cameras.h"
#include "unit_script_functions.h"
#include "matrix_products.h"
#include "sound_promotions.h"
#include "x87_round.h"
#include <math.h>
#include <string.h>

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

struct s_sound_class_flags
{
	byte unknown00[0xa];
	word flag0 : 1;
	word flag1 : 1;
	word flag2 : 1;
	word flag3 : 1;
	word flag4 : 1;
	word flag5 : 1;
	word flag6 : 1;
	word flag7 : 1;
	word flag8 : 1;
	word flag9 : 1;
	word flag10 : 1;
	word stops_on_source_death : 1;
	word unknown0a : 4;
};

struct s_sound_tag_class
{
	byte unknown00[2];
	char class_index;
};

struct s_unknown_5c;
s_object *object_try_get(long object_index, dword type_mask);
s_unknown_5c *sound_class_by_index(short index);
dword vector3d_compress(vector3f const *vector);
void location_find_for_position(s_location *location, point3f const *point);
char sound_get_object_spatialization_mode(long tag_index, char audible, long object_index, long *local_player_index);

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
// plays one unit from the listener, at that angle in radians from forward toward the left, and is_ambient is
// set.
// @retail 0x18c250
bool __stdcall sound_source_update_directional(long object_index, long tag_index, s_sound_marker const *marker, s_sound_source_location *location)
{
	bool result = object_index == NONE || sound_source_update_object(object_index, tag_index, marker, location);

	if (object_index == NONE || result)
	{
		s_sound_tag *sound = (s_sound_tag *)((s_tag_instance_view *)g_tag_instances)[tag_index & 0xffff].data;
		register long sound_class_index = sound->class_index;
		s_sound_class_view *sound_classes = ((s_sound_globals_view *)g_sound_globals_definition)->classes;
		s_sound_class_spatialization *class_spatialization = sound_class_get_spatialization(
			&sound_classes[sound_class_index]);

		if (class_spatialization && (class_spatialization->flags & 1))
		{
			location->flags |= 1;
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
		if (!TEST_FIELD_BIT(object->body_depleted) || !TEST_FIELD_BIT(((s_sound_class_flags *)sound_class_by_index(sound->class_index))->stops_on_source_death))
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
				if ((1 << object_type) & 3)
				{
					if (unit_is_playing_scripted_animation(object_index))
					{
						location_find_for_position(&object_location, &location->spatial.position);
					}
				}
				/* A door counts as in the cluster on the first player's side of its portal. */
				else if (object_type == 7)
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
				location->audible = sound_get_object_spatialization_mode(tag_index, location->requested_audible, object_index, NULL);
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
	if (g_object_looping_sounds->valid && object_try_get(object_index, 3))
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

/* a cluster of the level: sounds holds the indices of its portals, and sound_count their number */
struct s_sound_cluster_view
{
	byte unknown00[0x8c];
	long sound_count;
	short *sounds;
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
	s_sound_environment_view *environments;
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

	for (long i = 0; i < cluster->sound_count; i++)
	{
		short index = cluster->sounds[i];
		point3f *position = &((s_sound_bsp_view *)g_loaded_level_section)->environments[index].position;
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

struct s_sound_class_play_bits
{
	byte unknown00[8];
	word flag0 : 1;
	word shares_object_voice : 1;
	word unknown08 : 14;
};

struct s_vibration_curve_set;
void unit_animation_apply_sound_curves(long object_index, long tag_index, s_vibration_curve_set *curves, real time);

static inline s_sound_promotion *sound_promotion_get(s_sound_promotion_tag const *sound)
{
	short promotion_index = sound->promotion_index;
	s_sound_promotion *result = NULL;

	if (promotion_index != NONE)
	{
		result = &((s_sound_globals_promotion_view *)g_sound_globals_definition)->promotions[promotion_index];
	}
	return result;
}

// Requests cached animation data for a unit's sound when its class allows voice sharing on the object.
// The two unused arguments are the index of the playing sound and the address of its marker.
// @retail 0x18c630
void __stdcall sound_source_on_voice_start(long object_index, long tag_index, long a, long b)
{
	s_sound_promotion_tag *sound = (s_sound_promotion_tag *)g_tag_instances[tag_index & 0xffff].bytes;

	if (object_try_get(object_index, 3) && TEST_FIELD_BIT(((s_sound_class_play_bits *)sound_class_by_index(sound->class_index))->shares_object_voice))
	{
		short sound_promotion_index = sound->promotion_index;
		s_sound_promotion *promotion = NULL;
		if (sound_promotion_index != NONE)
			promotion = &((s_sound_globals_promotion_view *)g_sound_globals_definition)->promotions[sound_promotion_index];
		if (promotion)
		{
			geometry_cache_block_acquire(&promotion->block, 2);
		}
	}
}

// Drives a unit's animation with the curves stored for a permutation of a sound, if it has any. scale is the
// time in the sound, in seconds.
// @retail 0x18ca20
void __stdcall sound_permutation_apply_unit_curves(long object_index, long tag_index, s_sound_permutation const *permutation, real scale)
{
	s_sound_promotion_tag *sound = (s_sound_promotion_tag *)g_tag_instances[tag_index & 0xffff].bytes;
	short promotion_index = sound->promotion_index;
	s_sound_promotion_entry *entry = &((s_sound_globals_promotion_view *)g_sound_globals_definition)->promotions[promotion_index].data->entries[permutation->entry_index];
	s_sound_promotion_data *data = ((s_sound_globals_promotion_view *)g_sound_globals_definition)->promotions[promotion_index].data;
	long count = entry->data_count;

	if (count > 0 && g_object_looping_sounds->valid && object_try_get(object_index, 3))
	{
		s_sound_promotion_state curves;

		curves.data = data->samples + entry->data_offset;
		curves.count = count;
		unit_animation_apply_sound_curves(object_index, tag_index, (s_vibration_curve_set *)&curves, scale);
	}
}

// Moves the animation of the unit that makes a sound to a time in it, given in seconds as scale: the weight,
// which is stored for each thirtieth of a second, and the curves.
// @retail 0x18c720
void sound_animation_follow_time(long tag_index, long object_index, long set_index, long permutation_index, real scale)
{
	s_sound_promotion_tag *sound = (s_sound_promotion_tag *)g_tag_instances[tag_index & 0xffff].bytes;

	if (!(sound->flags & 2) && TEST_FIELD_BIT(((s_sound_class_play_bits *)sound_class_by_index(sound->class_index))->shares_object_voice))
	{
		short sound_promotion_index = sound->promotion_index;
		s_sound_promotion *promotion = NULL;
		if (sound_promotion_index != NONE)
			promotion = &((s_sound_globals_promotion_view *)g_sound_globals_definition)->promotions[sound_promotion_index];
		if (promotion && (geometry_cache_block_acquire(&promotion->block, 2) || promotion->count > 0))
		{
			s_sound_permutation_set *set = &((s_sound_globals_promotion_view *)g_sound_globals_definition)->sets[sound->permutation_base + set_index];

			unit_animation_smooth_sound_weight(object_index, sound_permutation_sample_weight(tag_index, (short)set_index, (short)permutation_index, real_to_long(scale * 30.0f)));
			sound_permutation_apply_unit_curves(object_index, tag_index, &((s_sound_globals_promotion_view *)g_sound_globals_definition)->permutations[set->first_permutation + permutation_index], scale);
		}
	}
}

// Moves the animation of a unit to where the voice of its sound is. permutation is the address of the
// permutation that plays, and scale holds the bits of the time in it, a float in seconds.
// @retail 0x18c6a0
void __stdcall sound_source_on_voice_update(long object_index, long unused, long tag_index, long set_index, long permutation, long scale)
{
	if (object_index != NONE && permutation && object_try_get(object_index, 3))
	{
		s_sound_promotion_tag *sound = (s_sound_promotion_tag *)g_tag_instances[tag_index & 0xffff].bytes;
		s_sound_permutation_set *set = &((s_sound_globals_promotion_view *)g_sound_globals_definition)->sets[sound->permutation_base + set_index];
		s_sound_permutation *first = &((s_sound_globals_promotion_view *)g_sound_globals_definition)->permutations[set->first_permutation];

		sound_animation_follow_time(tag_index, object_index, set_index, (s_sound_permutation *)permutation - first, *(real *)&scale);
	}
}

/* defined in sound_permutations.cpp */
real sound_permutation_reference_duration(long definition_index, s_sound_permutation_reference const *reference);

/* The pragma keeps the calls below out of line, to match the original's code. */
#pragma inline_depth(0)
// Updates unit animations for active impulse slots. A slot is freed when the unit is gone or more than
// ten ticks have passed since the sound ended. In an active slot, source_index identifies the unit and
// end_time holds the tick at which the sound began.
// @retail 0x18bf90
void sound_impulse_update_unit_animations(void)
{
	for (long i = 0; i < 16; i++)
	{
		s_looping_sound_slot *slot = &g_object_looping_sound_globals->slots[i];

		if (slot->active)
		{
			if (object_try_get(slot->source_index, 3))
			{
				real elapsed = (real)(g_game_time_globals->game_time - slot->end_time) * g_game_time_globals->rate;
				real duration = sound_permutation_reference_duration(slot->datum_index, &slot->permutation);

				sound_animation_follow_time(slot->datum_index, slot->source_index, slot->permutation.pitch_range_index, slot->permutation.permutation_index, elapsed);
				if (!(elapsed > g_game_time_globals->rate * 10.0f + duration))
				{
					continue;
				}
			}
			slot->datum_index = NONE;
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
	s_sound_listener_view listeners[4];
};

struct s_sound_system_clock_view;
extern s_sound_system_clock_view *g_sound_system_globals;

/* a bit for each cluster within earshot of a listener */
dword g_sound_audible_clusters[16];

// Marks the clusters from which sound reaches an active listener. A distance of 256 stands for out of reach.
// @retail 0x18cb10
void sound_audible_clusters_update(void)
{
	s_structure_bsp_view *bsp = (s_structure_bsp_view *)g_loaded_level_section;
	s_sound_listener_view *listener;
	long listener_index;

	memset(g_sound_audible_clusters, 0, ((bsp->cluster_count + 31) >> 5) * sizeof(dword));
	for (listener_index = 0, listener = ((s_sound_system_listeners_view *)g_sound_system_globals)->listeners; listener_index < 4; listener_index++, listener++)
	{
		if (listener->active && listener->cluster_index != NONE)
		{
			for (long cluster_index = 0; cluster_index < bsp->cluster_count; cluster_index++)
			{
				if (sound_cluster_pair_distance(bsp, cluster_index, listener->cluster_index) < 256.0f)
				{
					g_sound_audible_clusters[cluster_index >> 5] |= 1 << (cluster_index & 31);
				}
			}
		}
	}
}

#include "object_markers.h"
#include "object_queries.h"

extern long const g_sound_source_default_gain;
extern s_record_pool *g_effects;
extern s_record_pool *g_impacts;
struct s_impact;
struct s_impact_sound_location;
void impact_sound_location_get(s_impact const *impact, s_impact_sound_location *location, real *scale);
bool effect_get_looping_sound_position(long effect_index, point3f *point, vector3f *forward, real *scale);
bool __stdcall object_find_named_value(long object_index, long name, real *value);
long object_definition_attachment_marker(long object_index, short entry_index);
short sound_pack_source_angle(real angle);
void sound_adjust_local_player_spatialization(long object_index, char *audible, long *local_player_index);

/* A looping sound. Its type is 0 for ambient, 1 on an object, 2 on an impact, 3 on an effect and 4 for
   detached. owner is the index of what it follows. An ambient sound keeps its gain there, in decibels as
   float bits, and a detached one the tick at which it ends. */
struct s_loop_location_datum
{
	short salt;
	byte field_2;
	char type;
	union
	{
		word flags;
		struct { word flag0 : 1; word stop_requested : 1; word field_4_2 : 3; word is_active_for_tag : 1; };
	};
	short marker;
	real scale;
	long tag;
	long owner;
	union { long name; struct { char source; char listener; short cluster; }; };
};

/* a sound scenery object, with what it overrides of its sound's distances and cone */
struct s_loop_location_object
{
	byte field_0[0x12c];
	byte distance_mode;
	byte field_12d[3];
	long height;
	real minimum_distance;
	real maximum_distance;
	real inner_cone_angle;
	real outer_cone_angle;
	real outer_cone_gain;
};

PRIVATE inline long loop_location_object_index(s_loop_location_datum const *sound)
{
	return sound->type == 1 ? sound->owner : NONE;
}

/* Clears the position and scale when an impact or effect stops or the effect lookup fails. */
PRIVATE __forceinline void loop_location_clear(s_sound_source_location *location)
{
	location->flags |= 2;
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
	long top = *(sound->type == 0 ? &sound->owner : &g_sound_source_default_gain);
	long const &kept_top = top;
	location->gain = kept_top;
	byte *unknown02 = &location->distance_mode;
	*unknown02 = 0;
	switch (sound->type)
	{
	case 0:
	{
		long cluster = sound->type == 0 ? sound->cluster : NONE;
		if (cluster != NONE)
		{
			location->spatial.location.cluster_index = cluster;
			location->spatial.location.leaf_index = NONE;
			long listener = sound->type == 0 ? sound->listener : NONE;
			/* bit 12: the doors between this cluster and the listener dampen the sound */
			((byte *)&location->flags)[1] |= 0x10;
			location->spatial.location.bsp_index = listener;
		}
		break;
	}
	case 2:
		location->audible = 1;
		if (!TEST_FIELD_BIT(sound->stop_requested))
			impact_sound_location_get((s_impact *)((byte *)g_impacts->data + (sound->owner & 0xffff) * 0xa0),
				(s_impact_sound_location *)&location->spatial, &location->scale);
		else loop_location_clear(location);
		return;
	case 3:
		{
			location->audible = 1;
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
			else loop_location_clear(location);
			return;
		}
	}
	if (!(sound->flags & 1))
	{
		long object_index = loop_location_object_index(sound);
		/* sound scenery */
		if ((1 << sound_object_header(object_index)->type) & 0x400)
		{
			s_loop_location_object *object = (s_loop_location_object *)sound_object_header(sound->owner)->object;
			location->distance_mode = object->distance_mode;
			*(long *)(location->spatial_overrides) = object->height;
			if (object->minimum_distance > 0.0f) { location->flags |= 4; *(real *)(location->spatial_overrides + 4) = object->minimum_distance; }
			if (object->maximum_distance > 0.0f) { location->flags |= 8; *(real *)(location->spatial_overrides + 8) = object->maximum_distance; }
			if (object->inner_cone_angle > 0.0f) { location->flags |= 0x10; *(short *)(location->spatial_overrides + 0xc) = sound_pack_source_angle(object->inner_cone_angle); }
			if (object->outer_cone_angle > 0.0f) { location->flags |= 0x20; *(short *)(location->spatial_overrides + 0xe) = sound_pack_source_angle(object->outer_cone_angle); }
			if (object->outer_cone_gain < 0.0f) { location->flags |= 0x40; *(real *)(location->spatial_overrides + 0x10) = object->outer_cone_gain; }
		}
		object_find_named_value(loop_location_object_index(sound), sound->name, &location->scale);
	}
	else location->scale = sound->scale;
	if (sound->type == 1)
	{
		long marker_name = 0;
		if (sound->marker != NONE) marker_name = object_definition_attachment_marker(sound->owner, sound->marker);
		s_object_marker marker;
		long owner = sound->owner;
		long const &kept_owner = owner;
		object_find_markers(kept_owner, marker_name, &marker, 1, false);
		location->spatial.position = marker.matrix.position;
		location->spatial.compressed_forward = vector3d_compress(&marker.matrix.forward);
		object_root_read_velocities(loop_location_object_index(sound), &location->spatial.velocity, NULL);
		object_get_root_location(loop_location_object_index(sound), &location->spatial.location);
		long audible_object_index = loop_location_object_index(sound);
		char audible = 1;
		sound_adjust_local_player_spatialization(audible_object_index, &audible, NULL);
		location->audible = audible;
		/* Flag 8 restores positioning for the local unit and objects above or below it. */
		if ((*definition & 8) && !location->audible)
		{
			location->audible = 1;
			location->flags |= 1;
		}
	}
	else location->audible = 0;
	if (TEST_FIELD_BIT(sound->is_active_for_tag)) location->flags |= 0x400;
}
