// @flags /O2 /arch:SSE /Gr
/* An effect starts on an object, at given markers or at an impact and plays the
   events of its tag one after the other. Each event has a delay and a duration, creates parts (sounds,
   lights, objects, damage, decals) and feeds particle systems, at locations that come from markers. */

#include "cluster_mask_storage.h"
#include "view_context_storage.h"
#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "effects.h"
#include "location_zones.h"
#include "object_markers.h"
#include "effect_new_from_impact.h"
#include "sound_sources.h"
#include <string.h>
#include "normalize3d.h"
#include "matrix_transform.h"
#include "vector_products.h"

s_record_pool *g_particle_location_pool;
s_record_pool *g_particle_emitter_pool;
s_record_pool *g_particle_pool;
s_record_pool *g_particle_system_pool;
s_record_pool *g_effects;
s_record_pool *g_effect_locations;

/* the direction of the marker that faces down (vector_basis_and_quaternion.cpp) */
extern vector3f *g_real_math_down3d;

/* the source of the effect being started (s_effect_parameters::source), which its decals are given */
s_effect_source *g_effect_current_source;
/* lets effects on bipeds that are long dead use their other set of parts; scripts can set it */
bool g_effect_dead_biped_parts_enabled;

struct s_object;
s_object *object_try_get(long object_index, dword type_mask);
bool object_or_parent_hidden(long object_index);
point3f *object_get_world_position(long object_index, point3f *result);
byte *record_pool_lookup(s_record_pool *data, long datum_index);
long looping_sound_attach_to_effect(long tag_index, long value);
void location_find_for_position(s_location *location, point3f const *point);
void liquid_set_opacity_on_object(long tag_index, long object_index, real value);
real random_real_between(dword *seed, char const *file, long line, real lower_bound, real upper_bound);
int __fastcall matrix4x3_concatenate(transform4x3f const *a, transform4x3f const *b, transform4x3f *result);
transform4x3f *first_person_node_matrix_pointer(long group_index, long key, short node_index);
void first_person_node_matrix_to_world(long group_index, long key, short node_index, transform4x3f *out);

/* the parts of an object and its header that the effects read; bit 0 of the header's flags: active */
struct s_effect_object_header
{
	short identifier;
	byte flags;
	byte type;
	byte unknown04[4];
	byte *object;
};

struct s_effect_attachment
{
	byte type;
	byte unknown01[3];
	long index;
};

struct s_effect_object
{
	long tag_index;
	dword : 8;
	dword is_in_clusters : 1;
	dword : 23;
	byte unknown08[0x28 - 8];
	s_location location;
	point3f bounding_center;
	real bounds_radius;
	byte unknown40[0x64 - 0x40];
	point3f position;
	byte unknown70[0x88 - 0x70];
	vector3f velocity;
	byte unknown94[0xc2 - 0x94];
	/* set to the owner of an effect whose acceleration pushes the object: team, player and object */
	short owner_unknown8;
	long owner_unknown0;
	long owner_unknown4;
	byte unknowncc[0x10a - 0xcc];
	word unknown10a_0 : 2;
	word has_died : 1;
	word : 13;
	byte unknown10c[0x116 - 0x10c];
	short nodes_offset;
	byte unknown118[4];
	short attachments_size;
	short attachments_offset;
	byte unknown120[0x13c - 0x120];
	long player_index;
	byte unknown140[0x2e0 - 0x140];
	long death_time;
};

struct s_effect_object_definition
{
	byte unknown00[2];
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
	word flag11 : 1;
	word flag12 : 1;
	word suppresses_object_parts : 1;
	word : 2;
};

/* a marker of an object, as object_find_markers gives it: relative to its node and in the world */
struct s_effect_object_marker
{
	short node_index;
	byte unknown02[2];
	transform4x3f matrix;
	transform4x3f world_matrix;
	byte unknown6c[4];
};

/* a marker of a first person weapon has the same layout as s_effect_object_marker */
struct s_first_person_marker;
short first_person_weapon_get_markers_internal(long weapon_index, long marker_name, s_first_person_marker *markers, short marker_count);

/* The zones of the structure. The low 7 bits of a cluster's zone byte select its zone, 0xff is none. With the
   top bit set only the part of the cluster below the zone's plane belongs to the zone. */
struct s_effect_zone_cluster
{
	byte unknown00[0x70];
	byte zone;
	byte unknown71[0xb0 - 0x71];
};

struct s_effect_zone
{
	byte unknown00[2];
	short index;
	plane3f plane;
	byte unknown14[4];
};

struct s_effect_zone_bsp
{
	byte unknown00[0x68];
	s_effect_zone *zones;
	byte unknown6c[0xa0 - 0x6c];
	s_effect_zone_cluster *clusters;
};

/* A surface lighting query supplies a normal and receives two colors. */
struct s_effect_color_query
{
	real normal_x;
	real normal_y;
	real normal_z;
	dword color_a;
	dword color_b;
};

long surface_lighting_sample_collision(void *source, s_effect_color_query *query);
long __stdcall surface_lighting_trace_rays(long a, long b, bool c, s_effect_color_query *query, long d, point3f const *point);
__declspec(noinline) bool location_is_locally_visible(s_location const *location);
__declspec(noinline) bool location_is_visible_to_players(s_location const *location);
bool location_point_is_submerged(s_location const *location, point3f const *point, short *zone_index);
bool cluster_is_in_current_sky(long cluster_index);
bool __stdcall sky_transform_matrices(vector3f const *offset, transform4x3f const *matrices, transform4x3f *out, long count);
long __stdcall object_cached_state_acquire(long object_index);
bool __stdcall object_find_named_value(long object_index, long name, real *value);
bool object_get_tint_color(long object_index, long index, point3f *out);
long object_get_root(long object_index);
long camera_get_view_type(long index);
__declspec(noinline) bool game_engine_is_large_match(void);
long first_person_find_user_of_weapon(long key);
__declspec(noinline) bool first_person_user_has_weapon(long group_index, long key);
__declspec(noinline) s_player_state *camera_observer_player_get_view_state(long index);
vector3f *vector3f_get_any_perpendicular(vector3f const *v, vector3f *out);
void effect_apply_accelerations(s_effect_datum *effect);
void __stdcall effect_create_event_parts(s_effect_datum *effect);
extern s_record_pool *g_object_lighting_cache_pool;
struct s_cutscene_globals;
extern s_cutscene_globals *g_cutscene_globals;

#define OBJECT_GET(index) ((s_effect_object *)((s_effect_object_header *)g_object_headers->data)[(index) & 0xffff].object)
/* a location's node index without its top bit, which marks a node of a first person weapon; NONE stays */
#define EFFECT_NODE_INDEX(node_index) ((node_index) == NONE ? NONE : (node_index) & 0x7fff)

static inline transform4x3f *effect_object_node_matrix(long object_index, short node_index)
{
	s_effect_object *object = OBJECT_GET(object_index);

	return (transform4x3f *)((byte *)object + object->nodes_offset) + node_index;
}

/* a looping sound (g_object_looping_sounds, 0x18 bytes) */
struct s_effect_looping_sound
{
	short salt;
	short unknown02;
	word flag0 : 1;
	word stop_requested : 1;
	word : 14;
	byte unknown06[0x18 - 6];
};

/* a player (g_player_records, 0x21c bytes) */
struct s_effect_player
{
	byte unknown00[0x28];
	short user_index;
	byte unknown2a[2];
	long unit_index;
	byte unknown30[0x21c - 0x30];
};

struct s_effect_looping_sound;

/* the effect of an index, or null if the effect is gone; the high 16 bits must equal its salt */
static inline s_effect_datum *effect_try_and_get(long effect_index)
{
	s_effect_datum *result = 0;

	if (effect_index != NONE)
	{
		s_record_pool *data = g_effects;
		long index = effect_index & 0xffff;

		if (index < data->high_water_index)
		{
			s_effect_datum *effect = (s_effect_datum *)(data->data + data->size * index);

			if (effect->salt != 0 && effect->salt == (effect_index >> 16))
				result = effect;
		}
	}
	return result;
}

struct s_bsp3d;
extern s_bsp3d *g_structure_bsp3d;
long bsp3d_find_leaf(s_bsp3d *bsp, long index, point3f *point);

struct s_effect_structure_leaf
{
	short cluster_index;
	byte unknown02[6];
};

struct s_effect_structure_bsp
{
	byte unknown00[0x30];
	s_effect_structure_leaf *leaves;
};

/* the leaf and cluster of the structure bsp a point is in */
static inline void effect_location_from_point(s_location *location, point3f *point)
{
	if (g_scenario_loaded_structure == NONE)
	{
		location->leaf_index = NONE;
		location->cluster_index = NONE;
	}
	else
	{
		long leaf_index = bsp3d_find_leaf(g_structure_bsp3d, 0, point);

		location->leaf_index = leaf_index;
		long cluster_index = leaf_index != NONE ? ((s_effect_structure_bsp *)g_loaded_level_section)->leaves[leaf_index].cluster_index : NONE;
		location->cluster_index = (short)cluster_index;
	}
	location->bsp_index = g_scenario_loaded_structure;
}

static inline void effect_stop_looping_sound(s_effect_datum *effect)
{
	if (effect->looping_sound_index != NONE)
	{
		DATUM(g_object_looping_sounds, s_effect_looping_sound, effect->looping_sound_index)->stop_requested = true;
		effect->looping_sound_index = NONE;
	}
}

static inline void effect_owner_set_none(s_effect_owner *owner)
{
	owner->object_index = NONE;
	owner->player_index = NONE;
	owner->team = NONE;
}

static inline void effect_parameters_initialize_inline(s_effect_parameters *parameters)
{
	memset(parameters, 0, sizeof(*parameters));
	parameters->tag_index = NONE;
	parameters->node_index = NONE;
	parameters->object_index = NONE;
	parameters->owner.object_index = NONE;
	parameters->owner.player_index = NONE;
	parameters->scale_a_function = 0;
	parameters->owner.team = NONE;
	parameters->scale_b_function = 0;
	parameters->scale_a = 1.0f;
	parameters->scale_b = 1.0f;
	parameters->tint_color_index = 0;
	parameters->marker_name = 0;
	parameters->color_a = 0xff808080;
	parameters->color_b = 0xff808080;
	parameters->source = 0;
}

long __stdcall effect_new_from_parameters(s_effect_parameters *parameters);
bool effect_source_is_in_range(s_effect_parameters *parameters);
long effect_create_empty(long tag_index, s_effect_owner const *owner, bool force);
void effect_set_scales_and_color(point3f const *origin, vector3f const *direction, s_effect_datum *effect, real scale_a, real scale_b);
struct s_effect_marker_source;
void effect_marker_get_node_transform(s_effect_object_marker *out, s_effect_marker_source const *source, short marker_index);
long effect_add_location(s_effect_object_marker const *marker, s_effect_datum *effect, short location_index, bool field_b4);
transform4x3f *effect_location_get_matrix(s_effect_location_datum *location, s_effect_datum *effect, transform4x3f *matrix, bool field_b4);
void effect_emit_particle_system(real scale, s_effect_datum *effect, s_particle_system_datum *particle_system, s_effect_particle_system_definition *definition, real unknown, bool field_b4);
bool effect_can_create_in_environment(short placement, point3f const *point, s_location const *location);
__declspec(noinline) bool effect_particle_system_is_allowed(s_effect_datum *effect, short const *values, long mode);
void effect_node_matrix_for_drawing(bool field_b4, short node_index, s_effect_datum *effect, transform4x3f *matrix);
void effect_pause_or_finish(long effect_index, bool flag);
__declspec(noinline) bool effect_object_is_shown(long object_index, long other_object_index);
void effect_emit_event_particles(long effect_index, real scale, real unknown);
long effect_choose_next_event(s_effect_datum *effect);
bool effect_advance_events(long effect_index, real dt);
bool __stdcall effect_update_from_object(long effect_index);
bool effect_hide_or_end_unseen(long effect_index);
bool effect_delete_if_finished(long effect_index);
bool biped_is_long_dead(long object_index);
void effect_fill_location_indices(long *values, long value);
void effect_create_locations(long effect_index, long object_index, long unknown58, s_effect_marker *markers, long marker_count, long unknown18);
bool effect_update_location(s_effect_datum *effect);
void effect_choose_colors(s_effect_datum *effect, long object_index, s_effect_parameters *parameters, bool search);
void effect_start(long effect_index);
__declspec(noinline) void effect_advance_single(long effect_index, real value);
void effect_hide_liquids(s_effect_datum *effect);
void effect_delete_locations(long effect_index);
void effect_delete_particle_systems(s_effect_datum *effect);
void effect_detach_from_object(long effect_index);
bool effect_finish(long effect_index);
dword *effect_choose_random_stream(long tag_index);
bool effects_delete_one_cosmetic(void);
void effect_clear_event_slots(s_effect_datum *effect);
void effect_start_event(long effect_index, short event_index);
void effect_switch_particle_systems(s_effect_datum *effect);
__declspec(noinline) s_effect_location_datum *__stdcall effect_location_next(s_effect_datum *effect, long *location_index, short mode);
void effect_parameters_set_markers(s_effect_parameters *parameters, long tag_index, long marker_count, s_effect_marker *markers, long mode);
void effect_markers_set_vertical(point3f const *point, s_effect_marker *markers);

/* the object tags (only the field the effects read) */
struct s_effect_object_tag
{
	byte unknown00[0x14];
	real acceleration_scale;
};

/* the damage event that a 'jpt!' part fills in (damage_event_initialize in damage.cpp) */
struct s_effect_damage_data
{
	byte unknown00[8];
	s_effect_owner owner;
	byte unknown14[8];
	s_location location;
	point3f position;
	point3f origin;
	vector3f direction;
	byte unknown48[0x54 - 0x48];
	real scale;
	byte unknown58[0x6c - 0x58];
	vector3f forward;
	byte unknown78[4];
	short material_index;
	byte unknown7e[0xc4 - 0x7e];
};

/* the placement that an 'obje' part fills in (object_placement_set_defaults) */
struct s_effect_object_placement
{
	byte unknown00[0x1c];
	point3f position;
	vector3f forward;
	vector3f up;
	vector3f velocity;
	vector3f angular_velocity;
	byte unknown58[0xc4 - 0x58];
};

/* The first unrecognized part type sets this flag. Later encounters leave it set. */
bool g_effect_unknown_part_type_seen;

void random_vector_in_cone(dword *seed, vector3f const *forward, real min_angle, real max_angle, vector3f *result);
long object_get_controlling_parent(long object_index);
long game_time_seconds_to_ticks(real seconds);
bool camera_observer_is_near_point(long mode, point3f const *point, real radius);
real random_draw_fraction(dword *seed);
dword vector3d_compress(vector3f const *vector);
long sound_play_on_node(long object_index, short value, point3f const *position, vector3f const *direction, real scale, long tag_index);
long sound_play_at_position(s_sound_position const *position, real scale, long tag_index);
void object_list_update(long object_index, bool add, long delta);
long __stdcall object_new_from_placement(void *creation);
void ai_spawn_swarm_from_effect(long tag_index, long ticks, long object_index, long node_index, real lower, real upper, transform4x3f const *matrix);
struct s_damage_event;
void damage_event_initialize(s_damage_event *data, long definition_index); /* damage.cpp */
long __stdcall damage_apply_in_radius(s_damage_event *data, long ignore_object_index); /* damage.cpp */
void object_placement_set_defaults(void *data, long tag_index, long object_index, s_effect_owner const *owner);
bool simulation_object_can_create_here(s_effect_object_placement *data);
void __stdcall simulation_object_create_entities(long object_index);
long light_create_for_effect(long tag_index, long object_index, long node_index, point3f const *position, vector3f const *forward, vector3f const *up, real scale);
bool __stdcall collision_fit_sphere_in_free_space(long name, point3f const *point, real radius, long object_index, long unknown, point3f *origin, real *radius_reference);
void __stdcall effect_submit_flares_and_lights(s_effect_datum *effect, long effect_index);
void __stdcall effect_submit_beams(s_effect_datum *effect);
long __stdcall effect_move_particle_system(long particle_system_index, long effect_index);
void __stdcall particle_systems_advance_roots(real dt);
void effect_beam_queue_draw(s_effect_beam *beam, real progress, transform4x3f const *matrix);
void particle_location_move_emitters(s_particle_location_datum *particle_location, s_particle_system_datum *particle_system, transform4x3f const *matrix, bool field_b4);
void decal_place_at_point(point3f const *point, s_effect_source *source, long tag_index, vector3f const *vector, real radius, bool unknown0, long unknown1, long unknown2);
void __stdcall object_apply_impulse(long object_index, long node_index, point3f const *point, vector3f const *impulse, vector3f const *angular_impulse);

/* turns a vector by the axes of a matrix, without its scale and position; not used */
static inline vector3f *effect_matrix_transform_normal(transform4x3f const *matrix, vector3f const *vector, vector3f *out)
{
	out->i = matrix->up.i * vector->k + matrix->left.i * vector->j + matrix->forward.i * vector->i;
	out->j = matrix->up.j * vector->k + matrix->left.j * vector->j + matrix->forward.j * vector->i;
	out->k = matrix->up.k * vector->k + matrix->left.k * vector->j + matrix->forward.k * vector->i;
	return out;
}

/* turns a direction by the axes of a matrix; out may be the same vector */
static inline vector3f *effect_direction_to_world(transform4x3f const *matrix, vector3f const *vector, vector3f *out)
{
	real x = vector->i;
	real y = vector->j;
	real z = vector->k;
	out->i = matrix->up.i * z + matrix->left.i * y + matrix->forward.i * x;
	out->j = matrix->up.j * z + matrix->left.j * y + matrix->forward.j * x;
	out->k = matrix->up.k * z + matrix->left.k * y + matrix->forward.k * x;
	return out;
}

// Allocates the pools of effects and effect locations, and those of the particle systems.
// @retail 0x175b50
void effects_pools_allocate(void)
{
	g_effects = data_new_inlined("effect", 0x100, sizeof(s_effect_datum), 0, g_game_state_allocator);
	g_effect_locations = data_new_inlined("effect location", 0x200, sizeof(s_effect_location_datum), 0, g_game_state_allocator);
	particle_allocate_pools();
}

// Forgets the pools of the effects and of the particle systems.
// @retail 0x175bd0
void effects_dispose(void)
{
	g_particle_location_pool = 0;
	g_particle_emitter_pool = 0;
	g_particle_pool = 0;
	g_particle_system_pool = 0;
	if (g_effects)
	{
		g_effects = 0;
	}
	if (g_effect_locations)
	{
		g_effect_locations = 0;
	}
}

// Empties the effect and particle pools and marks them as usable for a new map.
// @retail 0x175c10
void effects_pools_make_valid(void)
{
	data_make_valid_inlined(g_effects);
	data_make_valid_inlined(g_effect_locations);
	particle_pools_reset();
}

// @retail 0x175c70
void effects_dispose_from_old_map(void)
{
	g_particle_location_pool->valid = false;
	g_particle_emitter_pool->valid = false;
	g_particle_pool->valid = false;
	g_particle_system_pool->valid = false;
	g_effects->valid = false;
	g_effect_locations->valid = false;
}

PRIVATE __forceinline long effect_pool_find_used_slot(s_record_pool *data, long index)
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

PRIVATE __forceinline s_effect_datum *effect_pool_iterator_next(s_record_pool_iterator *iterator)
{
	s_record_pool *data = iterator->data;
	long index = effect_pool_find_used_slot(data, iterator->index + 1);
	if (index == NONE)
		return 0;
	s_effect_datum *result = (s_effect_datum *)(data->data + data->size * index);
	iterator->index = index;
	iterator->datum_index = (result->salt << 16) | index;
	return result;
}

// Deletes every effect and empties the pools of the particle systems.
// @retail 0x175cb0
void effects_delete_all(void)
{
	struct
	{
		s_effect_datum *current;
		s_record_pool_iterator cursor;
	} iterator;
	iterator.cursor.data = g_effects;
	iterator.cursor.index = NONE;

	for (;;)
	{
		iterator.current = effect_pool_iterator_next(&iterator.cursor);
		if (!iterator.current)
			break;
		effect_release(iterator.cursor.datum_index);
	}
	particle_pools_invalidate();
	particle_pools_reset();
}

struct s_effect_owner_object_header
{
	short identifier;
	byte flags;
	byte type;
	byte unknown04[4];
	s_object *object;
};

/* This copy of object_try_get stays out of line to match the original's code. */
PRIVATE __declspec(noinline) s_object *effect_try_get_object(long object_index, dword type_mask)
{
	s_effect_owner_object_header *header = 0;

	if (object_index != NONE)
	{
		long index = object_index & 0xffff;
		if (index < g_object_headers->high_water_index)
		{
			s_effect_owner_object_header *h = (s_effect_owner_object_header *)(g_object_headers->data + g_object_headers->size * index);
			if (h->identifier && h->identifier == (object_index >> 16))
				header = h;
		}
	}

	s_object *result = 0;
	if (header && (type_mask & (1 << header->type)))
		result = header->object;
	return result;
}

// Updates the clusters of effects and their particle systems. An attached effect takes its object's
// location and is deleted if the object is gone. An effect without an object needs a marker in a cluster.
// @retail 0x175d70
void effects_update_locations(void)
{
	long datum = data_datum_index(g_effects, record_pool_get_next_used_index(g_effects, 0));
	while (datum != NONE)
	{
		long index = datum & 0xffff;
		s_effect_datum *effect = (s_effect_datum *)g_effects->data + index;
		if (effect->object_index != NONE)
		{
			s_effect_object *object = (s_effect_object *)effect_try_get_object(effect->object_index, (dword)NONE);
			if (!object)
			{
				effect->object_index = NONE;
				effect->location.leaf_index = NONE;
				effect->location.cluster_index = NONE;
				effect->location.bsp_index = g_scenario_loaded_structure;
				effect_release(datum);
				goto next;
			}
			effect->location = object->location;
		}
		else if (!effect_update_location(effect))
		{
			effect_release(datum);
			goto next;
		}
		{
			long system_index = effect->first_particle_system_index;
			while (system_index != NONE)
			{
				s_particle_system_datum *system = DATUM(g_particle_system_pool, s_particle_system_datum, system_index);
				long next_index = system->next_index;
				system->set_location(&effect->location);
				system_index = next_index;
			}
		}
next:
		datum = data_datum_index(g_effects, data_find_index(g_effects, datum == NONE ? 0 : index + 1));
	}
	particle_systems_update_locations();
}

__declspec(noinline) void effect_parameters_initialize(s_effect_parameters *parameters);

// @retail 0x175ee0
void effect_parameters_initialize(s_effect_parameters *parameters)
{
	effect_parameters_initialize_inline(parameters);
}

// Tells whether the object is a biped that died more than a second ago.
// @retail 0x175f50
bool biped_is_long_dead(long object_index)
{
	bool result = false;
	s_effect_object *object = (s_effect_object *)object_try_get(object_index, 1);

	if (object && TEST_FIELD_BIT(object->has_died))
	{
		result = object->death_time != NONE && object->death_time + g_game_time_globals->ticks_per_second < g_game_time_globals->game_time;
	}
	return result;
}

// Fills in two markers at a point, one facing down and one facing up.
// @retail 0x176330
void effect_markers_set_vertical(point3f const *point, s_effect_marker *markers)
{
	markers[0].forward = *g_real_math_down3d;
	markers[0].position = *point;
	markers[0].name = 0x70000c0;
	markers[1].forward = *g_real_math_up3d;
	markers[1].position = *point;
	markers[1].name = 0x20000ca;
}

// Fills in six markers at a hit: along the normal, the direction, its reverse, its reflection, down and up.
// @retail 0x1763a0
void effect_markers_from_impact(point3f const *point, vector3f const *direction, s_effect_marker *markers, vector3f const *normal)
{
	markers[0].position = *point;
	markers[0].name = 0x60000b8;
	markers[1].position = *point;
	markers[1].name = 0x700054c;
	markers[2].position = *point;
	markers[2].name = 0x8000550;
	markers[3].position = *point;
	markers[3].name = 0xa0000bf;
	markers[4].position = *point;
	markers[4].name = 0x70000c0;
	markers[5].position = *point;
	markers[5].name = 0x20000ca;

	vector3f *surface = &markers[0].forward;
	vector3f *incident = &markers[1].forward;

	*surface = *normal;
	*incident = *direction;
	markers[2].forward.i = direction->i * -1.0f;
	markers[2].forward.j = direction->j * -1.0f;
	markers[2].forward.k = direction->k * -1.0f;

	/* marker 3 bounces the incoming direction off the surface; only then marker 1 gets unit length */
	vector3f const *incoming = &markers[1].forward;
	vector3f *unit_direction = &markers[1].forward;
	vector3f *bounce = &markers[3].forward;
	vector3f const *surface_normal = &markers[0].forward;
	real twice = (incoming->i * surface_normal->i +
		(incoming->j * surface_normal->j + incoming->k * surface_normal->k)) * 2.0f;

	bounce->i = incoming->i - surface_normal->i * twice;
	bounce->j = incoming->j - surface_normal->j * twice;
	bounce->k = incoming->k - surface_normal->k * twice;

	normalize3d(unit_direction);
	markers[0].forward = *normal;
	markers[4].forward = *g_real_math_down3d;
	markers[5].forward = *g_real_math_up3d;
}

// Resets the data for a new effect, then sets its tag and markers. Mode 1 sets forces_creation.
// @retail 0x176a50
void effect_parameters_set_markers(s_effect_parameters *parameters, long tag_index, long marker_count, s_effect_marker *markers, long mode)
{
	effect_parameters_initialize_inline(parameters);
	parameters->flags = 0;
	parameters->tag_index = tag_index;
	parameters->marker_count = marker_count;
	parameters->markers = markers;
	if (mode == 1)
		parameters->flags = 4;
}

// Stops an effect. One driven by object functions stays and starts again when they are active again, or, with
// flag set, ends at that point. Any other effect ends now. The pointer to flag matches the original's code.
// @retail 0x177260
void effect_pause_or_finish(long effect_index, bool flag)
{
	bool const *flag_reference = &flag;
	flag = *flag_reference;
	s_effect_datum *effect = effect_try_and_get(effect_index);

	if (effect)
	{
		effect_stop_looping_sound(effect);
		effect_hide_liquids(effect);
		if (TEST_FIELD_BIT(effect->uses_object_functions))
		{
			word *flags = &effect->flags;

			if (flag)
				*flags |= 0x10;
			else
				*flags &= ~0x10;
			*flags |= 4;
		}
		else
		{
			effect_finish(effect_index);
		}
	}
}

// Sets the opacity of the liquids that the effect shows on its object to zero.
// @retail 0x1771a0
void effect_hide_liquids(s_effect_datum *effect)
{
	s_effect_definition *definition = TAG_GET(s_effect_definition, effect->tag_index);

	if (TEST_FIELD_BIT(definition->has_liquid_parts))
	{
		for (long i = 0; i < definition->event_count; i++)
		{
			s_effect_event *event = &definition->events[i];

			for (long j = 0; j < event->part_count; j++)
			{
				s_effect_part *part = &event->parts[j];

				if (part->group_tag == 'tdtl' && part->tag_index != NONE)
					liquid_set_opacity_on_object(part->tag_index, effect->object_index, 0.0f);
			}
		}
	}
}

// Starts the first event and attaches a looping sound if its location exists and no loop is attached.
// @retail 0x177310
void effect_start(long effect_index)
{
	s_effect_datum *effect = DATUM(g_effects, s_effect_datum, effect_index);
	s_effect_definition *definition = TAG_GET(s_effect_definition, effect->tag_index);

	effect->is_stopped = false;
	effect_start_event(effect_index, 0);
	if (definition->looping_sound_tag_index != NONE && definition->looping_sound_location != NONE && effect->looping_sound_index == NONE)
	{
		long location_index = effect->location_indices[definition->looping_sound_location];

		if (effect_location_next(effect, &location_index, 3))
			effect->looping_sound_index = looping_sound_attach_to_effect(definition->looping_sound_tag_index, effect_index);
	}
}

// Frees every location in each marker's list and clears the list heads.
// @retail 0x1773a0
void effect_delete_locations(long effect_index)
{
	s_effect_datum *effect = effect_try_and_get(effect_index);

	if (effect)
	{
		s_effect_definition *definition = TAG_GET(s_effect_definition, effect->tag_index);

		for (long i = 0; i < definition->location_count; i++)
		{
			long index = effect->location_indices[i];

			while (index != NONE)
			{
				long next_index = DATUM(g_effect_locations, s_effect_location_datum, index)->next_index;

				record_pool_release(g_effect_locations, index);
				index = next_index;
			}
			effect->location_indices[i] = NONE;
		}
	}
}

// Deletes all particle systems of an effect, from the last to the first, and clears its table of them.
// @retail 0x177460
void effect_delete_particle_systems(s_effect_datum *effect)
{
	long index = effect->last_particle_system_index;

	while (index != NONE)
	{
		s_particle_system_datum *particle_system = DATUM(g_particle_system_pool, s_particle_system_datum, index);
		long previous_index = particle_system->previous_index;

		particle_system_unlink(particle_system, &effect->first_particle_system_index, &effect->last_particle_system_index);
		particle_system_destroy_tree(index);
		index = previous_index;
	}
	effect->first_particle_system_index = NONE;
	effect->last_particle_system_index = NONE;
	effect_clear_event_slots(effect);
}

// Requests a stop for the looping sound and frees the effect, its locations and its particle systems.
// @retail 0x1774f0
void effect_release(long effect_index)
{
	s_effect_datum *effect = effect_try_and_get(effect_index);

	if (effect)
	{
		effect_detach_from_object(effect_index);
		effect_stop_looping_sound(effect);
		effect_hide_liquids(effect);
		effect_delete_locations(effect_index);
		effect_delete_particle_systems(effect);
		record_pool_release(g_effects, effect_index);
	}
}

// Clears the first matching effect index in the object's attachment list, leaving the slot in place.
// @retail 0x177590
void effect_detach_from_object(long effect_index)
{
	s_effect_datum *effect = effect_try_and_get(effect_index);

	if (effect)
	{
		s_effect_object *object = (s_effect_object *)object_try_get(effect->object_index, NONE);

		if (object)
		{
			long count = (long)((dword)(long)object->attachments_size / sizeof(s_effect_attachment));
			s_effect_attachment *attachments = (s_effect_attachment *)((byte *)object + object->attachments_offset);

			for (long i = 0; i < count; i++)
			{
				/* attachments of type 2 are effects */
			if (attachments[i].index == effect_index && attachments[i].type == 2)
				{
					attachments[i].index = NONE;
					return;
				}
			}
		}
	}
}

// Ends an effect. Without particle systems it is deleted; otherwise they stop emitting and the effect stays
// until they are gone. Returns true if nothing is left of it.
// @retail 0x177610
bool effect_finish(long effect_index)
{
	s_effect_datum *effect = effect_try_and_get(effect_index);
	bool result = true;

	if (effect)
	{
		effect_detach_from_object(effect_index);
		effect_stop_looping_sound(effect);
		if (effect->first_particle_system_index == NONE)
		{
			effect_release(effect_index);
		}
		else
		{
			for (long index = effect->last_particle_system_index; index != NONE; )
			{
				s_particle_system_datum *particle_system = DATUM(g_particle_system_pool, s_particle_system_datum, index);

				particle_system->is_emitting = false;
				index = particle_system->previous_index;
			}
			effect->is_stopped = true;
			effect->is_finishing = true;
			result = false;
		}
	}
	return result;
}

__declspec(noinline) dword *effect_choose_random_stream(long tag_index);

// Returns the seed for an effect's random numbers: the deterministic one if its tag is marked deterministic.
// @retail 0x177c20
dword *effect_choose_random_stream(long tag_index)
{
	if (TEST_FIELD_BIT(TAG_GET(s_effect_definition, tag_index)->is_deterministic))
		return &g_random_seeds->deterministic_seed;
	return &g_random_seeds->seed;
}

// Deletes the first effect whose tag is not marked deterministic, to make room; returns whether it found one.
// @retail 0x178060
bool effects_delete_one_cosmetic(void)
{
	s_record_pool *array = g_effects;
	bool result = false;
	long datum = data_datum_index(array, record_pool_get_next_used_index(array, 0));

	while (datum != NONE)
	{
		s_effect_datum *effect = DATUM(array, s_effect_datum, datum);

		if (!TEST_FIELD_BIT(TAG_GET(s_effect_definition, effect->tag_index)->is_deterministic))
		{
			effect_release(datum);
			result = true;
			break;
		}
		datum = data_datum_index(array, record_pool_get_next_used_index(array, datum == NONE ? 0 : (datum & 0xffff) + 1));
	}
	return result;
}

// Allocates an effect for a tag and owner and starts its first event. A tag marked deterministic needs force,
// and may take the place of an effect that is not deterministic when the pool is full. The original sets
// has_no_owner and then clears all flags, so that flag is never kept.
// @retail 0x178120
long effect_create_empty(long tag_index, s_effect_owner const *owner, bool force)
{
	long effect_index = NONE;

	if (tag_index != NONE)
	{
		s_effect_definition *definition = TAG_GET(s_effect_definition, tag_index);

		if ((force || !TEST_FIELD_BIT(definition->is_deterministic)) && definition->event_count > 0)
		{
			effect_index = record_pool_allocate(g_effects);
			if (effect_index == NONE)
			{
				if (TEST_FIELD_BIT(definition->is_deterministic) && effects_delete_one_cosmetic())
					effect_index = record_pool_allocate(g_effects);
			}
			if (effect_index != NONE)
			{
				s_effect_datum *effect = DATUM(g_effects, s_effect_datum, effect_index);

				effect->tag_index = tag_index;
				if (owner)
				{
					effect->owner = *owner;
				}
				else
				{
					effect->has_no_owner = true;
					effect_owner_set_none(&effect->owner);
				}
				effect_clear_event_slots(effect);
				effect->looping_sound_index = NONE;
				effect->object_index = NONE;
				effect->weapon_view_index = NONE;
				effect->flags = 0;
				effect->first_particle_system_index = NONE;
				effect->last_particle_system_index = NONE;
				effect->color_a = 0xff808080;
				effect->color_b = 0xff808080;
				effect->previous_event_index = NONE;
				real *values = &effect->spawn_half_width;
				values[0] = 0.0f;
				values[1] = 0.0f;
				effect_start_event(effect_index, 0);
			}
		}
	}
	return effect_index;
}

// Stores the two scales, the tint color and the direction of a new effect. origin is the tint color, white by
// default. Without a direction only its second and third component are set, to zero.
// @retail 0x178240
void effect_set_scales_and_color(point3f const *origin, vector3f const *direction, s_effect_datum *effect, real scale_a, real scale_b)
{
	effect->scale_a = scale_a;
	effect->scale_b = scale_b;
	if (!origin)
		origin = g_color_rgb_white;
	effect->origin = *origin;
	if (direction)
	{
		effect->direction = *direction;
	}
	else
	{
		effect->unknown40 = 0;
		effect->unknown44 = 0;
	}
}

// Makes an event the current one, not active yet, and draws the length of its delay.
// @retail 0x1782a0
void effect_start_event(long effect_index, short event_index)
{
	s_effect_datum *effect = effect_try_and_get(effect_index);

	if (effect)
	{
		s_effect_definition *definition = TAG_GET(s_effect_definition, effect->tag_index);

		if (event_index >= 0 && event_index < definition->event_count)
		{
			s_effect_event *event = &definition->events[event_index];
			word *flags = &effect->flags;

			*flags &= ~1;
			effect->event_index = event_index;
			effect->event_elapsed_time = 0.0f;
			if (event->delay_lower == event->delay_upper)
				effect->event_delay = event->delay_lower;
			else
				effect->event_delay = random_real_between(effect_choose_random_stream(effect->tag_index), __FILE__, __LINE__, event->delay_lower, event->delay_upper);
			effect_switch_particle_systems(effect);
		}
	}
}

// Uses the first nonempty list of markers and skips first person weapon markers within it.
// Returns false if that list yields no cluster, even if later lists have markers.
// @retail 0x1789f0
bool effect_update_location(s_effect_datum *effect)
{
	s_effect_definition *definition = TAG_GET(s_effect_definition, effect->tag_index);
	s_effect_location_datum *location = 0;

	for (long i = 0; i < definition->location_count; i++)
	{
		long location_index = effect->location_indices[i];

		if (location_index != NONE)
		{
			location = effect_location_next(effect, &location_index, 0);
			break;
		}
	}
	if (location)
	{
		effect_location_from_point(&effect->location, &location->matrix.position);
	}
	else
	{
		effect->location.bsp_index = g_scenario_loaded_structure;
		effect->location.leaf_index = NONE;
		effect->location.cluster_index = NONE;
	}
	return effect->location.cluster_index != NONE;
}

// Clears the 16 slots that pair particle systems with their definitions.
// @retail 0x178ad0
void effect_clear_event_slots(s_effect_datum *effect)
{
	s_effect_event_slot *slot = effect->event_slots;

	for (long i = 16; i; i--, slot++)
	{
		slot->source_block = 0;
		slot->particle_system_index = NONE;
	}
}

// Tells whether the effect's table of particle systems has a free entry.
// @retail 0x178af0
bool effect_has_free_event_slot(long effect_index)
{
	s_effect_datum *effect = DATUM(g_effects, s_effect_datum, effect_index);
	bool result = false;

	for (dword i = 0; i < 16; i++)
	{
		if (effect->event_slots[i].particle_system_index == NONE && effect->event_slots[i].source_block == 0)
		{
			result = true;
			break;
		}
	}
	return result;
}

// Enters a particle system in the first free entry of the effect's table. unknown0 is the address of its
// definition, unknown4 the index of the particle system.
// @retail 0x178b30
void effect_add_event_slot(long effect_index, long unknown0, long unknown4)
{
	s_effect_datum *effect = DATUM(g_effects, s_effect_datum, effect_index);

	for (dword i = 0; i < 16; i++)
	{
		s_effect_event_slot *slot = &effect->event_slots[i];

		if (slot->particle_system_index == NONE && slot->source_block == 0)
		{
			slot->particle_system_index = unknown4;
			slot->source_block = unknown0;
			return;
		}
	}
}

// Frees the entry of a particle system, whose index is value, in the effect's table.
// @retail 0x178b80
void effect_remove_event_slot(long effect_index, long value)
{
	s_effect_datum *effect = DATUM(g_effects, s_effect_datum, effect_index);

	for (dword i = 0; i < 16; i++)
	{
		s_effect_event_slot *slot = &effect->event_slots[i];

		if (slot->particle_system_index == value)
		{
			slot->particle_system_index = NONE;
			slot->source_block = 0;
			return;
		}
	}
}

// The root (object_index) must be active. The effect's object (other_object_index) and its parents
// must all have their hidden flags clear.
// @retail 0x1794a0
bool effect_object_is_shown(long object_index, long other_object_index)
{
	bool result = false;

	if (((s_effect_object_header *)g_object_headers->data)[object_index & 0xffff].flags & 1)
	{
		if (!object_or_parent_hidden(other_object_index))
			result = true;
	}
	return result;
}

// Restarts emission for the current event and stops emission for the previous one if it differs.
// The lifetime is event_delay in seconds, or one second when event_delay is zero or negative.
// @retail 0x17add0
void effect_switch_particle_systems(s_effect_datum *effect)
{
	long index = effect->first_particle_system_index;

	while (index != NONE)
	{
		s_particle_system_datum *particle_system = DATUM(g_particle_system_pool, s_particle_system_datum, index);

		if (particle_system->event_index == effect->event_index)
		{
			real delay = effect->event_delay;

			particle_system->is_emitting = true;
			particle_system->normalized_age = 0.0f;
			if (delay > 0.0f)
				particle_system->inverse_lifetime = 1.0f / delay;
			else
				particle_system->inverse_lifetime = 1.0f;
		}
		else if (particle_system->event_index == effect->previous_event_index)
		{
			particle_system->is_emitting = false;
		}
		index = particle_system->next_index;
	}
}

// Steps through a list of locations: returns the next one that fits the mode, or null, and moves
// location_index past it. Mode 1 takes only locations on a first person weapon, mode 3 all, any other mode
// only the others.
// @retail 0x17ae50
s_effect_location_datum *__stdcall effect_location_next(s_effect_datum *effect, long *location_index, short mode)
{
	s_effect_location_datum *location = 0;

	if (*location_index != NONE)
	{
		location = DATUM(g_effect_locations, s_effect_location_datum, *location_index);
		*location_index = location->next_index;
		bool on_first_person = location->node_index != NONE && (location->node_index & 0x8000);
		bool wanted = false;

		switch (mode)
		{
		case 1:
			wanted = true;
			break;
		case 3:
			goto done;
		}
		if (on_first_person != wanted)
			location = effect_location_next(effect, location_index, mode);
	}
done:
	return location;
}

/* effect_location_next expanded at the call, to match the original's code */
static __forceinline s_effect_location_datum *effect_location_next_inline(s_effect_datum *effect, long *location_index, short mode)
{
	s_effect_location_datum *location = 0;

	if (*location_index != NONE)
	{
		location = DATUM(g_effect_locations, s_effect_location_datum, *location_index);
		*location_index = location->next_index;
		bool on_first_person = location->node_index != NONE && (location->node_index & 0x8000);
		bool wanted = false;

		switch (mode)
		{
		case 1:
			wanted = true;
			break;
		case 3:
			goto done;
		}
		if (on_first_person != wanted)
			location = effect_location_next(effect, location_index, mode);
	}
done:
	return location;
}

__declspec(noinline) void effect_node_to_world(short node_index, s_effect_datum *effect, transform4x3f *matrix);

// Gets the world matrix of a node of the effect's object or of a user's first person weapon.
// @retail 0x17aec0
void effect_node_to_world(short node_index, s_effect_datum *effect, transform4x3f *matrix)
{
    if (node_index != NONE && (node_index & 0x8000) && effect->weapon_view_index != NONE)
    {
        first_person_node_matrix_to_world(effect->weapon_view_index, effect->object_index, EFFECT_NODE_INDEX(node_index), matrix);
    }
    else
    {
        short index = EFFECT_NODE_INDEX(node_index);
        s_effect_object *object = OBJECT_GET(effect->object_index);
        transform4x3f const *nodes = (transform4x3f const *)((byte *)object + object->nodes_offset);

        *matrix = nodes[index];
    }
}

// Gets a node's matrix. With field_b4 set, that of a first person weapon stays relative to the view.
// @retail 0x17af30
void effect_node_matrix_for_drawing(bool field_b4, short node_index, s_effect_datum *effect, transform4x3f *matrix)
{
	if (field_b4 && node_index != NONE && (node_index & 0x8000) && effect->weapon_view_index != NONE)
		*matrix = *first_person_node_matrix_pointer(effect->weapon_view_index, effect->object_index, EFFECT_NODE_INDEX(node_index));
	else
		effect_node_to_world(node_index, effect, matrix);
}

__declspec(noinline) void effect_remove_particle_system(long effect_index, long particle_system_index);

// Takes a particle system off an effect's list and out of its table.
// @retail 0x17af80
void effect_remove_particle_system(long effect_index, long particle_system_index)
{
	s_effect_datum *effect = DATUM(g_effects, s_effect_datum, effect_index);
	s_particle_system_datum *particle_system = DATUM(g_particle_system_pool, s_particle_system_datum, particle_system_index);

	particle_system_unlink(particle_system, &effect->first_particle_system_index, &effect->last_particle_system_index);
	effect_remove_event_slot(effect_index, particle_system_index);
}

// Tells whether the effect is on the unit of the player with the given user index.
// @retail 0x17afd0
bool effect_is_on_user_unit(long effect_index, long value)
{
	bool result = false;
	s_effect_object *object = (s_effect_object *)object_try_get(DATUM(g_effects, s_effect_datum, effect_index)->object_index, 3);

	if (object)
	{
		long player_index = object->player_index;

		if (player_index != NONE)
			result = DATUM(g_player_records, s_effect_player, player_index)->user_index == value;
	}
	return result;
}

/* Mode 1 excludes effects using parts for long dead bipeds. Mode 2 requires those parts.
   Other modes allow either set of parts. */
PRIVATE __forceinline byte effect_particle_mode_is_allowed(s_effect_datum const *effect, short placement)
{
	if (TEST_FIELD_BIT(effect->uses_dead_biped_parts))
		return placement != 1;
	return placement != 2;
}

// In the definition read as shorts, values[8] selects the biped mode and values[9] the location mode.
// With one local player, location mode 1 requires a first person weapon view (mode 1) and location
// mode 2 requires any other view (mode 0).
// @retail 0x17b270
bool effect_particle_system_is_allowed(s_effect_datum *effect, short const *values, long mode)
{
	bool result = effect_particle_mode_is_allowed(effect, values[8]) != 0;
	if (*(short *)&g_local_player_assignments->local_player_header[8] == 1)
	{
		if (result && (values[9] != 2 || mode == 0) && (values[9] != 1 || mode == 1))
			return true;
		return false;
	}
	return result;
}

// Sets all 32 entries of an effect's location list heads to one value.
// @retail 0x17b750
void effect_fill_location_indices(long *values, long value)
{
	for (long i = 0; i < 32; i++)
		values[i] = value;
}

// Returns the new effect's index or NONE if creation fails or the first update deletes it.
// With advances_on_creation, an unsustained effect advances one second unless object functions drive it.
// In multiplayer with more than eight players, the source object's tag can suppress object creation.
// @retail 0x175fa0
long __stdcall effect_new_from_parameters(s_effect_parameters *parameters)
{
	long result = NONE;
	bool force = TEST_FIELD_BIT(parameters->forces_creation);

	if (force || effect_source_is_in_range(parameters))
	{
		long effect_index = effect_create_empty(parameters->tag_index, &parameters->owner, force);
		result = effect_index;
		if (effect_index != NONE)
		{
			s_effect_datum *effect = DATUM(g_effects, s_effect_datum, effect_index);
			s_effect_definition *definition = TAG_GET(s_effect_definition, effect->tag_index);

			effect->marker_name = parameters->marker_name;
			if (g_current_game_options->state == 2 && game_engine_is_large_match() && parameters->object_index != NONE)
			{
				s_effect_object *object = OBJECT_GET(parameters->object_index);

				if (TEST_FIELD_BIT(TAG_GET(s_effect_object_definition, object->tag_index)->suppresses_object_parts))
					effect->suppresses_object_parts = true;
				else
					effect->suppresses_object_parts = false;
			}
			if (TEST_FIELD_BIT(parameters->attached))
			{
				long object_index = parameters->object_index;
				long group_index = first_person_find_user_of_weapon(object_index);

				if (object_try_get(object_index, NONE))
					effect->object_index = object_index;
				if (group_index != NONE && first_person_user_has_weapon(group_index, parameters->object_index))
					effect->weapon_view_index = group_index;
				effect->is_attached = true;
			}
			else
			{
				effect->object_index = NONE;
				effect->velocity = parameters->velocity;
			}
			if (TEST_FIELD_BIT(parameters->uses_object_functions))
			{
				effect->uses_object_functions = true;
				effect->scale_a_function = parameters->scale_a_function;
				effect->scale_b_function = parameters->scale_b_function;
				effect->tint_color_index = parameters->tint_color_index;
				effect->unknown40 = 0;
				effect->unknown44 = 0;
			}
			else
			{
				effect_set_scales_and_color(parameters->origin, parameters->direction, effect, parameters->scale_a, parameters->scale_b);
			}
			if (effect->object_index != NONE && g_effect_dead_biped_parts_enabled && biped_is_long_dead(effect->object_index))
				effect->uses_dead_biped_parts = true;
			effect_fill_location_indices(effect->location_indices, NONE);
			effect_create_locations(effect_index, effect->object_index, effect->weapon_view_index, parameters->markers, parameters->marker_count, parameters->node_index);
			if (!TEST_FIELD_BIT(parameters->attached))
				effect_update_location(effect);
			if (TEST_FIELD_BIT(definition->flag3) || TEST_FIELD_BIT(definition->flag4))
				effect_choose_colors(effect, parameters->object_index, parameters, true);
			long const *scales = parameters->spawn_extents;
			if (scales)
			{
				*(long *)&effect->spawn_half_width = scales[0];
				*(long *)&effect->spawn_half_height = scales[1];
			}
			effect_start(effect_index);
			g_effect_current_source = parameters->source;
			if (TEST_FIELD_BIT(definition->advances_on_creation) && !TEST_FIELD_BIT(effect->uses_object_functions) && !TEST_FIELD_BIT(effect->is_sustained))
				effect_advance_single(effect_index, 1.0f);
			else
				effect_advance_single(effect_index, 0.0f);
			g_effect_current_source = 0;
			result = record_pool_lookup(g_effects, effect_index) ? effect_index : NONE;
		}
	}
	return result;
}

// The nearest camera must be closer than distance_lower or within distance_upper with the source
// cluster marked visible. Both boundaries require the visibility test. Cutscenes, an absent source
// or source index, and a zero value for either limit bypass the test.
// @retail 0x176210
bool effect_source_is_in_range(s_effect_parameters *parameters)
{
	bool result = true;

	if (parameters->tag_index != NONE)
	{
		s_effect_source *source = parameters->source;

		if (source && source->index != NONE && !(g_cutscene_globals && ((byte *)g_cutscene_globals)[5]))
		{
			s_effect_definition *definition = TAG_GET(s_effect_definition, parameters->tag_index);
			real lower = definition->distance_lower;
			real upper = definition->distance_upper;

			if (lower != 0.0f && upper != 0.0f)
			{
				real minimum = 3.4028235e38f;

				for (long i = 0; i < 4; i++)
				{
					s_player_state *player = camera_observer_player_get_view_state(i);

					if (player)
					{
						real dx = source->position.x - player->position.x;
						real dy = source->position.y - player->position.y;
						real dz = source->position.z - player->position.z;
						real distance_squared = dx * dx;
						distance_squared += dy * dy;
						distance_squared += dz * dz;

						if (minimum > distance_squared)
							minimum = distance_squared;
					}
				}
				if (!(lower * lower > minimum))
				{
					if (minimum > upper * upper)
						result = false;
					else
						result = ((*(dword (*)[64])g_cluster_mask_storage.bits)[parameters->source->index >> 5] & (1 << (parameters->source->index & 31))) != 0;
				}
			}
		}
	}
	return result;
}

// Starts an effect at a point, with markers made from a direction and a surface normal. Mode 1 adds a marker
// along the direction that also serves the marker names the others do not have. deterministic 1 allows tags
// marked deterministic. Always returns NONE.
// @retail 0x1765e0
long effect_new_from_impact(point3f const *point, vector3f const *direction, vector3f const *normal, long tag_index, long mode, long deterministic)
{
	if (tag_index != NONE && point)
	{
		s_effect_marker markers[7];
		s_effect_parameters parameters;
		long marker_count = 6;

		effect_markers_from_impact(point, direction, markers, normal);
		if (mode == 1)
		{
			markers[6].position = *point;
			markers[6].forward = *direction;
			markers[6].name = 0x30000d9;
			marker_count = 7;
		}
		parameters.flags = 0;
		effect_parameters_set_markers(&parameters, tag_index, marker_count, markers, deterministic);
		effect_new_from_parameters(&parameters);
	}
	return NONE;
}

// Starts an effect on an object that follows the object's functions. unknown34 and unknown38 name the
// functions for the two scales, unknown3c is the index of the object's tint color to use.
// @retail 0x1766b0
long effect_new_as_object_attachment(long object_index, long tag_index, long unknown34, long unknown38, short unknown3c)
{
	s_effect_parameters parameters;
	point3f point;
	s_effect_marker markers[2];

	effect_parameters_initialize_inline(&parameters);
	parameters.tag_index = tag_index;
	parameters.object_index = object_index;
	parameters.attached = true;
	parameters.uses_object_functions = true;
	parameters.forces_creation = true;
	parameters.scale_a_function = unknown34;
	parameters.scale_b_function = unknown38;
	parameters.tint_color_index = unknown3c;
	object_get_world_position(object_index, &point);
	effect_markers_set_vertical(&point, markers);
	parameters.markers = markers;
	parameters.marker_count = 2;
	return effect_new_from_parameters(&parameters);
}

// Starts an effect attached to an object, with the given owner, scales and tint color (origin).
// @retail 0x176780
long effect_start_at_object_position(long tag_index, s_effect_owner const *owner, long object_index, real scale_a, real scale_b, point3f const *origin, vector3f const *direction)
{
	s_effect_parameters parameters;
	point3f point;
	s_effect_marker markers[2];

	effect_parameters_initialize_inline(&parameters);
	parameters.tag_index = tag_index;
	parameters.object_index = object_index;
	parameters.attached = true;
	parameters.forces_creation = true;
	parameters.scale_a = scale_a;
	parameters.scale_b = scale_b;
	parameters.origin = origin;
	parameters.direction = direction;
	object_get_world_position(object_index, &point);
	effect_markers_set_vertical(&point, markers);
	parameters.markers = markers;
	parameters.marker_count = 2;
	if (owner)
		parameters.owner = *owner;
	return effect_new_from_parameters(&parameters);
}

// Starts an effect at a named object marker. The up and down markers use its world position and
// follow node unknown18, which defaults to node zero.
// @retail 0x176870
void effect_start_at_named_marker(s_effect_owner const *owner, long object_index, long marker_name, real scale_a, long tag_index, short unknown18, real scale_b, point3f const *origin, vector3f const *direction)
{
	s_effect_parameters parameters;
	s_effect_marker markers[2];
	s_effect_object_marker object_markers[1];

	effect_parameters_initialize_inline(&parameters);
	parameters.attached = true;
	parameters.forces_creation = true;
	parameters.tag_index = tag_index;
	if (owner)
		parameters.owner = *owner;
	parameters.object_index = object_index;
	parameters.node_index = unknown18;
	parameters.marker_name = marker_name;
	parameters.scale_a = scale_a;
	parameters.scale_b = scale_b;
	parameters.origin = origin;
	parameters.direction = direction;
	object_find_markers(object_index, marker_name, (s_object_marker *)object_markers, 1, false);
	effect_markers_set_vertical(&object_markers[0].world_matrix.position, markers);
	parameters.markers = markers;
	parameters.marker_count = 2;
	effect_new_from_parameters(&parameters);
}

// Starts an effect attached to a node of an object (unknown18), at markers that the caller supplies. flag1
// makes it follow the object's functions.
// @retail 0x176970
void effect_new_on_object_node(s_effect_owner const *owner, real scale_a, long tag_index, long object_index, short unknown18, short marker_count, s_effect_marker *markers, real scale_b, point3f const *origin, vector3f const *direction, bool flag1)
{
	s_effect_parameters parameters;

	effect_parameters_initialize_inline(&parameters);
	parameters.flags = 5;
	parameters.tag_index = tag_index;
	if (owner)
		parameters.owner = *owner;
	parameters.object_index = object_index;
	parameters.node_index = unknown18;
	parameters.origin = origin;
	parameters.direction = direction;
	parameters.marker_count = marker_count;
	parameters.scale_a = scale_a;
	parameters.scale_b = scale_b;
	parameters.markers = markers;
	if (flag1)
		parameters.flags = 7;
	effect_new_from_parameters(&parameters);
}

// Starts an effect in the world at given markers, with an owner, a velocity and scales. unknown30 is the
// marker name that the name 0x700054e in the effect's tag stands for.
// @retail 0x176ad0
void effect_new_moving_at_markers(s_effect_owner const *owner, vector3f const *velocity, long marker_count, s_effect_marker *markers, long tag_index, long unknown30, real scale_a, real scale_b, point3f const *origin, vector3f const *direction, long mode)
{
	s_effect_parameters parameters;

	parameters.flags = 0;
	effect_parameters_set_markers(&parameters, tag_index, marker_count, markers, mode);
	if (owner)
		parameters.owner = *owner;
	if (velocity)
		parameters.velocity = *velocity;
	parameters.origin = origin;
	parameters.scale_a = scale_a;
	parameters.scale_b = scale_b;
	parameters.direction = direction;
	parameters.marker_name = unknown30;
	effect_new_from_parameters(&parameters);
}

// Starts an effect in the world at given markers for an owner.
// @retail 0x176b60
void effect_new_at_markers(s_effect_owner const *owner, long marker_count, s_effect_marker *markers, long mode, long tag_index)
{
	s_effect_parameters parameters;

	parameters.flags = 0;
	effect_parameters_set_markers(&parameters, tag_index, marker_count, markers, mode);
	if (owner)
		parameters.owner = *owner;
	effect_new_from_parameters(&parameters);
}

// Tells whether a point suits a setting: 0 anywhere, 1 only above water, 2 only under water, 3 nowhere.
// @retail 0x178020
bool effect_can_create_in_environment(short placement, point3f const *point, s_location const *location)
{
	bool result;
	switch (placement)
	{
	case 0:
		result = true;
		break;
	case 1:
		result = !location_point_is_submerged(location, point, 0);
		break;
	case 2:
		result = location_point_is_submerged(location, point, 0);
		break;
	case 3:
		result = false;
		break;
	default:
		__assume(0);
	}
	return result;
}

/* the markers an effect is started at and the node they are made relative to */
struct s_effect_marker_source
{
	short node_index;
	transform4x3f *node_matrix;
	long marker_count;
	s_effect_marker *markers;
};

static inline long effect_marker_find(s_effect_marker const *markers, long marker_count, dword name)
{
	long result = NONE;

	for (long i = 0; i < marker_count; i++)
	{
		if (markers[i].name == name)
		{
			result = i;
			break;
		}
	}
	return result;
}

// Rebuilds each list from a supplied marker, otherwise up to 16 object and first person weapon markers
// for user unknown58, otherwise supplied marker 0x30000d9. Supplied markers use object node unknown18
// or node zero by default. Name 0x700054e takes the marker name passed at startup.
// @retail 0x178360
void effect_create_locations(long effect_index, long object_index, long unknown58, s_effect_marker *markers, long marker_count, long unknown18)
{
	s_effect_datum *effect = DATUM(g_effects, s_effect_datum, effect_index);
	long default_marker_index = effect_marker_find(markers, marker_count, 0x30000d9);
	s_effect_definition *definition = TAG_GET(s_effect_definition, effect->tag_index);
	s_effect_marker_source source;
	s_effect_object_marker object_markers[16];

	effect_delete_locations(effect_index);
	source.marker_count = marker_count;
	source.markers = markers;
	if (object_index != NONE)
	{
		source.node_index = unknown18 == NONE ? 0 : unknown18;
		source.node_matrix = effect_object_node_matrix(object_index, source.node_index);
	}
	else
	{
		source.node_index = NONE;
		source.node_matrix = 0;
	}
	for (long location_index = 0; location_index < definition->location_count; location_index++)
	{
		dword first_person_mask = 0;
		dword name = definition->locations[location_index];
		long count = 0;

		if (name == 0x700054e)
			name = effect->marker_name;
		if (name)
		{
			long marker_index = NONE;

			if (marker_count > 0)
				marker_index = effect_marker_find(markers, marker_count, name);
			if (marker_index != NONE)
			{
				effect_marker_get_node_transform(object_markers, &source, (short)marker_index);
				count = 1;
			}
			else
			{
				if (object_index != NONE)
				{
					count = object_find_markers(object_index, name, (s_object_marker *)object_markers, 16, false);
					/* For this name, keep the node zero fallback that object_find_markers writes on a miss. */
					if (count == 0 && name == 0x400054f)
						count = 1;
					if (unknown58 != NONE)
					{
						long first_person_count = first_person_weapon_get_markers_internal(object_index, name, (s_first_person_marker *)&object_markers[count], (short)(16 - count));

						for (long i = 0; i < first_person_count; i++)
							first_person_mask |= 1 << (i + count);
						count += first_person_count;
					}
				}
				if (count == 0 && default_marker_index != NONE)
				{
					effect_marker_get_node_transform(object_markers, &source, (short)default_marker_index);
					count = 1;
				}
			}
		}
		for (long i = 0; i < count; i++)
		{
			if (effect_add_location(&object_markers[i], effect, (short)location_index, (first_person_mask & (1 << i)) != 0) == NONE)
				break;
		}
	}
}

/* The pool records a failed location allocation at most once per minute of game time. */
long g_effect_location_exhausted_time = -1000;

// Allocates a location for a marker and puts it at the head of the effect's list for that marker name.
// field_b4 says that the marker is on a first person weapon. Returns NONE if the pool is full.
// @retail 0x1785c0
long effect_add_location(s_effect_object_marker const *marker, s_effect_datum *effect, short location_index, bool field_b4)
{
	s_record_pool *locations = g_effect_locations;
	long index = record_pool_allocate(locations);

	if (index != NONE)
	{
		s_effect_location_datum *location = DATUM(locations, s_effect_location_datum, index);
		short node_index = marker->node_index;

		location->node_index = node_index == NONE ? NONE : ((node_index & 0x7fff) | (field_b4 ? 0x8000 : 0));
		location->matrix = marker->matrix;
		if (cluster_is_in_current_sky(effect->location.cluster_index) && effect->object_index != NONE)
		{
			s_effect_object *object = OBJECT_GET(effect->object_index);
			point3f const &position = object->position;
			vector3f offset;

			offset.i = g_real_math_origin3d->x - position.x;
			offset.j = g_real_math_origin3d->y - position.y;
			offset.k = g_real_math_origin3d->z - position.z;
			sky_transform_matrices(&offset, &location->matrix, &location->matrix, 1);
		}
		location->next_index = effect->location_indices[location_index];
		effect->location_indices[location_index] = index;
	}
	else
	{
		long game_time = g_game_time_globals->game_time;

		if (game_time - g_effect_location_exhausted_time > g_game_time_globals->ticks_per_second * 60)
			g_effect_location_exhausted_time = game_time;
	}
	return index;
}

// Turns a marker's point and direction into a matrix relative to the object's node, if there is one.
// @retail 0x1786f0
void effect_marker_get_node_transform(s_effect_object_marker *out, s_effect_marker_source const *source, short marker_index)
{
	point3f position;
	vector3f forward;
	vector3f up;

	out->node_index = source->node_index;
	transform4x3f const *matrix = source->node_matrix;
	if (matrix)
	{
		s_effect_marker const *markers = source->markers;
		s_effect_marker const *marker = &markers[marker_index];

		if (matrix->scale != 0.0f)
		{
			vector3f offset;

			offset.i = marker->position.x - matrix->position.x;
			offset.j = marker->position.y - matrix->position.y;
			offset.k = marker->position.z - matrix->position.z;
			if (matrix->scale != 1.0f)
				vector3f_scale(&offset, 1.0f / matrix->scale, &offset);
			position.x = matrix->forward.k * offset.k + matrix->forward.j * offset.j + matrix->forward.i * offset.i;
			position.y = matrix->left.k * offset.k + matrix->left.j * offset.j + matrix->left.i * offset.i;
			position.z = matrix->up.k * offset.k + matrix->up.j * offset.j + matrix->up.i * offset.i;
		}
		else
		{
			real_point3d_set(&position, 0.0f, 0.0f, 0.0f);
		}
		real i = markers[marker_index].forward.i;
		real j = markers[marker_index].forward.j;
		real k = markers[marker_index].forward.k;

		vector3f_assign(&forward,
			matrix->forward.k * k + matrix->forward.j * j + matrix->forward.i * i,
			matrix->left.k * k + matrix->left.j * j + matrix->left.i * i,
			matrix->up.k * k + matrix->up.j * j + matrix->up.i * i);
	}
	else
	{
		position = source->markers[marker_index].position;
		forward = source->markers[marker_index].forward;
	}
	vector3f_get_any_perpendicular(&forward, &up);
	normalize3d(&up);
	out->matrix.scale = 1.0f;
	out->matrix.forward = forward;
	cross3f(&up, &forward, &out->matrix.left);
	out->matrix.up = up;
	point3f *out_position = &out->matrix.position;

	out_position->x = 0.0f;
	out_position->y = 0.0f;
	out_position->z = 0.0f;
	*out_position = position;
}

// Returns the matrix of an effect location, through its node when the effect is on an object, and in the
// sky's space when that object is in the sky. field_b4 leaves a first person weapon's matrix relative to the
// view.
// @retail 0x178bc0
transform4x3f *effect_location_get_matrix(s_effect_location_datum *location, s_effect_datum *effect, transform4x3f *matrix, bool field_b4)
{
	if (location->node_index != NONE && effect->object_index != NONE)
	{
		transform4x3f node_matrix;

		effect_node_matrix_for_drawing(field_b4, (word)location->node_index, effect, &node_matrix);
		matrix4x3_concatenate(&node_matrix, &location->matrix, matrix);
		if (cluster_is_in_current_sky(effect->location.cluster_index) && effect->object_index != NONE)
		{
			s_effect_object *object = OBJECT_GET(effect->object_index);
			point3f const &position = object->position;
			vector3f offset;

			offset.i = g_real_math_origin3d->x - position.x;
			offset.j = g_real_math_origin3d->y - position.y;
			offset.k = g_real_math_origin3d->z - position.z;
			sky_transform_matrices(&offset, matrix, matrix, 1);
		}
		return matrix;
	}
	return &location->matrix;
}

/* whether a point is inside the zone of a cluster; not used */
static inline bool effect_location_in_zone(s_location const *location, point3f const *point)
{
	bool result = false;
	short cluster_index = location->cluster_index;

	if (cluster_index != NONE)
	{
		s_effect_zone_bsp *bsp = (s_effect_zone_bsp *)g_loaded_level_section;
		byte zone = bsp->clusters[cluster_index].zone;

		if (zone != 0xff)
		{
			s_effect_zone *entry = &bsp->zones[zone & 0x7f];

			if (entry->index != NONE)
			{
				if (!(zone & 0x80) || 0.0f > entry->plane.k * point->z + entry->plane.j * point->y + entry->plane.i * point->x - entry->plane.d)
					result = true;
			}
		}
	}
	return result;
}

static inline s_effect_location_datum *effect_particle_system_location_next(s_effect_datum *effect, long *location_index, s_effect_particle_system_definition const *definition);

// Passes the effect's cluster and colors to a particle system and emits from it at each location that suits
// its placement. step_seconds is the length of the step and scale the time in the event before it, both in
// seconds.
// @retail 0x178c80
void effect_emit_particle_system(real scale, s_effect_datum *effect, s_particle_system_datum *particle_system, s_effect_particle_system_definition *definition, real step_seconds, bool field_b4)
{
	long definition_location_index = definition->location_index;
	long location_index = effect->location_indices[definition_location_index];
	s_effect_location_datum *location;
	s_particle_system_spawn spawn;

	if (effect->location.cluster_index != NONE)
		particle_system->set_location(&effect->location);

	dword color_a = effect->color_a;
	dword color_b = effect->color_b;
	spawn.scale = scale;
	spawn.step_seconds = step_seconds;
	spawn.location_index = particle_system->location_index;
	{
		s_effect_particle_system_definition *owning_definition = particle_system->particle_system_lookup_source_block();
		c_particle_tag_interface *particle_definition = particle_get_tag_interface(owning_definition->tag_index);

		particle_system->particle_system_set_tint(color_a, color_b, particle_definition->multiplied(), particle_definition->tinted());
	}
	while ((location = effect_particle_system_location_next(effect, &location_index, definition)) != 0)
	{
		bool spawn_here;
		point3f const *position = &location->matrix.position;

		switch (definition->placement)
		{
		case 0:
			spawn_here = true;
			break;
		case 1:
			spawn_here = !location_point_in_zone_inline(&effect->location, position, 0);
			break;
		case 2:
			spawn_here = location_point_in_zone_inline(&effect->location, position, 0);
			break;
		case 3:
			spawn_here = false;
			break;
		default:
			__assume(0);
		}
		if (spawn_here)
		{
			transform4x3f matrix;
			transform4x3f *location_matrix = effect_location_get_matrix(location, effect, &matrix, field_b4);

			particle_system_emit_at_transform(particle_system, &spawn, location_matrix, location->node_index != NONE && (location->node_index & 0x8000));
		}
	}
}

// Checks the biped and view modes, then tests only the first matching location for water placement.
// If it passes, links the new system and emits with a zero time step.
// @retail 0x178eb0
s_particle_system_datum *effect_create_particle_system(long effect_index, long definition_index)
{
	s_effect_datum *effect = DATUM(g_effects, s_effect_datum, effect_index);
	s_effect_event *event = &TAG_GET(s_effect_definition, effect->tag_index)->events[effect->event_index];
	s_effect_particle_system_definition *definition = &event->particle_systems[definition_index];
	long mode = 0;

	if (effect->weapon_view_index != NONE && !camera_get_view_type(effect->weapon_view_index))
		mode = 1;
	if (effect_particle_system_is_allowed(effect, (short const *)definition, mode))
	{
		long location_index = definition->location_index;

		if (location_index != NONE)
		{
			long first_location_index = effect->location_indices[location_index];
			short location_mode = definition->location_mode;
			s_effect_location_datum *location = effect_location_next(effect, &first_location_index, location_mode);

			if (location)
			{
				short placement = definition->placement;
				if (!effect_can_create_in_environment(placement, &location->matrix.position, &effect->location))
					return 0;
				long particle_system_index = particle_system_create(definition, effect_index, effect->tag_index, definition_index, effect->event_index);

				if (particle_system_index != NONE)
				{
					s_particle_system_datum *particle_system = DATUM(g_particle_system_pool, s_particle_system_datum, particle_system_index);
					real delay = effect->event_delay;

					particle_system->is_emitting = true;
					particle_system->normalized_age = 0.0f;
					if (delay > 0.0f)
						particle_system->inverse_lifetime = 1.0f / delay;
					else
						particle_system->inverse_lifetime = 1.0f;
					particle_system_link(particle_system, &effect->first_particle_system_index, &effect->last_particle_system_index);
					particle_system->source_location_index = location_index;
					effect_emit_particle_system(0.0f, effect, particle_system, definition, 0.0f, definition->coordinate_system != 0);
					return particle_system;
				}
			}
		}
	}
	return 0;
}

/* the particle system an effect keeps for one of its event's particle system definitions */
PRIVATE inline s_particle_system_datum *effect_event_slot_particle_system(s_effect_datum *effect, s_effect_particle_system_definition const *definition)
{
	s_particle_system_datum *particle_system = 0;

	for (dword j = 0; j < 16; j++)
	{
		s_effect_event_slot *slot = &effect->event_slots[j];

		if ((s_effect_particle_system_definition const *)slot->source_block == definition)
		{
			particle_system = DATUM(g_particle_system_pool, s_particle_system_datum, slot->particle_system_index);
			break;
		}
	}
	return particle_system;
}

/* the test of effect_particle_system_is_allowed, written out for the loop over an event's definitions */
PRIVATE __forceinline bool effect_event_placement_allowed(s_effect_particle_system_definition const *definition, s_effect_datum *effect, long const *mode)
{
	bool result = effect_particle_mode_is_allowed(effect, definition->create_in_mode) != 0;
	if (*(short *)&g_local_player_assignments->local_player_header[8] == 1)
	{
		if (result && (definition->location_mode != 2 || *mode == 0) && (definition->location_mode != 1 || *mode == 1))
			return true;
		return false;
	}
	return result;
}

// Creates missing systems and emits only from those allowed by the biped and view settings.
// The step begins scale seconds into the event and lasts unknown seconds.
// @retail 0x179020
void effect_emit_event_particles(long effect_index, real scale, real unknown)
{
	s_effect_datum *effect = DATUM(g_effects, s_effect_datum, effect_index);
	s_effect_event *event = &TAG_GET(s_effect_definition, effect->tag_index)->events[effect->event_index];
	long mode = 0;

	if (effect->weapon_view_index != NONE && !camera_get_view_type(effect->weapon_view_index))
		mode = 1;
	for (long i = 0; i < event->particle_system_count; i++)
	{
		s_effect_particle_system_definition *definition = &event->particle_systems[i];
		bool field_b4 = definition->coordinate_system != 0;

		if (effect_event_placement_allowed(definition, effect, &mode))
		{
			s_particle_system_datum *particle_system = effect_event_slot_particle_system(effect, definition);

			if (particle_system || (particle_system = effect_create_particle_system(effect_index, i)) != 0)
			{
				if (definition->location_index != NONE)
					effect_emit_particle_system(scale, effect, particle_system, definition, unknown, field_b4);
			}
		}
	}
}

// Skips events according to skip_chance. Sustained effects and those driven by object functions loop
// to the restart event or, by default, the first event. An index at or above event_count ends the effect.
// The pointer to effect matches the original's code.
// @retail 0x179190
long effect_choose_next_event(s_effect_datum *effect)
{
	s_effect_datum *const *effect_argument = &effect;
	effect = *effect_argument;
	s_effect_definition *definition = TAG_GET(s_effect_definition, effect->tag_index);
	long restart_index = definition->restart_event_index;
	long last_index = definition->event_count - 1;
	long event_index = effect->event_index;

	if ((TEST_FIELD_BIT(effect->uses_object_functions) || TEST_FIELD_BIT(effect->is_sustained)) && restart_index == NONE)
		restart_index = 0;
	for (;;)
	{
		if ((TEST_FIELD_BIT(effect->uses_object_functions) || TEST_FIELD_BIT(effect->is_sustained)) && event_index == last_index && restart_index != NONE)
			event_index = restart_index;
		else
			event_index++;
		if (event_index >= definition->event_count)
			break;
		real skip_chance = definition->events[event_index].skip_chance;
		if (!(skip_chance > 0.0f))
			break;
		dword *seed = TEST_FIELD_BIT(TAG_GET(s_effect_definition, effect->tag_index)->is_deterministic) ? &g_random_seeds->deterministic_seed : &g_random_seeds->seed;
		real skip_roll = random_next_real(seed, __FILE__, __LINE__);
		if (!(skip_roll < definition->events[event_index].skip_chance))
			break;
	}
	return event_index;
}

// Nothing is inlined into the next function, to match the original's code.
#pragma inline_depth(0)

// Advances up to eight steps per call. An event's delay and active duration each take a step, even
// when zero. Clears the sustain flag after stepping so the caller must renew it for the next update.
// Returns true if the effect was deleted.
// @retail 0x1792b0
bool effect_advance_events(long effect_index, real dt)
{
	s_effect_datum *effect = DATUM(g_effects, s_effect_datum, effect_index);
	s_effect_definition *definition = TAG_GET(s_effect_definition, effect->tag_index);

	if (!TEST_FIELD_BIT(effect->is_finishing))
	{
		long iterations = 0;

		while (dt >= 0.0f)
		{
			if (TEST_FIELD_BIT(effect->is_stopped) || iterations >= 8)
				break;
			real remaining = effect->event_delay - effect->event_elapsed_time;
			real start = effect->event_elapsed_time;
			real step = remaining > dt ? dt : remaining;
			bool finished;

			if (dt >= remaining)
			{
				finished = true;
				effect->event_elapsed_time = effect->event_delay;
				dt -= remaining;
			}
			else
			{
				finished = false;
				effect->event_elapsed_time += dt;
				dt = -1.0f;
			}
			if (TEST_FIELD_BIT(effect->is_event_active))
			{
				if (!TEST_FIELD_BIT(effect->is_hidden))
					effect_emit_event_particles(effect_index, start, step);
				if (!TEST_FIELD_BIT(effect->is_hidden))
					effect_apply_accelerations(effect);
				if (finished)
				{
					long event_index = effect_choose_next_event(effect);

					if (event_index >= definition->event_count)
					{
						if (effect_finish(effect_index))
						{
							effect = 0;
							goto event_done;
						}
						break;
					}
					effect_start_event(effect_index, (short)event_index);
				}
			}
			else if (finished)
			{
				s_effect_event *event = &definition->events[effect->event_index];

				word *flags = &effect->flags;

				*flags |= 1;
				effect->event_elapsed_time = 0.0f;
				effect->unknown68 = -1.0f;
				if (event->duration_lower == event->duration_upper)
					effect->event_delay = event->duration_lower;
				else
					effect->event_delay = random_real_between(effect_choose_random_stream(effect->tag_index), __FILE__, __LINE__, event->duration_lower, event->duration_upper);
				if (!TEST_FIELD_BIT(effect->is_hidden))
					effect_create_event_parts(effect);
				effect_switch_particle_systems(effect);
				effect->previous_event_index = effect->event_index;
			}
			iterations++;
		}
		effect->is_sustained = false;
	}
event_done:
	return effect == 0;
}

#pragma inline_depth()

// Returns true if the effect is deleted, including when its object disappears. A root in a cluster
// supplies velocity and location. For sustained or function-driven effects, visibility and the first
// scale function control stopping and restarting. The velocity pointer matches the original's code.
// @retail 0x1794e0
bool __stdcall effect_update_from_object(long effect_index)
{
	s_effect_datum *effect = DATUM(g_effects, s_effect_datum, effect_index);
	s_effect_definition *definition = TAG_GET(s_effect_definition, effect->tag_index);

	if (effect->object_index != NONE && !object_try_get(effect->object_index, NONE))
	{
		effect_release(effect_index);
		effect = 0;
	}
	if (effect && effect->object_index != NONE)
	{
		long root_index = object_get_root(effect->object_index);
		s_effect_object *root = OBJECT_GET(root_index);

		if (TEST_FIELD_BIT(root->is_in_clusters))
		{
			vector3f *velocity = &effect->velocity;

			*velocity = root->velocity;
			effect->location = root->location;
		}
		else
		{
			effect->location.leaf_index = NONE;
			effect->location.cluster_index = NONE;
			effect->location.bsp_index = g_scenario_loaded_structure;
		}
		if (TEST_FIELD_BIT(effect->uses_object_functions) || TEST_FIELD_BIT(effect->is_sustained))
		{
			bool visible;

			if (effect_object_is_shown(root_index, effect->object_index))
			{
				visible = !effect->scale_a_function || object_find_named_value(effect->object_index, effect->scale_a_function, &effect->scale_a);
				object_find_named_value(effect->object_index, effect->scale_b_function, &effect->scale_b);
				if (effect->tint_color_index)
					object_get_tint_color(effect->object_index, effect->tint_color_index, &effect->origin);
			}
			else
			{
				effect->scale_a = 0.0f;
				effect->scale_b = 0.0f;
				if (effect->tint_color_index)
					effect->origin = *g_color_rgb_white;
				visible = false;
			}
			if (!visible)
			{
				if (!TEST_FIELD_BIT(definition->ends_when_inactive))
				{
					if (!TEST_FIELD_BIT(effect->is_stopped))
						effect_pause_or_finish(effect_index, false);
				}
				else if (effect_finish(effect_index))
					effect = 0;
			}
			else if (TEST_FIELD_BIT(effect->is_stopped))
			{
				if (TEST_FIELD_BIT(effect->finishes_on_resume))
				{
					if (effect_finish(effect_index))
						effect = 0;
				}
				else
					effect_start(effect_index);
			}
		}
		/* These flags also let the root object's cached lighting supply the two effect colors. */
		if (effect && (TEST_FIELD_BIT(definition->flag3) || TEST_FIELD_BIT(definition->flag4)))
		{
			long object_index = effect->object_index;

			if (object_try_get(object_index, NONE))
			{
				long index = object_cached_state_acquire(object_get_root(object_index));

				if (index != NONE)
				{
					byte *datum = g_object_lighting_cache_pool->data + (index & 0xffff) * 0x100;

					if (datum[2])
					{
						effect->color_a = *(dword *)(datum + 0x2c);
						effect->color_b = *(dword *)(datum + 0x28);
					}
				}
			}
		}
	}
	return effect == 0;
}

static inline bool effect_is_attached_in_sky(s_effect_datum *effect)
{
	return cluster_is_in_current_sky(effect->location.cluster_index) && effect->object_index != NONE;
}

// A cluster visible to any player counts for deterministic effects. Others use local visibility.
// Cutscenes and sky attachments bypass this test if the effect has a cluster. Becoming hidden ends
// effects that are neither sustained nor driven by object functions. Returns true on deletion.
// @retail 0x179730
bool effect_hide_or_end_unseen(long effect_index)
{
	s_effect_datum *effect = DATUM(g_effects, s_effect_datum, effect_index);
	s_effect_definition *definition = TAG_GET(s_effect_definition, effect->tag_index);
	bool hidden = true;

	if (effect->location.cluster_index != NONE)
	{
		if (effect_is_attached_in_sky(effect) || (g_cutscene_globals && ((byte *)g_cutscene_globals)[5]))
			hidden = false;
		else if (TEST_FIELD_BIT(definition->is_deterministic))
			hidden = !location_is_visible_to_players(&effect->location);
		else
			hidden = !location_is_locally_visible(&effect->location);
	}
	if (hidden != (((byte)effect->flags >> 3) & 1))
	{
		word *flags = &effect->flags;

		if (hidden)
			*flags |= 8;
		else
			*flags &= ~8;
		if (hidden && !TEST_FIELD_BIT(effect->uses_object_functions) && !TEST_FIELD_BIT(effect->is_sustained) && effect_finish(effect_index))
			effect = 0;
	}
	return effect == 0;
}

// Deletes an ended effect that has no particle systems left; returns true if it did.
// @retail 0x179810
bool effect_delete_if_finished(long effect_index)
{
	s_effect_datum *effect = DATUM(g_effects, s_effect_datum, effect_index);

	if (TEST_FIELD_BIT(effect->is_finishing) && effect->first_particle_system_index == NONE)
	{
		effect_release(effect_index);
		effect = 0;
	}
	return effect == 0;
}

// Updates one effect by a time step: its object, its visibility, its end and its events.
// @retail 0x179850
void effect_advance_single(long effect_index, real dt)
{
	if (!effect_update_from_object(effect_index) && !effect_hide_or_end_unseen(effect_index) && !effect_delete_if_finished(effect_index))
		effect_advance_events(effect_index, dt);
}

/* the next location that is not on a first person weapon */
static __forceinline s_effect_location_datum *effect_next_acceleration_location(s_effect_datum *effect, long *location_index)
{
	s_effect_location_datum *location = 0;

	if (*location_index != NONE)
	{
		location = DATUM(g_effect_locations, s_effect_location_datum, *location_index);
		*location_index = location->next_index;
		if (location->node_index != NONE && (location->node_index & 0x8000))
			location = effect_location_next(effect, location_index, 0);
	}
	return location;
}

// Applies an impulse in a random direction within each acceleration cone at the specified markers,
// skipping first person weapon markers. Records the effect's owner as the cause.
// @retail 0x179fb0
void effect_apply_accelerations(s_effect_datum *effect)
{
	s_effect_event *event = &TAG_GET(s_effect_definition, effect->tag_index)->events[effect->event_index];

	if (effect->object_index != NONE)
	{
		s_effect_object_tag *object_definition = TAG_GET(s_effect_object_tag, OBJECT_GET(effect->object_index)->tag_index);

		for (long i = 0; i < event->acceleration_count; i++)
		{
			s_effect_acceleration *acceleration = &event->accelerations[i];

			if (acceleration->location != NONE)
			{
				long location_index = effect->location_indices[acceleration->location];
				s_effect_location_datum *location;

				while ((location = effect_next_acceleration_location(effect, &location_index)) != 0)
				{
					point3f point;
					vector3f direction;

					if (location->node_index != NONE)
					{
						transform4x3f matrix;

						effect_node_to_world(location->node_index, effect, &matrix);
						matrix_transform_point(&matrix, &location->matrix.position, &point);
						effect_direction_to_world(&matrix, &location->matrix.forward, &direction);
					}
					else
					{
						point = location->matrix.position;
						direction = location->matrix.forward;
					}
					vector3f impulse;

					random_vector_in_cone(&g_random_seeds->deterministic_seed, &direction, acceleration->inner_cone_angle, acceleration->outer_cone_angle, &impulse);
					normalize3d(&impulse);
					vector3f_scale(&impulse, acceleration->acceleration * object_definition->acceleration_scale, &impulse);

					s_effect_object *object = OBJECT_GET(effect->object_index);

					object->owner_unknown4 = effect->owner.object_index;
					object->owner_unknown0 = effect->owner.player_index;
					object->owner_unknown8 = effect->owner.team;
					object_apply_impulse(effect->object_index, NONE, &point, &impulse, NULL);
				}
			}
		}
	}
}

// Draws a random value from a range. In each of a_scales and b_scales, the bit at index bit scales
// the lower bound and the next bit scales the range width by the corresponding effect scale.
// @retail 0x177c50
real effect_random_value_scaled(dword *seed, real lower, real upper, dword a_scales, dword b_scales, s_effect_datum *effect, long bit)
{
	real base = lower;

	if (a_scales & (1 << (byte)bit))
		base = effect->scale_a * lower;
	if (b_scales & (1 << (byte)bit))
		base = effect->scale_b * base;

	real range = upper - lower;

	if (a_scales & (1 << (bit + 1)))
		range = effect->scale_a * range;
	if (b_scales & (1 << (bit + 1)))
		range = effect->scale_b * range;
	return base + range * ((real)_random(seed, __FILE__, __LINE__) * (1.f / 65535.f));
}

// Draws a random speed and a random direction within a cone. Bits 0 and 1 of a_scales and b_scales let the
// effect's scales change the speed, bit 2 the angle of the cone.
// @retail 0x177d10
void effect_part_scatter_direction(s_effect_datum *effect, dword *seed, vector3f const *forward, vector3f *direction, vector3f *velocity, real lower, real upper, real cone_angle, dword a_scales, dword b_scales)
{
	real speed = effect_random_value_scaled(seed, lower, upper, a_scales, b_scales, effect, 0);
	real angle = cone_angle;

	if (a_scales & 4)
		angle = effect->scale_a * angle;
	if (b_scales & 4)
		angle = effect->scale_b * angle;
	angle = angle * ((real)_random(seed, __FILE__, __LINE__) * (1.f / 65535.f));
	*direction = *forward;
	if (angle != 0.0f)
	{
		real s = (real)sin(angle);
		real c = (real)cos(angle);
		vector3f axis = g_random_unit_vector_table[random_index(seed, 0x402)];
		real axis_k = axis.k;
		real t = (direction->i * axis.i + direction->j * axis.j + direction->k * axis_k) * (1.0f - c);
		real cross_j = direction->k * axis.i - direction->i * axis_k;
		real cross_k = direction->i * axis.j - direction->j * axis.i;
		real cross_i = direction->j * axis_k - direction->k * axis.j;

		direction->i = direction->i * c + axis.i * t - cross_i * s;
		direction->j = direction->j * c + axis.j * t - cross_j * s;
		direction->k = direction->k * c + axis_k * t - cross_k * s;
	}
	velocity->i = direction->i * speed;
	velocity->j = direction->j * speed;
	velocity->k = direction->k * speed;
}

// Draws a random axis and spin, or gives zero. Bits 3 and 4 of a_scales and b_scales let the effect's scales
// change the spin.
// @retail 0x177f60
void effect_part_draw_spin(s_effect_datum *effect, dword a_scales, dword b_scales, dword *seed, vector3f *vector, real lower, real upper)
{
	real magnitude = effect_random_value_scaled(seed, lower, upper, a_scales, b_scales, effect, 3);

	if (magnitude != 0.0f)
	{
		*vector = g_random_unit_vector_table[random_index(seed, 0x402)];
		vector->i *= magnitude;
		vector->j *= magnitude;
		vector->k *= magnitude;
	}
	else
	{
		*vector = *g_real_math_zero_vector3d;
	}
}

// Creates a swarm, damage, decal, object, light or sound. Unless always_places_decal is set, decals
// at least 20 units from every local camera after zoom adjustment have a 25% chance of placement.
// 'coln' only draws a random number. effect_submit_flares_and_lights updates flares, light beams and liquids.
// @retail 0x17a8a0
void effect_create_part(s_effect_location_datum *location, bool detached, s_effect_datum *effect, vector3f const *up, s_effect_part *part, point3f const *point, vector3f const *forward, real scale)
{
	switch (part->base_group_tag)
	{
	case 'char':
		if (part->tag_index != NONE && !(location->node_index != NONE && (location->node_index & 0x8000)))
		{
			long node_index = EFFECT_NODE_INDEX(location->node_index);

			ai_spawn_swarm_from_effect(part->tag_index, game_time_seconds_to_ticks(effect->event_delay), effect->object_index, node_index, part->velocity_lower, part->velocity_upper, &location->matrix);
		}
		break;
	case 'coln':
		random_real_between(&g_random_seeds->seed, __FILE__, __LINE__, part->radius_lower, part->radius_upper);
		break;
	case 'jpt!':
	{
		s_effect_damage_data data;

		data.material_index = NONE;
		damage_event_initialize((s_damage_event *)&data, part->tag_index);
		data.owner = effect->owner;
		data.location = effect->location;
		data.scale = scale;
		data.origin = *point;
		data.position = *point;
		data.direction = *forward;
		data.forward = *forward;
		damage_apply_in_radius((s_damage_event *)&data, NONE);
		break;
	}
	case 'deca':
	{
		s_random_globals *random = g_random_seeds;

		if (TEST_FIELD_BIT(part->always_places_decal) || camera_observer_is_near_point(1, point, 20.0f) || random_draw_fraction(&random->seed) < 0.25f)
		{
			vector3f direction;
			vector3f velocity;

			effect_part_scatter_direction(effect, &random->seed, forward, &direction, &velocity, part->velocity_lower, part->velocity_upper, part->velocity_cone_angle, part->a_scales, part->b_scales);
			decal_place_at_point(point, g_effect_current_source, part->tag_index, &velocity, random_real_between(&random->seed, __FILE__, __LINE__, part->radius_lower, part->radius_upper), 0, NONE, 0);
		}
		break;
	}
	case 'obje':
	{
		s_effect_object_placement data;

		object_placement_set_defaults(&data, part->tag_index, effect->object_index, &effect->owner);
		if (simulation_object_can_create_here(&data))
		{
			dword *seed = &g_random_seeds->deterministic_seed;
			vector3f direction;

			data.position = *point;
			data.forward = *forward;
			data.up = *up;
			effect_part_scatter_direction(effect, seed, forward, &direction, &data.velocity, part->velocity_lower, part->velocity_upper, part->velocity_cone_angle, part->a_scales, part->b_scales);
			data.velocity.i = effect->velocity.i + data.velocity.i;
			data.velocity.j = effect->velocity.j + data.velocity.j;
			data.velocity.k = effect->velocity.k + data.velocity.k;
			effect_part_draw_spin(effect, part->a_scales, part->b_scales, seed, &data.angular_velocity, part->angular_velocity_lower, part->angular_velocity_upper);

			long object_index = object_new_from_placement(&data);

			if (object_index != NONE)
			{
				object_list_update(object_index, true, 0);
				simulation_object_create_entities(object_index);
			}
		}
		break;
	}
	case 'ligh':
		if (effect->object_index != NONE && !detached)
		{
			long node_index = EFFECT_NODE_INDEX(location->node_index);

			light_create_for_effect(part->tag_index, effect->object_index, node_index, &location->matrix.position, &location->matrix.forward, &location->matrix.up, scale);
		}
		else
		{
			light_create_for_effect(part->tag_index, NONE, NONE, point, forward, up, scale);
		}
		break;
	case 'snd!':
		if (effect->object_index != NONE && !detached)
		{
			short node_index = EFFECT_NODE_INDEX(location->node_index);

			sound_play_on_node(effect->object_index, node_index, &location->matrix.position, &location->matrix.forward, scale, part->tag_index);
		}
		else
		{
			s_sound_position position;

			position.position = *point;
			position.compressed_forward = vector3d_compress(forward);
			position.velocity = *g_real_math_zero_vector3d;
			position.location = effect->location;
			sound_play_at_position(&position, scale, part->tag_index);
		}
		break;
	case 'lens':
	case 'MGS2':
	case 'tdtl':
		break;
	default:
		if (!g_effect_unknown_part_type_seen)
			g_effect_unknown_part_type_seen = true;
		break;
	}
}

static inline vector3f *effect_part_rotate_axis(transform4x3f const *matrix, vector3f const *vector, vector3f *out)
{
	real x = vector->i;
	real y = vector->j;
	real z = vector->k;
	out->i = matrix->up.i * z + matrix->left.i * y + matrix->forward.i * x;
	out->j = matrix->up.j * z + matrix->left.j * y + matrix->forward.j * x;
	out->k = matrix->up.k * z + matrix->left.k * y + matrix->forward.k * x;
	return out;
}

// Creates parts that pass the biped and water tests, skipping first person weapon markers. A part may
// face down or seek free space near its marker. Bit 5 of a_scales or b_scales applies the corresponding
// effect scale.
// @retail 0x17a380
void __stdcall effect_create_event_parts(s_effect_datum *effect)
{
	s_effect_definition *definition = TAG_GET(s_effect_definition, effect->tag_index);
	s_effect_event *event = &definition->events[effect->event_index];

	for (short i = 0; i < event->part_count; i++)
	{
		s_effect_part *part = &event->parts[i];
		short location_index = part->location;

		if (location_index < 0 || location_index >= definition->location_count || part->tag_index == NONE || location_index == NONE)
			continue;
		bool reversed = TEST_FIELD_BIT(effect->uses_dead_biped_parts);
		short mode = part->create_in_mode;
		bool in_mode = reversed ? mode != 1 : mode != 2;
		if (!in_mode)
			continue;

		long next_index = effect->location_indices[location_index];
		s_effect_location_datum *location;

		while ((location = effect_location_next(effect, &next_index, 0)) != 0)
		{
			bool detached = TEST_FIELD_BIT(part->is_detached);
			point3f point;
			vector3f forward;
			vector3f up;
			bool create;

			if (location->node_index != NONE)
			{
				transform4x3f matrix;

				effect_node_to_world(location->node_index, effect, &matrix);
				matrix_transform_point(&matrix, &location->matrix.position, &point);
				effect_part_rotate_axis(&matrix, &location->matrix.forward, &forward);
				effect_part_rotate_axis(&matrix, &location->matrix.up, &up);
			}
			else
			{
				point = location->matrix.position;
				forward = location->matrix.forward;
				up = location->matrix.up;
			}
			bool oriented = TEST_FIELD_BIT(part->faces_down);

			if (oriented)
			{
				forward = *g_real_math_down3d;
				up = *g_real_math_forward3d;
			}
			bool scattered = TEST_FIELD_BIT(part->seeks_free_space);

			if (scattered)
			{
				real upper = part->radius_upper;
				real lower = part->radius_lower;
				real radius = lower + (upper - lower) * (random_next_real(&g_random_seeds->seed, __FILE__, __LINE__));
				real scatter_radius;
				long object_index = effect->object_index;

				if (object_index != NONE)
					object_index = object_get_controlling_parent(object_index);
				collision_fit_sphere_in_free_space(0xd800005, &point, radius, object_index, NONE, &point, &scatter_radius);
				detached = true;
			}
			create = effect_can_create_in_environment(part->create_in, &point, &effect->location);
			if (create)
			{
				real scale = 1.0f;

				if (part->a_scales & 0x20)
					scale = effect->scale_a;
				if (part->b_scales & 0x20)
					scale = effect->scale_b * scale;
				if (!TEST_FIELD_BIT(effect->suppresses_object_parts) || part->base_group_tag != 'obje')
					effect_create_part(location, detached, effect, &up, part, &point, &forward, scale);
			}
		}
	}
}

/* the next location of an effect that fits the location mode of a particle system's definition; the mode is
   read again at every step to match the original's code */
static inline s_effect_location_datum *effect_particle_system_location_next(s_effect_datum *effect, long *location_index, s_effect_particle_system_definition const *definition)
{
	word mode = definition->location_mode;

	return effect_location_next(effect, location_index, mode);
}

// Moves the emitters of a particle system that stays with its effect (coordinate_system not 0) to the
// effect's locations and gives it the effect's colors. Returns the next particle system of the effect. Only
// location_index of the spawn record is used; the whole record is there to match the original's code.
// @retail 0x177040
long __stdcall effect_move_particle_system(long particle_system_index, long effect_index)
{
	s_effect_datum *effect = DATUM(g_effects, s_effect_datum, effect_index);
	s_particle_system_datum *particle_system = DATUM(g_particle_system_pool, s_particle_system_datum, particle_system_index);
	long next_index = particle_system->next_index;
	s_effect_particle_system_definition *definition = particle_system->particle_system_lookup_source_block();
	long location_index = effect->location_indices[definition->location_index];

	if (definition->coordinate_system != 0)
	{
		s_particle_system_spawn spawn;
		dword color_a = effect->color_a;
		dword color_b = effect->color_b;
		s_effect_location_datum *location;

		spawn.location_index = particle_system->location_index;
		{
			s_effect_particle_system_definition *owning_definition = particle_system->particle_system_lookup_source_block();
			c_particle_tag_interface *particle_definition = particle_get_tag_interface(owning_definition->tag_index);

			particle_system->particle_system_set_tint(color_a, color_b, particle_definition->multiplied(), particle_definition->tinted());
		}
		while ((location = effect_particle_system_location_next(effect, &location_index, definition)) != 0)
		{
			transform4x3f matrix;
			transform4x3f *location_matrix = effect_location_get_matrix(location, effect, &matrix, true);
			bool field_b4 = location->node_index != NONE && (location->node_index & 0x8000);

			if (spawn.location_index != NONE)
			{
				s_particle_location_datum *particle_location = DATUM(g_particle_location_pool, s_particle_location_datum, spawn.location_index);

				particle_location_move_emitters(particle_location, particle_system, location_matrix, field_b4);
				spawn.location_index = particle_location->next_index;
			}
		}
	}
	return next_index;
}

/* moves a point from the space of a matrix to the world */
static inline point3f *effect_danger_point_to_world(transform4x3f const *matrix, point3f const *point, point3f *out)
{
	real x = point->x;
	real y = point->y;
	real z = point->z;

	if (matrix->scale != 1.0f)
	{
		x = matrix->scale * x;
		y = matrix->scale * y;
		z = matrix->scale * z;
	}
	out->x = (matrix->left.i * y + matrix->forward.i * x) + matrix->up.i * z + matrix->position.x;
	out->y = (matrix->left.j * y + matrix->forward.j * x) + matrix->up.j * z + matrix->position.y;
	out->z = matrix->up.k * z + matrix->left.k * y + matrix->forward.k * x + matrix->position.z;
	return out;
}

// A checkpoint waits if a player's bounding sphere touches or overlaps a running effect's danger sphere.
// Only locations under the first marker name count, excluding first person weapon locations.
// @retail 0x1778d0
bool effects_any_near_player(void)
{
	bool result = false;
	long effect_index = data_datum_index(g_effects, record_pool_get_next_used_index(g_effects, 0));

	while (effect_index != NONE)
	{
		s_effect_datum *effect = DATUM(g_effects, s_effect_datum, effect_index);
		s_effect_definition *definition = TAG_GET(s_effect_definition, effect->tag_index);

		if (!TEST_FIELD_BIT(effect->is_stopped) && definition->danger_radius != 0.0f)
		{
			long player_index = NONE;

			for (;;)
			{
				long next = data_find_index(g_player_records, player_index + 1);

				if (next == NONE)
					break;

				s_effect_player *player = (s_effect_player *)(g_player_records->data + g_player_records->size * next);

				player_index = next;
				if (!player)
					break;
				if (player->unit_index != NONE)
				{
					s_effect_object *unit = OBJECT_GET(player->unit_index);
					long location_index = effect->location_indices[0];
					s_effect_location_datum *location;

					while ((location = effect_location_next_inline(effect, &location_index, 0)) != 0)
					{
						point3f point;
						vector3f delta;

						if (location->node_index != NONE)
						{
							transform4x3f matrix;

							effect_node_to_world(location->node_index, effect, &matrix);
							effect_danger_point_to_world(&matrix, &location->matrix.position, &point);
						}
						else
						{
							point = location->matrix.position;
						}
						vector3d_from_points3d(&unit->bounding_center, &point, &delta);

						real radius = unit->bounds_radius + definition->danger_radius;

						if (length_sq3f(&delta) <= radius * radius)
						{
							result = true;
							goto done;
						}
					}
				}
			}
		}
		effect_index = data_datum_index(g_effects, data_find_index(g_effects, effect_index == NONE ? 0 : (effect_index & 0xffff) + 1));
	}
done:
	return result;
}

bool object_is_in_first_person_view(long object_index);
bool lens_flare_queue_for_view(long tag, bool alternate, long c, long d, long e, point3f const *position, vector3f const *direction, color3f const *color, real alpha, real amount, real scale);
void light_beam_queue_draw(long a, long b, point3f const *position, vector3f const *first,
	vector3f const *second, real scale, real width, vector3f const *third);
real curve_evaluate_transition(real x, short curve);

/* the part of the current event's duration that is left, from 0 to 1 */
PRIVATE inline real effect_event_fraction_remaining(s_effect_datum const *effect)
{
	real result = 1.0f - effect->event_elapsed_time / effect->event_delay;
	if (result < 0.0f)
		result = 0.0f;
	else if (result > 1.0f)
		result = 1.0f;
	return result;
}

// Queues the lens flares (at most 64) and light beams of the current event for drawing and fades its liquids.
// In the first person view of the user of its weapon only the locations on that weapon count, elsewhere only
// the others.
// @retail 0x179880
void __stdcall effect_submit_flares_and_lights(s_effect_datum *effect, long effect_index)
{
	s_effect_definition *definition = TAG_GET(s_effect_definition, effect->tag_index);
	s_effect_event *event = &definition->events[effect->event_index];
	long flare_index = 0;
	for (long i = 0; i < event->part_count; ++i)
	{
		s_effect_part *part = &event->parts[i];
		if ((part->group_tag == 'lens' || part->group_tag == 'MGS2' || part->group_tag == 'tdtl') &&
			part->tag_index != NONE && part->location >= 0 && part->location < definition->location_count)
		{
			long index = effect->location_indices[part->location];
			short mode;
			if (effect->weapon_view_index != NONE && g_render_view_storage.view_context.local_user == effect->weapon_view_index && !camera_get_view_type(effect->weapon_view_index))
				mode = 1;
			else
				mode = 2;
			s_effect_location_datum *location;
			while ((location = effect_location_next(effect, &index, mode)) != 0)
			{
				point3f position = location->matrix.position;
				vector3f forward = location->matrix.forward;
				vector3f up = location->matrix.up;
				real scale = 1.0f;
				color3f color = *(color3f *)&g_color_argb_white->red;
				if (part->a_scales & 0x20)
					scale = effect->scale_a;
				if (part->b_scales & 0x20)
					scale = effect->scale_b * scale;
				if (location->node_index != NONE)
				{
					transform4x3f matrix;
					effect_node_to_world(location->node_index, effect, &matrix);
					(void)position.y;
					matrix_transform_point(&matrix, &position, &position);
					effect_direction_to_world(&matrix, &forward, &forward);
					effect_direction_to_world(&matrix, &up, &up);
				}
				if (part->group_tag == 'lens')
				{
					if (flare_index < 64)
					{
						if (effect->event_delay != 0.0f)
						{
							byte *tag = TAG_GET(byte, part->tag_index);
							real remaining = effect_event_fraction_remaining(effect);
							scale *= 1.0f - curve_evaluate_transition(1.0f - remaining, *(short *)(tag + 0x3c));
						}
						lens_flare_queue_for_view(part->tag_index, object_is_in_first_person_view(effect->object_index), 1, effect_index & 0xffff, flare_index, &position, &forward, (color3f const *)&effect->origin, 1.0f, scale, 1.0f);
						++flare_index;
					}
				}
				else if (part->group_tag == 'MGS2')
				{
					if (effect->event_delay != 0.0f)
					{
						byte *tag = TAG_GET(byte, part->tag_index);
						if (*(long *)(tag + 8) > 0 && !(**(byte **)(tag + 0xc) & 0x10))
						{
							real remaining = effect_event_fraction_remaining(effect);
							color.red *= remaining;
							color.green *= remaining;
							color.blue *= remaining;
						}
					}
					light_beam_queue_draw(effect->object_index, part->tag_index, &position, &forward, &up, 1.0f, scale, (vector3f const *)&color);
				}
				else if (part->group_tag == 'tdtl')
				{
					real remaining = 1.0f;
					if (effect->event_delay > 0.0f)
						remaining = effect_event_fraction_remaining(effect);
					liquid_set_opacity_on_object(part->tag_index, effect->object_index, remaining);
				}
			}
		}
	}
}

// Queues beams at all matching markers, including first person weapon markers. A zero duration gives
// the beam a progress fraction of zero.
// @retail 0x179e80
void __stdcall effect_submit_beams(s_effect_datum *effect)
{
	s_effect_event *event = &TAG_GET(s_effect_definition, effect->tag_index)->events[effect->event_index];

	for (long i = 0; i < event->beam_count; i++)
	{
		s_effect_beam *beam = &event->beams[i];
		real progress = effect->event_delay > 0.0f ? effect->event_elapsed_time / effect->event_delay : 0.0f;

		long location_index = effect->location_indices[beam->location];
		s_effect_location_datum *location;

		while ((location = effect_location_next_inline(effect, &location_index, 3)) != 0)
		{
			if (location->node_index != NONE)
			{
				transform4x3f node_matrix;
				transform4x3f matrix;

				effect_node_to_world(location->node_index, effect, &node_matrix);
				matrix4x3_concatenate(&node_matrix, &location->matrix, &matrix);
				effect_beam_queue_draw(beam, progress, &matrix);
			}
			else
			{
				effect_beam_queue_draw(beam, progress, &location->matrix);
			}
		}
	}
}

// Queues the lens flares, light beams and beams of every effect whose event is running and visible.
// @retail 0x176bb0
void effects_submit_visible_parts(void)
{
	long effect_index = data_datum_index(g_effects, record_pool_get_next_used_index(g_effects, 0));

	while (effect_index != NONE)
	{
		s_effect_datum *effect = DATUM(g_effects, s_effect_datum, effect_index);

		if (TEST_FIELD_BIT(effect->is_event_active) && !TEST_FIELD_BIT(effect->is_stopped) && !TEST_FIELD_BIT(effect->is_hidden) && !TEST_FIELD_BIT(effect->is_finishing))
		{
			effect_submit_flares_and_lights(effect, effect_index);
			effect_submit_beams(effect);
		}
		effect_index = data_datum_index(g_effects, data_find_index(g_effects, effect_index == NONE ? 0 : (effect_index & 0xffff) + 1));
	}
}

// Updates every effect for a game tick: its object, its visibility, its end and its events.
// @retail 0x176e40
void effects_advance_tick(void)
{
	real dt = g_game_time_globals->rate;
	long effect_index = data_datum_index(g_effects, record_pool_get_next_used_index(g_effects, 0));

	while (effect_index != NONE)
	{
		if (!effect_update_from_object(effect_index) && !effect_hide_or_end_unseen(effect_index))
		{
			bool const &deleted = effect_delete_if_finished(effect_index);
			if (!deleted) effect_advance_events(effect_index, dt);
		}
		effect_index = data_datum_index(g_effects, data_find_index(g_effects, effect_index == NONE ? 0 : (effect_index & 0xffff) + 1));
	}
}

// Moves emitters that follow effects to their markers, then advances the root particle systems by a frame.
// @retail 0x176f60
void effects_advance_frame(real dt)
{
	long effect_index = data_datum_index(g_effects, record_pool_get_next_used_index(g_effects, 0));

	while (effect_index != NONE)
	{
		long particle_system_index = DATUM(g_effects, s_effect_datum, effect_index)->first_particle_system_index;

		if (particle_system_index != NONE)
		{
			do
			{
				particle_system_index = effect_move_particle_system(particle_system_index, effect_index);
			}
			while (particle_system_index != NONE);
		}
		effect_index = data_datum_index(g_effects, data_find_index(g_effects, effect_index == NONE ? 0 : (effect_index & 0xffff) + 1));
	}
	particle_systems_advance_roots(dt);
}

// Rebuilds attached effects' locations when user unknown58 equips the weapon. On removal, deletes only
// that user's first person weapon locations.
// @retail 0x1776e0
void effects_set_first_person_weapon(long unknown58, long object_index, bool attach)
{
	long effect_index = data_datum_index(g_effects, record_pool_get_next_used_index(g_effects, 0));

	while (effect_index != NONE)
	{
		s_effect_datum *effect = DATUM(g_effects, s_effect_datum, effect_index);

		if (attach)
		{
			if (effect->object_index == object_index && TEST_FIELD_BIT(effect->is_attached))
			{
				effect->weapon_view_index = unknown58;
				effect_create_locations(effect_index, effect->object_index, unknown58, 0, 0, NONE);
			}
		}
		else if (effect->weapon_view_index == unknown58 && effect->object_index == object_index)
		{
			s_effect_definition *definition = TAG_GET(s_effect_definition, effect->tag_index);

			for (long i = 0; i < definition->location_count; i++)
			{
				long *location_index = &effect->location_indices[i];

				while (*location_index != NONE)
				{
					s_effect_location_datum *location = DATUM(g_effect_locations, s_effect_location_datum, *location_index);

					if (location->node_index != NONE && (location->node_index & 0x8000))
					{
						long next_index = location->next_index;

						record_pool_release(g_effect_locations, *location_index);
						*location_index = next_index;
					}
					else
					{
						location_index = &location->next_index;
					}
				}
			}
			effect->weapon_view_index = NONE;
		}
		effect_index = data_datum_index(g_effects, data_find_index(g_effects, effect_index == NONE ? 0 : (effect_index & 0xffff) + 1));
	}
}

// Keeps an effect going until its next update, with new velocity, scales and placement. values holds half the
// width and half the height of the area that particles start in. Returns false if the effect is gone.
// @retail 0x17b030
bool effect_sustain_with_motion(long effect_index, vector3f const *velocity, real scale_a, real scale_b, transform4x3f const *matrix, real const *values)
{
	s_effect_datum *effect = (s_effect_datum *)record_pool_lookup_checked(g_effects, effect_index);
	bool result = false;

	if (effect)
	{
	s_effect_definition *definition = TAG_GET(s_effect_definition, effect->tag_index);

	effect->is_sustained = true;
	if (velocity)
		effect->velocity = *velocity;
	if (values)
	{
		effect->spawn_half_width = values[0];
		effect->spawn_half_height = values[1];
	}
	effect->scale_a = scale_a;
	effect->scale_b = scale_b;
	if (matrix)
	{
		for (long i = 0; i < definition->location_count; i++)
		{
			long location_index = effect->location_indices[i];

			while (location_index != NONE)
			{
				s_effect_location_datum *location = DATUM(g_effect_locations, s_effect_location_datum, location_index);

				transform4x3f *location_matrix = &location->matrix;

				location_index = location->next_index;
				*location_matrix = *matrix;
				location_matrix->scale = 1.0f;
			}
		}
	}
	result = true;
	}
	return result;
}

// Rebuilds marker locations after a model change for the first effect slot only. An empty slot ends
// the search even if later slots have effects.
// @retail 0x17b1d0
void object_update_effect_locations(long object_index)
{
	s_effect_object *object = OBJECT_GET(object_index);
	long count = object->attachments_size / sizeof(s_effect_attachment);
	s_effect_attachment *attachments = (s_effect_attachment *)((byte *)object + object->attachments_offset);

	for (long i = 0; i < count; i++)
	{
		if (attachments[i].type == 2)
		{
			long effect_index = attachments[i].index;
			s_effect_datum *effect = (s_effect_datum *)record_pool_lookup_checked(g_effects, effect_index);

			if (effect)
				effect_create_locations(effect_index, effect->object_index, effect->weapon_view_index, 0, 0, NONE);
			return;
		}
	}
}

// Returns the first sound location's world position and direction, along with the effect's scale_a.
// Returns false if the location is missing.
// @retail 0x17b2d0
bool effect_get_looping_sound_position(long effect_index, point3f *point, vector3f *forward, real *scale)
{
	bool result = false;
	s_effect_datum *effect = DATUM(g_effects, s_effect_datum, effect_index);

	if (effect)
	{
		s_effect_definition *definition = TAG_GET(s_effect_definition, effect->tag_index);
		long location_index = effect->location_indices[definition->looping_sound_location];
		s_effect_location_datum *location = effect_location_next(effect, &location_index, 3);

		if (location)
		{
			transform4x3f node_matrix;
			transform4x3f world_matrix;
			transform4x3f *matrix;

			if (location->node_index != NONE)
			{
				effect_node_to_world(location->node_index, effect, &node_matrix);
				matrix4x3_concatenate(&node_matrix, &location->matrix, &world_matrix);
				matrix = &world_matrix;
			}
			else
			{
				matrix = &location->matrix;
			}
			*point = matrix->position;
			*forward = matrix->forward;
			*scale = effect->scale_a;
			result = true;
		}
	}
	return result;
}

/* the next location that is not on a first person weapon; the reference matches the original's code */
static __forceinline s_effect_location_datum *effect_detach_location_next(s_effect_datum *effect, long *location_index, s_effect_location_datum *&location)
{
	if (*location_index == NONE)
		return 0;
	location = DATUM(g_effect_locations, s_effect_location_datum, *location_index);
	*location_index = location->next_index;
	if (location->node_index != NONE && (location->node_index & 0x8000))
		location = effect_location_next(effect, location_index, 0);
	return location;
}

// Returns true if the effect is gone. If particle systems remain, detaches the effect and fixes the
// locations selected by the tag's location flags in world space, skipping first person weapon markers.
// @retail 0x17b490
bool effect_leave_object(long effect_index)
{
	s_effect_datum *effect = DATUM(g_effects, s_effect_datum, effect_index);
	bool result = true;

	if (!effect_finish(effect_index))
	{
		s_effect_definition *definition = TAG_GET(s_effect_definition, effect->tag_index);

		for (long i = 0; i < definition->location_count; i++)
		{
			long location_index = effect->location_indices[i];
			bool field_b4 = i < 16 ? (definition->location_flags_low & (1 << i)) != 0 : (definition->location_flags_high & (1 << (i - 16))) != 0;

			if (field_b4)
			{
				s_effect_location_datum *location;

				while ((location = effect_detach_location_next(effect, &location_index, location)) != 0)
				{
					if (location->node_index != NONE)
					{
						transform4x3f node_matrix;

						effect_node_to_world(location->node_index, effect, &node_matrix);
						matrix4x3_concatenate(&node_matrix, &location->matrix, &location->matrix);
					}
					location->node_index = NONE;
				}
			}
		}
		effect->object_index = NONE;
		effect_update_location(effect);
		result = false;
	}
	return result;
}

// Ends or detaches all effects that are on an object being deleted.
// @retail 0x17b3c0
void __stdcall effects_on_object_deleted(long object_index)
{
	s_record_pool *effects = g_effects;
	long effect_index = data_datum_index(effects, record_pool_get_next_used_index(effects, 0));

	while (effect_index != NONE)
	{
		if (DATUM(effects, s_effect_datum, effect_index)->object_index == object_index)
			effect_leave_object(effect_index);
		effect_index = data_datum_index(effects, data_find_index(effects, effect_index == NONE ? 0 : (effect_index & 0xffff) + 1));
	}
}

// Starts an effect again if it still exists and is of the given tag; returns whether it did.
// @retail 0x17b160
bool effect_restart_if_same_tag(long effect_index, long tag_index)
{
	s_effect_datum *effect = effect_try_and_get(effect_index);
	bool result = false;

	if (effect && effect->tag_index == tag_index)
	{
		effect->is_finishing = false;
		result = true;
		effect_start(effect_index);
	}
	return result;
}

// Uses the supplied colors or the root object's cached lighting. If neither is available and search is
// set, samples the impact surface or traces rays from the first marker list. Saves any colors found
// in the caller's parameters.
// @retail 0x17b5d0
void effect_choose_colors(s_effect_datum *effect, long object_index, s_effect_parameters *parameters, bool search)
{
	bool found = false;

	if (parameters && TEST_FIELD_BIT(parameters->colors_set))
	{
		effect->color_a = parameters->color_a;
		effect->color_b = parameters->color_b;
		found = true;
	}
	else if (object_try_get(object_index, NONE))
	{
		long index = object_cached_state_acquire(object_get_root(object_index));

		if (index != NONE)
		{
			byte *datum = g_object_lighting_cache_pool->data + (index & 0xffff) * 0x100;

			if (datum[2])
			{
				effect->color_a = *(dword *)(datum + 0x2c);
				effect->color_b = *(dword *)(datum + 0x28);
				found = true;
			}
		}
	}
	if (search && !found)
	{
		s_effect_color_query query;
		long location_index = effect->location_indices[0];

		query.normal_x = 0.0f;
		query.normal_y = 0.0f;
		query.color_a = 0xff404040;
		query.color_b = 0xff404040;
		query.normal_z = -1.0f;
		if (!parameters || !parameters->source || surface_lighting_sample_collision(parameters->source, &query))
		{
			s_effect_location_datum *location = effect_location_next(effect, &location_index, 3);

			if (!location)
				goto done;
			{
				transform4x3f matrix;
				transform4x3f *location_matrix = effect_location_get_matrix(location, effect, &matrix, false);

				if (surface_lighting_trace_rays(0, NONE, 0, &query, 0, &location_matrix->position))
					goto done;
			}
		}
		found = true;
		effect->color_a = query.color_b;
		effect->color_b = query.color_a;
	}
done:
	if (parameters && !TEST_FIELD_BIT(parameters->colors_set) && found)
	{
		parameters->colors_set = true;
		parameters->color_a = effect->color_a;
		parameters->color_b = effect->color_b;
	}
}

#include "window_channels.h"

/* a screen of the menu; the focused one leads to the others through child */
struct s_effect_menu_screen
{
    byte unknown00[4];
    s_effect_menu_screen *parent;
    byte unknown08[8];
    s_effect_menu_screen *child;
    byte unknown14[0x70 - 0x14];
    long screen_id;
};
typedef char assert_effect_preview_focus[
    (offsetof(c_window_manager, windows_5) + 4 * sizeof(c_menu_window_channel)
     + offsetof(c_window_channel, focus) == 0x1c8) ? 1 : -1];

void __stdcall particle_system_queue_tree(long system_index, bool view_pass, bool camera_relative, bool force_visible);

PRIVATE __forceinline long effect_pool_datum_index(s_record_pool *array, long index)
{
	long datum = NONE;
	if (index != NONE)
		datum = (((short *)(array->data + array->size * index))[0] << 16) | index;
	return datum;
}

// For menu screens 6 and 9 on channel 4, queues visible active effects and every effect's particle
// systems, even those of hidden effects. A focused screen without children counts only if it has no parent.
// @retail 0x176cb0
void effects_submit_for_menu(void)
{
	if (g_current_game_options && g_current_game_options->is_running && g_current_game_options->state == 3 && ((s_effect_menu_screen *)g_window_manager.windows_5[4].focus))
	{
		s_effect_menu_screen *screen = ((s_effect_menu_screen *)g_window_manager.windows_5[4].focus)->child;
		for (;;)
		{
			if (!screen)
			{
				if (!((s_effect_menu_screen *)g_window_manager.windows_5[4].focus)->parent)
					screen = ((s_effect_menu_screen *)g_window_manager.windows_5[4].focus);
				break;
			}
			if (!screen->child)
				break;
			screen = screen->child;
		}
		if (screen && (screen->screen_id == 6 || screen->screen_id == 9))
		{
			long index = effect_pool_datum_index(g_effects, record_pool_get_next_used_index(g_effects, 0));
			while (index != NONE)
			{
				s_effect_datum *effect = DATUM(g_effects, s_effect_datum, index);
				/* the effect is looked up a second time to match the original's code */
				long particle_index = DATUM(g_effects, s_effect_datum, index)->first_particle_system_index;
				if (TEST_FIELD_BIT(effect->is_event_active) && !TEST_FIELD_BIT(effect->is_stopped) && !TEST_FIELD_BIT(effect->is_hidden) && !TEST_FIELD_BIT(effect->is_finishing))
				{
					effect_submit_flares_and_lights(effect, index);
					effect_submit_beams(effect);
				}
				while (particle_index != NONE)
				{
					s_particle_system_datum *system = DATUM(g_particle_system_pool, s_particle_system_datum, particle_index);
					particle_system_queue_tree(particle_index, false, false, true);
					particle_index = system->next_index;
				}
				index = effect_pool_datum_index(g_effects, record_pool_get_next_used_index(g_effects, index == NONE ? 0 : (index & 0xffff) + 1));
			}
		}
	}
}

s_cluster_mask_storage g_cluster_mask_storage;
