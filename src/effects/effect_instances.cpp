// @flags /O2 /arch:SSE /Gr
/* This file starts effects, advances their events, queues their parts for drawing and ends them.
   An effect starts on an object, at an impact or at given markers, named positions and directions
   on a model or in the world. Its tag holds its settings and the events it plays in order,
   sometimes skipping or repeating them. Each event has a delay and a duration. Events can create
   sounds, lights and decals or feed particle systems at the markers.
   A finishing effect stops emission on its own list of particle systems. Child systems can still emit.
   The effect is deleted once it has no particle system left.
   A stopped effect plays no events until it starts again. A sustained effect loops as long as
   its caller renews it for each update with effect_sustain_with_motion. A deterministic effect draws its random
   event times from the seed that all machines share and starts only by forced creation.
   Some effects take their color from the light around them (effect_choose_colors).
   Start at effect_new_from_parameters for creation and effects_advance_tick for event updates.
   effects_advance_frame moves emitters and advances particles. effects_submit_visible_parts queues parts for drawing
   and effects_submit_for_menu does so in the main menu. effects_any_near_player keeps a checkpoint waiting while an
   effect endangers a player. */

#include "tag_groups.h"
#include "collision_flags.h"
#include "object_kinds.h"
#include "string_handles.h"
#include "object_placement_data.h"
#include "visible_cluster_mask.h"
#include "render_view_storage.h"
#include "visibility_slot.h"
#include "bit_vector.h"
#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "effects.h"
#include "location_zones.h"
#include "object_markers.h"
#include "object_datum.h"
#include "unit_record.h"
#include "object_placement_flags.h"
#include "effect_new_from_impact.h"
#include "sound_sources.h"
#include <string.h>
#include "normalize3d.h"
#include "matrix_transform.h"
#include "vector_products.h"
#include "vector_basis_and_quaternion.h"
#include "layout_checks.h"

#include "object_queries.h"
#include "simulation_entity_create.h"
#include "record_pool.h"
#include "object_looping_sound_playback.h"
#include "looping_sound_tag_lookup.h"
#include "structure_location.h"
#include "liquids.h"
#include "real_math_types.h"
#include "matrix_products.h"
#include "first_person_weapon_lookup.h"
#include "first_person_users.h"
#include "object_surface_lighting.h"
#include "location_queries.h"
#include "cluster_in_sky.h"
#include "render_lights_shadows_sky.h"
#include "object_lighting_cache.h"
#include "object_function_lookup.h"
#include "camera_modes.h"
#include "vector_angle_and_perpendicular.h"
#include "object_render_cache.h"
#include "cutscene_state.h"
#include "structure_cluster_portals.h"
#include "effect_instances.h"
#include "random_numbers.h"
#include "game_time_conversion.h"
#include "camera_observer_motion.h"
#include "random_fraction.h"
#include "vector3d_compression.h"
#include "sound_play_requests.h"
#include "object_base_type.h"
#include "object_creation.h"
#include "ai.h"
#include "damage.h"
#include "object_transforms.h"
#include "simulation_objects.h"
#include "dynamic_lights.h"
#include "collision_queries.h"
#include "particle_simulation_and_rendering.h"
#include "effect_beam_render.h"
#include "particle_emitter_transforms.h"
#include "decal_placement.h"
#include "render_visibility_lists.h"
#include "render_device.h"
#include "curve_tables.h"

#include "object_tag_definitions.h"
#include "player_datum.h"
#include "structure_geometry.h"
#include "lens_flares.h"
#include "light_beams.h"
#include "screen_widgets.h"
#include "window_channels.h"
#include "screen_ids.h"
#include "object_lifecycle.h"
#include "object_attachment.h"
#include "particle_tag_interface.h"
#include "port_differences.h"

enum
{
	k_effect_pool_capacity = 0x100,
	k_effect_location_pool_capacity = 0x200,
	k_initial_location_exhausted_time = -1000,
	k_effect_step_limit = 8,  /* delays and durations that an effect goes through in one update */
	k_effect_skip_limit = 1 << 16,  /* consecutive skips that end an effect on the PC only */
	k_effect_flare_limit = 64,  /* lens flares of one effect */
	k_location_flags_per_word = 16,
	k_effect_default_node = 0,
	k_first_effect_event = 0,
	k_first_effect_location = 0,
	_tag_code_coln = 'coln',  /* a tag group that only effect_create_part names, so its purpose is unknown */
};

#define k_effect_initial_step_seconds 1.0f
#define k_effect_default_inverse_lifetime 1.0f
#define k_effect_time_consumed -1.0f
#define k_decal_always_distance 20.0f
#define k_distant_decal_chance 0.25f

// The packed color of a light sample before the samplers fill it in, dark gray.
#define k_effect_default_light 0xff404040

s_record_pool *g_particle_location_pool;
s_record_pool *g_particle_emitter_pool;
s_record_pool *g_particle_pool;
s_record_pool *g_particle_system_pool;
s_record_pool *g_effects;
s_record_pool *g_effect_locations;

// The collision that started the effect being created, or null. Decals of its initial update use it unless it hit an object.
s_effect_source *g_effect_current_source;
// Scripts can enable a different set of parts for bipeds that died more than a second ago.
bool g_effect_dead_biped_parts_enabled;

CHECK_OFFSET(s_effect_source, cluster_index, 0x20);
CHECK_OFFSET(s_effect_datum, direction_j_bits, 0x40);
CHECK_OFFSET(s_effect_datum, direction_k_bits, 0x44);
CHECK_SIZE(s_effect_datum, 0x190);
CHECK_SIZE(s_effect_location_datum, 0x3c);
CHECK_SIZE(s_object_marker, 0x70);
CHECK_OFFSET(s_object_marker, node_matrix, 4);
CHECK_OFFSET(s_object_marker, matrix, 0x38);

// Visibility, match size, weapon ownership and camera view are queried out of line to match the original's code.
__declspec(noinline) bool location_is_locally_visible(s_location const *location);
__declspec(noinline) bool location_is_visible_to_players(s_location const *location);
__declspec(noinline) bool game_engine_is_large_match(void);
__declspec(noinline) bool first_person_user_has_weapon(long user_index, long weapon_index);
__declspec(noinline) s_camera_observer_view *camera_observer_player_get_view_state(long index);
void effect_apply_accelerations(s_effect_datum *effect);
void __stdcall effect_create_event_parts(s_effect_datum *effect);

// The node of an effect location without the first person weapon bit. NONE stays NONE.
#define EFFECT_NODE_INDEX(node_index) ((node_index) == NONE ? NONE : (node_index) & k_effect_node_index_mask)

// Returns the world transform of a node of the object. The object holds the offset of the block with its nodes.
static inline transform4x3f *effect_object_node_matrix(long object_index, short node_index)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);

	return (transform4x3f *)((byte *)object + object->node_matrices_offset) + node_index;
}

// Returns the live effect or null for NONE, an empty slot or a stale index.
// The salt in the high half distinguishes successive occupants of a slot.
// The typed lookup keeps the pool read after the NONE test.
static inline s_effect_datum *effect_try_and_get(long effect_index)
{
	s_effect_datum *result = 0;

	if (effect_index != NONE)
	{
		s_record_pool *pool = g_effects;
		long index = effect_index & k_record_pool_index_mask;

		if (index < pool->high_water_index)
		{
			s_effect_datum *effect = (s_effect_datum *)(pool->data + pool->size * index);

			if (effect->salt != 0 && effect->salt == (effect_index >> k_record_pool_salt_shift))
				result = effect;
		}
	}
	return result;
}

// Finds the point's leaf and cluster (region of the level). Both are NONE outside the level or with no structure
// loaded. The leaf lookup is inline to match the original's code.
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
		long cluster_index = leaf_index != NONE ? g_loaded_level_section->leaves[leaf_index].cluster_index : NONE;
		location->cluster_index = (short)cluster_index;
	}
	location->bsp_index = g_scenario_loaded_structure;
}

// Requests a stop for the loop and clears the effect's link to it.
static inline void effect_stop_looping_sound(s_effect_datum *effect)
{
	if (effect->looping_sound_index != NONE)
	{
		DATUM(g_object_looping_sounds, s_looping_sound_datum, effect->looping_sound_index)->is_stop_requested = true;
		effect->looping_sound_index = NONE;
	}
}

// Clears the object, player and team credited with the effect.
static inline void effect_owner_set_none(s_effect_owner *owner)
{
	owner->object_index = NONE;
	owner->player_index = NONE;
	owner->team = NONE;
}

// Resets creation parameters to a free effect at unit scale with neutral colors.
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
	parameters->light_color = k_default_effect_color;
	parameters->surface_color = k_default_effect_color;
	parameters->source = 0;
}

bool effect_source_is_in_range(s_effect_parameters *parameters);
long effect_allocate_and_start_first_event(long tag_index, s_effect_owner const *owner, bool force);
struct s_effect_marker_source;
void effect_marker_get_node_transform(s_object_marker *out, s_effect_marker_source const *source, short marker_index);
long effect_add_location(
	s_object_marker const *marker, s_effect_datum *effect, short location_index, bool for_first_person);
__declspec(noinline) bool effect_particle_system_is_allowed(
	s_effect_datum *effect, s_effect_particle_system_definition const *definition, long in_first_person);
__declspec(noinline) bool effect_object_is_shown(long root_index, long object_index);
void effect_create_locations(
	long effect_index, long object_index, long user_index, s_effect_marker *markers, long marker_count, long node_index);
bool effect_update_location(s_effect_datum *effect);
void effect_choose_colors(s_effect_datum *effect, long object_index, s_effect_parameters *parameters, bool search);
__declspec(noinline) void effect_advance_single(long effect_index, real dt);
void effect_hide_liquids(s_effect_datum *effect);
void effect_delete_locations(long effect_index);
void effect_delete_particle_systems(s_effect_datum *effect);
void effect_detach_from_object(long effect_index);
void effect_clear_particle_system_slots(s_effect_datum *effect);
void effect_start_event(long effect_index, short event_index);
void effect_switch_particle_systems(s_effect_datum *effect);
__declspec(noinline) s_effect_location_datum *__stdcall effect_location_next(
	s_effect_datum *effect, long *location_index, short location_mode);

// The 0x88-byte s_damage_event starts a larger buffer that preserves the stack layout
// to match the original's code.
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
	vector3f cone_direction;
	byte unknown78[4];
	short material_index;
	byte unknown7e[0xc4 - 0x7e];
};

CHECK_OFFSET(s_effect_damage_data, cone_direction, 0x6c);
CHECK_OFFSET(s_effect_damage_data, material_index, 0x7c);
CHECK_SIZE(s_effect_damage_data, 0xc4);

bool g_effect_unknown_part_type_seen;

// Rotates a direction into world space, without the translation and the scale of the matrix. The output may replace
// the input. The up, left and forward terms are summed in that order for the original's rounding.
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
	g_effects = data_new_inlined("effect", k_effect_pool_capacity, sizeof(s_effect_datum), 0, g_game_state_allocator);
	g_effect_locations = data_new_inlined("effect location", k_effect_location_pool_capacity,
		sizeof(s_effect_location_datum), 0, g_game_state_allocator);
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

// Marks the pools invalid without clearing the records left by the old map.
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

// Returns the first occupied slot at or after index, or NONE for a negative index or no match.
PRIVATE __forceinline long effect_pool_find_used_slot(s_record_pool *pool, long index)
{
	if (index >= 0)
	{
		long count = pool->high_water_index;
		if (index < count)
		{
			dword const *bits = pool->bitmap;
			do
			{
				if (bit_vector_test(bits, index))
					return index;
				++index;
			} while (index < count);
		}
	}
	return NONE;
}

// Advances to the next effect and returns it, or null at the end.
// Unlike the shared iterator, it leaves the cursor unchanged at the end.
PRIVATE __forceinline s_effect_datum *effect_pool_iterator_next(s_record_pool_iterator *iterator)
{
	s_record_pool *pool = iterator->data;
	long index = effect_pool_find_used_slot(pool, iterator->index + 1);
	if (index == NONE)
		return 0;
	s_effect_datum *result = (s_effect_datum *)(pool->data + pool->size * index);
	iterator->index = index;
	iterator->datum_index = (result->salt << k_record_pool_salt_shift) | index;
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

/* Returns the live object if its type is in type_mask, or null if the index is stale, missing or
   of the wrong type. This copy of object_try_get stays out of line to match the original's code. */
PRIVATE __declspec(noinline) s_object_common_datum *effect_try_get_object(long object_index, dword type_mask)
{
	s_object_header_datum *header = 0;

	if (object_index != NONE)
	{
		long index = object_index & k_object_pool_index_mask;
		if (index < g_object_headers->high_water_index)
		{
			s_object_header_datum *candidate = (s_object_header_datum *)(g_object_headers->data + g_object_headers->size * index);
			if (candidate->identifier && candidate->identifier == (object_index >> k_record_pool_salt_shift))
				header = candidate;
		}
	}

	s_object_common_datum *result = 0;
	if (header && (type_mask & (1 << header->type)))
		result = header->object;
	return result;
}

// Updates the clusters of effects and their particle systems. An attached effect takes its object's
// location and is deleted if the object is gone. A free effect is deleted unless
// effect_update_location finds a cluster for it.
// @retail 0x175d70
void effects_update_locations(void)
{
	long effect_index = data_datum_index(g_effects, record_pool_get_next_used_index(g_effects, 0));
	while (effect_index != NONE)
	{
		long index = effect_index & k_record_pool_index_mask;
		s_effect_datum *effect = (s_effect_datum *)g_effects->data + index;
		if (effect->object_index != NONE)
		{
			s_object_common_datum *object = effect_try_get_object(effect->object_index, (dword)NONE);
			if (!object)
			{
				effect->object_index = NONE;
				effect->location.leaf_index = NONE;
				effect->location.cluster_index = NONE;
				effect->location.bsp_index = g_scenario_loaded_structure;
				effect_release(effect_index);
				goto next;
			}
			effect->location = object->location;
		}
		else if (!effect_update_location(effect))
		{
			effect_release(effect_index);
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
		effect_index = data_datum_index(g_effects, data_find_index(g_effects,
			effect_index == NONE ? 0 : index + 1));
	}
	particle_systems_update_locations();
}

// Other entry points need a separate call even though this file also uses the inline initializer.
__declspec(noinline) void effect_parameters_initialize(s_effect_parameters *parameters);

// Resets creation parameters to a free effect without an owner, at unit scale with neutral colors.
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
	// Only a biped supplies the unit death time for this test.
	s_unit_record *object = (s_unit_record *)object_try_get(object_index, k_object_biped_flag);

	if (object && TEST_FIELD_BIT(object->body_depleted))
	{
		result = object->death_time != NONE &&
			object->death_time + g_game_time_globals->ticks_per_second < g_game_time_globals->game_time;
	}
	return result;
}

enum
{
	_vertical_marker_down = 0,
	_vertical_marker_up,
	k_vertical_marker_count
};

// Sets the down and up markers at the given point.
// @retail 0x176330
void effect_markers_set_vertical(point3f const *point, s_effect_marker *markers)
{
	markers[_vertical_marker_down].forward = *g_real_math_down3d;
	markers[_vertical_marker_down].position = *point;
	markers[_vertical_marker_down].name = _marker_effect_down;
	markers[_vertical_marker_up].forward = *g_real_math_up3d;
	markers[_vertical_marker_up].position = *point;
	markers[_vertical_marker_up].name = _marker_effect_up;
}

enum
{
	_impact_marker_normal = 0,
	_impact_marker_direction,
	_impact_marker_reverse,
	_impact_marker_reflection,
	_impact_marker_down,
	_impact_marker_up
};
CHECK_LAYOUT(_impact_marker_up + 1 == k_impact_marker_count);

// Sets markers at the impact point along the surface normal, the incoming direction, its reverse,
// its reflection, down and up.
// @retail 0x1763a0
void effect_markers_from_impact(
	point3f const *point, vector3f const *direction, s_effect_marker *markers, vector3f const *normal)
{
	markers[_impact_marker_normal].position = *point;
	markers[_impact_marker_normal].name = _marker_effect_normal;
	markers[_impact_marker_direction].position = *point;
	markers[_impact_marker_direction].name = _marker_effect_direction;
	markers[_impact_marker_reverse].position = *point;
	markers[_impact_marker_reverse].name = _marker_effect_reverse;
	markers[_impact_marker_reflection].position = *point;
	markers[_impact_marker_reflection].name = _marker_effect_reflection;
	markers[_impact_marker_down].position = *point;
	markers[_impact_marker_down].name = _marker_effect_down;
	markers[_impact_marker_up].position = *point;
	markers[_impact_marker_up].name = _marker_effect_up;

	vector3f *surface = &markers[_impact_marker_normal].forward;
	vector3f *incident = &markers[_impact_marker_direction].forward;

	*surface = *normal;
	*incident = *direction;
	markers[_impact_marker_reverse].forward.i = direction->i * -1.0f;
	markers[_impact_marker_reverse].forward.j = direction->j * -1.0f;
	markers[_impact_marker_reverse].forward.k = direction->k * -1.0f;

	// Reflect the original vector before normalizing the incident marker in place.
	vector3f const *incoming = &markers[_impact_marker_direction].forward;
	vector3f *unit_direction = &markers[_impact_marker_direction].forward;
	vector3f *bounce = &markers[_impact_marker_reflection].forward;
	vector3f const *surface_normal = &markers[_impact_marker_normal].forward;
	real twice_normal_component = (incoming->i * surface_normal->i +
		(incoming->j * surface_normal->j + incoming->k * surface_normal->k)) * 2.0f;

	bounce->i = incoming->i - surface_normal->i * twice_normal_component;
	bounce->j = incoming->j - surface_normal->j * twice_normal_component;
	bounce->k = incoming->k - surface_normal->k * twice_normal_component;

	normalize3d(unit_direction);
	markers[_impact_marker_normal].forward = *normal;
	markers[_impact_marker_down].forward = *g_real_math_down3d;
	markers[_impact_marker_up].forward = *g_real_math_up3d;
}

// Resets the parameters for a new effect and sets its tag and markers.
// Forced creation bypasses the distance test and allows deterministic effects.
// @retail 0x176a50
void effect_parameters_set_markers(
	s_effect_parameters *parameters, long tag_index, long marker_count, s_effect_marker *markers, long creation_mode)
{
	effect_parameters_initialize_inline(parameters);
	parameters->flags = 0;
	parameters->tag_index = tag_index;
	parameters->marker_count = marker_count;
	parameters->markers = markers;
	if (creation_mode == _effect_mode_force_creation)
		parameters->flags = k_force_effect_creation;
}

// Pauses an effect driven by object functions, named values of its object that set its scales, and starts
// finishing any other effect.
// On resume a paused effect restarts at the first event or starts finishing if finishes_on_resume is set.
// The pointer to finishes_on_resume matches the original's code.
// @retail 0x177260
void effect_pause_or_finish(long effect_index, bool finishes_on_resume)
{
	bool const *finishes_reference = &finishes_on_resume;
	finishes_on_resume = *finishes_reference;
	s_effect_datum *effect = effect_try_and_get(effect_index);

	if (effect)
	{
		effect_stop_looping_sound(effect);
		effect_hide_liquids(effect);
		if (TEST_FIELD_BIT(effect->uses_object_functions))
		{
			word *flags = &effect->flags;

			if (finishes_on_resume)
				*flags |= k_effect_finishes_on_resume_flag;
			else
				*flags &= ~k_effect_finishes_on_resume_flag;
			*flags |= k_effect_is_stopped_flag;
		}
		else
		{
			effect_finish(effect_index);
		}
	}
}

// Hides the effect-driven liquids the effect uses on its object, even if another effect uses the same liquid there.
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

				if (part->group_tag == _tag_code_liquid && part->tag_index != NONE)
					liquid_set_opacity_on_object(part->tag_index, effect->object_index, 0.0f);
			}
		}
	}
}

// Starts the first event and tries to attach the looping sound if its marker exists
// and no loop is attached.
// @retail 0x177310
void effect_start(long effect_index)
{
	s_effect_datum *effect = DATUM(g_effects, s_effect_datum, effect_index);
	s_effect_definition *definition = TAG_GET(s_effect_definition, effect->tag_index);

	effect->is_stopped = false;
	effect_start_event(effect_index, k_first_effect_event);
	if (definition->looping_sound_tag_index != NONE && definition->looping_sound_location != NONE &&
		effect->looping_sound_index == NONE)
	{
		long location_index = effect->location_indices[definition->looping_sound_location];

		if (effect_location_next(effect, &location_index, _effect_location_any))
			effect->looping_sound_index = looping_sound_attach_to_effect(definition->looping_sound_tag_index, effect_index);
	}
}

// Frees each tag marker's locations and clears the list heads.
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
	effect_clear_particle_system_slots(effect);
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
		s_object_common_datum *object = (s_object_common_datum *)object_try_get(effect->object_index, NONE);

		if (object)
		{
			// The attachment slots occupy a block at a byte offset from the object.
			long count = (long)((dword)(long)object->attachments_size / sizeof(s_object_attachment_slot));
			s_object_attachment_slot *attachments = (s_object_attachment_slot *)((byte *)object + object->attachments_offset);

			for (long i = 0; i < count; i++)
			{
				if (attachments[i].index == effect_index && attachments[i].kind == _attachment_effect)
				{
					attachments[i].index = NONE;
					return;
				}
			}
		}
	}
}

// Starts finishing an effect and returns true if it is missing or freed immediately.
// Otherwise stops emission on its listed particle systems and returns false until they are gone.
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

// A separate call selects the random stream for event delays and durations to match the original's code.
__declspec(noinline) dword *effect_choose_random_stream(long tag_index);

// Returns the seed pointer for event delays and durations.
// Deterministic tags use the seed shared across machines.
// @retail 0x177c20
dword *effect_choose_random_stream(long tag_index)
{
	if (TEST_FIELD_BIT(TAG_GET(s_effect_definition, tag_index)->is_deterministic))
		return &g_random_seeds->deterministic_seed;
	return &g_random_seeds->local_seed;
}

// Frees the first nondeterministic effect and returns true if it frees one.
// This makes room for a deterministic effect.
// @retail 0x178060
bool effects_delete_one_cosmetic(void)
{
	s_record_pool *effects = g_effects;
	bool result = false;
	long effect_index = data_datum_index(effects, record_pool_get_next_used_index(effects, 0));

	while (effect_index != NONE)
	{
		s_effect_datum *effect = DATUM(effects, s_effect_datum, effect_index);

		if (!TEST_FIELD_BIT(TAG_GET(s_effect_definition, effect->tag_index)->is_deterministic))
		{
			effect_release(effect_index);
			result = true;
			break;
		}
		effect_index = data_datum_index(effects, record_pool_get_next_used_index(effects,
			effect_index == NONE ? 0 : (effect_index & k_record_pool_index_mask) + 1));
	}
	return result;
}

// Allocates an effect for the tag and owner, starts its first event and returns the effect index or NONE on failure.
// A deterministic tag requires force. When the pool is full it can displace a nondeterministic effect.
// With no owner, the original sets has_no_owner and then clears all flags.
// @retail 0x178120
long effect_allocate_and_start_first_event(long tag_index, s_effect_owner const *owner, bool force)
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
				effect_clear_particle_system_slots(effect);
				effect->looping_sound_index = NONE;
				effect->object_index = NONE;
				effect->weapon_view_index = NONE;
				effect->flags = 0;
				effect->first_particle_system_index = NONE;
				effect->last_particle_system_index = NONE;
				effect->light_color = k_default_effect_color;
				effect->surface_color = k_default_effect_color;
				effect->previous_event_index = NONE;
				// Clear spawn_half_width and spawn_half_height. Keep both clears relative to the width
				// so the compiler uses the same stores.
				real *first_spawn_extent = &effect->spawn_half_width;
				first_spawn_extent[0] = 0.0f;
				first_spawn_extent[1] = 0.0f;
				effect_start_event(effect_index, k_first_effect_event);
			}
		}
	}
	return effect_index;
}

// Sets scales, tint and direction. Tint defaults to white.
// A missing direction clears only the last two components.
// @retail 0x178240
void effect_set_scales_and_color(
	point3f const *tint_color, vector3f const *direction, s_effect_datum *effect, real scale_a, real scale_b)
{
	effect->scale_a = scale_a;
	effect->scale_b = scale_b;
	if (!tint_color)
		tint_color = g_color_rgb_white;
	effect->tint_color = *tint_color;
	if (direction)
	{
		effect->direction = *direction;
	}
	else
	{
		// Clear only j and k with integer stores. The first component stays as it was.
		effect->direction_j_bits = 0;
		effect->direction_k_bits = 0;
	}
}

// Makes the event current and sets its delay before activation.
// The same timer holds the duration once the event starts.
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

			*flags &= ~k_effect_event_is_active_flag;
			effect->event_index = event_index;
			effect->event_elapsed_time = 0.0f;
			if (event->delay_lower == event->delay_upper)
				effect->event_phase_duration = event->delay_lower;
			else
				effect->event_phase_duration = random_real_between(effect_choose_random_stream(effect->tag_index), __FILE__,
					__LINE__, event->delay_lower, event->delay_upper);
			effect_switch_particle_systems(effect);
		}
	}
}

// Updates the effect's location and returns true if the selected marker yields a cluster.
// Uses the first marker outside the first person weapon view in the first nonempty list.
// Returns false if that search fails, even if later markers would yield a cluster.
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
			location = effect_location_next(effect, &location_index, _effect_location_third_person);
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

// Frees all slots of the effect's table, which pairs its particle systems with their definitions.
// @retail 0x178ad0
void effect_clear_particle_system_slots(s_effect_datum *effect)
{
	s_effect_particle_system_slot *slot = effect->particle_system_slots;

	for (long i = k_effect_particle_system_slot_limit; i; i--, slot++)
	{
		slot->definition_address = 0;
		slot->particle_system_index = NONE;
	}
}

// Tells whether the effect's table of particle systems has a free slot.
// @retail 0x178af0
bool effect_has_free_particle_system_slot(long effect_index)
{
	s_effect_datum *effect = DATUM(g_effects, s_effect_datum, effect_index);
	bool result = false;

	for (dword i = 0; i < k_effect_particle_system_slot_limit; i++)
	{
		if (effect->particle_system_slots[i].particle_system_index == NONE && effect->particle_system_slots[i].definition_address == 0)
		{
			result = true;
			break;
		}
	}
	return result;
}

// Enters a particle system with its definition in the first free slot of the effect's table.
// A full table stays unchanged.
// @retail 0x178b30
void effect_new_slot_for_particle_system(long effect_index, long definition_address, long particle_system_index)
{
	s_effect_datum *effect = DATUM(g_effects, s_effect_datum, effect_index);

	for (dword i = 0; i < k_effect_particle_system_slot_limit; i++)
	{
		s_effect_particle_system_slot *slot = &effect->particle_system_slots[i];

		if (slot->particle_system_index == NONE && slot->definition_address == 0)
		{
			slot->particle_system_index = particle_system_index;
			slot->definition_address = definition_address;
			return;
		}
	}
}

// Frees the slot of a particle system in the effect's table.
// @retail 0x178b80
void effect_remove_particle_system_slot(long effect_index, long particle_system_index)
{
	s_effect_datum *effect = DATUM(g_effects, s_effect_datum, effect_index);

	for (dword i = 0; i < k_effect_particle_system_slot_limit; i++)
	{
		s_effect_particle_system_slot *slot = &effect->particle_system_slots[i];

		if (slot->particle_system_index == particle_system_index)
		{
			slot->particle_system_index = NONE;
			slot->definition_address = 0;
			return;
		}
	}
}

// Tells whether the effect's object is shown. The root must be active and neither the object nor any
// of its parents may be hidden or pending deletion.
// @retail 0x1794a0
bool effect_object_is_shown(long root_index, long object_index)
{
	bool result = false;

	if (((s_object_header_datum *)g_object_headers->data)[root_index & k_object_pool_index_mask].flags &
		k_object_header_active)
	{
		if (!object_or_parent_hidden(object_index))
			result = true;
	}
	return result;
}

// Restarts emission and resets ages for the current event. Stops emission for a different previous event.
// At the start of each delay or active duration, the lifetime is that phase's length in seconds,
// or one second if the length is zero or negative.
// @retail 0x17add0
void effect_switch_particle_systems(s_effect_datum *effect)
{
	long index = effect->first_particle_system_index;

	while (index != NONE)
	{
		s_particle_system_datum *particle_system = DATUM(g_particle_system_pool, s_particle_system_datum, index);

		if (particle_system->event_index == effect->event_index)
		{
			real phase_length_seconds = effect->event_phase_duration;

			particle_system->is_emitting = true;
			particle_system->normalized_age = 0.0f;
			if (phase_length_seconds > 0.0f)
				particle_system->inverse_lifetime = 1.0f / phase_length_seconds;
			else
				particle_system->inverse_lifetime = k_effect_default_inverse_lifetime;
		}
		else if (particle_system->event_index == effect->previous_event_index)
		{
			particle_system->is_emitting = false;
		}
		index = particle_system->next_index;
	}
}

// Returns the next matching marker of a list, or null, and moves location_index past it. The mode
// (e_effect_location_mode) selects first person weapon markers, other markers or both.
// @retail 0x17ae50
s_effect_location_datum *__stdcall effect_location_next(s_effect_datum *effect, long *location_index, short location_mode)
{
	s_effect_location_datum *location = 0;

	if (*location_index != NONE)
	{
		location = DATUM(g_effect_locations, s_effect_location_datum, *location_index);
		*location_index = location->next_index;
		bool on_first_person = location->node_index != NONE && (location->node_index & k_effect_node_is_first_person_flag);
		bool wanted = false;

		switch (location_mode)
		{
		case _effect_location_first_person:
			wanted = true;
			break;
		case _effect_location_any:
			goto done;
		}
		if (on_first_person != wanted)
			location = effect_location_next(effect, location_index, location_mode);
	}
done:
	return location;
}

/* Returns the next marker that matches the view mode, or null, and advances location_index past it.
   This expands effect_location_next at the call to match the original's code. */
static __forceinline s_effect_location_datum *effect_location_next_inline(
	s_effect_datum *effect, long *location_index, short location_mode)
{
	s_effect_location_datum *location = 0;

	if (*location_index != NONE)
	{
		location = DATUM(g_effect_locations, s_effect_location_datum, *location_index);
		*location_index = location->next_index;
		bool on_first_person = location->node_index != NONE && (location->node_index & k_effect_node_is_first_person_flag);
		bool wanted = false;

		switch (location_mode)
		{
		case _effect_location_first_person:
			wanted = true;
			break;
		case _effect_location_any:
			goto done;
		}
		if (on_first_person != wanted)
			location = effect_location_next(effect, location_index, location_mode);
	}
done:
	return location;
}

// Marker and rendering code get the node's world matrix in a separate call to match the original's code.
__declspec(noinline) void effect_node_to_world(short node_index, s_effect_datum *effect, transform4x3f *matrix);

// Gets the world matrix of a node of the effect's object or of a user's first person weapon.
// @retail 0x17aec0
void effect_node_to_world(short node_index, s_effect_datum *effect, transform4x3f *matrix)
{
	if (node_index != NONE && (node_index & k_effect_node_is_first_person_flag) &&
		effect->weapon_view_index != NONE)
	{
		first_person_node_matrix_to_world(effect->weapon_view_index, effect->object_index,
			EFFECT_NODE_INDEX(node_index), matrix);
	}
	else
	{
		short index = EFFECT_NODE_INDEX(node_index);
		s_object_common_datum *object = OBJECT_DATUM_AT(effect->object_index);
		transform4x3f const *nodes = (transform4x3f const *)((byte *)object + object->node_matrices_offset);

		*matrix = nodes[index];
	}
}

// Gets a node's world matrix. With keeps_view_coordinates and a weapon view index,
// first-person nodes stay in view space.
// @retail 0x17af30
void effect_node_matrix_for_drawing(
	bool keeps_view_coordinates, short node_index, s_effect_datum *effect, transform4x3f *matrix)
{
	if (keeps_view_coordinates && node_index != NONE && (node_index & k_effect_node_is_first_person_flag) &&
		effect->weapon_view_index != NONE)
		*matrix = *first_person_node_matrix_pointer(effect->weapon_view_index, effect->object_index,
			EFFECT_NODE_INDEX(node_index));
	else
		effect_node_to_world(node_index, effect, matrix);
}

// A separate call unlinks an expired particle system from its effect to match the original's code.
__declspec(noinline) void effect_remove_particle_system(long effect_index, long particle_system_index);

// Takes a particle system off an effect's list and out of its table.
// @retail 0x17af80
void effect_remove_particle_system(long effect_index, long particle_system_index)
{
	s_effect_datum *effect = DATUM(g_effects, s_effect_datum, effect_index);
	s_particle_system_datum *particle_system = DATUM(g_particle_system_pool, s_particle_system_datum,
		particle_system_index);

	particle_system_unlink(particle_system, &effect->first_particle_system_index, &effect->last_particle_system_index);
	effect_remove_particle_system_slot(effect_index, particle_system_index);
}

// Tells whether the effect is on the unit of the player with the given user index.
// @retail 0x17afd0
bool effect_is_on_user_unit(long effect_index, long user_index)
{
	bool result = false;
	// Both accepted object types have the unit record with the controlling player.
	s_unit_record *object = (s_unit_record *)object_try_get(
		DATUM(g_effects, s_effect_datum, effect_index)->object_index, k_object_biped_flag | k_object_vehicle_flag);

	if (object)
	{
		long player_index = object->controlling_player;

		if (player_index != NONE)
			result = DATUM(g_player_records, s_player_datum, player_index)->user_index == user_index;
	}
	return result;
}

// Returns nonzero if the system allows the effect's choice of normal or dead biped parts.
PRIVATE __forceinline byte effect_particle_mode_is_allowed(s_effect_datum const *effect, short biped_mode)
{
	if (TEST_FIELD_BIT(effect->uses_dead_biped_parts))
		return biped_mode != _effect_not_on_dead_biped;
	return biped_mode != _effect_only_on_dead_biped;
}

// Creation reads signed shorts at the field offsets to match the original's code.
// The event loop below reads location_mode as the unsigned word declared in the tag.
#define PARTICLE_MODE_SHORT(definition, field) \
	(((short const *)(definition))[offsetof(s_effect_particle_system_definition, field) / sizeof(short)])

// Tells whether the particle system may be created for the effect's biped mode and camera view.
// Checks the view only when there is exactly one local user.
// @retail 0x17b270
bool effect_particle_system_is_allowed(s_effect_datum *effect,
	s_effect_particle_system_definition const *definition, long in_first_person)
{
	bool result = effect_particle_mode_is_allowed(effect, PARTICLE_MODE_SHORT(definition, create_in_mode)) != 0;
	if (g_local_player_assignments->user_count == 1)
	{
		if (result &&
			(PARTICLE_MODE_SHORT(definition, location_mode) != _effect_location_third_person_only ||
				in_first_person == 0) &&
			(PARTICLE_MODE_SHORT(definition, location_mode) != _effect_location_first_person || in_first_person == 1))
			return true;
		return false;
	}
	return result;
}

#undef PARTICLE_MODE_SHORT

// Sets all of an effect's location list heads to one value.
// @retail 0x17b750
void effect_fill_location_indices(long *location_indices, long head_index)
{
	for (long i = 0; i < k_effect_location_limit; i++)
		location_indices[i] = head_index;
}

// Creates an effect from the supplied parameters and returns its index or NONE if creation fails
// or the initial update removes it. Saves sampled lighting colors in the caller's parameters for reuse.
// @retail 0x175fa0
long __stdcall effect_new_from_parameters(s_effect_parameters *parameters)
{
	long result = NONE;
	bool force = TEST_FIELD_BIT(parameters->forces_creation);

	if (force || effect_source_is_in_range(parameters))
	{
		long effect_index = effect_allocate_and_start_first_event(parameters->tag_index, &parameters->owner, force);
		result = effect_index;
		if (effect_index != NONE)
		{
			s_effect_datum *effect = DATUM(g_effects, s_effect_datum, effect_index);
			s_effect_definition *definition = TAG_GET(s_effect_definition, effect->tag_index);

			effect->marker_name = parameters->marker_name;

			// In large matches the source tag can suppress objects spawned by the effect.
			if (g_current_game->game_mode == _game_mode_multiplayer && game_engine_is_large_match() &&
				parameters->object_index != NONE)
			{
				s_object_common_datum *object = OBJECT_DATUM_AT(parameters->object_index);

				if (TEST_FIELD_BIT(TAG_GET(s_object_definition, object->definition_index)->suppresses_effect_objects))
					effect->suppresses_object_parts = true;
				else
					effect->suppresses_object_parts = false;
			}

			// An attached weapon can supply separate first person markers.
			if (TEST_FIELD_BIT(parameters->attached))
			{
				long object_index = parameters->object_index;
				long user_index = first_person_find_user_of_weapon(object_index);

				if (object_try_get(object_index, NONE))
					effect->object_index = object_index;
				if (user_index != NONE && first_person_user_has_weapon(user_index, parameters->object_index))
					effect->weapon_view_index = user_index;
				effect->is_attached = true;
			}
			else
			{
				effect->object_index = NONE;
				effect->velocity = parameters->velocity;
			}

			// Save the object function names and tint index for later, or use the caller's values.
			if (TEST_FIELD_BIT(parameters->uses_object_functions))
			{
				effect->uses_object_functions = true;
				effect->scale_a_function = parameters->scale_a_function;
				effect->scale_b_function = parameters->scale_b_function;
				effect->tint_color_index = parameters->tint_color_index;
				effect->direction_j_bits = 0;
				effect->direction_k_bits = 0;
			}
			else
			{
				effect_set_scales_and_color(parameters->tint_color, parameters->direction, effect,
					parameters->scale_a, parameters->scale_b);
			}
			if (effect->object_index != NONE && g_effect_dead_biped_parts_enabled &&
				biped_is_long_dead(effect->object_index))
				effect->uses_dead_biped_parts = true;

			// Resolve markers before sampling the light at the effect.
			effect_fill_location_indices(effect->location_indices, NONE);
			effect_create_locations(effect_index, effect->object_index, effect->weapon_view_index,
				parameters->markers, parameters->marker_count, parameters->node_index);
			if (!TEST_FIELD_BIT(parameters->attached))
				effect_update_location(effect);
			if (TEST_FIELD_BIT(definition->takes_light_color_first) || TEST_FIELD_BIT(definition->takes_light_color_second))
				effect_choose_colors(effect, parameters->object_index, parameters, true);

			long const *spawn_extents = parameters->spawn_extents;
			if (spawn_extents)
			{
				// Copy the bits of the two real values as 32-bit integers.
				*(long *)&effect->spawn_half_width = spawn_extents[0];
				*(long *)&effect->spawn_half_height = spawn_extents[1];
			}

			// Restart the first event after building the marker lists, drawing any variable delay again.
			effect_start(effect_index);
			// The collision is available to decals only during this initial update.
			g_effect_current_source = parameters->source;
			if (TEST_FIELD_BIT(definition->advances_on_creation) &&
				!TEST_FIELD_BIT(effect->uses_object_functions) && !TEST_FIELD_BIT(effect->is_sustained))
				effect_advance_single(effect_index, k_effect_initial_step_seconds);
			else
				effect_advance_single(effect_index, 0.0f);
			g_effect_current_source = 0;
			result = record_pool_lookup(g_effects, effect_index) ? effect_index : NONE;
		}
	}
	return result;
}

// Tests whether an effect is close enough to the nearest local camera to create. Below distance_lower
// it passes. From distance_lower through distance_upper its source cluster must be visible.
// Cutscenes, a missing tag, source or source cluster, or either limit set to zero bypass both tests.
// @retail 0x176210
bool effect_source_is_in_range(s_effect_parameters *parameters)
{
	bool result = true;

	if (parameters->tag_index != NONE)
	{
		s_effect_source *source = parameters->source;

		if (source && source->cluster_index != NONE && !(g_cutscene_globals && g_cutscene_globals->is_playing))
		{
			s_effect_definition *definition = TAG_GET(s_effect_definition, parameters->tag_index);
			real lower_distance = definition->distance_lower;
			real upper_distance = definition->distance_upper;

			if (lower_distance != 0.0f && upper_distance != 0.0f)
			{
				real nearest_distance_squared = k_real_max;

				for (long i = 0; i < k_local_player_limit; i++)
				{
					s_camera_observer_view *player = camera_observer_player_get_view_state(i);

					if (player)
					{
						real dx = source->position.x - player->position.x;
						real dy = source->position.y - player->position.y;
						real dz = source->position.z - player->position.z;
						real distance_squared = dx * dx;
						distance_squared += dy * dy;
						distance_squared += dz * dz;

						if (nearest_distance_squared > distance_squared)
							nearest_distance_squared = distance_squared;
					}
				}
				if (!(lower_distance * lower_distance > nearest_distance_squared))
				{
					if (nearest_distance_squared > upper_distance * upper_distance)
						result = false;
					else
						result = (g_visible_cluster_mask.bits[parameters->source->cluster_index >> k_bit_vector_dword_shift] &
							(1 << (parameters->source->cluster_index & k_bit_vector_dword_mask))) != 0;
				}
			}
		}
	}
	return result;
}

// Starts an impact effect with markers derived from the incoming direction and surface normal. Always returns NONE.
// The optional fallback gives unmatched nonempty marker names the original incoming direction.
// @retail 0x1765e0
long effect_new_from_impact(
	point3f const *point, vector3f const *direction, vector3f const *normal, long tag_index, long impact_mode,
	long creation_mode)
{
	if (tag_index != NONE && point)
	{
		s_effect_marker markers[k_impact_marker_count + 1];
		s_effect_parameters parameters;
		long marker_count = k_impact_marker_count;

		effect_markers_from_impact(point, direction, markers, normal);
		if (impact_mode == _impact_effect_mode_with_fallback)
		{
			markers[k_impact_marker_count].position = *point;
			markers[k_impact_marker_count].forward = *direction;
			markers[k_impact_marker_count].name = _string_id_any;
			marker_count = (long)NUMBEROF(markers);
		}
		parameters.flags = 0;
		effect_parameters_set_markers(&parameters, tag_index, marker_count, markers, creation_mode);
		effect_new_from_parameters(&parameters);
	}
	return NONE;
}

// Starts an effect driven by object functions and returns its index or NONE on failure.
// Each named function supplies one scale. A nonzero tint_color_index selects an object color.
// @retail 0x1766b0
long effect_new_as_object_attachment(
	long object_index, long tag_index, long scale_a_function, long scale_b_function, short tint_color_index)
{
	s_effect_parameters parameters;
	point3f point;
	s_effect_marker markers[k_vertical_marker_count];

	effect_parameters_initialize_inline(&parameters);
	parameters.tag_index = tag_index;
	parameters.object_index = object_index;
	parameters.attached = true;
	parameters.uses_object_functions = true;
	parameters.forces_creation = true;
	parameters.scale_a_function = scale_a_function;
	parameters.scale_b_function = scale_b_function;
	parameters.tint_color_index = tint_color_index;
	object_get_world_position(object_index, &point);
	effect_markers_set_vertical(&point, markers);
	parameters.markers = markers;
	parameters.marker_count = k_vertical_marker_count;
	return effect_new_from_parameters(&parameters);
}

// Starts an effect on an object and returns its index or NONE if creation fails or the first update deletes it.
// @retail 0x176780
long effect_start_at_object_position(
	long tag_index, s_effect_owner const *owner, long object_index, real scale_a, real scale_b,
	point3f const *tint_color, vector3f const *direction)
{
	s_effect_parameters parameters;
	point3f point;
	s_effect_marker markers[k_vertical_marker_count];

	effect_parameters_initialize_inline(&parameters);
	parameters.tag_index = tag_index;
	parameters.object_index = object_index;
	parameters.attached = true;
	parameters.forces_creation = true;
	parameters.scale_a = scale_a;
	parameters.scale_b = scale_b;
	parameters.tint_color = tint_color;
	parameters.direction = direction;
	object_get_world_position(object_index, &point);
	effect_markers_set_vertical(&point, markers);
	parameters.markers = markers;
	parameters.marker_count = k_vertical_marker_count;
	if (owner)
		parameters.owner = *owner;
	return effect_new_from_parameters(&parameters);
}

// Starts an effect on an object with the given marker name. The tag can use several markers of that name.
// The up and down markers start at the first match or at the object's first node if there is no match.
// They follow node_index, which defaults to node zero.
// @retail 0x176870
void effect_start_at_named_marker(
	s_effect_owner const *owner, long object_index, long marker_name, real scale_a, long tag_index,
	short node_index, real scale_b, point3f const *tint_color, vector3f const *direction)
{
	s_effect_parameters parameters;
	s_effect_marker markers[k_vertical_marker_count];
	s_object_marker object_markers[1];

	effect_parameters_initialize_inline(&parameters);
	parameters.attached = true;
	parameters.forces_creation = true;
	parameters.tag_index = tag_index;
	if (owner)
		parameters.owner = *owner;
	parameters.object_index = object_index;
	parameters.node_index = node_index;
	parameters.marker_name = marker_name;
	parameters.scale_a = scale_a;
	parameters.scale_b = scale_b;
	parameters.tint_color = tint_color;
	parameters.direction = direction;
	object_find_markers(object_index, marker_name, object_markers, (long)NUMBEROF(object_markers), false);
	effect_markers_set_vertical(&object_markers[0].matrix.position, markers);
	parameters.markers = markers;
	parameters.marker_count = k_vertical_marker_count;
	effect_new_from_parameters(&parameters);
}

// Starts an effect attached to a node of an object, at markers that the caller supplies. With follows_functions it
// ignores the supplied scales, tint and direction and leaves both function names empty.
// @retail 0x176970
void effect_new_on_object_node(
	s_effect_owner const *owner, real scale_a, long tag_index, long object_index, short node_index,
	short marker_count, s_effect_marker *markers, real scale_b, point3f const *tint_color,
	vector3f const *direction, bool follows_functions)
{
	s_effect_parameters parameters;

	effect_parameters_initialize_inline(&parameters);
	parameters.flags = k_attach_effect | k_force_effect_creation;
	parameters.tag_index = tag_index;
	if (owner)
		parameters.owner = *owner;
	parameters.object_index = object_index;
	parameters.node_index = node_index;
	parameters.tint_color = tint_color;
	parameters.direction = direction;
	parameters.marker_count = marker_count;
	parameters.scale_a = scale_a;
	parameters.scale_b = scale_b;
	parameters.markers = markers;
	if (follows_functions)
		parameters.flags = k_attach_effect | k_effect_uses_object_functions_flag | k_force_effect_creation;
	effect_new_from_parameters(&parameters);
}

// Starts a world effect at fixed markers. Optional velocity adds to the launch velocity of objects
// and world-space particles that inherit it. The effect substitutes marker_name for _marker_effect_given_at_start.
// @retail 0x176ad0
void effect_new_at_markers_with_velocity(
	s_effect_owner const *owner, vector3f const *velocity, long marker_count, s_effect_marker *markers,
	long tag_index, long marker_name, real scale_a, real scale_b, point3f const *tint_color,
	vector3f const *direction, long creation_mode)
{
	s_effect_parameters parameters;

	parameters.flags = 0;
	effect_parameters_set_markers(&parameters, tag_index, marker_count, markers, creation_mode);
	if (owner)
		parameters.owner = *owner;
	if (velocity)
		parameters.velocity = *velocity;
	parameters.tint_color = tint_color;
	parameters.scale_a = scale_a;
	parameters.scale_b = scale_b;
	parameters.direction = direction;
	parameters.marker_name = marker_name;
	effect_new_from_parameters(&parameters);
}

// Starts an effect in the world at given markers for an owner.
// @retail 0x176b60
void effect_new_at_markers(
	s_effect_owner const *owner, long marker_count, s_effect_marker *markers, long creation_mode, long tag_index)
{
	s_effect_parameters parameters;

	parameters.flags = 0;
	effect_parameters_set_markers(&parameters, tag_index, marker_count, markers, creation_mode);
	if (owner)
		parameters.owner = *owner;
	effect_new_from_parameters(&parameters);
}

// Returns whether the point passes the water test for the chosen placement (e_effect_placement).
// @retail 0x178020
bool effect_can_create_in_environment(short placement, point3f const *point, s_location const *location)
{
	bool result;
	switch (placement)
	{
	case _effect_placement_anywhere:
		result = true;
		break;
	case _effect_placement_above_water:
		result = !location_point_is_submerged(location, point, 0);
		break;
	case _effect_placement_under_water:
		result = location_point_is_submerged(location, point, 0);
		break;
	case _effect_placement_nowhere:
		result = false;
		break;
	default:
		__assume(0);
	}
	return result;
}

// Caller-supplied markers share a reference node, or use world space when there is no object.
struct s_effect_marker_source
{
	short node_index;
	transform4x3f *node_matrix;
	long marker_count;
	s_effect_marker *markers;
};

// Returns the index of the first supplied marker of this name, or NONE.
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

// Finds the markers that the effect's tag names and builds a list of locations for each nonempty name.
// The first supplied match takes priority over model markers. The first supplied wildcard (_string_id_any)
// is the last resort.
// @retail 0x178360
void effect_create_locations(
	long effect_index, long object_index, long user_index, s_effect_marker *markers, long marker_count, long node_index)
{
	s_effect_datum *effect = DATUM(g_effects, s_effect_datum, effect_index);
	long default_marker_index = effect_marker_find(markers, marker_count, _string_id_any);
	s_effect_definition *definition = TAG_GET(s_effect_definition, effect->tag_index);
	s_effect_marker_source source;
	s_object_marker object_markers[k_effect_markers_per_location_limit];

	// Replace the old lists and choose the node for supplied markers.
	effect_delete_locations(effect_index);
	source.marker_count = marker_count;
	source.markers = markers;
	if (object_index != NONE)
	{
		source.node_index = node_index == NONE ? k_effect_default_node : node_index;
		source.node_matrix = effect_object_node_matrix(object_index, source.node_index);
	}
	else
	{
		source.node_index = NONE;
		source.node_matrix = 0;
	}

	// Resolve the name supplied at creation before looking for markers.
	for (long location_index = 0; location_index < definition->location_count; location_index++)
	{
		dword first_person_mask = 0;
		dword name = definition->locations[location_index];
		long count = 0;

		if (name == _marker_effect_given_at_start)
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
					count = object_find_markers(object_index, name, object_markers,
						k_effect_markers_per_location_limit, false);
					/* For this name, keep the node zero fallback that object_find_markers writes on a miss. */
					if (count == 0 && name == _marker_effect_node_zero_fallback)
						count = 1;

					// Append and flag first-person weapon or arms markers.
					if (user_index != NONE)
					{
						// First-person and world markers have the same fields and size.
						long first_person_count = first_person_weapon_get_markers_internal(object_index, name,
							(s_first_person_marker *)&object_markers[count],
							(short)(k_effect_markers_per_location_limit - count));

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

		// Stop this list if the location pool fills up.
		for (long i = 0; i < count; i++)
		{
			if (effect_add_location(&object_markers[i], effect, (short)location_index, (first_person_mask & (1 << i)) != 0) == NONE)
				break;
		}
	}
}

// The last recorded tick at which the location pool was full. A new failure updates it only after
// more than a minute of game time. It has no other use.
long g_effect_location_exhausted_time = k_initial_location_exhausted_time;

// Adds a location at the head of the effect's list for that marker name and returns its index or NONE if the pool is
// full. for_first_person marks a first-person weapon or arms node.
// @retail 0x1785c0
long effect_add_location(s_object_marker const *marker, s_effect_datum *effect, short location_index, bool for_first_person)
{
	s_record_pool *locations = g_effect_locations;
	long index = record_pool_allocate(locations);

	if (index != NONE)
	{
		s_effect_location_datum *location = DATUM(locations, s_effect_location_datum, index);
		short node_index = marker->node_index;

		location->node_index = node_index == NONE ?
			NONE : ((node_index & k_effect_node_index_mask) | (for_first_person ?
			k_effect_node_is_first_person_flag : 0));
		location->matrix = marker->node_matrix;
		if (cluster_is_in_current_sky(effect->location.cluster_index) && effect->object_index != NONE)
		{
			s_object_common_datum *object = OBJECT_DATUM_AT(effect->object_index);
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

		if (game_time - g_effect_location_exhausted_time > g_game_time_globals->ticks_per_second * k_seconds_per_minute)
			g_effect_location_exhausted_time = game_time;
	}
	return index;
}

// Turns a marker's point and direction into a matrix relative to the object's node, if there is one.
// @retail 0x1786f0
void effect_marker_get_node_transform(s_object_marker *out, s_effect_marker_source const *source, short marker_index)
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

		// Undo translation and scale before projecting the point onto the node axes.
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

		// Directions need only the inverse rotation.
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

	// Complete the frame with a perpendicular up vector.
	vector3f_get_any_perpendicular(&forward, &up);
	normalize3d(&up);
	out->node_matrix.scale = 1.0f;
	out->node_matrix.forward = forward;
	cross3f(&up, &forward, &out->node_matrix.left);
	out->node_matrix.up = up;
	point3f *out_position = &out->node_matrix.position;

	// Keep the component clears before the whole point copy for the original store order.
	out_position->x = 0.0f;
	out_position->y = 0.0f;
	out_position->z = 0.0f;
	*out_position = position;
}

// Returns the matrix of a marker for drawing. For a marker on a node of the effect's object this is the caller's
// matrix, filled with the node, marker and any sky transforms combined. Otherwise it is the stored marker matrix.
// First-person markers can stay in view space. A detached marker can still hold a node-relative transform.
// @retail 0x178bc0
transform4x3f *effect_location_get_matrix(
	s_effect_location_datum *location, s_effect_datum *effect, transform4x3f *matrix, bool keeps_view_coordinates)
{
	if (location->node_index != NONE && effect->object_index != NONE)
	{
		transform4x3f node_matrix;

		effect_node_matrix_for_drawing(keeps_view_coordinates, (word)location->node_index, effect, &node_matrix);
		matrix4x3_concatenate(&node_matrix, &location->matrix, matrix);
		if (cluster_is_in_current_sky(effect->location.cluster_index) && effect->object_index != NONE)
		{
			s_object_common_datum *object = OBJECT_DATUM_AT(effect->object_index);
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

static inline s_effect_location_datum *effect_particle_system_location_next(
	s_effect_datum *effect, long *location_index, s_effect_particle_system_definition const *definition);

// Emits the particles of one step from a system at each eligible marker. The spawn record carries the start time
// and length of the step.
// @retail 0x178c80
void effect_emit_particle_system(
	real elapsed_seconds, s_effect_datum *effect, s_particle_system_datum *particle_system,
	s_effect_particle_system_definition *definition, real step_seconds, bool uses_local_coordinates)
{
	long definition_location_index = definition->location_index;
	long location_index = effect->location_indices[definition_location_index];
	s_effect_location_datum *location;
	s_particle_system_spawn spawn;

	if (effect->location.cluster_index != NONE)
		particle_system->set_location(&effect->location);

	dword light_color = effect->light_color;
	dword surface_color = effect->surface_color;
	spawn.elapsed_seconds = elapsed_seconds;
	spawn.step_seconds = step_seconds;
	spawn.location_index = particle_system->first_location_index;
	{
		s_effect_particle_system_definition *owning_definition = particle_system->find_definition();
		c_particle_tag_interface *particle_definition = particle_get_tag_interface(owning_definition->tag_index);

		particle_system->particle_system_set_tint(light_color, surface_color, particle_definition->uses_light_color(),
			particle_definition->uses_surface_color());
	}

	// The water test treats even node-relative marker positions as world positions.
	while ((location = effect_particle_system_location_next(effect, &location_index, definition)) != 0)
	{
		bool spawn_here;
		point3f const *position = &location->matrix.position;

		switch (definition->placement)
		{
		case _effect_placement_anywhere:
			spawn_here = true;
			break;
		case _effect_placement_above_water:
			spawn_here = !location_point_in_zone_inline(&effect->location, position, 0);
			break;
		case _effect_placement_under_water:
			spawn_here = location_point_in_zone_inline(&effect->location, position, 0);
			break;
		case _effect_placement_nowhere:
			spawn_here = false;
			break;
		default:
			__assume(0);
		}
		if (spawn_here)
		{
			transform4x3f matrix;
			transform4x3f *location_matrix = effect_location_get_matrix(location, effect, &matrix, uses_local_coordinates);

			particle_system_emit_at_transform(particle_system, &spawn, location_matrix,
				location->node_index != NONE && (location->node_index & k_effect_node_is_first_person_flag));
		}
	}
}

// Returns a new particle system for the current event, or null if creation fails.
// The biped and view modes must allow creation and the first matching location must pass the water test.
// A zero-time step initializes emitters at each eligible marker as pool space allows.
// @retail 0x178eb0
s_particle_system_datum *effect_create_particle_system(long effect_index, long definition_index)
{
	s_effect_datum *effect = DATUM(g_effects, s_effect_datum, effect_index);
	s_effect_event *event = &TAG_GET(s_effect_definition, effect->tag_index)->events[effect->event_index];
	s_effect_particle_system_definition *definition = &event->particle_systems[definition_index];
	long in_first_person = 0;

	if (effect->weapon_view_index != NONE && camera_get_view_type(effect->weapon_view_index) == _camera_view_first_person)
		in_first_person = 1;
	if (effect_particle_system_is_allowed(effect, definition, in_first_person))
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

				// Allocate only after the first usable location passes the water test.
				long particle_system_index = particle_system_create(definition, effect_index, effect->tag_index,
					definition_index, effect->event_index);

				if (particle_system_index != NONE)
				{
					s_particle_system_datum *particle_system = DATUM(g_particle_system_pool,
						s_particle_system_datum, particle_system_index);
					real phase_length_seconds = effect->event_phase_duration;

					particle_system->is_emitting = true;
					particle_system->normalized_age = 0.0f;
					if (phase_length_seconds > 0.0f)
						particle_system->inverse_lifetime = 1.0f / phase_length_seconds;
					else
						particle_system->inverse_lifetime = k_effect_default_inverse_lifetime;

					// Link the system before its initial zero-length emission.
					particle_system_link(particle_system, &effect->first_particle_system_index,
						&effect->last_particle_system_index);
					particle_system->source_location_index = location_index;
					effect_emit_particle_system(0.0f, effect, particle_system, definition, 0.0f,
						definition->coordinate_system != _particle_world_space);
					return particle_system;
				}
			}
		}
	}
	return 0;
}

// Returns the particle system that the effect has already made from this very definition, or null.
PRIVATE inline s_particle_system_datum *effect_find_particle_system(
	s_effect_datum *effect, s_effect_particle_system_definition const *definition)
{
	s_particle_system_datum *particle_system = 0;

	for (dword j = 0; j < k_effect_particle_system_slot_limit; j++)
	{
		s_effect_particle_system_slot *slot = &effect->particle_system_slots[j];

		// The slot stores the address of the definition in the tag as a long.
		if ((s_effect_particle_system_definition const *)slot->definition_address == definition)
		{
			particle_system = DATUM(g_particle_system_pool, s_particle_system_datum, slot->particle_system_index);
			break;
		}
	}
	return particle_system;
}

// Returns true if the biped mode and, with one local user, the camera view allow the system to emit.
// This is the same test as effect_particle_system_is_allowed. To match the original's code, the event
// loop reads location_mode as a word inline. Creation calls the function above and reads it as a signed short.
PRIVATE __forceinline bool effect_particle_system_is_allowed_inline(
	s_effect_particle_system_definition const *definition, s_effect_datum *effect, long const *in_first_person)
{
	bool result = effect_particle_mode_is_allowed(effect, definition->create_in_mode) != 0;
	if (g_local_player_assignments->user_count == 1)
	{
		if (result && (definition->location_mode != _effect_location_third_person_only || *in_first_person == 0) &&
			(definition->location_mode != _effect_location_first_person || *in_first_person == 1))
			return true;
		return false;
	}
	return result;
}

// Emits particles for one step of the current event, subject to biped and view settings.
// Each system receives the elapsed event time and step length. Missing systems get an initial
// zero-length step if creation succeeds.
// @retail 0x179020
void effect_emit_event_particles(long effect_index, real elapsed_seconds, real step_seconds)
{
	s_effect_datum *effect = DATUM(g_effects, s_effect_datum, effect_index);
	s_effect_event *event = &TAG_GET(s_effect_definition, effect->tag_index)->events[effect->event_index];
	long in_first_person = 0;

	if (effect->weapon_view_index != NONE && camera_get_view_type(effect->weapon_view_index) == _camera_view_first_person)
		in_first_person = 1;
	for (long i = 0; i < event->particle_system_count; i++)
	{
		s_effect_particle_system_definition *definition = &event->particle_systems[i];
		bool uses_local_coordinates = definition->coordinate_system != _particle_world_space;

		if (effect_particle_system_is_allowed_inline(definition, effect, &in_first_person))
		{
			s_particle_system_datum *particle_system = effect_find_particle_system(effect, definition);

			if (particle_system || (particle_system = effect_create_particle_system(effect_index, i)) != 0)
			{
				if (definition->location_index != NONE)
					effect_emit_particle_system(elapsed_seconds, effect, particle_system, definition, step_seconds,
						uses_local_coordinates);
			}
		}
	}
}

// Returns the next event index, testing skip_chance until an event passes or the sequence ends.
// An index at or above
// event_count tells the caller to finish the effect. Sustained effects and those driven by
// object functions loop to the restart event or, by default, the first event.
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
		restart_index = k_first_effect_event;
	PORT_ONLY(long skipped_count = 0;)
	for (;;)
	{
		if ((TEST_FIELD_BIT(effect->uses_object_functions) || TEST_FIELD_BIT(effect->is_sustained)) &&
			event_index == last_index && restart_index != NONE)
			event_index = restart_index;
		else
			event_index++;
		if (event_index >= definition->event_count)
			break;
		real skip_chance = definition->events[event_index].skip_chance;
		if (!(skip_chance > 0.0f))
			break;

		// Seed selection is inline to match the original's code. Only a positive skip chance consumes a draw.
		dword *seed = TEST_FIELD_BIT(TAG_GET(s_effect_definition, effect->tag_index)->is_deterministic) ?
			&g_random_seeds->deterministic_seed : &g_random_seeds->local_seed;
		real skip_roll = random_next_real(seed, __FILE__, __LINE__);
		if (!(skip_roll < definition->events[event_index].skip_chance))
			break;
		// A repeating effect that always skips every event loops forever on the console.
		PORT_RETURN_IF(++skipped_count >= k_effect_skip_limit, definition->event_count);
	}
	return event_index;
}

// Nothing is inlined into the next function, to match the original's code.
#pragma inline_depth(0)

// Advances events up to dt seconds and returns true on deletion. Each delay or duration costs
// a step, even at zero seconds. The step limit discards excess time. Each call clears is_sustained,
// even while the effect is stopped, unless it was already finishing. To keep the effect sustained,
// the caller must renew it with effect_sustain_with_motion before each update.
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
			if (TEST_FIELD_BIT(effect->is_stopped) || iterations >= k_effect_step_limit)
				break;

			// Spend time on the delay or duration, carrying any excess into the next phase.
			real remaining = effect->event_phase_duration - effect->event_elapsed_time;
			real start = effect->event_elapsed_time;
			real step = remaining > dt ? dt : remaining;
			bool finished;

			if (dt >= remaining)
			{
				finished = true;
				effect->event_elapsed_time = effect->event_phase_duration;
				dt -= remaining;
			}
			else
			{
				finished = false;
				effect->event_elapsed_time += dt;
				dt = k_effect_time_consumed;
			}

			// Hidden events keep time without emitting particles or pushing their objects.
			if (TEST_FIELD_BIT(effect->is_event_active))
			{
				if (!TEST_FIELD_BIT(effect->is_hidden))
					effect_emit_event_particles(effect_index, start, step);
				if (!TEST_FIELD_BIT(effect->is_hidden))
					effect_apply_accelerations(effect);

				// Move to the next event or let the last particles die out.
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
				// The delay expired. Reuse the timer for the active duration.
				s_effect_event *event = &definition->events[effect->event_index];

				word *flags = &effect->flags;

				*flags |= k_effect_event_is_active_flag;
				effect->event_elapsed_time = 0.0f;
				// Reset on activation. No reader identifies what this value tracks.
				effect->unknown68 = -1.0f;
				if (event->duration_lower == event->duration_upper)
					effect->event_phase_duration = event->duration_lower;
				else
					effect->event_phase_duration = random_real_between(effect_choose_random_stream(effect->tag_index),
						__FILE__, __LINE__, event->duration_lower, event->duration_upper);

				// Create the one-shot parts now. Particle systems continue across steps.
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

// Updates an attached effect from its object and root, stopping or restarting it as needed.
// Returns true on deletion unless effect_pause_or_finish deletes an inactive sustained effect.
// The velocity pointer matches the original's code.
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
		// Follow the root object even when the effect is on an attachment.
		long root_index = object_get_root(effect->object_index);
		s_object_common_datum *root = OBJECT_DATUM_AT(root_index);

		// The effect takes the root's velocity and place only while the root is in the map's clusters.
		if (TEST_FIELD_BIT(root->is_in_clusters))
		{
			vector3f *velocity = &effect->velocity;

			*velocity = root->linear_velocity;
			effect->location = root->location;
		}
		else
		{
			effect->location.leaf_index = NONE;
			effect->location.cluster_index = NONE;
			effect->location.bsp_index = g_scenario_loaded_structure;
		}

		// Object visibility and the first scale function control whether the effect runs.
		if (TEST_FIELD_BIT(effect->uses_object_functions) || TEST_FIELD_BIT(effect->is_sustained))
		{
			bool active;

			if (effect_object_is_shown(root_index, effect->object_index))
			{
				active = !effect->scale_a_function || object_find_named_value(effect->object_index,
					effect->scale_a_function, &effect->scale_a);
				object_find_named_value(effect->object_index, effect->scale_b_function, &effect->scale_b);
				if (effect->tint_color_index)
					object_get_tint_color(effect->object_index, effect->tint_color_index, &effect->tint_color);
			}
			else
			{
				effect->scale_a = 0.0f;
				effect->scale_b = 0.0f;
				if (effect->tint_color_index)
					effect->tint_color = *g_color_rgb_white;
				active = false;
			}

			// Only effects driven by object functions can pause on inactivity when the tag allows it.
			if (!active)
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

		// Refresh both colors from the root only when its cached light is available.
		if (effect && (TEST_FIELD_BIT(definition->takes_light_color_first) ||
			TEST_FIELD_BIT(definition->takes_light_color_second)))
		{
			long object_index = effect->object_index;

			if (object_try_get(object_index, NONE))
			{
				long index = object_cached_state_acquire(object_get_root(object_index));

				if (index != NONE)
				{
					s_object_drawing_state *state = OBJECT_RENDER_STATE_AT(index);

					if (state->has_light)
					{
						effect->light_color = state->light.light_color;
						effect->surface_color = state->light.surface_color;
					}
				}
			}
		}
	}
	return effect == 0;
}

// Returns true if the effect has an object, its cluster belongs to the current sky
// and that sky has a render model.
static inline bool effect_is_attached_in_sky(s_effect_datum *effect)
{
	return cluster_is_in_current_sky(effect->location.cluster_index) && effect->object_index != NONE;
}

// Hides the effect if it has no cluster or its cluster is outside the visibility mask.
// Deterministic effects use the shared mask. Others use the local mask. Both can include the scripted
// camera and use the menu camera in the main menu. Cutscenes and sky attachments bypass the test
// if a cluster exists.
// Hiding ends effects neither sustained nor driven by object functions. Returns true on deletion.
// @retail 0x179730
bool effect_hide_or_end_unseen(long effect_index)
{
	s_effect_datum *effect = DATUM(g_effects, s_effect_datum, effect_index);
	s_effect_definition *definition = TAG_GET(s_effect_definition, effect->tag_index);
	bool hidden = true;

	if (effect->location.cluster_index != NONE)
	{
		if (effect_is_attached_in_sky(effect) || (g_cutscene_globals && g_cutscene_globals->is_playing))
			hidden = false;
		else if (TEST_FIELD_BIT(definition->is_deterministic))
			hidden = !location_is_visible_to_players(&effect->location);
		else
			hidden = !location_is_locally_visible(&effect->location);
	}
	// This form stands to match the original's code.
	if (hidden != (((byte)effect->flags >> _effect_is_hidden_bit) & 1))
	{
		word *flags = &effect->flags;

		if (hidden)
			*flags |= k_effect_is_hidden_flag;
		else
			*flags &= ~k_effect_is_hidden_flag;
		if (hidden && !TEST_FIELD_BIT(effect->uses_object_functions) && !TEST_FIELD_BIT(effect->is_sustained) &&
			effect_finish(effect_index))
			effect = 0;
	}
	return effect == 0;
}

// Deletes a finishing effect once its last particle system is gone and returns true if it deletes the effect.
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

// Advances one effect by a time step, updating it from its object and checking visibility and whether
// it has finished before advancing its events. A check that reports deletion ends the step early.
// @retail 0x179850
void effect_advance_single(long effect_index, real dt)
{
	if (!effect_update_from_object(effect_index) && !effect_hide_or_end_unseen(effect_index) &&
		!effect_delete_if_finished(effect_index))
		effect_advance_events(effect_index, dt);
}

// Returns the next marker that is not on a first person weapon, or null. The first one is checked inline and
// effect_location_next skips any further weapon markers.
static __forceinline s_effect_location_datum *effect_next_acceleration_location(
	s_effect_datum *effect, long *location_index)
{
	s_effect_location_datum *location = 0;

	if (*location_index != NONE)
	{
		location = DATUM(g_effect_locations, s_effect_location_datum, *location_index);
		*location_index = location->next_index;
		if (location->node_index != NONE && (location->node_index & k_effect_node_is_first_person_flag))
			location = effect_location_next(effect, location_index, _effect_location_third_person);
	}
	return location;
}

// Requests a push on the object at each specified marker except first-person weapon markers.
// Uses a random cone angle or straight ahead if the axis cannot be normalized.
// Records the effect's owner as the cause.
// @retail 0x179fb0
void effect_apply_accelerations(s_effect_datum *effect)
{
	s_effect_event *event = &TAG_GET(s_effect_definition, effect->tag_index)->events[effect->event_index];

	if (effect->object_index != NONE)
	{
		s_object_definition *object_definition = TAG_GET(s_object_definition,
			OBJECT_DATUM_AT(effect->object_index)->definition_index);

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

					// Apply the impulse in world space even when its origin follows a node.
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

					// All machines draw the impulse from the same random stream.
					random_vector_in_cone(&g_random_seeds->deterministic_seed, &direction,
						acceleration->inner_cone_angle, acceleration->outer_cone_angle, &impulse);
					normalize3d(&impulse);
					vector3f_scale(&impulse, acceleration->acceleration * object_definition->acceleration_scale, &impulse);

					s_object_common_datum *object = OBJECT_DATUM_AT(effect->object_index);

					// Credit the push to the effect owner.
					object->owner_object_index = effect->owner.object_index;
					object->credited_player_index = effect->owner.player_index;
					object->owner_team = effect->owner.team;
					object_apply_impulse(effect->object_index, NONE, &point, &impulse, NULL);
				}
			}
		}
	}
}

// Draws a random value from a range. In each of a_scales and b_scales, the bit at index bit scales
// the lower bound and the next bit scales the range width by the corresponding effect scale.
// @retail 0x177c50
real effect_random_value_scaled(
	dword *seed, real lower, real upper, dword a_scales, dword b_scales, s_effect_datum *effect, long bit)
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
	return base + range * ((real)_random(seed, __FILE__, __LINE__) * (1.f / k_random_word_maximum_real));
}

// Draws a random speed and a random direction within a cone. a_scales and b_scales say which of these the effect's
// scales change (_effect_scales_*_bit).
// @retail 0x177d10
void effect_part_scatter_direction(
	s_effect_datum *effect, dword *seed, vector3f const *forward, vector3f *direction, vector3f *velocity,
	real speed_lower, real speed_upper, real cone_angle, dword a_scales, dword b_scales)
{
	real speed = effect_random_value_scaled(seed, speed_lower, speed_upper, a_scales, b_scales, effect,
		_effect_scales_velocity_lower_bit);
	real angle = cone_angle;

	if (a_scales & k_effect_scales_cone_angle_flag)
		angle = effect->scale_a * angle;
	if (b_scales & k_effect_scales_cone_angle_flag)
		angle = effect->scale_b * angle;
	angle = angle * ((real)_random(seed, __FILE__, __LINE__) * (1.f / k_random_word_maximum_real));
	*direction = *forward;
	if (angle != 0.0f)
	{
		real sine = (real)sin(angle);
		real cosine = (real)cos(angle);
		vector3f axis = g_random_unit_vector_table[random_index(seed, k_random_unit_vector_count)];
		real axis_k = axis.k;
		real axis_weight = (direction->i * axis.i + direction->j * axis.j + direction->k * axis_k) * (1.0f - cosine);
		real cross_j = direction->k * axis.i - direction->i * axis_k;
		real cross_k = direction->i * axis.j - direction->j * axis.i;
		real cross_i = direction->j * axis_k - direction->k * axis.j;

		direction->i = direction->i * cosine + axis.i * axis_weight - cross_i * sine;
		direction->j = direction->j * cosine + axis.j * axis_weight - cross_j * sine;
		direction->k = direction->k * cosine + axis_k * axis_weight - cross_k * sine;
	}
	velocity->i = direction->i * speed;
	velocity->j = direction->j * speed;
	velocity->k = direction->k * speed;
}

// Draws a random axis and spin, or gives zero. a_scales and b_scales say whether the effect's scales change the spin.
// @retail 0x177f60
void effect_part_draw_spin(
	s_effect_datum *effect, dword a_scales, dword b_scales, dword *seed, vector3f *angular_velocity,
	real spin_lower, real spin_upper)
{
	real magnitude = effect_random_value_scaled(seed, spin_lower, spin_upper, a_scales, b_scales, effect,
		_effect_scales_spin_lower_bit);

	if (magnitude != 0.0f)
	{
		*angular_velocity = g_random_unit_vector_table[random_index(seed, k_random_unit_vector_count)];
		angular_velocity->i *= magnitude;
		angular_velocity->j *= magnitude;
		angular_velocity->k *= magnitude;
	}
	else
	{
		*angular_velocity = *g_real_math_zero_vector3d;
	}
}

// Creates one part when the event starts: a swarm of characters, damage, a decal, an object, a light or a sound.
// The coln group only draws a random radius.
// effect_submit_flares_sprite_beams_and_liquids handles lens flares, sprite beams and liquid opacity each frame.
// @retail 0x17a8a0
void effect_create_part(
	s_effect_location_datum *location, bool detached, s_effect_datum *effect, vector3f const *up,
	s_effect_part *part, point3f const *point, vector3f const *forward, real scale)
{
	switch (part->base_group_tag)
	{
	case _tag_code_character:
		// Skip first-person weapon markers. A swarm's spawn slot records the active duration in ticks.
		if (part->tag_index != NONE && !(location->node_index != NONE &&
			(location->node_index & k_effect_node_is_first_person_flag)))
		{
			long node_index = EFFECT_NODE_INDEX(location->node_index);

			ai_spawn_swarm_from_effect(part->tag_index, game_time_seconds_to_ticks(effect->event_phase_duration),
				effect->object_index, node_index, part->velocity_lower, part->velocity_upper, &location->matrix);
		}
		break;
	case _tag_code_coln:
		// This part consumes a random radius even though nothing uses it.
		random_real_between(&g_random_seeds->local_seed, __FILE__, __LINE__, part->radius_lower, part->radius_upper);
		break;
	case _tag_code_damage:
	{
		// Center the blast at the part's final position and aim its cone along the part's forward axis.
		s_effect_damage_data damage;

		damage.material_index = NONE;
		damage_event_initialize((s_damage_event *)&damage, part->tag_index);
		damage.owner = effect->owner;
		damage.location = effect->location;
		damage.scale = scale;
		damage.origin = *point;
		damage.position = *point;
		damage.direction = *forward;
		damage.cone_direction = *forward;
		damage_apply_in_radius((s_damage_event *)&damage, NONE);
		break;
	}
	case _tag_code_decal:
	{
		// Place fewer distant decals, accounting for each local camera's zoom.
		s_random_globals *random = g_random_seeds;

		if (TEST_FIELD_BIT(part->always_places_decal) ||
			camera_observer_is_near_point(_camera_distance_with_zoom, point, k_decal_always_distance) ||
			random_draw_fraction(&random->local_seed) < k_distant_decal_chance)
		{
			vector3f direction;
			vector3f velocity;

			effect_part_scatter_direction(effect, &random->local_seed, forward, &direction, &velocity,
				part->velocity_lower, part->velocity_upper, part->velocity_cone_angle, part->a_scales, part->b_scales);
			decal_place_at_point(point, g_effect_current_source, part->tag_index, &velocity,
				random_real_between(&random->local_seed, __FILE__, __LINE__, part->radius_lower, part->radius_upper), 0, NONE, 0);
		}
		break;
	}
	case _tag_code_object:
	{
		// Spawn only where this machine can create the object.
		s_object_placement_data placement;

		object_placement_set_defaults(&placement, part->tag_index, effect->object_index, &effect->owner);
		if (simulation_object_can_create_here(&placement))
		{
			dword *seed = &g_random_seeds->deterministic_seed;
			vector3f direction;

			placement.position = *point;
			placement.forward = *forward;
			placement.up = *up;

			// Add the effect velocity to the random launch velocity before drawing the spin.
			effect_part_scatter_direction(effect, seed, forward, &direction, &placement.linear_velocity,
				part->velocity_lower, part->velocity_upper, part->velocity_cone_angle, part->a_scales, part->b_scales);
			placement.linear_velocity.i = effect->velocity.i + placement.linear_velocity.i;
			placement.linear_velocity.j = effect->velocity.j + placement.linear_velocity.j;
			placement.linear_velocity.k = effect->velocity.k + placement.linear_velocity.k;
			effect_part_draw_spin(effect, part->a_scales, part->b_scales, seed, &placement.angular_velocity,
				part->angular_velocity_lower, part->angular_velocity_upper);

			long object_index = object_new_from_placement(&placement);

			if (object_index != NONE)
			{
				object_garbage_update(object_index, true, 0);
				simulation_object_create_entities(object_index);
			}
		}
		break;
	}
	case _tag_code_light:
		// Attached lights follow the node. Detached ones keep the world transform.
		if (effect->object_index != NONE && !detached)
		{
			long node_index = EFFECT_NODE_INDEX(location->node_index);

			light_create_for_effect(part->tag_index, effect->object_index, node_index,
				&location->matrix.position, &location->matrix.forward, &location->matrix.up, scale);
		}
		else
		{
			light_create_for_effect(part->tag_index, NONE, NONE, point, forward, up, scale);
		}
		break;
	case _tag_code_sound:
		// Detached and unattached sounds start at rest, even on a moving effect.
		if (effect->object_index != NONE && !detached)
		{
			short node_index = EFFECT_NODE_INDEX(location->node_index);

			sound_play_on_node(effect->object_index, node_index,
				&location->matrix.position, &location->matrix.forward, scale, part->tag_index);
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

	// The parts that effect_submit_flares_sprite_beams_and_liquids updates
	case _tag_code_lens_flare:
	case _tag_code_sprite_beam:
	case _tag_code_liquid:
		break;
	default:
		if (!g_effect_unknown_part_type_seen)
			g_effect_unknown_part_type_seen = true;
		break;
	}
}

// Creates the parts of the current event at their markers, except first-person weapon markers. Each part has to
// pass the biped and water tests. The effect can suppress object parts. A part can face down or seek free space
// near its marker.
// @retail 0x17a380
void __stdcall effect_create_event_parts(s_effect_datum *effect)
{
	s_effect_definition *definition = TAG_GET(s_effect_definition, effect->tag_index);
	s_effect_event *event = &definition->events[effect->event_index];

	for (short i = 0; i < event->part_count; i++)
	{
		s_effect_part *part = &event->parts[i];
		short location_index = part->location;

		// Skip missing locations and parts meant for the other biped state.
		if (location_index < 0 || location_index >= definition->location_count || part->tag_index == NONE ||
			location_index == NONE)
			continue;
		bool use_dead_biped_parts = TEST_FIELD_BIT(effect->uses_dead_biped_parts);
		short biped_mode = part->create_in_mode;
		bool applies_to_biped = use_dead_biped_parts ?
			biped_mode != _effect_not_on_dead_biped : biped_mode != _effect_only_on_dead_biped;
		if (!applies_to_biped)
			continue;

		long next_index = effect->location_indices[location_index];
		s_effect_location_datum *location;

		// Only third person markers supply positions for these parts.
		while ((location = effect_location_next(effect, &next_index, _effect_location_third_person)) != 0)
		{
			bool detached = TEST_FIELD_BIT(part->is_detached);
			point3f point;
			vector3f forward;
			vector3f up;
			bool placement_allowed;

			// Transform the point and both axes before applying any direction override.
			if (location->node_index != NONE)
			{
				transform4x3f matrix;

				effect_node_to_world(location->node_index, effect, &matrix);
				matrix_transform_point(&matrix, &location->matrix.position, &point);
				effect_direction_to_world(&matrix, &location->matrix.forward, &forward);
				effect_direction_to_world(&matrix, &location->matrix.up, &up);
			}
			else
			{
				point = location->matrix.position;
				forward = location->matrix.forward;
				up = location->matrix.up;
			}
			bool faces_down = TEST_FIELD_BIT(part->faces_down);

			if (faces_down)
			{
				forward = *g_real_math_down3d;
				up = *g_real_math_forward3d;
			}

			// Seeking free space detaches lights and sounds even if the point stays put.
			bool seeks_free_space = TEST_FIELD_BIT(part->seeks_free_space);

			if (seeks_free_space)
			{
				real upper = part->radius_upper;
				real lower = part->radius_lower;
				real radius = lower + (upper - lower) * (random_next_real(&g_random_seeds->local_seed, __FILE__, __LINE__));
				real fitted_radius;
				long object_index = effect->object_index;

				if (object_index != NONE)
					object_index = object_get_controlling_parent(object_index);
				collision_fit_sphere_in_free_space((k_collision_light_sphere_mask | k_collision_instances_flag),
					&point, radius, object_index, NONE, &point, &fitted_radius);
				detached = true;
			}

			// Test water at the final point. Swarms still spawn at the original marker.
			placement_allowed = effect_can_create_in_environment(part->create_in, &point, &effect->location);
			if (placement_allowed)
			{
				real scale = 1.0f;

				if (part->a_scales & k_effect_scales_part_flag)
					scale = effect->scale_a;
				if (part->b_scales & k_effect_scales_part_flag)
					scale = effect->scale_b * scale;
				if (!TEST_FIELD_BIT(effect->suppresses_object_parts) || part->base_group_tag != _tag_code_object)
					effect_create_part(location, detached, effect, &up, part, &point, &forward, scale);
			}
		}
	}
}

// Returns the next marker that suits the particle system's location mode, or null. The mode is read again at each
// step to match the original's code.
static inline s_effect_location_datum *effect_particle_system_location_next(
	s_effect_datum *effect, long *location_index, s_effect_particle_system_definition const *definition)
{
	word location_mode = definition->location_mode;

	return effect_location_next(effect, location_index, location_mode);
}

// Moves emitters that follow the effect to successive markers, updates tint as the particle tag
// specifies and returns the next system index. World-space systems skip both updates.
// The whole spawn record is there to match the original's code.
// @retail 0x177040
long __stdcall effect_move_particle_system(long particle_system_index, long effect_index)
{
	s_effect_datum *effect = DATUM(g_effects, s_effect_datum, effect_index);
	s_particle_system_datum *particle_system = DATUM(g_particle_system_pool, s_particle_system_datum,
		particle_system_index);
	long next_index = particle_system->next_index;
	s_effect_particle_system_definition *definition = particle_system->find_definition();
	long location_index = effect->location_indices[definition->location_index];

	if (definition->coordinate_system != _particle_world_space)
	{
		s_particle_system_spawn spawn;
		dword light_color = effect->light_color;
		dword surface_color = effect->surface_color;
		s_effect_location_datum *location;

		spawn.location_index = particle_system->first_location_index;
		{
			s_effect_particle_system_definition *owning_definition = particle_system->find_definition();
			c_particle_tag_interface *particle_definition = particle_get_tag_interface(owning_definition->tag_index);

			particle_system->particle_system_set_tint(light_color, surface_color, particle_definition->uses_light_color(),
				particle_definition->uses_surface_color());
		}
		while ((location = effect_particle_system_location_next(effect, &location_index, definition)) != 0)
		{
			transform4x3f matrix;
			transform4x3f *location_matrix = effect_location_get_matrix(location, effect, &matrix, true);
			bool for_first_person = location->node_index != NONE &&
				(location->node_index & k_effect_node_is_first_person_flag);

			if (spawn.location_index != NONE)
			{
				s_particle_location_datum *particle_location = DATUM(g_particle_location_pool,
					s_particle_location_datum, spawn.location_index);

				particle_location_move_emitters(particle_location, particle_system, location_matrix, for_first_person);
				spawn.location_index = particle_location->next_index;
			}
		}
	}
	return next_index;
}

// Brings a marker's position from the space of its node into the world for the danger test of the checkpoints.
// It adds the left and forward terms first for x and y, unlike matrix_transform_point, for the original's rounding.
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

// Returns true if a player's bounding sphere meets an effect's danger sphere, delaying a checkpoint.
// Tests unstopped effects with nonzero danger radii, even if hidden or waiting.
// Uses the first marker name's locations except those on first-person weapon nodes.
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
			// Compare each player unit with the danger sphere at every eligible marker.
			long player_index = NONE;

			for (;;)
			{
				long next = data_find_index(g_player_records, player_index + 1);

				if (next == NONE)
					break;

				s_player_datum *player = (s_player_datum *)(g_player_records->data + g_player_records->size * next);

				player_index = next;
				if (!player)
					break;
				if (player->unit_index != NONE)
				{
					s_object_common_datum *unit = OBJECT_DATUM_AT(player->unit_index);
					long location_index = effect->location_indices[k_first_effect_location];
					s_effect_location_datum *location;

					while ((location = effect_location_next_inline(effect, &location_index,
						_effect_location_third_person)) != 0)
					{
						point3f point;
						vector3f delta;

						// Bring a moving marker into the same space as the unit bounds.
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
						vector3d_from_points3d(&unit->bounds_center, &point, &delta);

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
		effect_index = data_datum_index(g_effects, data_find_index(g_effects,
			effect_index == NONE ? 0 : (effect_index & k_record_pool_index_mask) + 1));
	}
done:
	return result;
}

/* Returns the fraction of the current event's duration left, from 0 to 1.
   The caller must check that the duration is nonzero. */
PRIVATE inline real effect_event_fraction_remaining(s_effect_datum const *effect)
{
	real result = 1.0f - effect->event_elapsed_time / effect->event_phase_duration;
	if (result < 0.0f)
		result = 0.0f;
	else if (result > 1.0f)
		result = 1.0f;
	return result;
}

// Queues the event's lens flares and sprite beams for this view and updates liquid opacity on the object.
// These are the parts that need work each frame. If the effect is visible when the event starts,
// effect_create_part handles the others at each eligible marker.
// The beams of the event's own beam list are left to effect_submit_beams.
// @retail 0x179880
void __stdcall effect_submit_flares_sprite_beams_and_liquids(s_effect_datum *effect, long effect_index)
{
	s_effect_definition *definition = TAG_GET(s_effect_definition, effect->tag_index);
	s_effect_event *event = &definition->events[effect->event_index];
	long flare_index = 0;
	for (long i = 0; i < event->part_count; ++i)
	{
		s_effect_part *part = &event->parts[i];
		if ((part->group_tag == _tag_code_lens_flare || part->group_tag == _tag_code_sprite_beam ||
			part->group_tag == _tag_code_liquid) &&
			part->tag_index != NONE && part->location >= 0 && part->location < definition->location_count)
		{
			// Select first-person weapon markers in the holder's first-person view and exclude them elsewhere.
			long location_index = effect->location_indices[part->location];
			short location_mode;
			if (effect->weapon_view_index != NONE &&
				g_render_view_storage.view_context.local_user == effect->weapon_view_index &&
				camera_get_view_type(effect->weapon_view_index) == _camera_view_first_person)
				location_mode = _effect_location_first_person;
			else
				location_mode = _effect_location_third_person_only;
			s_effect_location_datum *location;
			while ((location = effect_location_next(effect, &location_index, location_mode)) != 0)
			{
				// Combine the selected scales and transform the marker into world space.
				point3f position = location->matrix.position;
				vector3f forward = location->matrix.forward;
				vector3f up = location->matrix.up;
				real scale = 1.0f;
				// The flare takes the tint point as RGB. The beam takes RGB as a vector.
				color3f color = g_color_argb_white->rgb;
				if (part->a_scales & k_effect_scales_part_flag)
					scale = effect->scale_a;
				if (part->b_scales & k_effect_scales_part_flag)
					scale = effect->scale_b * scale;
				if (location->node_index != NONE)
				{
					transform4x3f matrix;
					effect_node_to_world(location->node_index, effect, &matrix);
					// The read of position.y precedes the transform to match the original's code.
					(void)position.y;
					matrix_transform_point(&matrix, &position, &position);
					effect_direction_to_world(&matrix, &forward, &forward);
					effect_direction_to_world(&matrix, &up, &up);
				}

				// Each flare fades along its own curve and uses a six-bit index within the effect.
				if (part->group_tag == _tag_code_lens_flare)
				{
					if (flare_index < k_effect_flare_limit)
					{
						if (effect->event_phase_duration != 0.0f)
						{
							s_lens_flare_definition *flare = TAG_GET(s_lens_flare_definition, part->tag_index);
							real remaining = effect_event_fraction_remaining(effect);
							scale *= 1.0f - curve_evaluate_transition(1.0f - remaining, flare->transition);
						}
						lens_flare_queue_for_view(part->tag_index, object_is_in_first_person_view(effect->object_index),
							_visibility_slot_effect_flare, effect_index & k_record_pool_index_mask, flare_index,
							&position, &forward, (color3f const *)&effect->tint_color, 1.0f, scale, 1.0f);
						++flare_index;
					}
				}
				else if (part->group_tag == _tag_code_sprite_beam)
				{
					// The first sprite group controls color fading for the whole beam.
					if (effect->event_phase_duration != 0.0f)
					{
						s_light_beam_definition_view *light_beam = TAG_GET(s_light_beam_definition_view, part->tag_index);
						if (light_beam->groups.count > 0 &&
							!(((s_light_beam_group *)light_beam->groups.address)->flags &
								k_light_beam_keeps_color_flag))
						{
							real remaining = effect_event_fraction_remaining(effect);
							color.red *= remaining;
							color.green *= remaining;
							color.blue *= remaining;
						}
					}
					light_beam_queue_draw(effect->object_index, part->tag_index, &position, &forward, &up, 1.0f,
						scale, (vector3f const *)&color);
				}
				else if (part->group_tag == _tag_code_liquid)
				{
					// Liquids stay opaque unless the event has a positive duration.
					real remaining = 1.0f;
					if (effect->event_phase_duration > 0.0f)
						remaining = effect_event_fraction_remaining(effect);
					liquid_set_opacity_on_object(part->tag_index, effect->object_index, remaining);
				}
			}
		}
	}
}

// Tries to queue the beams of the event's beam list at all their markers, including first-person weapon markers.
// A missing material or a full queue skips the beam.
// A nonpositive event duration gives zero progress.
// @retail 0x179e80
void __stdcall effect_submit_beams(s_effect_datum *effect)
{
	s_effect_event *event = &TAG_GET(s_effect_definition, effect->tag_index)->events[effect->event_index];

	for (long i = 0; i < event->beam_count; i++)
	{
		s_effect_beam *beam = &event->beams[i];
		real progress = effect->event_phase_duration > 0.0f ? effect->event_elapsed_time / effect->event_phase_duration : 0.0f;

		long location_index = effect->location_indices[beam->location];
		s_effect_location_datum *location;

		while ((location = effect_location_next_inline(effect, &location_index, _effect_location_any)) != 0)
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

// Queues lens flares, sprite beams and beams from the event's beam list for running, visible events.
// Also updates liquid opacity.
// @retail 0x176bb0
void effects_submit_visible_parts(void)
{
	long effect_index = data_datum_index(g_effects, record_pool_get_next_used_index(g_effects, 0));

	while (effect_index != NONE)
	{
		s_effect_datum *effect = DATUM(g_effects, s_effect_datum, effect_index);

		if (TEST_FIELD_BIT(effect->is_event_active) && !TEST_FIELD_BIT(effect->is_stopped) &&
			!TEST_FIELD_BIT(effect->is_hidden) && !TEST_FIELD_BIT(effect->is_finishing))
		{
			effect_submit_flares_sprite_beams_and_liquids(effect, effect_index);
			effect_submit_beams(effect);
		}
		effect_index = data_datum_index(g_effects, data_find_index(g_effects,
			effect_index == NONE ? 0 : (effect_index & k_record_pool_index_mask) + 1));
	}
}

// Updates every effect for a game tick. Checks its attachment and visibility and deletes finished effects
// before advancing its events if none of the checks reports deletion.
// @retail 0x176e40
void effects_advance_tick(void)
{
	real dt = g_game_time_globals->seconds_per_tick;
	long effect_index = data_datum_index(g_effects, record_pool_get_next_used_index(g_effects, 0));

	while (effect_index != NONE)
	{
		if (!effect_update_from_object(effect_index) && !effect_hide_or_end_unseen(effect_index))
		{
			// The reference keeps the deletion result separate for the original compiler.
			bool const &deleted = effect_delete_if_finished(effect_index);
			if (!deleted)
				effect_advance_events(effect_index, dt);
		}
		effect_index = data_datum_index(g_effects, data_find_index(g_effects,
			effect_index == NONE ? 0 : (effect_index & k_record_pool_index_mask) + 1));
	}
}

// Moves emitters that follow effects to their markers, then advances particle systems and their children one frame.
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
		effect_index = data_datum_index(g_effects, data_find_index(g_effects,
			effect_index == NONE ? 0 : (effect_index & k_record_pool_index_mask) + 1));
	}
	particle_systems_advance_roots(dt);
}

// Rebuilds attached effects' locations when a user equips the weapon. On removal, deletes only
// that user's first person weapon locations.
// @retail 0x1776e0
void effects_set_first_person_weapon(long user_index, long object_index, bool attach)
{
	long effect_index = data_datum_index(g_effects, record_pool_get_next_used_index(g_effects, 0));

	while (effect_index != NONE)
	{
		s_effect_datum *effect = DATUM(g_effects, s_effect_datum, effect_index);

		// Rebuild from model markers and keep both kinds. World markers take their places first.
		// First-person markers get what is left of k_effect_markers_per_location_limit.
		if (attach)
		{
			if (effect->object_index == object_index && TEST_FIELD_BIT(effect->is_attached))
			{
				effect->weapon_view_index = user_index;
				effect_create_locations(effect_index, effect->object_index, user_index, 0, 0, NONE);
			}
		}
		else if (effect->weapon_view_index == user_index && effect->object_index == object_index)
		{
			s_effect_definition *definition = TAG_GET(s_effect_definition, effect->tag_index);

			for (long i = 0; i < definition->location_count; i++)
			{
				// On removal, unlink only the weapon entries and keep the other markers in order.
				long *location_index = &effect->location_indices[i];

				while (*location_index != NONE)
				{
					s_effect_location_datum *location = DATUM(g_effect_locations, s_effect_location_datum, *location_index);

					if (location->node_index != NONE && (location->node_index & k_effect_node_is_first_person_flag))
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
		effect_index = data_datum_index(g_effects, data_find_index(g_effects,
			effect_index == NONE ? 0 : (effect_index & k_record_pool_index_mask) + 1));
	}
}

// Sustains the effect for one update and returns true if the effect still exists. A sustained effect
// loops instead of finishing after its last event, and being hidden does not end it.
// The optional matrix replaces every marker transform at unit scale.
// @retail 0x17b030
bool effect_sustain_with_motion(
	long effect_index, vector3f const *velocity, real scale_a, real scale_b, transform4x3f const *matrix,
	real const *spawn_extents)
{
	s_effect_datum *effect = (s_effect_datum *)record_pool_lookup_checked(g_effects, effect_index);
	bool result = false;

	if (effect)
	{
		s_effect_definition *definition = TAG_GET(s_effect_definition, effect->tag_index);

		effect->is_sustained = true;
		if (velocity)
			effect->velocity = *velocity;
		if (spawn_extents)
		{
			effect->spawn_half_width = spawn_extents[0];
			effect->spawn_half_height = spawn_extents[1];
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

// Rebuilds marker locations after a model change for the first effect slot only. An empty effect slot ends
// the search even if later slots have effects.
// @retail 0x17b1d0
void object_update_effect_locations(long object_index)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	long count = object->attachments_size / sizeof(s_object_attachment_slot);
	s_object_attachment_slot *attachments = (s_object_attachment_slot *)((byte *)object + object->attachments_offset);

	for (long i = 0; i < count; i++)
	{
		if (attachments[i].kind == _attachment_effect)
		{
			long effect_index = attachments[i].index;
			s_effect_datum *effect = (s_effect_datum *)record_pool_lookup_checked(g_effects, effect_index);

			if (effect)
				effect_create_locations(effect_index, effect->object_index, effect->weapon_view_index, 0, 0, NONE);
			return;
		}
	}
}

// Returns true if it writes the first looping sound marker's world position and forward direction
// and the effect's scale_a. A missing marker leaves outputs unchanged and returns false.
// Supply a live effect with a valid looping sound location index.
// @retail 0x17b2d0
bool effect_get_looping_sound_position(long effect_index, point3f *point, vector3f *forward, real *scale)
{
	bool result = false;
	s_effect_datum *effect = DATUM(g_effects, s_effect_datum, effect_index);

	if (effect)
	{
		s_effect_definition *definition = TAG_GET(s_effect_definition, effect->tag_index);
		long location_index = effect->location_indices[definition->looping_sound_location];
		s_effect_location_datum *location = effect_location_next(effect, &location_index, _effect_location_any);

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

// Returns the next marker that is not on a first person weapon, or null. The reference matches the original's code.
static __forceinline s_effect_location_datum *effect_detach_location_next(
	s_effect_datum *effect, long *location_index, s_effect_location_datum *&location)
{
	if (*location_index == NONE)
		return 0;
	location = DATUM(g_effect_locations, s_effect_location_datum, *location_index);
	*location_index = location->next_index;
	if (location->node_index != NONE && (location->node_index & k_effect_node_is_first_person_flag))
		location = effect_location_next(effect, location_index, _effect_location_third_person);
	return location;
}

// Ends an effect on an object being deleted and returns true if the effect is gone.
// If particle systems remain, it detaches the effect and returns false. It fixes the locations
// selected by the tag's location flags in world space, skipping first person weapon markers.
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
			bool detaches_to_world_space = i < k_location_flags_per_word ?
				(definition->location_flags_low & (1 << i)) != 0 :
				(definition->location_flags_high & (1 << (i - k_location_flags_per_word))) != 0;

			if (detaches_to_world_space)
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
		effect_index = data_datum_index(effects, data_find_index(effects,
			effect_index == NONE ? 0 : (effect_index & k_record_pool_index_mask) + 1));
	}
}

// Restarts the effect and returns true if it still exists and has the requested tag.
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

// Sets the effect's colors from supplied colors or the root object's cached lighting.
// With search set, tries the impact surface next, then a ray down from the first marker.
// Saves new colors in the caller's parameters if supplied. Failure leaves colors unchanged.
// @retail 0x17b5d0
void effect_choose_colors(s_effect_datum *effect, long object_index, s_effect_parameters *parameters, bool search)
{
	bool found = false;

	// Prefer supplied colors, including earlier samples.
	if (parameters && TEST_FIELD_BIT(parameters->colors_set))
	{
		effect->light_color = parameters->light_color;
		effect->surface_color = parameters->surface_color;
		found = true;
	}
	else if (object_try_get(object_index, NONE))
	{
		long index = object_cached_state_acquire(object_get_root(object_index));

		if (index != NONE)
		{
			s_object_drawing_state *state = OBJECT_RENDER_STATE_AT(index);

			if (state->has_light)
			{
				effect->light_color = state->light.light_color;
				effect->surface_color = state->light.surface_color;
				found = true;
			}
		}
	}

	// Both light samplers below return _light_sample_taken (0) on success.
	// Surfaces without lightmaps can leave the dark gray sample unchanged.
	if (search && !found)
	{
		s_light_sample sample;
		long location_index = effect->location_indices[k_first_effect_location];

		sample.direction.i = 0.0f;
		sample.direction.j = 0.0f;
		sample.surface_color = k_effect_default_light;
		sample.light_color = k_effect_default_light;
		sample.direction.k = -1.0f;
		if (!parameters || !parameters->source || surface_lighting_sample_collision(parameters->source, &sample))
		{
			s_effect_location_datum *location = effect_location_next(effect, &location_index, _effect_location_any);

			if (!location)
				goto done;
			{
				transform4x3f matrix;
				transform4x3f *location_matrix = effect_location_get_matrix(location, effect, &matrix, false);

				// Trace one ray down against level geometry, scenery and machines.
				if (surface_lighting_trace_rays(0, NONE, 0, &sample, 0, &location_matrix->position))
					goto done;
			}
		}
		found = true;
		effect->light_color = sample.light_color;
		effect->surface_color = sample.surface_color;
	}
done:

	// Let later effects from the same hit reuse the sample.
	if (parameters && !TEST_FIELD_BIT(parameters->colors_set) && found)
	{
		parameters->colors_set = true;
		parameters->light_color = effect->light_color;
		parameters->surface_color = effect->surface_color;
	}
}

CHECK_LAYOUT(offsetof(c_window_manager, menu_windows) + k_window_channel_shared_window * sizeof(c_menu_window)
	+ offsetof(c_channel_window, focus) == 0x1c8);

// Returns the slot number with the record's salt (its first word) in the high half. NONE stays NONE.
// The salt distinguishes successive uses of the same slot. This lookup stays inline to match the original code.
PRIVATE __forceinline long effect_pool_datum_index(s_record_pool *pool, long index)
{
	long datum_index = NONE;
	if (index != NONE)
		datum_index = (((s_record_pool_slot *)(pool->data + pool->size * index))->salt << k_record_pool_salt_shift) | index;
	return datum_index;
}

// Queues main menu effects when the title screen or top menu has focus.
// Queues parts and updates liquid opacity for visible, active events unless stopped or finishing.
// Queues eligible particles even for hidden effects.
// @retail 0x176cb0
void effects_submit_for_menu(void)
{
	if (g_current_game && g_current_game->is_running &&
		g_current_game->game_mode == _game_mode_main_menu &&
		g_window_manager.menu_windows[k_window_channel_shared_window].focus)
	{
		// Walk up from the focused widget as in get_screen. The lookup is inline to match the original's code.
		c_ui_widget *root = g_window_manager.menu_windows[k_window_channel_shared_window].focus->parent;
		for (;;)
		{
			if (!root)
			{
				if (g_window_manager.menu_windows[k_window_channel_shared_window].focus->type == _ui_widget_screen)
					root = g_window_manager.menu_windows[k_window_channel_shared_window].focus;
				break;
			}
			if (!root->parent)
				break;
			root = root->parent;
		}

		if (root && (((c_ui_screen *)root)->screen_id == _screen_top_menu ||
			((c_ui_screen *)root)->screen_id == _screen_title))
		{
			long effect_index = effect_pool_datum_index(g_effects, record_pool_get_next_used_index(g_effects, 0));
			while (effect_index != NONE)
			{
				s_effect_datum *effect = DATUM(g_effects, s_effect_datum, effect_index);
				/* the effect is looked up a second time to match the original's code */
				long system_index = DATUM(g_effects, s_effect_datum, effect_index)->first_particle_system_index;
				if (TEST_FIELD_BIT(effect->is_event_active) && !TEST_FIELD_BIT(effect->is_stopped) &&
					!TEST_FIELD_BIT(effect->is_hidden) && !TEST_FIELD_BIT(effect->is_finishing))
				{
					effect_submit_flares_sprite_beams_and_liquids(effect, effect_index);
					effect_submit_beams(effect);
				}
				while (system_index != NONE)
				{
					s_particle_system_datum *system = DATUM(g_particle_system_pool, s_particle_system_datum, system_index);
					// Ignore the cluster visibility result and skip the frustum tests.
					// Keep distance fading outside the sky.
					particle_system_queue_tree(system_index, false, false, true);
					system_index = system->next_index;
				}
				effect_index = effect_pool_datum_index(g_effects, record_pool_get_next_used_index(g_effects,
					effect_index == NONE ? 0 : (effect_index & k_record_pool_index_mask) + 1));
			}
		}
	}
}

// The clusters that any view has seen in the current frame, one bit for each. The renderer sets the bits.
s_visible_cluster_mask g_visible_cluster_mask;
