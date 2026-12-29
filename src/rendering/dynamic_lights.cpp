// @flags /O2 /arch:SSE /Gr
/* Creates and updates lights placed in the map by the scenario, attached to objects or created by effects.
   A light can follow its object in position, color and radius. A node is a moving part of a model.
   A marker gives a position and orientation on a model where a light can attach.
   The partition lists the lights that reach each cluster (region) of the level. Connecting a light to the map
   enters it there. The renderer uses each light's shape for drawing and its projections, cameras placed at the
   light, to find the clusters visible from it.
   The file also requests the lens flares and beams of lights and gives the state of the light switch that
   scripts turn.
   Start at lights_advance_tick for updates and lights_update_distance_fades for camera distance fades. */

#include "collision_flags.h"
#include "object_kinds.h"
#include "effects.h"
#include "light_datum.h"
#include "object_datum.h"
#include "render_pass_states.h"
#include "structure_geometry.h"
#include "tag_function_data.h"
#include "bitmap_sequences.h"
#include "visibility_slot.h"
#include "unit_record.h"
#include "base_definitions.h"
#include "real_math_types.h"
#include "vector_magnitudes.h"
#include "camera_storage.h"
#include "globals.h"
#include "data_iterator.h"
#include <string.h>
#include <math.h>

#include "game_state_memory.h"
#include "object_lifecycle.h"
#include "crc.h"
#include "projection_storage.h"
#include "normalize3d.h"
#include "vector_products.h"
#include "projection_outline.h"
#include "object_queries.h"

#include "hs_game_evaluators.h"
#include "curve_tables.h"
#include "game_time_conversion.h"
#include "layout_checks.h"
#include "record_pool.h"
#include "dynamic_lights.h"
#include "visible_clusters.h"
#include "render_visibility_lists.h"
#include "structure_location.h"
#include "structure_cluster_portals.h"
#include "tag_function.h"
#include "vehicles.h"
#include "bounding_sphere.h"
#include "first_person_users.h"
#include "object_transforms.h"
#include "render_lights_shadows_sky.h"
#include "render_device.h"
#include "camera_observer_motion.h"
#include "box2f_include_points.h"
#include "matrix4x3.h"
#include "frustum_projection.h"
#include "cluster_reference_lists.h"
#include "cluster_partition_insertion.h"
#include "collision_queries.h"
#include "matrix_products.h"
#include "object_function_lookup.h"
#include "color_interpolation.h"
#include "object_attachment.h"
#include "object_placement_flags.h"
#include "object_base_type.h"
#include "game_engine_shared_rules.h"

/* Each slot in the light pool holds an s_light_datum. */
s_record_pool *g_lights;
#include "light_marks_storage.h"
s_light_marks_storage g_light_marks_storage;

// Distances are in world units.
#define k_light_minimum_distance_fade 0.0001f
#define k_light_minimum_slope 0.0001f
#define k_light_minimum_fade_range 0.1f
#define k_light_minimum_color_squared 0.05f
#define k_light_distance_fade_range 10.0f
#define k_light_shadow_fade_range 5.0f
#define k_light_initial_map_step 0.001f
#define k_light_maximum_map_step 0.1f
#define k_light_placement_offset 0.001f
#define k_light_intensity_multiplier 2.0f
#define k_light_maximum_intensity 4.0f

// Returns a fade that falls from 1 to 0 as the near side of the sphere passes the start distance
// at index in the table. The fade spans range units, with a minimum of 0.1.
// @retail 0xc0a50
real light_fade_by_camera_distance(point3f const *point, long index, real range, real radius, real const *start_distances)
{
	real x = point->x - g_render_view_storage.camera.position.x;
	real y = point->y - g_render_view_storage.camera.position.y;
	real z = point->z - g_render_view_storage.camera.position.z;
	real distance_past_start = (real)sqrt((z * z + x * x) + y * y) - radius - start_distances[index];
#define LIGHT_FADE_RATIO (distance_past_start / (range > k_light_minimum_fade_range ? range : k_light_minimum_fade_range))
	return 1.0f - (LIGHT_FADE_RATIO < 0.0f ? 0.0f : LIGHT_FADE_RATIO > 1.0f ? 1.0f : LIGHT_FADE_RATIO);
#undef LIGHT_FADE_RATIO
}

enum { k_light_limit = 350 };

// Declared noinline to match the original's code: the caller keeps a separate call.
__declspec(noinline) void lights_reset();

// Empties the light pool and the light partition and sets the light globals back to their start values.
// Filling every byte of a cluster's list head with 0xff sets its index to NONE.
 // @retail 0xc0040
void lights_reset()
{
	data_make_valid_inlined(g_lights);
	g_light_globals->is_rendering_enabled = true;
	memset(g_light_visibility_clusters.cluster_first_data_references, 0xff, k_maximum_clusters * sizeof(long));
	data_make_valid_inlined(g_light_visibility_clusters.cluster_references);
	data_make_valid_inlined(g_light_visibility_clusters.data_references);
	g_light_globals->is_switched_on = false;
	g_light_globals->switch_start_time = 0;
}

// Connects to the map, by entering it in the cluster partition, every lit light that hangs on no object.
// @retail 0xc00a0
void lights_connect_unattached()
{
	s_record_pool_iterator iterator;
	iterator.data = g_lights;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	s_light_datum *light;
	while ((light = (s_light_datum *)data_iterator_next_inlined(&iterator)) != 0)
	{
		if (light->owner_index == NONE && light->parent_index == NONE)
			light_connect_to_map(iterator.datum_index);
	}
}

// Deletes scenario lights and all effect lights, even those on object nodes.
// @retail 0xc01c0
void lights_delete_except_attachments()
{
	s_record_pool_iterator iterator;
	iterator.data = g_lights;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	s_light_datum *light;
	while ((light = (s_light_datum *)data_iterator_next_inlined(&iterator)) != 0)
	{
		if (light->owner_index == NONE)
			light_disconnect_and_release(iterator.datum_index, true);
	}
}

// Deletes the lights that effects put on the nodes of an object that is being deleted.
// @retail 0xc1670
void __stdcall lights_on_object_deleted(long object_index)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	// Kept in memory to match the original's code.
	s_object_common_datum *volatile saved_object = object;
	if (TEST_FIELD_BIT(object->has_effect_lights))
	{
		s_record_pool_iterator iterator;
		iterator.data = g_lights;
		iterator.index = NONE;
		iterator.datum_index = NONE;
		s_light_datum *light;
		while ((light = (s_light_datum *)data_iterator_next_inlined(&iterator)) != 0)
		{
			if (light->parent_index == object_index)
				light_disconnect_and_release(iterator.datum_index, false);
		}
	}
	saved_object->has_effect_lights = false;
}

/* Scenario placements can override shape and size. For spheres, cone.far_distance
   gives the radius. The definition can still scale the second radius. */
enum
{
	k_light_placement_has_own_shape_flag = 1,
	k_light_placement_copied_flag = 4  /* becomes _light_datum_placement_flag_bit */
};
enum e_light_creation_mode { _light_creation_only_on_request = 3 };

// Where the scenario puts a light, which way it points and, if the first flag is set, its own shape.
struct s_light_placement
{
	short palette_index;
	short name_index;
	byte unknown04[4];
	point3f position;
	real orientation[k_real_axis_count];
	byte unknown20[0x3c - 0x20];
	short kind;  /* e_light_kind */
	byte flags_low;
	byte unknown3f;
	short creation_mode;  /* e_light_creation_mode */
	byte unknown42[0x4c - 0x42];
	point3f target;
	s_light_cone cone;
};
/* One entry of the scenario's light palette. A placement selects it by palette_index.
   tag_index gives the light definition. */
struct s_placed_light_kind
{
	byte unknown00[4];
	long tag_index;
	byte unknown08[0x20];
};
CHECK_SIZE(s_placed_light_kind, 0x28);

CHECK_SIZE(s_light_placement, 0x6c);
CHECK_OFFSET(s_light_placement, position, 0x8);
CHECK_OFFSET(s_light_placement, orientation, 0x14);
CHECK_OFFSET(s_light_placement, kind, 0x3c);
CHECK_OFFSET(s_light_placement, flags_low, 0x3e);
CHECK_OFFSET(s_light_placement, creation_mode, 0x40);
CHECK_OFFSET(s_light_placement, target, 0x4c);
CHECK_OFFSET(s_light_placement, cone, 0x58);

// Copies the kind and sizes of a light shape from the light definition.
// @retail 0xc1930
void light_shape_from_definition(s_light_settings const *definition, s_light_shape *shape)
{
	memset(shape, 0, sizeof(*shape));
	shape->kind = definition->kind;
	if ((short)shape->kind == _light_kind_sphere)
	{
		shape->sphere.primary_color_radius = definition->primary_color_radius;
		shape->sphere.secondary_color_radius = definition->secondary_color_radius;
	}
	else
	{
		shape->cone = definition->cone;
	}
}

// Copies the shape from the scenario placement. Both sphere radii start at the placed radius.
// If the definition's second radius is nonzero, its ratio to the first scales the second placed radius.
// @retail 0xc1980
void light_shape_from_placement(s_light_placement const *placement, s_light_settings const *definition, s_light_shape *shape)
{
	memset(shape, 0, sizeof(*shape));
	shape->kind = placement->kind;
	if ((short)shape->kind == _light_kind_sphere)
	{
		shape->sphere.primary_color_radius = placement->cone.far_distance;
		shape->sphere.secondary_color_radius = placement->cone.far_distance;
		if (definition->secondary_color_radius != 0.0f)
			shape->sphere.secondary_color_radius *= definition->secondary_color_radius / definition->primary_color_radius;
	}
	else
	{
		shape->cone.width = placement->cone.width;
		shape->cone.aspect = placement->cone.aspect;
		shape->cone.angle = placement->cone.angle;
		shape->cone.near_distance = placement->cone.near_distance;
		shape->cone.far_distance = placement->cone.far_distance;
	}
}

// Returns the scripted light switch's value for object functions, from 0 for off to 1 for on.
// A change in either direction takes one second and follows the cosine transition curve.
// @retail 0xc18e0
real light_switch_get_fraction()
{
	s_light_globals *globals = g_light_globals;
	real time = (g_game_time_globals->game_time - globals->switch_start_time) * g_game_time_globals->seconds_per_tick;
	if (!(1.0f > time))
		time = 1.0f;
	real result = curve_evaluate_transition(time, _transition_curve_cosine);
	if (!globals->is_switched_on)
		result = 1.0f - result;
	return result;
}

// Declared noinline to match the original's code: the visibility query keeps a separate call.
__declspec(noinline) bool light_mark_visited(long index);

// Marks a light as met in the current visibility pass and tells whether this was the first time.
// @retail 0xc3110
bool light_mark_visited(long index)
{
	s_light_datum *light = (s_light_datum *)g_lights->data + (index & k_record_pool_index_mask);
	if (light->stamp != g_light_marks_storage.stamp)
	{
		light->stamp = g_light_marks_storage.stamp;
		return true;
	}
	return false;
}

// Returns the sum of the squares of the red, green and blue components.
static inline real light_color_magnitude_squared(color3f const *color)
{
	return color->red * color->red + color->green * color->green + color->blue * color->blue;
}

// Tells whether a light is lit, has a size, is not faded out and has a color bright enough to draw.
// @retail 0xc3140
bool light_is_bright_enough(long index)
{
	s_light_datum *light = (s_light_datum *)g_lights->data + (index & k_record_pool_index_mask);
	bool result = false;
	if (light->flags & k_light_datum_lit_flag)
	{
		result = light->radius > k_real_math_minimum_length && light->distance_fade > k_light_minimum_distance_fade;
		result &= light_color_magnitude_squared(&light->primary_color) > k_light_minimum_color_squared ||
			light_color_magnitude_squared(&light->secondary_color) > k_light_minimum_color_squared;
	}
	return result;
}

// Gets the shape of a light from its scenario placement if that has one of its own, else from its definition.
// @retail 0xc19f0
void light_get_shape(long light_index, s_light_shape *shape)
{
	s_light_datum *light = &((s_light_datum *)g_lights->data)[light_index & k_record_pool_index_mask];
	s_light_settings *definition = (s_light_settings *)g_tag_instances[light->tag_index & k_tag_index_mask].bytes;
	s_light_placement *placement;
	bool from_definition = true;
	if (light->scenario_index != NONE)
	{
		placement = &g_scenario->light_placements[light->scenario_index];
		if (placement->flags_low & k_light_placement_has_own_shape_flag)
			from_definition = false;
	}
	if (from_definition)
		light_shape_from_definition(definition, shape);
	else
		light_shape_from_placement(placement, definition, shape);
	switch (shape->kind)
	{
	case _light_kind_parallel: shape->cone.angle = 0.0f; break;
	case _light_kind_cone: shape->cone.width = 0.0f; break;
	}
}

// Returns the index of the light whose scenario placement has the given name index, or NONE.
// @retail 0xc38e0
long light_find_by_scenario_name(short name_index)
{
	long result = NONE;
	if (name_index >= 0 && name_index < k_scenario_object_name_count)
	{
		s_record_pool *array = g_lights;
		s_loaded_scenario *scenario = g_scenario;
		s_record_pool_iterator iterator;
		iterator.data = array;
		iterator.index = NONE;
		iterator.datum_index = NONE;
		s_light_datum *light;
		while ((light = (s_light_datum *)data_iterator_next_calling(&iterator)) != 0)
		{
			if (light->scenario_index != NONE && scenario->light_placements[light->scenario_index].name_index == name_index)
			{
				result = iterator.datum_index;
				break;
			}
		}
	}
	return result;
}

/* The light definition selects the camera distance at which each fade except the shadow filter fade starts. */
enum { k_light_fade_setting_count = 5 };
extern real const g_light_distance_fade_start_table[k_light_fade_setting_count] = { 20.0f, 15.0f, 10.0f, 5.0f, 0.0f };
extern real const g_light_shadow_opacity_fade_start_table[k_light_fade_setting_count] = { 15.0f, 10.0f, 7.0f, 3.0f, 0.0f };
extern real const g_light_shadow_resolution_fade_start_table[k_light_fade_setting_count] = { 2.5f, 2.0f, 1.5f, 1.0f, 0.5f };
extern real const g_light_secondary_color_fade_start_table[k_light_fade_setting_count] = { 2.5f, 2.0f, 1.5f, 1.0f, 0.5f };
extern real const g_light_half_radius_fade_table[k_light_fade_setting_count] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };

// Returns the fade for the near side of this light's fade sphere.
static __forceinline real light_distance_fade(s_light_datum *light, long index, real range, real const *table)
{
	return light_fade_by_camera_distance(&light->fade_centre, index, range, light->fade_radius, table);
}

// Computes five fade factors from the distance between the camera and the light's fade sphere.
// Limits shadow opacity to the light's distance fade and the second color's fade to shadow opacity.
// This function does not apply k_light_has_full_shadow_flag. For a light with that flag, light_mark_shadow_casters
// sets shadow_opacity to 1 if the light's visibility list holds more than one cluster.
// @retail 0xc12d0
void light_update_distance_fades(long light_index)
{
	s_light_datum *light = &((s_light_datum *)g_lights->data)[light_index & k_record_pool_index_mask];
	// Separate reads of the fade settings match the original code.
	s_light_settings volatile *definition = (s_light_settings *)g_tag_instances[light->tag_index & k_tag_index_mask].bytes;
	light->distance_fade = light_distance_fade(light, definition->fade_distance, k_light_distance_fade_range,
		g_light_distance_fade_start_table);
	light->shadow_opacity = light_distance_fade(light, definition->fade_shadow, k_light_shadow_fade_range,
		g_light_shadow_opacity_fade_start_table);
	light->shadow_resolution_scale = light_distance_fade(light, definition->fade_shadow, light->fade_radius,
		g_light_shadow_resolution_fade_start_table);
	light->secondary_color_fade = light_distance_fade(light, definition->fade_secondary_color, 1.0f, g_light_secondary_color_fade_start_table);
	light->shadow_filter_fade = light_distance_fade(light, 0, light->fade_radius * 0.5f, g_light_half_radius_fade_table);
	if (light->shadow_opacity > light->distance_fade)
		light->shadow_opacity = light->distance_fade;
	if (light->shadow_opacity < light->secondary_color_fade)
		light->secondary_color_fade = light->shadow_opacity;
}

// Lists first-person lights that follow the current camera and are allowed in this view.
// Returns their count, or zero for the interface view (NONE). All numbered views use the same search.
// The visibility query uses this list to find lights outside all clusters.
// @retail 0xc3950
long lights_collect_first_person(long view_index, long *indices, long maximum)
{
	long count = 0;
	if (view_index != NONE)
	{
		s_record_pool_iterator iterator;
		iterator.data = g_lights;
		iterator.index = NONE;
		iterator.datum_index = NONE;
		while (data_iterator_next_inlined(&iterator))
		{
			long index = iterator.datum_index;
			s_light_datum *light = &((s_light_datum *)iterator.data->data)[index & k_record_pool_index_mask];
			if (light->tag_index != NONE)
			{
				s_light_settings *definition = (s_light_settings *)g_tag_instances[light->tag_index & k_tag_index_mask].bytes;
				if (light_allowed_in_view_mode(index) && (definition->flags & k_light_in_first_person_flag) &&
					(definition->flags & k_light_follows_camera_flag) && count < maximum)
					indices[count++] = index;
			}
		}
	}
	return count;
}

// Moves a point by a scaled vector. The result can replace the input.
static __forceinline void light_offset_point(point3f const *point, vector3f const *vector, real scale, point3f *result)
{
	result->x = point->x + vector->i * scale;
	result->y = point->y + vector->j * scale;
	result->z = point->z + vector->k * scale;
}

/* Scales a direction to unit length and returns its old length, or 0 for a vector too short to normalize. */
static inline real light_segment_normalize_direction(vector3f *direction)
{
	real length = (real)sqrt(direction->k * direction->k + direction->j * direction->j + direction->i * direction->i);
	if (!(fabs(length) < k_real_math_minimum_length))
	{
		real inverse = 1.0f / length;
		direction->i = inverse * direction->i;
		direction->j = inverse * direction->j;
		direction->k = inverse * direction->k;
		return length;
	}
	return 0.f;
}

/* Returns true if a segment sample lies in a level cluster. Writes the first such
   point to out and its distance from start to distance. Samples from start up to
   but excluding end in steps doubling from 0.001 to 0.1. Skips segments too short to normalize. */
// @retail 0xc0840
bool segment_find_first_point_in_map(point3f const *start, point3f const *end, point3f *out, real *distance)
{
	bool result = false;
	real travelled = 0.0f;
	real step = k_light_initial_map_step;
	vector3f direction;
	scaled_difference3f(start->n, end->n, 1.0f, direction.n);
	real length = light_segment_normalize_direction(&direction);
	if (length > 0.0f)
	{
		s_bsp3d *bsp = g_structure_bsp3d;
		while (!result && length > travelled)
		{
			point3f point;
			light_offset_point(start, &direction, travelled, &point);
			if (g_scenario_loaded_structure != NONE)
			{
				long leaf = bsp3d_find_leaf(bsp, 0 /* root */, &point);
				short cluster = leaf != NONE ? g_loaded_level_section->leaves[leaf].cluster_index : NONE;
				if (cluster != NONE)
				{
					*distance = travelled;
					*out = point;
					result = true;
					continue;
				}
			}
			travelled += step;
			real next = step * 2.0f;
			step = next > k_light_maximum_map_step ? k_light_maximum_map_step : next;
		}
	}
	return result;
}

enum
{
	k_light_animation_seed_multiplier = 0x1387,
	k_light_animation_time_mask = 0x7fffffff, // Clears the sign before taking the remainder.
	k_light_color_byte_mask = 0xff,
	k_light_red_shift = 16,
	k_light_green_shift = 8
};
#define k_light_color_byte_scale (1.0f / 255.0f)

// The inline depth matches the original's code.
#pragma inline_depth(0)
// Applies the light's animation curves to its intensity, color and texture offsets.
// range_blend mixes parameter sets from first (0) to second (1).
// Unless synchronized, the seed offsets game time by less than a minute.
// @retail 0xc0b00
void light_animation_apply(s_light_animation const *animation, long seed, real range_blend, real *intensity,
	vector3f *color, real *texture_offsets)
{
	real time;
	if (animation->flags & k_light_animation_is_synchronized_flag)
		time = g_game_time_globals->game_time * g_game_time_globals->seconds_per_tick;
	else
		time = (((seed * k_light_animation_seed_multiplier) & k_light_animation_time_mask) %
			(k_seconds_per_minute * g_game_time_globals->ticks_per_second) +
			g_game_time_globals->game_time) * g_game_time_globals->seconds_per_tick;
	if (animation->intensity_count > 0)
	{
		s_function_data *function = animation->intensity;
		real value = tag_function_evaluate_fraction(function, time, range_blend);
		// A function that gives a number maps it to its range.
		s_function_header *header = function->header;
		if (!(header->flags & k_function_output_kind_mask))
		{
			real low = header->minimum;
			real high = header->maximum;
			if (0.0f > value)
				value = 0.0f;
			else if (value > 1.0f)
				value = 1.0f;
			value = low + (high - low) * value;
		}
		*intensity *= value;
	}
	if (animation->color_count > 0)
	{
		s_tag_data *function = (s_tag_data *)animation->color;
		dword value = tag_function_get_packed_color(function, tag_function_evaluate_fraction(function, time, range_blend));
		color->i = (real)(((value >> k_light_red_shift) & k_light_color_byte_mask) * color->i * k_light_color_byte_scale);
		color->j = (real)(((value >> k_light_green_shift) & k_light_color_byte_mask) * color->j * k_light_color_byte_scale);
		color->k = (real)((value & k_light_color_byte_mask) * color->k * k_light_color_byte_scale);
	}
	// The two curves for U and V stand in a row. Both are read even when the count is one.
	if (animation->texture_offset_count > 0)
	{
		s_function_data *function = animation->texture_offsets;
		texture_offsets[0] = tag_function_evaluate((s_tag_data *)function, time, range_blend);
		texture_offsets[1] = tag_function_evaluate((s_tag_data *)(function + 1), time, range_blend);
	}
}
#pragma inline_depth()

// Works out the distance fades of every lit light for the current camera.
// @retail 0xc15a0
void lights_update_distance_fades()
{
	s_record_pool *array = g_lights;
	long index = data_datum_index(array, record_pool_get_next_used_index(array, 0));
	while (index != NONE)
	{
		s_light_datum *light = &((s_light_datum *)array->data)[index & k_record_pool_index_mask];
		if (light->flags & k_light_datum_lit_flag)
			light_update_distance_fades(index);
		index = data_datum_index(array, data_find_index(array, index == NONE ? 0 : (index & k_record_pool_index_mask) + 1));
	}
}

// Returns the dot product in the component order used for light shapes.
static inline real light_direction_dot_product(vector3f const *a, vector3f const *b)
{
	return a->k * b->k + a->j * b->j + a->i * b->i;
}

/* Writes the light's right axis, the cross product of forward and up. */
static inline void light_shape_compute_right(vector3f const *up, vector3f const *forward, vector3f *result)
{
	real k = forward->i * up->j - forward->j * up->i;
	real j = forward->k * up->i - forward->i * up->k;
	real i = forward->j * up->k - forward->k * up->j;
	result->i = i;
	result->j = j;
	result->k = k;
}

// Writes the size of a light at a distance, the size at the light plus the spread of one side along each axis.
// The slope belongs to half the light's angle, so the full size needs the spread twice, as in
// light_get_volume_corners.
static inline void light_cone_compute_far_size(point2f const *size, vector2f const *slope, real distance, point2f *far_size)
{
	far_size->x = slope->i * distance + size->x;
	far_size->y = slope->j * distance + size->y;
}

// Scales one color's radius by the frame's radius scale.
static inline void light_scale_sphere_radius(real radius, s_light_frame const *frame, real *result)
{
	*result = radius * frame->radius_scale;
}

// Computes the dimensions and origin of a light for drawing. A sphere uses the larger scaled radius.
// For other shapes, it computes the direction, slopes, near and far distances and the sizes at the
// light and at the far distance. A bitmap changes the height by its own proportions.
// @retail 0xc1a80
void light_shape_compute_extents(s_light_frame const *frame, s_light_shape *shape, s_light_settings const *definition)
{
	s_render_cone *cone = 0;

	if ((short)shape->kind == _light_kind_sphere)
	{
		light_scale_sphere_radius(shape->sphere.primary_color_radius, frame, &shape->sphere_render.primary_color_radius);
		light_scale_sphere_radius(shape->sphere.secondary_color_radius, frame, &shape->sphere_render.secondary_color_radius);
		shape->sphere_render.radius = shape->sphere_render.primary_color_radius > shape->sphere_render.secondary_color_radius ?
			shape->sphere_render.primary_color_radius : shape->sphere_render.secondary_color_radius;
	}
	else
	{
		cone = &shape->cone_render;
		vector3f *direction = &cone->direction;
		vector3d_from_points3d(&frame->position, &frame->endpoint, &cone->direction);
		cone->distance = light_direction_dot_product(&frame->forward, &cone->direction);
		if (fabs(cone->distance) < k_real_math_minimum_length || cone->distance < 0.0f)
		{
			*direction = frame->forward;
			cone->distance = 1.0f;
		}
		// Scale the direction so one step advances one unit along the light's forward axis.
		real scale = 1.0f / cone->distance;
		direction->i *= scale;
		direction->j *= scale;
		direction->k *= scale;
		cone->aspect = shape->cone.aspect;
		if (definition->bitmap_index != NONE)
		{
			s_bitmap_tag *bitmap = g_tag_instances[definition->bitmap_index & k_tag_index_mask].bitmap;
			s_bitmap_element *image = bitmap->bitmaps;
			cone->aspect = (real)image->height / (real)image->width * cone->aspect;
		}
		if (shape->kind == _light_kind_parallel)
		{
			cone->slope.i = g_real_math_zero_vector2d->x;
			cone->slope.j = g_real_math_zero_vector2d->y;
		}
		else
		{
			real slope = tanf(shape->cone.angle * 0.5f);
			cone->slope.i = (real)slope;
			cone->slope.j = (real)slope * cone->aspect;
		}
		cone->size.x = shape->cone.width;
		cone->size.y = cone->aspect * shape->cone.width;
		cone->far_distance = shape->cone.far_distance * frame->radius_scale;
		cone->near_distance = shape->cone.near_distance * frame->radius_scale;
		light_cone_compute_far_size(&cone->size, &cone->slope, cone->far_distance, &cone->far_size);
		light_offset_point(&frame->position, direction, cone->far_distance, &cone->endpoint);
	}
	light_shape_compute_right(&frame->up, &frame->forward, &shape->right);
	point3f *origin = &shape->origin;
	shape->origin_offset = 0.0f;
	*origin = frame->position;
	// Extending the sides of a widening beam backward locates the tip of its cone.
	if (shape->kind == _light_kind_widening && cone->slope.i > k_light_minimum_slope)
	{
		shape->origin_offset = shape->cone.width / cone->slope.i * 0.5f;
		real distance = 0.0f - shape->origin_offset;
		origin->x = cone->direction.i * distance + frame->position.x;
		origin->y = cone->direction.j * distance + frame->position.y;
		origin->z = cone->direction.k * distance + frame->position.z;
	}
	shape->ready = true;
}

#define k_engine_at_least_seven_players_bit 1

/* Returns true if the game permits dynamic lights or respect_engine is false.
   With respect_engine set, multiplayer games that started with at least seven players suppress lights.
   light_prepare_for_render skips this test for lights marked always enabled. */
bool lights_engine_enabled(bool respect_engine)
{
	bool enabled = true;
	if (respect_engine)
	{
		s_game_engine_globals *globals = (s_game_engine_globals *)g_multiplayer_match_state;
		if (g_game_engine_table[globals->engine_index])
			enabled = !(bool)((globals->flags >> k_engine_at_least_seven_players_bit) & 1);
	}
	return enabled;
}

/* Returns true if the radius, or both the far distance and far diagonal, exceed the minimum length. */
static __forceinline bool light_shape_has_extent(s_light_shape const *shape)
{
	if ((short)shape->kind == _light_kind_sphere)
		return shape->sphere_render.radius > k_real_math_minimum_length;
	if (shape->cone_render.far_distance > k_real_math_minimum_length &&
		shape->cone_render.far_width * shape->cone_render.far_width +
		shape->cone_render.far_height * shape->cone_render.far_height >
			k_real_math_minimum_length * k_real_math_minimum_length)
		return true;
	return false;
}

// Prepares the light's shape for drawing and returns true if it passes the size test.
// Leaves the shape untouched and returns false if the light is not lit, if a script has turned off the
// rendering of lights, or if lights_engine_enabled suppresses a light that is not marked always enabled.
// @retail 0xc17f0
bool light_prepare_for_render(long light_index, s_light_shape *shape, bool respect_engine)
{
	bool result = false;
	s_light_datum *light = &((s_light_datum *)g_lights->data)[light_index & k_record_pool_index_mask];
	s_light_settings *definition = (s_light_settings *)g_tag_instances[light->tag_index & k_tag_index_mask].bytes;
	bool enabled = true;
	if (!(definition->flags & k_light_is_always_enabled_flag))
		enabled = lights_engine_enabled(respect_engine);
	if (g_light_globals->is_rendering_enabled && enabled && (light->flags & k_light_datum_lit_flag))
	{
		light_get_shape(light_index, shape);
		light_shape_compute_extents(&light->frame, shape, definition);
		result = light_shape_has_extent(shape);
	}
	return result;
}

enum
{
	_light_face_positive_x = 1,
	_light_face_negative_x = 3,
	k_light_cube_face_count = 6,
	k_light_face_corner_count = 4,
	k_light_volume_corner_count = 8,
	k_light_corner_right = 1,
	k_light_corner_up = 2
};

// The far distance of a shape that is a local. It is read by its offset to match the original's code.
#define LIGHT_SHAPE_FAR_DISTANCE(shape) (*(real const *)((byte const *)&(shape) + (long)offsetof(s_light_shape, cone.far_distance)))

// For a nonspherical light, writes the eight volume corners used to compute the fade sphere.
// Preparation tests scaled dimensions. The first four corners lie at the light and the last four
// at its unscaled far distance, ignoring near distance. Returns false without writing if preparation fails.
// @retail 0xc35a0
bool light_get_volume_corners(long light_index, point3f *corners)
{
	s_light_datum *light = &((s_light_datum *)g_lights->data)[light_index & k_record_pool_index_mask];
	s_light_frame *frame = &light->frame;
	s_light_shape shape;
	bool result = false;
	if (light_prepare_for_render(light_index, &shape, true))
	{
		long order[k_light_face_corner_count];
		real far_width = (real)(LIGHT_SHAPE_FAR_DISTANCE(shape) * shape.cone_render.slope_x * 2.0f) + shape.cone_render.width;
		real far_height = shape.cone_render.aspect * far_width;
		vector3f direction = shape.cone_render.direction;
		vector3f_normalize_get_length(&direction);
		// The low two bits select right and up. The order walks the perimeter.
		order[0] = 0;
		order[1] = 1;
		order[2] = 3;
		order[3] = 2;
		point3f near_centre;
		real far_y_value, far_z_value, far_x_value;
		near_centre.x = frame->position.x + direction.i * 0.0f;
		near_centre.y = frame->position.y + direction.j * 0.0f;
		near_centre.z = frame->position.z + direction.k * 0.0f;
		far_x_value = frame->position.x + direction.i * LIGHT_SHAPE_FAR_DISTANCE(shape);
		far_y_value = frame->position.y + direction.j * LIGHT_SHAPE_FAR_DISTANCE(shape);
		far_z_value = frame->position.z + direction.k * LIGHT_SHAPE_FAR_DISTANCE(shape);
		point3f far_points[k_light_face_corner_count];
		point3f near_points[k_light_face_corner_count];
		real height = shape.cone_render.height;
		for (long i = 0; i < (long)NUMBEROF(near_points); i++)
		{
			real x = ((order[i] & k_light_corner_right) ? 1.0f : -1.0f) * 0.5f;
			real y = ((order[i] & k_light_corner_up) ? 1.0f : -1.0f) * 0.5f;
			far_points[i].x = far_x_value;
			far_points[i].y = far_y_value;
			far_points[i].z = far_z_value;
			near_points[i].x = near_centre.x;
			near_points[i].y = near_centre.y;
			near_points[i].z = near_centre.z;
			light_offset_point(&near_points[i], &shape.right, (real)(x * shape.cone_render.width), &near_points[i]);
			light_offset_point(&far_points[i], &shape.right, (real)(x * far_width), &far_points[i]);
			light_offset_point(&near_points[i], &frame->up, (real)(y * height), &near_points[i]);
			real far_y = (real)far_height * y;
			light_offset_point(&far_points[i], &frame->up, far_y, &far_points[i]);
		}
		memcpy(corners, near_points, sizeof(near_points));
		memcpy(corners + (long)NUMBEROF(near_points), far_points, sizeof(far_points));
		result = true;
	}
	return result;
}

// Sets the distance fade sphere to the bounding sphere for spherical lights or a sphere
// around the volume corners otherwise. Missing corners give zero radius at the world origin.
// @retail 0xc2c50
void light_compute_fade_sphere(long light_index)
{
	s_light_datum *light = &((s_light_datum *)g_lights->data)[light_index & k_record_pool_index_mask];
	s_light_shape shape;
	light_get_shape(light_index, &shape);
	if ((short)shape.kind == _light_kind_sphere)
	{
		light->fade_centre = light->centre;
		light->fade_radius = light->radius;
	}
	else
	{
		point3f corners[k_light_volume_corner_count];
		if (light_get_volume_corners(light_index, corners))
			bounding_sphere_from_points(corners, (long)NUMBEROF(corners), &light->fade_centre, &light->fade_radius);
		else
		{
			light->fade_radius = 0.0f;
			light->fade_centre = *g_real_math_origin3d;
		}
	}
}

#include "object_markers.h"
#include "value_limits.h"

// A second world marker reveals a duplicate match.
enum { k_light_flare_marker_limit = 2 };

/* Set once a light with a flare has been found on a second marker, which gets no flare. Nothing else reads it. */
byte g_light_extra_markers_seen;

// A pointer to an axis of a light, made from its offset to match the original's code
#define LIGHT_AXIS(light, axis) ((vector3f *)((byte *)(light) + offsetof(s_light_datum, frame.axis)))

// Requests the flare and beam of a lit light allowed in this view, ignoring the requested visibility flags.
// Attachment flares use the first matching marker. A zero marker name allows the first node as a fallback.
// Other flares and all beams start at the light.
// Both fade with the root unit's camouflage unless the light ignores it.
// @retail 0xc3340
void __stdcall light_submit_lens_flare(long light_index, long unused_requested_flags)
{
	long absolute_index = light_index & k_record_pool_index_mask;
	s_light_datum *light = (s_light_datum *)(g_lights->data + absolute_index * (long)sizeof(s_light_datum));
	s_light_settings *definition = (s_light_settings *)g_tag_instances[light->tag_index & k_tag_index_mask].bytes;
	if (light_allowed_in_view_mode(light_index) && (light->flags_low & k_light_datum_lit_flag))
	{
		if (definition->lens_flare_index != NONE)
		{
			if (light->attachment_index != NONE)
			{
				s_object_common_datum *object = OBJECT_DATUM_AT(light->owner_index);
				long marker_name = object_definition_attachment_marker(light->owner_index, light->attachment_index);
				s_object_marker markers[k_light_flare_marker_limit];
				long count = 0;
				// Try first-person markers before world markers. The derived marker adds no fields.
				if (object->object_type == _object_kind_weapon && object->parent_index != NONE)
					count = first_person_weapon_get_markers(light->owner_index, marker_name,
						(s_first_person_marker *)markers, 1);
				if (!count)
				{
					long object_index = light->owner_index;
					count = object_find_markers(object_index, marker_name, markers, k_light_flare_marker_limit, false);
				}
				// Only the first matching marker gets a flare.
				if (count > 1)
				{
					if (!g_light_extra_markers_seen)
						g_light_extra_markers_seen = 1;
					count = 1;
				}
				s_object_marker *marker = markers;
				long i = 0;
				while (i < count)
				{
					lens_flare_queue_for_view(definition->lens_flare_index,
						object_is_in_first_person_view(light->owner_index), _visibility_slot_light_flare, absolute_index, i,
						&marker->matrix.position, &marker->matrix.forward, &light->primary_color,
						1.0f - light->camouflage_fade, light->fraction, 1.0f);
					++i;
					++marker;
				}
			}
			else
				lens_flare_queue_for_view(definition->lens_flare_index,
					object_is_in_first_person_view(light->owner_index), _visibility_slot_light_flare, absolute_index, 0,
					&light->frame.position, LIGHT_AXIS(light, forward), &light->primary_color,
					1.0f - light->camouflage_fade, light->fraction, 1.0f);
		}
		// The beam starts at the light even without a flare. It takes the white RGB tint as a vector.
		if ((light->flags_low & k_light_datum_lit_flag) && definition->beam_index != NONE)
		{
			real opacity = PIN((1.0f - light->camouflage_fade) * light->fraction, 0.0f, 1.0f);
			light_beam_queue_draw(light->owner_index, definition->beam_index,
				&light->frame.position, LIGHT_AXIS(light, forward), LIGHT_AXIS(light, up),
				1.0f, opacity, (vector3f const *)&g_color_argb_white->rgb);
		}
	}
}

// Bounds the light for the cluster search, then computes its fade sphere. For a directional light the
// distance to the farthest corner is scaled and subject to the definition's minimum radius.
// Moving the center to the map entry point increases the radius only for a spherical light.
// @retail 0xc28b0
void light_compute_bounding_sphere(long light_index)
{
	s_light_datum *light = &((s_light_datum *)g_lights->data)[light_index & k_record_pool_index_mask];
	s_light_settings *definition = (s_light_settings *)g_tag_instances[light->tag_index & k_tag_index_mask].bytes;
	s_light_shape shape;
	light_get_shape(light_index, &shape);
	if ((short)shape.kind == _light_kind_sphere)
	{
		// Use the larger color radius unless the second color is disabled. Then use the primary radius alone.
		real radius = (definition->flags & k_light_without_second_color_flag) ? shape.sphere.primary_color_radius :
			(shape.sphere.primary_color_radius > shape.sphere.secondary_color_radius ?
				shape.sphere.primary_color_radius : shape.sphere.secondary_color_radius);
		radius *= definition->second_radius_scale;
		radius = radius > definition->minimum_radius ? radius : definition->minimum_radius;
		if (light->frame.clip_distance > 0.0f)
		{
			light->centre = light->frame.map_entry_point;
			light->radius = light->frame.clip_distance + radius;
		}
		else
		{
			light->centre = light->frame.position;
			light->radius = radius;
		}
		light->location_point = light->centre;
		light->fade_centre = light->centre;
		light->fade_radius = light->radius;
	}
	else
	{
		// Size the sphere from the directional light's farthest corner.
		light_shape_compute_extents(&light->frame, &shape, definition);
		real width = shape.cone.far_distance * shape.cone_render.slope_x * 2.0f + shape.cone_render.width;
		real height = shape.cone_render.aspect * width;
		real side = dot3f(&shape.right, &shape.cone_render.direction);
		real side_sign = side >= 0.0f ? 1.0f : -1.0f;
		real up = dot3f(&shape.cone_render.direction, &light->frame.up);
		real up_sign = up >= 0.0f ? 1.0f : -1.0f;
		vector3f unit = shape.cone_render.direction;
		vector3f_normalize_get_length(&unit);
		point3f corner;
		corner.x = g_real_math_origin3d->x + unit.i * shape.cone.far_distance;
		corner.y = g_real_math_origin3d->y + unit.j * shape.cone.far_distance;
		corner.z = g_real_math_origin3d->z + unit.k * shape.cone.far_distance;
		light_offset_point(&corner, &shape.right, side_sign * width * 0.5f, &corner);
		light_offset_point(&corner, &light->frame.up, up_sign * height * 0.5f, &corner);
		real radius = (real)(sqrt(corner.z * corner.z + corner.y * corner.y + corner.x * corner.x) * definition->second_radius_scale);
		radius = radius > definition->minimum_radius ? radius : definition->minimum_radius;
		if (light->frame.clip_distance > 0.0f)
		{
			light->centre = light->frame.map_entry_point;
			light->radius = radius;
		}
		else
		{
			light->centre = light->frame.position;
			light->radius = radius;
		}
		light->location_point = light->centre;
	}
	// Directional lights use the volume corners for distance fades when available.
	light_compute_fade_sphere(light_index);
}

struct s_view_frustum;

/* Projects a direction onto the plane one unit in front of the camera.
   The camera looks along negative up, with forward horizontal and left vertical. */
PRIVATE inline void light_project_direction(transform4x3f const *matrix, vector3f const *direction, point2f *result)
{
	real vi = direction->i;
	real vj = direction->j;
	real vk = direction->k;
	if (matrix->scale != 1.0f)
	{
		real scale = 1.0f / matrix->scale;
		vi *= scale;
		vj *= scale;
		vk *= scale;
	}
	real transformed[k_real_axis_count];
	transformed[0] = matrix->forward.k * vk + matrix->forward.j * vj + matrix->forward.i * vi;
	transformed[1] = matrix->left.k * vk + matrix->left.i * vi + matrix->left.j * vj;
	transformed[2] = matrix->up.k * vk + matrix->up.i * vi + matrix->up.j * vj;
	real scale = -1.0f / transformed[2];
	result->x = scale * transformed[0];
	result->y = scale * transformed[1];
}

// Builds the cameras used to search for visible clusters from the light.
// A sphere uses six cameras, one for each face of a cube around it. Other shapes use one camera
// looking along the light. For these shapes, a zero origin offset gives a division by zero.
// @retail 0xc1d90
void __stdcall light_shape_build_projections(s_light_frame const *frame, s_light_shape const *shape, s_planar_camera *cameras, short *count)
{
	*count = (short)shape->kind == _light_kind_sphere ? (long)k_light_cube_face_count : 1;
	for (long i = 0; i < *count; i++)
	{
		s_planar_camera *camera = &cameras[i];
		box2f bounds = *g_real_math_empty_bounds2d;
		memset(camera, 0, sizeof(*camera));
		if ((short)shape->kind == _light_kind_sphere)
		{
			// The faces and viewing directions run in the order -Z, +X, +Y, -X, -Y, +Z.
			real radius = shape->sphere_render.radius;
			real negative_radius = -radius;
			vector3f vertices[k_light_volume_corner_count];
			vector3f *vertex = vertices;
			vector3f_assign(vertex, radius, radius, negative_radius);
			vertex++;
			vector3f_assign(vertex, negative_radius, radius, negative_radius);
			vertex++;
			vector3f_assign(vertex, negative_radius, negative_radius, negative_radius);
			vertex++;
			vector3f_assign(vertex, radius, negative_radius, negative_radius);
			vertex++;
			vector3f_assign(vertex, radius, radius, radius);
			vertex++;
			vector3f_assign(vertex, negative_radius, radius, radius);
			vertex++;
			vector3f_assign(vertex, negative_radius, negative_radius, radius);
			vertex++;
			vector3f_assign(vertex, radius, negative_radius, radius);
			long faces[k_light_cube_face_count][k_light_face_corner_count] = {
				{ 0, 1, 2, 3 }, { 0, 3, 7, 4 }, { 0, 4, 5, 1 },
				{ 1, 5, 6, 2 }, { 2, 6, 7, 3 }, { 4, 7, 6, 5 }
			};
			vector3f directions[k_light_cube_face_count];
			vector3f *direction = directions;
			vector3f_assign(direction, 0.0f, 0.0f, -1.0f);
			direction++;
			vector3f_assign(direction, 1.0f, 0.0f, 0.0f);
			direction++;
			vector3f_assign(direction, 0.0f, 1.0f, 0.0f);
			direction++;
			vector3f_assign(direction, -1.0f, 0.0f, 0.0f);
			direction++;
			vector3f_assign(direction, 0.0f, -1.0f, 0.0f);
			direction++;
			vector3f_assign(direction, 0.0f, 0.0f, 1.0f);
			// Put a camera at the light looking through this face. Faces 1 and 3 look along the X axis.
			// Use the left axis as their reference because the forward axis is parallel to the viewing direction.
			camera->far_distance = shape->sphere_render.radius;
			camera->is_orthogonal = false;
			camera->has_near_plane = false;
			transform4x3f *matrix = &camera->matrix;
			direction = &directions[i];
			vector3f_negate_inline(direction, &camera->matrix.up);
			vector3f reference = *g_real_math_forward3d;
			if (i == _light_face_positive_x || i == _light_face_negative_x)
				reference = *g_real_math_left3d;
			cross3f_staged(&camera->matrix.up, &reference, &camera->matrix.left);
			vector3f *left = &camera->matrix.left;
			real z = left->k, y = left->j, x = left->i;
			real length = (real)sqrt((x * x + z * z) + y * y);
			if (!(fabs(length) < k_real_math_minimum_length))
				vector3f_scale(left, 1.0f / length, left);
			cross3f_staged(&camera->matrix.left, &camera->matrix.up, &camera->matrix.forward);
			camera->matrix.position = shape->origin;
			camera->matrix.scale = 1.0f;
			// The corners of the face as that camera sees them
			s_projection_outline *outline = &camera->outline;
			vertex = &vertices[faces[i][0]];
			point2f *point = &outline->points[0];
			light_project_direction(matrix, vertex, point);
			vertex = &vertices[faces[i][1]];
			point = &outline->points[1];
			light_project_direction(matrix, vertex, point);
			vertex = &vertices[faces[i][2]];
			point = &outline->points[2];
			light_project_direction(matrix, vertex, point);
			vertex = &vertices[faces[i][3]];
			point = &outline->points[3];
			light_project_direction(matrix, vertex, point);
			outline->count = k_projection_outline_capacity;
			box2f_include_points(&bounds, camera->outline.points, outline->count);
		}
		else
		{
			// Aim along the frame's forward axis and center the rectangle on the light's direction.
			*count = 1;
			camera = cameras;
			memset(camera, 0, sizeof(*camera));
			camera->matrix.forward = shape->right;
			camera->matrix.left = frame->up;
			vector3f_negate_inline(&frame->forward, &camera->matrix.up);
			camera->matrix.position = shape->origin;
			camera->matrix.scale = 1.0f;
			camera->is_orthogonal = shape->kind == _light_kind_parallel;
			camera->has_near_plane = shape->origin_offset > 0.0f;
			camera->near_distance = shape->origin_offset;
			point3f plane_point;
			light_offset_point(&camera->matrix.position, &frame->forward, camera->near_distance, &plane_point);
			plane3f_from_normal_and_point(&camera->near_plane, &frame->forward, &plane_point);
			camera->far_distance = shape->cone_render.far_distance + shape->origin_offset;
			// The lit rectangle around the direction
			point2f center;
			light_project_direction(&camera->matrix, &shape->cone_render.direction, &center);
			box2f *projection_bounds = &bounds;
			projection_bounds->x0 = center.x - shape->cone_render.width / shape->origin_offset * 0.5f;
			projection_bounds->y0 = center.y - shape->cone_render.height / shape->origin_offset * 0.5f;
			projection_bounds->x1 = center.x + shape->cone_render.width / shape->origin_offset * 0.5f;
			projection_bounds->y1 = center.y + shape->cone_render.height / shape->origin_offset * 0.5f;
			rectangle_corners(projection_bounds, camera->outline.points);
			camera->outline.count = k_projection_outline_capacity;
		}
		camera->is_valid = true;
		camera->has_far_plane = true;
		camera->clips_far_segments = false;
		matrix4x3_invert(&camera->matrix, &camera->inverse);
		// Each face uses its own camera, but every frustum gets camera index zero.
		// An empty rectangle leaves a valid camera with zero volume.
		frustum_build_from_camera((s_frustum_camera_view *)camera, 0, &bounds, (s_view_frustum *)&camera->volume);
	}
}

// Removes a lit light from the cluster partition.
// Declared noinline to match the original's code. Most of this file expands light_partition_clear instead.
void __declspec(noinline) light_remove_from_cluster_partition(long light_index);

/* Takes a light out of the cluster partition. The test is whether it is lit, not whether it is in there. */
PRIVATE __forceinline void light_partition_clear(long light_index)
{
	s_light_datum *light = &((s_light_datum *)g_lights->data)[light_index & k_record_pool_index_mask];
	if (light->flags & k_light_datum_lit_flag)
	{
		cluster_partition_remove(&g_light_visibility_clusters, light_index, &light->first_cluster_reference);
		light->flags &= ~k_light_datum_connected_flag;
	}
}

// Takes a lit light out of the cluster partition.
// @retail 0xc3220
void light_remove_from_cluster_partition(long light_index)
{
	light_partition_clear(light_index);
}

// Removes lit, connected lights with neither an owner nor a parent from the cluster partition.
// @retail 0xc0110
void lights_disconnect_unattached()
{
	s_record_pool_iterator iterator;
	iterator.data = g_lights;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	s_light_datum *light;
	while ((light = (s_light_datum *)data_iterator_next_inlined(&iterator)) != 0)
	{
		if (light->owner_index == NONE && light->parent_index == NONE && (light->flags_low & k_light_datum_connected_flag))
			light_partition_clear(iterator.datum_index);
	}
}

// Disconnects and frees a light. With clear_object_flag, the parent's effect light flag
// reflects whether any other lights have that parent.
// @retail 0xc3260
void __stdcall light_disconnect_and_release(long light_index, bool clear_object_flag)
{
	s_light_datum *light = &((s_light_datum *)g_lights->data)[light_index & k_record_pool_index_mask];
	if (light->flags_low & k_light_datum_connected_flag)
		light_partition_clear(light_index);
	long object_index = light->parent_index;
	if (object_index != NONE && clear_object_flag)
	{
		s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
		bool remaining = false;
		s_record_pool_iterator iterator;
		iterator.data = g_lights;
		iterator.index = NONE;
		iterator.datum_index = NONE;
		s_light_datum *entry;
		while ((entry = (s_light_datum *)data_iterator_next_calling(&iterator)) != 0)
		{
			if (iterator.datum_index != light_index && entry->parent_index == object_index)
			{
				remaining = true;
				break;
			}
		}
		dword *flags = &object->object_flags;
		if (remaining)
			*flags |= k_object_has_effect_lights_flag;
		else
			*flags &= ~k_object_has_effect_lights_flag;
	}
	record_pool_release(g_lights, light_index);
}

#include "matrix_transform.h"
#include "slot_handler.h"

// Updates a lit light's position and links it to clusters its sphere reaches. Even with no links, it counts as
// connected. If the center has no cluster, a disabled or shadowless light can use its root object's location. The local
// references and single-use names match the original's code.
// @retail 0xc2d00
void __stdcall light_connect_to_map(long light_index)
{
	s_object_marker marker;
	long absolute_index = light_index & k_record_pool_index_mask;
	s_light_datum *light = &((s_light_datum *)g_lights->data)[absolute_index];
	long const &owner_index = light->owner_index;
	word &flags = light->flags;
	s_light_settings *definition = (s_light_settings *)g_tag_instances[light->tag_index & k_tag_index_mask].bytes;
	if (!(flags & k_light_datum_lit_flag))
		return;
	if (flags & k_light_datum_placed_flag)
		segment_find_first_point_in_map(&light->frame.position, &light->frame.endpoint,
			&light->frame.map_entry_point, &light->frame.clip_distance);

	// Place attachments at their markers and effect lights at their saved offsets and axes relative to their nodes.
	// With the first-person flag, try the local player's primary weapon marker before searching for a world marker.
	// A failed world search still supplies the object's first node transform.
	word attachment_index = light->attachment_index;
	if (attachment_index != (word)NONE)
	{
		long marker_name = object_definition_attachment_marker(owner_index, attachment_index);
		bool try_first_person_marker = (definition->flags_low & k_light_in_first_person_flag) != 0;
		if (try_first_person_marker &&
			first_person_weapon_get_marker(owner_index, marker_name, &light->frame.position, &light->frame.forward, &light->frame.up))
		{
			light_offset_point(&light->frame.position, &light->frame.forward, 1.0f, &light->frame.endpoint);
		}
		else
		{
			object_find_markers(owner_index, marker_name, &marker, 1, false);
			point3f *position = &light->frame.position;
			*position = marker.matrix.position;
			light->frame.forward = marker.matrix.forward;
			light->frame.up = marker.matrix.up;
			light_offset_point(&light->frame.position, &light->frame.forward, 1.0f, &light->frame.endpoint);
		}
	}
	else
	{
		long parent_index = light->parent_index;
		if (parent_index != NONE)
		{
			s_slot_object_view *object = object_get(parent_index);
			transform4x3f *matrix = object_node_matrix(object, light->parent_node_index);
			transform4x3f_apply_point(matrix, &light->attach_position, &light->frame.position);
			matrix_transform_vector(matrix, &light->attach_forward, &light->frame.forward);
			matrix_transform_vector(matrix, &light->attach_up, &light->frame.up);
			light_offset_point(&light->frame.position, &light->frame.forward, 1.0f, &light->frame.endpoint);
		}
	}
	// Its sphere and the cluster that it is in
	light_compute_bounding_sphere(light_index);
	if (!(flags & k_light_datum_connected_flag) && light->location.cluster_index == NONE &&
		(definition->signed_flags & k_light_moves_into_free_space_flag) && light->radius > 0.0f)
	{
		// Move the center if the sphere fits, but keep the original radius.
		real fitted_radius;
		collision_fit_sphere_in_free_space(k_collision_light_sphere_mask, &light->centre, light->radius,
			light_index, NONE, &light->centre, &fitted_radius);
		light->location_point = light->centre;
	}
	s_location *location = &light->location;
	location_find_for_position(location, &light->location_point);
	if (light->location.cluster_index == NONE &&
		(!(flags & k_light_datum_enabled_flag) || (definition->signed_flags & k_light_casts_no_shadow_flag)))
	{
		if (owner_index != NONE)
			object_get_root_location(owner_index, location);
		else
		{
			long parent_index = light->parent_index;
			if (parent_index != NONE)
				object_get_root_location(parent_index, location);
			else
				location_find_for_position(location, &light->centre);
		}
	}
	bool overflow;
	cluster_partition_add(NULL, &g_light_visibility_clusters, light_index, &light->first_cluster_reference, &light->centre,
		light->radius, location, 0, NULL, &overflow);
	flags |= k_light_datum_connected_flag;
}

#include "data_array.h"

void __stdcall light_update_color_and_intensity(long light_index);

// SET_FLAG sets the bit of a flags word if value is true and clears it otherwise.
#define FLAG(bit) (1 << (bit))
#define SET_FLAG(flags, bit, value) ((value) ? ((flags) |= FLAG(bit)) : ((flags) &= ~FLAG(bit)))

// Creates a light from its scenario placement and returns its index, or NONE if creation is skipped or the pool is
// full.
// A flare-only placement or an unforced on-request placement needs a lens flare to be created.
// Only nonspherical lights reject a target more than 60 degrees off the placement axis.
// @retail 0xc0520
long __stdcall light_create_from_placement(long tag_index, long placement_index, bool force,
	s_light_placement *placement)
{
	s_light_settings const *definition = (s_light_settings const *)g_tag_instances[tag_index & k_tag_index_mask].bytes;
	long result = NONE;
	bool create = true;
	if ((definition->flags_low & k_light_is_only_a_flare_flag) ||
		(placement->creation_mode == _light_creation_only_on_request && !force))
		create = false;
	if (definition->lens_flare_index != NONE || create)
	{
		result = record_pool_allocate(g_lights);
		if (result != NONE)
		{
			s_light_datum *light = (s_light_datum *)(g_lights->data + (result & k_record_pool_index_mask) * sizeof(s_light_datum));
			real distance = 0.0f;
			light->scenario_index = placement_index;
			light->start_time = NONE;
			light->owner_index = NONE;
			light->attachment_index = NONE;
			light->parent_index = NONE;
			light->parent_node_index = NONE;
			light->function_name = 0;
			light->color_index = 0;
			light->flags = k_light_datum_enabled_flag | k_light_datum_placed_flag;
			light->tag_index = tag_index;
			light->fraction = 1.0f;
			light->scale = 1.0f;
			SET_FLAG(light->flags, _light_datum_placement_flag_bit, placement->flags_low & k_light_placement_copied_flag);
			light->first_cluster_reference = NONE;
			// Its place and its axes
			s_light_shape shape;
			light_get_shape(result, &shape);
			transform4x3f matrix;
			matrix4x3_from_euler_angles(placement->orientation[0], placement->orientation[1],
				placement->orientation[2], &matrix);
			point3f *position = &light->frame.position;
			*position = placement->position;
			vector3f *forward = &light->frame.forward;
			*forward = matrix.up;
			light->frame.up = matrix.left;
			// The direction to the target, and the point at the end of the light
			point3f const *source_point = &placement->position;
			vector3f direction;
			direction.i = placement->target.x - source_point->x;
			direction.j = placement->target.y - source_point->y;
			direction.k = placement->target.z - source_point->z;
			real length = vector3f_normalize_get_length(&direction);
			if (!(length != 0.0f))
				direction = matrix.up;
			else
			{
				if ((short)shape.kind != _light_kind_sphere && light_direction_dot_product(forward, &direction) < 0.5f)
					direction = matrix.up;
			}
			if ((short)shape.kind == _light_kind_sphere)
				distance = shape.sphere.primary_color_radius > shape.sphere.secondary_color_radius ?
					shape.sphere.primary_color_radius : shape.sphere.secondary_color_radius;
			else
				distance = light_direction_dot_product(forward, &direction) * shape.cone.far_distance;
			light_offset_point(position, &direction, distance, &light->frame.endpoint);
			if (!(definition->flags_low & (k_light_is_only_a_flare_flag | k_light_casts_no_shadow_flag)))
			{
				light_offset_point(position, &direction, k_light_placement_offset, &light->frame.position);
			}
			light_update_color_and_intensity(result);
			light->stamp = g_light_marks_storage.stamp - 1;
			light->unknown10c = NONE;
		}
	}
	return result;
}

// Two values of s_current_game.game_mode that have no name in e_game_mode, and the value of a light
// definition's game_mode_restriction that allows its attachment lights only in these two
enum
{
	k_light_game_mode_4 = 4,
	k_light_game_mode_5 = 5,
	k_light_restricted_to_modes_4_and_5 = 2
};

// Creates scenario lights. Flare-only lights always need a lens flare.
// Other lights created on request need one except in game modes 4 and 5.
// session_options_are_valid accepts both modes even though e_game_mode has no names for them.
// @retail 0xc09c0
void lights_create_from_scenario(long game_mode)
{
	s_loaded_scenario *scenario = g_scenario;
	bool force = game_mode == k_light_game_mode_5 || game_mode == k_light_game_mode_4;
	long *count = &scenario->light_placement_count;
	for (long i = 0; i < *count; ++i)
	{
		s_light_placement *placement = &g_scenario->light_placements[i];
		long palette_index = placement->palette_index;
		if (palette_index != NONE && palette_index >= 0 &&
			palette_index < g_scenario->light_palette_count)
		{
			s_placed_light_kind const *entry =
				&g_scenario->light_palette[palette_index];
			if (entry->tag_index != NONE)
				light_create_from_placement(entry->tag_index, i, force, placement);
		}
	}
}

// Updates a light's colors, intensity and radius scale and turns it on or off as needed.
// An attachment takes its blend fraction from a named object function.
// A timed effect multiplies its scale by the remaining fraction of its transition.
// Other lights use the second colors and intensity and take their blend fraction from the scale alone.
// All three use the fraction to blend the two radius scales.
// @retail 0xc0c80
void __stdcall light_update_color_and_intensity(long light_index)
{
	s_light_datum *light = &((s_light_datum *)g_lights->data)[light_index & k_record_pool_index_mask];
	s_light_settings *definition = (s_light_settings *)g_tag_instances[light->tag_index & k_tag_index_mask].bytes;
	long object_index = NONE;
	s_object_common_datum *object = NULL;
	if (light->owner_index != NONE)
	{
		object_index = light->owner_index;
		object = OBJECT_DATUM_AT(object_index);
	}
	else if (light->parent_index != NONE)
	{
		object_index = light->parent_index;
		object = OBJECT_DATUM_AT(object_index);
	}
	// The blend between the two sets of colors
	if (light->attachment_index != NONE)
	{
		color3f tint;
		color4f second_primary, first_primary, second_secondary, first_secondary;
		// The white default and the object tint use x, y and z for red, green and blue.
		tint = *(color3f *)g_color_rgb_white;
		first_primary.rgb = definition->first_primary_color;
		second_primary.rgb = definition->second_primary_color;
		second_primary.alpha = 1.0f;
		first_primary.alpha = 1.0f;
		first_secondary.rgb = definition->first_secondary_color;
		second_secondary.rgb = definition->second_secondary_color;
		second_secondary.alpha = 1.0f;
		first_secondary.alpha = 1.0f;
		real *fraction = &light->fraction;
		object_find_named_value(object_index, light->function_name, fraction);
		object_get_tint_color(object_index, light->color_index, (point3f *)&tint);
		color_interpolate_with_tint(&first_primary, &second_primary, definition->interpolation_flags,
			&light->primary_color, &tint, *fraction);
		color_interpolate_with_tint(&first_secondary, &second_secondary, definition->interpolation_flags,
			&light->secondary_color, &tint, light->fraction);
		real blend = light->fraction;
		light->intensity = (1.0f - blend) *
			definition->first_intensity + definition->second_intensity * blend;
	}
	else if (light->flags & k_light_datum_has_lifetime_flag)
	{
		real elapsed = (real)(g_game_time_globals->game_time - light->start_time);
		real duration = (real)g_game_time_globals->ticks_per_second * definition->duration;
		real fraction = curve_evaluate_transition(elapsed / duration, definition->transition);
		light->fraction = (1.0f - fraction) * light->scale;
		color_interpolate(&light->primary_color, &definition->first_primary_color,
			&definition->second_primary_color, definition->interpolation_flags, light->fraction);
		color_interpolate(&light->secondary_color, &definition->first_secondary_color,
			&definition->second_secondary_color, definition->interpolation_flags, light->fraction);
		real blend = light->fraction;
		light->intensity = (1.0f - blend) *
			definition->first_intensity + definition->second_intensity * blend;
	}
	else
	{
		light->fraction = light->scale;
		light->primary_color = definition->second_primary_color;
		light->secondary_color = definition->second_secondary_color;
		light->intensity = definition->second_intensity;
	}
	// Animate primary RGB as a vector, then dim both colors for root unit camouflage unless ignored.
	light_animation_apply(&definition->animation, light_index,
		light->fraction, &light->intensity, (vector3f *)&light->primary_color, light->texture_offsets);
	light->camouflage_fade = 0.0f;
	if (object)
	{
		s_unit_record *root = UNIT_RECORD_AT(object_get_root(object_index));
		// The definition is looked up again here to match the original's code.
		if (((1 << root->object_type) & k_object_unit_mask) && root->camouflage_strength > 0.0f &&
			!(((s_light_settings *)g_tag_instances[light->tag_index & k_tag_index_mask].bytes)->flags_low &
				k_light_ignores_camouflage_flag))
		{
			real fade = PIN(root->camouflage_strength, 0.0f, 1.0f);
			light->camouflage_fade = fade;
			real scale = 1.0f - fade;
			light->primary_color.red *= scale;
			light->primary_color.green *= scale;
			light->primary_color.blue *= scale;
			light->secondary_color.red *= scale;
			light->secondary_color.green *= scale;
			light->secondary_color.blue *= scale;
		}
	}
	// An enabled light is lit while its radius scale is positive and at least one color component is not zero.
	// A light that goes dark leaves the cluster partition.
	light->primary_color.red = PIN(light->primary_color.red, 0.0f, 1.0f);
	light->primary_color.green = PIN(light->primary_color.green, 0.0f, 1.0f);
	light->primary_color.blue = PIN(light->primary_color.blue, 0.0f, 1.0f);
	light->secondary_color.red = PIN(light->secondary_color.red, 0.0f, 1.0f);
	light->secondary_color.green = PIN(light->secondary_color.green, 0.0f, 1.0f);
	light->secondary_color.blue = PIN(light->secondary_color.blue, 0.0f, 1.0f);
	real intensity = light->intensity * k_light_intensity_multiplier;
	light->intensity = PIN(intensity, 0.0f, k_light_maximum_intensity);
	light->frame.radius_scale = (1.0f - light->fraction) * definition->first_radius_scale +
		definition->second_radius_scale * light->fraction;
	if ((light->flags & k_light_datum_enabled_flag) && light->frame.radius_scale > 0.0f &&
		(light->primary_color.red != 0.0f || light->primary_color.green != 0.0f || light->primary_color.blue != 0.0f ||
			light->secondary_color.red != 0.0f || light->secondary_color.green != 0.0f || light->secondary_color.blue != 0.0f))
	{
		if (!(light->flags & k_light_datum_lit_flag))
		{
			light->flags |= k_light_datum_lit_flag;
			if ((object_index == NONE || (!object_or_parent_hidden(object_index) && object_root_is_in_clusters(object_index))) &&
				g_object_globals && g_object_globals->structure_loaded)
				light_connect_to_map(light_index);
		}
	}
	else if (light->flags & k_light_datum_lit_flag)
	{
		if (light->flags & k_light_datum_connected_flag)
			light_remove_from_cluster_partition(light_index);
		light->flags &= ~k_light_datum_lit_flag;
	}
}

// Allocates the light pool and globals. A successful pool allocation also sets up the cluster partition.
// The globals are cut from the game state memory in line to match the original's code.
// @retail 0xbffa0
void lights_pool_create()
{
	s_record_pool *lights = data_new_inlined("lights", k_light_limit, sizeof(s_light_datum), 0, g_game_state_allocator);
	g_lights = lights;
	long size = sizeof(s_light_globals);
	byte *allocation = g_game_state_globals.base_address + g_game_state_globals.cpu_allocation_size;
	g_game_state_globals.cpu_allocation_size += size;
	crc32_add_bytes(&g_game_state_globals.allocation_size_checksum, &size, sizeof(size));
	g_light_globals = (s_light_globals *)allocation;
	g_light_globals->is_rendering_enabled = true;
	if (lights)
	{
		cluster_partition_initialize(&g_light_visibility_clusters, "light", 0);
	}
}

// Takes the lit effect lights on an object out of the cluster partition, connects them to the map,
// or does both in that order, as the two switches ask. Returns the number of all effect lights on
// the object, lit or not, even with both switches off.
// @retail 0xc1720
long __stdcall lights_reconnect_on_object(long object_index, byte remove_from_partition, byte connect)
{
	long count = 0;
	s_data_datum_iterator iterator;
	iterator.data = g_lights;
	iterator.datum_index = NONE;
	iterator.index = NONE;
	while (data_datum_iterator_next_inlined(&iterator))
	{
		if (((s_light_datum *)iterator.datum)->parent_index == object_index)
		{
			if (remove_from_partition)
				light_partition_clear(iterator.datum_index);
			if (connect)
				light_connect_to_map(iterator.datum_index);
			++count;
		}
	}
	return count;
}

// Creates the light of an attachment of an object and returns its index or NONE. The object function named by
// function_name blends its colors. color_index chooses a tint color of the object, which has no effect because
// light_update_color_and_intensity blends with a full alpha that leaves no room for it.
// A game_mode_restriction of 2 allows the light only in game modes 4 and 5, which have no name in
// e_game_mode.
// @retail 0xc0230
long __stdcall light_create_for_attachment(long tag_index, long object_index, short attachment_index, long function_name, short color_index)
{
	// Both pointers lead to the definition. Its flags are read as a byte of data to match the original's code.
	byte *data = g_tag_instances[tag_index & k_tag_index_mask].bytes;
	s_light_settings const *definition = (s_light_settings const *)data;
	long result = NONE;
	bool game_mode_allows_restricted_lights = g_current_game->game_mode == k_light_game_mode_5 ||
		g_current_game->game_mode == k_light_game_mode_4;
	bool light_is_restricted = definition->game_mode_restriction == k_light_restricted_to_modes_4_and_5;
	if ((data[(long)offsetof(s_light_settings, flags_low)] & k_light_is_only_a_flare_flag) && definition->lens_flare_index == NONE)
		goto done;
	if (!game_mode_allows_restricted_lights && light_is_restricted)
		goto done;
	result = record_pool_allocate(g_lights);
	if (result != NONE)
	{
		s_light_datum *light = (s_light_datum *)(g_lights->data + (result & k_record_pool_index_mask) * sizeof(s_light_datum));
		light->tag_index = tag_index;
		light->owner_index = object_index;
		word *flags = &light->flags;
		*flags = 0;
		light->attachment_index = attachment_index;
		light->function_name = function_name;
		light->start_time = NONE;
		light->scenario_index = NONE;
		light->color_index = color_index;
		light->parent_index = NONE;
		light->parent_node_index = (short)NONE;
		light->fraction = 1.0f;
		light->scale = 1.0f;
		// k_light_datum_enabled_flag, unless the light is only a flare
		byte flag = (byte)((~data[(long)offsetof(s_light_settings, flags_low)]) & k_light_is_only_a_flare_flag);
		*flags = (word)flag;
		light->flags &= ~(long)k_light_datum_has_lifetime_flag;
		light->first_cluster_reference = NONE;
		light_update_color_and_intensity(result);
		light->stamp = g_light_marks_storage.stamp - 1;
		light->unknown10c = NONE;
	}
done:
	return result;
}

/* The late update flag (_object_header_late_update_bit) requests an update after physics. */
#define OBJECT_UPDATES_AFTER_PHYSICS(object_index) \
	((bool)(((dword)((s_object_header_datum *)(g_object_headers->data + \
		((object_index) & k_object_pool_index_mask) * (long)sizeof(s_object_header_datum)))->flags >> \
		(long)_object_header_late_update_bit) & 1))

// Updates every light and deletes expired lights. Reconnects lights marked connected
// if their owner or effect parent has the late update flag.
// @retail 0xc1400
void lights_advance_tick()
{
	long time = g_game_time_globals->game_time;
	s_record_pool *pool = g_lights;
	long index = data_datum_index(pool, record_pool_get_next_used_index(pool, 0));
	while (index != NONE)
	{
		s_light_datum *light = (s_light_datum *)(g_lights->data + (index & k_record_pool_index_mask) * sizeof(s_light_datum));
		s_light_settings *definition = (s_light_settings *)g_tag_instances[light->tag_index & k_tag_index_mask].bytes;
		light_update_color_and_intensity(index);
		if (light->flags_low & k_light_datum_connected_flag)
		{
			bool object_flagged;
			if (light->owner_index != NONE)
				object_flagged = OBJECT_UPDATES_AFTER_PHYSICS(light->owner_index);
			else if (light->parent_index != NONE)
				object_flagged = OBJECT_UPDATES_AFTER_PHYSICS(light->parent_index);
			else
				object_flagged = false;
			if (object_flagged)
			{
				light_partition_clear(index);
				light_connect_to_map(index);
			}
		}
		if ((light->flags_low & k_light_datum_has_lifetime_flag) && (real)(time - light->start_time)
			> (real)g_game_time_globals->ticks_per_second * definition->duration)
			light_disconnect_and_release(index, true);
		index = data_datum_index(g_lights, data_find_index(g_lights, index == NONE ? 0 : (index & k_record_pool_index_mask) + 1));
	}
}

// Creates the light of an effect part, in the world or on a node of an object, and returns its index or NONE.
// The position and axes are relative to the node when attached. The scale sets the initial blend fraction.
// @retail 0xc0350
long light_create_for_effect(long tag_index, long object_index, long node_index, point3f const *position,
	vector3f const *forward, vector3f const *up, real scale)
{
	long result = record_pool_allocate(g_lights);
	if (result != NONE)
	{
		s_light_datum *light = (s_light_datum *)(g_lights->data + (result & k_record_pool_index_mask) * sizeof(s_light_datum));
		s_light_settings *definition = (s_light_settings *)g_tag_instances[tag_index & k_tag_index_mask].bytes;
		light->flags = 0;
		light->tag_index = tag_index;
		light->start_time = g_game_time_globals->game_time;
		light->function_name = 0;
		light->color_index = 0;
		light->scenario_index = NONE;
		light->owner_index = NONE;
		light->attachment_index = NONE;
		light->fraction = scale;
		light->scale = scale;
		// Only a positive duration makes the light expire.
		light->flags = k_light_datum_enabled_flag;
		if (definition->duration > 0.0f)
			light->flags = k_light_datum_enabled_flag | k_light_datum_has_lifetime_flag;
		else
			light->flags = k_light_datum_enabled_flag;
		light->first_cluster_reference = NONE;
		if (object_index == NONE)
		{
			light->frame.position = *position;
			light->frame.endpoint.x = position->x + forward->i;
			light->frame.endpoint.y = position->y + forward->j;
			light->frame.endpoint.z = position->z + forward->k;
			light->frame.forward = *forward;
			light->frame.up = *up;
			light->parent_index = NONE;
			light->parent_node_index = NONE;
		}
		else
		{
			// Keep the offset and axes so they follow the node.
			s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
			light->attach_position = *position;
			light->attach_forward = *forward;
			light->attach_up = *up;
			light->parent_index = object_index;
			light->parent_node_index = (short)node_index;
			object->object_flags |= k_object_has_effect_lights_flag;
		}
		// The first color update can connect the light to nearby clusters.
		light_update_color_and_intensity(result);
		light->stamp = g_light_marks_storage.stamp - 1;
		light->unknown10c = NONE;
	}
	return result;
}
