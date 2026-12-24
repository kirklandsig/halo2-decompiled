// @flags /O2 /arch:SSE /Gr
/* Sets the order of the passes that draw a view, including lights, object shadows, sky, weather,
   lens flares, small placed models and the screen transition. Helpers choose detail levels and fades
   and unpack colors, directions and vertex formats. */

#include "filter_storage.h"
#include "placement_table.h"
#include "render_state_cache.h"
#include "timed_effect.h"
#include "material_records_storage.h"
#include "render_source_storage.h"
#include "visibility_storage.h"
#include "camera_storage.h"
#include "frame_storage.h"
#include "reset_storage.h"
#include "flags_storage.h"
#include "filter_buffer_storage.h"
#include "light_visibility_storage.h"
#include "light_definition_storage.h"
#include "light_frame_storage.h"
#include "orientations_storage.h"
#include "projection_storage.h"
#include "view_context_storage.h"

#include "base_definitions.h"
#include "globals.h"
#include "depth_groups_storage.h"
#include <string.h>
#include <math.h>
#include <xtl.h>
#include "crc.h"
#include "visibility_slot.h"
#include "geometry_cache.h"
#include "render_pass_states.h"
#include "normalize3d.h"
#include "vector_products.h"
#include "axis_rotation.h"
#include "sound_playback.h"
#include "shader_external_vector.h"
#include "bit_vector.h"
#include "object_tag_definitions.h"
bool __stdcall unit_get_function_value(long unit_index, long name, real *value, bool *active);

matrix3x3 g_camera_tumbling_axes = {
    { 1.0f, 0.0f, 0.0f },
    { 0.0f, 1.0f, 0.0f },
    { 0.0f, 0.0f, 1.0f }
};

/* Builds the rotation used to tumble the camera axes. The caller supplies a unit axis and the
   sine and cosine of the angle in radians. */
PRIVATE inline void rotation_matrix_from_axis(matrix3x3 *matrix, vector3f const *axis, real sine, real cosine)
{
    vector3f axis_squares;
    axis_squares.i = axis->i;
    axis_squares.j = axis->j;
    axis_squares.k = axis->k;
    axis_squares.i *= axis_squares.i;
    axis_squares.j *= axis_squares.j;
    axis_squares.k *= axis_squares.k;
    vector3f sine_axis;
    sine_axis.i = axis->i * sine;
    sine_axis.j = axis->j * sine;
    sine_axis.k = axis->k * sine;
    matrix->forward.i = (1.0f - axis_squares.i) * cosine + axis_squares.i;
    matrix->forward.j = (1.0f - cosine) * axis->j * axis->i;
    matrix->left.i = matrix->forward.j - sine_axis.k;
    matrix->forward.j += sine_axis.k;
    matrix->left.j = (1.0f - axis_squares.j) * cosine + axis_squares.j;
    matrix->forward.k = (1.0f - cosine) * axis->k * axis->i;
    matrix->up.i = matrix->forward.k + sine_axis.j;
    matrix->forward.k -= sine_axis.j;
    matrix->up.k = (1.0f - axis_squares.k) * cosine + axis_squares.k;
    matrix->left.k = 1.0f - cosine;
    matrix->left.k *= axis->k;
    matrix->left.k *= axis->j;
    matrix->up.j = matrix->left.k - sine_axis.i;
    matrix->left.k += sine_axis.i;
}

PRIVATE inline void rotation_from_axis(transform4x3f *matrix, vector3f const *axis, real sine, real cosine)
{
    matrix->scale = 1.0f;
    rotation_matrix_from_axis(&matrix->rotation, axis, sine, cosine);
    matrix->position.z = 0.0f;
    matrix->position.y = 0.0f;
    matrix->position.x = 0.0f;
}

/* Saves the input components so the camera can rotate each axis in place. */
PRIVATE inline void rotate_axis_vector(transform4x3f const *matrix, vector3f const *vector, vector3f *result)
{
    real x = vector->i;
    real y = vector->j;
    real z = vector->k;
    real i = matrix->up.i * z;
    i += matrix->left.i * y;
    i += matrix->forward.i * x;
    result->i = i;
    real j = matrix->up.j * z;
    j += matrix->left.j * y;
    j += matrix->forward.j * x;
    result->j = j;
    real k = matrix->up.k * z;
    k += matrix->left.k * y;
    k += matrix->forward.k * x;
    result->k = k;
}

/* Turns g_camera_tumbling_axes about the camera's forward axis by 0.5 radians and about its up axis by 0.3
   radians for each unit of step, which is the elapsed time in seconds. */
// @retail 0x39e50
void __stdcall camera_tumbling_axes_update(real step)
{
    transform4x3f first, second;
    real forward_angle = step * 0.5f;
    real up_angle = step * 0.3f;
    real forward_sine = sin(forward_angle);
    real forward_cosine = cos(forward_angle);
    real up_sine = sin(up_angle);
    real up_cosine = cos(up_angle);
    rotation_from_axis(&first, &g_frame_storage.camera.forward, forward_sine, forward_cosine);
    rotation_from_axis(&second, &g_frame_storage.camera.up, up_sine, up_cosine);
    rotate_axis_vector(&first, &g_camera_tumbling_axes.forward, &g_camera_tumbling_axes.forward);
    rotate_axis_vector(&first, &g_camera_tumbling_axes.left, &g_camera_tumbling_axes.left);
    rotate_axis_vector(&first, &g_camera_tumbling_axes.up, &g_camera_tumbling_axes.up);
    rotate_axis_vector(&second, &g_camera_tumbling_axes.forward, &g_camera_tumbling_axes.forward);
    rotate_axis_vector(&second, &g_camera_tumbling_axes.left, &g_camera_tumbling_axes.left);
    rotate_axis_vector(&second, &g_camera_tumbling_axes.up, &g_camera_tumbling_axes.up);
}

struct s_view_frustum;
struct s_frustum_camera_view;
bool frustum_build_from_camera(s_frustum_camera_view const *camera, long identifier, box2f const *rectangle, s_view_frustum *result);
void matrix4x3_invert(transform4x3f const *in, transform4x3f *out);
real vector3f_normalize_get_length(vector3f *vector);

void weather_fog_layers_initialize(byte *state);
bool weather_particles_initialize(byte *state);

struct s_motion_state_groups
{
	long count;
	byte *entries;
	long large_count;
	byte *large_entries;
};

// Resets every set of fog layers and every particle volume of one weather definition.
// @retail 0x39880
inline void weather_definition_initialize(s_motion_state_groups *state)
{
    long i = 0;
    if (state->large_count > 0)
    {
        long offset = 0;
        do
        {
            weather_fog_layers_initialize(state->large_entries + offset);
            ++i;
            offset += 0x3a8;
        } while (i < state->large_count);
    }
    i = 0;
    if (state->count > 0)
    {
        long offset = 0;
        do
        {
            weather_particles_initialize(state->entries + offset);
            ++i;
            offset += 0x8c;
        } while (i < state->count);
    }
}

real g_render_detail_scale = 0.85f;

struct s_curve_function_data
{
	long size;
	byte *data;
};

struct s_shader_animated_parameter
{
	real period;
	long input;
	real duration;
	s_curve_function_data function;
};

real tag_function_evaluate_fraction(void const *function, real input, real range);

PRIVATE __forceinline real curve_endpoint(s_curve_function_data const *curve, real input)
{
	real result = tag_function_evaluate_fraction(curve, input, 0.0f);
	byte *data = curve->data;
	if (!(data[1] & 0xf0))
	{
		real lower = *(real *)(data + 4);
		real upper = *(real *)(data + 8);
		real clamped = 0.0f > result ? 0.0f : result > 1.0f ? 1.0f : result;
		return (upper - lower) * clamped + lower;
	}
	return result;
}

// Gets each scroll speed from the change across its curve divided by its duration, using 1 for a zero
// duration. Missing curves give zero speed. The result is false if both are missing.
// @retail 0x355e0
bool shader_get_scroll_speeds(long tag, long index, real *first, real *second)
{
	long count = 0;
	byte *definition = *(byte **)(g_tag_instances[tag & 0xffff].bytes + 0x24);
	*first = 0.0f;
	*second = 0.0f;
	long selection = (*(short **)(definition + 0x60))[index * 2 + 1];
		if (selection != NONE)
	{
		word const *range = *(word **)(definition + 0x50) + selection;
		short const *entry = *(short **)(definition + 0x48) + (*range & 0x1ff) * 2;
		for (long i = 0; i < (*range >> 9); entry += 2, ++i)
		{
			if (entry[1] == 4 || entry[1] == 5)
			{
				s_shader_animated_parameter const *curve = *(s_shader_animated_parameter **)(definition + 0x40) + entry[0];
				real duration = 1.0f;
				if (curve->duration != 0.0f) duration = curve->duration;
				s_curve_function_data const *function = &curve->function;
				real initial = curve_endpoint(function, 0.0f);
				real final = curve_endpoint(function, 1.0f);
				real slope = (final - initial) / duration;
				switch (entry[1])
				{
				case 4: *first = slope; break;
				case 5: *second = slope; break;
				}
				++count;
			}
		}
	}
	return count > 0;
}

struct s_placement_tint_settings
{
	byte unknown00[0x14];
	dword first;
	dword second;
	real color_amount;
	real light_amount;
};

color3f *unpack_color3f(dword pixel, color3f *color);

struct s_fade_record
{
	long state;
	real current;
	real target;
	long next_state;
	real rate;
	dword marker;
};

extern s_fade_record *g_weather_fade_record;
extern long g_weather_stopped, g_weather_fade_mode;
extern real g_weather_fade_current, g_weather_fade_target, g_weather_fade_rate;

// Mode 1 starts the weather and raises its strength to the target. Mode 2 fades it to zero and stops it.
// Mode 3 follows the signed rate to the target and stops the weather if it fades down to zero.
// The game state record is read only if marked 0xdeadbeef and updated whenever it exists.
// @retail 0x398d0
inline void weather_fade_update(real seconds)
{
	real const *time_reference = &seconds;
	/* Written this way to match the original's code. */
	(void)g_weather_fade_mode;
	(void)g_weather_fade_current;
	(void)g_weather_fade_rate;
	(void)g_weather_fade_target;
	s_fade_record *record = g_weather_fade_record;
	if (record && record->marker == 0xdeadbeef)
	{
		g_weather_stopped = record->state;
		g_weather_fade_current = record->current;
		g_weather_fade_target = record->target;
		g_weather_fade_mode = record->next_state;
		g_weather_fade_rate = record->rate;
	}
	if (g_weather_fade_mode)
	switch (g_weather_fade_mode)
	{
	case 1:
		g_weather_fade_current += g_weather_fade_rate * *time_reference;
		if (g_weather_fade_current >= g_weather_fade_target)
		{
			g_weather_fade_current = g_weather_fade_target;
			g_weather_fade_mode = 0;
		}
		g_weather_stopped = 0;
		break;
	case 2:
		g_weather_fade_current += g_weather_fade_rate * *time_reference;
		if (g_weather_fade_current <= 0.0f)
		{
			g_weather_fade_current = 0.0f;
			g_weather_fade_mode = 0;
			g_weather_stopped = 1;
		}
		break;
	case 3:
		g_weather_fade_current += g_weather_fade_rate * *time_reference;
		if (g_weather_fade_rate > 0.0f && g_weather_fade_current >= g_weather_fade_target)
		{
			g_weather_fade_current = g_weather_fade_target;
			g_weather_fade_mode = 0;
		}
		else if (g_weather_fade_rate < 0.0f && g_weather_fade_current <= g_weather_fade_target)
		{
			g_weather_fade_current = g_weather_fade_target;
			g_weather_fade_mode = 0;
			if (g_weather_fade_target == 0.0f)
				g_weather_stopped = 1;
		}
		break;
	}
	if (record)
	{
		record->state = g_weather_stopped;
		record->current = g_weather_fade_current;
		record->target = g_weather_fade_target;
		record->next_state = g_weather_fade_mode;
		record->rate = g_weather_fade_rate;
		record->marker = 0xdeadbeef;
	}
}

// Tints an instance's color by a step, 0 to 7, between the two setting colors, and fades its light
// toward gray.
// @retail 0x4ca40
void placement_apply_tint(s_placement_tint_settings const *settings, long step, color3f *light, color3f *color)
{
	real blend = step * (1.0f / 7.0f);
	real amount = settings->color_amount < 0.0f ? 0.0f : settings->color_amount > 1.0f ? 1.0f : settings->color_amount;
	real light_amount = settings->light_amount < 0.0f ? 0.0f : settings->light_amount > 1.0f ? 1.0f : settings->light_amount;
	color3f first, second;
	unpack_color3f(settings->first, &first);
	unpack_color3f(settings->second, &second);
	color3f mixed;
	mixed.red = (1.0f - blend) * first.red + second.red * blend;
	mixed.green = (1.0f - blend) * first.green + second.green * blend;
	mixed.blue = (1.0f - blend) * first.blue + second.blue * blend;
	color->red = (color->red * amount + (1.0f - amount)) * mixed.red;
	color->green = (color->green * amount + (1.0f - amount)) * mixed.green;
	color->blue = (color->blue * amount + (1.0f - amount)) * mixed.blue;
	light->red = light->red * light_amount + (1.0f - light_amount) * 0.5f;
	light->green = light->green * light_amount + (1.0f - light_amount) * 0.5f;
	light->blue = light->blue * light_amount + (1.0f - light_amount) * 0.5f;
}

// Unpacks an instance's light and color and applies the settings' tint to them.
// @retail 0x4ca00
void placement_get_instance_colors(s_placement_tint_settings const *settings, byte const *data, color3f *light, color3f *color)
{
	s_placement_tint_settings const *const *settings_reference = &settings;
	unpack_color3f(*(dword const *)(data + 0xc), light);
	unpack_color3f(*(dword const *)(data + 8), color);
	placement_apply_tint(*settings_reference, (*(dword const *)data >> 13) & 7, light, color);
}

struct s_lens_flare_record
{
	long tag;
	point3f position;
	byte direction[3];
	byte amount;
	dword color;
};

dword __cdecl pack_alpha_and_color3f(real alpha, color3f const *color);

PRIVATE inline byte placement_byte(real value)
{
	real clamped = 0.0f > value ? 0.0f : value > 255.0f ? 255.0f : value;
	return (byte)clamped;
}

// Packs a flare into its visibility slot. With flag 0x40 the color field holds the scale and the amount
// byte holds alpha. Otherwise the color includes alpha and the amount byte holds the flare strength.
// @retail 0x2e230
void lens_flare_record_pack(long tag, point3f const *position, vector3f const *direction,
	color3f const *color, real alpha, real amount, real scale, s_lens_flare_record *record)
{
	byte *definition = g_tag_instances[tag & 0xffff].bytes;
	record->tag = tag;
	record->position = *position;
	record->direction[0] = placement_byte((direction->i + 1.0f) * 128.0f);
	record->direction[1] = placement_byte((direction->j + 1.0f) * 128.0f);
	record->direction[2] = placement_byte((direction->k + 1.0f) * 128.0f);
	if (definition[0x28] & 0x40)
	{
		record->amount = placement_byte(alpha * 256.0f);
		record->color = *(dword *)&scale;
	}
	else
	{
		record->amount = placement_byte(amount * 256.0f);
		record->color = pack_alpha_and_color3f(alpha, color);
	}
}

// Unpacks only the requested parts of a flare. Flag 0x40 supplies white and strength 1 in place of
// stored values. Without that flag the scale defaults to 1.
// @retail 0x2e3f0
void lens_flare_record_unpack(s_lens_flare_record const *record, long *tag, point3f *position,
	vector3f *direction, color3f *color, real *alpha, real *amount, real *scale)
{
	byte *definition = g_tag_instances[record->tag & 0xffff].bytes;
	if (tag)
		*tag = record->tag;
	if (position)
		*position = record->position;
	if (direction)
	{
		direction->i = record->direction[0] * (2.0f / 255.0f) - 1.0f;
		direction->j = record->direction[1] * (2.0f / 255.0f) - 1.0f;
		direction->k = record->direction[2] * (2.0f / 255.0f) - 1.0f;
	}
	if (definition[0x28] & 0x40)
	{
		if (color)
			*color = *(color3f const *)((byte const *)g_color_argb_white + 4);
		if (alpha)
			*alpha = record->amount * (1.0f / 255.0f);
		if (amount)
			*amount = 1.0f;
		if (scale)
			*scale = *(real const *)&record->color;
	}
	else
	{
		if (color)
			unpack_color3f(record->color & 0xffffff, color);
		if (alpha)
			*alpha = (record->color >> 24) * (1.0f / 255.0f);
		if (amount)
			*amount = record->amount * (1.0f / 255.0f);
		if (scale)
			*scale = 1.0f;
	}
}
long g_render_object_detail_level_limit;
byte g_render_shadows_enabled, g_render_split_screen_active;
bool g_render_pass_before_lights_enabled, g_render_pass_after_lights_enabled, g_render_glow_pass_enabled;
byte g_render_placements_enabled;
real g_render_object_screen_size_scale, g_render_split_screen_share;

// Two to four views reduce detail and disable shadows, glow, placements and render modes 8 and 2.
// @retail 0x2c490
void render_set_split_screen_detail(long mode)
{
    bool enabled;
    real value;
    switch (mode)
    {
    case 2:
        g_render_detail_scale = 0.3f;
        g_render_split_screen_share = 0.5f;
        value = 0.8f;
        g_render_object_detail_level_limit = 3;
        enabled = false;
        g_render_split_screen_active = true;
        break;
    case 3:
        g_render_detail_scale = 0.3f;
        g_render_split_screen_share = 0.5f;
        value = 0.8f;
        g_render_object_detail_level_limit = 3;
        enabled = false;
        g_render_split_screen_active = true;
        break;
    case 4:
        g_render_detail_scale = 0.25f;
        g_render_split_screen_share = 0.25f;
        value = 0.7f;
        g_render_object_detail_level_limit = 2;
        enabled = false;
        g_render_split_screen_active = true;
        break;
    default:
        g_render_detail_scale = 0.85f;
        value = 1.0f;
        enabled = true;
        g_render_split_screen_active = false;
        g_render_split_screen_share = 1.0f;
        g_render_object_detail_level_limit = 4;
        break;
    }
    g_render_shadows_enabled = enabled;
    g_render_pass_before_lights_enabled = enabled;
    g_render_glow_pass_enabled = enabled;
    g_render_pass_after_lights_enabled = enabled;
    g_render_placements_enabled = enabled;
    g_render_object_screen_size_scale = value;
}

struct s_object;
s_object *object_try_get(long object_index, dword type_mask);

struct s_scalar_object_header
{
    byte unknown00[8];
    byte *object;
};

// Walks up from the object to the first biped and returns its fade clamped to 0 through 1, or 0 if absent.
// @retail 0x33670
real object_get_biped_transparency(long index)
{
    byte *object = (byte *)object_try_get(index, NONE);
    real result = 0.0f;
    while (object)
    {
        if (!object[0xaa])
        {
            byte *current = ((s_scalar_object_header *)g_object_headers->data)[index & 0xffff].object;
            result = *(real *)(current + 0x2b0);
            result = result < 0.0f ? 0.0f : result > 1.0f ? 1.0f : result;
            break;
        }
        long parent = *(long *)(object + 0x14);
        if (parent == NONE)
            break;
        index = parent;
        object = ((s_scalar_object_header *)g_object_headers->data)[index & 0xffff].object;
    }
    return result;
}





s_filter_storage g_filter_storage = {{0, 0, 0, {0.0f}, {-1.0f}, {0.0f}}};
struct s_transition_filter
{
	long unknown00;
	s_transition_scalar previous;
	s_transition_scalar delta;
};
s_transition_filter g_screen_transition_progress_filter;

// Ends the transition and clears both its timing and its drawing state.
// @retail 0x28950
void screen_transition_reset(void)
{
	memset(&g_filter_storage.state, 0, sizeof(g_filter_storage.state));
	memset(g_filter_buffer_storage.data, 0, sizeof(g_filter_buffer_storage.data));
}

// Starts the screen transition now. index is 0 or the address of a progress value, from 0 to 1, that the
// transition follows.
// @retail 0x28980
void screen_transition_start(long index)
{
	memset(&g_screen_transition_progress_filter, 0, sizeof(g_screen_transition_progress_filter));
	g_filter_storage.state.active = true;
	g_filter_storage.state.changed = true;
	g_filter_storage.state.index = index;
	real now;
	if (g_game_time_globals && g_game_time_globals->active)
		now = g_game_time_globals->game_time * g_game_time_globals->rate;
	else
		now = 0.0f;
	g_filter_storage.state.start.value = now;
	g_filter_storage.state.elapsed.value = 0.0f;
	g_filter_storage.state.output.value = 0.0f;
}


struct s_cluster_tag_entry
{
	dword unknown00;
	long tag;
};

struct s_cluster_tag_table
{
	byte unknown00[8];
	long count;
	s_cluster_tag_entry *entries;
};



struct s_render_model_definition;
void render_model_get_default_orientations(s_render_model_definition const *definition, rigid_transform_scaled *orientations);
void render_model_build_node_matrices(vector3f const *forward, vector3f const *up, point3f const *position,
	s_render_model_definition const *definition, transform4x3f *matrices, rigid_transform_scaled const *orientations);

/* At offset 0x20 in g_sky_render_cache, sky_model_build_nodes saves a validity flag, a count and up to
   32 node matrices for sky_model_render. */
struct s_node_matrix_cache
{
	bool valid;
	long count;
	transform4x3f matrices[32];
};
extern byte g_sky_render_cache[0x6a8];
typedef char assert_node_matrix_cache_size[0x20 + sizeof(s_node_matrix_cache) == 0x6a8 ? 1 : -1];

void render_model_draw_with_nodes(long tag, transform4x3f const *nodes);
bool __stdcall sky_transform_matrices(vector3f const *offset, transform4x3f const *matrices, transform4x3f *out, long count);
void surface_select_with_viewport(short index, short element, bool use_depth);
extern long g_render_main_target_index;

// Draws the current sky's model, with its node matrices moved into the sky's space. When the kept matrices
// belong to a model with another number of nodes, they are marked as invalid and nothing is drawn.
// @retail 0x3ede0
void sky_model_render(void)
{
	transform4x3f matrices[255];
	if (g_render_view_storage.view_context.kind && g_render_view_storage.view_context.sky_index != NONE)
	{
		long index = NONE;
		s_cluster_tag_table *table = (s_cluster_tag_table *)g_scenario;
		if ((short)g_render_view_storage.view_context.sky_index >= 0 && (short)g_render_view_storage.view_context.sky_index < table->count)
			index = table->entries[(short)g_render_view_storage.view_context.sky_index].tag;
		byte *data = 0;
		if (index != NONE) data = g_tag_instances[index & 0xffff].bytes;
		byte *definition = g_tag_instances[*(long *)(data + 4) & 0xffff].bytes;
		if (*(long *)(definition + 0x48) != (*(s_node_matrix_cache *)(g_sky_render_cache + 0x20)).count)
		{
			(*(s_node_matrix_cache *)(g_sky_render_cache + 0x20)).count = *(long *)(definition + 0x48);
			(*(s_node_matrix_cache *)(g_sky_render_cache + 0x20)).valid = false;
			return;
		}
		if ((*(s_node_matrix_cache *)(g_sky_render_cache + 0x20)).valid)
		{
			sky_transform_matrices(g_real_math_zero_vector3d, (*(s_node_matrix_cache *)(g_sky_render_cache + 0x20)).matrices, matrices, *(long *)(definition + 0x48));
			surface_select_with_viewport((short)g_render_main_target_index, 0, true);
			render_model_draw_with_nodes(*(long *)(data + 4), matrices);
		}
	}
}

// Builds the node matrices of the current sky's model in its default pose.
// @retail 0x3ea60
void sky_model_build_nodes(void)
{
	struct
	{
		long count;
		rigid_transform_scaled orientations[255];
	} scratch;
	if (g_render_view_storage.view_context.kind && g_render_view_storage.view_context.sky_index != NONE)
	{
		long index = NONE;
		s_cluster_tag_table *table = (s_cluster_tag_table *)g_scenario;
		if ((short)g_render_view_storage.view_context.sky_index >= 0 && (short)g_render_view_storage.view_context.sky_index < table->count)
			index = table->entries[(short)g_render_view_storage.view_context.sky_index].tag;
		byte *data = NULL;
		if (index != NONE)
			data = g_tag_instances[index & 0xffff].bytes;
		byte *definition = g_tag_instances[*(long *)(data + 4) & 0xffff].bytes;
		scratch.count = *(long *)(definition + 0x48);
		render_model_get_default_orientations((s_render_model_definition *)definition, scratch.orientations);
		(*(s_node_matrix_cache *)(g_sky_render_cache + 0x20)).valid = true;
		(*(s_node_matrix_cache *)(g_sky_render_cache + 0x20)).count = *(long *)(definition + 0x48);
		render_model_build_node_matrices(g_real_math_forward3d, g_real_math_up3d, g_real_math_origin3d,
			(s_render_model_definition *)definition, (*(s_node_matrix_cache *)(g_sky_render_cache + 0x20)).matrices, scratch.orientations);
	}
}

__declspec(noinline) real sky_get_scale(void);

// Gets the scale of the current sky's model, or 1 when there is none.
// @retail 0x3eb70
real sky_get_scale(void)
{
	real result = 1.0f;
	if (g_render_view_storage.view_context.kind && g_render_view_storage.view_context.sky_index != NONE)
	{
		long index = NONE;
		s_cluster_tag_table *table = (s_cluster_tag_table *)g_scenario;
		if ((short)g_render_view_storage.view_context.sky_index >= 0 && (short)g_render_view_storage.view_context.sky_index < table->count)
			index = table->entries[(short)g_render_view_storage.view_context.sky_index].tag;
		byte *data = 0;
		if (index != NONE)
			data = g_tag_instances[index & 0xffff].bytes;
		result = *(real *)(data + 0x14);
	}
	return result;
}

// Places a quad's corner, given as fractions b, inside its rectangle a (x0, x1, y0, y1) and turns the
// distance x into two depths from 0 to 16777215: out[2] in the depth buffer's scale, out[3] as a share of the
// far clip distance.
// @retail 0x350e0
void screen_quad_get_vertex_position(real const *a, real const *b, real *out, real x)
{
	real scale;
	real v;
	real w;

	out[0] = (a[1] - a[0]) * b[0] + a[0];
	out[1] = (a[3] - a[2]) * b[1] + a[2];

	scale = g_render_clip_distances.hi / (g_render_clip_distances.hi - g_render_clip_distances.lo);
	v = (scale * x - g_render_clip_distances.lo * scale) / x * 16777215.0f;
	if (0.0f > v)
		v = 0.0f;
	else if (v > 16777215.0f)
		v = 16777215.0f;
	out[2] = v;

	w = x / g_render_clip_distances.hi * 16777215.0f;
	if (0.0f > w)
		w = 0.0f;
	else if (w > 16777215.0f)
		w = 16777215.0f;
	out[3] = w;
}

// Translates the pass setting stored in a shader into the number of a render mode.
// @retail 0x35510
long render_mode_from_shader_setting(long format)
{
	switch (format)
	{
	case 0: return 1;
	case 1: return 8;
	case 2: return 7;
	case 3: return 2;
	case 4: return 15;
	case 5: return 3;
	case 12: return 5;
	case 14: return 6;
	case 6: return 12;
	case 7: return 13;
	case 18: return 14;
	case 8: return 10;
	case 9: return 11;
	case 10: return 17;
	case 11: return 16;
	case 13: return 18;
	case 16: return 19;
	case 15: return 20;
	case 17: return 21;
	default: __assume(0);
	}
}

extern byte g_light_shader_rendering;
extern byte g_light_pass_active;
void shader_inputs_mark_light_changed(void);
void shader_inputs_set_context(void *state);
bool __stdcall shader_draw_to_target(long tag, long stage, long wanted_pass, long variant,
    long target, bool copy);

// Sends the current light's constants to the vertex shader and draws the light's own shader, if any, into
// render target 13. 0x73686164 is the tag group "shad".
// @retail 0x3a550
void light_apply_shader_constants(void)
{
    shader_inputs_mark_light_changed();
    D3DDevice_SetVertexShaderConstantFast(-65, g_reset_storage.projection_constants, 9);
    if (*(long *)(g_reset_storage.shader + 0xe0) != NONE && *(long *)(g_reset_storage.shader + 0xe0) != 0 &&
        *(dword *)(g_reset_storage.shader + 0xdc) == 0x73686164)
    {
        g_light_shader_rendering = true;
        shader_inputs_set_context(0);
        shader_draw_to_target(*(long *)(g_reset_storage.shader + 0xe0), 1, NONE, 0, 13, true);
        g_light_shader_rendering = false;
    }
}

// Gives the vertex declaration code of an element format.
// @retail 0x35790
long vertex_element_get_device_type(long format)
{
	switch (format)
	{
	case 0: return 0x12;
	case 1: return 0x22;
	case 2: return 0x32;
	case 3: return 0x42;
	case 4: return 0x14;
	case 5: return 0x24;
	case 6: return 0x34;
	case 7: return 0x44;
	case 8: return 0x15;
	case 9: return 0x25;
	case 10: return 0x35;
	case 11: return 0x45;
	case 12: return 0x11;
	case 13: return 0x21;
	case 14: return 0x31;
	case 15: return 0x41;
	case 16: return 0x16;
	case 17: return 0x40;
	default: __assume(0);
	}
}

// Gives the size in bytes of an element format.
// @retail 0x35850
long vertex_element_get_size(long format)
{
	switch (format)
	{
	case 2: return 12;
	case 3: return 16;
	case 4: return 1;
	case 5: return 2;
	case 6: return 3;
	case 10: return 6;
	case 1: return 8;
	case 0: return 4;
	case 7: return 4;
	case 8: return 2;
	case 9: return 4;
	case 11: return 8;
	case 12: return 2;
	case 13: return 4;
	case 14: return 6;
	case 15: return 8;
	case 16: return 4;
	case 17: return 4;
	default: __assume(0);
	}
}

// Unpacks a vector, each component from -1 to 1, out of three 4-bit fields.
// @retail 0x4dcd0
vector3f *placement_unpack_up_vector(vector3f *out, dword packed)
{
	vector3f value;
	value.i = (packed & 15) * (1.0f / 15.0f);
	value.j = ((packed >> 4) & 15) * (1.0f / 15.0f);
	value.k = ((packed >> 8) & 15) * (1.0f / 15.0f);
	value.i = value.i * 2.0f - 1.0f;
	value.j = value.j * 2.0f - 1.0f;
	value.k = value.k * 2.0f - 1.0f;
	*out = value;
	return out;
}

// Unpacks a vector, each component from -1 to 1, out of fields of 11, 11 and 10 bits.
// @retail 0x4dd70
vector3f *placement_unpack_direction(vector3f *out, dword packed)
{
	vector3f value;
	value.i = (packed & 2047) * (1.0f / 2047.0f);
	value.j = ((packed >> 11) & 2047) * (1.0f / 2047.0f);
	value.k = (packed >> 22) * (1.0f / 1023.0f);
	value.i = value.i * 2.0f - 1.0f;
	value.j = value.j * 2.0f - 1.0f;
	value.k = value.k * 2.0f - 1.0f;
	*out = value;
	return out;
}

struct s_format_element
{
	byte unknown00[0x2c];
	short format;
	byte unknown2e[0x2e];
};

struct s_format_element_table
{
	byte unknown00[0x28];
	s_format_element *elements;
};

// Gets the node that a section of a render model is bound to, or -1 without a model.
// @retail 0x4cb80
long render_model_section_get_node(long element_index, long tag_index)
{
	long result = NONE;
	if (tag_index != NONE)
	{
		s_format_element_table *table = (s_format_element_table *)g_tag_instances[tag_index & 0xffff].bytes;
		if (table)
			result = table->elements[element_index].format;
	}
	return result;
}

struct s_format_block
{
	byte unknown00[0xc];
	long size;
	byte unknown10[0xc];
};

struct s_format_block_table
{
	dword unknown00;
	dword count;
	s_format_block *blocks;
};

__declspec(noinline)
// Tests whether the shader variant has at least one full 16-byte block of code.
// @retail 0x4cbb0
long vertex_shader_has_variant(long tag_index, dword block_index)
{
	if (tag_index != NONE)
	{
		s_format_block_table *table = (s_format_block_table *)g_tag_instances[tag_index & 0xffff].bytes;
		if (block_index < table->count && (dword)(table->blocks[block_index].size >> 4) > 0)
			return 1;
	}
	return 0;
}

// Rejects a cube if its enclosing sphere lies outside or just touches one of the six planes from outside.
// The radius argument is half the cube's edge.
// @retail 0x3fd20
bool cube_is_outside_planes(plane3f const *planes, point3f const *point, real radius)
{
	real extent = radius * 1.7320508f;
	for (long i = 0; i < 6; ++i)
	{
		if (plane_distance_to_point(&planes[i], point) >= extent)
			return true;
	}
	return false;
}

struct s_primitive_header
{
	byte type;
	byte unknown01[3];
	long size;
	long capacity;
};

struct s_primitive_storage
{
	dword unknown00;
	byte *data;
};

struct s_primitive_buffer
{
	byte flags;
	byte unknown01[0x33];
	s_primitive_storage *storage;
};

struct s_primitive_group
{
	word unknown00;
	word buffer_index;
	dword unknown04;
	word *counts;
};

struct s_primitive_definition
{
	byte unknown00[0x44];
	s_primitive_buffer *buffers;
	byte unknown48[0xc];
	s_primitive_group *groups;
	byte unknown58[0xc];
	s_primitive_group *groups_alt;
};

// Gets the lightmap vertex color stream for a cluster or instance if buffer flag 2 is set.
// Sets both size and capacity to the selected count times 4 bytes for type 0x2e or 3 bytes otherwise.
// @retail 0x4dc60
s_primitive_header *lightmap_get_vertex_color_stream(s_primitive_definition *data, long index, bool first, long element)
{
	s_primitive_header *result = 0;
	s_primitive_group *group;
	word const *count;
	if (first)
	{
		group = &data->groups[index];
		count = group->counts;
	}
	else
	{
		group = &data->groups_alt[index];
		count = &group->counts[element];
	}
	s_primitive_buffer *buffer = &data->buffers[group->buffer_index];
	if (buffer->flags & 2)
	{
		result = (s_primitive_header *)(buffer->storage->data + 0x20);
		long size = result->type == 0x2e ? 4 * *count : 3 * *count;
		result->size = size;
		result->capacity = size;
	}
	return result;
}

// Smooths the transition's progress with a running average, kept from 0 to 1. The filter's previous value is
// always 0, so the average is of the progress itself. From 0.999 on the result is 1.
// @retail 0x288e0
real screen_transition_smooth_progress(real value)
{
    real change = value - g_screen_transition_progress_filter.previous.value;
    if (0.0f > change)
        change = 0.0f;
    g_screen_transition_progress_filter.delta.value = g_screen_transition_progress_filter.delta.value * 0.92f + change * (1.0f - 0.92f);
    real result = g_screen_transition_progress_filter.delta.value + g_screen_transition_progress_filter.previous.value;
    if (value >= 0.999f)
        return 1.0f;
    if (0.0f > result)
        result = 0.0f;
    else if (result > 1.0f)
        result = 1.0f;
    return result;
}

// Moves a value at random by at most the spread either way and keeps it within two limits.
// @retail 0x36a40
inline real real_random_step_clamped(real mean, real spread, real minimum, real maximum)
{
    real const *mean_reference = &mean;
    real const *spread_reference = &spread;
    real const *minimum_reference = &minimum;
    dword sample = random_next(&g_random_seeds->seed);
    real random = (real)sample * (1.0f / 65535.0f);
    real result = (random + random - 1.0f) * *spread_reference + *mean_reference;
    if (result < *minimum_reference)
        return *minimum_reference;
    if (result > maximum)
        result = maximum;
    return result;
}


real g_placement_unpack_xy_scale = 1.0f / 1023.0f;
real g_placement_unpack_z_scale = 1.0f / 4095.0f;


color3f *unpack_color3f(dword pixel, color3f *color);
dword __cdecl pack_color3f(color3f const *color);

PRIVATE __forceinline real color_delta(real value, real lower, real upper)
{
 return value < lower ? lower : value > upper ? upper : value;
}

// Limits each red, green and blue change to step before packing the color again.
// @retail 0x3e4e0
void packed_color_approach(dword *current, dword const *target, real step)
{
	color3f a, b;
	unpack_color3f(*current, &a);
	unpack_color3f(*target, &b);
	real red_delta = b.red - a.red;
	real lower = 0.0f - step;
	a.red += color_delta(red_delta, lower, step);
	a.green += color_delta(b.green - a.green, lower, step);
	a.blue += color_delta(b.blue - a.blue, lower, step);
	*current = pack_color3f(&a);
}

struct s_fade_list_sort_view
{
	dword unknown00[2];
	long key;
	dword unknown0c;
	real depth;
	dword unknown14;
	real distance;
	dword unknown1c[2];
};

// Sorts the inclusive range in descending order by current strength in mode 0, by object index in mode 1
// (the root for lights), or by size on screen otherwise.
// @retail 0x4b160
void fade_list_sort_range(long first, s_fade_list_sort_view *entries, long mode, long last)
{
	long const volatile *last_reference = &last;
	long bound = *last_reference;
	long i = first;
	if (i <= bound)
	{
		volatile long begin = first + 1;
		do
		{
			for (long j = begin; j <= bound; ++j)
			{
				s_fade_list_sort_view *previous = &entries[j - 1];
				s_fade_list_sort_view *current = &entries[j];
				bool swap;
				switch (mode)
				{
				case 0: swap = current->distance > previous->distance; break;
				case 1: swap = previous->key < current->key; break;
				default: swap = current->depth > previous->depth; break;
				}
				if (swap)
				{
					s_fade_list_sort_view temporary = *previous;
					*previous = *current;
					*current = temporary;
					bound = *last_reference;
				}
			}
		} while (++i <= bound);
	}
}

real g_weather_elapsed_seconds;
real vector3f_normalize_get_length(vector3f *vector);

struct s_vector_perturbation
{
	dword unknown00;
	vector3f direction;
	real speed_spread;
	real speed_minimum;
	real speed_maximum;
	real speed_fraction;
	vector3f velocity;
	vector3f base_direction;
	real direction_spread;
	real magnitude_spread;
	dword unknown40;
	real magnitude;
	real direction_scale;
	real first_fraction;
	real second_fraction;
	real magnitude_fraction;
	vector3f first_axis;
	vector3f second_axis;
	vector3f perturbation;
	real step_scale;
	vector3f jitter_force;
	real gravity;
	byte unknown90[8];
	real step;
};

__declspec(noinline)
// Varies wind speed along a fixed direction and adds a gust of varying direction and strength.
// @retail 0x4b3d0
void weather_perturb_wind(s_vector_perturbation *state)
{
	state->speed_fraction = real_random_step_clamped(state->speed_fraction, state->speed_spread * g_weather_elapsed_seconds, 0.0f, 1.0f);
	real speed = (state->speed_maximum - state->speed_minimum) * state->speed_fraction + state->speed_minimum;
	vector3f_scale(&state->direction, speed, &state->velocity);
	state->first_fraction = real_random_step_clamped(state->first_fraction, state->direction_spread * g_weather_elapsed_seconds, -1.0f, 1.0f);
	state->second_fraction = real_random_step_clamped(state->second_fraction, state->direction_spread * g_weather_elapsed_seconds, -1.0f, 1.0f);
	state->magnitude_fraction = real_random_step_clamped(state->magnitude_fraction, state->magnitude_spread * g_weather_elapsed_seconds, 0.0f, 1.0f);
	vector3f_add_scaled(&state->base_direction, &state->first_axis, state->first_fraction * state->direction_scale, &state->perturbation);
	vector3f_add_scaled(&state->perturbation, &state->second_axis, state->second_fraction * state->direction_scale, &state->perturbation);
	vector3f_normalize_get_length(&state->perturbation);
	vector3f_scale(&state->perturbation, state->magnitude * state->magnitude_fraction, &state->perturbation);
	vector3f_add(&state->velocity, &state->perturbation, &state->velocity);
	state->step = state->step_scale * g_weather_elapsed_seconds;
}

#include "interface_draw_inputs.h"
real g_screen_effect_primary_weight, g_screen_effect_secondary_weight;

// Selects a scalar for the shader from constants, fog layers and sheets, lighting, fades, screen effects
// or the local player's interface. Selector 23 returns the brightness of ambient and primary light
// clamped to [0, 1], or 1 without an object context. Selector 37 requires that context for the biped fade.
// @retail 0x336f0
real shader_input_get_scalar(long selector)
{
    real result;
    switch (selector)
    {
    case 0: result = 0.0f; break;
    case 2: result = 0.0f; break;
    case 13: result = 0.0f; break;
    case 38: result = 0.0f; break;
    case 16: result = 1.0f > g_reset_storage.shadow_opacity ? g_reset_storage.shadow_opacity : 1.0f; break;
    case 23:
        if (g_shader_input_context)
        {
            vector3f summed;
            vector3f_add(&g_shader_input_context->ambient_color, &g_shader_input_context->primary_color, &summed);
            real value = summed.i * 0.299f + summed.j * 0.587f + summed.k * 0.114f;
            result = 0.0f > value ? 0.0f : value > 1.0f ? 1.0f : value;
        }
        else
            result = 1.0f;
        break;
    case 12: result = 1.0f; break;
    case 22: result = 1.0f; break;
    case 17: result = g_reset_storage.shadow_opacity; break;
    case 10: result = g_frame_storage.first_layer_amount; break;
    case 24: result = g_frame_storage.first_layer_amount; break;
    case 3: result = g_frame_storage.plane_amount; break;
    case 33: result = g_frame_storage.plane_amount; break;
    case 4: result = g_frame_storage.layers_fraction; break;
    case 25: result = g_frame_storage.layers_fraction; break;
    case 18: result = g_frame_storage.layers_fraction * g_frame_storage.first_layer_amount; break;
    case 27: result = g_frame_storage.layers_fraction * g_frame_storage.first_layer_amount; break;
    case 19: result = g_frame_storage.plane_viewer_depth * g_frame_storage.plane_amount; break;
    case 36: result = g_frame_storage.plane_viewer_depth * g_frame_storage.plane_amount; break;
    case 20: result = (1.0f - g_frame_storage.plane_viewer_depth) * g_frame_storage.plane_amount; break;
    case 35: result = (1.0f - g_frame_storage.plane_viewer_depth) * g_frame_storage.plane_amount; break;
    case 21: result = g_reset_storage.primary_light_scale; break;
    case 26: result = (1.0f - g_frame_storage.layers_fraction) * g_frame_storage.plane_amount; break;
    case 28: result = g_frame_storage.second_layer_amount; break;
    case 29: result = g_frame_storage.first_layer_priority; break;
    case 30: result = (1.0f - g_frame_storage.first_layer_priority) * g_frame_storage.second_layer_amount; break;
    case 31: result = g_frame_storage.first_layer_priority * g_frame_storage.first_layer_amount; break;
    case 32: result = g_frame_storage.third_layer_amount; break;
    case 34: result = g_frame_storage.plane_viewer_depth; break;
    case 37: result = object_get_biped_transparency(*(long *)g_shader_input_context); break;
    case 39:
        if (g_render_view_storage.view_context.fog_sheet_index != NONE && g_render_view_storage.view_context.sheet_end_distance > g_render_view_storage.view_context.sheet_start_distance)
            result = 0.0f - (1.0f / (g_render_view_storage.view_context.sheet_end_distance - g_render_view_storage.view_context.sheet_start_distance)) * g_render_view_storage.view_context.sheet_start_distance;
        else
            result = 0.0f;
        break;
    case 40:
        if (g_render_view_storage.view_context.local_user >= 0 && g_render_view_storage.view_context.local_user < 4)
            result = g_interface_draw_inputs.user_values[g_render_view_storage.view_context.local_user];
        else
            result = 1.0f;
        break;
    case 41: result = g_screen_effect_primary_weight; break;
    case 42: result = g_screen_effect_secondary_weight; break;
    default: __assume(0);
    }
    return result;
}

struct s_slot_key
{
    byte a;
    long b, c, d, e;
};
long visibility_slot_find_or_add(s_slot_key *key, void const *data, long size);
void visibility_slot_set_link(long value, long index);

// Queues a flare for a player's view. Unequal fade distances exclude flares at or beyond the far
// distance along the camera's forward axis. The alternate flag selects first person visibility rules.
// The key uses c (0 object, 1 effect, 2 light, 3 sky), source index d and flare number e.
// @retail 0x2dba0
bool lens_flare_queue_for_view(long tag, bool alternate, long c, long d, long e, point3f const *position, vector3f const *direction, color3f const *color, real alpha, real amount, real scale)
{
    bool result = false;
    if (g_render_view_storage.view_context.player_index != NONE && tag != NONE && alpha > 0.0f)
    {
        byte *definition = g_tag_instances[tag & 0xffff].bytes;
        if (amount > 0.0f || !(definition[0x2a] & 1))
        {
            bool hidden = (alternate && (definition[0x28] & 8)) || (!alternate && (definition[0x28] & 4));
            if (!hidden)
            {
                vector3f delta;
                vector3d_from_points3d(&g_render_view_storage.camera.position, position, &delta);
                if (*(real *)(definition + 0x18) == *(real *)(definition + 0x1c) ||
                    *(real *)(definition + 0x1c) > dot3f(&delta, &g_render_view_storage.camera.forward))
                {
                    s_slot_key key;
                    memset(&key, 0, sizeof(key));
                    key.a = alternate;
                    key.b = g_render_view_storage.view_context.player_index;
                    key.c = c;
                    key.d = d;
                    key.e = e;
                    s_lens_flare_record record;
                    lens_flare_record_pack(tag, position, direction, color, alpha, amount, scale, &record);
                    long index = visibility_slot_find_or_add(&key, &record, sizeof(record));
                    if (index != NONE)
                    {
                        long next = NONE;
                        if (*(short *)(definition + 0x16))
                        {
                            key.c = 4;
                            next = visibility_slot_find_or_add(&key, &record, sizeof(record));
                        }
                        visibility_slot_set_link(next, index);
                        result = true;
                    }
                }
            }
        }
    }
    return result;
}

long object_get_root(long object_index);

// Returns object and shadow opacity in first and second, each from 0 to 255. The root's model overrides
// the object's fade distances when available. Shadow opacity falls over seven object radii and drops
// to zero once the remaining fraction reaches 0.095 or less.
// @retail 0x4baf0
void object_get_distance_fades(long object_index, real distance, byte *first, byte *second)
{
    byte *object = ((s_scalar_object_header *)g_object_headers->data)[object_index & 0xffff].object;
    bool opaque = (bool)((*(dword *)(object + 4) >> 19) & 1) | g_render_view_storage.uses_detail_override;
    *first = 0;
    *second = 0;
    if (opaque)
    {
        *first = 0xff;
        *second = 0xff;
        return;
    }
    s_object_definition *definition = (s_object_definition *)g_tag_instances[*(long *)object & 0xffff].bytes;
    if (definition->model.tag_index != NONE)
    {
        byte *settings = g_tag_instances[definition->model.tag_index & 0xffff].bytes + 0x28;
        long parent = object_get_root(object_index);
        if (parent != object_index)
        {
            byte *parent_data = ((s_scalar_object_header *)g_object_headers->data)[parent & 0xffff].object;
            s_object_definition *parent_definition = (s_object_definition *)g_tag_instances[*(long *)parent_data & 0xffff].bytes;
            if (parent_definition->model.tag_index != NONE)
                settings = g_tag_instances[parent_definition->model.tag_index & 0xffff].bytes + 0x28;
        }
        long level = 4 - *(word *)(settings + 0x24);
        real width = *(real *)(object + 0x3c) * 7.0f;
        real a = 1.0f;
        real b = 1.0f;
        real limit = level > 0 ? ((real *)settings)[(level > 4 ? 4 : level) + 3] : 3.402823466e38f;
        if (distance >= limit + width)
            a = 0.0f;
        else if (distance > limit)
        {
            a = 1.0f - (distance - limit) / width;
            if (a < 0.0f) a = 0.0f;
            else if (a > 1.0f) a = 1.0f;
            else if (a <= 0.095f) a = 0.0f;
        }
        if (*(real *)settings > 0.0f)
        {
            if (distance >= *(real *)settings)
                b = 0.0f;
            else if (distance > *(real *)(settings + 4))
                b = 1.0f - (distance - *(real *)(settings + 4)) / (*(real *)settings - *(real *)(settings + 4));
        }
        *first = (byte)(b * 255.0f);
        *second = (byte)(a * 255.0f);
    }
}

#include <math.h>
#include "vector_angles.h"
#include "vector_products.h"
#include "axis_rotation.h"
#include "sound_playback.h"

extern transform4x3f *g_real_math_identity_matrix4x3;
void havok_overflow_pools_dispose(void);
void havok_scratch_pool_initialize(void);
int __fastcall matrix4x3_concatenate(transform4x3f const *a, transform4x3f const *b, transform4x3f *result);

// Turns, scales and shifts matrices into the current sky's space, which partly follows the camera.
// @retail 0x3ebd0
bool __stdcall sky_transform_matrices(vector3f const *offset, transform4x3f const *matrices, transform4x3f *out, long count)
{
    bool result = false;
    bool restore = g_havok_scratch_pool != NULL;
    if (restore)
        havok_overflow_pools_dispose();
    if (g_render_view_storage.view_context.kind && g_render_view_storage.view_context.sky_index != NONE)
    {
        s_cluster_tag_table *table = (s_cluster_tag_table *)g_scenario;
        long index = NONE;
        if ((short)g_render_view_storage.view_context.sky_index >= 0 && (short)g_render_view_storage.view_context.sky_index < table->count)
            index = table->entries[(short)g_render_view_storage.view_context.sky_index].tag;
        byte *definition = NULL;
        if (index != NONE)
            definition = g_tag_instances[index & 0xffff].bytes;
        vector3f forward;
        direction_from_angles(&forward, *(real *)(definition + 0x80), 0.0f);
        matrix3x3 axes;
        axes.forward = forward;
        axes.left.i = forward.k * g_real_math_up3d->j - forward.j * g_real_math_up3d->k;
        axes.left.j = forward.i * g_real_math_up3d->k - forward.k * g_real_math_up3d->i;
        axes.left.k = forward.j * g_real_math_up3d->i - forward.i * g_real_math_up3d->j;
        axes.up = *g_real_math_up3d;
        transform4x3f transform = *g_real_math_identity_matrix4x3;
        transform.rotation = axes;
        transform.scale = *(real *)(definition + 0x14);
        transform.position.x = *(real *)(definition + 0x18) * g_render_view_storage.camera.position.x;
        transform.position.y = *(real *)(definition + 0x18) * g_render_view_storage.camera.position.y;
        transform.position.z = *(real *)(definition + 0x18) * g_render_view_storage.camera.position.z;
        for (long i = 0; i < count; ++i)
        {
            memcpy(&out[i], &matrices[i], sizeof(transform4x3f));
            vector3f_add((vector3f const *)&out[i].position, offset, (vector3f *)&out[i].position);
            matrix4x3_concatenate(&transform, &out[i], &out[i]);
        }
        result = true;
    }
    if (restore)
        havok_scratch_pool_initialize();
    return result;
}

// Moves an object's node matrices, taken relative to its position, into the current sky's space.
// @retail 0x3d480
bool sky_object_transform_nodes(long object_index, long count, transform4x3f const *matrices, transform4x3f *out)
{
    byte *object = *(byte **)((byte *)g_object_headers->data + (object_index & 0xffff) * 12 + 8);
    point3f const *position = (point3f const *)(object + 0x64);
    vector3f offset;
    offset.i = g_real_math_origin3d->x - position->x;
    offset.j = g_real_math_origin3d->y - position->y;
    offset.k = g_real_math_origin3d->z - position->z;
    return sky_transform_matrices(&offset, matrices, out, count);
}

#include "quaternion_and_segment_math.h"
struct c_entry_list;


struct s_view;
struct s_bounds3d { real x0, x1, y0, y1, z0, z1; };
typedef point3f rectangle3d_edge[2];
long box3f_get_edges(box3f const *rectangle, long maximum_edge_count, rectangle3d_edge edges[]);
bool view_clip_and_project_segments(s_view *view, real margin, point3f const *points, long point_count,
    point3f *projected_points, short *projected_count, s_bounds3d *bounds, bool use_plane0, bool use_plane1);
struct s_oriented_box
{
    transform4x3f matrix;
    vector3f radius;
};

// Tests whether the bounds of the box's clipped and projected edges overlap the view rectangle.
// @retail 0x320b0
bool render_box_is_on_screen(s_oriented_box const *box)
{
    byte *context = (byte *)g_visibility_camera_query.context;
    box3f bounds;
    bounds.x0 = 0.0f - box->radius.i;
    bounds.x1 = box->radius.i;
    bounds.y0 = 0.0f - box->radius.j;
    bounds.y1 = box->radius.j;
    bounds.z0 = 0.0f - box->radius.k;
    bounds.z1 = box->radius.k;
    rectangle3d_edge edges[12];
    point3f transformed[24];
    box3f_get_edges(&bounds, 12, edges);
    for (long edge = 0; edge < 12; ++edge)
    {
        {
            long i = edge * 2;
            real x = ((point3f *)edges)[i].x;
            real y = ((point3f *)edges)[i].y;
            real z = ((point3f *)edges)[i].z;
            if (box->matrix.scale != 1.0f)
            {
                x = box->matrix.scale * x;
                y = box->matrix.scale * y;
                z = box->matrix.scale * z;
            }
            transformed[i].x = box->matrix.forward.i * x + box->matrix.left.i * y + box->matrix.up.i * z + box->matrix.position.x;
            transformed[i].y = box->matrix.forward.j * x + box->matrix.left.j * y + box->matrix.up.j * z + box->matrix.position.y;
            transformed[i].z = box->matrix.forward.k * x + box->matrix.left.k * y + box->matrix.up.k * z + box->matrix.position.z;
        }
        {
            long i = edge * 2 + 1;
            real x = ((point3f *)edges)[i].x;
            real y = ((point3f *)edges)[i].y;
            real z = ((point3f *)edges)[i].z;
            if (box->matrix.scale != 1.0f)
            {
                x = box->matrix.scale * x;
                y = box->matrix.scale * y;
                z = box->matrix.scale * z;
            }
            transformed[i].x = box->matrix.forward.i * x + box->matrix.left.i * y + box->matrix.up.i * z + box->matrix.position.x;
            transformed[i].y = box->matrix.forward.j * x + box->matrix.left.j * y + box->matrix.up.j * z + box->matrix.position.y;
            transformed[i].z = box->matrix.forward.k * x + box->matrix.left.k * y + box->matrix.up.k * z + box->matrix.position.z;
        }
    }
    s_bounds3d projected;
    bool visible = view_clip_and_project_segments((s_view *)(context + 4), *(real *)(context + 0x74), transformed,
        24, NULL, NULL, &projected, true, false);
    visible &= projected.x1 >= *(real *)(context + 0xa4) && *(real *)(context + 0xa8) >= projected.x0 &&
        projected.y1 >= *(real *)(context + 0xac) && *(real *)(context + 0xb0) >= projected.y0;
    return visible;
}

PRIVATE __forceinline real random_signed_value(s_random_globals *random)
{
    dword value = random_next(&random->seed);
    double fraction = (double)value * (1.0f / 65535.0f);
    return (real)(fraction + fraction - 1.0f);
}

// Resets positions, fades, depths and camera position for four views and randomizes each layer's jitter.
// Each layer's initial speed becomes its speed limit. The accumulated offsets are left alone.
// @retail 0x36f50
void weather_fog_layers_initialize(byte *state)
{
    struct signed_fraction {
        static __forceinline real evaluate(s_random_globals *state) {
            real fraction = (real)random_next(&state->seed) * (1.0f / 65535.0f);
            return fraction * 2.0f - 1.0f;
        }
    };
    s_random_globals *random = g_random_seeds;
    byte *entry = state + 0xec;
    for (long i = 0; i < 4; ++i, entry += 0xb8)
    {
        dword *clear = (dword *)(entry - 0x24);
        for (long n = 0; n < 9; ++n) *clear++ = 0;
        clear = (dword *)((entry - 0x24) + 0x24);
        for (long n = 0; n < 9; ++n) *clear++ = 0;
        clear = (dword *)((entry - 0x24) + 0x3c);
        for (long n = 0; n < 3; ++n) *clear++ = 0;
        clear = (dword *)((entry - 0x24) + 0x48);
        for (long n = 0; n < 3; ++n) *clear++ = 0;
        *(real *)((entry - 0x24) + 0x80) = 1.0f;
        *(real *)((entry - 0x24) + 0x84) = 1.0f;
        *(real *)((entry - 0x24) + 0x78) = 0.0f;
        vector3f const *a = (vector3f const *)(state + 0x24);
        vector3f const *b = (vector3f const *)(state + 0x30);
        vector3f const *c = (vector3f const *)(state + 0x3c);
        *(real *)((entry - 0x24) + 0xac) = (real)sqrt((real)(a->i * a->i) + (real)(a->j * a->j) + (real)(a->k * a->k));
        *(real *)((entry - 0x24) + 0xb0) = (real)sqrt((real)(b->i * b->i) + (real)(b->j * b->j) + (real)(b->k * b->k));
        *(real *)((entry - 0x24) + 0xb4) = (real)sqrt((real)(c->i * c->i) + (real)(c->j * c->j) + (real)(c->k * c->k));
        *(real *)((entry - 0x24) + 0x88) = signed_fraction::evaluate(random);
        *(real *)((entry - 0x24) + 0x8c) = signed_fraction::evaluate(random);
        *(real *)((entry - 0x24) + 0x90) = signed_fraction::evaluate(random);
        *(real *)((entry - 0x24) + 0x94) = signed_fraction::evaluate(random);
        *(real *)((entry - 0x24) + 0x98) = signed_fraction::evaluate(random);
        *(real *)((entry - 0x24) + 0x9c) = signed_fraction::evaluate(random);
        *(real *)((entry - 0x24) + 0xa0) = signed_fraction::evaluate(random);
        *(real *)((entry - 0x24) + 0xa4) = signed_fraction::evaluate(random);
        *(real *)((entry - 0x24) + 0xa8) = signed_fraction::evaluate(random);
    }
}

#ifndef PIN
#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))
#endif

// Mode 0 gives the corner position and mode 5 gives its plain coordinates. Modes 1 to 4 shift and scale
// texture coordinates and can pull them toward the center. An unavailable coordinate returns false.
// @retail 0x34100
bool __stdcall screen_quad_get_vertex_attribute(long mode, real const *rectangle, real const *coordinates,
    real *out, real const *parameters)
{
    long index = mode - 1;
    real center_x = (rectangle[0] + rectangle[1]) * 0.5f;
    real center_y = (rectangle[2] + rectangle[3]) * 0.5f;
    switch (mode)
    {
    case 0:
        screen_quad_get_vertex_position(rectangle, coordinates, out, parameters[0]);
        {
            real const &multiplier = parameters[24];
            out[0] *= multiplier;
            out[1] *= multiplier;
        }
        return true;
    case 1:
    case 2:
    case 3:
    case 4:
        if (index >= ((long const *)parameters)[25])
            return false;
        out[0] = (rectangle[1] - rectangle[0]) * coordinates[0] + rectangle[0];
        out[1] = (rectangle[3] - rectangle[2]) * coordinates[1] + rectangle[2];
        out[2] = 0.0f;
        out[3] = 1.0f;
        if (parameters[18 + index] != 0.0f)
        {
            real weight = parameters[18 + index];
            if (parameters[22] != parameters[23])
            {
                real radius = (real)sqrt(PIN((coordinates[1] * 2.0f - 1.0f) * (coordinates[1] * 2.0f - 1.0f) + (coordinates[0] * 2.0f - 1.0f) * (coordinates[0] * 2.0f - 1.0f), 0.0f, 1.0f));
                real fraction = PIN((radius - parameters[22]) / (parameters[23] - parameters[22]), 0.0f, 1.0f);
                weight *= fraction;
            }
            real x_sign = -0.5f;
            if (index & 1)
                x_sign = 0.5f;
            out[0] = ((parameters[1] * x_sign + weight * center_x) + (1.0f - weight) * out[0]) * parameters[10 + index * 2];
            real y_sign = !(index & ~1) ? -0.5f : 0.5f;
            out[1] = ((1.0f - weight) * out[1] + parameters[1] * y_sign + weight * center_y) * parameters[11 + index * 2];
        }
        else
        {
            real x_sign = -0.5f;
            if (index & 1)
                x_sign = 0.5f;
            out[0] = (parameters[1] * x_sign + out[0]) * parameters[10 + index * 2];
            real y_sign = (index & ~1) ? 0.5f : -0.5f;
            out[1] = (parameters[1] * y_sign + out[1]) * parameters[11 + index * 2];
        }
        out[0] += parameters[2 + index * 2];
        out[1] += parameters[3 + index * 2];
        return true;
    case 5:
        out[0] = coordinates[0];
        out[1] = coordinates[1];
        return true;
    default:
        return false;
    }
}


/* Computes (direction x right) x direction. For a unit direction this is the component of
   the camera's right axis perpendicular to that direction. */
PRIVATE inline void direction_perpendicular_to_up(vector3f const *direction, vector3f *perpendicular)
{
    vector3f cross;
    cross.i = direction->j * g_render_view_storage.projection.camera.world_right.k - direction->k * g_render_view_storage.projection.camera.world_right.j;
    cross.j = direction->k * g_render_view_storage.projection.camera.world_right.i - direction->i * g_render_view_storage.projection.camera.world_right.k;
    cross.k = direction->i * g_render_view_storage.projection.camera.world_right.j - direction->j * g_render_view_storage.projection.camera.world_right.i;
    perpendicular->k = direction->j * cross.i - direction->i * cross.j;
    perpendicular->j = direction->i * cross.k - direction->k * cross.i;
    perpendicular->i = direction->k * cross.j - direction->j * cross.k;
}

// Returns the flare angle times scale / pi. Modes 1 and 3 project camera forward or the sight line onto
// the reversed flare direction and the perpendicular component of camera right. Modes 2 and 4 project
// the reversed direction or the sight line onto camera forward and right. Other modes return zero.
// @retail 0x2f2d0
real lens_flare_get_rotation(point3f const *position, vector3f const *direction, long mode, real scale)
{
    real result = 0.0f;
    real y;
    // The sums are ordered to match the original's code.
    real x;
    vector3f perpendicular;
    vector3f reference;
    switch (mode)
    {
    case 0:
        y = 0.0f;
        break;
    case 1:
        direction_perpendicular_to_up(direction, &perpendicular);
        reference = g_render_view_storage.camera.forward;
        {
            real k = perpendicular.k;
            real j = perpendicular.j;
            y = j * reference.j + k * reference.k;
        }
        y += reference.i * perpendicular.i;
        x = direction->k * reference.k + direction->j * reference.j;
        x += direction->i * reference.i;
        x = 0.0f - x;
        break;
    case 2:
        reference.i = 0.0f - direction->i;
        reference.j = 0.0f - direction->j;
        reference.k = 0.0f - direction->k;
        y = g_render_view_storage.projection.camera.world_right.k * reference.k + g_render_view_storage.projection.camera.world_right.j * reference.j;
        y += g_render_view_storage.projection.camera.world_right.i * reference.i;
        x = g_render_view_storage.projection.camera.world_backward.k * reference.k + g_render_view_storage.projection.camera.world_backward.j * reference.j;
        x += g_render_view_storage.projection.camera.world_backward.i * reference.i;
        x = 0.0f - x;
        break;
    case 3:
        direction_perpendicular_to_up(direction, &perpendicular);
        reference.i = position->x - g_render_view_storage.camera.position.x;
        reference.j = position->y - g_render_view_storage.camera.position.y;
        reference.k = position->z - g_render_view_storage.camera.position.z;
        {
            real k = perpendicular.k;
            real j = perpendicular.j;
            y = j * reference.j + k * reference.k;
        }
        y += reference.i * perpendicular.i;
        x = direction->k * reference.k + direction->j * reference.j;
        x += direction->i * reference.i;
        x = 0.0f - x;
        break;
    case 4:
        reference.i = position->x - g_render_view_storage.camera.position.x;
        reference.j = position->y - g_render_view_storage.camera.position.y;
        reference.k = position->z - g_render_view_storage.camera.position.z;
        y = g_render_view_storage.projection.camera.world_right.k * reference.k + g_render_view_storage.projection.camera.world_right.j * reference.j;
        y += g_render_view_storage.projection.camera.world_right.i * reference.i;
        x = g_render_view_storage.projection.camera.world_backward.k * reference.k + g_render_view_storage.projection.camera.world_backward.j * reference.j;
        x += g_render_view_storage.projection.camera.world_backward.i * reference.i;
        x = 0.0f - x;
        break;
    default:
        y = 0.0f;
        break;
    }
    // A zero y gives zero rotation even when x is negative.
    if (y != 0.0f)
        result = (real)(atan2(y, x) * scale * 0.31830987334251404f);
    return result;
}

extern real g_visibility_byte_scale;
byte g_lens_flare_depth_test_enabled, g_lens_flare_glow_list_overflowed;
struct s_lens_flare_curve_list { long count; byte *elements; };
/* Rotation is in degrees. Flag 1 adds the angle on screen, 2 scales size by forward depth, 4 shrinks
   partly covered elements, 8 enables depth testing and 0x10 ignores the flare color. Flag 0x20 uses
   the slot's own visibility and skips the linked slot and opacity curve in the element's alpha. */
struct s_lens_flare_element
{
    word flags;
    byte unknown02[2];
    short image;
    byte unknown06[2];
    real offset;
    real rotation;
    real size_lower, size_upper;
    real opacity_lower, opacity_upper;
    real fade;
    color3f tint;
};
struct s_lens_flare_definition
{
    byte unknown00[8];
    real near_angle, far_angle;
    byte unknown10[8];
    real near_distance, far_distance;
    byte unknown20[4];
    long image_tag;
    dword flags;
    short angle_mode;
    byte unknown2e[2];
    real angle_scale;
    real first_scale_x, first_scale_y;
    byte unknown3c[4];
    long entry_count;
    s_lens_flare_element *entries;
    dword timing_flags;
    s_lens_flare_curve_list opacity_curve, tint_curve, angle_curve;
};
struct s_saved_lens_flare { long tag; point3f position; };
/* The glow list holds up to four flagged flares, even if none of their elements were drawn. */
struct s_saved_lens_flare_list
{
    s_saved_lens_flare records[4];
    dword count;
};
s_saved_lens_flare_list g_lens_flare_glow_list;
real visibility_slot_get_fraction(s_slot *slot, bool skip);
struct s_tag_data;
real tag_function_evaluate(s_tag_data const *curve, real input, real range);
void tag_function_get_color(s_tag_data const *curve, real input, color3f *color);
bool texture_stage_set_bitmap(long tag, short stage, short fallback, byte flags);
void __stdcall sprite_draw(point3f const *point, real width, real height, real cosine, real sine, dword color);

PRIVATE inline real lens_flare_clamp_size_factor(real value)
{
    real result = value;
    if (value < 0.0f) result = 0.0f;
    else if (value > 1.0f) result = 1.0f;
    return result;
}

real game_time_get_seconds();
void device_state_write_cached(D3DRENDERSTATETYPE state, dword value);

// Draws elements only when the flare's combined attenuation is positive, even for flag 0x20.
// Only the first element uses the base rotation and axis scales. Flare flag 1 requests a glow list
// entry in g_lens_flare_glow_list if space remains. The result is always 0.
// @retail 0x2e9e0
long __stdcall lens_flare_render(byte const *context, s_lens_flare_record const *record)
{
    long tag = NONE;
    real time = game_time_get_seconds();
    point3f position;
    vector3f direction;
    color3f color;
    real alpha, amount, scale;
    lens_flare_record_unpack(record, &tag, &position, &direction, &color, &alpha, &amount, &scale);
    if (tag == NONE) return 0;
    s_lens_flare_definition const *definition = (s_lens_flare_definition const *)g_tag_instances[tag & 0xffff].bytes;
    if (definition->entry_count <= 0) return 0;
    real visibility = 1.0f;
    if (!(definition->flags & 2))
    {
        visibility = visibility_slot_get_fraction((s_slot *)context, false);
        if (!(visibility > 0.0f)) return 0;
    }
    real context_alpha = visibility_slot_get_fraction((s_slot *)context, true);
    color3f animated = { 1.0f, 1.0f, 1.0f };
    real attenuation = 1.0f;
    vector3f delta;
    vector3d_from_points3d(&g_render_view_storage.camera.position, &position, &delta);
    real forward = dot3f(&delta, &g_render_view_storage.camera.forward);
    vector3f reflected;
    vector3f_scale(&g_render_view_storage.camera.forward, forward, &reflected);
    vector3d_from_points3d((point3f const *)&delta, (point3f const *)&reflected, &reflected);
    vector3f_scale(&reflected, 2.0f, &reflected);
    real near_distance = definition->near_distance;
    if (near_distance != definition->far_distance)
    {
        real distance_attenuation = (forward - definition->far_distance) / (near_distance - definition->far_distance);
        distance_attenuation = PIN(distance_attenuation, 0.0f, 1.0f);
        attenuation = distance_attenuation;
    }
    real near_angle = definition->near_angle;
    if (near_angle != definition->far_angle)
    {
        real inverse = 1.0f / (near_angle - definition->far_angle);
        real projection = dot3f(&delta, &direction);
        real angle_attenuation = 0.0f - definition->far_angle * inverse - projection * inverse;
        attenuation *= PIN(angle_attenuation, 0.0f, 1.0f);
    }
    attenuation *= PIN(alpha, 0.0f, 1.0f);
    real unoccluded_alpha = context_alpha * attenuation;
    attenuation *= visibility;
    if (!(definition->timing_flags & 1))
    {
        dword seed = (dword)context >> 5;
        dword hash = 0xffffffff;
        crc32_add_bytes(&hash, &seed, 4);
        time = ((hash >> 8) & 0xff) + ((hash & 0xff) * (1.0f / 256.0f) + time);
    }
    if (definition->opacity_curve.count > 0)
        attenuation *= tag_function_evaluate((s_tag_data *)definition->opacity_curve.elements, time, 0.0f);
    if (attenuation > 0.0f)
    {
        real base_angle = lens_flare_get_rotation(&position, &direction,
            definition->angle_mode, definition->angle_scale);
        real camera_angle = (real)atan2((double)dot3f(&delta, &g_render_view_storage.projection.camera.world_right), (double)dot3f(&delta, &g_render_view_storage.projection.camera.world_up));
        if (definition->tint_curve.count > 0)
        {
            s_tag_data *curve = (s_tag_data *)definition->tint_curve.elements;
            color3f sampled;
            tag_function_get_color(curve, tag_function_evaluate_fraction(curve, time, 0.0f), &sampled);
            animated.red = sampled.red;
            animated.green = sampled.green;
            animated.blue = sampled.blue;
        }
        if (definition->angle_curve.count > 0)
            base_angle += tag_function_evaluate((s_tag_data *)definition->angle_curve.elements, time, 0.0f) * 3.1415927410125732f;
        for (long i = 0; i < definition->entry_count; ++i)
        {
            s_lens_flare_element const *entry = &definition->entries[i];
            real opacity = 1.0f;
            opacity *= PIN((entry->opacity_upper - entry->opacity_lower) * amount + entry->opacity_lower, 0.0f, 1.0f);
            real size = ((entry->size_upper - entry->size_lower) * amount + entry->size_lower) * scale;
            if (!(entry->flags & 0x20)) opacity *= attenuation;
            else opacity *= unoccluded_alpha;
            if (opacity > 0.0f && size > 0.0f)
            {
                color3f selected = animated;
                point2f axis_scale = { 1.0f, 1.0f };
                real angle = entry->rotation * 0.01745329238474369f;
                if (i == 0)
                {
                    axis_scale.x = definition->first_scale_x;
                    axis_scale.y = definition->first_scale_y;
                    angle += base_angle;
                }
                selected.red *= entry->tint.red;
                selected.green *= entry->tint.green;
                selected.blue *= entry->tint.blue;
                if (!(entry->flags & 0x10))
                {
                    selected.red *= color.red;
                    selected.green *= color.green;
                    selected.blue *= color.blue;
                }
                if (entry->flags & 1) angle += camera_angle;
                if (entry->flags & 4)
                {
                    size *= lens_flare_clamp_size_factor((visibility + 1.0f) * 0.5f);
                }
                if (entry->flags & 2) size *= forward;
                point3f point;
                vector3f_add_scaled((vector3f const *)&position, &reflected, entry->offset, (vector3f *)&point);
                if (!texture_stage_set_bitmap(definition->image_tag, 0, entry->image, 0))
                {
                    if (entry->flags & 8)
                    {
                        if (!g_lens_flare_depth_test_enabled)
                        {
                            device_state_write_cached(D3DRS_ZENABLE, 2);
                            g_lens_flare_depth_test_enabled = true;
                        }
                    }
                    else if (g_lens_flare_depth_test_enabled)
                    {
                        device_state_write_cached(D3DRS_ZENABLE, 0);
                        g_lens_flare_depth_test_enabled = false;
                    }
                    D3DDevice::SetVertexData2f(8, PIN(1.0f - entry->fade, 0.0f, 1.0f), 0.0f);
                    real sine = angle == 0.0f ? 0.0f : (real)sin((double)angle);
                    real cosine = angle == 0.0f ? 1.0f : (real)cos((double)angle);
                    sprite_draw(&point, axis_scale.x * size, axis_scale.y * size, cosine, sine,
                        pack_alpha_and_color3f(opacity, &selected));
                }
            }
        }
    }
    if (definition->flags & 1)
    {
        if (g_lens_flare_glow_list.count < 4)
        {
            s_saved_lens_flare *saved = &g_lens_flare_glow_list.records[g_lens_flare_glow_list.count++];
            saved->tag = tag;
            saved->position = position;
        }
        else if (!g_lens_flare_glow_list_overflowed) g_lens_flare_glow_list_overflowed = true;
    }
    return 0;
}



// Projects the center and half sizes in pixels only for positive radius and positive clip-space z.
// Both depths use a scale of 16777215. Only screen[2] is capped at that value. The ratio of clip-space w
// to the far distance can put screen[3] above it.
// @retail 0x48b00
bool render_project_sphere_to_screen(point3f const *point, real radius, real *screen, real *extent)
{
    bool result = false;
    if (radius > 0.0f)
    {
        short width = (short)(g_frame_storage.right - g_frame_storage.left);
        short height = (short)(g_frame_storage.bottom - g_frame_storage.top);
        real x = point->x, y = point->y, z = point->z;
        if (g_frame_storage.projection[0] != 1.0f)
        {
            x *= g_frame_storage.projection[0];
            y *= g_frame_storage.projection[0];
            z *= g_frame_storage.projection[0];
        }
        real vx = g_frame_storage.projection[7] * z + g_frame_storage.projection[4] * y + g_frame_storage.projection[1] * x + g_frame_storage.projection[10];
        real vy = g_frame_storage.projection[8] * z + g_frame_storage.projection[5] * y + g_frame_storage.projection[2] * x + g_frame_storage.projection[11];
        real vz = g_frame_storage.projection[9] * z + g_frame_storage.projection[6] * y + g_frame_storage.projection[3] * x + g_frame_storage.projection[12];
        real py = g_frame_storage.projection[39] * vz + g_frame_storage.projection[35] * vy + g_frame_storage.projection[31] * vx + g_frame_storage.projection[43];
        real pz = g_frame_storage.projection[40] * vz + g_frame_storage.projection[36] * vy + g_frame_storage.projection[32] * vx + g_frame_storage.projection[44];
        real pw = (real)(g_frame_storage.projection[37] * vy + g_frame_storage.projection[41] * vz) + g_frame_storage.projection[33] * vx + g_frame_storage.projection[45];
        real rx = g_frame_storage.projection[30] * radius;
        real ry = g_frame_storage.projection[35] * radius;
        if (pz > 0.0f)
        {
            real px = g_frame_storage.projection[38] * vz + g_frame_storage.projection[34] * vy + g_frame_storage.projection[30] * vx + g_frame_storage.projection[42];
            real inverse = 1.0f / pw;
            screen[0] = ((px * inverse + 1.0f) * width + (short)g_frame_storage.left * 2.0f - 1.0f) * 0.5f;
            screen[1] = ((1.0f - py * inverse) * height + (short)g_frame_storage.top * 2.0f - 1.0f) * 0.5f;
            real depth = pz * inverse;
            screen[2] = (depth < 1.0f ? depth : 1.0f) * 16777215.0f;
            screen[3] = pw / g_frame_storage.camera.far_distance * 16777215.0f;
            extent[0] = width * inverse * rx * 0.5f;
            extent[1] = height * inverse * ry * 0.5f;
            result = true;
        }
    }
    return result;
}



extern byte g_render_shader_state_dirty;
struct s_render_reset_state;
void shader_state_reset(s_render_reset_state *state);
vector3f *vector3f_get_any_perpendicular(vector3f const *v, vector3f *out);

#include "object_markers.h"
#include "selected_source_pass.h"

struct s_angle_pair
{
    real heading;
    real elevation;
};

PRIVATE __forceinline void direction_from_angle_pair(s_angle_pair const *angles, vector3f *direction)
{
#if GAME_BUILD
    /* The PC build keeps the cosine products in double precision until assignment. */
    double cosine = cos(angles->elevation);
    direction->i = (real)(cos(angles->heading) * cosine);
    direction->j = (real)(sin(angles->heading) * cosine);
#else
    real cosine = (real)cos(angles->elevation);
    direction->i = (real)cos(angles->heading) * cosine;
    direction->j = (real)sin(angles->heading) * cosine;
#endif
    direction->k = (real)sin(angles->elevation);
}

struct s_direction_entry
{
    byte unknown0[0xc];
    s_angle_pair angles;
    long unknown14;
    long tag;
    byte unknown1c[0x18];
};
struct s_direction_list
{
    byte unknown0[0x78];
    long count;
    s_direction_entry *entries;
    real heading;
};
typedef char assert_direction_entry_size[(sizeof(s_direction_entry) == 0x34) ? 1 : -1];
typedef char assert_direction_list_size[(sizeof(s_direction_list) == 0x84) ? 1 : -1];

// Checks the first 64 sky lights for flares and places each flare 1023.875 units from the camera.
// @retail 0x3eec0
void sky_queue_light_flares()
{
    if (g_render_view_storage.view_context.kind && g_render_view_storage.view_context.sky_index != NONE && (*(s_node_matrix_cache *)(g_sky_render_cache + 0x20)).valid)
    {
        s_cluster_tag_table *table = (s_cluster_tag_table *)g_scenario;
        long index = NONE;
        if ((short)g_render_view_storage.view_context.sky_index >= 0 && (short)g_render_view_storage.view_context.sky_index < table->count)
            index = table->entries[(short)g_render_view_storage.view_context.sky_index].tag;
        s_direction_list *definition = NULL;
        if (index != NONE) definition = (s_direction_list *)g_tag_instances[index & 0xffff].bytes;
        for (long i = 0; i < definition->count; ++i)
        {
            s_direction_entry *entry = definition->entries + i;
            if (i >= 64) break;
            if (entry->tag == NONE) continue;
            vector3f local;
            direction_from_angle_pair(&entry->angles, &local);
            s_angle_pair facing;
            facing.heading = definition->heading;
            facing.elevation = 0.0f;
            vector3f forward;
            direction_from_angle_pair(&facing, &forward);
            matrix3x3 axes;
            axes.forward = forward;
            axes.left.i = forward.k * g_real_math_up3d->j - forward.j * g_real_math_up3d->k;
            axes.left.j = forward.i * g_real_math_up3d->k - forward.k * g_real_math_up3d->i;
            axes.left.k = forward.j * g_real_math_up3d->i - forward.i * g_real_math_up3d->j;
            axes.up = *g_real_math_up3d;
            vector3f_rotate_into_axes(&axes, &local, &local);
            if (1.0f > g_render_view_storage.view_context.sky_fog_opacity)
            {
                g_render_shader_state_dirty = true;
                shader_state_reset((s_render_reset_state *)g_reset_storage.data);
                s_object_marker marker;
                marker.matrix.position.x = local.i * 1023.875f + g_render_view_storage.camera.position.x;
                marker.matrix.position.y = local.j * 1023.875f + g_render_view_storage.camera.position.y;
                marker.matrix.position.z = local.k * 1023.875f + g_render_view_storage.camera.position.z;
                marker.matrix.forward.i = 0.0f - local.i;
                marker.matrix.forward.j = 0.0f - local.j;
                marker.matrix.forward.k = 0.0f - local.k;
                vector3f_get_any_perpendicular(&marker.matrix.forward, &marker.matrix.up);
                vector3f_normalize_get_length(&marker.matrix.up);
                lens_flare_queue_for_view(entry->tag, false, 3, 0, i, &marker.matrix.position, &marker.matrix.forward, (color3f const *)((byte const *)g_color_argb_white + 4), 1.0f - g_render_view_storage.view_context.sky_fog_opacity, 1.0f, 1.0f);
            }
        }
    }
}



extern void *g_placement_visible_node_count;
extern real const g_placement_default_leaf_radius;
real g_placement_octree_leaf_radius;
struct s_octree_output
{
    long node;
    point3f center;
};
s_octree_output g_placement_visible_cells[256];

class c_octree_radius_view_ab
{
public:
    void octree_gather_visible_leaves(short index, plane3f const *planes, real const *bounds, point3f const *center, real radius) const;
};
extern real const g_placement_default_search_radius;
real g_placement_octree_search_radius;
// The two radii are set when the program starts, as in the original.
static bool const initialize_octree_radii =
    (g_placement_octree_leaf_radius = g_placement_default_leaf_radius, g_placement_octree_search_radius = g_placement_default_search_radius, true);

// Collects the octree's cells that are near the camera and in view, for drawing the placed models.
// @retail 0x3f830
void __stdcall placement_octree_find_visible(byte const *tree, point3f const *center)
{
    byte *context = (byte *)g_visibility_camera_query.context;
    box3f original = *(box3f *)(context + 0xf4);
    box3f bounds = original;
    real radius = g_placement_octree_search_radius;
    real lower = center->x - radius;
    if (lower > original.x0) bounds.x0 = lower;
    real upper = center->x + radius;
    if (original.x1 > upper) bounds.x1 = upper;
    lower = center->y - radius;
    if (lower > original.y0) bounds.y0 = lower;
    upper = radius + center->y;
    if (original.y1 > upper) bounds.y1 = upper;
    lower = center->z - radius;
    if (lower > original.z0) bounds.z0 = lower;
    upper = center->z + radius;
    if (original.z1 > upper) bounds.z1 = upper;
    g_placement_visible_node_count = NULL;
    if (*(long const *)(tree + 0x20) > 0)
    {
        real scaled_radius = (real)*(long const *)(tree + 0xc) * 8.0f;
        dword scaled_bits = *(dword const *)&scaled_radius;
        real tree_radius = *(real const *)&scaled_bits * 0.5f;
        ((c_octree_radius_view_ab const *)tree)->octree_gather_visible_leaves( 0, (plane3f *)(context + 0x10c), (real *)&bounds,
            (point3f const *)tree, tree_radius);
    }
}

// Lists up to 256 leaves that overlap the search bounds and pass the view plane tests.
// @retail 0x3f970
void c_octree_radius_view_ab::octree_gather_visible_leaves(short index, plane3f const *planes, real const *bounds, point3f const *center, real radius) const
{
    byte const *tree = (byte const *)this;
    if (index == NONE) return;
    short const *children = (short const *)(*(byte *const *)(tree + 0x24) + index * 24);
    if (bounds[0] > center->x + radius || center->x - radius > bounds[1] ||
        bounds[2] > center->y + radius || center->y - radius > bounds[3] ||
        bounds[4] > center->z + radius || center->z - radius > bounds[5]) return;
    real delta = radius - g_placement_octree_leaf_radius;
    if (0.0001f > delta && delta > -0.0001f)
    {
        if (cube_is_outside_planes(planes, center, radius)) return;
        long count = (long)g_placement_visible_node_count;
        if (count < 256)
        {
            g_placement_visible_cells[count].node = index;
            g_placement_visible_cells[count].center = *center;
            g_placement_visible_node_count = (void *)(count + 1);
        }
        return;
    }
    real child_radius = radius * 0.5f;
    // Each of the eight child cells has a center of its own to match the original's code.
    {
        point3f child = { center->x - child_radius, center->y - child_radius, center->z - child_radius };
        ((c_octree_radius_view_ab const *)tree)->octree_gather_visible_leaves( children[0], planes, bounds, &child, child_radius);
    }
    {
        point3f child = { center->x - child_radius, center->y - child_radius, center->z + child_radius };
        ((c_octree_radius_view_ab const *)tree)->octree_gather_visible_leaves( children[1], planes, bounds, &child, child_radius);
    }
    {
        point3f child = { center->x - child_radius, center->y + child_radius, center->z - child_radius };
        ((c_octree_radius_view_ab const *)tree)->octree_gather_visible_leaves( children[2], planes, bounds, &child, child_radius);
    }
    {
        point3f child = { center->x - child_radius, center->y + child_radius, center->z + child_radius };
        ((c_octree_radius_view_ab const *)tree)->octree_gather_visible_leaves( children[3], planes, bounds, &child, child_radius);
    }
    {
        point3f child = { center->x + child_radius, center->y - child_radius, center->z - child_radius };
        ((c_octree_radius_view_ab const *)tree)->octree_gather_visible_leaves( children[4], planes, bounds, &child, child_radius);
    }
    {
        point3f child = { center->x + child_radius, center->y - child_radius, center->z + child_radius };
        ((c_octree_radius_view_ab const *)tree)->octree_gather_visible_leaves( children[5], planes, bounds, &child, child_radius);
    }
    {
        point3f child = { center->x + child_radius, center->y + child_radius, center->z - child_radius };
        ((c_octree_radius_view_ab const *)tree)->octree_gather_visible_leaves( children[6], planes, bounds, &child, child_radius);
    }
    {
        point3f child = { center->x + child_radius, center->y + child_radius, center->z + child_radius };
        ((c_octree_radius_view_ab const *)tree)->octree_gather_visible_leaves( children[7], planes, bounds, &child, child_radius);
    }
}



/* Returns a random fraction from 0 to 1. The double return type matches the original's code. */
PRIVATE __forceinline double random_unit_fraction(s_random_globals *random)
{
    return (real)random_next(&random->seed) * (1.0f / 65535.0f);
}

// Randomizes each particle's position, size, direction, jitter and lifetime in the first particle block.
// @retail 0x39a80
bool weather_particles_initialize(byte *state)
{
    *(real *)(state + 0x80) = 0.0f;
    state[0x86] = false;
    if (*(long *)(state + 0x64) > 0)
    {
        byte *group = *(byte **)(state + 0x68);
        for (long i = 0; i < *(long *)group; ++i)
        {
            byte *entry = *(byte **)(group + 4) + i * 0x14;
            real *motion = (real *)(*(byte **)(group + 0xc) + i * 0x20);
            *(long *)(entry + 0x10) = NONE;
            if ((0.0001f > *(real *)(state + 0x1c) && 0.0001f > *(real *)(state + 0x20)) ||
                *(real *)(state + 0x1c) > *(real *)(state + 0x20))
            {
                *(real *)(state + 0x1c) = 0.1f;
                *(real *)(state + 0x20) = 0.8f;
            }
            motion[6] = random_real_between(&g_random_seeds->seed, __FILE__, __LINE__, *(real *)(state + 0x1c), *(real *)(state + 0x20));
            motion[0] = (real)(random_unit_fraction(g_random_seeds) * *(real *)(state + 0x30));
            motion[1] = (real)(random_unit_fraction(g_random_seeds) * *(real *)(state + 0x34));
            motion[2] = (real)(random_unit_fraction(g_random_seeds) * *(real *)(state + 0x38));
            real length = (real)sqrt(length_sq3f((vector3f const *)motion));
            if (!(fabs(length) < 0.0001f))
                for (long component = 0; component < 3; ++component)
                    motion[component] *= 1.0f / length;
            *(real *)(entry + 0xc) = (real)(random_unit_fraction(g_random_seeds) *
                (*(real *)(state + 0x28) - *(real *)(state + 0x24)) + *(real *)(state + 0x24));
            motion[7] = 0.0f;
            if (0.0001f > *(real *)(state + 8)) *(real *)(state + 8) = 1.0f;
            if (0.0001f > *(real *)(state + 0xc)) *(real *)(state + 0xc) = 1.0f;
            if (0.0001f > *(real *)(state + 0x10)) *(real *)(state + 0x10) = 1.0f;
            real sample = (real)random_unit_fraction(g_random_seeds);
            *(real *)entry = (sample + sample - 1.0f) * *(real *)(state + 0x10);
            sample = (real)random_unit_fraction(g_random_seeds);
            *(real *)(entry + 4) = (sample + sample - 1.0f) * *(real *)(state + 8);
            sample = (real)random_unit_fraction(g_random_seeds);
            *(real *)(entry + 8) = (sample + sample - 1.0f) * *(real *)(state + 0xc);
            motion[3] = random_real_between(&g_random_seeds->seed, __FILE__, __LINE__, -1.0f, 1.0f);
            motion[4] = random_real_between(&g_random_seeds->seed, __FILE__, __LINE__, -1.0f, 1.0f);
            motion[5] = random_real_between(&g_random_seeds->seed, __FILE__, __LINE__, -1.0f, 1.0f);
        }
        state[0x86] = true;
    }
    *(real *)(state + 0x88) = 1.0f;
    return true;
}



real magnitude3d(vector3f const *v);

// Divides each vector by its length clamped to [0.0001, 10]. If both lengths exceed the minimum and
// the scaled dot product has magnitude below 0.9999, rotates by step times its arccosine and moves the
// clamped length toward the target by at most step. Otherwise each component changes by at most step.
// @retail 0x3e5a0
void vector3d_approach_direction_and_length(vector3f *current, vector3f const *target, real step)
{
    real a = PIN(magnitude3d(current), 0.0001f, 10.0f);
    real b = PIN(magnitude3d(target), 0.0001f, 10.0f);
    vector3f first, second;
    vector3f_scale(current, 1.0f / a, &first);
    vector3f_scale(target, 1.0f / b, &second);
    real dot = dot3f(&second, &first);
    if (fabs(dot) < 0.9999f && a > 0.0001f && b > 0.0001f)
    {
        real angle = (real)acos(dot) * step;
        vector3f axis;
        cross3f(&first, &second, &axis);
        vector3f_normalize_get_length(&axis);
        vector3d_rotate_about_axis(&first, &axis, (real)sin(angle), (real)cos(angle));
        sound_apply_limited_delta(&a, b - a, step);
        vector3f_scale(&first, a, current);
    }
    else
    {
        sound_apply_limited_delta(&current->i, target->i - current->i, step);
        // The separate delta_j and delta_k values match the original's code.
        real delta_j = target->j - current->j;
        sound_apply_limited_delta(&current->j, delta_j, step);
        real delta_k = target->k - current->k;
        sound_apply_limited_delta(&current->k, delta_k, step);
    }
}



extern dword g_render_frame_number;
/* For lights, the four bytes of data[0] indicate first person view, flag 0x20, a weapon attachment
   and flag 0x100000, which exempts the light from the normal fade beyond the limit. The next two
   32-bit values identify the light and its root object. For shadows both identify the caster.
   The last two values are full strength and size on screen. Ranking writes current strength instead. */
struct s_cached_input
{
    dword data[5];
};
/* Each entry persists across frames. The initial field holds the current strength and elapsed holds
   the signed change per update. The last_seen and created fields hold frame numbers. */
struct s_cached_input_entry
{
    s_cached_input input;
    real elapsed;
    real initial;
    dword last_seen;
    dword created;
};
struct s_cached_input_list
{
    s_cached_input_entry entries[32];
    long count;
};

struct s_masked_list;
struct s_light_shape_ab;
bool light_should_draw(long index, s_light_shape_ab *shape);
bool object_is_in_first_person_view(long object_index);
extern s_record_pool *g_lights;
void fade_list_update_entries(s_cached_input_list *state, s_cached_input const *inputs, long count);
long __stdcall fade_list_rank_and_fade(s_cached_input_list *state, s_cached_input *output, long limit, real step);
s_cached_input_list g_light_view_fade_table[4];

// Collects up to 128 lights and ranks the cached entries with a fade limit of three per view.
// @retail 0x31910
long __stdcall light_gather_visible(s_cached_input *output)
{
    long count = 0;
    long view = g_render_view_storage.view_context.player_index < 0 ? 0 : g_render_view_storage.view_context.player_index > 3 ? 3 : g_render_view_storage.view_context.player_index;
    byte *list = (byte *)g_visibility_camera_query.legacy_lists.filtered;
    long total = *(short *)(list + 4);
    for (long i = 0; i < total; ++i)
    {
        long index = (*(long **)(list + 0xc))[(short)i];
        byte shape[0x7c];
        if (index != NONE && light_should_draw(index, (s_light_shape_ab *)shape) && count < 128)
        {
            byte *entry = g_lights->data + (index & 0xffff) * 0x110;
            byte *definition = g_tag_instances[*(long *)(entry + 4) & 0xffff].bytes;
            long object = *(long *)(g_lights->data + (index & 0xffff) * 0x110 + 0x4c);
            long parent = object_get_root(object);
            point3f position = *(point3f *)(entry + 0x18);
            real radius = *(real *)(entry + 0x24);
            s_cached_input *result = &output[count];
            result->data[1] = index;
            result->data[2] = parent;
            result->data[3] = *(dword *)(entry + 0x100);
            real depth = g_render_view_storage.projection.camera.up.k * position.y + g_render_view_storage.projection.camera.right.k * position.x + g_render_view_storage.projection.camera.forward.k * position.z + g_render_view_storage.projection.camera.position.z;
            if (!(depth >= 0.0f)) depth = 0.0f - depth;
            if (!(depth > 0.1f)) depth = 0.1f;
            real score = (g_render_view_storage.projection.scale.y / depth) * radius * 2.0f;
            *(real *)&result->data[4] = score;
            long object_flag = object != NONE && g_object_headers->data[(object & 0xffff) * 12 + 3] == 2;
            ((byte *)result)[2] = (byte)object_flag;
            ((byte *)result)[0] = object_is_in_first_person_view(parent);
            ((byte *)result)[1] = (byte)((*(dword *)definition >> 5) & 1);
            ((byte *)result)[3] = (byte)((*(dword *)definition >> 20) & 1);
            ++count;
        }
    }
    fade_list_update_entries(&g_light_view_fade_table[view], output, count);
    return fade_list_rank_and_fade(&g_light_view_fade_table[view], output, 3, 0.01f);
}

// Brings the fading entries up to date with this frame's inputs: an entry found again takes the new values,
// one that was not seen is dropped, and a new one is added at full strength while there are fewer than 32.
// The mask of used inputs has 32 bits, so with more inputs a new one can be missed.
// @retail 0x4a7c0
void fade_list_update_entries(s_cached_input_list *state, s_cached_input const *inputs, long count)
{
    dword used = 0;
    s_cached_input_entry *entry = state->entries;
    for (long i = 0; i < state->count; ++i, ++entry)
    {
        for (long j = 0; j < count; ++j)
        {
            if (entry->input.data[1] == inputs[j].data[1])
            {
                entry->input = inputs[j];
                entry->last_seen = g_render_frame_number;
                used |= 1 << j;
                break;
            }
        }
    }
    for (long k = 0; k < state->count; ++k)
    {
        if (state->count > 0 && state->entries[k].last_seen != g_render_frame_number)
        {
            state->entries[k] = state->entries[state->count - 1];
            --state->count;
            --k;
        }
    }
    for (long n = 0; n < count; ++n)
    {
        if (state->count < 32 && !(used & (1 << n)))
        {
            state->entries[state->count].input = inputs[n];
            state->entries[state->count].last_seen = g_render_frame_number;
            state->entries[state->count].created = g_render_frame_number;
            state->entries[state->count].initial = *(real *)&state->entries[state->count].input.data[3];
            state->entries[state->count].elapsed = 0.0f;
            ++state->count;
            used |= 1 << n;
        }
    }
}


struct s_cutscene_globals;
extern s_cutscene_globals *g_cutscene_globals;
bool cutscene_is_playing(void);

static void swap_cached_input(s_cached_input_entry *a, s_cached_input_entry *b)
{
	s_cached_input_entry temporary = *a;
	*a = *b;
	*b = temporary;
}

// Copies all entries with their current strengths and returns the count. Cutscenes skip ranking and fading.
// The signed change in strength increases by step below full strength in the first limit slots.
// Beyond the limit it decreases by step for nonexempt entries above zero. Repeated tests match the original.
// @retail 0x4ac30
long __stdcall fade_list_rank_and_fade(s_cached_input_list *state, s_cached_input *output, long limit, real step)
{
	if (state->count > 0 && !cutscene_is_playing())
	{
		long first = 0;
		long last = state->count - 1;
		long requested = limit;
		if (limit > state->count) limit = state->count;
		bool found = false;
		long i;
		// Each first person light with flag 0x20 before the last slot swaps with slot zero
		// and reserves another slot. If none qualify, promote one first person entry.
		for (i = 0; last >= i; ++i)
		{
			s_cached_input_entry *entry = &state->entries[i];
			bool promote = false;
			if (last > i && ((bool *)&entry->input.data[0])[0]) promote = ((bool *)&entry->input.data[0])[1];
			if (promote)
			{
				swap_cached_input(entry, state->entries);
				++first;
				found = true;
			}
		}
		if (!found)
		{
			for (i = first; i <= last; ++i)
			{
				if (*(byte *)&state->entries[i].input.data[0])
				{
					swap_cached_input(&state->entries[i], &state->entries[first]);
					++first;
					break;
				}
			}
		}
		// When over budget, start new weapon lights outside the reserved slots at zero strength.
		if (state->count > requested)
		{
			for (i = first; last >= i; ++i)
			{
				s_cached_input_entry *entry = &state->entries[i];
				if (last >= i && ((byte *)&entry->input.data[0])[2] && entry->created == g_render_frame_number)
				{
					entry->initial = 0.0f;
					swap_cached_input(entry, &state->entries[last--]);
					--i;
				}
			}
		}
		// Group by object and move unprotected adjacent duplicates to the end before sorting by size.
		// The scan skips the entry swapped in from the end.
		fade_list_sort_range(first, (s_fade_list_sort_view *)state->entries, 1, last);
		for (i = first; i <= last; ++i)
		{
			s_cached_input_entry *entry = &state->entries[i];
			if (i > 0 && entry->input.data[2] != -1 && entry->input.data[2] == state->entries[i - 1].input.data[2] && !((byte *)&entry->input.data[0])[3])
			{
				entry->initial = 0.0f;
				entry->elapsed = 0.0f - step;
				swap_cached_input(entry, &state->entries[last--]);
			}
		}
		fade_list_sort_range(first, (s_fade_list_sort_view *)state->entries, 2, last);
		if (state->count > 0 && requested < state->count)
		{
			for (i = state->count - 1; i >= limit; --i)
			{
				s_cached_input_entry *entry = &state->entries[i];
				if (!((byte *)&state->entries[i].input.data[0])[3] && state->entries[i].initial > 0.0f)
				{
					state->entries[i].elapsed -= step;
					entry->initial = state->entries[i].elapsed + state->entries[i].initial;
					state->entries[i].initial = PIN(state->entries[i].initial, 0.0f, *(real *)&state->entries[i].input.data[3]);
				}
				else state->entries[i].elapsed = 0.0f;
			}
		}
		for (i = 0; i < limit; ++i)
		{
			s_cached_input_entry *entry = &state->entries[i];
			if (*(real *)&state->entries[i].input.data[3] > state->entries[i].initial)
			{
				state->entries[i].elapsed += step;
				entry->initial += entry->elapsed;
				state->entries[i].initial = PIN(state->entries[i].initial, 0.0f, *(real *)&state->entries[i].input.data[3]);
			}
			else state->entries[i].elapsed = 0.0f;
		}
	}
	for (long i = 0; i < state->count; ++i)
	{
		output[i] = state->entries[i].input;
		*(real *)&output[i].data[3] = state->entries[i].initial;
	}
	return state->count;
}


/* Each view tracks the positions, fades and drift of three fog layers. */
struct s_motion_view
{
    point3f positions[3];
    real fades[3];
    byte unknown30[0xc];
    real depths[3];
    point3f camera;
    point2f offsets[3];
    real sizes[3];
    real phase;
    byte unknown7c[8];
    real time;
    vector3f jitter[3];
    real maximum_speeds[3];
};

struct s_motion_layers
{
    byte unknown00[0x18];
    real times[3];
    vector3f velocities[3];
    real sizes[3];
    byte unknown54[0x24];
    real nearest;
    real farthest;
    byte unknown80[8];
    real strengths[3];
    struct
    {
        dword cycle : 1;
        dword reset_times : 1;
        dword scale_size : 1;
    } flags;
    byte unknown98[0x24];
    real inertias[3];
    s_motion_view views[4];
};

/* A weather definition groups particle volumes and fog layers with the wind that moves them. */
struct s_motion_definition
{
    s_motion_state_groups groups;
    s_vector_perturbation wind;
};

typedef char assert_motion_view_size[(sizeof(s_motion_view) == 0xb8) ? 1 : -1];
typedef char assert_motion_layers_size[(sizeof(s_motion_layers) == 0x3a8) ? 1 : -1];
typedef char assert_motion_definition_step[(offsetof(s_motion_definition, wind.step) == 0xa8) ? 1 : -1];

/* Takes a point through a matrix's scale, axes and position, as transform4x3f_apply_point does. */
static inline void transform_point(transform4x3f const *matrix, point3f const *point, point3f *out)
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
    out->x = matrix->forward.i * x + matrix->left.i * y + matrix->up.i * z + matrix->position.x;
    out->y = matrix->forward.j * x + matrix->left.j * y + matrix->up.j * z + matrix->position.y;
    out->z = matrix->forward.k * x + matrix->left.k * y + matrix->up.k * z + matrix->position.z;
}

/* Moves the value randomly by up to step in either direction and clamps it to [-1, 1]. */
static inline void jitter_value(real *value, real step)
{
    *value = real_random_step_clamped(*value, step, -1.0f, 1.0f);
}

// Moves three fog layers with the camera and wind. Cycling layers wrap as the camera moves forward
// or backward and fade at both ends of the depth range. Views share velocities but keep separate offsets.
// @retail 0x37260
bool __stdcall weather_fog_layers_update(byte *state, real step, byte const *parameters)
{
    s_motion_layers *layers = (s_motion_layers *)state;
    s_motion_definition const *definition = (s_motion_definition const *)parameters;
    long view_index = g_frame_storage.index;
    layers->views[view_index].time = g_weather_fade_current;
    bool cycle = layers->flags.cycle;
    bool reset_times = layers->flags.reset_times;
    bool scale_size = layers->flags.scale_size;
    point3f previous = layers->views[view_index].camera;
    layers->views[view_index].camera = g_frame_storage.camera.position;
    vector3f moved;
    moved.i = layers->views[view_index].camera.x - previous.x;
    moved.j = layers->views[view_index].camera.y - previous.y;
    moved.k = layers->views[view_index].camera.z - previous.z;
    real travel = g_frame_storage.camera.forward.i * moved.i + g_frame_storage.camera.forward.j * moved.j + g_frame_storage.camera.forward.k * moved.k;
    real range = layers->farthest - layers->nearest;
    if (reset_times)
    {
        layers->times[0] = 0.25f;
        layers->times[1] = 0.5f;
        layers->times[2] = 0.75f;
    }
    if (cycle)
    {
        real phase = travel / range + layers->views[view_index].phase;
        phase -= (real)(long)phase;
        layers->views[view_index].phase = phase;
        if (phase < 0.0f)
            layers->views[view_index].phase = phase + 1.0f;
    }
    for (long i = 0; i < 3; ++i)
    {
        real distance;
        if (cycle)
        {
            if (layers->views[view_index].phase > layers->times[i])
                layers->views[view_index].depths[i] = layers->times[i] + 1.0f - layers->views[view_index].phase;
            else
                layers->views[view_index].depths[i] = layers->times[i] - layers->views[view_index].phase;
            distance = layers->views[view_index].depths[i] * range + layers->nearest;
            real centered = layers->views[view_index].depths[i] * 2.0f - 1.0f;
            real fade = 1.0f - centered * centered;
            layers->views[view_index].fades[i] = fade * layers->strengths[i];
        }
        else
        {
            layers->views[view_index].depths[i] = layers->times[i];
            distance = layers->views[view_index].depths[i] * range + layers->nearest;
            layers->views[view_index].fades[i] = layers->strengths[i];
        }
        real half_angle = g_frame_storage.camera.angle * 0.5f;
        real radius = (real)(tan(half_angle) * distance);
        point3f *position = &layers->views[view_index].positions[i];
        point3f old = *position;
        vector3f *jitter = &layers->views[view_index].jitter[i];
        point3f center;
        real_point3d_set(&center, 0.0f, 0.0f, 0.0f - distance);
        transform_point(&g_frame_storage.transform, &center, position);
        real jitter_step = definition->wind.step;
        jitter_value(&jitter->k, jitter_step);
        jitter_value(&jitter->i, jitter_step);
        jitter_value(&jitter->j, jitter_step);
        vector3f const *jitter_force = &definition->wind.jitter_force;
        vector3f change;
        change.i = jitter_force->i * jitter->i + definition->wind.velocity.i;
        change.j = jitter_force->j * jitter->j + definition->wind.velocity.j;
        change.k = jitter_force->k * jitter->k + definition->wind.velocity.k - definition->wind.gravity;
        if (layers->inertias[i] > 0.0001f)
            vector3f_scale(&change, 1.0f / layers->inertias[i], &change);
        vector3f *velocity = &layers->velocities[i];
        vector3f_add(velocity, &change, velocity);
        if (magnitude3d(&layers->velocities[i]) > layers->views[view_index].maximum_speeds[i])
        {
            normalize3d(&layers->velocities[i]);
            vector3f_scale(&layers->velocities[i], layers->views[view_index].maximum_speeds[i], &layers->velocities[i]);
        }
        if (scale_size)
            layers->views[view_index].sizes[i] = layers->sizes[i] * radius;
        else
            layers->views[view_index].sizes[i] = layers->sizes[i];
        point3f advanced;
        point_offset_along_vector(&old, &layers->velocities[i], step, &advanced);
        point3f from, to;
        transform_point((transform4x3f const *)g_frame_storage.projection, &advanced, &from);
        transform_point((transform4x3f const *)g_frame_storage.projection, position, &to);
        from.y = 0.0f - from.y;
        to.y = 0.0f - to.y;
        layers->views[view_index].offsets[i].x += to.x - from.x;
        layers->views[view_index].offsets[i].y += to.y - from.y;
    }
    return true;
}


struct s_motion_material_entry
{
    byte unknown00[0x24];
    long state_index;
    byte unknown28[0x60];
};

struct s_motion_cluster
{
    byte unknown00[0x76];
    short fog_index;
    byte unknown78[0x14];
    long portal_count;
    short const *portals;
    byte unknown94[0x1c];
};

struct s_motion_portal
{
    short clusters[2];
    long plane_index;
    byte unknown08[0x1c];
};

struct s_motion_collision
{
    byte unknown00[0xc];
    plane3f const *planes;
};

struct s_motion_material_map
{
    byte unknown00[0x18];
    s_motion_collision const *collision;
    byte unknown1c[0x44];
    s_motion_portal const *portals;
    byte unknown64[0x20];
    long count;
    s_motion_material_entry *entries;
    byte unknown8c[0x14];
    s_motion_cluster const *clusters;
};

real g_weather_update_time;

// Resets every weather definition the map uses and sets the weather to full strength.
// @retail 0x36ab0
void weather_initialize(void)
{
    s_motion_material_map *map = (s_motion_material_map *)g_loaded_level_section;
    long i = 0;
    if (map->count > 0)
    {
        do
        {
            s_motion_material_entry *entry = (s_motion_material_entry *)((byte *)map->entries + i * 0x88);
            // Written this way to match the original's code.
            long index = *(long const volatile *)&entry->state_index;
            if (index != NONE)
                weather_definition_initialize((s_motion_state_groups *)g_tag_instances[index & 0xffff].bytes);
            ++i;
        } while (i < map->count);
    }
    g_weather_fade_current = 1.0f;
    g_weather_fade_target = 1.0f;
    g_weather_stopped = 0;
    g_weather_fade_mode = 0;
    g_weather_fade_rate = 0.0f;
    g_weather_update_time = 0.0f;
}


real object_attachment_get_scale(long object_index, long attachment_index);
bool object_get_tint_color(long object_index, long index, point3f *out);
void light_beam_queue_draw(long a, long b, point3f const *position, vector3f const *first,
    vector3f const *second, real scale, real width, vector3f const *third);
void liquid_queue_draw(byte type, long a, long b, long c, point3f const *position,
    point3f const *endpoint, vector3f const *first, vector3f const *second, real opacity);
byte g_attached_flares_over_maximum;

/* An attachment of an object's definition. type is the tag group: 0x6c656e73 ("lens") is a lens flare,
   0x4d475332 ("MGS2") a sprite beam and 0x7464746c ("tdtl") a liquid. */
struct s_attached_render_entry
{
    dword type;
    long tag;
    long marker;
    short color_index;
    byte unknown0e[10];
};

void __stdcall object_widgets_submit_for_draw(long object_index, short group, dword flags);
void __stdcall object_submit_attachments(short type, long object_index);

// Submits widgets and attached effects for this object, its following siblings and their descendants.
// @retail 0x41c20
void __stdcall object_submit_attachments_recursive(short type, long object_index, long value)
{
    while (true)
    {
        byte *object = ((s_scalar_object_header *)g_object_headers->data)[object_index & 0xffff].object;
        object_widgets_submit_for_draw(object_index, type, (dword)value);
        object_submit_attachments(type, object_index);
        long next = *(long *)(object + 0x10);
        if (next != NONE)
            object_submit_attachments_recursive(type, next, value);
        long sibling = *(long *)(object + 0xc);
        if (sibling == NONE)
            return;
        object_index = sibling;
    }
}

struct s_visible_object_list_view
{
    long unknown00;
    short count;
    short unknown06;
    short const *values;
    long const *indices;
};

struct s_visible_lists_view
{
    byte unknown00[0x14];
    s_visible_object_list_view *objects;
};

// Submits the widgets and attached effects of every object in the view's list.
// @retail 0x41c80
void visible_objects_submit_attachments(short type, s_visible_lists_view const *state)
{
    s_visible_object_list_view const *objects = state->objects;
    long i = 0;
    if (objects->count > 0)
    {
        do
        {
            object_submit_attachments_recursive(type, objects->indices[(short)i], objects->values[(short)i]);
            objects = state->objects;
            ++i;
        } while (i < objects->count);
    }
}

// For type 0, queues lens flares, sprite beams and liquids at the object's attachment markers.
// Only the first 64 flare markers are tried, even if some flares fail the visibility checks.
// @retail 0x41980
void __stdcall object_submit_attachments(short type, long object_index)
{
    s_object_marker markers[65];
    color3f color;
    
    if (type == 0)
    {
        byte *object = (byte *)((s_scalar_object_header *)g_object_headers->data)[object_index & 0xffff].object;
        byte *definition = g_tag_instances[*(long *)object & 0xffff].bytes;
        long added = 0;
        for (long i = 0; i < *(long *)(definition + 0x94); ++i)
        {
            s_attached_render_entry *entry = ((s_attached_render_entry *)*(byte **)(definition + 0x98)) + i;
            if ((entry->type == 0x6c656e73 || entry->type == 0x4d475332 || entry->type == 0x7464746c) && entry->tag != NONE)
            {
                long marker = entry->marker;
                long count = object_find_markers(object_index, marker, markers, 65, false);
                real amount = object_attachment_get_scale(object_index, i);
                color = *(color3f const *)g_color_rgb_white;
                if (entry->color_index)
                    object_get_tint_color(object_index, entry->color_index, (point3f *)&color);
                for (long j = 0; j < count; ++j)
                {
                    if (entry->type == 0x6c656e73)
                    {
                        if (added < 64)
                        {
                            byte *tag = g_tag_instances[entry->tag & 0xffff].bytes;
                            real scale = 1.0f;
                            if (tag[0x28] & 0x40)
                                scale = markers[j].matrix.scale;
                            lens_flare_queue_for_view(entry->tag, object_is_in_first_person_view(object_index), 0, object_index & 0xffff, added, &markers[j].matrix.position, &markers[j].matrix.forward, &color, 1.0f, amount, scale);
                            ++added;
                        }
                        else
                        {
                            if (!g_attached_flares_over_maximum)
                                g_attached_flares_over_maximum = true;
                            break;
                        }
                    }
                    else if (entry->type == 0x4d475332)
                    {
                        byte *tag = g_tag_instances[entry->tag & 0xffff].bytes;
                        real scale = 1.0f;
                        if (*(long *)(tag + 8) > 0 && (**(byte **)(tag + 12) & 0x20))
                            scale = markers[j].matrix.scale;
                        light_beam_queue_draw(object_index, entry->tag, &markers[j].matrix.position, &markers[j].matrix.forward,
                            &markers[j].matrix.up, scale, amount, (vector3f *)&color);
                    }
                    else if (entry->type == 0x7464746c)
                        liquid_queue_draw(0, object_index, entry->tag, NONE, &markers[j].matrix.position,
                            NULL, &markers[j].matrix.forward, &markers[j].matrix.up, 1.0f);
                }
            }
        }
    }
}

void object_center_and_radius(dword handle, point3f *position, long *out);

PRIVATE __forceinline real object_view_distance(point3f const *position)
{
    real x = position->x - g_render_view_storage.camera.position.x;
    real y = position->y - g_render_view_storage.camera.position.y;
    real z = position->z - g_render_view_storage.camera.position.z;
    return (real)sqrt(z * z + y * y + x * x) * g_render_view_storage.camera.scale;
}

// Gets shadow opacity by distance. A dead biped with a shadow replaces that opacity with a fade from
// two to three seconds after death. Biped transparency and the unit fade can reduce it further.
// An attached object without a shadow tries its root. Creatures set out_special for a ground quad.
// @retail 0x3d7f0
bool __stdcall object_get_shadow_opacity(long object_index, real *out_alpha, bool *out_special)
{
    bool result;
    s_scalar_object_header *header = &((s_scalar_object_header *)g_object_headers->data)[object_index & 0xffff];
    byte **object_slot = &header->object;
    byte *object = *object_slot;
    s_object_definition *definition = (s_object_definition *)g_tag_instances[*(long *)object & 0xffff].bytes;
    long kind = *(signed char *)(object + 0xaa);
    real alpha = 0.0f;
    if (!(object[6] & 1))
    {
        byte first_output, opacity;
        switch (definition->lightmap_shadow_mode)
        {
        case 0:
            if (kind == 0 || kind == 1)
            {
                point3f position;
                long region;
                object_center_and_radius(object_index, &position, &region);
                object_get_distance_fades(object_index, object_view_distance(&position), &first_output, &opacity);
                alpha = opacity * 0.003921568859368563f;
            }
            break;
        case 2:
        {
            point3f position = *(point3f *)(*object_slot + 0x30);
            object_get_distance_fades(object_index, object_view_distance(&position), &first_output, &opacity);
            alpha = opacity * 0.003921568859368563f;
            break;
        }
        }
    }
    result = alpha > 0.0f;
    if (result && kind == 0)
    {
        if (TEST_FIELD_BIT(((s_object_flags_10a *)object)->has_died))
        {
            real elapsed = (g_game_time_globals->game_time - *(long *)(object + 0xbc)) * g_game_time_globals->rate - 2.0f;
            alpha = 1.0f - elapsed;
            if (alpha < 0.0f) alpha = 0.0f;
            else if (alpha > 1.0f) alpha = 1.0f;
            result = alpha > 0.0f;
        }
        // The fade is read from the object at each use to match the original's code.
        if (PIN(*(real *)(((s_scalar_object_header *)g_object_headers->data)[object_index & 0xffff].object + 0x2b0), 0.0f, 1.0f) ==
            *(real *)(((s_scalar_object_header *)g_object_headers->data)[object_index & 0xffff].object + 0x2b0))
            alpha *= 1.0f - *(real *)(((s_scalar_object_header *)g_object_headers->data)[object_index & 0xffff].object + 0x2b0);
    }
    if (!result && *(long *)(object + 0x14) != NONE)
        result = object_get_shadow_opacity(object_get_root(object_index), &alpha, out_special);
    header = &((s_scalar_object_header *)g_object_headers->data)[object_index & 0xffff];
    if ((1 << ((byte *)header)[3]) & 3)
    {
        bool active = false;
        real fade = 0.0f;
        real *fade_target = &fade;
        real *const &kept_fade = fade_target;
        bool *active_out = &active;
        bool *const &kept_active = active_out;
        unit_get_function_value(object_index, 0x11000088, kept_fade, kept_active);
        alpha *= 1.0f - fade;
        if (alpha <= 0.0f)
            result = false;
    }
    *out_alpha = alpha;
    *out_special = kind == 12;
    return result;
}

s_cached_input_list g_shadow_view_fade_table[4];

// Ranks up to 32 shadow casters with a fade limit of four. Mode 0 accepts any flags, mode 1 requires
// 0x4000 and mode 2 requires 0x8000. The fourth flag byte used by the fade list is left untouched.
// @retail 0x33400
long shadow_gather_casters(byte const *list, s_cached_input *output, long mode)
{
    long selected = 0;
    long view = g_render_view_storage.view_context.player_index < 0 ? 0 : g_render_view_storage.view_context.player_index > 3 ? 3 : g_render_view_storage.view_context.player_index;
    long count = *(short const *)(list + 4);
    for (long i = 0; i < count; ++i)
    {
        long object_index = (*(long const **)(list + 0xc))[(short)i];
        word flags = (*(word const **)(list + 8))[(short)i];
        if (mode == 0 || (mode == 1 && (flags & 0x4000)) || (mode == 2 && (flags & 0x8000)))
        {
            real alpha;
            bool special;
            if (object_get_shadow_opacity(object_index, &alpha, &special) && selected < 32)
            {
                byte *object = ((s_scalar_object_header *)g_object_headers->data)[object_index & 0xffff].object;
                point3f position = *(point3f *)(object + 0x30);
                real radius = *(real *)(object + 0x3c);
                s_cached_input *entry = &output[selected];
                entry->data[1] = object_index;
                entry->data[2] = object_index;
                *(real *)&entry->data[3] = alpha;
                real depth = g_render_view_storage.projection.camera.up.k * position.y + g_render_view_storage.projection.camera.right.k * position.x + g_render_view_storage.projection.camera.forward.k * position.z + g_render_view_storage.projection.camera.position.z;
                if (!(depth >= 0.0f)) depth = 0.0f - depth;
                if (!(depth > 0.1f)) depth = 0.1f;
                *(real *)&entry->data[4] = (g_render_view_storage.projection.scale.y / depth) * radius * 2.0f;
                ((byte *)entry)[0] = object_is_in_first_person_view(object_index);
                ((byte *)entry)[2] = 0;
                ((byte *)entry)[1] = 0;
                ++selected;
            }
        }
    }
    fade_list_update_entries(&g_shadow_view_fade_table[view], output, selected);
    return fade_list_rank_and_fade(&g_shadow_view_fade_table[view], output, 4, 0.005f);
}

struct s_sort_record;
/* A placement record's first byte indexes the scenario's tag reference block at offset 0x37c. */
struct s_placement_tag_reference
{
    dword group_tag;
    long tag_index;
};
typedef bool (__stdcall *t_41640_fill)(long, void *, long, long, long, void *, s_sort_record *);
typedef void (__stdcall *t_41640_draw)(long, long, long, long, long, dword, byte *);
bool __stdcall placement_model_fill_record(long, long, long, long, long, long, s_sort_record *);
bool __stdcall placement_geometry_fill_record(long, long, long, long, long, long, s_sort_record *);
bool __stdcall placement_quads_fill_record(long, long, long, long, long, long, s_sort_record *);
void __stdcall placement_draw_models(long, long, long, long, long, dword, byte *);
void __stdcall placement_draw_flat_shapes(long, long, long, long, long, dword, byte *);
void __stdcall placement_draw_quads(long, long, long, long, long, dword, byte *);
void __stdcall draw_placement_type_4(long, long, long, long, long, dword, byte *);

// Draws the sixth placement type. It does the same as draw_placement_type_4.
void __stdcall draw_placement_type_5(long tag, long context, long first, long second,
    long third, dword handle, byte *material);

void render_queue_add_material(short group, long tag, real distance, long level, long kind,
    dword and_mask, dword or_mask, t_41640_fill fill, dword value, void *context);
point3f *placement_unpack_position(dword a, dword b, dword c, point3f *out);
struct s_frustum_set_view;
bool frustum_set_test_sphere(s_frustum_set_view const *set, long section_index,
    point3f const *center, real radius, bool *contained);
real distance3d(point3f const *a, point3f const *b);
real g_placement_draw_distance_table[3];
struct s_visible_cluster_bits_view;
bool visibility_cluster_is_visible(long index, s_visible_cluster_bits_view const *data);

// Queues placed models in visible octree cells with loaded geometry and a visible cluster and sphere.
// The distance to the sphere's center minus its radius must be below the limit for its class.
// @retail 0x41640
void placement_submit_visible(void)
{
    t_41640_fill fill[6] = { (t_41640_fill)placement_model_fill_record, (t_41640_fill)placement_geometry_fill_record,
        (t_41640_fill)placement_geometry_fill_record, (t_41640_fill)placement_quads_fill_record,
        (t_41640_fill)placement_quads_fill_record, (t_41640_fill)placement_quads_fill_record };
    t_41640_draw draw[6] = { placement_draw_models, placement_draw_flat_shapes, placement_draw_flat_shapes,
        placement_draw_quads, draw_placement_type_4, draw_placement_type_5 };
    byte *table = placement_table_get();
    if (!g_render_placements_enabled) return;
    byte *definitions = (byte *)g_scenario;
    union
    {
        dword value;
        struct { dword view : 8; dword record : 22; dword distance : 2; } fields;
    } handle;
    for (long view = 0; view < (long)g_placement_visible_node_count; ++view)
    {
        s_octree_output *node = &g_placement_visible_cells[view];
        byte *range = *(byte **)(table + 0x24) + node->node * 24;
        handle.fields.view = view;
        for (long i = 0; i < *(short *)(range + 0x12); ++i)
        {
            long record_index = *(long *)(range + 0x14) + i;
            byte *record = *(byte **)(table + 0x1c) + record_index * 24;
            s_geometry_block_info *block = (s_geometry_block_info *)(*(byte **)(table + 0x14)
                + *(short *)(record + 6) * 0x2c);
            signed char definition_index = record[0];
            if (definition_index < 0 || definition_index >= *(long *)(definitions + 0x378)
                || *(short *)(record + 0xa) <= 0 || !geometry_cache_block_acquire(block, 3)) continue;
            s_placement_tag_reference const *reference =
                &(*(s_placement_tag_reference **)(definitions + 0x37c))[(signed char)record[0]];
            if (reference->tag_index == NONE) continue;
            long part_index = record[1];
            byte *definition = g_tag_instances[reference->tag_index & 0xffff].bytes;
            if (part_index >= *(long *)(definition + 0x10)) continue;
            byte *part = *(byte **)(definition + 0x14) + part_index * 20;
            long instance = record[2];
            if (instance >= *(long *)(part + 0xc)) continue;
            byte *entry = *(byte **)(part + 0x10) + instance * 40;
            long material_index = entry[4];
            if (material_index >= *(long *)definition) continue;
            long material = (*(long **)(definition + 4))[material_index * 2 + 1];
            if (material == NONE) continue;
            dword packed = *(dword *)(record + 0x14);
            point3f decoded;
            point3f position = *placement_unpack_position(packed & 0x3ff, (packed >> 10) & 0x3ff, packed >> 20, &decoded);
            real radius = record[3] * 0.0313725508749485f;
            position.x = node->center.x - 4.0f + position.x;
            position.y = node->center.y - 4.0f + position.y;
            position.z = node->center.z - 4.0f + position.z;
            short section = *(short *)(record + 4);
            if (section == NONE || !visibility_cluster_is_visible(section, (s_visible_cluster_bits_view const *)&g_visibility_camera_query)) continue;
            long frustum = ((signed char *)g_visibility_camera_query.indices)[section];
            bool contained = false;
            if (frustum_set_test_sphere((s_frustum_set_view *)g_visibility_camera_query.context, frustum,
                    &position, radius, &contained))
            {
                long distance_class = entry[9];
                if (g_placement_draw_distance_table[distance_class] > distance3d(&g_render_view_storage.camera.position, &position) - radius)
                {
                    handle.fields.record = *(long *)(range + 0x14) + i;
                    handle.fields.distance = distance_class;
                    render_queue_add_material(0, material, 10000.0f, 0, NONE, NONE, 0,
                        fill[part[4]], (dword)draw[part[4]], (void *)handle.value);
                }
            }
        }
    }
}

void light_build_projection_constants(s_view_source *source, s_view_result *result, s_view_camera *camera,
    s_view_flags *flags, vector3f const *first, vector3f const *second, real scale,
    long *mode, vector4f *old_first, vector4f *old_second);
bool view_project_sphere(s_view const *view, point3f const *point, s_bounds3d *bounds, real radius);
struct short_rect { short v0, v1, v2, v3; };
struct short_rect_pair { short_rect a, b; };
struct s_display_setup
{
    byte flag;
    short_rect_pair screen_rectangles;
};
extern s_display_setup g_render_display_setup;

PRIVATE __forceinline real light_clamp_value(real value, real lower, real upper)
{
    return value < lower ? lower : value > upper ? upper : value;
}

void matrix4x3_from_forward_and_up(transform4x3f *out, vector3f const *forward, vector3f const *up);
extern vector3f *g_real_math_down3d;
struct s_collision_test_result
{
    long type;
    real t;
    point3f point;
    byte unknown14[0x24 - 0x14];
    short surface_type_index;
    byte unknown26[0x5c - 0x26];
};
bool __stdcall collision_trace_line(long flags, point3f const *point, vector3f const *vector,
    long ignore_object_index, long ignore_unit_index, s_collision_test_result *result);

// Orients a corner with the object and lifts it 0.001 units above its position relative to the hit point.
PRIVATE __forceinline void shadow_corner(transform4x3f const *matrix, point3f const *offset, point3f const *origin,
    point3f *corner)
{
    real x = offset->x;
    real y = offset->y;
    real z = offset->z;
    if (matrix->scale != 1.0f)
    {
        x = matrix->scale * x;
        y = matrix->scale * y;
        z = matrix->scale * z;
    }
    real rx = matrix->forward.i * x;
    rx += matrix->up.i * z;
    rx += matrix->left.i * y;
    corner->x = rx + matrix->position.x;
    real ry = matrix->up.j * z;
    ry += matrix->left.j * y;
    ry += matrix->forward.j * x;
    corner->y = ry + matrix->position.y;
    real rz = matrix->up.k * z;
    rz += matrix->left.k * y;
    rz += matrix->forward.k * x;
    corner->z = rz + matrix->position.z;
    vector3f_add((vector3f const *)corner, (vector3f const *)origin, (vector3f *)corner);
    corner->z += 0.001f;
}

// For opacity above 0.05, casts a ray one unit down from the object's center. The quad follows the
// object's orientation at the hit point and fades with hit distance. As in the original, the second
// and third corners use the height of the fourth.
// @retail 0x32ce0
void shadow_draw_ground_quad(long object_index, real opacity)
{
    s_collision_test_result collision;
    byte const *object = ((s_scalar_object_header *)g_object_headers->data)[object_index & 0xffff].object;
    collision.surface_type_index = NONE;
    if (opacity > 0.05f && collision_trace_line(0x4800001, (point3f const *)(object + 0x30),
            g_real_math_down3d, NONE, NONE, &collision))
    {
        real radius = *(real const *)(object + 0x3c) * 0.35f;
        transform4x3f matrix;
        matrix4x3_from_forward_and_up(&matrix, (vector3f const *)(object + 0x70),
            (vector3f const *)(object + 0x7c));
        point2f const offsets[4] = { { -1.0f, -1.0f }, { 1.0f, -1.0f }, { 1.0f, 1.0f }, { -1.0f, 1.0f } };
        point3f corners[4];
        long i = 0;
        while (i < 4)
        {
            corners[i].x = offsets[i].x * radius;
            corners[i].y = offsets[i].y * radius;
            corners[i].z = 0.0f;
            shadow_corner(&matrix, &corners[i], &collision.point, &corners[i]);
            ++i;
        }
        color4f color;
        color.red = 1.0f;
        color.green = 1.0f;
        color.blue = 1.0f;
        color.alpha = (1.0f - collision.t) * opacity;
        D3DDevice::Begin(D3DPT_QUADLIST);
        D3DDevice_SetVertexData4f(9, color.red, color.green, color.blue, color.alpha);
        D3DDevice_SetVertexData2f(3, 0.0f, 0.0f);
        D3DDevice_SetVertexData4f(D3DVSDE_POSITION, corners[0].x, corners[0].y, corners[0].z, 1.0f);
        D3DDevice_SetVertexData2f(3, 0.0f, 1.0f);
        D3DDevice_SetVertexData4f(D3DVSDE_POSITION, corners[1].x, corners[1].y, corners[3].z, 1.0f);
        D3DDevice_SetVertexData2f(3, 1.0f, 1.0f);
        D3DDevice_SetVertexData4f(D3DVSDE_POSITION, corners[2].x, corners[2].y, corners[3].z, 1.0f);
        D3DDevice_SetVertexData2f(3, 1.0f, 0.0f);
        D3DDevice_SetVertexData4f(D3DVSDE_POSITION, corners[3].x, corners[3].y, corners[3].z, 1.0f);
        D3DDevice::End();
    }
}

struct s_light_source_frame
{
    point3f position;
    point3f endpoint;
    real clip_distance;
    point3f field_1c;
    vector3f forward;
    vector3f up;
    real radius;
    byte unknown44[0xc];
    vector3f first;
    vector3f second;
    real intensity;
    real field_6c;
    real field_70;
    real shadow_opacity;
    real shadow_resolution_scale;
    real fade;
    real limit;
    real shadow_filter_fade;
};

typedef char frame_size_check[(sizeof(s_light_source_frame) == 0x88) ? 1 : -1];

struct s_view_clip_bounds
{
    byte unknown00[4];
    transform4x3f matrix;
    byte unknown38[0x70 - 0x38];
    real near_distance;
    byte unknown74[0x88 - 0x74];
    real far_distance;
    byte unknown8c[0xa0 - 0x8c];
    box2f clip;
};

struct s_view_clip_context
{
    short group_count;
    byte unknown02[2];
    s_view_clip_bounds view;
};

typedef char clip_offset_check[(offsetof(s_view_clip_context, view.clip) == 0xa4) ? 1 : -1];

PRIVATE inline real clip_to_screen_x(short_rect const *screen, s_view_clip_context const *context, real x)
{
    return (screen->v3 - screen->v1) * (x - context->view.clip.x0) / (context->view.clip.x1 - context->view.clip.x0) + screen->v1;
}

PRIVATE inline real clip_to_screen_y(short_rect const *screen, s_view_clip_context const *context, real y)
{
    return (screen->v2 - screen->v0) * (y - context->view.clip.y0) / (context->view.clip.y1 - context->view.clip.y0) + screen->v0;
}

PRIVATE inline void screen_light_bounds(real *bounds, short_rect const *screen, s_view_clip_context const *context)
{
    bounds[0] = screen->v1;
    bounds[1] = screen->v3;
    bounds[2] = screen->v0;
    bounds[3] = screen->v2;
    bounds[4] = 0.0f - context->view.far_distance;
    bounds[5] = 0.0f - context->view.near_distance;
}

// Sets the light's colors, constants, screen bounds and shader for the following passes.
// Uses the whole viewport if the projected sphere gives no usable overlap or there is no light record.
// @retail 0x4a1e0
void light_begin_rendering(long resource_index, s_view_source *source, s_view_camera *camera,
    s_view_flags *flags, real unused_scale, bool enabled, real scale)
{
    /* Written this way to match the original's code. */
    real *unused_scale_reference = &unused_scale;
    byte *resource;
    if (resource_index == NONE)
        resource = 0;
    else
        resource = g_lights->data + (resource_index & 0xffff) * 0x110;
    s_view_clip_context const *context = (s_view_clip_context const *)g_visibility_camera_query.context;
    g_light_pass_active = true;
    g_reset_storage.shader = (byte *)flags;
    if (resource && *(short *)(resource + 0x54) != NONE)
        g_reset_storage.attached_object_index = *(long *)(resource + 0x4c);
    else
        g_reset_storage.attached_object_index = NONE;
    s_light_source_frame const *input = (s_light_source_frame const *)source;
    g_reset_storage.colors.first = input->first;
    copy_vector(&g_reset_storage.colors.second, &input->second);
    g_reset_storage.intensity = input->intensity;
    g_reset_storage.unknown_485960 = 0.0f;
    g_reset_storage.light_kind = *(short *)camera;
    if (resource)
    {
        g_reset_storage.shadow_opacity = input->shadow_opacity;
        g_reset_storage.primary_color_fade = input->fade * scale;
        g_reset_storage.secondary_color_fade = input->limit > input->fade
            ? input->fade : input->limit;
        g_reset_storage.shadow_resolution_scale = input->shadow_resolution_scale;
        g_reset_storage.shadow_filter_fade = input->shadow_filter_fade;
        g_reset_storage.colors.first.i *= g_reset_storage.primary_color_fade; g_reset_storage.colors.first.j *= g_reset_storage.primary_color_fade; g_reset_storage.colors.first.k *= g_reset_storage.primary_color_fade;
        g_reset_storage.colors.second.i *= g_reset_storage.secondary_color_fade; g_reset_storage.colors.second.j *= g_reset_storage.secondary_color_fade; g_reset_storage.colors.second.k *= g_reset_storage.secondary_color_fade;
    }
    else
    {
        g_reset_storage.secondary_color_fade = g_reset_storage.primary_color_fade = g_reset_storage.shadow_resolution_scale = g_reset_storage.shadow_opacity = 1.0f;
        g_reset_storage.shadow_filter_fade = 0.0f;
    }
    /* The two are crossed here: light_build_projection_constants reads the light's shape as its source and
       the light's frame, with the forward and up axes, as its camera. */
    light_build_projection_constants((s_view_source *)camera, (s_view_result *)g_reset_storage.projection_constants, (s_view_camera *)source, flags,
        &g_reset_storage.colors.first, &g_reset_storage.colors.second, g_reset_storage.intensity, &g_reset_storage.color_halvings, (vector4f *)g_reset_storage.unshifted_projection_rows, (vector4f *)(g_reset_storage.unshifted_projection_rows + 4));
    s_bounds3d bounds;
    short_rect const *screen = &g_render_display_setup.screen_rectangles.a;
    if (resource)
    {
        if (view_project_sphere((s_view const *)&context->view,
                (point3f const *)(resource + 0x28), &bounds, *(real *)(resource + 0x34))
            && context->view.clip.x1 != context->view.clip.x0 && context->view.clip.y1 != context->view.clip.y0
            && context->view.clip.x1 >= bounds.x0 && bounds.x1 >= context->view.clip.x0
            && context->view.clip.y1 >= bounds.y0 && bounds.y1 >= context->view.clip.y0)
        {
            real saved_y0 = bounds.y0;
            bounds.x0 = PIN(bounds.x0, context->view.clip.x0, context->view.clip.x1);
            bounds.x1 = PIN(bounds.x1, context->view.clip.x0, context->view.clip.x1);
            bounds.y0 = PIN(0.0f - bounds.y1, context->view.clip.y0, context->view.clip.y1);
            bounds.y1 = PIN(0.0f - saved_y0, context->view.clip.y0, context->view.clip.y1);
            bounds.x0 = clip_to_screen_x(screen, context, bounds.x0);
            bounds.x1 = clip_to_screen_x(screen, context, bounds.x1);
            bounds.y0 = clip_to_screen_y(screen, context, bounds.y0);
            bounds.y1 = clip_to_screen_y(screen, context, bounds.y1);
            memcpy(g_reset_storage.light_screen_bounds, &bounds, sizeof(g_reset_storage.light_screen_bounds));
        }
        else
        {
            screen_light_bounds(g_reset_storage.light_screen_bounds, screen, context);
        }
    }
    else
    {
        screen_light_bounds(g_reset_storage.light_screen_bounds, screen, context);
    }
    if (!resource)
        g_reset_storage.has_bounding_sphere = false;
    else
    {
        g_reset_storage.has_bounding_sphere = true;
        g_reset_storage.bounding_center = *(point3f *)(resource + 0x18);
        g_reset_storage.light_radius = *(real *)(resource + 0x24);
    }
    g_reset_storage.casts_shadow = enabled;
    light_apply_shader_constants();
}


struct s_masked_list;
bool __stdcall weather_particles_update(byte *state, byte const *definition, real remaining);
bool __stdcall weather_layer_draw(void *state);
bool __stdcall weather_particles_render(void *state);

struct s_motion_cluster_list
{
    byte unknown00[4];
    short count;
    byte unknown06[6];
    long const *indices;
};

// Updates and draws weather in visible clusters. View 0 advances the fade and wind. Particles receive
// -1 for local weather or the nearest connecting portal plane's distance, left at 32767 if none is found.
// @retail 0x36b50
void weather_update_and_render()
{
    long frame = g_frame_storage.index;
    if (frame == 0)
    {
        double now = g_frame_parameters.time;
        if (g_weather_update_time != 0.0f)
        {
            g_weather_elapsed_seconds = (real)(now - g_weather_update_time);
            if (g_weather_elapsed_seconds < 0.0f)
                g_weather_elapsed_seconds = 0.0f;
        }
        else
            g_weather_elapsed_seconds = 0.0f;
        g_weather_update_time = (real)now;
        weather_fade_update(g_weather_elapsed_seconds);
    }
    if (!g_weather_stopped)
    {
        s_motion_material_map *structure = (s_motion_material_map *)g_loaded_level_section;
        real distances[16];
        bool visible[16];
        memset(visible, 0, sizeof(visible));
        for (long i = 0; i < 16; ++i)
            distances[i] = 32767.0f;
        if (structure->count > 0)
        {
            long camera_cluster_index = g_visibility_camera_query.location.cluster_index;
            if (camera_cluster_index != NONE)
            {
                s_motion_cluster_list const *clusters = (s_motion_cluster_list const *)g_visibility_camera_query.legacy_lists.visible;
                s_motion_cluster const *camera_cluster = &structure->clusters[camera_cluster_index];
                for (long i = 0; i < clusters->count; ++i)
                {
                    long cluster_index = clusters->indices[(short)i];
                    s_motion_cluster const *cluster = &structure->clusters[cluster_index];
                    if (cluster->fog_index != NONE && structure->entries[cluster->fog_index].state_index != NONE)
                    {
                        visible[cluster->fog_index] = true;
                        if (cluster_index == g_visibility_camera_query.location.cluster_index)
                            distances[cluster->fog_index] = -1.0f;
                        else
                        {
                            real nearest = 32767.0f;
                            for (long j = 0; j < camera_cluster->portal_count; ++j)
                            {
                                short portal_index = camera_cluster->portals[j];
                                if (portal_index != NONE)
                                {
                                    s_motion_portal const *portal = &structure->portals[portal_index];
                                    for (long side = 0; side < 2; ++side)
                                    {
                                        if (portal->clusters[side] == cluster_index)
                                        {
                                            real distance = 0.0f - plane_distance_to_point(&structure->collision->planes[portal->plane_index], &g_frame_storage.camera.position);
                                            if (0.0f > distance)
                                                distance = 0.0f - distance;
                                            if (nearest > distance)
                                                nearest = distance;
                                            break;
                                        }
                                    }
                                }
                            }
                            if (distances[cluster->fog_index] > nearest)
                                distances[cluster->fog_index] = nearest;
                        }
                    }
                }
                for (long i = 0; i < 16; ++i)
                {
                    if (visible[i])
                    {
                        s_motion_material_entry *fog = &structure->entries[i];
                        if (fog->state_index != NONE)
                        {
                            s_motion_definition *definition = (s_motion_definition *)g_tag_instances[fog->state_index & 0xffff].bytes;
                            if (frame == 0)
                                weather_perturb_wind(&definition->wind);
                            real distance = distances[i];
                            bool updated = true;
                            long j;
                            for (j = 0; j < definition->groups.large_count; ++j)
                            {
                                byte *layer = definition->groups.large_entries + j * 0x3a8;
                                updated = updated && weather_fog_layers_update(layer, g_weather_elapsed_seconds, (byte const *)definition);
                            }
                            for (j = 0; j < definition->groups.count; ++j)
                            {
                                byte *particles = definition->groups.entries + j * 0x8c;
                                updated = updated && weather_particles_update(particles, (byte const *)definition, distance);
                            }
                            bool rendered = true;
                            for (j = 0; j < definition->groups.large_count; ++j)
                            {
                                byte *layer = definition->groups.large_entries + j * 0x3a8;
                                rendered = rendered && weather_layer_draw(layer);
                            }
                            for (j = 0; j < definition->groups.count; ++j)
                            {
                                byte *particles = definition->groups.entries + j * 0x8c;
                                rendered = rendered && weather_particles_render(particles);
                            }
                        }
                    }
                }
            }
        }
    }
}






__declspec(noinline) bool lightmap_matches_structure();
__declspec(noinline) byte object_shadows_are_enabled();
void render_target_set_size(long index, dword width, dword height);
bool __stdcall object_shadow_render(long index, real alpha);
extern byte g_object_shadows_rendering;
byte g_object_shadow_round_setup_due;

// Tries each ranked caster with its current strength. The shadow draw multiplies that strength by
// the object's opacity again, so the same opacity can be applied twice.
// @retail 0x335e0
void __stdcall object_shadows_render(long mode)
{
    if (!lightmap_matches_structure() || !object_shadows_are_enabled()) return;
    s_cached_input records[32];
    g_object_shadows_rendering = true;
    render_target_set_size(9, 0x100, 0x100);
    g_object_shadow_round_setup_due = true;
    long count = shadow_gather_casters((byte const *)g_visibility_camera_query.lists[2], records, mode);
    for (long i = 0; i < count; ++i)
        object_shadow_render(records[i].data[2], *(real *)(records[i].data + 3));
    g_object_shadow_round_setup_due = 0;
    g_object_shadows_rendering = 0;
}











extern s_record_pool *g_object_lighting_cache_pool;
extern long g_render_cache_view_index;
long __stdcall object_cached_state_acquire(long object_index);

// Reads the level saved by object_render_state_set_detail_level. An invalid view index returns -1.
// For a valid view the caller relies on object_cached_state_acquire succeeding.
PRIVATE inline signed char object_get_cached_detail_level(long object_index)
{
    signed char result = -1;
    if (g_render_cache_view_index >= 0 && g_render_cache_view_index < 4)
    {
        byte *slot = NULL;
        long cache = object_cached_state_acquire(object_index);
        if (cache != NONE)
            slot = g_object_lighting_cache_pool->data + (cache & 0xffff) * 0x100 + 0xbc;
        result = (signed char)slot[g_render_cache_view_index];
    }
    return result;
}

// Chooses detail from 0 (farthest) to 5 (nearest), using thresholds 10, 8, 6, 4, 2 and 0 by default.
// The fraction runs from 0 at the far end to 0.9999 near the next threshold, or stays at 0.9999 for
// an open far range. Keeping the previous adjacent level to avoid flicker leaves this fraction unchanged.
// @retail 0x4c450
long object_choose_detail_level(long object_index, real distance, real const *definition, real *fraction)
{
    real defaults[6] = { 10.0f, 8.0f, 6.0f, 4.0f, 2.0f, 0.0f };
    real thresholds[6];
    real upper;
    *fraction = 0.9999f;
    real const *distances = definition + 3;
    bool valid = definition && distances[0] > 0.0f && distances[0] >= distances[1]
        && distances[1] >= distances[2] && distances[2] >= distances[3]
        && distances[3] >= distances[4] && distances[5] == 0.0f;
    if (valid)
    {
        memcpy(thresholds, distances, sizeof(thresholds));
        upper = definition[0];
    }
    else
    {
        memcpy(thresholds, defaults, sizeof(thresholds));
        upper = 0.0f;
    }
    long level = 0;
    while (level < 6)
    {
        real lower = thresholds[level];
        if (distance > lower || lower == 0.0f)
        {
            if (level == 0)
            {
                if (!(upper > lower))
                {
                    *fraction = 0.9999f;
                    break;
                }
            }
            else upper = thresholds[level - 1];
            real offset = upper - distance;
            real range = upper - lower;
            real value = offset / range;
            if (value < 0.0f) value = 0.0f;
            else if (value > 0.9999f) value = 0.9999f;
            *fraction = value;
            break;
        }
        ++level;
    }
    signed char previous = object_get_cached_detail_level(object_index);
    long previous_level = previous;
    if (previous_level != -1)
    {
        long difference = previous_level - level;
        long absolute = abs(difference);
        if (absolute == 1)
        {
            if (difference == absolute && *fraction < 0.8f)
                ++level;
            else if (difference == -1 && *fraction > 0.2f)
                --level;
        }
    }
    return level;
}


struct s_camera;
real arccosine_clamped(real cosine);
bool render_project_displacement(vector3f const *d, point3f const *a, s_camera const *camera,
    point2f const *scale, bool perspective, bool negate, point2f *out);

#ifndef PIN
#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))
#endif

// Blends the base scale toward width and height scales sampled at the sprite's position along the beam.
// The first sprite sets the blend from the viewing angle and, for a positive blend and a nonzero
// projection, aligns the strip with the beam on screen. Later sprites reuse the blend and rotation.
// @retail 0x4ff50
void beam_get_facing_stretch(byte const *definition, byte const *state, bool facing, real time,
    real cosine, real *strength, real *horizontal, real *vertical, real *out)
{
    if (*(long const *)(definition + 0x38) > 0)
    {
        byte const *curve = *(byte **)(definition + 0x3c);
        if (facing)
        {
            real angle = PIN(arccosine_clamped(cosine) * 0.6366197466850281f, 0.0f, 1.0f);
            real lower = PIN(curve ? *(real const *)(curve + 0x14) * 0.6366197466850281f : 0.0f, 0.0f, 0.9998999834060669f);
            real value = PIN((angle - lower) / (1.0f - lower), 0.0f, 1.0f);
            *strength = value;
            if (value > 0.0f)
            {
                if (curve && *(real const *)(curve + 0x18) > 0.0f)
                    *strength = (real)pow(value, *(real const *)(curve + 0x18));
                else
                    *strength = 1.0f;
            }
        }
        if (facing && *strength > 0.0f)
        {
            point2f projected;
            if (render_project_displacement((vector3f const *)(state + 0x14), (point3f const *)(state + 8), &g_render_view_storage.projection.camera,
                &g_render_view_storage.projection.scale, true, true, &projected) && (projected.x != 0.0f || projected.y != 0.0f))
            {
                *horizontal = (real)cos(atan2(projected.y, projected.x));
                *vertical = (real)sin(atan2(projected.y, projected.x));
            }
        }
        if (curve)
        {
            if (*strength > 0.0f)
            {
                real value = tag_function_evaluate((s_tag_data const *)curve, time, 0.0f);
                out[0] = *(real const *)(curve + 0x10) - (*(real const *)(curve + 0x10) - value) * *strength;
                value = tag_function_evaluate((s_tag_data const *)(curve + 8), time, 0.0f);
                out[1] = *(real const *)(curve + 0x10) - (*(real const *)(curve + 0x10) - value) * *strength;
            }
            else
            {
                out[0] = *(real const *)(curve + 0x10);
                out[1] = *(real const *)(curve + 0x10);
            }
        }
    }
}

s_frame_storage g_frame_storage;

/* The light frame that object_shadow_render draws with, as it is at the start: it points down with y up, has
   a radius of 1, a warm white first color, no second color and an intensity of 2. */
s_light_frame_storage g_light_frame_storage = {{{
    {0}, {0}, 0.0f, {0},
    {0.0f, 0.0f, -1.0f}, {0.0f, 1.0f, 0.0f}, 1.0f, 0.0f, 1.0f, 1.0f,
    {0.9f, 0.9f, 0.8f}, {0}, 2.0f, {0}, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f
}}};

s_light_definition_storage g_light_definition_storage = {{{
    0x1000a, 2, {0}, {2.0f, 1.0f, 1.0f / 180.0f, 1.5f, 2.0f}, {0},
    {1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f},
    NONE, NONE, 1, 1.0f, {0}, 1, {NONE, NONE}, 0.0f, {NONE, NONE},
    {0}, 1.0f, {0}
}}};

s_filter_buffer_storage g_filter_buffer_storage;

extern byte g_transparent_objects_rendering, g_first_person_rendering;
void render_state_set_stipple_mode(short mode);
void render_state_set_stencil_mode(short mode);
extern s_record_sources *g_render_active_mode_sources;
extern long g_render_active_mode, g_render_mode_target;
extern void *g_render_active_mode_group;
void shadow_compare_states_begin();
void render_mode_draw_queue();
void render_mode_end();
bool __stdcall render_mode_begin_pass(long mode);
void __stdcall render_target_clear(dword flags, dword color, real depth, byte stencil);
bool visibility_submit_object(s_bit_vector_pool *state, short index, bool flag, long *bounds, long context, bool final);
void __stdcall visible_entries_queue_marked_parts(long group, dword selection_mask, long level);
void shadow_map_fit_window(real const *window, real const *bounds);
void render_queues_build(long mode);

extern long g_object_shadow_marker_count;

// Draws a queued pass only if both the group and caller enable it. Sets stencil mode even if skipped.
PRIVATE __forceinline void draw_source_pass_r18(long group, long mode, bool extra_enabled, bool depth, bool normal_cull, long target, bool filter)
{
    bool enabled = (g_render_source_storage.groups[group].flags & (1 << mode)) && extra_enabled;
    if (enabled)
    {
        g_render_active_mode = mode;
        g_render_active_mode_group = (void *)group;
        g_render_active_mode_sources = &g_render_source_storage.groups[group];
        g_render_mode_target = target;
        surface_select_with_viewport((short)target, 0, true);
        if (mode == 1 && !g_transparent_objects_rendering && !g_first_person_rendering) render_target_clear(1, 0, 0.0f, 0);
        render_state_set_stipple_mode(normal_cull && (g_frame_parameters.mode < 4 || g_frame_parameters.mode > 7) ? 1 : 0);
        if (filter) shadow_compare_states_begin();
    }
    else g_render_active_mode = 0;
    render_state_set_stencil_mode(depth ? 1 : 0);
    if (enabled) { render_mode_draw_queue(); render_mode_end(); }
}
PRIVATE __forceinline void draw_configured_pass_r18(long mode)
{
    if (render_mode_begin_pass(mode)) { render_mode_draw_queue(); render_mode_end(); }
}

PRIVATE inline short key_list_find_index(byte const *list, long key)
{
    long i;
    for (i = 0; i < *(word const *)(list + 4); i++)
    {
        if ((*(long const *const *)(list + 0xc))[i] == key)
        {
            return (short)i;
        }
    }
    return NONE;
}

// Fits the shadow map to each scripted marker's projected sphere for a separate lighting pass.
// The object needs flag 0x1000 in the list. Only spheres wholly behind the camera fail projection.
// @retail 0x30ed0
void light_render_marked_object_shadows()
{
    bool rendered = false;
    byte *state = (byte *)g_material_records_storage.positions.state;
    byte *list = *(byte **)(state + 0x14);
    long first_group = ((s_depth_groups_storage *)g_material_records_storage.positions.entries)->count;
    long counter = 0;
    for (long i = 0; i < g_object_shadow_marker_count; ++i)
    {
        s_flag_entry const *entry = &g_flags_storage.entries[i];
        long index = key_list_find_index(list, entry->key);
        if (index == NONE || !(*(word *)(*(byte **)(list + 8) + (short)index * 2) & 0x1000))
            continue;
        s_object_marker marker;
        byte *frustum = *(byte **)state + 4;
        long entry_value = entry->value;
        long entry_key = entry->key;
        if (object_find_markers(entry_key, entry_value, &marker, 1, false) <= 0)
            continue;
        s_bounds3d bounds3d;
        if (!view_project_sphere((s_view *)frustum, &marker.matrix.position, &bounds3d, entry->x))
            continue;
        s_record_sources &group = g_render_source_storage.groups[1];
        group.saved_flags = group.flags;
        group.flags = 0;
        group.first = group.count;
        real *r = (real *)&bounds3d;
        real *clip = (real *)(frustum + 0xa0);
        if (!(r[0] > clip[0])) r[0] = clip[0];
        if (r[1] > *(real *)(frustum + 0xa4)) r[1] = *(real *)(frustum + 0xa4);
        if (!(r[2] > *(real *)(frustum + 0xa8))) r[2] = *(real *)(frustum + 0xa8);
        if (r[3] > *(real *)(frustum + 0xac)) r[3] = *(real *)(frustum + 0xac);
        visibility_submit_object((s_bit_vector_pool *)state, index, false, &counter, first_group + i, true);
        visible_entries_queue_marked_parts(3, 2, first_group + i);
        shadow_map_fit_window((real const *)&bounds3d, clip);
        draw_configured_pass_r18(10);
        draw_render_mode(11);
        group.flags = group.saved_flags;
        group.first = 0;
        rendered = true;
    }
    ((s_depth_groups_storage *)g_material_records_storage.positions.entries)->count = first_group;
    if (rendered) render_queues_build(0);
}


#include "index_cache_storage.h"
long object_definition_attachment_marker(long object, short node);
struct s_light_frame_ab;
struct s_light_shape_ab;
struct s_light_projection_ab;
struct s_visibility_lists_flags_view;
struct s_view_camera;
struct s_view_source;
extern long g_first_person_light_count;
bool light_prepare_for_render(long light, s_light_shape_ab *shape, bool respect_engine);
void __stdcall light_shape_build_projections(s_light_frame_ab const *frame, s_light_shape_ab const *shape, s_light_projection_ab *entries, short *count);
s_bit_vector_pool *visibility_query_run(long kind, long mask, byte const *projections, long count,
    byte const *origin, real radius, void *filter, bool flag, real plane_offset, long bsp);
bool first_person_weapon_get_marker(long object, long marker, point3f *position, vector3f *forward, vector3f *up);
real vector3f_make_perpendicular_to_axis(vector3f const *direction, vector3f *up);
void light_mark_shadow_casters(long light, long tag, s_visibility_lists_flags_view *visibility, long parent, long root, bool flag, bool *special);
void visibility_object_lists_add_light_carrier(s_bit_vector_pool *visibility, bool flag, long parent);
void visible_geometry_reset();
void visibility_submit_clusters(s_bit_vector_pool const *visibility);
void __stdcall visibility_submit_instances(s_bit_vector_pool *visibility);
void visibility_submit_objects(s_bit_vector_pool *visibility, bool enabled);
void visible_entries_mark_parts();
void light_render(long tag, s_view_camera *camera, long resource, s_view_source *source, bool special, real weight);

// For lights above 0.07 strength, positions eligible lights from first person weapon markers,
// finds the geometry each light reaches and draws its lighting and shadow passes.
// @retail 0x31c80
void light_lights_draw_all()
{
    s_cached_input records[128];
    long count = light_gather_visible(records);
    for (long i = 0; i < count; ++i)
    {
        long light_index = *(long const *)(records[i].data + 1);
        if (!(*(real *)(records[i].data + 3) > 0.07000000029802322f)) continue;
        byte *light = g_lights->data + (light_index & 0xffff) * 0x110;
        long parent = NONE, root = NONE;
        byte *definition = g_tag_instances[*(long *)(light + 4) & 0xffff].bytes;
        if (*(short *)(light + 0x54) != NONE)
        {
            parent = *(long *)(light + 0x4c);
            long top = NONE;
            for (long current = parent; current != NONE; current = *(long *)(((s_scalar_object_header *)g_object_headers->data)[current & 0xffff].object + 0x14))
                top = current;
            root = top;
            if ((*(dword *)definition & 0x20) && !(*(dword *)definition & 0x40000))
            {
                vector3f *offset = (vector3f *)(light + 0xac);
                point3f *position = (point3f *)(light + 0x84);
                long node = object_definition_attachment_marker(parent, *(short *)(light + 0x54));
                first_person_weapon_get_marker(parent, node, position, offset, (vector3f *)(light + 0xb8));
                point3f *endpoint = (point3f *)(light + 0x90);
                endpoint->x = position->x + offset->i;
                endpoint->y = position->y + offset->j;
                endpoint->z = position->z + offset->k;
                vector3f_make_perpendicular_to_axis(offset, (vector3f *)(light + 0xb8));
            }
        }
        byte shape[0x7c], projections[6 * 0x1bc];
        light_prepare_for_render(light_index, (s_light_shape_ab *)shape, true);
        if (g_first_person_light_count < 8) ((s_index_cache *)&g_first_person_light_cache.records.blocks[1].index)[g_first_person_light_count++].index = light_index;
        s_bit_vector_pool *parent_visibility = g_render_view_storage.is_interface_scene ? 0 : &g_visibility_camera_query;
        bool special = !(*(dword *)definition & 8) && g_render_shadows_enabled && *(real *)(light + 0xf8) > 0.0f && *(short *)shape != 0;
        long bsp = *(short *)(light + 0x48);
        if (bsp == NONE && (*(dword *)definition & 0x20) && (*(dword *)definition & 0x40000)) bsp = g_render_view_storage.view_context.cluster;
        long mask = (*(dword *)definition >> 12) & 0x400;
        short projection_count;
        light_shape_build_projections((s_light_frame_ab *)(light + 0x84), (s_light_shape_ab *)shape, (s_light_projection_ab *)projections, &projection_count);
        s_bit_vector_pool *visibility = visibility_query_run(1, mask, projections, projection_count,
            (byte const *)(light + 0x18), *(real *)(light + 0x24), parent_visibility, false, 0.0f, bsp);
        light_mark_shadow_casters(light_index, *(long *)(light + 4), (s_visibility_lists_flags_view *)visibility, parent, root, *(short *)shape == 0, &special);
        if (*(dword *)definition & 0x400000) visibility_object_lists_add_light_carrier(visibility, special, parent);
        s_bit_vector_pool *state = (s_bit_vector_pool *)g_material_records_storage.positions.state;
        visible_geometry_reset();
        visibility_submit_clusters(state);
        visibility_submit_instances(state);
        visibility_submit_objects(state, true);
        visible_entries_mark_parts();
        light_render(*(long *)(light + 4), (s_view_camera *)shape, light_index,
            (s_view_source *)(light + 0x84), special, *(real *)(records[i].data + 3));
    }
}

void __stdcall render_target_copy_screen(long target, bool multiple);
void __stdcall visible_entries_queue_parts(long group, dword selection_mask, long level,
    dword and_mask, dword or_mask, dword fallback_and_mask, dword fallback_or_mask, bool force);


// Draws one depth-sorted group for an object with an extra overlay shader, over a copy of the scene.
// @retail 0x423c0
void __stdcall overlay_object_render(void *payload)
{
    dword const *selection = (dword const *)payload;
    dword selection_mask = selection[1] | 0xffffffcf;
    long level = (long)selection[0];
    s_record_sources &group = g_render_source_storage.groups[0];
    group.saved_flags = group.flags;
    group.flags = 0;
    group.first = group.count;
    render_target_copy_screen(NONE, true);
    visible_entries_queue_parts(0, selection_mask, level, NONE, 0, NONE, 0, true);
    draw_render_mode(1);
    draw_render_mode(3);
    draw_render_mode(8);
    draw_render_mode(7);
    draw_render_mode(2);
    draw_render_mode(16);
    draw_configured_pass_r18(15);
    draw_configured_pass_r18(21);
    group.first = 0;
    group.flags = group.saved_flags;
}

void light_shadow_set_constants(byte const *state, byte const *matrix, byte const *tag);
void __stdcall render_depth_planes_apply(real x, real y);



// Draws the light's shadow map if enabled and queued for a nonspherical light, then runs the
// lighting passes selected by the light's shape, colors and flags.
// @retail 0x31170
void light_render(long tag, s_view_camera *camera, long resource, s_view_source *source, bool enabled, real scale)
{
    byte *definition = g_tag_instances[tag & 0xffff].bytes;
    render_queues_build(0);
    if (enabled) enabled = (g_render_source_storage.groups[2].flags & 0x400) != 0;
    light_begin_rendering(resource, source, camera, (s_view_flags *)definition, 1024.0f, enabled, scale);
    g_render_view_storage.is_rendering_light = 1;
    g_render_view_storage.flags = 0;
    if ((!g_cutscene_globals || !((byte *)g_cutscene_globals)[5]) && *(short *)(definition + 4) == 0)
        g_reset_storage.colors.second.k = g_reset_storage.colors.second.j = g_reset_storage.colors.second.i = 0.0f;
    g_render_view_storage.flags = *(short *)camera == 0 ? 1 : 0;
    bit_vector_set(&g_render_view_storage.flags, 1, g_reset_storage.colors.second.i > 0.009999999776482582f || g_reset_storage.colors.second.j > 0.009999999776482582f || g_reset_storage.colors.second.k > 0.009999999776482582f);
    if (enabled && !(bool)((g_render_view_storage.flags >> 0) & 1))
    {
        g_render_view_storage.flags |= 0x24;
        bit_vector_set(&g_render_view_storage.flags, 3, g_reset_storage.shadow_filter_fade > 0.0f && *(short *)(definition + 0x14) != 2);
    }
    else g_render_view_storage.flags &= ~0x2c;
    g_render_view_storage.flags = g_render_view_storage.flags & ~0x10;
    if ((bool)((g_render_view_storage.flags >> 2) & 1))
    {
        light_shadow_set_constants((byte const *)source, (byte const *)camera, definition);
        draw_configured_pass_r18(10);
    }
    if ((bool)((g_render_view_storage.flags >> 2) & 1) || (bool)((g_render_view_storage.flags >> 1) & 1) || (definition[0] & 0x20))
        draw_render_mode(11);
    if (g_cutscene_globals && ((byte *)g_cutscene_globals)[5] && (bool)((g_render_view_storage.flags >> 2) & 1) && g_object_shadow_marker_count > 0) light_render_marked_object_shadows();
    draw_render_mode(14);
    draw_render_mode(12);
    if ((g_render_view_storage.flags & 1) && (bool)((g_render_view_storage.flags >> 1) & 1)) draw_render_mode(13);
    g_light_pass_active = 0;
    g_render_state_cache[_render_state_stencil_enabled] = 0;
    D3DDevice_SetRenderState(D3DRS_STENCILENABLE, FALSE);
    D3DDevice_SetScissors(0, false, 0);
    render_depth_planes_apply(0, 0);
    surface_select_with_viewport((short)g_render_main_target_index, 0, true);
    g_render_view_storage.is_rendering_light = 0;
    g_render_view_storage.flags = 0;
}

PRIVATE __forceinline bool transparent_fog_pass_is_enabled()
{
    if (g_render_view_storage.view_context.fog_sheet_index != NONE && !g_render_view_storage.view_context.draws_sheets_early)
    {
        real maximum = g_render_view_storage.view_context.minimum_sheet_opacity > g_render_view_storage.view_context.maximum_sheet_opacity ? g_render_view_storage.view_context.minimum_sheet_opacity : g_render_view_storage.view_context.maximum_sheet_opacity;
        return maximum > 0.0f;
    }
    return false;
}

// Draws a batch of see-through objects that do not overlap on screen, over a copy of the scene.
// @retail 0x41cc0
void __stdcall transparent_objects_render(void *payload)
{
    byte const *levels = (byte const *)payload;
    long level_count = levels[0];
    dword mask = 0x40000;
    if (transparent_fog_pass_is_enabled()) mask = 0xc0000;
    s_record_sources &group = g_render_source_storage.groups[0];
    g_transparent_objects_rendering = 1;
    group.saved_flags = group.flags;
    group.flags = 0;
    group.first = group.count;
    render_target_copy_screen(NONE, true);
    for (long i = 0; i < level_count; ++i)
        visible_entries_queue_parts(0, NONE, levels[i + 1], 0x11818e, mask, 0x8000, 0x40000, false);
    draw_render_mode(1);
    draw_render_mode(3);
    draw_render_mode(8);
    draw_render_mode(20);
    draw_render_mode(7);
    draw_configured_pass_r18(2);
    draw_configured_pass_r18(16);
    draw_configured_pass_r18(18);
    if (transparent_fog_pass_is_enabled()) draw_configured_pass_r18(19);
    draw_configured_pass_r18(15);
    group.first = 0;
    g_transparent_objects_rendering = 0;
    group.flags = group.saved_flags;
}

#include "depth_parameters_storage.h"
extern long g_render_layer_identifier;
extern byte g_water_refraction_captured;
bool depth_range_apply_parameters(s_render_depth_layer const *parameters);
bool screen_transition_render();
bool game_engine_view_is_blacked_out();
void decals_draw_layer(long mode);
void __stdcall object_shadows_render(long mode);
void fog_layers_draw();
void fog_sheets_draw(bool first, bool second);
bool render_queue_stage_is_empty(long bit, s_record_sources const *data);
bool __stdcall water_render(bool render, bool clear);
void lens_flares_submit_for_view(bool enabled);
void liquids_submit_visible();
void game_engine_render_world_for_player();
void __stdcall contrails_queue_all_ribbons(dword mask);
void transparent_queue_draw();
long camera_get_view_type(long local_player);
bool local_player_is_active(long local_player);
long player_get_index(long local_player);
long unit_inventory_weapon_index(long unit, short slot);
void crosshair_capture_draw(point2f const *scale);
bool first_person_geometry_draw(long mode, bool single_pass);
bool first_person_geometry_draw_lights(long mode);
bool transparent_queue_draw_and_empty();
void lens_flares_test_visibility();
void visibility_slots_read_results();
void __stdcall screen_effects_draw(bool finish, bool blur);
bool scene_restore_main_target();

// Runs the view's passes from depth and lighting through weather and filters. A filter_mode of 0 draws
// the whole view. Depth of field draws beyond transition with the sky in mode 1, then nearer geometry
// in mode 2. Interface scenes (frame_mode 2) skip sky, fog layers and sheets, water and first person models.
// @retail 0x2bcd0
void __stdcall render_view_passes(long frame_mode, bool draw_ui, bool world_effects, bool finish,
    long context_mode, long filter_mode, real transition)
{
    long identifier = ++g_render_layer_identifier;
    s_render_depth_layer parameters;
    memset(&parameters, 0, sizeof(parameters));
    parameters.identifier = identifier;
    parameters.mode = filter_mode;
    parameters.distance = transition;
    depth_range_apply_parameters(&parameters);
    if (!screen_transition_render() && !game_engine_view_is_blacked_out())
    {
        render_queues_build(context_mode);
        if (frame_mode != 5)
        {
            if (frame_mode != 1 && frame_mode != 2)
            {
                draw_configured_pass_r18(1);
                draw_configured_pass_r18(3);
                draw_configured_pass_r18(5);
                draw_configured_pass_r18(2);
            }
            else
            {
                draw_render_mode(1);
                draw_render_mode(3);
                draw_render_mode(5);
                draw_render_mode(8);
                draw_render_mode(20);
                decals_draw_layer(0);
                object_shadows_render(filter_mode);
                draw_configured_pass_r18(7);
                light_lights_draw_all();
                decals_draw_layer(1);
                draw_configured_pass_r18(2);
                decals_draw_layer(2);
                decals_draw_layer(3);
                decals_draw_layer(4);
                decals_draw_layer(5);
                decals_draw_layer(6);
            }
            if (frame_mode != 2)
            {
                if (g_frame_storage.is_sky_visible && filter_mode != 2)
                {
                    render_state_set_stencil_mode(2);
                    sky_model_render();
                    render_state_set_stencil_mode(0);
                }
                if (filter_mode != 2)
                {
                    fog_layers_draw();
                    draw_configured_pass_r18(16);
                }
                g_water_refraction_captured = 0;
                if (!((byte)g_render_view_storage.view_context.flags & 0x10))
                {
                    bool last = render_queue_stage_is_empty(6, &g_render_source_storage.groups[0]);
                    draw_configured_pass_r18(6);
                    water_render(true, last);
                }
                else water_render(false, false);
                if (filter_mode != 2)
                {
                    if (g_render_view_storage.view_context.draws_sheets_early) fog_sheets_draw(true, true);
                    else if (((s_depth_groups_storage *)g_material_records_storage.positions.entries)->count > 0) fog_sheets_draw(true, false);
                    lens_flares_submit_for_view(world_effects);
                }
            }
            liquids_submit_visible();
            weather_update_and_render();
            draw_configured_pass_r18(15);
            game_engine_render_world_for_player();
            contrails_queue_all_ribbons(-13);
            if (draw_ui) transparent_queue_draw();
            if (frame_mode != 2)
            {
                if (filter_mode != 2 && !g_render_view_storage.view_context.draws_sheets_early)
                {
                    if (((s_depth_groups_storage *)g_material_records_storage.positions.entries)->count > 0) fog_sheets_draw(false, true);
                    else fog_sheets_draw(true, true);
                }
                g_first_person_rendering = 1;
                long local_player = g_render_view_storage.view_context.local_user;
                if (local_player != NONE && !camera_get_view_type(local_player) && local_player_is_active(local_player))
                {
                    long player = player_get_index(local_player);
                    long unit = *(long *)(g_player_records->data + (player & 0xffff) * 0x21c + 0x2c);
                    if (unit != NONE)
                    {
                        byte *unit_data = ((s_scalar_object_header *)g_object_headers->data)[unit & 0xffff].object;
                        long weapon = unit_inventory_weapon_index(unit, (signed char)unit_data[0x212]);
                        if (weapon != NONE)
                        {
                            long const *weapon_tag = (long *)((s_scalar_object_header *)g_object_headers->data)[weapon & 0xffff].object;
                            if (*weapon_tag != NONE)
                            {
                                byte *definition = g_tag_instances[*weapon_tag & 0xffff].bytes;
                                if (*(real *)(definition + 0x314) != 0.0f && *(real *)(definition + 0x318) != 0.0f)
                                    crosshair_capture_draw((point2f *)(definition + 0x314));
                            }
                        }
                    }
                }
                first_person_geometry_draw(context_mode, false);
                first_person_geometry_draw_lights(context_mode);
                first_person_geometry_draw(context_mode, true);
                if (draw_ui) transparent_queue_draw_and_empty();
                g_first_person_rendering = 0;
                if (filter_mode != 2 && world_effects) lens_flares_test_visibility();
                if (finish && filter_mode != 2) draw_configured_pass_r18(17);
                if (filter_mode != 2)
                {
                    visibility_slots_read_results();
                    screen_effects_draw(world_effects, finish);
                }
            }
        }
    }
    scene_restore_main_target();
}

extern byte *g_render_globals_definition;
real game_time_get_seconds();
typedef bool (__stdcall *t_34770_begin)(long);
typedef bool (__stdcall *t_34770_vertex)(long, real const *, real const *, real *, long);
typedef void (__stdcall *t_34770_end)(long);
void screen_quad_draw(t_34770_begin begin, real const *bounds, t_34770_vertex vertex, t_34770_end end, long user);
bool __stdcall screen_transition_distort_begin(long context);
bool __stdcall screen_transition_copy_begin(long context);
bool __stdcall screen_transition_blur_begin(long context);
bool __stdcall screen_transition_vertex(long mode, real const *bounds, real const *t, real *out, long unused);
void __stdcall screen_transition_draw_bitmap(long tag, long bitmap, real const *source, real const *destination, long mask, color3f const *color, real strength, bool blend, bool inverse, bool alternate_target, bool screen_target, bool simple, bool preserve_alpha);
void __stdcall screen_transition_draw_rotating_layers(long tag, long first_bitmap, real first_alpha, real first_angle, real first_scale, long second_bitmap, real second_alpha, real second_angle, real second_scale, bool screen_target);
void __stdcall screen_transition_draw_scrolling_strips(long tag, real alpha);
PRIVATE __forceinline real screen_transition_get_game_time()
{
    real result;
    if (g_game_time_globals && g_game_time_globals->active)
        result = (real)g_game_time_globals->game_time * g_game_time_globals->rate;
    else
        result = 0.0f;
    return result;
}

void render_target_clear_full_screen();

// Draws the transition and reports whether it remains active. Timed transitions reset at full progress.
// With an external progress value the transition stays active even at 1.
// @retail 0x289e0
bool screen_transition_render()
{
    // The changed flag stays set throughout the transition. The active flag marks only the first frame.
    bool active = g_filter_storage.state.changed;
    if (active && g_render_globals_definition)
    {
        byte *settings = (byte *)g_render_globals_definition;
        long first_tag = *(long *)(settings + 0x1c), rings_tag = *(long *)(settings + 0x24);
        long last_tag = *(long *)(settings + 0x2c), slide_tag = *(long *)(settings + 0x3c);
        long overlay_tag = *(long *)(settings + 0x44);
        g_filter_buffer_storage.state.is_blur_enabled = 1;
        g_filter_buffer_storage.state.is_distortion_enabled = 0;
        g_filter_buffer_storage.state.color = *(color3f const *)((byte *)g_color_argb_white + 4);
        g_filter_buffer_storage.state.blend_red = 0.699999988079071f;
        g_filter_buffer_storage.state.blend_green = 0.699999988079071f;
        g_filter_buffer_storage.state.blend_blue = 0.699999988079071f;
        g_filter_buffer_storage.state.zoom_step_x = 0.05000000074505806f;
        g_filter_buffer_storage.state.zoom_step_y = 0.05000000074505806f;
        g_filter_buffer_storage.state.distortion_scale_x = 0.0f;
        g_filter_buffer_storage.state.distortion_scale_y = 0.0f;
        if (g_filter_storage.state.active)
        {
            g_filter_buffer_storage.state.primary_target_index = 1;
            g_filter_buffer_storage.state.alternate_target_index = 3;
            surface_select_with_viewport(1, 0, false);
            render_target_clear(1, 0, 1.0f, 0);
            if (g_filter_buffer_storage.state.is_distortion_enabled)
            {
                surface_select_with_viewport((short)g_filter_buffer_storage.state.alternate_target_index, 0, false);
                if (g_frame_storage.scaled && !g_render_main_target_index) render_target_clear_full_screen();
                D3DDevice_Clear(0, 0, 0xf0, 0x8080ff, 1.0f, 0);
            }
        }
        real fraction = 0.0f;
        real *override_value = (real *)g_filter_storage.state.index;
        if (override_value)
        {
            if (*override_value < 0.0f) fraction = 0.0f;
            else if (*override_value > 1.0f) fraction = 1.0f;
            else fraction = *override_value;
        }
        else if (g_filter_storage.state.output.value > 0.0f)
        {
            real elapsed = screen_transition_get_game_time() - g_filter_storage.state.start.value;
            if (elapsed < 0.0f) elapsed = 0.0f;
            else elapsed = game_time_get_seconds() - g_filter_storage.state.start.value;
            real ratio = elapsed / g_filter_storage.state.output.value;
            if (ratio < 0.0f) fraction = 0.0f;
            else if (ratio > 1.0f) fraction = 1.0f;
            else fraction = ratio;
        }
        g_filter_buffer_storage.state.progress = screen_transition_smooth_progress(fraction);
        if (g_filter_buffer_storage.state.progress > 0.15000000596046448f && g_filter_storage.state.elapsed.value == 0.0f) g_filter_storage.state.elapsed.value = screen_transition_get_game_time();
        real slide_x = (1.0f - g_filter_buffer_storage.state.progress) * 640.0f;
        real fade_raw = 1.0f - g_filter_buffer_storage.state.progress * g_filter_buffer_storage.state.progress;
        real fade;
        if (fade_raw < 0.0f) fade = 0.0f;
        else if (fade_raw > 1.0f) fade = 1.0f;
        else fade = fade_raw;
        real rectangle[4];
        rectangle[0] = 0.0f;
        rectangle[2] = 0.0f;
        rectangle[1] = 640.0f;
        rectangle[3] = 480.0f;
        real sliding[4];
        sliding[0] = slide_x;
        sliding[2] = 0.0f;
        sliding[1] = slide_x + 640.0f;
        sliding[3] = 480.0f;
        g_filter_buffer_storage.state.final_fade = pow(g_filter_buffer_storage.state.progress, 3.0f) - 0.25f;
        real c = g_filter_buffer_storage.state.progress * 2.0f - 1.0f;
        real center = 1.0f - c * c;
        g_filter_buffer_storage.state.initial_fade = 1.0f - center * center * 0.6600000262260437f;
        screen_transition_draw_bitmap(first_tag, 0, rectangle, rectangle, 0, (color3f const *)((byte *)g_color_argb_white + 4), 1.0f, false, false, false, false, false, false);
        real first_angle = fade * 0.2666666805744171f, second_angle = fade * 0.20392157137393951f;
        for (long i = 0; i < 3; ++i)
        {
            real phase = 0.0f;
            real started = g_filter_storage.state.elapsed.value;
            if (started != 0.0f)
            {
                phase = screen_transition_get_game_time() - started < 0.0f ? 0.0f : screen_transition_get_game_time() - started;
                real period = (started - g_filter_storage.state.start.value) * 1.100000023841858f + (real)i * 0.5f;
                if (period > 0.0f)
                {
                    if (period >= phase)
                        phase = (real)pow((double)phase / (double)period, 2.0);
                    else
                        phase = (phase - period) / period * 2.0f + 1.0f;
                }
                else
                    phase *= 2.0f;
            }
            real size = 0.7199999690055847f / (1.0f - g_filter_buffer_storage.state.progress * 0.699999988079071f) / (1.0f + (real)i * g_filter_buffer_storage.state.progress * 2.0f);
            screen_transition_draw_rotating_layers(
                last_tag,
                0,
                second_angle,
                (phase * 0.41887903213500977f) * ((real)i + 1.0f) * 1.100000023841858f,
                size,
                1,
                first_angle,
                (phase * -0.6283185482025146f) * ((real)i + 1.0f) * 1.100000023841858f,
                size,
                false);
        }
        screen_transition_draw_bitmap(rings_tag, 0, sliding, rectangle, 0, (color3f const *)((byte *)g_color_argb_white + 4), 1.0f, false, true, false, false, false, false);
        if (g_filter_buffer_storage.state.is_blur_enabled || g_filter_buffer_storage.state.is_distortion_enabled)
        {
            g_filter_buffer_storage.state.zoom_strength = 0.0f;
            g_filter_buffer_storage.state.field_40 = 0;
            g_filter_buffer_storage.state.uses_warp_coordinates = g_filter_buffer_storage.state.is_distortion_enabled;
            g_filter_buffer_storage.state.output_target_index = g_filter_buffer_storage.state.primary_target_index;
            screen_quad_draw(screen_transition_distort_begin, 0, screen_transition_vertex, 0, 0);
            g_filter_buffer_storage.state.zoom_strength = 0.0f;
            g_filter_buffer_storage.state.field_40 = 0;
            g_filter_buffer_storage.state.uses_warp_coordinates = 0;
            g_filter_buffer_storage.state.output_target_index = 0;
            screen_quad_draw(screen_transition_copy_begin, 0, screen_transition_vertex, 0, 0);
            screen_transition_draw_bitmap(slide_tag, 0, 0, 0, -14, (color3f const *)((byte *)g_color_argb_white + 4), fade, true, false, false, true, true, false);
            screen_transition_draw_scrolling_strips(overlay_tag, fade);
            if (g_filter_buffer_storage.state.is_blur_enabled)
            {
                g_filter_buffer_storage.state.zoom_strength = 1.0f;
                g_filter_buffer_storage.state.field_40 = 0;
                g_filter_buffer_storage.state.uses_warp_coordinates = 0;
                g_filter_buffer_storage.state.output_target_index = g_filter_buffer_storage.state.alternate_target_index;
                screen_quad_draw(screen_transition_copy_begin, 0, screen_transition_vertex, 0, 0);
                g_filter_buffer_storage.state.zoom_strength = 2.0f;
                g_filter_buffer_storage.state.field_40 = 1;
                g_filter_buffer_storage.state.uses_warp_coordinates = 0;
                g_filter_buffer_storage.state.output_target_index = g_filter_buffer_storage.state.primary_target_index;
                screen_quad_draw(screen_transition_blur_begin, 0, screen_transition_vertex, 0, 0);
            }
        }
        active = g_filter_storage.state.changed;
        g_filter_storage.state.active = 0;
    }
    if (!g_filter_storage.state.index && g_filter_buffer_storage.state.progress == 1.0f)
    {
        memset(&g_filter_storage.state, 0, sizeof(g_filter_storage.state));
        memset(g_filter_buffer_storage.data, 0, sizeof(g_filter_buffer_storage.data));
        return g_filter_storage.state.changed;
    }
    return active;
}

byte g_simple_shadow_states_ready;
byte *g_object_shadow_light_settings;
extern vector3f *g_real_math_backward3d;
bool object_can_be_rendered(long object_index, bool *out);
byte *__stdcall object_render_state_get_lighting(long object_index);
bool simple_shadow_begin();
void __stdcall object_shadow_bounds_extend(long index, point3f const *origin, vector3f const *axis, real *radial, real *axial);
struct s_light_definition_ab;
void light_pass_flag_set(long bit, bool value);
void light_shape_from_definition(s_light_definition_ab const *definition, s_light_shape_ab *shape);
void light_shape_compute_extents(s_light_frame_ab const *frame, s_light_shape_ab *shape, s_light_definition_ab const *definition);
struct s_visibility_object_lists;
void visibility_object_lists_update_flags(s_visibility_object_lists *lists, long object, bool value, dword flags);
void __stdcall visible_geometry_collect(bool enabled);
void shadow_map_blur();
void light_pass_end();

// The macro repeats the sign test at each use to match the original's code.
#define object_shadow_absolute_value(value) ((value) >= 0.0f ? (value) : 0.0f - (value))


/* A shadow uses the 0x88-byte light frame in g_light_frame_storage. */
struct s_shadow_light_frame
{
    point3f position;
    point3f endpoint;
    byte unknown18[0x28 - 0x18];
    vector3f forward;
    vector3f up;
    byte unknown40[0x74 - 0x40];
    real opacity;
    byte unknown78[0x88 - 0x78];
};

/* This view covers the first 0xb8 bytes of g_light_definition_storage. The field named
   shadow_fade_length sets the cone width to twice the object's radial extent. */
struct s_shadow_light_definition
{
    byte unknown00[0x20];
    real shadow_fade_length;
    byte unknown24[0x2c - 0x24];
    real near_distance;
    real far_distance;
    byte unknown34[0xb8 - 0x34];
};

/* The 0x7c-byte shape supplies the width and height calculated by light_shape_compute_extents. */
struct s_shadow_light_shape
{
    byte unknown00[0x58];
    real width;
    real height;
    byte unknown60[0x7c - 0x60];
};

/* The lighting record from object_render_state_get_lighting supplies shadow direction and intensity. */
struct s_shadow_lighting
{
    byte unknown00[0xc];
    vector3f direction;
    byte unknown18[4];
    real intensity;
};

struct s_shadow_object
{
    byte unknown00[0x14];
    long parent;
    byte unknown18[0x2c - 0x18];
    short bsp_index;
    byte unknown2e[2];
    point3f center;
    real radius;
    byte unknown40[0xaa - 0x40];
    byte type;
};
#define g_shadow_light (*(s_shadow_light_frame *)g_light_frame_storage.data)
#define g_shadow_light_definition (*(s_shadow_light_definition *)g_light_definition_storage.data)

// Only root objects cast shadows here. Creatures use a ground quad and always return false.
// Other shadows project along the main light if opacity scaled by its intensity exceeds 0.09.
// A visible projection box then gives a true result even if no shadow passes run.
// @retail 0x32350
bool __stdcall object_shadow_render(long index, real input_alpha)
{
    s_shadow_object *object = (s_shadow_object *)((s_scalar_object_header *)g_object_headers->data)[index & 0xffff].object;
    bool result = false;
    real alpha = 0.0f;
    bool special;
    bool eligible = object_get_shadow_opacity(index, &alpha, &special);
    alpha *= input_alpha;
    if (eligible && object->parent == NONE && g_render_shadows_enabled)
    {
        bool object_flag;
        bool matched = object_can_be_rendered(index, &object_flag);
        if (matched)
        {
            if (!special)
            {
                real axial = object->radius > 0.0002f ? object->radius : 0.0002f;
                real radial = axial;
                s_shadow_lighting const *lighting = (s_shadow_lighting const *)object_render_state_get_lighting(index);
                bool object_type = object->type != 1;
                if (lighting && lighting->intensity > 0.0f)
                {
                    alpha *= lighting->intensity;
                    if (alpha > 0.09f)
                    {
                        vector3f const *direction = &lighting->direction;
                        object_shadow_bounds_extend(index, &object->center, direction, &radial, &axial);
                        g_shadow_light.position = g_shadow_light.endpoint = object->center;
                        g_shadow_light.forward = *direction;
                        vector3f_normalize_get_length(&g_shadow_light.forward);
                        real largest = object_shadow_absolute_value(g_shadow_light.forward.i) > object_shadow_absolute_value(g_shadow_light.forward.j)
                            ? object_shadow_absolute_value(g_shadow_light.forward.i) : object_shadow_absolute_value(g_shadow_light.forward.j);
                        real diameter = axial * 2.0f;
                        real far_distance = (diameter + largest) + axial;
                        real near_distance = (diameter + largest);
                        g_shadow_light_definition.far_distance = far_distance - axial;
                        g_shadow_light_definition.near_distance = near_distance - axial;
                        real shadow_fade_length = radial * 2.0f;
                        g_shadow_light_definition.shadow_fade_length = shadow_fade_length;
                        if (fabs(dot3f_kij(&g_shadow_light.forward, g_real_math_left3d)) < 0.9f)
                            cross3f_staged(&g_shadow_light.forward, g_real_math_left3d, &g_shadow_light.up);
                        else
                            cross3f_staged(&g_shadow_light.forward, g_real_math_backward3d, &g_shadow_light.up);
                        vector3f_normalize_get_length(&g_shadow_light.up);
                        s_shadow_light_shape shape;
                        light_shape_from_definition((s_light_definition_ab *)&g_shadow_light_definition, (s_light_shape_ab *)&shape);
                        light_shape_compute_extents((s_light_frame_ab *)&g_shadow_light, (s_light_shape_ab *)&shape, (s_light_definition_ab *)&g_shadow_light_definition);
                        s_oriented_box box;
                        vector3f_assign(&box.radius, g_shadow_light_definition.far_distance * 0.5f, shape.width * 0.5f, shape.height * 0.5f);
                        box.matrix.forward = g_shadow_light.forward;
                        cross3f_staged(&g_shadow_light.up, &g_shadow_light.forward, &box.matrix.left);
                        box.matrix.up = g_shadow_light.up;
                        point3f center;
                        point_offset_along_vector(&g_shadow_light.endpoint, &box.matrix.forward, 0.0f - box.radius.i, &center);
                        vector3f offset;
                        vector3f_assign(&offset, g_shadow_light.position.x - center.x, g_shadow_light.position.y - center.y, g_shadow_light.position.z - center.z);
                        point_offset_along_vector(&g_shadow_light.endpoint, &offset, 1.0f, &box.matrix.position);
                        box.matrix.scale = 1.0f;
                        bool visible = render_box_is_on_screen(&box);
                        if (visible)
                        {
                            byte projections[6 * 0x1bc];
                            short projection_count;
                            g_light_pass_active = 0;
                            g_shadow_light.opacity = alpha;
                            light_shape_build_projections((s_light_frame_ab *)&g_shadow_light, (s_light_shape_ab *)&shape, (s_light_projection_ab *)projections, &projection_count);
                            visibility_query_run(2, 0, projections, projection_count, (byte const *)&box.matrix.position,
                                (real)sqrt(box.radius.i * box.radius.i + box.radius.j * box.radius.j + box.radius.k * box.radius.k),
                                &g_visibility_camera_query, false, 0, object->bsp_index);
                            s_visibility_object_lists *lists = (s_visibility_object_lists *)&g_visibility_light_query;
                            visibility_object_lists_update_flags(lists, index, false, 0);
                            visible_geometry_collect(object_type);
                            visible_entries_mark_parts();
                            g_render_view_storage.is_rendering_light = 1;
                            g_render_view_storage.flags = 0;
                            short object_count = *(short const *)((byte const *)g_visibility_light_query.lists[0] + 4);
                            if (object_count > 0)
                            {
                                g_object_shadow_light_settings = g_light_definition_storage.data;
                                g_render_view_storage.flags = 0x14;
                                light_pass_flag_set(5, false);
                                light_begin_rendering(NONE, (s_view_source *)&g_shadow_light, (s_view_camera *)&shape,
                                    (s_view_flags *)&g_shadow_light_definition, 1.0f, true, 1.0f);
                                light_shadow_set_constants((byte const *)&g_shadow_light, (byte const *)&shape, (byte const *)&g_shadow_light_definition);
                                g_reset_storage.shadow_opacity = alpha;
                                render_queues_build(0);
                                dword pass_flags = g_render_source_storage.groups[2].flags;
                                dword mode_flags = g_render_source_storage.groups[1].flags;
                                if (!(bool)((~(pass_flags >> 10)) & 1) && !(bool)((~(mode_flags >> 11)) & 1))
                                {
                                    draw_configured_pass_r18(10);
                                    shadow_map_blur();
                                    draw_render_mode(11);
                                }
                                light_pass_end();
                            }
                            g_render_view_storage.is_rendering_light = 0;
                            g_render_view_storage.flags = 0;
                            result = true;
                        }
                    }
                }
                g_object_shadow_round_setup_due = 1;
                g_simple_shadow_states_ready = 0;
            }
            else
            {
                if (g_object_shadow_round_setup_due)
                {
                    if (simple_shadow_begin())
                    {
                        g_simple_shadow_states_ready = 1;
                        g_object_shadow_round_setup_due = 0;
                    }
                    else g_simple_shadow_states_ready = 0;
                }
                if (g_simple_shadow_states_ready) shadow_draw_ground_quad(index, alpha);
            }
        }
    }
    return result;
}
