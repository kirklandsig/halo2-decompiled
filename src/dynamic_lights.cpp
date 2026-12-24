// @flags /O2 /arch:SSE /Gr
/* The dynamic lights: how they are made for the scenario, for object attachments and for effects, how their
   place, color and radius follow their object, which clusters of the level they reach, and the shape and the
   projections from which they are drawn. */

#include "effects.h"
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

/* the pool of lights (s_light_ab) */
s_record_pool *g_lights;
#include "light_marks_storage.h"
s_light_marks_storage g_light_marks_storage;

// Returns a fade that falls from 1 to 0 while the near side of a sphere gets farther from the camera than the
// start distance in a table. range is the length of the fade, at least 0.1.
// @retail 0xc0a50
real light_fade_by_camera_distance(point3f const *point, long index, real range, real radius, real const *table)
{
	real x = point->x - g_render_view_storage.camera.position.x;
	real y = point->y - g_render_view_storage.camera.position.y;
	real z = point->z - g_render_view_storage.camera.position.z;
	radius = (real)sqrt((z * z + x * x) + y * y) - radius - table[index];
#define LIGHT_FADE_AB (radius / (range > 0.1f ? range : 0.1f))
	return 1.0f - (LIGHT_FADE_AB < 0.0f ? 0.0f : LIGHT_FADE_AB > 1.0f ? 1.0f : LIGHT_FADE_AB);
#undef LIGHT_FADE_AB
}

struct s_light_globals
{
	bool is_switched_on;
	byte unknown01[3];
	long switch_start_time;
	bool is_rendering_enabled;
};

extern s_light_globals *g_light_globals;
real curve_evaluate_transition(real x, short curve);

__declspec(noinline) void lights_reset();

// Empties the light pool and the light partition and sets the light globals back to their start values.
// @retail 0xc0040
void lights_reset()
{
	data_make_valid_inlined(g_lights);
	g_light_globals->is_rendering_enabled = true;
	memset(g_light_visibility_clusters.cluster_first_data_references, 0xff, 512 * sizeof(long));
	data_make_valid_inlined((s_record_pool *)g_light_visibility_clusters.cluster_references);
	data_make_valid_inlined((s_record_pool *)g_light_visibility_clusters.data_references);
	g_light_globals->is_switched_on = false;
	g_light_globals->switch_start_time = 0;
}

void __stdcall light_connect_to_map(long light_index);
void __stdcall light_disconnect_and_release(long light_index, bool clear_object_flag);

// Connects to the map every light that hangs on no object.
// @retail 0xc00a0
void lights_connect_unattached()
{
	s_record_pool_iterator iterator;
	iterator.data = g_lights;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	byte *light;
	while ((light = data_iterator_next_inlined(&iterator)) != 0)
	{
		if (*(long *)(light + 0x4c) == NONE && *(long *)(light + 0x58) == NONE)
			light_connect_to_map(iterator.datum_index);
	}
}

// Deletes every light that is not an attachment of an object.
// @retail 0xc01c0
void lights_delete_except_attachments()
{
	s_record_pool_iterator iterator;
	iterator.data = g_lights;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	byte *light;
	while ((light = data_iterator_next_inlined(&iterator)) != 0)
	{
		if (*(long *)(light + 0x4c) == NONE)
			light_disconnect_and_release(iterator.datum_index, true);
	}
}

struct s_light_object_ab
{
	long tag_index;
	dword : 6;
	dword has_effect_lights : 1;
	dword : 25;
};

struct s_light_object_header_ab
{
	byte unknown00[8];
	s_light_object_ab *object;
};

// Deletes the lights that effects put on the nodes of an object that is being deleted.
// @retail 0xc1670
void __stdcall lights_on_object_deleted(long object_index)
{
	s_light_object_ab *object = ((s_light_object_header_ab *)g_object_headers->data)[object_index & 0xffff].object;
	// Kept in memory to match the original's code.
	s_light_object_ab *volatile saved_object = object;
	if (TEST_FIELD_BIT(object->has_effect_lights))
	{
		s_record_pool_iterator iterator;
		iterator.data = g_lights;
		iterator.index = NONE;
		iterator.datum_index = NONE;
		byte *light;
		while ((light = data_iterator_next_inlined(&iterator)) != 0)
		{
			if (*(long *)(light + 0x58) == object_index)
				light_disconnect_and_release(iterator.datum_index, false);
		}
	}
	saved_object->has_effect_lights = false;
}

/* The place of a light. endpoint is a point it shines toward: one unit along forward or, for a placed light,
   at the end of its reach. If a placed light is outside the map, map_entry_point is the first point inside on
   the way to endpoint, and clip_distance how far along it is. */
struct s_light_frame_ab
{
    point3f position;
    point3f endpoint;
    real clip_distance;
    point3f map_entry_point;
    vector3f forward;
    vector3f up;
    real radius;
};

/* A light. The bits of flags: 0x1 it may be lit, 0x2 it is lit, 0x4 it is a placement of the scenario, 0x8
   it is in the cluster partition, 0x10 it goes out after a time, 0x20 a bit copied from the placement.
   owner_index is the object it is an attachment of, parent_index the object that an effect put it on, with a
   place relative to the node in the attach fields. centre and radius are the sphere it reaches, and the fade
   sphere is the one for the distance fades. stamp is that of the last visibility pass that met the light. */
struct s_light_ab
{
	short salt;
	word flags;
	long tag_index;
	long scenario_index;
	long stamp;
	long first_cluster_reference;
	byte unknown14[4];
	point3f centre;
	real radius;
	point3f fade_centre;
	real fade_radius;
	point3f location_point;
	s_location location;
	long owner_index;
	long name;
	short marker_index;
	byte unknown56[2];
	long parent_index;
	short parent_node_index;
	byte unknown5e[2];
	point3f attach_position;
	vector3f attach_forward;
	vector3f attach_up;
	s_light_frame_ab frame;
	byte unknownc8[0xd4 - 0xc8];
	vector3f colour_a;
	vector3f colour_b;
	byte unknownec[0xf8 - 0xec];
	real shadow_opacity;
	real fade_fc;
	real fade;
	real secondary_color_fade;
	real shadow_filter_fade;
	byte unknown10c[4];
};

/* The sizes of a light that is not a sphere: its width at the light, its height as a part of the width, its
   angle, and its near and far distance. */
struct s_light_cone_ab
{
	real values[5];
};

/* The shape of a light. kind 0 is a sphere, 1 has parallel sides, 3 starts at a point, and 2 widens from a
   width of its own. light_shape_compute_extents fills in the part from left on; origin is the point from
   which the sides spread, origin_offset behind the light. */
struct s_light_shape_ab
{
	long kind;
	union
	{
		struct { real radius_a, radius_b; } sphere;
		s_light_cone_ab cone;
	};
	bool ready;
    byte unknown19[3];
    vector3f left;
    real origin_offset;
    point3f origin;
    union
    {
        struct { real unused, radius_a, radius_b, radius; } sphere_render;
        struct
        {
            real unused;
            vector3f direction;
            real distance;
            real slope_x, slope_y, aspect;
            real width, height;
            real near_distance, far_distance;
            real far_width, far_height;
            point3f endpoint;
        } cone_render;
    };
};

struct s_light_definition_ab
{
	dword flags;
	short kind;
	byte unknown06[0xc - 6];
	real radius_scale;
	byte unknown10[0x18 - 0x10];
	real radius_a;
	real radius_b;
	s_light_cone_ab cone;
	byte unknown34[0x7c - 0x34];
    long bitmap_index;
    byte unknown80[0x98 - 0x80];
    real minimum_radius;
    byte unknown9c[0xb8 - 0x9c];
	short fade_distance;
	short fade_colour;
	short fade_range;
};

struct s_light_placement_ab
{
	short palette_index;
	short name_index;
	byte unknown04[0x3c - 4];
	short kind;
	byte flags_and_target[0x58 - 0x3e];
	s_light_cone_ab cone;
};

// Copies the kind and sizes of a light shape from the light definition.
// @retail 0xc1930
void light_shape_from_definition(s_light_definition_ab const *definition, s_light_shape_ab *shape)
{
	memset(shape, 0, sizeof(*shape));
	shape->kind = definition->kind;
	if ((short)shape->kind == 0)
	{
		shape->sphere.radius_a = definition->radius_a;
		shape->sphere.radius_b = definition->radius_b;
	}
	else
	{
		shape->cone = definition->cone;
	}
}

// Copies the kind and sizes of a light shape from the scenario placement. The second radius of a sphere keeps
// the proportion that it has in the definition.
// @retail 0xc1980
void light_shape_from_placement(s_light_placement_ab const *placement, s_light_definition_ab const *definition, s_light_shape_ab *shape)
{
	memset(shape, 0, sizeof(*shape));
	shape->kind = placement->kind;
	if ((short)shape->kind == 0)
	{
		shape->sphere.radius_a = placement->cone.values[4];
		shape->sphere.radius_b = placement->cone.values[4];
		if (definition->radius_b != 0.0f)
			shape->sphere.radius_b *= definition->radius_b / definition->radius_a;
	}
	else
	{
		shape->cone.values[0] = placement->cone.values[0];
		shape->cone.values[1] = placement->cone.values[1];
		shape->cone.values[2] = placement->cone.values[2];
		shape->cone.values[3] = placement->cone.values[3];
		shape->cone.values[4] = placement->cone.values[4];
	}
}

// Returns how far the light switch that scripts set (hs_lights_set_switch) is on, from 0 to 1. A change takes
// one second.
// @retail 0xc18e0
real light_switch_get_fraction()
{
	s_light_globals *globals = g_light_globals;
	real time = (g_game_time_globals->game_time - globals->switch_start_time) * g_game_time_globals->rate;
	if (!(1.0f > time))
		time = 1.0f;
	real result = curve_evaluate_transition(time, 5);
	if (!globals->is_switched_on)
		result = 1.0f - result;
	return result;
}

__declspec(noinline) bool light_mark_visited(long index);

// Marks a light as met in the current visibility pass and tells whether this was the first time.
// @retail 0xc3110
bool light_mark_visited(long index)
{
	s_light_ab *light = (s_light_ab *)g_lights->data + (index & 0xffff);
	if (light->stamp != g_light_marks_storage.stamp)
	{
		light->stamp = g_light_marks_storage.stamp;
		return true;
	}
	return false;
}

static inline real light_colour_magnitude_squared(vector3f const *colour)
{
	return colour->i * colour->i + colour->j * colour->j + colour->k * colour->k;
}

// Tells whether a light is lit, has a size, is not faded out and has a color bright enough to draw.
// @retail 0xc3140
bool light_is_bright_enough(long index)
{
	s_light_ab *light = (s_light_ab *)g_lights->data + (index & 0xffff);
	bool result = false;
	if (light->flags & 2)
	{
		result = light->radius > 0.0001f && light->fade > 0.0001f;
		result &= light_colour_magnitude_squared(&light->colour_a) > 0.05f ||
			light_colour_magnitude_squared(&light->colour_b) > 0.05f;
	}
	return result;
}

struct s_light_scenario_ab
{
	byte unknown00[0xec];
	s_light_placement_ab *lights;
};

// Gets the shape of a light from its scenario placement if that overrides it, else from its definition. A
// light of kind 1 has no angle and one of kind 3 no width of its own.
// @retail 0xc19f0
void light_get_shape(long light_index, s_light_shape_ab *shape)
{
	s_light_ab *light = &((s_light_ab *)g_lights->data)[light_index & 0xffff];
	s_light_definition_ab *definition = (s_light_definition_ab *)g_tag_instances[light->tag_index & 0xffff].bytes;
    s_light_placement_ab *placement;
    bool from_definition = true;
    if (light->scenario_index != NONE)
    {
        placement = &((s_light_scenario_ab *)g_scenario)->lights[light->scenario_index];
        if (placement->flags_and_target[0] & 1)
            from_definition = false;
    }
    if (from_definition)
        light_shape_from_definition(definition, shape);
    else
        light_shape_from_placement(placement, definition, shape);
	switch (shape->kind)
	{
	case 1: shape->cone.values[2] = 0.0f; break;
	case 3: shape->cone.values[0] = 0.0f; break;
	}
}

// Finds the light whose scenario placement has the given name index, or NONE.
// @retail 0xc38e0
long light_find_by_scenario_name(short name_index)
{
	long result = NONE;
	if (name_index >= 0 && name_index < 0x280)
	{
		s_record_pool *array = g_lights;
		s_light_scenario_ab *scenario = (s_light_scenario_ab *)g_scenario;
		s_record_pool_iterator iterator;
		iterator.data = array;
		iterator.index = NONE;
		iterator.datum_index = NONE;
		s_light_ab *light;
		while ((light = (s_light_ab *)data_iterator_next_calling(&iterator)) != 0)
		{
			if (light->scenario_index != NONE && scenario->lights[light->scenario_index].name_index == name_index)
			{
				result = iterator.datum_index;
				break;
			}
		}
	}
	return result;
}

/* the distances from the camera at which the fades of a light start, by the setting in its definition */
extern real const g_light_distance_fade_start_table[] = { 20.0f, 15.0f, 10.0f, 5.0f, 0.0f };
extern real const g_light_color_fade_start_table[] = { 15.0f, 10.0f, 7.0f, 3.0f, 0.0f };
extern real const g_light_radius_fade_start_table[] = { 2.5f, 2.0f, 1.5f, 1.0f, 0.5f };
extern real const g_light_range_fade_start_table[] = { 2.5f, 2.0f, 1.5f, 1.0f, 0.5f };
extern real const g_light_half_radius_fade_table[] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };

static __forceinline real light_distance_fade_ab(s_light_ab *light, long index, real range, real const *table)
{
    return light_fade_by_camera_distance(&light->fade_centre, index, range, light->fade_radius, table);
}

// Works out the five fades of a light from the distance of its fade sphere to the camera. The shadow is never
// stronger than the light, and the second color never stronger than the shadow.
// @retail 0xc12d0
void light_update_distance_fades(long light_index)
{
    s_light_ab *light = &((s_light_ab *)g_lights->data)[light_index & 0xffff];
    s_light_definition_ab volatile *definition = (s_light_definition_ab *)g_tag_instances[light->tag_index & 0xffff].bytes;
    light->fade = light_distance_fade_ab(light, definition->fade_distance, 10.0f, g_light_distance_fade_start_table);
    light->shadow_opacity = light_distance_fade_ab(light, definition->fade_colour, 5.0f, g_light_color_fade_start_table);
    light->fade_fc = light_distance_fade_ab(light, definition->fade_colour, light->fade_radius, g_light_radius_fade_start_table);
    light->secondary_color_fade = light_distance_fade_ab(light, definition->fade_range, 1.0f, g_light_range_fade_start_table);
    light->shadow_filter_fade = light_distance_fade_ab(light, 0, light->fade_radius * 0.5f, g_light_half_radius_fade_table);
    if (light->shadow_opacity > light->fade) light->shadow_opacity = light->fade;
    if (light->shadow_opacity < light->secondary_color_fade) light->secondary_color_fade = light->shadow_opacity;
}

bool light_allowed_in_view_mode(long index);

// Collects the lights that show only in first person (bit 0x20 of the definition) and need no place in the
// map (bit 0x40000), and returns their number. Without an object it finds none.
// @retail 0xc3950
long lights_collect_first_person(long object_index, long *indices, long maximum)
{
    long count = 0;
    if (object_index != NONE)
    {
        s_record_pool_iterator iterator;
        iterator.data = g_lights;
        iterator.index = NONE;
        iterator.datum_index = NONE;
        while (data_iterator_next_inlined(&iterator))
        {
            long index = iterator.datum_index;
            s_light_ab *light = &((s_light_ab *)iterator.data->data)[index & 0xffff];
            if (light->tag_index != NONE)
            {
                s_light_definition_ab *definition = (s_light_definition_ab *)g_tag_instances[light->tag_index & 0xffff].bytes;
                if (light_allowed_in_view_mode(index) && (definition->flags & 0x20) && (definition->flags & 0x40000) && count < maximum)
                    indices[count++] = index;
            }
        }
    }
    return count;
}

struct s_bsp3d;
extern s_bsp3d *g_structure_bsp3d;
long bsp3d_find_leaf(s_bsp3d *bsp, long index, point3f *point);
real vector3f_normalize_get_length(vector3f *vector);

static __forceinline void light_offset_point(point3f const *point, vector3f const *vector, real scale, point3f *result)
{
    result->x = point->x + vector->i * scale;
    result->y = point->y + vector->j * scale;
    result->z = point->z + vector->k * scale;
}

/* Scales v to unit length and returns its old length, or 0 for a vector too short to normalize. */
static inline real light_segment_normalize_direction(vector3f *v)
{
    real m = (real)sqrt(v->k * v->k + v->j * v->j + v->i * v->i);
    if (!(fabs(m) < 0.0001f))
    {
        real inverse = 1.0f / m;
        v->i = inverse * v->i;
        v->j = inverse * v->j;
        v->k = inverse * v->k;
        return m;
    }
    return 0.f;
}

/* Steps along the segment from start to end until a point lies in a cluster of the level, and gets that point
   and its distance from start. The steps double from 0.001 up to 0.1. */
// @retail 0xc0840
bool segment_find_first_point_in_map(point3f const *start, point3f const *end, point3f *out, real *distance)
{
    bool result = false;
    real travelled = 0.0f;
    real step = 0.001f;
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
                long leaf = bsp3d_find_leaf(bsp, 0, &point);
                short cluster = leaf != NONE ? *(short *)(*(byte **)((byte *)g_loaded_level_section + 0x30) + leaf * 8) : NONE;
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
            step = next > 0.1f ? 0.1f : next;
        }
    }
    return result;
}

struct s_tag_data;
real tag_function_evaluate_fraction(void const *function, real input, real range);
real tag_function_evaluate(s_tag_data const *function, real input, real range);
dword tag_function_get_packed_color(s_tag_data const *function, real input);

struct s_light_animation_ab
{
    dword flags;
    long intensity_count;
    byte *intensity;
    long colour_count;
    byte *colour;
    long pair_count;
    byte *pair;
};

#pragma inline_depth(0)
// Applies the animation functions of a light definition to its intensity, its color and a pair of values.
// The time is the same for all lights with bit 0x1 of the flags; without it each light is ahead by its own
// part of a minute, so that lights of one definition do not run together.
// @retail 0xc0b00
void light_animation_apply(s_light_animation_ab const *animation, long seed, real range, real *intensity, vector3f *colour, real *pair)
{
    real time;
    if (animation->flags & 1)
        time = g_game_time_globals->game_time * g_game_time_globals->rate;
    else
        time = (((seed * 0x1387) & 0x7fffffff) % (60 * g_game_time_globals->ticks_per_second) + g_game_time_globals->game_time) * g_game_time_globals->rate;
    if (animation->intensity_count > 0)
    {
        byte *function = animation->intensity;
        real value = tag_function_evaluate_fraction(function, time, range);
        byte *data = *(byte **)(function + 4);
        if (!(data[1] & 0xf0))
        {
            real low = *(real *)(data + 4);
            real high = *(real *)(data + 8);
            if (0.0f > value) value = 0.0f;
            else if (value > 1.0f) value = 1.0f;
            value = low + (high - low) * value;
        }
        *intensity *= value;
    }
    if (animation->colour_count > 0)
    {
        s_tag_data *function = (s_tag_data *)animation->colour;
        dword value = tag_function_get_packed_color(function, tag_function_evaluate_fraction(function, time, range));
        colour->i = (real)(((value >> 16) & 0xff) * colour->i * (1.0f / 255.0f));
        colour->j = (real)(((value >> 8) & 0xff) * colour->j * (1.0f / 255.0f));
        colour->k = (real)((value & 0xff) * colour->k * (1.0f / 255.0f));
    }
    if (animation->pair_count > 0)
    {
        byte *function = animation->pair;
        pair[0] = tag_function_evaluate((s_tag_data *)function, time, range);
        pair[1] = tag_function_evaluate((s_tag_data *)(function + 8), time, range);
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
        s_light_ab *light = &((s_light_ab *)array->data)[index & 0xffff];
        if (light->flags & 2)
            light_update_distance_fades(index);
        index = data_datum_index(array, data_find_index(array, index == NONE ? 0 : (index & 0xffff) + 1));
    }
}

extern point2f *g_real_math_zero_vector2d;

static inline real light_direction_dot_product(vector3f const *a, vector3f const *b)
{
    return a->k * b->k + a->j * b->j + a->i * b->i;
}

/* The cross product of first and second. The parameters are in the other order. */
static inline void light_shape_compute_left(vector3f const *second, vector3f const *first, vector3f *result)
{
    real k = first->i * second->j - first->j * second->i;
    real j = first->k * second->i - first->i * second->k;
    real i = first->j * second->k - first->k * second->j;
    result->i = i;
    result->j = j;
    result->k = k;
}

static inline void light_cone_compute_far_size(point2f const *point, vector2f const *vector, real scale, point2f *result)
{
    result->x = vector->i * scale + point->x;
    result->y = vector->j * scale + point->y;
}

static inline void light_scale_sphere_radius(real value, s_light_frame_ab const *frame, real *result)
{
    *result = value * frame->radius;
}

// Works out the origin, direction, slopes and near and far sizes of a light shape from the frame of the
// light. The bitmap of the definition, if it has one, changes the height by its own proportions.
// @retail 0xc1a80
void light_shape_compute_extents(s_light_frame_ab const *frame, s_light_shape_ab *shape, s_light_definition_ab const *definition)
{
    struct s_render_cone
        {
            real unused;
            vector3f direction;
            real distance;
            vector2f slope;
            real aspect;
            point2f size;
            real near_distance, far_distance;
            point2f far_size;
            point3f endpoint;
        };
    s_render_cone *cone = 0;

    if ((short)shape->kind == 0)
    {
        light_scale_sphere_radius(shape->sphere.radius_a, frame, &shape->sphere_render.radius_a);
        light_scale_sphere_radius(shape->sphere.radius_b, frame, &shape->sphere_render.radius_b);
        shape->sphere_render.radius = shape->sphere_render.radius_a > shape->sphere_render.radius_b ? shape->sphere_render.radius_a : shape->sphere_render.radius_b;
    }
    else
    {
        cone = (s_render_cone *)&shape->cone_render;
        vector3f *direction = &cone->direction;
        vector3d_from_points3d(&frame->position, &frame->endpoint, &cone->direction);
        cone->distance = light_direction_dot_product(&frame->forward, &cone->direction);
        if (fabs(cone->distance) < 0.0001f || cone->distance < 0.0f)
        {
            *direction = frame->forward;
            cone->distance = 1.0f;
        }
        real scale = 1.0f / cone->distance;
        direction->i *= scale;
        direction->j *= scale;
        direction->k *= scale;
        cone->aspect = shape->cone.values[1];
        if (definition->bitmap_index != NONE)
        {
            byte *bitmap = g_tag_instances[definition->bitmap_index & 0xffff].bytes;
            byte *image = *(byte **)(bitmap + 0x48);
            cone->aspect = (real)*(short *)(image + 6) / (real)*(short *)(image + 4) * cone->aspect;
        }
        if (shape->kind == 1)
        {
            cone->slope.i = g_real_math_zero_vector2d->x;
            cone->slope.j = g_real_math_zero_vector2d->y;
        }
        else
        {
            real slope = tanf(shape->cone.values[2] * 0.5f);
            cone->slope.i = (real)slope;
            cone->slope.j = (real)slope * cone->aspect;
        }
        cone->size.x = shape->cone.values[0];
        cone->size.y = cone->aspect * shape->cone.values[0];
        cone->far_distance = shape->cone.values[4] * frame->radius;
        cone->near_distance = shape->cone.values[3] * frame->radius;
        light_cone_compute_far_size(&cone->size, &cone->slope, cone->far_distance, &cone->far_size);
        light_offset_point(&frame->position, direction, cone->far_distance, &cone->endpoint);
    }
    light_shape_compute_left(&frame->up, &frame->forward, &shape->left);
    point3f *origin = &shape->origin;
    shape->origin_offset = 0.0f;
    *origin = frame->position;
    if (shape->kind == 2 && cone->slope.i > 0.0001f)
    {
        shape->origin_offset = shape->cone.values[0] / cone->slope.i * 0.5f;
        real distance = 0.0f - shape->origin_offset;
        origin->x = cone->direction.i * distance + frame->position.x;
        origin->y = cone->direction.j * distance + frame->position.y;
        origin->z = cone->direction.k * distance + frame->position.z;
    }
    shape->ready = true;
}

/* in ctf_touch_return.cpp to match the original's code */
bool lights_engine_enabled(bool respect_engine);

/* Tells whether a light's shape covers anything. */
static __forceinline bool light_shape_has_extent(s_light_shape_ab const *shape)
{
    if ((short)shape->kind == 0)
        return shape->sphere_render.radius > 0.0001f;
    if (shape->cone_render.far_distance > 0.0001f &&
        shape->cone_render.far_width * shape->cone_render.far_width + shape->cone_render.far_height * shape->cone_render.far_height > 0.0001f * 0.0001f)
        return true;
    return false;
}

// Fills in the shape of a lit light for drawing, and tells whether it is enabled and covers anything.
// @retail 0xc17f0
bool light_prepare_for_render(long light_index, s_light_shape_ab *shape, bool respect_engine)
{
    bool result = false;
    s_light_ab *light = &((s_light_ab *)g_lights->data)[light_index & 0xffff];
    s_light_definition_ab *definition = (s_light_definition_ab *)g_tag_instances[light->tag_index & 0xffff].bytes;
    bool enabled = true;
    if (!(definition->flags & 0x100))
        enabled = lights_engine_enabled(respect_engine);
    if (g_light_globals->is_rendering_enabled && enabled && (light->flags & 2))
    {
        light_get_shape(light_index, shape);
        light_shape_compute_extents((s_light_frame_ab *)((byte *)light + 0x84), shape, definition);
        result = light_shape_has_extent(shape);
    }
    return result;
}

// Gets the four near and four far corners of the volume a light shines into, if the light can be drawn.
// @retail 0xc35a0
bool light_get_volume_corners(long light_index, point3f *corners)
{
    s_light_ab *light = &((s_light_ab *)g_lights->data)[light_index & 0xffff];
    s_light_frame_ab *frame = (s_light_frame_ab *)((byte *)light + 0x84);
    s_light_shape_ab shape;
    bool result = false;
    if (light_prepare_for_render(light_index, &shape, true))
    {
        long order[4];
        real far_width = (real)(shape.cone.values[4] * shape.cone_render.slope_x * 2.0f) + shape.cone_render.width;
        real far_height = shape.cone_render.aspect * far_width;
        vector3f direction = shape.cone_render.direction;
        vector3f_normalize_get_length(&direction);
        order[0] = 0; order[1] = 1; order[2] = 3; order[3] = 2;
        point3f near_centre;
        real far_y_value, far_z_value, far_x_value;
        near_centre.x = frame->position.x + direction.i * 0.0f;
        near_centre.y = frame->position.y + direction.j * 0.0f;
        near_centre.z = frame->position.z + direction.k * 0.0f;
        far_x_value = frame->position.x + direction.i * shape.cone.values[4];
        far_y_value = frame->position.y + direction.j * shape.cone.values[4];
        far_z_value = frame->position.z + direction.k * shape.cone.values[4];
        point3f far_points[4];
        point3f near_points[4];
        real height = shape.cone_render.height;
        for (long i = 0; i < 4; i++)
        {
            real x = ((order[i] & 1) ? 1.0f : -1.0f) * 0.5f;
            real y = ((order[i] & 2) ? 1.0f : -1.0f) * 0.5f;
            far_points[i].x = far_x_value;
            far_points[i].y = far_y_value;
            far_points[i].z = far_z_value;
            near_points[i].x = near_centre.x;
            near_points[i].y = near_centre.y;
            near_points[i].z = near_centre.z;
            light_offset_point(&near_points[i], &shape.left, (real)(x * shape.cone_render.width), &near_points[i]);
            light_offset_point(&far_points[i], &shape.left, (real)(x * far_width), &far_points[i]);
            light_offset_point(&near_points[i], &frame->up, (real)(y * height), &near_points[i]);
            real far_y = (real)far_height * y;
            light_offset_point(&far_points[i], &frame->up, far_y, &far_points[i]);
        }
        memcpy(corners, near_points, sizeof(near_points));
        memcpy(corners + 4, far_points, sizeof(far_points));
        result = true;
    }
    return result;
}

void bounding_sphere_from_points(point3f const *points, long count, point3f *center, real *radius);

// Sets the sphere the distance fades use: the bounding sphere, or one round the corners of the light volume.
// @retail 0xc2c50
void light_compute_fade_sphere(long light_index)
{
    s_light_ab *light = &((s_light_ab *)g_lights->data)[light_index & 0xffff];
    s_light_shape_ab shape;
    light_get_shape(light_index, &shape);
    if ((short)shape.kind == 0)
    {
        light->fade_centre = *(point3f *)((byte *)light + 0x18);
        light->fade_radius = light->radius;
    }
    else
    {
        point3f corners[8];
        if (light_get_volume_corners(light_index, corners))
            bounding_sphere_from_points(corners, 8, &light->fade_centre, &light->fade_radius);
        else
        {
            light->fade_radius = 0.0f;
            light->fade_centre = *g_real_math_origin3d;
        }
    }
}

#include "object_markers.h"

struct s_first_person_marker;
short first_person_weapon_get_markers(long weapon_index, long marker_name, s_first_person_marker *markers, short count);
bool object_is_in_first_person_view(long object_index);
long object_definition_attachment_marker(long object_index, short entry_index);
bool lens_flare_queue_for_view(long tag, bool alternate, long kind, long index, long marker_index, point3f const *position, vector3f const *direction, color3f const *color, real alpha, real amount, real scale);
void light_beam_queue_draw(long object_index, long tag_index, point3f const *position,
    vector3f const *first, vector3f const *second, real scale, real width,
    vector3f const *third);

/* set when an object has a second marker for a light; nothing reads it */
byte g_light_extra_markers_seen;

#define PIN(x, low, high) ((x) < (low) ? (low) : ((x) > (high) ? (high) : (x)))

/* Queues the lens flare of a lit light (the definition's tag at +0x94), at the marker of its object or at
   the light itself, and its light beam (+0xa0), both weaker by the camouflage of the object (+0xc8). Only
   the first marker is used. object_index has a name of its own to match the original's code. */
// @retail 0xc3340
void __stdcall light_submit_lens_flare(long light_index, long unused)
{
    long absolute_index = light_index & 0xffff;
    byte *light = g_lights->data + absolute_index * 0x110;
    byte *definition = g_tag_instances[*(long *)(light + 4) & 0xffff].bytes;
    if (light_allowed_in_view_mode(light_index) && (light[2] & 2))
    {
        if (*(long *)(definition + 0x94) != NONE)
        {
            if (*(short *)(light + 0x54) != NONE)
            {
                byte *object = *(byte **)(g_object_headers->data + (*(long *)(light + 0x4c) & 0xffff) * 12 + 8);
                long marker_name = object_definition_attachment_marker(*(long *)(light + 0x4c), *(short *)(light + 0x54));
                s_object_marker markers[2];
                long count = 0;
                if (object[0xaa] == 2 && *(long *)(object + 0x14) != NONE)
                    count = first_person_weapon_get_markers(*(long *)(light + 0x4c), marker_name,
                        (s_first_person_marker *)markers, 1);
                if (!count)
                {
                    long object_index = *(long *)(light + 0x4c);
                    count = object_find_markers(object_index, marker_name, markers, 2, false);
                }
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
                    lens_flare_queue_for_view(*(long *)(definition + 0x94), object_is_in_first_person_view(*(long *)(light + 0x4c)), 2, absolute_index, i, &marker->matrix.position, &marker->matrix.forward, (color3f *)(light + 0xd4), 1.0f - *(real *)(light + 0xc8), *(real *)(light + 0xd0), 1.0f);
                    ++i;
                    ++marker;
                }
            }
            else
                lens_flare_queue_for_view(*(long *)(definition + 0x94), object_is_in_first_person_view(*(long *)(light + 0x4c)), 2, absolute_index, 0, (point3f *)(light + 0x84), (vector3f *)(light + 0xac), (color3f *)(light + 0xd4), 1.0f - *(real *)(light + 0xc8), *(real *)(light + 0xd0), 1.0f);
        }
        if ((light[2] & 2) && *(long *)(definition + 0xa0) != NONE)
        {
            real opacity = PIN((1.0f - *(real *)(light + 0xc8)) * *(real *)(light + 0xd0), 0.0f, 1.0f);
            light_beam_queue_draw(*(long *)(light + 0x4c), *(long *)(definition + 0xa0),
                (point3f *)(light + 0x84), (vector3f *)(light + 0xac), (vector3f *)(light + 0xb8),
                1.0f, opacity, (vector3f *)((byte *)g_color_argb_white + 4));
        }
    }
}

// Works out the sphere that holds all a light can reach, then the sphere its distance fades use. For a light
// that is not a sphere, the radius goes to the farthest corner of its far side.
// @retail 0xc28b0
void light_compute_bounding_sphere(long light_index)
{
    s_light_ab *light = &((s_light_ab *)g_lights->data)[light_index & 0xffff];
    s_light_definition_ab *definition = (s_light_definition_ab *)g_tag_instances[light->tag_index & 0xffff].bytes;
    s_light_shape_ab shape;
    light_get_shape(light_index, &shape);
    if ((short)shape.kind == 0)
    {
        real radius = (definition->flags & 2) ? shape.sphere.radius_a :
            (shape.sphere.radius_a > shape.sphere.radius_b ? shape.sphere.radius_a : shape.sphere.radius_b);
        radius *= definition->radius_scale;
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
        light_shape_compute_extents(&light->frame, &shape, definition);
        real width = shape.cone.values[4] * shape.cone_render.slope_x * 2.0f + shape.cone_render.width;
        real height = shape.cone_render.aspect * width;
        real side = dot3f(&shape.left, &shape.cone_render.direction);
        real side_sign = side >= 0.0f ? 1.0f : -1.0f;
        real up = dot3f(&shape.cone_render.direction, &light->frame.up);
        real up_sign = up >= 0.0f ? 1.0f : -1.0f;
        vector3f unit = shape.cone_render.direction;
        vector3f_normalize_get_length(&unit);
        point3f corner;
        corner.x = g_real_math_origin3d->x + unit.i * shape.cone.values[4];
        corner.y = g_real_math_origin3d->y + unit.j * shape.cone.values[4];
        corner.z = g_real_math_origin3d->z + unit.k * shape.cone.values[4];
        light_offset_point(&corner, &shape.left, side_sign * width * 0.5f, &corner);
        light_offset_point(&corner, &light->frame.up, up_sign * height * 0.5f, &corner);
        real radius = (real)(sqrt(corner.z * corner.z + corner.y * corner.y + corner.x * corner.x) * definition->radius_scale);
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
    light_compute_fade_sphere(light_index);
}

/* A projection of a light, with the layout of s_planar_camera in src/render_queue.cpp: plane is its near
   plane and depth its far distance. */
struct s_light_projection_ab
{
    bool orthogonal;
    byte unknown01[3];
    transform4x3f inverse;
    transform4x3f matrix;
    bool has_plane;
    byte unknown6d[3];
    real plane_offset;
    plane3f plane;
    bool has_far_plane, clips_far_segments;
    byte unknown86[2];
    real depth;
    bool is_valid;
    byte unknown8d[3];
    byte frustum[0x108];
    s_projection_outline outline;
};
struct s_view_frustum;
struct s_frustum_camera_view;
extern box2f *g_real_math_empty_bounds2d;
void box2f_include_points(box2f *bounds, point2f const *points, long count);
void matrix4x3_invert(transform4x3f const *in, transform4x3f *out);
bool frustum_build_from_camera(s_frustum_camera_view const *camera, long identifier, box2f const *rectangle, s_view_frustum *result);

/* Projects a direction onto the plane at distance 1 in front of a camera matrix. */
PRIVATE inline void light_projection_point_ab(transform4x3f const *matrix, vector3f const *point, point2f *result)
{
    real vi = point->i;
    real vj = point->j;
    real vk = point->k;
    if (matrix->scale != 1.0f)
    {
        real scale = 1.0f / matrix->scale;
        vi *= scale;
        vj *= scale;
        vk *= scale;
    }
    real transformed[3];
    transformed[0] = matrix->forward.k * vk + matrix->forward.j * vj + matrix->forward.i * vi;
    transformed[1] = matrix->left.k * vk + matrix->left.i * vi + matrix->left.j * vj;
    transformed[2] = matrix->up.k * vk + matrix->up.i * vi + matrix->up.j * vj;
    real scale = -1.0f / transformed[2];
    result->x = scale * transformed[0];
    result->y = scale * transformed[1];
}

/* Builds the projections of a light, each a camera matrix with the outline of its view on the plane at
   distance 1: six for a sphere, one for each face of a cube round it, and one along its direction for the
   other kinds. */
// @retail 0xc1d90
void __stdcall light_shape_build_projections(s_light_frame_ab const *frame, s_light_shape_ab const *shape, s_light_projection_ab *entries, short *count)
{
    *count = (short)shape->kind == 0 ? 6 : 1;
    for (long i = 0; i < *count; i++)
    {
        s_light_projection_ab *entry = &entries[i];
        box2f bounds = *g_real_math_empty_bounds2d;
        memset(entry, 0, sizeof(*entry));
        if ((short)shape->kind == 0)
        {
            real radius = shape->sphere_render.radius;
            real negative_radius = -radius;
            vector3f vertices[8];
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
            long faces[6][4] = {
                { 0, 1, 2, 3 }, { 0, 3, 7, 4 }, { 0, 4, 5, 1 },
                { 1, 5, 6, 2 }, { 2, 6, 7, 3 }, { 4, 7, 6, 5 }
            };
            vector3f directions[6];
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
            entry->depth = shape->sphere_render.radius;
            entry->orthogonal = false;
            entry->has_plane = false;
            transform4x3f *matrix = &entry->matrix;
            direction = &directions[i];
            vector3f_negate_ab(direction, &entry->matrix.up);
            vector3f reference = *g_real_math_forward3d;
            if (i == 1 || i == 3)
                reference = *g_real_math_left3d;
            cross3f_staged(&entry->matrix.up, &reference, &entry->matrix.left);
            vector3f *left = &entry->matrix.left;
            real z = left->k, y = left->j, x = left->i;
            real length = (real)sqrt((x * x + z * z) + y * y);
            if (!(fabs(length) < 0.0001f))
                vector3f_scale(left, 1.0f / length, left);
            cross3f_staged(&entry->matrix.left, &entry->matrix.up, &entry->matrix.forward);
            entry->matrix.position = shape->origin;
            entry->matrix.scale = 1.0f;
            s_projection_outline *outline = &entry->outline;
            vertex = &vertices[faces[i][0]];
            point2f *point = &outline->points[0];
            light_projection_point_ab(matrix, vertex, point);
            vertex = &vertices[faces[i][1]];
            point = &outline->points[1];
            light_projection_point_ab(matrix, vertex, point);
            vertex = &vertices[faces[i][2]];
            point = &outline->points[2];
            light_projection_point_ab(matrix, vertex, point);
            vertex = &vertices[faces[i][3]];
            point = &outline->points[3];
            light_projection_point_ab(matrix, vertex, point);
            outline->count = 4;
            box2f_include_points(&bounds, entry->outline.points, outline->count);
        }
        else
        {
            *count = 1;
            entry = entries;
            memset(entry, 0, sizeof(*entry));
            entry->matrix.forward = shape->left;
            entry->matrix.left = frame->up;
            vector3f_negate_ab(&frame->forward, &entry->matrix.up);
            entry->matrix.position = shape->origin;
            entry->matrix.scale = 1.0f;
            entry->orthogonal = shape->kind == 1;
            entry->has_plane = shape->origin_offset > 0.0f;
            entry->plane_offset = shape->origin_offset;
            point3f plane_point;
            light_offset_point(&entry->matrix.position, &frame->forward, entry->plane_offset, &plane_point);
            plane3f_from_normal_and_point(&entry->plane, &frame->forward, &plane_point);
            entry->depth = shape->cone_render.far_distance + shape->origin_offset;
            point2f center;
            light_projection_point_ab(&entry->matrix, &shape->cone_render.direction, &center);
            box2f *rectangle = &bounds;
            rectangle->x0 = center.x - shape->cone_render.width / shape->origin_offset * 0.5f;
            rectangle->y0 = center.y - shape->cone_render.height / shape->origin_offset * 0.5f;
            rectangle->x1 = center.x + shape->cone_render.width / shape->origin_offset * 0.5f;
            rectangle->y1 = center.y + shape->cone_render.height / shape->origin_offset * 0.5f;
            rectangle_corners(rectangle, entry->outline.points);
            entry->outline.count = 4;
        }
        entry->is_valid = true;
        entry->has_far_plane = true;
        entry->clips_far_segments = false;
        matrix4x3_invert(&entry->matrix, &entry->inverse);
        frustum_build_from_camera((s_frustum_camera_view *)entry, 0, &bounds, (s_view_frustum *)entry->frustum);
    }
}

struct s_light_delete_view
{
    short identifier;
    byte flags;
    byte unknown03[0x10 - 3];
    long first_cluster_reference;
    byte unknown14[0x58 - 0x14];
    long object_index;
    byte unknown5c[0x110 - 0x5c];
};

void cluster_partition_remove(s_cluster_partition *partition, long data_index, long *first_cluster_reference);

void __declspec(noinline) light_remove_from_cluster_partition(long light_index);

/* Takes a light out of the cluster partition. The test is whether it is lit, not whether it is in there. */
PRIVATE __forceinline void light_partition_clear(long light_index)
{
    s_light_ab *light = &((s_light_ab *)g_lights->data)[light_index & 0xffff];
    if (light->flags & 2)
    {
        cluster_partition_remove(&g_light_visibility_clusters, light_index, &light->first_cluster_reference);
        light->flags &= ~8;
    }
}

// Takes a lit light out of the cluster partition.
// @retail 0xc3220
void light_remove_from_cluster_partition(long light_index)
{
    light_partition_clear(light_index);
}

// Takes out of the cluster partition every connected light that hangs on no object.
// @retail 0xc0110
void lights_disconnect_unattached()
{
    s_record_pool_iterator iterator;
    iterator.data = g_lights;
    iterator.index = NONE;
    iterator.datum_index = NONE;
    byte *light;
    while ((light = data_iterator_next_inlined(&iterator)) != 0)
    {
        if (*(long *)(light + 0x4c) == NONE && *(long *)(light + 0x58) == NONE && (light[2] & 8))
            light_partition_clear(iterator.datum_index);
    }
}

// Disconnects and frees a light. With clear_object_flag, the object that an effect put it on keeps its mark
// for such lights (bit 0x40) only if another one is left there.
// @retail 0xc3260
void __stdcall light_disconnect_and_release(long light_index, bool clear_object_flag)
{
    s_light_delete_view *light = &((s_light_delete_view *)g_lights->data)[light_index & 0xffff];
    if (light->flags & 8)
        light_partition_clear(light_index);
    long object_index = light->object_index;
    if (object_index != NONE && clear_object_flag)
    {
        byte *object = (byte *)((s_light_object_header_ab *)g_object_headers->data)[object_index & 0xffff].object;
        bool remaining = false;
        s_record_pool_iterator iterator;
        iterator.data = g_lights;
        iterator.index = NONE;
        iterator.datum_index = NONE;
        s_light_delete_view *entry;
        while ((entry = (s_light_delete_view *)data_iterator_next_calling(&iterator)) != 0)
        {
            if (iterator.datum_index != light_index && entry->object_index == object_index)
            {
                remaining = true;
                break;
            }
        }
        dword *flags = (dword *)(object + 4);
        if (remaining)
            *flags |= 0x40;
        else
            *flags &= ~0x40;
    }
    record_pool_release(g_lights, light_index);
}

#include "object_markers.h"
#include "matrix_transform.h"
#include "slot_handler.h"
struct s_partition_location;
void cluster_partition_add(dword const *bits, s_cluster_partition *partition, long data_index,
    long *first_cluster_reference, point3f const *point, real radius, s_partition_location const *location,
    long payload_size, void const *payload, bool *overflow);
bool first_person_weapon_get_marker(long object_index, long marker_name, point3f *position, vector3f *forward, vector3f *up);
bool __stdcall collision_fit_sphere_in_free_space(long flags, point3f const *point, real radius, long a, long b, point3f *out, real *distance);
void location_find_for_position(s_location *location, point3f const *point);
point3f *transform4x3f_apply_point(transform4x3f const *matrix, point3f const *point, point3f *out);

/* Brings a lit light to the marker of its owner or to the node of its parent, works out the sphere it
   reaches and puts it into the cluster partition. With bit 0x8000 of the definition, the center of the
   sphere is first moved into free space. A light outside the map can take the location of its object, if the
   definition has bit 0x8. The references and the names used only once are there to match the original's
   code. */
// @retail 0xc2d00
void __stdcall light_connect_to_map(long light_index)
{
    s_object_marker marker;
    long absolute_index = light_index & 0xffff;
    s_light_ab *light = &((s_light_ab *)g_lights->data)[absolute_index];
    long const &owner_index = light->owner_index;
    word &flags = light->flags;
    byte *definition = g_tag_instances[light->tag_index & 0xffff].bytes;
    if (!(flags & 2))
        return;
    if (flags & 4)
        segment_find_first_point_in_map(&light->frame.position, &light->frame.endpoint, &light->frame.map_entry_point, &light->frame.clip_distance);
    word marker_index = light->marker_index;
    if (marker_index != (word)NONE)
    {
        long marker_name = object_definition_attachment_marker(owner_index, marker_index);
        bool uses_weapon_marker = (definition[0] & 0x20) != 0;
        if (uses_weapon_marker &&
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
    light_compute_bounding_sphere(light_index);
    if (!(flags & 8) && light->location.cluster_index == NONE &&
        (*(long *)definition & 0x8000) && light->radius > 0.0f)
    {
        real distance;
        collision_fit_sphere_in_free_space(0xd800001, &light->centre, light->radius, light_index, NONE, &light->centre, &distance);
        light->location_point = light->centre;
    }
    s_location *location = &light->location;
    location_find_for_position(location, &light->location_point);
    if (light->location.cluster_index == NONE && (!(flags & 1) || (*(long *)definition & 8)))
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
        light->radius, (s_partition_location *)location, 0, NULL, &overflow);
    flags |= 8;
}

#include "data_array.h"

void matrix4x3_from_euler_angles(real a, real b, real c, transform4x3f *out);
real vector3f_normalize_get_length(vector3f *vector);
void __stdcall light_update_color_and_intensity(long light_index);

#define FLAG(bit) (1 << (bit))
#define SET_FLAG(flags, bit, value) ((value) ? ((flags) |= FLAG(bit)) : ((flags) &= ~FLAG(bit)))

/* Creates the light of a scenario placement, with its axes from the placement's rotation and its endpoint
   toward the placement's target. A light that is not a sphere does not follow a target more than 60 degrees
   off its axis. Returns NONE if the pool is full or the light is not wanted: with bit 0x1 of the definition,
   or with the value 3 at +0x40 of the placement unless force is set. A light with a lens flare is always
   wanted. */
// @retail 0xc0520
long __stdcall light_create_from_placement(long tag_index, long placement_index, bool force,
    s_light_placement_ab *placement)
{
    byte const *source = (byte const *)placement;
    byte const *definition = g_tag_instances[tag_index & 0xffff].bytes;
    long result = NONE;
    bool create = true;
    if ((definition[0] & 1) || (*(short const *)(source + 0x40) == 3 && !force))
        create = false;
    if (*(long const *)(definition + 0x94) != NONE || create)
    {
        result = record_pool_allocate(g_lights);
        if (result != NONE)
        {
            byte *light = g_lights->data + (result & 0xffff) * 0x110;
            real distance = 0.0f;
            *(long *)(light + 8) = placement_index;
            *(long *)(light + 0x14) = NONE;
            *(long *)(light + 0x4c) = NONE;
            *(short *)(light + 0x54) = NONE;
            *(long *)(light + 0x58) = NONE;
            *(short *)(light + 0x5c) = NONE;
            *(long *)(light + 0x50) = 0;
            *(short *)(light + 0x56) = 0;
            *(word *)(light + 2) = 5;
            *(long *)(light + 4) = tag_index;
            *(real *)(light + 0xd0) = 1.0f;
            *(real *)(light + 0xcc) = 1.0f;
            SET_FLAG(*(word *)(light + 2), 5, source[0x3e] & 4);
            *(long *)(light + 0x10) = NONE;
            s_light_shape_ab shape;
            light_get_shape(result, &shape);
            transform4x3f matrix;
            matrix4x3_from_euler_angles(*(real const *)(source + 0x14), *(real const *)(source + 0x18),
                *(real const *)(source + 0x1c), &matrix);
            point3f *position = (point3f *)(light + 0x84);
            *position = *(point3f const *)(source + 8);
            vector3f *forward = (vector3f *)(light + 0xac);
            *forward = matrix.up;
            *(vector3f *)(light + 0xb8) = matrix.left;
            point3f const *source_point = (point3f const *)(source + 8);
            vector3f direction;
            direction.i = *(real const *)(source + 0x4c) - source_point->x;
            direction.j = *(real const *)(source + 0x50) - source_point->y;
            direction.k = *(real const *)(source + 0x54) - source_point->z;
            real length = vector3f_normalize_get_length(&direction);
            if (!(length != 0.0f))
                direction = matrix.up;
            else
            {
                if ((short)shape.kind != 0 && light_direction_dot_product(forward, &direction) < 0.5f)
                    direction = matrix.up;
            }
            if ((short)shape.kind == 0)
                distance = shape.sphere.radius_a > shape.sphere.radius_b ? shape.sphere.radius_a : shape.sphere.radius_b;
            else
                distance = light_direction_dot_product(forward, &direction) * shape.cone.values[4];
            light_offset_point(position, &direction, distance, (point3f *)(light + 0x90));
            if (!(definition[0] & 9))
            {
                light_offset_point(position, &direction, 0.001f, (point3f *)(light + 0x84));
            }
            light_update_color_and_intensity(result);
            *(long *)(light + 0xc) = g_light_marks_storage.stamp - 1;
            *(long *)(light + 0x10c) = NONE;
        }
    }
    return result;
}

struct s_light_palette_setup_ab
{
    byte unknown00[4];
    long tag_index;
    byte unknown08[0x20];
};

struct s_light_setup_scenario_ab
{
    byte unknown00[0xe8];
    long placement_count;
    s_light_placement_ab *placements;
    long palette_count;
    s_light_palette_setup_ab *palette;
};

// Creates a light for each light placement of the scenario that has a valid palette entry. mode is the state
// of the game options; 4 and 5 also allow the placements that light_create_from_placement makes only by
// force.
// @retail 0xc09c0
void lights_create_from_scenario(long mode)
{
    s_light_setup_scenario_ab *scenario = (s_light_setup_scenario_ab *)g_scenario;
    bool force = mode == 5 || mode == 4;
    long *count = &scenario->placement_count;
    for (long i = 0; i < *count; ++i)
    {
        s_light_placement_ab *placement = &((s_light_setup_scenario_ab *)g_scenario)->placements[i];
        long palette_index = placement->palette_index;
        if (palette_index != NONE && palette_index >= 0 &&
            palette_index < ((s_light_setup_scenario_ab *)g_scenario)->palette_count)
        {
            s_light_palette_setup_ab const *entry =
                &((s_light_setup_scenario_ab *)g_scenario)->palette[palette_index];
            if (entry->tag_index != NONE)
                light_create_from_placement(entry->tag_index, i, force, placement);
        }
    }
}

bool __stdcall object_find_named_value(long object_index, long name, real *value);
bool object_get_tint_color(long object_index, long index, point3f *out);
color3f *color_interpolate(color3f *result, color3f const *a, color3f const *b, dword flags, real t);
color3f *color_interpolate_with_tint(color4f const *a, color4f const *b, dword flags, color3f *result,
    color3f const *tint, real t);
long object_get_root(long object_index);
bool object_or_parent_hidden(long object_index);
bool object_root_is_in_clusters(long object_index);
struct s_object_list;
extern s_object_list *g_object_globals;

// Works out the color, intensity and radius of a light, and connects or disconnects it as it goes on or off.
// An attachment follows a function of its object, an effect light with a lifetime gets weaker with its age,
// and any other has its full strength. The camouflage of a unit dims its lights, unless the definition has
// bit 0x80. A light without a radius or a color is off.
// @retail 0xc0c80
void __stdcall light_update_color_and_intensity(long light_index)
{
    /* s_light_ab with the fields for its look named; fraction places it between the two looks of its
       definition */
    struct s_light_dynamic
    {
        short salt;
        word flags;
        long tag_index;
        byte unknown08[0x14 - 8];
        long start_time;
        byte unknown18[0x4c - 0x18];
        long owner;
        long name;
        short function_index, colour_index;
        long parent;
        byte unknown5c[0xc4 - 0x5c];
        real radius, fade, scale, fraction;
        color3f colour, pair_colour;
        real intensity;
        real pair[2];
        byte unknownf8[0x110 - 0xf8];
    };
    s_light_dynamic *light = &((s_light_dynamic *)g_lights->data)[light_index & 0xffff];
    byte *definition = g_tag_instances[light->tag_index & 0xffff].bytes;
    long object_index = NONE;
    byte *object = NULL;
    if (light->owner != NONE)
    {
        object_index = light->owner;
        object = *(byte **)(g_object_headers->data + (object_index & 0xffff) * 12 + 8);
    }
    else if (light->parent != NONE)
    {
        object_index = light->parent;
        object = *(byte **)(g_object_headers->data + (object_index & 0xffff) * 12 + 8);
    }
    if (light->function_index != NONE)
    {
        color3f tint;
        color4f second, first, pair_second, pair_first;
        tint = *(color3f *)g_color_rgb_white;
        *(color3f *)&first.red = *(color3f *)(definition + 0x58);
        *(color3f *)&second.red = *(color3f *)(definition + 0x64);
        second.alpha = 1.0f;
        first.alpha = 1.0f;
        *(color3f *)&pair_first.red = *(color3f *)(definition + 0x40);
        *(color3f *)&pair_second.red = *(color3f *)(definition + 0x4c);
        pair_second.alpha = 1.0f;
        pair_first.alpha = 1.0f;
        real *fraction = &light->fraction;
        object_find_named_value(object_index, light->name, fraction);
        object_get_tint_color(object_index, light->colour_index, (point3f *)&tint);
        color_interpolate_with_tint(&first, &second, *(dword *)(definition + 0x34),
            &light->colour, &tint, *fraction);
        color_interpolate_with_tint(&pair_first, &pair_second, *(dword *)(definition + 0x34),
            &light->pair_colour, &tint, light->fraction);
        real blend = light->fraction;
        light->intensity = (1.0f - blend) *
            *(real *)(definition + 0x70) + *(real *)(definition + 0x74) * blend;
    }
    else if (light->flags & 0x10)
    {
        real elapsed = (real)(g_game_time_globals->game_time - light->start_time);
        real duration = (real)g_game_time_globals->ticks_per_second * *(real *)(definition + 0xb0);
        real fraction = curve_evaluate_transition(elapsed / duration, *(short *)(definition + 0xb6));
        light->fraction = (1.0f - fraction) * light->scale;
        color_interpolate(&light->colour, (color3f *)(definition + 0x58), (color3f *)(definition + 0x64), *(dword *)(definition + 0x34), light->fraction);
        color_interpolate(&light->pair_colour, (color3f *)(definition + 0x40), (color3f *)(definition + 0x4c), *(dword *)(definition + 0x34), light->fraction);
        real blend = light->fraction;
        light->intensity = (1.0f - blend) *
            *(real *)(definition + 0x70) + *(real *)(definition + 0x74) * blend;
    }
    else
    {
        light->fraction = light->scale;
        *&light->colour = *(color3f *)(definition + 0x64);
        *&light->pair_colour = *(color3f *)(definition + 0x4c);
        light->intensity = *(real *)(definition + 0x74);
    }
    light_animation_apply((s_light_animation_ab *)(definition + 0xc0), light_index,
        light->fraction, &light->intensity, (vector3f *)&light->colour, light->pair);
    light->fade = 0.0f;
    if (object)
    {
        byte *parent = *(byte **)(g_object_headers->data + (object_get_root(object_index) & 0xffff) * 12 + 8);
        if (((1 << parent[0xaa]) & 3) && *(real *)(parent + 0x2b0) > 0.0f &&
            !(g_tag_instances[light->tag_index & 0xffff].bytes[0] & 0x80))
        {
            real fade = PIN(*(real *)(parent + 0x2b0), 0.0f, 1.0f);
            light->fade = fade;
            real scale = 1.0f - fade;
            light->colour.red *= scale;
            light->colour.green *= scale;
            light->colour.blue *= scale;
            light->pair_colour.red *= scale;
            light->pair_colour.green *= scale;
            light->pair_colour.blue *= scale;
        }
    }
    light->colour.red = PIN(light->colour.red, 0.0f, 1.0f);
    light->colour.green = PIN(light->colour.green, 0.0f, 1.0f);
    light->colour.blue = PIN(light->colour.blue, 0.0f, 1.0f);
    light->pair_colour.red = PIN(light->pair_colour.red, 0.0f, 1.0f);
    light->pair_colour.green = PIN(light->pair_colour.green, 0.0f, 1.0f);
    light->pair_colour.blue = PIN(light->pair_colour.blue, 0.0f, 1.0f);
    real intensity = light->intensity * 2.0f;
    light->intensity = PIN(intensity, 0.0f, 4.0f);
    light->radius = (1.0f - light->fraction) * *(real *)(definition + 8) +
        *(real *)(definition + 0xc) * light->fraction;
    if ((light->flags & 1) && light->radius > 0.0f &&
        (light->colour.red != 0.0f || light->colour.green != 0.0f || light->colour.blue != 0.0f ||
            light->pair_colour.red != 0.0f || light->pair_colour.green != 0.0f || light->pair_colour.blue != 0.0f))
    {
        if (!(light->flags & 2))
        {
            light->flags |= 2;
            if ((object_index == NONE || (!object_or_parent_hidden(object_index) && object_root_is_in_clusters(object_index))) &&
                g_object_globals && *(byte *)g_object_globals)
                light_connect_to_map(light_index);
        }
    }
    else if (light->flags & 2)
    {
        if (light->flags & 8) light_remove_from_cluster_partition(light_index);
        light->flags &= ~2;
    }
}

void cluster_partition_initialize(s_cluster_partition *partition, char const *name, long payload_size);

// Creates the pool of 350 lights, the light globals and the partition of lights by cluster.
// @retail 0xbffa0
void lights_pool_create()
{
    s_record_pool *lights = data_new_inlined("lights", 0x15e, 0x110, 0, g_game_state_allocator);
    g_lights = lights;
    long size = 12;
    byte *allocation = game_state_globals.base_address + game_state_globals.cpu_allocation_size;
    game_state_globals.cpu_allocation_size += size;
    crc32_add_bytes(&game_state_globals.allocation_size_checksum, &size, sizeof(size));
    g_light_globals = (s_light_globals *)allocation;
    g_light_globals->is_rendering_enabled = true;
    if (lights)
    {
        cluster_partition_initialize(&g_light_visibility_clusters, "light", 0);
    }
}

// Takes the lights that effects put on an object out of the partition, connects them again, or both, and
// returns their number.
// @retail 0xc1720
long __stdcall lights_reconnect_on_object(long object_index, byte remove_from_partition, byte update)
{
    long count = 0;
    s_data_datum_iterator iterator;
    iterator.data = g_lights;
    iterator.datum_index = NONE;
    iterator.index = NONE;
    while (data_datum_iterator_next_inlined(&iterator))
    {
        if (*(long *)(iterator.datum + 0x58) == object_index)
        {
            if (remove_from_partition)
                light_partition_clear(iterator.datum_index);
            if (update)
                light_connect_to_map(iterator.datum_index);
            ++count;
        }
    }
    return count;
}

struct s_light_flag_bits
{
    word low : 4;
    word has_lifetime : 1;
    word high : 11;
};

// Creates the light of an object attachment. node_index is the number of the attachment, name the function
// of the object that the light follows, and value the tint color of the object that it takes. Returns NONE
// if the pool is full or the light is not wanted: with bit 0x1 of the definition and no lens flare, or with
// the value 2 at +0xa4 of the definition outside the game modes 4 and 5.
// @retail 0xc0230
long __stdcall light_create_for_attachment(long tag_index, long object_index, short node_index, long name, short value)
{
    byte *definition = g_tag_instances[tag_index & 0xffff].bytes;
    long result = NONE;
    bool permitted = g_current_game_options->state == 5 || g_current_game_options->state == 4;
    bool limited = *(short *)(definition + 0xa4) == 2;
    if ((definition[0] & 1) && *(long *)(definition + 0x94) == NONE)
        goto done;
    if (!permitted && limited)
        goto done;
    result = record_pool_allocate(g_lights);
    if (result != NONE)
    {
        byte *light = g_lights->data + (result & 0xffff) * 0x110;
        *(long *)(light + 4) = tag_index;
        *(long *)(light + 0x4c) = object_index;
        word *flags = (word *)(light + 2);
        *flags = 0;
        *(short *)(light + 0x54) = node_index;
        *(long *)(light + 0x50) = name;
        *(long *)(light + 0x14) = NONE;
        *(long *)(light + 8) = NONE;
        *(short *)(light + 0x56) = value;
        *(long *)(light + 0x58) = NONE;
        *(short *)(light + 0x5c) = (short)NONE;
        *(real *)(light + 0xd0) = 1.0f;
        *(real *)(light + 0xcc) = 1.0f;
        byte flag = (byte)((~definition[0]) & 1);
        *flags = (word)flag;
        ((s_light_flag_bits *)(light + 2))->has_lifetime = 0;
        *(long *)(light + 0x10) = NONE;
        light_update_color_and_intensity(result);
        *(long *)(light + 0xc) = g_light_marks_storage.stamp - 1;
        *(long *)(light + 0x10c) = NONE;
    }
done:
    return result;
}

/* Updates every light. One in the cluster partition is taken out and connected again if its object is updated
   after the physics (bit 0x4 of the object header's flags), and one past its lifetime is deleted. */
// @retail 0xc1400
void lights_advance_tick()
{
    long time = g_game_time_globals->game_time;
    s_record_pool *pool = g_lights;
    long index = data_datum_index(pool, record_pool_get_next_used_index(pool, 0));
    while (index != NONE)
    {
        byte *light = g_lights->data + (index & 0xffff) * 0x110;
        byte *definition = g_tag_instances[*(long *)(light + 4) & 0xffff].bytes;
        light_update_color_and_intensity(index);
        if (light[2] & 8)
        {
            bool object_flagged;
            if (*(long *)(light + 0x4c) != NONE)
                object_flagged = (bool)(((dword)(g_object_headers->data + (*(long *)(light + 0x4c) & 0xffff) * 12)[2] >> 2) & 1);
            else if (*(long *)(light + 0x58) != NONE)
                object_flagged = (bool)(((dword)(g_object_headers->data + (*(long *)(light + 0x58) & 0xffff) * 12)[2] >> 2) & 1);
            else
                object_flagged = false;
            if (object_flagged)
            {
                light_partition_clear(index);
                light_connect_to_map(index);
            }
        }
        if ((light[2] & 0x10) && (real)(time - *(long *)(light + 0x14))
            > (real)*(short *)((byte *)g_game_time_globals + 2) * *(real *)(definition + 0xb0))
            light_disconnect_and_release(index, true);
        index = data_datum_index(g_lights, data_find_index(g_lights, index == NONE ? 0 : (index & 0xffff) + 1));
    }
}

// Creates the light of an effect part, in the world or on a node of an object, and returns its index or NONE.
// scale is its strength. On an object, the place is relative to the node.
// @retail 0xc0350
long light_create_for_effect(long tag_index, long object_index, long node_index, point3f const *position,
    vector3f const *forward, vector3f const *up, real scale)
{
    long result = record_pool_allocate(g_lights);
    if (result != NONE)
    {
        byte *light = g_lights->data + (result & 0xffff) * 0x110;
        byte *definition = g_tag_instances[tag_index & 0xffff].bytes;
        *(word *)(light + 2) = 0;
        *(long *)(light + 4) = tag_index;
        *(long *)(light + 0x14) = g_game_time_globals->game_time;
        *(long *)(light + 0x50) = 0;
        *(short *)(light + 0x56) = 0;
        *(long *)(light + 8) = NONE;
        *(long *)(light + 0x4c) = NONE;
        *(short *)(light + 0x54) = NONE;
        *(real *)(light + 0xd0) = scale;
        *(real *)(light + 0xcc) = scale;
        *(word *)(light + 2) = 1;
        if (*(real *)(definition + 0xb0) > 0.0f)
            *(word *)(light + 2) = 0x11;
        else
            *(word *)(light + 2) = 1;
        *(long *)(light + 0x10) = NONE;
        if (object_index == NONE)
        {
            *(point3f *)(light + 0x84) = *position;
            ((point3f *)(light + 0x90))->x = position->x + forward->i;
            ((point3f *)(light + 0x90))->y = position->y + forward->j;
            ((point3f *)(light + 0x90))->z = position->z + forward->k;
            *(vector3f *)(light + 0xac) = *forward;
            *(vector3f *)(light + 0xb8) = *up;
            *(long *)(light + 0x58) = NONE;
            *(short *)(light + 0x5c) = NONE;
        }
        else
        {
            byte *object = *(byte **)(g_object_headers->data + (object_index & 0xffff) * 12 + 8);
            *(point3f *)(light + 0x60) = *position;
            *(vector3f *)(light + 0x6c) = *forward;
            *(vector3f *)(light + 0x78) = *up;
            *(long *)(light + 0x58) = object_index;
            *(short *)(light + 0x5c) = (short)node_index;
            *(dword *)(object + 4) |= 0x40;
        }
        light_update_color_and_intensity(result);
        *(long *)(light + 0xc) = g_light_marks_storage.stamp - 1;
        *(long *)(light + 0x10c) = NONE;
    }
    return result;
}
