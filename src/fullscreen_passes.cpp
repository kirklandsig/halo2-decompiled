// @flags /O2 /arch:SSE /Gr
/* The drawing of a frame from its views down to the passes that cover a whole view: the fog by depth and in
   drifting sheets, the brightness curve, the screen transition, the picture around the crosshair and copies
   between render targets. It also holds the light that the structure's light samples give to objects. */

#include "cluster_mask_storage.h"
#include "render_state_cache.h"
#include "timed_effect.h"
#include "function_context_storage.h"
#include "filter_buffer_storage.h"
#include "shader_storage.h"
#include "render_state_storage.h"
#include "saved_frames_storage.h"
#include "projection_storage.h"
#include "vector_products.h"
#include "axis_rotation_matrix.h"
#include "view_context_storage.h"
#include "base_definitions.h"
#include "camera_storage.h"
#include "frame_storage.h"
#include "reset_storage.h"
#include "light_coefficients_storage.h"
#include "globals.h"
#include <xmmintrin.h>
#include <string.h>
#include <math.h>
#include <xtl.h>
#include "sampler_state.h"
#include "geometry_cache.h"
#include "window_channels.h"

struct s_interface_function_values
{
    vector3f ambient_color;
    vector3f shadow_direction;
    real light_vector_length, shadow_intensity;
    vector3f primary_light_color;
    vector3f primary_light_direction;
    vector3f secondary_light_color;
    vector3f fill_light_axis;
};

/* The context a model is drawn with: its object, the callback that gives the shaders their input values, and
   its light. */
struct s_interface_function_context
{
    long index;
    real (__stdcall *evaluate)(long context, long name);
    long node_matrices_index;
    byte unknown0c[4];
    s_interface_function_values values;
    short field_60;
    byte unknown62[0x12];
    bool available_tint_count;
    byte unknown75;
    bool transparency_amount, overlay_amount;
};

// Resets the context a model is drawn with: no object, no function source, a default light from above.
// @retail 0x2c3b0
void render_context_initialize(s_interface_function_context *context)
{
    s_interface_function_values *values = &context->values;
    context->index = NONE;
    context->node_matrices_index = NONE;
    context->available_tint_count = false;
    context->evaluate = NULL;
    context->overlay_amount = false;
    context->transparency_amount = false;
    values->ambient_color.i = 0.09f;
    values->primary_light_color.i = 0.12f;
    values->secondary_light_color.i = 0.09f;
    values->ambient_color.j = 0.09f;
    values->primary_light_color.j = 0.12f;
    values->secondary_light_color.j = 0.09f;
    values->ambient_color.k = 0.09f;
    values->primary_light_color.k = 0.12f;
    values->secondary_light_color.k = 0.09f;
    context->values.light_vector_length = 0.4f;
    context->values.shadow_intensity = 0.4f;
    values->primary_light_direction.i = (real)(cos(0.0) * cos(-1.2566370964050293));
    values->primary_light_direction.j = (real)(sin(0.0) * cos(-1.2566370964050293));
    values->primary_light_direction.k = (real)sin(-1.2566370964050293);
    vector3f const *direction = &values->primary_light_direction;
    vector3f *negative = &values->fill_light_axis;
    negative->i = 0.0f - direction->i;
    negative->j = 0.0f - direction->j;
    negative->k = 0.0f - direction->k;
    values->shadow_direction = values->primary_light_direction;
    context->field_60 = NONE;
}



struct s_render_player_view
{
	long mode, player_index, object_index;
	point3f position;
	vector3f forward, up;
	byte unknown30[4];
	real scale;
	byte unknown38[0x4c - 0x38];
	real near_distance, far_distance;
	byte unknown54[0x80 - 0x54];
	byte camera[0x74];
	byte lighting[0x24];
};
struct s_render_camera_viewport;
bool render_camera_get_clip_bounds(s_render_camera_viewport const *view, real *out);
bool camera_find_cluster(point3f *point, long *cluster, long *leaf);
bool cluster_get_sky(long cluster_index, long *sky_index, vector3f *vector, bool *found);
void fog_state_compute_for_view(long cluster_index, byte *out, point3f const *position,
	vector3f const *forward, byte kind, bool enabled);
struct s_speed_result
{
	long type;
	real amount;
	s_speed_shake shake;
};
void screen_fade_evaluate(long index, s_speed_result *result);
long player_get_index(long local_player_index);
void render_world_view(s_render_camera_viewport const *view, long cluster, long player,
	byte const *camera, bool enabled, long leaf, bool invalid, vector3f const *sky_color,
	long unknown0, long object, long object_index, byte kind, long sky_index,
	byte const *geometry, bool unknown1, long unknown2, byte const *lighting,
	long unknown3, s_speed_result const *speed);
struct s_default_color_view
{
	dword unknown0;
	vector3f vector;
};
extern s_default_color_view *g_color_argb_black;
extern long g_render_cache_view_index, g_render_last_cluster_indices[4], g_render_last_leaf_indices[4];

// Finds the cluster, sky and fog for a player view and evaluates the local player's screen fade.
// Fog can shorten the far distance. The world is drawn only if the view scale exceeds 0.0001.
// @retail 0x2b790
void render_player_view(s_render_player_view *view, bool enabled)
{
	struct location_indices { long cluster, leaf; bool invalid; long object; } location;
	s_speed_result speed;
	memcpy(&speed.shake, g_color_argb_black, sizeof(speed.shake));
	location.object = NONE;
	speed.amount = 0.0f;
	speed.type = 0;
	g_render_cache_view_index = view->player_index;
	location.cluster = g_render_last_cluster_indices[view->player_index];
	location.leaf = g_render_last_leaf_indices[view->player_index];
	if (camera_find_cluster(&view->position, &location.cluster, &location.leaf))
	{
		g_render_last_cluster_indices[view->player_index] = location.cluster;
		g_render_last_leaf_indices[view->player_index] = location.leaf;
		location.invalid = false;
	}
	else location.invalid = true;
	// The union reuses the sky color's space for the clip bounds to match the original's code.
	union { vector3f color; real bounds[4]; } sky;
	sky.color = *(vector3f const *)&g_color_argb_white->red;
	bool found = false;
	long sky_index;
	byte kind = cluster_get_sky(location.cluster, &sky_index, &sky.color, &found);
	byte geometry[0x120];
	fog_state_compute_for_view(location.cluster, geometry, &view->position, &view->forward, kind, true);
	if (found) *(vector3f *)(geometry + 4) = sky.color;
	if (geometry[0x18])
	{
		real distance = *(real *)(geometry + 0x14);
		if (view->far_distance > distance && distance > view->near_distance)
			view->far_distance = distance;
	}
	render_camera_get_clip_bounds((s_render_camera_viewport const *)&view->position, sky.bounds);
	if (view->object_index != NONE)
	{
		long player = player_get_index(view->object_index);
		location.object = *(long *)((byte *)g_player_records->data + (player & 0xffff) * 0x21c + 0x24);
		screen_fade_evaluate(view->object_index, &speed);
	}
	double const minimum_scale = 0.0001;
	if (view->scale > (real)minimum_scale)
		render_world_view((s_render_camera_viewport const *)&view->position, location.cluster, view->player_index,
			view->camera, enabled, location.leaf, location.invalid, &sky.color, 0, view->object_index,
			location.object, kind, sky_index, geometry, false, NONE, view->lighting, 0, &speed);
}

bool object_camera_get_transform(transform4x3f *out);
long render_target_get_screen_copy(void);
void __stdcall render_target_copy_screen(long target, bool multiple);
extern long g_object_camera[12];
extern byte g_object_camera_replaces_view;
struct s_cutscene_globals;
extern s_cutscene_globals *g_cutscene_globals;
s_render_player_view g_render_object_camera_player_view;
dword g_render_object_camera_view_initialized;

// Returns true if a player view has a valid object camera transform. The camera view is copied to an
// available target unless it replaces the player view. Outside a cutscene the camera is cleared afterward,
// so it must be set again each frame.
// @retail 0x25820
bool render_object_camera_view(s_render_player_view const *source)
{
	bool result = false;
	transform4x3f matrix;
	if (!source->mode && object_camera_get_transform(&matrix))
	{
		result = true;
		if (!(g_render_object_camera_view_initialized & 1))
		{
			g_render_object_camera_view_initialized |= 1;
			g_render_object_camera_player_view = *source;
		}
		g_render_object_camera_player_view.position = matrix.position;
		g_render_object_camera_player_view.forward = matrix.forward;
		g_render_object_camera_player_view.object_index = NONE;
		g_render_object_camera_player_view.up = matrix.up;
		real caption = *(real const *)(g_object_camera + 10);
		if (caption != 0.0f) g_render_object_camera_player_view.scale = caption * 0.017453292f;
		memcpy(g_render_object_camera_player_view.camera, &g_render_object_camera_player_view.position, sizeof(g_render_object_camera_player_view.camera));
		render_player_view(&g_render_object_camera_player_view, true);
		if (!g_object_camera_replaces_view)
		{
			long target = render_target_get_screen_copy();
			if (target != NONE) render_target_copy_screen(target, true);
		}
	}
	if (!g_cutscene_globals || !((byte *)g_cutscene_globals)[5])
	{
		memset(g_object_camera, 0, sizeof(g_object_camera));
		g_object_camera[0] = NONE;
		g_object_camera_replaces_view = false;
	}
	return result;
}

#include "render_memory.h"


struct s_model_section_nodes_view
{
	byte unknown00[0x34];
	byte *data;
	s_geometry_block_info block;
};

struct s_model_section_list_view
{
	byte unknown00[0x28];
	s_model_section_nodes_view *sections;
};

struct s_object_pointer_view
{
	byte unknown00[8];
	byte *object;
};

// Returns the world position of a node that a section of the object model is attached to, or null.
// @retail 0x23600
void *object_section_get_node_position(long tag, byte const *indices, long section_index, long object_index, long node_index)
{
	void *result = NULL;
	if (tag != NONE)
	{
		s_model_section_list_view *definition = (s_model_section_list_view *)g_tag_instances[tag & 0xffff].bytes;
		s_model_section_nodes_view *section = &definition->sections[indices[section_index]];
		if (geometry_cache_block_acquire(&section->block, 3))
		{
			byte *object = ((s_object_pointer_view *)g_object_headers->data)[object_index & 0xffff].object;
			byte *nodes = *(byte **)(section->data + 0x68);
			result = object + *(short *)(object + 0x116) + 0x28 + nodes[node_index] * 0x34;
		}
	}
	return result;
}

byte g_interleave_nibble_expansion_table[16] = { 0, 1, 4, 5, 16, 17, 20, 21, 64, 65, 68, 69, 80, 81, 84, 85 };

struct s_bucket_source
{
	byte unknown0[6];
	struct
	{
		word value;
		word unknown2;
	} entries[1];
};

/* An object that is lit in this frame: its index (key) and the handle of its lighting in the render memory.
   For each section of its model, data_offset is the place of the lighting in reals and data_count the
   number of nodes, at most two. Static samples store the last sampled light direction in scale. */
struct s_table_entry
{
	long key;
	long detail_level;
	long data_handle;
	long data_offset[16];
	byte data_count[16];
	vector3f scale;
};

struct s_surface_size
{
	short unknown0;
	short width;
	short count;
};

struct s_table_entry g_light_transfer_objects[24];
long g_light_transfer_entry_count;
real g_light_samples_update_time, g_light_samples_phase;
extern bool g_light_samples_animated;
void spherical_harmonics_interpolate(real const *first, real const *second, long size, real t, real *out);
real *spherical_harmonics_rotate(real *result, real const *rotation, real const *coefficients, unsigned long order);

/* Checks that the baked lighting matches the loaded structure. The sample count is checked separately. */
static inline bool structure_has_matching_samples(void)
{
    byte const *structure = (byte const *)g_level_baked_lighting;
    return structure && *(long const *)(structure + 0x80) > 0 && g_loaded_level_section &&
        *(long const *)(*(byte const **)(structure + 0x84) + 0x1c) != NONE &&
        *(long const *)(*(byte const **)(structure + 0x84) + 4) == *(long const *)((byte *)g_loaded_level_section + 8);
}

/* A light sample: the light at a position as nine coefficients for each color, and the axis and angle that it
   turns by in each frame. */
struct s_structure_light_sample
{
    point3f position;
    real red[9], green[9], blue[9];
    byte unknown78[0x1c];
    vector3f axis;
    real angle;
    vector3f direction;
    byte unknownb0[0x2c];
};

typedef char assert_22850_sample_size[(sizeof(s_structure_light_sample) == 0xdc) ? 1 : -1];
typedef char assert_22850_sample_axis[(offsetof(s_structure_light_sample, axis) == 0x94) ? 1 : -1];
typedef char assert_22850_sample_angle[(offsetof(s_structure_light_sample, angle) == 0xa0) ? 1 : -1];

struct s_structure_light_samples_view
{
    byte unknown00[0x38];
    long count;
    s_structure_light_sample *samples;
};

typedef char assert_22850_samples[(offsetof(s_structure_light_samples_view, samples) == 0x3c) ? 1 : -1];

// Clears the list of lit objects and rotates each light sample by its angle for this frame.
// A positive cycle length at offset 0x34 in the baked lighting makes all objects share the current light.
// A single sample supplies it directly. Otherwise the phase selects two adjacent samples to blend.
// @retail 0x22850
void light_samples_update(void)
{
    for (long entry_index = 0; entry_index < 24; ++entry_index)
    {
        s_table_entry *entry = &g_light_transfer_objects[entry_index];
        entry->data_handle = NONE;
        *(short *)&entry->detail_level = NONE;
        entry->key = NONE;
        memset(entry->data_offset, 0, sizeof(entry->data_offset));
        memset(entry->data_count, 0, sizeof(entry->data_count));
    }
    g_light_transfer_entry_count = 0;
    if (!structure_has_matching_samples()) return;
    s_structure_light_samples_view const *source = (s_structure_light_samples_view const *)g_level_baked_lighting->bsp;
    long count = source->count;
    if (count <= 0) return;
    for (long i = 0; i < count; ++i)
    {
        s_structure_light_sample *sample = &source->samples[i];
        if (sample->angle != 0.0f)
        {
            matrix3x3 rotation;
            axis_rotation_from_sine_cosine(&sample->axis, sinf(sample->angle), cosf(sample->angle), &rotation);
            real result[9];
            spherical_harmonics_rotate(result, (real const *)&rotation, sample->red, 3);
            memcpy(sample->red, result, sizeof(result));
            spherical_harmonics_rotate(result, (real const *)&rotation, sample->green, 3);
            memcpy(sample->green, result, sizeof(result));
            spherical_harmonics_rotate(result, (real const *)&rotation, sample->blue, 3);
            memcpy(sample->blue, result, sizeof(result));
        }
    }
    if (*(real const *)((byte *)g_level_baked_lighting + 0x34) > 0.0f)
    {
        real previous = g_light_samples_update_time;
        g_light_samples_update_time = (real)g_frame_parameters.time;
        real phase = (g_light_samples_update_time - previous) / *(real const *)((byte *)g_level_baked_lighting + 0x34) + g_light_samples_phase;
        phase -= (long)phase;
        g_light_samples_animated = true;
        g_light_samples_phase = phase;
        if (g_light_samples_phase < 0.0f)
            g_light_samples_phase = 0.0f;
        if (count == 1)
        {
            s_structure_light_sample const *samples = source->samples;
            memcpy(g_light_coefficients_storage.red, samples->red, sizeof(g_light_coefficients_storage.red));
            memcpy(g_light_coefficients_storage.green, samples->green, sizeof(g_light_coefficients_storage.green));
            memcpy(g_light_coefficients_storage.blue, samples->blue, sizeof(g_light_coefficients_storage.blue));
        }
        else
        {
            real step = 1.0f / (count - 1);
            long index = (long)(g_light_samples_phase / step);
            real fraction = (g_light_samples_phase - index * step) / step;
            s_structure_light_sample const *first = &source->samples[index];
            s_structure_light_sample const *second = &source->samples[index + 1];
            spherical_harmonics_interpolate(first->red, second->red, 3, fraction, g_light_coefficients_storage.red);
            spherical_harmonics_interpolate(first->green, second->green, 3, fraction, g_light_coefficients_storage.green);
            spherical_harmonics_interpolate(first->blue, second->blue, 3, fraction, g_light_coefficients_storage.blue);
        }
    }
    else
        g_light_samples_animated = false;
}

s_render_memory_arena g_render_memory_arena;

#include "camera_storage.h"
#include "window_channels.h"
struct s_render_frame_view;
extern double g_render_time;
extern long g_render_split_screen_layout, g_render_player_view_count, g_render_active_frame_mode;
extern dword g_render_frame_number;
void frame_apply_parameters(s_render_frame_parameters const *parameters);
void saved_screen_fade_draw(void);
void render_device_unbind_resources(void);
void visibility_slots_begin_view(long player);
void __stdcall render_interface_view(byte const *source);
void havok_overflow_pools_dispose(void);
void havok_scratch_pool_initialize(void);

// Resets the frame's render memory and draws player views for mode zero and interface views otherwise.
// If the physics scratch pool is in use, it is released before drawing and restored afterward.
// @retail 0x2b5d0
void draw_all_views(long mode, long count, long players, long layout, s_render_frame_view const *source)
{
	bool restore = g_havok_scratch_pool != 0;
	if (restore)
		havok_overflow_pools_dispose();
	s_render_frame_parameters parameters;
	++g_render_frame_number;
	g_render_player_view_count = players;
	g_render_split_screen_layout = layout;
	g_render_memory_arena.workspace.size = 0;
	g_render_memory_arena.count = 0;
	g_render_memory_arena.field_27018 = 0;
	memset((*(dword (*)[64])g_cluster_mask_storage.bits), 0, 16 * sizeof(dword));
	g_render_active_frame_mode = mode;
	*(real *)&g_render_memory_arena.field_27020[0x1c] = 98304.0f;
	memset(&parameters, 0, sizeof(parameters));
	parameters.mode = mode;
	parameters.time = g_render_time;
	frame_apply_parameters(&parameters);
	*(long *)g_window_manager.render_window_index = NONE;
	for (long i = 0; i < count; i++)
	{
		s_render_player_view *view = (s_render_player_view *)source + i;
		if (!view->mode)
		{
			if (!render_object_camera_view(view) || !g_object_camera_replaces_view)
			{
				visibility_slots_begin_view(view->player_index);
				render_player_view(view, false);
				g_render_state_storage.player_index = NONE;
				*(vector3f *)&g_reset_storage.unknown_485a74[0x485b14 - 0x485a74] = g_render_view_storage.camera.forward;
			}
		}
		else
			render_interface_view((byte const *)view);
	}
	saved_screen_fade_draw();
	render_device_unbind_resources();
	if (restore)
		havok_scratch_pool_initialize();
	g_render_active_frame_mode = 0;
}

// Clears the render memory, which is handed out in pieces during a frame, and its counts.
// @retail 0x1d660
void render_memory_initialize(void)
{
	g_render_memory_arena.workspace.size = 0;
	g_render_memory_arena.count = 0;
	memset(g_render_memory_arena.workspace.data, 0, sizeof(g_render_memory_arena.workspace.data));
	g_render_memory_arena.active = false;
	g_render_memory_arena.field_27014 = 0;
	g_render_memory_arena.field_27018 = 0;
	g_render_memory_arena.field_2701c = 0;
	g_render_memory_arena.record_count = 0;
	memset(g_render_memory_arena.records, 0, sizeof(g_render_memory_arena.records));
	g_render_memory_arena.initialized = true;
}

// Gives each section its offset and its number of lit nodes, at most two, and returns the total.
// @retail 0x23540
long light_transfer_set_section_offsets(
	short count,
	s_bucket_source const *source,
	s_table_entry *entry,
	long multiplier)
{
	long total = 0;
	for (long i = 0; i < count; i++)
	{
		entry->data_offset[i] = total * multiplier;
		long value = source->entries[i].value;
		if (value > 2)
			value = 2;
		total += value;
		entry->data_count[i] = (byte)value;
	}
	return total;
}

// Builds a transform with scale 1 from three rows of four numbers.
// @retail 0x235a0
void transform_from_matrix_rows(
	real const *source,
	transform4x3f *matrix)
{
	matrix->forward.i = source[0];
	matrix->left.i = source[1];
	matrix->up.i = source[2];
	matrix->position.x = source[3];
	matrix->forward.j = source[4];
	matrix->left.j = source[5];
	matrix->up.j = source[6];
	matrix->position.y = source[7];
	matrix->forward.k = source[8];
	matrix->left.k = source[9];
	matrix->up.k = source[10];
	matrix->position.z = source[11];
	matrix->scale = 1.0f;
}

// @retail 0x24550
real distance_sq3f(
	point3f const *a,
	point3f const *b)
{
	vector3f v;
	v.i = b->x - a->x;
	v.j = b->y - a->y;
	v.k = b->z - a->z;
	real sum = v.k * v.k;
	sum += v.i * v.i;
	sum += v.j * v.j;
	return sum;
}

// The definition is inline to match the code of its callers in the original.
// @retail 0x24590
inline real magnitude3d(
	vector3f const *v)
{
	return (real)sqrt(v->i*v->i + v->j*v->j + v->k*v->k);
}

// Interleaves the bits of two words, the first in the odd places, as swizzled textures are addressed.
// @retail 0x24e50
dword interleave_word_bits(
	word a,
	word b)
{
	return
		((((((((g_interleave_nibble_expansion_table[a >> 12] << 1 | g_interleave_nibble_expansion_table[b >> 12]) << 7 | g_interleave_nibble_expansion_table[(a >> 8) & 0xf]) << 1 | g_interleave_nibble_expansion_table[(b >> 8) & 0xf]) << 7 | g_interleave_nibble_expansion_table[(a >> 4) & 0xf]) << 1 | g_interleave_nibble_expansion_table[(b >> 4) & 0xf]) << 7 | g_interleave_nibble_expansion_table[a & 0xf]) << 1) | g_interleave_nibble_expansion_table[b & 0xf]);
}

__inline void histogram_add(
	real *histogram,
	byte const &index)
{
	histogram[index] += 1.0f;
}

// Counts how often each of the 256 brightness values occurs in a picture of 64 by 48 pixels.
// @retail 0x24a70
void exposure_histogram_count_pixels(
	real *histogram,
	dword const *pixels,
	word stride)
{
	memset(histogram, 0, 256 * sizeof(real));
	long y = 48;
	do
	{
		for (long x = 0; x < 64; x++)
			histogram_add(histogram, (byte)*pixels++);
		pixels += stride - 64;
	} while (--y);
}

// Divides the 256 entries of the histogram by their sum.
// @retail 0x24b80
void exposure_histogram_normalize(
	real *histogram)
{
	real total = 0.0f;
	for (long i = 0; i < 256; i++)
		total += histogram[i];
	if (total != 0.0f)
	{
		real inverse = 1.0f / total;
		for (long i = 0; i < 256; i++)
			histogram[i] *= inverse;
	}
}

/* Gives the depth (out[2]) and the depth without perspective (out[3]) of a point at distance x, each from 0
   to 16777215, the range of the 24 bit depth buffer. */
__inline void clip_depth_terms(
	real *out,
	real x)
{
	real scale;
	real v;
	real w;

	scale = g_render_clip_distances.hi / (g_render_clip_distances.hi - g_render_clip_distances.lo);
	v = (scale * x - g_render_clip_distances.lo * scale) / x * 16777215.0f;
	if (0.0f > v)
		v = 0.0f;
	else if (v > 16777215.0f)
		v = 16777215.0f;
	out[2] = v;

	w = x / g_render_clip_distances.hi;
	w = w * 16777215.0f;
	if (0.0f > w)
		w = 0.0f;
	else if (w > 16777215.0f)
		w = 16777215.0f;
	out[3] = w;
}

// The vertex callbacks of screen_quad_draw return false for unused attributes. Mode 0 gives the position
// and modes 1 to 4 give texture coordinates. The two components of t run from 0 to 1 within bounds
// (left, right, top, bottom). This callback maps the view onto a 64 by 48 brightness image.
// @retail 0x24860
bool __stdcall exposure_sample_vertex(
	long mode,
	real const *bounds,
	real const *t,
	real *out,
	long unused)
{
	switch (mode)
	{
		case 0:
			out[0] = t[0] * 64.0f;
			out[1] = t[1] * 48.0f;
			clip_depth_terms(out, 1.0f);
			return true;
		case 1:
			out[0] = (bounds[1] - bounds[0]) * t[0] + bounds[0];
			out[1] = (bounds[3] - bounds[2]) * t[1] + bounds[2];
			out[2] = 0.0f;
			out[3] = 1.0f;
			return true;
		default:
			return false;
	}
}

// Gives the position and one texture coordinate of a point in the rectangle; used when no other is given.
// @retail 0x254c0
bool __stdcall screen_quad_default_vertex(
	long mode,
	real const *bounds,
	real const *t,
	real *out,
	long unused)
{
	switch (mode)
	{
		case 0:
			out[0] = (bounds[1] - bounds[0]) * t[0] + bounds[0];
			out[1] = (bounds[3] - bounds[2]) * t[1] + bounds[2];
			clip_depth_terms(out, 1.0f);
			return true;
		case 1:
			out[0] = (bounds[1] - bounds[0]) * t[0] + bounds[0];
			out[1] = (bounds[3] - bounds[2]) * t[1] + bounds[2];
			out[2] = 0.0f;
			out[3] = 1.0f;
			return true;
		default:
			return false;
	}
}

real g_fullscreen_pass_depth;
extern real g_render_far_depth;

#include "filter_kernel_storage.h"
void screen_quad_get_vertex_position(real const *a, real const *b, real *out, real x);

// Gives the position, texture coordinates and depth mapping of a corner of the fog layer quad.
// @retail 0x26710
bool __stdcall fog_layers_vertex(long mode, real const *bounds, real const *t, real *out, long unused)
{
	/* The addresses are taken to match the original's code. */
	(void)&mode;
	(void)&bounds;
	(void)&t;
	(void)&out;
	(void)&unused;
	if (g_fullscreen_pass_depth <= 0.0f)
		g_fullscreen_pass_depth = g_render_far_depth;
	switch (mode)
	{
	case 0:
		screen_quad_get_vertex_position(bounds, t, out, g_fullscreen_pass_depth);
		break;
	case 2:
		{
			real span = g_frame_storage.first_layer_end - g_frame_storage.first_layer_start;
			real scale = 1.0f / (0.0001f > span ? 0.0001f : span);
			out[0] = g_frame_storage.camera.far_distance * scale;
			out[1] = 0.0f;
			out[2] = 0.0f - g_frame_storage.first_layer_start * scale;
			out[3] = 0.0f;
			break;
		}
	case 3:
		{
			real span = g_frame_storage.second_layer_end - g_frame_storage.second_layer_start;
			real scale = 1.0f / (0.0001f > span ? 0.0001f : span);
			out[0] = g_frame_storage.camera.far_distance * scale;
			out[1] = 0.0f;
			out[2] = 0.0f - g_frame_storage.second_layer_start * scale;
			out[3] = 0.0f;
			break;
		}
	case 1: case 4:
		out[0] = (bounds[1] - bounds[0]) * t[0] + bounds[0];
		out[1] = (bounds[3] - bounds[2]) * t[1] + bounds[2];
		out[2] = 0.0f;
		out[3] = 1.0f;
		break;
	default: return false;
	}
	return true;
}

// Gives the half size position and the moved, scaled coordinates of the four fog sheets for a corner.
// @retail 0x26ca0
bool __stdcall fog_sheets_blend_vertex(long mode, real const *bounds, real const *t, real *out, long unused)
{
	real const *matrix = g_filter_kernel_storage.rows[mode];
	if (g_fullscreen_pass_depth <= 0.0f)
		g_fullscreen_pass_depth = g_render_far_depth;
	switch (mode)
	{
	case 1:
	case 2:
	case 3:
	case 4:
	{
		out[0] = (t[0] * 2.0f - 1.0f) * matrix[6] - (t[1] * 2.0f - 1.0f) * matrix[7] * g_filter_kernel_storage.aspect + matrix[9];
		out[1] = (t[0] * 2.0f - 1.0f) * matrix[10] - (t[1] * 2.0f - 1.0f) * matrix[11] * g_filter_kernel_storage.aspect + matrix[13];
		out[2] = 0.0f;
		out[3] = 1.0f;
		return true;
	}
	case 0:
	{
		out[0] = (bounds[1] - bounds[0]) * t[0] + bounds[0];
		out[1] = (bounds[3] - bounds[2]) * t[1] + bounds[2];
		clip_depth_terms(out, 1.0f);
		out[0] *= g_filter_kernel_storage.scale;
		out[1] *= g_filter_kernel_storage.scale;
		return true;
	}
	}
	return false;
}

// Gives the position and texture coordinate of a corner when the saved fog sheets go on the screen.
// @retail 0x27960
bool __stdcall fog_sheets_composite_vertex(long mode, real const *bounds, real const *t, real *out, long unused)
{
	/* The addresses are taken to match the original's code. */
	(void)&mode;
	(void)&bounds;
	(void)&t;
	(void)&out;
	(void)&unused;
	if (g_fullscreen_pass_depth <= 0.0f)
		g_fullscreen_pass_depth = g_render_far_depth;
	real x = g_fullscreen_pass_depth;
	switch (mode)
	{
	case 0:
		out[0] = (bounds[1] - bounds[0]) * t[0] + bounds[0];
		out[1] = (bounds[3] - bounds[2]) * t[1] + bounds[2];
		{
		s_range const *range = &g_render_clip_distances;
		real scale = range->hi / (range->hi - range->lo);
		real depth = scale * x;
		depth -= range->lo * scale;
		depth = depth / x * 16777215.0f;
		if (0.0f > depth) depth = 0.0f;
		else if (depth > 16777215.0f) depth = 16777215.0f;
		out[2] = depth;
		real reciprocal = x / range->hi * 16777215.0f;
		if (0.0f > reciprocal) reciprocal = 0.0f;
		else if (reciprocal > 16777215.0f) reciprocal = 16777215.0f;
		out[3] = reciprocal;
		}
		return true;
	case 1:
		out[0] = (bounds[1] - bounds[0]) * t[0] + bounds[0];
		out[1] = (bounds[3] - bounds[2]) * t[1] + bounds[2];
		out[2] = 0.0f;
		out[3] = 1.0f;
		return true;
	default:
		return false;
	}
}

/* Returns the place of an object in g_light_transfer_objects, or NONE. */
__inline long find_table_entry(
	long key)
{
	short i;
	for (i = 0; i < g_light_transfer_entry_count; i++)
	{
		if (g_light_transfer_objects[i].key == key)
			return i;
	}
	return NONE;
}

struct s_light_transfer_section
{
	long key;
	long count;
};

struct s_light_transfer_level
{
	long unknown00;
	long count;
	s_light_transfer_section *entries;
};

struct s_light_transfer_definition
{
	byte unknown00[0x14];
	long count;
	s_light_transfer_level *groups;
	byte unknown1c[0x14];
	byte *data;
	s_geometry_block_info block;
};

#define MIN(a, b) ((a) < (b) ? (a) : (b))

// Returns the per vertex lighting weights of a model section for a lit object, or null.
// @retail 0x24490
void *light_transfer_get_vertex_stream(long key, s_light_transfer_definition *definition, long entry_key)
{
	long index = find_table_entry(key);
	if (index == NONE)
		return NULL;
	long level = (short)g_light_transfer_objects[index].detail_level;
	long group = MIN(5 - level, definition->count - 1);
	s_light_transfer_level *block = &definition->groups[group];
	for (long i = 0; i < block->count; i++)
	{
		s_light_transfer_section *entry = &block->entries[i];
		if (entry->key == entry_key)
		{
			long count = entry->count / 5;
			if (!geometry_cache_block_acquire(&definition->block, 3))
				return NULL;
			byte *data = definition->data;
			long size = data[0] == 0x39 ? count * 10 : count * 20;
			*(long *)(data + 4) = size;
			*(long *)(data + 8) = size;
			return data;
		}
	}
	return NULL;
}

// Uses the low 28 bits of a render memory handle as a byte offset. A set sign bit gives null.
// @retail 0x1d6b0
real *table_entry_data(
	long handle)
{
	byte *base = NULL;
	if (handle != NONE && !(handle & 0x80000000))
		base = g_render_memory_arena.workspace.data + (handle & 0xfffffff);
	return (real *)base;
}

// Loads the lighting worked out for a section of an object into the vertex shader.
// @retail 0x24040
void light_transfer_set_shader_constants(
	long key,
	s_surface_size const *size,
	long index)
{
	long entry_index = find_table_entry(key);
	if (entry_index == NONE)
		return;

	real *data = table_entry_data(g_light_transfer_objects[entry_index].data_handle) + g_light_transfer_objects[entry_index].data_offset[index];
	long total = (size->count * 3 + 4) * size->width;
	byte stored = g_light_transfer_objects[entry_index].data_count[index];
	long count;
	if (stored > 2)
		count = 2;
	else
	{
		count = stored;
		if (count <= 0)
			return;
	}

	long vectors = (count * total) / 4;
	real constants[4] = { 1.0f, 4.0f, 10200.5f, 0.0039254902f };

	D3DDevice_SetVertexShaderConstant(-28, &g_light_transfer_objects[entry_index].scale, 1);
	D3DDevice_SetVertexShaderConstant(-27, constants, 1);
	D3DDevice_SetVertexShaderConstant(-26, data, vectors);
}

/* The lighting data of a corner: the index of a block of 16 reals, kept as a real, and four weights. */
struct s_sample_point
{
	real index;
	real weight[4];
};

// Works out the light color at a point in a triangle of a lit object, each part from 0 to 1. scale_out gets
// the stored light direction multiplied by 0.8. Returns false if the object has no entry this frame.
// @retail 0x241c0
bool light_transfer_sample_triangle(
	long key,
	long block,
	vector3f *scale_out,
	long index,
	s_sample_point const *point0,
	s_sample_point const *point1,
	s_sample_point const *point2,
	real fraction0,
	real fraction1,
	vector3f *result)
{
	long entry_index = find_table_entry(key);
	if (entry_index != NONE)
	{
		*scale_out = g_light_transfer_objects[entry_index].scale;
		scale_out->i *= 0.8f;
		scale_out->j *= 0.8f;
		scale_out->k *= 0.8f;

		real const *data = table_entry_data(g_light_transfer_objects[entry_index].data_handle) + g_light_transfer_objects[entry_index].data_offset[index];
		if (block > g_light_transfer_objects[entry_index].data_count[index] - 1)
			block = 0;
		data += block * 160;

		s_sample_point const *points[3] = { point0, point1, point2 };
		real corner[3][3];
		long i = 0;
		do
		{
			s_sample_point const *point = points[i];
			real const *m = data + (long)point->index * 16;
			real x = m[6] * point->weight[2];
			x += m[4] * point->weight[0];
			x += m[7] * point->weight[3];
			x += m[5] * point->weight[1];
			x += m[0];
			corner[i][0] = x;
			real y = m[10] * point->weight[2];
			y += m[8] * point->weight[0];
			y += m[11] * point->weight[3];
			y += m[9] * point->weight[1];
			y += m[1];
			corner[i][1] = y;
			real z = m[14] * point->weight[2];
			z += m[12] * point->weight[0];
			z += m[15] * point->weight[3];
			z += m[13] * point->weight[1];
			z += m[2];
			corner[i][2] = z;
			i++;
		}
		while (i < 3);

		for (long k = 0; k < 3; k++)
		{
			real v = (corner[1][k] - corner[0][k]) * fraction0 + (corner[2][k] - corner[0][k]) * fraction1 + corner[0][k];
			real r = v;
			if (v > 1.0f)
				r = 1.0f;
			if (0.0f > v)
				r = 0.0f;
			result->n[k] = r;
		}
		return true;
	}
	return false;
}

struct s_block_layout
{
	short size;
	short groups;
	short columns;
};

/* The dot product of two rows of nine numbers. */
PRIVATE __forceinline real block_dot_product9(real const *a, real const *b)
{
	real result;
	__asm
	{
		mov ecx, a
		mov edx, b
		movlps xmm0, qword ptr [ecx]
		movlps xmm1, qword ptr [edx]
		movlps xmm2, qword ptr [ecx + 0x10]
		movlps xmm3, qword ptr [edx + 0x10]
		movhps xmm0, qword ptr [ecx + 8]
		movhps xmm1, qword ptr [edx + 8]
		movhps xmm2, qword ptr [ecx + 0x18]
		movhps xmm3, qword ptr [edx + 0x18]
		mulps xmm0, xmm1
		mulps xmm2, xmm3
		addps xmm0, xmm2
		movss xmm1, dword ptr [ecx + 0x20]
		movhlps xmm2, xmm0
		mulss xmm1, dword ptr [edx + 0x20]
		addps xmm0, xmm2
		addss xmm1, xmm0
		shufps xmm0, xmm0, 0x55
		addss xmm0, xmm1
		movss result, xmm0
	}
	return result;
}

// Multiplies the stored transfer vectors of a model by the red, green and blue light coefficients.
// @retail 0x23ca0
void light_transfer_apply_coefficients(
	s_block_layout const *layout,
	real const *data,
	real const *vector0,
	real const *vector1,
	real const *vector2,
	real *out)
{
	long block_size = layout->size * layout->size;
	long group_size = block_size * 3;
	long stride = (layout->columns + 1) * group_size;
	for (long i = 0; i < layout->groups; i++)
	{
		real dot0 = block_dot_product9(data + stride * i, vector0);
		real dot1 = block_dot_product9(data + stride * i + block_size, vector1);
		real dot2 = block_dot_product9(data + stride * i + block_size * 2, vector2);
		out[(layout->columns * 3 + 4) * i] = dot0;
		out[(layout->columns * 3 + 4) * i + 1] = dot1;
		out[(layout->columns * 3 + 4) * i + 2] = dot2;
		real *row = out + (layout->columns * 3 + 4) * i + 4;
		for (long j = 0; j < layout->columns; j++)
		{
			real cell_dot0 = block_dot_product9(data + stride * i + group_size * (j + 1), vector0);
			real cell_dot1 = block_dot_product9(data + stride * i + group_size * (j + 1) + block_size, vector1);
			real cell_dot2 = block_dot_product9(data + stride * i + group_size * (j + 1) + block_size * 2, vector2);
			row[j] = cell_dot0;
			row[layout->columns + j] = cell_dot1;
			row[layout->columns * 2 + j] = cell_dot2;
		}
	}
}

struct s_exposure_range
{
    real low, high, average;
    real smoothed_low, smoothed_high, smoothed_average;
};

/* Moves a smoothed value 16 percent of the way to a new one. Both branches are the same in the original. */
PRIVATE __forceinline real histogram_blend(real previous, real value)
{
    real result;
    if (previous > value)
        result = previous * (1.0f - 0.16f) + value * 0.16f;
    else
        result = previous * (1.0f - 0.16f) + value * 0.16f;
    return result;
}

// Measures the brightness range and average. The high end is the first bin to reach a cumulative 1%
// counting from the brightest bin down. The low test succeeds at once, so the low end is always zero.
// The smoothed low is fixed at zero and the smoothed high is limited to 0.7 through 1.
// @retail 0x24c70
void exposure_histogram_measure_range(real const *histogram, s_exposure_range *range)
{
    real low, high;
    real sum = 0.0f;
    for (long i = 0; i < 256; ++i)
    {
        sum += histogram[i];
        if (sum >= 0.0f)
        {
            low = (real)i * (1.0f / 255.0f);
            break;
        }
    }
    sum = 0.0f;
    for (long j = 255; j >= 0; --j)
    {
        sum += histogram[j];
        if (sum >= 0.01f)
        {
            high = (real)j * (1.0f / 255.0f);
            break;
        }
    }
    sum = 0.0f;
    for (long k = 0; k < 256; ++k)
        sum += (real)k * histogram[k];
    real average = sum * (1.0f / 255.0f);
    range->low = low;
    range->high = high;
    range->average = average;
    range->smoothed_low = histogram_blend(range->smoothed_low, low);
    range->smoothed_high = histogram_blend(range->smoothed_high, high);
    range->smoothed_average = range->smoothed_average * 0.8f + average * 0.2f;
    range->smoothed_low = range->smoothed_low < 0.0f ? 0.0f : range->smoothed_low > 0.0f ? 0.0f : range->smoothed_low;
    range->smoothed_high = range->smoothed_high < 0.7f ? 0.7f : range->smoothed_high > 1.0f ? 1.0f : range->smoothed_high;
    range->smoothed_average = range->smoothed_average < range->smoothed_low ? range->smoothed_low :
        range->smoothed_average > range->smoothed_high ? range->smoothed_high : range->smoothed_average;
}

namespace D3D { namespace PixelJar {
    void __stdcall FindSurfaceWithinTexture(D3DPixelContainer *container, D3DCUBEMAP_FACES face, unsigned int level,
        byte **bits, dword *pitch, dword *width, dword *height, dword *slice);
} }

void *render_target_get_texture(long index);
struct s_histogram_state
{
    s_exposure_range range;
    real *histogram;
};

struct s_render_target
{
    byte unknown00[4];
    long sub_header[5];
    long elements[4][6];
    long element_count;
    byte unknown7c[4];
    long width, height;
    void *data;
    byte unknown8c[8];
    bool flag94;
    byte is_pending_release;
    byte unknown96[2];
};
extern s_render_target g_render_targets[39];

// Called back when the graphics device has drawn the brightness picture: counts its pixels and measures their
// range.
// @retail 0x24970
void __cdecl exposure_histogram_read_back(s_histogram_state *state)
{
    (void)&state;
    real *histogram = state->histogram;
    XSaveFloatingPointStateForDpc();
    s_render_target *entry = g_render_targets + 14;
    D3DPixelContainer *texture = NULL;
    if (entry->data && !entry->is_pending_release)
        texture = (D3DPixelContainer *)entry->sub_header;
    byte *bits;
    dword pitch, width, height, slice;
    D3D::PixelJar::FindSurfaceWithinTexture(texture, (D3DCUBEMAP_FACES)0, 0,
        &bits, &pitch, &width, &height, &slice);
    exposure_histogram_count_pixels(histogram, (dword const *)bits, (word)(pitch >> 2));
    exposure_histogram_normalize(histogram);
    exposure_histogram_measure_range(histogram, &state->range);
    XRestoreFloatingPointStateForDpc();
}

// Gives the position, coordinates and depth mapping of a corner when fog sheets are cut by depth.
// @retail 0x27520
bool __stdcall fog_sheets_depth_vertex(long mode, real const *bounds, real const *t, real *out, long unused)
{
    if (g_fullscreen_pass_depth <= 0.0f)
        g_fullscreen_pass_depth = g_render_far_depth;
    switch (mode)
    {
    case 0:
        screen_quad_get_vertex_position(bounds, t, out, g_fullscreen_pass_depth);
        return true;
    case 1:
        out[0] = (bounds[1] - bounds[0]) * t[0] + bounds[0];
        out[1] = (bounds[3] - bounds[2]) * t[1] + bounds[2];
        out[2] = 0.0f;
        out[3] = 1.0f;
        return true;
    case 2:
        if (g_filter_kernel_storage.cuts_sheets_separately)
        {
            real end = g_frame_storage.bounds.hi;
            real begin = g_frame_storage.bounds.lo;
            real scale = 1.0f / (0.0001f > end - begin ? 0.0001f : g_frame_storage.bounds.hi - g_frame_storage.bounds.lo);
            out[0] = g_frame_storage.camera.far_distance * scale;
            out[1] = 0.0f;
            out[2] = 0.0f - g_frame_storage.bounds.lo * scale;
            out[3] = 0.0f;
            return true;
        }
        out[0] = (bounds[1] - bounds[0]) * t[0] + bounds[0];
        out[1] = (bounds[3] - bounds[2]) * t[1] + bounds[2];
        out[2] = 0.0f;
        out[3] = 1.0f;
        out[0] *= g_filter_kernel_storage.scale;
        out[1] *= g_filter_kernel_storage.scale;
        return true;
    case 3:
        {
            real end = g_frame_storage.bounds.hi;
            real begin = g_frame_storage.bounds.lo;
            real scale = 1.0f / (0.0001f > end - begin ? 0.0001f : g_frame_storage.bounds.hi - g_frame_storage.bounds.lo);
            out[0] = g_frame_storage.camera.far_distance * scale;
            out[1] = 0.0f;
            out[2] = 0.0f - g_frame_storage.bounds.lo * scale;
            out[3] = 0.0f;
            return true;
        }
    case 4:
        out[0] = (bounds[1] - bounds[0]) * t[0] + bounds[0];
        out[1] = (bounds[3] - bounds[2]) * t[1] + bounds[2];
        out[2] = 0.0f;
        out[3] = 1.0f;
        out[0] *= g_filter_kernel_storage.scale;
        out[1] *= g_filter_kernel_storage.scale;
        return true;
    default:
        return false;
    }
}

// Gives the position and coordinates of a corner in the screen transition, with its warp and zoom.
// @retail 0x298f0 standard
bool __stdcall screen_transition_vertex(long mode, real const *bounds, real const *t, real *out, long unused)
{
    if (g_fullscreen_pass_depth <= 0.0f)
        g_fullscreen_pass_depth = g_render_far_depth;
    switch (mode)
    {
    case 0:
        screen_quad_get_vertex_position(bounds, t, out, g_fullscreen_pass_depth);
        break;
    case 2:
        if (g_filter_buffer_storage.data[0x41] && g_filter_buffer_storage.data[1])
        {
            out[0] = *(real *)(g_filter_buffer_storage.data + 0x24);
            out[1] = 0.0f;
            out[2] = t[0] * 640.0f;
            out[3] = 0.0f;
            break;
        }
    case 3:
        if (g_filter_buffer_storage.data[0x41] && g_filter_buffer_storage.data[1])
        {
            out[0] = 0.0f;
            out[1] = *(real *)(g_filter_buffer_storage.data + 0x28);
            out[2] = t[1] * 480.0f;
            out[3] = 0.0f;
            break;
        }
    case 1: case 4:
        {
            out[0] = (bounds[1] - bounds[0]) * t[0] + bounds[0];
            out[1] = (bounds[3] - bounds[2]) * t[1] + bounds[2];
            out[2] = 0.0f;
            out[3] = 1.0f;
            real strength = *(real *)(g_filter_buffer_storage.data + 0x3c);
            if (strength != 0.0f)
            {
                real fraction = (5 - mode) * 0.25f;
                real x = fraction * (*(real *)(g_filter_buffer_storage.data + 0x1c) * strength) + 1.0f;
                real y = fraction * (*(real *)(g_filter_buffer_storage.data + 0x20) * strength) + 1.0f;
                real inverse_x = x > 0.0f ? 1.0f / x : 0.0f;
                real inverse_y = y > 0.0f ? 1.0f / y : 0.0f;
                out[0] = (bounds[1] - bounds[0]) * (1.0f - inverse_x) * 0.5f + out[0] * inverse_x;
                out[1] = (bounds[3] - bounds[2]) * (1.0f - inverse_y) * 0.5f + out[1] * inverse_y;
                break;
            }
            if (mode != 1) goto failed;
            break;
        }
    default:
    failed:
        return false;
    }
    return true;
}

extern D3DPIXELSHADERDEF g_render_pixel_shader_definition;
extern long g_render_main_target_index;
extern byte *g_render_globals_definition;
void surface_select_with_viewport(short index, short element, bool use_depth);
void device_state_write_cached(D3DRENDERSTATETYPE state, dword value);
bool pixel_shader_apply(D3DPIXELSHADERDEF const *program);
struct s_shader_cache;
void vertex_shader_load(s_shader_cache *state, long tag, long index);
void __stdcall vertex_shader_apply(void *state);
dword __cdecl pack_alpha_and_color3f(real alpha, color3f const *color);

// Sets the states for covering the view with the plain color of the third fog layer, if it shows.
// @retail 0x26520
bool __stdcall fog_flat_begin(void *context)
{
    g_fullscreen_pass_depth = g_render_far_depth;
    if (g_frame_storage.alpha > 0.0f)
    {
        surface_select_with_viewport((short)g_render_main_target_index, 0, true);
        device_state_write_cached(D3DRS_COLORWRITEENABLE, 0x1010101);
        device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
        device_state_write_cached(D3DRS_SRCBLEND, D3DBLEND_CONSTANTCOLOR);
        device_state_write_cached(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
        device_state_write_cached(D3DRS_BLENDOP, D3DBLENDOP_ADD);
        device_state_write_cached(D3DRS_BLENDCOLOR, 0xffffff);
        device_state_write_cached(D3DRS_ALPHATESTENABLE, 0);
        device_state_write_cached(D3DRS_CULLMODE, 0);
        device_state_write_cached(D3DRS_STENCILENABLE, 0);
        device_state_write_cached(D3DRS_ZENABLE, 2);
        device_state_write_cached(D3DRS_ZWRITEENABLE, 0);
        device_state_write_cached(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
        device_state_write_cached(D3DRS_ZBIAS, 0);
        memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
        g_render_pixel_shader_definition.PSCombinerCount = 0x11001;
        g_render_pixel_shader_definition.PSFinalCombinerConstant0 = pack_alpha_and_color3f(g_frame_storage.alpha, &g_frame_storage.color);
        g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 0x1200000;
        g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0x1100;
        pixel_shader_apply(&g_render_pixel_shader_definition);
        vertex_shader_load((s_shader_cache *)g_shader_storage.binding_cache, *(long *)(*(byte **)(g_render_globals_definition + 0x5c) + 0x64), 0);
        vertex_shader_apply(g_shader_storage.binding_cache);
        return true;
    }
    return false;
}

void texture_stage_bind_render_target(short stage, short index);

void texture_stage_state_write_direct(dword stage, D3DTEXTURESTAGESTATETYPE type, dword value);

// Sets the states for copying the screen, smoothed, into the small crosshair texture.
// @retail 0x2b000
bool __stdcall crosshair_capture_begin(void *context)
{
    g_fullscreen_pass_depth = g_render_far_depth;
    surface_select_with_viewport(16, 0, false);
    texture_stage_bind_render_target(0, (short)g_render_main_target_index);
    sampler_state_write(0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
    sampler_state_write(0, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
    sampler_state_write(0, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
    sampler_state_write(0, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
    sampler_state_write(0, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
    sampler_state_write(0, D3DTSS_MIPFILTER, 0);
    sampler_state_write(0, D3DTSS_MAXANISOTROPY, 0);
    sampler_state_write(0, D3DTSS_MIPMAPLODBIAS, 0);
    sampler_state_write(0, D3DTSS_MAXMIPLEVEL, 0);
    sampler_state_write(0, D3DTSS_COLORSIGN, 0);
    sampler_state_write(0, D3DTSS_ALPHAKILL, 0);
    device_state_write_cached(D3DRS_COLORWRITEENABLE, 0x10101);
    device_state_write_cached(D3DRS_ALPHABLENDENABLE, 0);
    device_state_write_cached(D3DRS_ALPHATESTENABLE, 0);
    device_state_write_cached(D3DRS_CULLMODE, 0);
    device_state_write_cached(D3DRS_STENCILENABLE, 0);
    device_state_write_cached(D3DRS_ZENABLE, 0);
    device_state_write_cached(D3DRS_ZBIAS, 0);
    memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
    g_render_pixel_shader_definition.PSTextureModes = 1;
    g_render_pixel_shader_definition.PSCombinerCount = 0x11001;
    g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 8;
    g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0;
    D3DDevice_SetPixelShaderProgram(&g_render_pixel_shader_definition);
    vertex_shader_load((s_shader_cache *)g_shader_storage.binding_cache, *(long *)(*(byte **)(g_render_globals_definition + 0x5c) + 0x64), 0);
    vertex_shader_apply(g_shader_storage.binding_cache);
    return true;
}

// Sets the states for a plain copy from one render target to another during the screen transition.
// @retail 0x296c0 standard
bool __stdcall screen_transition_copy_begin(long context)
{
    if (!g_filter_buffer_storage.data[0] && !g_filter_buffer_storage.data[1])
        return false;
    g_fullscreen_pass_depth = g_render_far_depth;
    surface_select_with_viewport(*(short *)(g_filter_buffer_storage.data + 0x44), 0, false);
    texture_stage_bind_render_target(0, *(short *)(g_filter_buffer_storage.data + 0x34));
    sampler_state_write(0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
    sampler_state_write(0, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
    sampler_state_write(0, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
    sampler_state_write(0, D3DTSS_MAGFILTER, D3DTEXF_POINT);
    sampler_state_write(0, D3DTSS_MINFILTER, D3DTEXF_POINT);
    sampler_state_write(0, D3DTSS_MIPFILTER, 0);
    sampler_state_write(0, D3DTSS_MAXANISOTROPY, 0);
    sampler_state_write(0, D3DTSS_MIPMAPLODBIAS, 0);
    sampler_state_write(0, D3DTSS_MAXMIPLEVEL, 0);
    sampler_state_write(0, D3DTSS_COLORSIGN, 0);
    sampler_state_write(0, D3DTSS_ALPHAKILL, 0);
    device_state_write_cached(D3DRS_COLORWRITEENABLE, 0x10101);
    device_state_write_cached(D3DRS_ALPHABLENDENABLE, 0);
    device_state_write_cached(D3DRS_ALPHATESTENABLE, 0);
    device_state_write_cached(D3DRS_CULLMODE, 0);
    device_state_write_cached(D3DRS_STENCILENABLE, 0);
    device_state_write_cached(D3DRS_ZENABLE, 0);
    device_state_write_cached(D3DRS_ZBIAS, 0);
    memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
    g_render_pixel_shader_definition.PSTextureModes = 1;
    g_render_pixel_shader_definition.PSCombinerCount = 0x11001;
    g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 8;
    g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0;
    D3DDevice_SetPixelShaderProgram(&g_render_pixel_shader_definition);
    vertex_shader_load((s_shader_cache *)g_shader_storage.binding_cache, *(long *)(*(byte **)(g_render_globals_definition + 0x5c) + 0x64), 0);
    vertex_shader_apply(g_shader_storage.binding_cache);
    return true;
}

dword __cdecl pack_color3f(color3f const *color);

// Sets the states for blending the fog color on the screen by the saved coverage of the fog sheets.
// @retail 0x276d0
bool __stdcall fog_sheets_composite_begin(void *context)
{
    g_fullscreen_pass_depth = g_render_far_depth;
    surface_select_with_viewport((short)g_render_main_target_index, 0, false);
    texture_stage_bind_render_target(0, 3);
    sampler_state_write(0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
    sampler_state_write(0, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
    sampler_state_write(0, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
    sampler_state_write(0, D3DTSS_MAGFILTER, D3DTEXF_POINT);
    sampler_state_write(0, D3DTSS_MINFILTER, D3DTEXF_POINT);
    sampler_state_write(0, D3DTSS_MIPFILTER, 0);
    sampler_state_write(0, D3DTSS_MAXANISOTROPY, 0);
    sampler_state_write(0, D3DTSS_MIPMAPLODBIAS, 0);
    sampler_state_write(0, D3DTSS_MAXMIPLEVEL, 0);
    sampler_state_write(0, D3DTSS_COLORSIGN, 0);
    sampler_state_write(0, D3DTSS_ALPHAKILL, 0);

    device_state_write_cached(D3DRS_COLORWRITEENABLE, 0x1010101);
    device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
    device_state_write_cached(D3DRS_SRCBLEND, D3DBLEND_CONSTANTCOLOR);
    device_state_write_cached(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    device_state_write_cached(D3DRS_BLENDOP, D3DBLENDOP_ADD);
    device_state_write_cached(D3DRS_BLENDCOLOR, 0xffffff);
    device_state_write_cached(D3DRS_ALPHATESTENABLE, 0);
    device_state_write_cached(D3DRS_CULLMODE, 0);
    device_state_write_cached(D3DRS_STENCILENABLE, 0);
    device_state_write_cached(D3DRS_ZENABLE, 0);
    device_state_write_cached(D3DRS_ZBIAS, 0);
    memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
    g_render_pixel_shader_definition.PSTextureModes = 1;
    g_render_pixel_shader_definition.PSCombinerCount = 0x11001;
    g_render_pixel_shader_definition.PSAlphaInputs[0] = 0x8200000;
    g_render_pixel_shader_definition.PSAlphaOutputs[0] = 0xc0;
    g_render_pixel_shader_definition.PSFinalCombinerConstant0 = pack_color3f(&g_frame_storage.sheet_color);
    g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 0x1c010000;
    g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0x1c00;
    pixel_shader_apply(&g_render_pixel_shader_definition);
    vertex_shader_load((s_shader_cache *)g_shader_storage.binding_cache, *(long *)(*(byte **)(g_render_globals_definition + 0x5c) + 0x64), 0);
    vertex_shader_apply(g_shader_storage.binding_cache);
    return true;
}



// Tints the screen and optionally displaces the samples using the offset picture.
// @retail 0x29080 standard
bool __stdcall screen_transition_distort_begin(long context)
{
    if (!g_filter_buffer_storage.data[0] && !g_filter_buffer_storage.data[1])
        return false;
    g_fullscreen_pass_depth = g_render_far_depth;
    surface_select_with_viewport(*(short *)(g_filter_buffer_storage.data + 0x44), 0, false);
    texture_stage_bind_render_target(0, (short)(g_filter_buffer_storage.data[1] ? *(long *)(g_filter_buffer_storage.data + 0x38) : 0));
    sampler_state_write(0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
    sampler_state_write(0, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
    sampler_state_write(0, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
    sampler_state_write(0, D3DTSS_MAGFILTER, D3DTEXF_POINT);
    sampler_state_write(0, D3DTSS_MINFILTER, D3DTEXF_POINT);
    sampler_state_write(0, D3DTSS_MIPFILTER, 0);
    sampler_state_write(0, D3DTSS_MAXANISOTROPY, 0);
    sampler_state_write(0, D3DTSS_MIPMAPLODBIAS, 0);
    sampler_state_write(0, D3DTSS_MAXMIPLEVEL, 0);
    sampler_state_write(0, D3DTSS_COLORSIGN, 0);
    sampler_state_write(0, D3DTSS_ALPHAKILL, 0);

    if (g_filter_buffer_storage.data[1])
    {
        texture_stage_bind_render_target(2, 0);
        sampler_state_write(2, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
        sampler_state_write(2, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
        sampler_state_write(2, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
        sampler_state_write(2, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
        sampler_state_write(2, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
        sampler_state_write(2, D3DTSS_MIPFILTER, 0);
        sampler_state_write(2, D3DTSS_MAXANISOTROPY, 0);
        sampler_state_write(2, D3DTSS_MIPMAPLODBIAS, 0);
        sampler_state_write(2, D3DTSS_MAXMIPLEVEL, 0);
        sampler_state_write(2, D3DTSS_COLORSIGN, 0);
        sampler_state_write(2, D3DTSS_ALPHAKILL, 0);

    }
    device_state_write_cached(D3DRS_COLORWRITEENABLE, 0x10101);
    device_state_write_cached(D3DRS_ALPHABLENDENABLE, g_filter_buffer_storage.data[0]);
    device_state_write_cached(D3DRS_SRCBLEND, D3DBLEND_ONE);
    device_state_write_cached(D3DRS_DESTBLEND, D3DBLEND_CONSTANTCOLOR);
    color3f const &blend = *(color3f const *)(g_filter_buffer_storage.data + 0x10);
    device_state_write_cached(D3DRS_BLENDCOLOR, pack_color3f(&blend));
    device_state_write_cached(D3DRS_BLENDOP, D3DBLENDOP_ADD);
    device_state_write_cached(D3DRS_ALPHATESTENABLE, 0);
    device_state_write_cached(D3DRS_CULLMODE, 0);
    device_state_write_cached(D3DRS_STENCILENABLE, 0);
    g_render_state_cache[_render_state_depth_mode] = 0;
#pragma inline_depth(0)
    D3DDevice_SetRenderState_ZEnable(0);
#pragma inline_depth(255)
    device_state_write_cached(D3DRS_ZBIAS, 0);
    color3f const &color = *(color3f const *)(g_filter_buffer_storage.data + 4);
    dword constant;
    if (g_filter_buffer_storage.data[1])
    {
        memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
        g_render_pixel_shader_definition.PSTextureModes = 0x2621;
        g_render_pixel_shader_definition.PSDotMapping = 0x11;
        g_render_pixel_shader_definition.PSCombinerCount = 0x11001;
        constant = pack_color3f(&color);
        g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 0xa010000;
        g_render_pixel_shader_definition.PSFinalCombinerConstant0 = constant;
        g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0;
        pixel_shader_apply(&g_render_pixel_shader_definition);
    }
    else
    {
        memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
        g_render_pixel_shader_definition.PSTextureModes = 1;
        g_render_pixel_shader_definition.PSCombinerCount = 0x11001;
        constant = pack_color3f(&color);
        g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 0x8010000;
        g_render_pixel_shader_definition.PSFinalCombinerConstant0 = constant;
        g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0;
        pixel_shader_apply(&g_render_pixel_shader_definition);
    }
    vertex_shader_load((s_shader_cache *)g_shader_storage.binding_cache, *(long *)(*(byte **)(g_render_globals_definition + 0x5c) + 0x64), 0);
    vertex_shader_apply(g_shader_storage.binding_cache);
    return true;
}

// Sets the states for drawing the screen through the tone curve texture, or for copying the result back.
// @retail 0x251b0
bool __stdcall exposure_curve_apply_begin(void *context)
{
    device_state_write_cached(D3DRS_COLORWRITEENABLE, 0x10101);
    device_state_write_cached(D3DRS_ALPHABLENDENABLE, 0);
    device_state_write_cached(D3DRS_ALPHATESTENABLE, 0);
    device_state_write_cached(D3DRS_ZFUNC, D3DCMP_ALWAYS);
    device_state_write_cached(D3DRS_ZWRITEENABLE, 0);
    device_state_write_cached(D3DRS_CULLMODE, 0);
    device_state_write_cached(D3DRS_STENCILENABLE, 0);
    sampler_state_write(0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
    sampler_state_write(0, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
    sampler_state_write(0, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
    sampler_state_write(0, D3DTSS_MINFILTER, D3DTEXF_POINT);
    sampler_state_write(0, D3DTSS_MAGFILTER, D3DTEXF_POINT);
    sampler_state_write(0, D3DTSS_MIPFILTER, 0);
    sampler_state_write(0, D3DTSS_MAXANISOTROPY, 0);
    sampler_state_write(0, D3DTSS_MIPMAPLODBIAS, 0);
    sampler_state_write(0, D3DTSS_MAXMIPLEVEL, 0);
    sampler_state_write(0, D3DTSS_COLORSIGN, 0);
    sampler_state_write(0, D3DTSS_ALPHAKILL, 0);
    if (!context)
    {
        surface_select_with_viewport(1, 0, true);
        texture_stage_bind_render_target(0, g_render_main_target_index);
        texture_stage_bind_render_target(1, 15);
        texture_stage_bind_render_target(2, 15);
        sampler_state_write(1, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
        sampler_state_write(1, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
        sampler_state_write(1, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
        sampler_state_write(1, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
        sampler_state_write(1, D3DTSS_MIPFILTER, 0);
        sampler_state_write(1, D3DTSS_MAXANISOTROPY, 0);
        sampler_state_write(1, D3DTSS_MIPMAPLODBIAS, 0);
        sampler_state_write(1, D3DTSS_MAXMIPLEVEL, 0);
        sampler_state_write(1, D3DTSS_COLORSIGN, 0);
        sampler_state_write(1, D3DTSS_ALPHAKILL, 0);
        sampler_state_write(2, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
#pragma inline_depth(0)
        texture_stage_state_write_direct(2, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
        texture_stage_state_write_direct(2, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
        texture_stage_state_write_direct(2, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
        texture_stage_state_write_direct(2, D3DTSS_MIPFILTER, 0);
        texture_stage_state_write_direct(2, D3DTSS_MAXANISOTROPY, 0);
        texture_stage_state_write_direct(2, D3DTSS_MIPMAPLODBIAS, 0);
        texture_stage_state_write_direct(2, D3DTSS_MAXMIPLEVEL, 0);
        texture_stage_state_write_direct(2, D3DTSS_COLORSIGN, 0);
        texture_stage_state_write_direct(2, D3DTSS_ALPHAKILL, 0);
#pragma inline_depth(255)
        memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
        g_render_pixel_shader_definition.PSTextureModes = 0x41e1;
        g_render_pixel_shader_definition.PSCombinerCount = 0x11002;
        g_render_pixel_shader_definition.PSConstant0[0] = 0xff0000;
        g_render_pixel_shader_definition.PSConstant1[0] = 0xff00;
        g_render_pixel_shader_definition.PSRGBInputs[0] = 0x9010a02;
        g_render_pixel_shader_definition.PSRGBOutputs[0] = 0xc00;
        g_render_pixel_shader_definition.PSConstant1[1] = 0xff;
        g_render_pixel_shader_definition.PSRGBInputs[1] = 0xc200a02;
        g_render_pixel_shader_definition.PSRGBOutputs[1] = 0xc00;
        g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 0xc;
    }
    else
    {
        surface_select_with_viewport((word)g_render_main_target_index, 0, true);
        texture_stage_bind_render_target(0, 1);
        memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
        g_render_pixel_shader_definition.PSTextureModes = 1;
        g_render_pixel_shader_definition.PSCombinerCount = 1;
        g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 8;
    }
    g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0x1800;
    pixel_shader_apply(&g_render_pixel_shader_definition);
    vertex_shader_load((s_shader_cache *)g_shader_storage.binding_cache, *(long *)(*(byte **)(g_render_globals_definition + 0x5c) + 0x64), 0);
    vertex_shader_apply(g_shader_storage.binding_cache);
    return true;
}


/* The start of the settings of the screen transition: four flags and two colors. */
struct s_filter_colors
{
    byte flags[4];
    color3f color;
    color3f blend;
};

// Sets the states for adding the average of four samples of the offset picture onto the target.
// @retail 0x29370 standard
bool __stdcall screen_transition_blur_begin(long context)
{
    if (!g_filter_buffer_storage.data[0] && !g_filter_buffer_storage.data[1]) return false;
    g_fullscreen_pass_depth = g_render_far_depth;
    surface_select_with_viewport(*(short *)(g_filter_buffer_storage.data + 0x44), 0, false);
    for (long stage = 0; stage < 4; stage++)
    {
        texture_stage_bind_render_target((short)stage, *(short *)(g_filter_buffer_storage.data + 0x38));
        sampler_state_write(stage, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
        sampler_state_write(stage, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
        sampler_state_write(stage, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
        sampler_state_write(stage, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
        sampler_state_write(stage, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
        sampler_state_write(stage, D3DTSS_MIPFILTER, 0);
        sampler_state_write(stage, D3DTSS_MAXANISOTROPY, 0);
        sampler_state_write(stage, D3DTSS_MIPMAPLODBIAS, 0);
        sampler_state_write(stage, D3DTSS_MAXMIPLEVEL, 0);
        sampler_state_write(stage, D3DTSS_COLORSIGN, 0);
        sampler_state_write(stage, D3DTSS_ALPHAKILL, 0);
    }
    device_state_write_cached(D3DRS_COLORWRITEENABLE, 0x10101);
    device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
    device_state_write_cached(D3DRS_SRCBLEND, D3DBLEND_ONE);
    device_state_write_cached(D3DRS_DESTBLEND, D3DBLEND_CONSTANTCOLOR);
    device_state_write_cached(D3DRS_BLENDCOLOR, pack_color3f(&((s_filter_colors const *)&g_filter_buffer_storage)->blend));
    device_state_write_cached(D3DRS_BLENDOP, D3DBLENDOP_ADD);
    device_state_write_cached(D3DRS_ALPHATESTENABLE, 0);
    device_state_write_cached(D3DRS_CULLMODE, 0);
    device_state_write_cached(D3DRS_STENCILENABLE, 0);
    device_state_write_cached(D3DRS_ZENABLE, 0);
    device_state_write_cached(D3DRS_ZBIAS, 0);
    memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
    g_render_pixel_shader_definition.PSRGBOutputs[1] = 0x30d00;
    g_render_pixel_shader_definition.PSRGBOutputs[2] = 0x30d00;
    g_render_pixel_shader_definition.PSTextureModes = 0x8421;
    g_render_pixel_shader_definition.PSCombinerCount = 0x11003;
    g_render_pixel_shader_definition.PSRGBInputs[0] = 0x08200920;
    g_render_pixel_shader_definition.PSRGBOutputs[0] = 0x30c00;
    g_render_pixel_shader_definition.PSRGBInputs[1] = 0x0a200b20;
    g_render_pixel_shader_definition.PSRGBInputs[2] = 0x0c200d20;
    g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 0xd;
    D3DDevice_SetPixelShaderProgram(&g_render_pixel_shader_definition);
    vertex_shader_load((s_shader_cache *)g_shader_storage.binding_cache, *(long *)(*(byte **)(g_render_globals_definition + 0x5c) + 0x64), 0);
    vertex_shader_apply(g_shader_storage.binding_cache);
    return true;
}


extern byte g_render_shader_state_dirty;
struct s_render_reset_state;
void shader_state_reset(s_render_reset_state *state);
void texture_stages_apply();

typedef bool (__stdcall *t_34770_begin)(long);
typedef bool (__stdcall *t_34770_vertex)(long, real const *, real const *, real *, long);
typedef void (__stdcall *t_34770_end)(long);
bool __stdcall screen_quad_default_vertex(long mode, real const *bounds, real const *t, real *out, long unused);

// Draws a rectangle as a grid of columns by rows, so that the vertex callback can bend it. The callbacks are
// those of screen_quad_draw.
// @retail 0x34770
void screen_grid_draw(t_34770_begin begin, real const *bounds,
    t_34770_vertex vertex, t_34770_end end, long columns, long rows, long user)
{
    g_render_shader_state_dirty = true;
    shader_state_reset((s_render_reset_state *)g_reset_storage.data);
    real default_bounds[4];
    if (!bounds)
    {
        default_bounds[0] = (real)(short)g_frame_storage.left;
        default_bounds[1] = (real)(short)g_frame_storage.right;
        default_bounds[2] = (real)(short)g_frame_storage.top;
        default_bounds[3] = (real)(short)g_frame_storage.bottom;
        bounds = default_bounds;
    }
    if (!vertex) vertex = screen_quad_default_vertex;
    if (!begin || begin(user))
    {
        sampler_state_write(0, D3DTSS_ALPHAKILL, 0);
        sampler_state_write(1, D3DTSS_ALPHAKILL, 0);
        sampler_state_write(2, D3DTSS_ALPHAKILL, 0);
        sampler_state_write(3, D3DTSS_ALPHAKILL, 0);
        texture_stages_apply();
        vertex_shader_apply(g_shader_storage.binding_cache);
        for (long row = 0; row < rows; ++row)
        {
            D3DDevice_Begin(D3DPT_TRIANGLESTRIP);
            for (long column = 0; column <= columns; ++column)
            {
                for (long side = 0; side < 2; ++side)
                {
                    for (long attribute = 15; attribute >= 0; --attribute)
                    {
                        real out[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
                        real t[2] = { (real)column / columns, (real)(row + side) / rows };
                        if (vertex(attribute, bounds, t, out, user))
                            D3DDevice_SetVertexData4f(!attribute ? D3DVSDE_VERTEX : attribute,
                                out[0], out[1], out[2], out[3]);
                    }
                }
            }
            D3DDevice_End();
        }
    }
    if (end) end(user);
}

// Draws a rectangle, the whole view by default. begin sets the states and returns false to draw nothing,
// vertex gives the attributes of each corner, and end is called afterward in any case. All three get user.
// @retail 0x34420
void screen_quad_draw(t_34770_begin begin, real const *bounds,
    t_34770_vertex vertex, t_34770_end end, long user)
{
    g_render_shader_state_dirty = true;
    shader_state_reset((s_render_reset_state *)g_reset_storage.data);
    real default_bounds[4];
    if (!bounds)
    {
        long target = NONE;
        if (g_render_targets[20].data && !g_render_targets[20].is_pending_release)
            target = 20;
        else if (g_render_targets[18].data && !g_render_targets[18].is_pending_release)
            target = 18;
        if (g_render_main_target_index == target && g_frame_storage.scaled)
        {
            default_bounds[0] = 0.0f;
            default_bounds[1] = 640.0f;
            default_bounds[2] = 0.0f;
            default_bounds[3] = 480.0f;
        }
        else
        {
            default_bounds[0] = (real)(short)g_frame_storage.left;
            default_bounds[1] = (real)(short)g_frame_storage.right;
            default_bounds[2] = (real)(short)g_frame_storage.top;
            default_bounds[3] = (real)(short)g_frame_storage.bottom;
        }
        bounds = default_bounds;
    }
    if (!vertex) vertex = screen_quad_default_vertex;
    if (!begin || begin(user))
    {
        real corners[8] = { 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f };
        sampler_state_write(0, D3DTSS_ALPHAKILL, 0);
        sampler_state_write(1, D3DTSS_ALPHAKILL, 0);
        sampler_state_write(2, D3DTSS_ALPHAKILL, 0);
        sampler_state_write(3, D3DTSS_ALPHAKILL, 0);
        texture_stages_apply();
        vertex_shader_apply(g_shader_storage.binding_cache);
        D3DDevice_Begin(D3DPT_TRIANGLEFAN);
        real *t = corners;
        long remaining = 4;
        do
        {
            for (long attribute = 15; attribute >= 0; --attribute)
            {
                real out[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
                if (vertex(attribute, bounds, t, out, user))
                    D3DDevice_SetVertexData4f(!attribute ? D3DVSDE_VERTEX : attribute,
                        out[0], out[1], out[2], out[3]);
            }
            t += 2;
        } while (--remaining);
        D3DDevice_End();
    }
    if (end) end(user);
}


point2f g_crosshair_capture_scale;
void new_hud_get_anchor_position(long mode, point2f *point);

// Gives the position and the coordinate around the crosshair for a corner of the crosshair texture.
// @retail 0x2b220
bool __stdcall crosshair_capture_vertex(long mode, real const *bounds,
    real const *t, real *out, long unused)
{
    if (g_fullscreen_pass_depth <= 0.0f) g_fullscreen_pass_depth = g_render_far_depth;
    real depth_x = g_fullscreen_pass_depth;
    switch (mode)
    {
    case 0:
        out[0] = (bounds[1] - bounds[0]) * t[0] + bounds[0];
        out[1] = (bounds[3] - bounds[2]) * t[1] + bounds[2];
        {
            s_range const *range = &g_render_clip_distances;
            real depth_scale = range->hi / (range->hi - range->lo);
            real depth_value = (depth_scale * depth_x - range->lo * depth_scale) / depth_x * 16777215.0f;
            if (0.0f > depth_value) depth_value = 0.0f;
            else if (depth_value > 16777215.0f) depth_value = 16777215.0f;
            out[2] = depth_value;
            real depth_weight = depth_x / range->hi;
            depth_weight = depth_weight * 16777215.0f;
            if (0.0f > depth_weight) depth_weight = 0.0f;
            else if (depth_weight > 16777215.0f) depth_weight = 16777215.0f;
            out[3] = depth_weight;
        }
        return true;
    case 1:
        {
            real width = (real)((short)g_frame_storage.right - (short)g_frame_storage.left) * g_crosshair_capture_scale.x * 0.5f;
            real height = (real)((short)g_frame_storage.bottom - (short)g_frame_storage.top) * g_crosshair_capture_scale.y * 0.5f;
            point2f center;
            new_hud_get_anchor_position(4, &center);
            out[0] = (center.x - width) * (1.0f - t[0]) + (center.x + width) * t[0];
            out[1] = (center.y - height) * (1.0f - t[1]) + (center.y + height) * t[1];
            return true;
        }
    default:
        return false;
    }
}

// Copies the part of the screen around the crosshair, at the given scale, into a 64 by 64 texture.
// @retail 0x2afa0
void crosshair_capture_draw(point2f const *scale)
{
    real bounds[4];
    g_crosshair_capture_scale = *scale;
    bounds[0] = 0.0f;
    bounds[2] = 0.0f;
    bounds[1] = 64.0f;
    bounds[3] = 64.0f;
    screen_quad_draw((t_34770_begin)crosshair_capture_begin, bounds, crosshair_capture_vertex, NULL, 0);
}

bool __stdcall luminance_filter_set_states(void *context);

// Draws the view as a brightness picture of 64 by 48 pixels.
// @retail 0x249f0
void exposure_sample_draw(void)
{
    real bounds[4];
    bounds[0] = (real)(short)g_frame_storage.left;
    bounds[1] = (real)(short)g_frame_storage.right;
    bounds[2] = (real)(short)g_frame_storage.top;
    bounds[3] = (real)(short)g_frame_storage.bottom;
    surface_select_with_viewport(14, 0, true);
    texture_stage_bind_render_target(0, (short)g_render_main_target_index);
    screen_quad_draw((t_34770_begin)luminance_filter_set_states, bounds, exposure_sample_vertex, NULL, 0);
}

extern byte g_transparent_objects_rendering;

bool __stdcall fog_layers_begin(void *context);

// Draws the fog over the view: layers by depth, or one plain color, as the fog mode asks.
// @retail 0x25d50
void fog_layers_draw(void)
{
    if (!g_transparent_objects_rendering)
    {
        if (g_frame_storage.fog_mode == 1 || g_frame_storage.fog_mode == 4 || g_frame_storage.fog_mode == 5 || g_frame_storage.draws_layers_with_plane)
            screen_quad_draw((t_34770_begin)fog_layers_begin, NULL, fog_layers_vertex, NULL, 0);
        else if (g_frame_storage.fog_mode == 2 || g_frame_storage.fog_mode == 3)
            screen_quad_draw((t_34770_begin)fog_flat_begin, NULL, fog_layers_vertex, NULL, 0);
        g_render_state_cache[_render_state_depth_clip_control] = 0;
        D3DDevice_SetRenderState(D3DRS_DEPTHCLIPCONTROL, 0);
    }
}

byte g_fog_sheets_blend_requested, g_fog_sheets_draw_to_screen;
bool texture_stage_bind_tag_bitmap(long tag, short index, short stage, real priority);

dword vertex_shader_select_global_variant(long mode, dword index, long slot_index);

/* A row of g_filter_kernel_storage: the index of the sheet's bitmap, a fraction and the four weights, the
   first three of them as a color. */
struct s_filter_row
{
    real index;
    real unknown04;
    color3f color;
    real unknown14[9];
};

struct s_filter_rows
{
    s_filter_row header, first, second, third, fourth;
};

// Sets the states for blending the four moving fog bitmaps into the half size target.
// @retail 0x26880
bool __stdcall fog_sheets_blend_begin(void *context)
{
    surface_select_with_viewport(19, 0, false);
    byte *definition = g_tag_instances[g_frame_storage.tag_index & 0xffff].bytes;
    for (long stage = 0; stage < 4; ++stage)
    {
        real const &index_bits = g_filter_kernel_storage.rows[stage + 1][0];
        texture_stage_bind_tag_bitmap(*(long *)(definition + 0x18), *(short *)&index_bits, (short)stage, 0.0f);
        sampler_state_write(stage, D3DTSS_ADDRESSU, 1);
        sampler_state_write(stage, D3DTSS_ADDRESSV, 1);
        sampler_state_write(stage, D3DTSS_ADDRESSW, 1);
        sampler_state_write(stage, D3DTSS_MAGFILTER, 2);
        sampler_state_write(stage, D3DTSS_MINFILTER, 2);
        sampler_state_write(stage, D3DTSS_MIPFILTER, 0);
        sampler_state_write(stage, D3DTSS_MAXANISOTROPY, 0);
        sampler_state_write(stage, D3DTSS_MIPMAPLODBIAS, 0);
        sampler_state_write(stage, D3DTSS_MAXMIPLEVEL, 0);
        sampler_state_write(stage, D3DTSS_COLORSIGN, 0);
        sampler_state_write(stage, D3DTSS_ALPHAKILL, 0);
    }
    device_state_write_cached(D3DRS_COLORWRITEENABLE, 0x1010101);
    device_state_write_cached(D3DRS_ALPHABLENDENABLE, 0);
    device_state_write_cached(D3DRS_ALPHATESTENABLE, 0);
    device_state_write_cached(D3DRS_CULLMODE, 0);
    device_state_write_cached(D3DRS_STENCILENABLE, 0);
    device_state_write_cached(D3DRS_ZENABLE, 0);
    device_state_write_cached(D3DRS_ZBIAS, 0);
    memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
    g_render_pixel_shader_definition.PSTextureModes = 0x8421;
    if (!g_filter_kernel_storage.cuts_sheets_separately)
    {
        g_render_pixel_shader_definition.PSCombinerCount = 0x11004;
        g_render_pixel_shader_definition.PSConstant0[0] = pack_color3f(&((s_filter_rows const *)&g_filter_kernel_storage.rows)->first.color);
#pragma inline_depth(0)
        g_render_pixel_shader_definition.PSConstant1[0] = pack_color3f((color3f const *)(g_filter_kernel_storage.rows[2] + 2));
        g_render_pixel_shader_definition.PSConstant0[1] = pack_color3f((color3f const *)(g_filter_kernel_storage.rows[3] + 2));
        g_render_pixel_shader_definition.PSConstant1[1] = pack_color3f((color3f const *)(g_filter_kernel_storage.rows[4] + 2));
#pragma inline_depth(255)
        g_render_pixel_shader_definition.PSRGBInputs[2] = 0x28292a2b;
        g_render_pixel_shader_definition.PSRGBOutputs[2] = 0xcd;
        g_render_pixel_shader_definition.PSRGBInputs[3] = 0x0c0d0000;
        g_render_pixel_shader_definition.PSRGBOutputs[3] = 0xc0;
        g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 0x2c;
        g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0x2c00;
    }
    else
    {
        g_render_pixel_shader_definition.PSCombinerCount = 0x11003;
        g_render_pixel_shader_definition.PSConstant0[0] = pack_color3f(&((s_filter_rows const *)&g_filter_kernel_storage.rows)->first.color);
#pragma inline_depth(0)
        g_render_pixel_shader_definition.PSConstant1[0] = pack_color3f((color3f const *)(g_filter_kernel_storage.rows[2] + 2));
        g_render_pixel_shader_definition.PSConstant0[1] = pack_color3f((color3f const *)(g_filter_kernel_storage.rows[3] + 2));
        g_render_pixel_shader_definition.PSConstant1[1] = pack_color3f((color3f const *)(g_filter_kernel_storage.rows[4] + 2));
#pragma inline_depth(255)
        g_render_pixel_shader_definition.PSConstant0[2] = 0xff0000;
        g_render_pixel_shader_definition.PSConstant1[2] = 0xff00;
        g_render_pixel_shader_definition.PSRGBInputs[2] = 0x9010a02;
        g_render_pixel_shader_definition.PSRGBOutputs[2] = 0xc00;
        g_render_pixel_shader_definition.PSFinalCombinerConstant0 = 0xff;
        g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 0xb01000c;
        g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0x800;
    }
    g_render_pixel_shader_definition.PSRGBInputs[0] = 0x8010902;
    g_render_pixel_shader_definition.PSRGBOutputs[0] = 0x3089;
    g_render_pixel_shader_definition.PSRGBInputs[1] = 0xa010b02;
    g_render_pixel_shader_definition.PSRGBOutputs[1] = 0x30ab;
    D3DDevice_SetPixelShaderProgram(&g_render_pixel_shader_definition);
    vertex_shader_select_global_variant(0, 0, 12);
    vertex_shader_apply(g_shader_storage.binding_cache);
    return true;
}

struct s_exposure_curve_state
{
    s_exposure_range range;
    real *histogram;
    long index;
};
byte g_exposure_curve_table[2][3][256];
extern long g_render_player_view_count;

/* Returns null if the target has no memory or is pending release. */
static __forceinline void *surface_texture_get(long index)
{
    s_render_target *entry = &g_render_targets[index];
    void *result = NULL;
    if (entry->data && !entry->is_pending_release)
        result = entry->sub_header;
    return result;
}

// Stretches the smoothed brightness range to the full range. Outside mode 0, a higher average raises gamma.
// Mode 1 with one player writes the curve to g_exposure_curve_table. Other cases store an identity mapping.
// Mode 2 applies the curve through a texture and copies the result back.
// @retail 0x24ee0
void exposure_curve_build(s_exposure_curve_state const *state, short mode)
{
    D3DTexture *texture = (D3DTexture *)surface_texture_get(15);
    texture->Size = 0;
    texture->Format = 0x06610629;
    long index = state->index;
    if (index < 0) index = 0;
    else if (index > 1) index = 1;
    real low = state->range.smoothed_low;
    real high = state->range.smoothed_high;
    real gamma = 1.0f;
    if (mode)
        gamma += ((state->range.smoothed_average - low) / (high - low)) * 0.8f;
    byte curve[256];
    for (long i = 0; i < 256; ++i)
    {
        real value = (real)i * (1.0f / 255.0f);
        real result;
        if (value <= low) result = 0.0f;
        else if (value >= high) result = 1.0f;
        else
        {
            result = (real)pow(((double)value - low) / ((double)high - low), (double)gamma);
            if (result < 0.0f) result = 0.0f;
            else if (result > 1.0f) result = 1.0f;
        }
        byte mapped = (byte)(long)(result * 255.0f + 0.5f);
        curve[i] = mapped;
        if (mode == 1 && g_render_player_view_count == 1)
        {
            g_exposure_curve_table[index][2][i] = mapped;
            g_exposure_curve_table[index][1][i] = mapped;
            g_exposure_curve_table[index][0][i] = mapped;
        }
        else
        {
            g_exposure_curve_table[index][2][i] = (byte)i;
            g_exposure_curve_table[index][1][i] = (byte)i;
            g_exposure_curve_table[index][0][i] = (byte)i;
        }
    }
    if (mode == 2)
    {
        D3DLOCKED_RECT rectangle;
        D3DTexture_LockRect(texture, 0, &rectangle, NULL, 0);
        for (long y = 0; y < 64; ++y)
        {
            byte component = curve[y * 4];
            for (long x = 0; x < 64; ++x)
            {
                ((dword *)rectangle.pBits)[interleave_word_bits((word)y, (word)x)] = D3DCOLOR_XRGB(component, curve[x * 4], component);
            }
        }
        real bounds[4];
        bounds[0] = (real)(short)g_frame_storage.left;
        bounds[1] = (real)(short)g_frame_storage.right;
        bounds[2] = (real)(short)g_frame_storage.top;
        bounds[3] = (real)(short)g_frame_storage.bottom;
        screen_quad_draw((t_34770_begin)exposure_curve_apply_begin, bounds, screen_quad_default_vertex, NULL, 0);
        screen_quad_draw((t_34770_begin)exposure_curve_apply_begin, bounds, screen_quad_default_vertex, NULL, 1);
    }
}

#include "texture_stage_dimensions.h"
#if !GAME_BUILD // in the PC version these are entries of the render state table (render_state_cache.h)

extern dword g_render_state_depth_function, g_render_state_depth_write_enabled;
#endif
bool render_target_get_size(long index, long *width, long *height);
void render_state_set_blend_mode(short mode);
bool __stdcall screen_quad_get_vertex_attribute(long mode, real const *rectangle, real const *coordinates,
    real *out, real const *parameters);

struct s_screen_quad_parameters
{
    real depth;
    real distortion;
    point2f offsets[4];
    point2f scales[4];
    real weights[4];
    real low, high, scale;
    long count;
};

/* Sets the target, the blending and the depth test. With use_depth, a positive depth draws only where the
   scene is no nearer than that, and a negative one only where it is nearer. */
PRIVATE __forceinline void screen_quad_set_target_states(long target, long blend,
    dword color_write, bool use_depth, bool depth_write, real depth)
{
    if (target != NONE) surface_select_with_viewport((short)target, 0, use_depth);
    if (blend != NONE) render_state_set_blend_mode((short)blend);
    g_render_state_cache[_render_state_color_write_mask] = color_write;
    D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, color_write);
    g_render_state_cache[_render_state_depth_mode] = use_depth ? 2 : 0;
    D3DDevice_SetRenderState(D3DRS_ZENABLE, g_render_state_cache[_render_state_depth_mode]);
    g_render_state_cache[_render_state_depth_bias] = 0;
    D3DDevice_SetRenderState(D3DRS_ZBIAS, 0);
    g_render_state_cache[_render_state_alpha_test_enabled] = 0;
    D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
    g_render_state_cache[_render_state_cull_mode] = 0;
    D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
    g_render_state_cache[_render_state_stencil_enabled] = 0;
    D3DDevice_SetRenderState(D3DRS_STENCILENABLE, 0);
    if (use_depth)
    {
        g_render_state_depth_function = depth < 0.0f ? D3DCMP_GREATER : D3DCMP_LESSEQUAL;
        D3DDevice_SetRenderState(D3DRS_ZFUNC, g_render_state_depth_function);
        g_render_state_depth_write_enabled = depth_write;
        D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, g_render_state_depth_write_enabled);
    }
    vertex_shader_select_global_variant(0, 0, 12);
}

// Draws a rectangle on a target with up to four textures, their samples spread by a distance.
// @retail 0x34a90
void __stdcall screen_quad_draw_textures(long target, long blend, dword color_write,
    bool use_depth, bool depth_write, real depth, real distortion, real scale,
    long count, bool full_surface, bool viewport_textures)
{
    long width = 0;
    long height = 0;
    if (target != NONE)
        render_target_get_size(target, &width, &height);
    else
        render_target_get_size(g_render_main_target_index, &width, &height);
    real bounds[4];
    if (full_surface)
    {
        bounds[0] = 0.0f;
        bounds[2] = 0.0f;
        bounds[1] = (real)width;
        bounds[3] = (real)height;
    }
    else
    {
        bounds[0] = (real)g_render_view_storage.camera.left;
        bounds[2] = (real)g_render_view_storage.camera.top;
        bounds[1] = (real)g_render_view_storage.camera.right;
        bounds[3] = (real)g_render_view_storage.camera.bottom;
    }
    real inverse_x = 1.0f / width;
    real inverse_y = 1.0f / height;
    s_screen_quad_parameters parameters;
    parameters.depth = depth >= 0.0f ? depth : 0.0f - depth;
    parameters.distortion = distortion;
    for (long i = 0; i < count; ++i)
    {
        long texture_width, texture_height;
        if (viewport_textures)
        {
            texture_width = g_render_view_storage.camera.right - g_render_view_storage.camera.left;
            texture_height = g_render_view_storage.camera.bottom - g_render_view_storage.camera.top;
            parameters.offsets[i].x = (real)g_render_view_storage.camera.left;
            parameters.offsets[i].y = (real)g_render_view_storage.camera.top;
        }
        else
        {
            parameters.offsets[i].x = 0.0f;
            parameters.offsets[i].y = 0.0f;
            texture_width = g_texture_stage_dimensions.width[i];
            texture_height = g_texture_stage_dimensions.height[i];
        }
        parameters.scales[i].x = texture_width * inverse_x;
        parameters.scales[i].y = texture_height * inverse_y;
        parameters.weights[i] = 0.0f;
    }

    parameters.low = 0.0f;
    parameters.high = 0.0f;
    parameters.scale = scale;
    parameters.count = count;
    screen_quad_set_target_states(target, blend, color_write, use_depth, depth_write, depth);
    screen_quad_draw(NULL, bounds, (t_34770_vertex)screen_quad_get_vertex_attribute, NULL, (long)&parameters);
}

// Draws a 20 by 30 grid with four textures. The default callback uses each weight to pull samples toward
// the center. If low and high differ, the weight varies with distance from the center.
// @retail 0x34d90
void screen_grid_draw_radial(long target, real const *weights, long blend, dword color_write,
    bool use_depth, bool depth_write, real depth, real low, real high,
    bool full_surface, t_34770_vertex vertex)
{
    long width = 0, height = 0;
    if (target != NONE)
        render_target_get_size(target, &width, &height);
    else
        render_target_get_size(g_render_main_target_index, &width, &height);
    real bounds[4];
    if (full_surface)
    {
        bounds[0] = 0.0f;
        bounds[2] = 0.0f;
        bounds[1] = (real)width;
        bounds[3] = (real)height;
    }
    else
    {
        bounds[0] = (real)g_render_view_storage.camera.left;
        bounds[2] = (real)g_render_view_storage.camera.top;
        bounds[1] = (real)g_render_view_storage.camera.right;
        bounds[3] = (real)g_render_view_storage.camera.bottom;
    }

    real inverse_x = 1.0f / width;
    real inverse_y = 1.0f / height;
    s_screen_quad_parameters parameters;
    parameters.depth = depth >= 0.0f ? depth : 0.0f - depth;
    parameters.distortion = 0.0f;
    for (long i = 0; i < 4; ++i)
    {
        parameters.offsets[i].x = 0.0f;
        parameters.offsets[i].y = 0.0f;
        parameters.scales[i].x = g_texture_stage_dimensions.width[i] * inverse_x;
        parameters.scales[i].y = g_texture_stage_dimensions.height[i] * inverse_y;
        parameters.weights[i] = weights[i];
    }

    parameters.low = low;
    parameters.high = high;
    parameters.scale = 1.0f;
    parameters.count = 4;
    screen_quad_set_target_states(target, blend, color_write, use_depth, depth_write, depth);
    t_34770_vertex chosen = vertex ? vertex : (t_34770_vertex)screen_quad_get_vertex_attribute;
    screen_grid_draw(NULL, bounds, chosen, NULL, 20, 30, (long)&parameters);
}

struct s_exposure_state
{
    s_exposure_curve_state curve;
    dword frame_count;
};

/* Has the graphics device call exposure_histogram_read_back once it has drawn everything up to this point. */
static __forceinline void histogram_callback_insert(s_exposure_state *state)
{
    D3DDevice_InsertCallback(D3DCALLBACK_WRITE, (D3DCALLBACK)exposure_histogram_read_back, (dword)state);
}

__declspec(noinline) void exposure_update(s_exposure_state *state, real *histogram, short mode);
// Modes 1 to 3 request a brightness measurement every eighth frame. Mode 2 rebuilds the curve every
// frame, modes 1 and 3 every eighth frame. Other modes reset the range and rebuild the curve.
// @retail 0x245c0
void exposure_update(s_exposure_state *state, real *histogram, short mode)
{
    state->curve.histogram = histogram;
    switch (mode)
    {
    case 1:
    case 2:
    case 3:
        if (!(state->frame_count & 7))
        {
            exposure_sample_draw();
            surface_select_with_viewport((short)g_render_main_target_index, 0, true);
            histogram_callback_insert(state);
        }
        break;
    default:
        state->curve.range.low = 0.0f;
        state->curve.range.high = 0.75f;
        state->curve.range.average = 0.4f;
        state->curve.range.smoothed_low = 0.0f;
        state->curve.range.smoothed_high = 0.75f;
        state->curve.range.smoothed_average = 0.4f;
        state->frame_count = 0;
        break;
    }
    if (mode == 2 || !(state->frame_count & 7))
        exposure_curve_build(&state->curve, mode);
    ++state->frame_count;
}

PRIVATE __forceinline void screen_quad_set_sampler(long stage, D3DTEXTUREFILTERTYPE filter)
{
    sampler_state_write(stage, D3DTSS_MAXANISOTROPY, 0);
    sampler_state_write(stage, D3DTSS_MIPMAPLODBIAS, 0);
    sampler_state_write(stage, D3DTSS_MAXMIPLEVEL, 0);
    sampler_state_write(stage, D3DTSS_COLORSIGN, 0);
    sampler_state_write(stage, D3DTSS_ALPHAKILL, 0);
    sampler_state_write(stage, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
    sampler_state_write(stage, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
    sampler_state_write(stage, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
    sampler_state_write(stage, D3DTSS_MAGFILTER, filter);
    sampler_state_write(stage, D3DTSS_MINFILTER, filter);
    sampler_state_write(stage, D3DTSS_MIPFILTER, D3DTEXF_NONE);
}

// Copies one render target to another without filtering.
// @retail 0x351a0
void __stdcall render_target_copy(long texture, long target)
{
    surface_select_with_viewport((short)target, 0, true);
    texture_stage_bind_render_target(0, (short)texture);
    screen_quad_set_sampler(0, D3DTEXF_POINT);
#pragma inline_depth(0)
    device_state_write_cached(D3DRS_ALPHABLENDENABLE, 0);
    device_state_write_cached(D3DRS_ALPHATESTENABLE, 0);
#pragma inline_depth(255)
    device_state_write_cached(D3DRS_ZBIAS, 0);
    device_state_write_cached(D3DRS_CULLMODE, 0);
#pragma inline_depth(0)
    device_state_write_cached(D3DRS_STENCILENABLE, 0);
#pragma inline_depth(255)
    memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
    g_render_pixel_shader_definition.PSTextureModes = 1;
    g_render_pixel_shader_definition.PSCombinerCount = 0x11001;
    g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 8;
    g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0x1800;
    pixel_shader_apply(&g_render_pixel_shader_definition);
    vertex_shader_load((s_shader_cache *)g_shader_storage.binding_cache,
        *(long *)(*(byte **)(g_render_globals_definition + 0x5c) + 0x64), 0);
    screen_quad_draw_textures(target, NONE, 0x1010101, false, false, 1.0f, 0.0f, 1.0f, 1, false, false);
}

extern real g_stipple_opacity;
dword *opacity_mask_for_value(real value);

// Copies the current screen target to another, plainly or as the average of four samples.
// @retail 0x352e0
void __stdcall render_target_copy_screen(long target, bool multiple)
{
    long count = multiple ? 4 : 1;
    bool const *multiple_reference = &multiple;
    if (!(fabs(g_stipple_opacity - 1.0f) < 0.0001f))
    {
        D3DDevice_SetStipple(opacity_mask_for_value(1.0f));
        g_stipple_opacity = 1.0f;
    }
    if (target == NONE) target = 19;
    for (long stage = 0; stage < count; ++stage)
    {
        texture_stage_bind_render_target((short)stage, (short)*(long const *)&g_render_main_target_index);
        screen_quad_set_sampler(stage, D3DTEXF_LINEAR);
    }
    memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
    dword output;
    if (*multiple_reference)
    {
        output = 0x30c00;
        g_render_pixel_shader_definition.PSTextureModes = 0x8421;
        g_render_pixel_shader_definition.PSCombinerCount = 0x11004;
        g_render_pixel_shader_definition.PSAlphaInputs[0] = 0x18201920;
        g_render_pixel_shader_definition.PSAlphaInputs[1] = 0x1a201b20;
        g_render_pixel_shader_definition.PSAlphaOutputs[1] = 0x30d00;
        g_render_pixel_shader_definition.PSAlphaInputs[2] = 0x1c201d20;
        g_render_pixel_shader_definition.PSAlphaOutputs[2] = 0x30c00;
        g_render_pixel_shader_definition.PSRGBInputs[0] = 0x8200920;
        g_render_pixel_shader_definition.PSRGBInputs[1] = 0xa200b20;
        g_render_pixel_shader_definition.PSRGBOutputs[1] = 0x30d00;
        g_render_pixel_shader_definition.PSRGBInputs[2] = 0xc200d20;
        g_render_pixel_shader_definition.PSRGBOutputs[2] = 0x30c00;
    }
    else
    {
        g_render_pixel_shader_definition.PSTextureModes = 1;
        g_render_pixel_shader_definition.PSCombinerCount = 0x11001;
        g_render_pixel_shader_definition.PSAlphaInputs[0] = 0x18200000;
        output = 0xc0;
        g_render_pixel_shader_definition.PSRGBInputs[0] = 0x8200000;
    }
    g_render_pixel_shader_definition.PSAlphaOutputs[0] = output;
    g_render_pixel_shader_definition.PSRGBOutputs[0] = output;
    g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 0xc;
    g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0x1c00;
    D3DDevice_SetPixelShaderProgram(&g_render_pixel_shader_definition);
    screen_quad_draw_textures(target, 10, 0x1010101, false, false, 1.0f,
        *multiple_reference ? 0.5f : 0.0f, 1.0f, count, true, true);
}

void texture_stage_bind_typed_bitmap(short stage, long fallback, long tag, short fallback_index, short index, real priority);
void texture_stage_state_write_direct(dword stage, D3DTEXTURESTAGESTATETYPE type, dword value);
dword vertex_shader_select_global(long index);
dword __cdecl pack_alpha(real alpha);
// Draws a bitmap in the screen transition with a color and strength, on the screen or one of the transition's
// targets. Without rectangles it draws the whole bitmap in the middle of the 640 by 480 screen, moved down by
// center_shift_y.
// @retail 0x2a8d0
void __stdcall screen_transition_draw_bitmap(long tag, long bitmap_index, real const *source,
    real const *destination, long center_shift_y, color3f const *color,
    real strength, bool blend, bool inverse, bool alternate_target,
    bool screen_target, bool simple, bool preserve_alpha)
{
    if ((!g_filter_buffer_storage.data[0] && !g_filter_buffer_storage.data[1]) || strength < 0.0f) return;
    if (strength > 1.0f) strength = 1.0f;
    else if (!(strength > 0.0f)) return;
    if (!g_filter_buffer_storage.data[1] && alternate_target) return;
    real default_source[4];
    real default_destination[4];
    point2f size = { 1.0f, 1.0f };
    byte *definition = tag != NONE ? g_tag_instances[tag & 0xffff].bytes : NULL;
    if (tag != NONE && bitmap_index >= 0 && bitmap_index < *(long *)(definition + 0x44))
    {
        byte *bitmap = *(byte **)(definition + 0x48) + bitmap_index * 0x74;
        real w = (real)*(short *)(bitmap + 4);
        size.x = 1.0f > w ? 1.0f : w;
        real h = (real)*(short *)(bitmap + 6);
        size.y = 1.0f > h ? 1.0f : h;
    }
    if (alternate_target) surface_select_with_viewport(*(short *)(g_filter_buffer_storage.data + 0x38), 0, false);
    else if (screen_target) surface_select_with_viewport(0, 0, false);
    else surface_select_with_viewport(*(short *)(g_filter_buffer_storage.data + 0x34), 0, false);
    device_state_write_cached(D3DRS_COLORWRITEENABLE, 0x10101);
    device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
    device_state_write_cached(D3DRS_SRCBLEND, inverse ? 0x306 : 1);
    device_state_write_cached(D3DRS_DESTBLEND, inverse ? 0 : 0x303);
    device_state_write_cached(D3DRS_BLENDOP, blend && alternate_target ? 0xf006 : 0x8006);
    device_state_write_cached(D3DRS_ALPHATESTENABLE, 0);
    device_state_write_cached(D3DRS_CULLMODE, 0);
    device_state_write_cached(D3DRS_STENCILENABLE, 0);
    device_state_write_cached(D3DRS_ZENABLE, 0);
    device_state_write_cached(D3DRS_ZBIAS, 0);
    texture_stage_bind_typed_bitmap(0, 0, tag, 0, (short)bitmap_index, 0.0f);
    sampler_state_write(0, D3DTSS_ADDRESSU, 1);
    sampler_state_write(0, D3DTSS_ADDRESSV, 1);
    sampler_state_write(0, D3DTSS_ADDRESSW, 3);
    sampler_state_write(0, D3DTSS_MAGFILTER, 2);
    sampler_state_write(0, D3DTSS_MINFILTER, 2);
    sampler_state_write(0, D3DTSS_MIPFILTER, 2);
    sampler_state_write(0, D3DTSS_MAXANISOTROPY, 0);
#pragma inline_depth(0)
    texture_stage_state_write_direct(0, D3DTSS_MIPMAPLODBIAS, 0);
    texture_stage_state_write_direct(0, D3DTSS_MAXMIPLEVEL, 0);
    texture_stage_state_write_direct(0, D3DTSS_COLORSIGN, 0);
    texture_stage_state_write_direct(0, D3DTSS_ALPHAKILL, 0);
#pragma inline_depth(255)
    texture_stages_apply();
    memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
    g_render_pixel_shader_definition.PSTextureModes = 1;
    if (!simple && !preserve_alpha)
    {
        g_render_pixel_shader_definition.PSCombinerCount = 0x11002;
        real unclamped_alpha = 1.0f - *(real *)(g_filter_buffer_storage.data + 0x30);
        real alpha;
        if (unclamped_alpha < 0.0f) alpha = 0.0f;
        else
        {
            alpha = 1.0f;
            if (!(unclamped_alpha > 1.0f)) alpha = unclamped_alpha;
        }
        g_render_pixel_shader_definition.PSConstant0[0] = pack_alpha(alpha);
        g_render_pixel_shader_definition.PSConstant1[0] = 0xff;
        g_render_pixel_shader_definition.PSRGBInputs[0] = 0x8200211;
        g_render_pixel_shader_definition.PSRGBOutputs[0] = (inverse ? 8 : 0) << 8;
        g_render_pixel_shader_definition.PSConstant0[1] = pack_alpha_and_color3f(strength, color);
        g_render_pixel_shader_definition.PSRGBInputs[1] = 0x8011811;
        g_render_pixel_shader_definition.PSRGBOutputs[1] = 0xcd;
        unclamped_alpha = 1.0f - *(real *)(g_filter_buffer_storage.data + 0x2c);
        if (unclamped_alpha < 0.0f) alpha = 0.0f;
        else
        {
            alpha = 1.0f;
            if (!(unclamped_alpha > 1.0f)) alpha = unclamped_alpha;
        }
        g_render_pixel_shader_definition.PSFinalCombinerConstant0 = pack_alpha(alpha);
        g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = ((inverse ? 0x11 : 0x20) | 0xf00) << 16;
        g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = ((blend ? 0 : 0x1d) | 0xc0d00) << 8;
    }
    else
    {
        g_render_pixel_shader_definition.PSCombinerCount = 0x11001;
#pragma inline_depth(0)
        g_render_pixel_shader_definition.PSConstant0[0] = pack_alpha(strength > 1.0f ? 1.0f : strength);
#pragma inline_depth(255)
        g_render_pixel_shader_definition.PSAlphaInputs[0] = 0x18110000;
        g_render_pixel_shader_definition.PSAlphaOutputs[0] = 0x80;
        g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 0x8180000;
        g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = (preserve_alpha ? 0 : 0x18) << 8;
    }
    pixel_shader_apply(&g_render_pixel_shader_definition);
    vertex_shader_select_global(12);
    vertex_shader_apply(g_shader_storage.binding_cache);
    default_source[0] = 0.0f;
    default_source[2] = 0.0f;
    default_source[1] = size.x;
    default_source[3] = size.y;
    default_destination[0] = 320.0f - (size.x * 0.5f);
    default_destination[2] = 240.0f - (size.y * 0.5f) + center_shift_y;
    default_destination[1] = 320.0f + (size.x * 0.5f);
    default_destination[3] = center_shift_y + (size.y * 0.5f) + 240.0f;
    if (!source) source = default_source;
    if (!destination) destination = default_destination;
    D3DDevice_Begin(D3DPT_TRIANGLEFAN);
    real inverse_height = 1.0f / size.y;
#pragma inline_depth(0)
    D3DDevice_SetVertexData2f(1, source[0] * (1.0f / size.x), source[2] * inverse_height);
    D3DDevice_SetVertexData4f(0, destination[0], destination[2], 16777215.0f, 16777215.0f);
    D3DDevice_SetVertexData2f(1, source[1] * (1.0f / size.x), source[2] * inverse_height);
    D3DDevice_SetVertexData4f(0, destination[1], destination[2], 16777215.0f, 16777215.0f);
    D3DDevice_SetVertexData2f(1, source[1] * (1.0f / size.x), source[3] * inverse_height);
    D3DDevice_SetVertexData4f(0, destination[1], destination[3], 16777215.0f, 16777215.0f);
    D3DDevice_SetVertexData2f(1, source[0] * (1.0f / size.x), source[3] * inverse_height);
    D3DDevice_SetVertexData4f(0, destination[0], destination[3], 16777215.0f, 16777215.0f);
#pragma inline_depth(255)
    D3DDevice_End();
}

struct s_coefficient_level { long offset, unknown04, unknown08; };
struct s_coefficient_layout
{
    short order, groups, columns;
    byte unknown06[0xe];
    long level_count;
    s_coefficient_level const *levels;
    long unknown1c;
    real const *data;
};
struct s_render_model_matrix_set;
struct s_light_sample_source;
matrix3x3 *matrix3x3_adjugate_over_determinant(matrix3x3 const *matrix, real scale, matrix3x3 *out);
bool spherical_harmonics_evaluate_directional_light(vector3f const *direction, dword order,
    real red, real green, real blue, real *red_result, real *green_result, real *blue_result);
void __stdcall light_samples_evaluate_at_point(s_light_sample_source const *source, real *red, real *green,
    real *blue, byte order, vector3f *direction, point3f const *position);
static inline real basis_determinant(matrix3x3 const *basis)
{
    real determinant = basis->left.k * basis->forward.j * basis->up.i;
    determinant += basis->forward.k * basis->up.j * basis->left.i;
    determinant += basis->up.k * basis->left.j * basis->forward.i;
    determinant -= basis->left.k * basis->up.j * basis->forward.i;
    determinant -= basis->up.k * basis->forward.j * basis->left.i;
    determinant -= basis->forward.k * basis->left.j * basis->up.i;
    return determinant;
}

// Caches lighting in node space for up to 24 objects per frame. A full table skips the object and returns
// true. Only a failed render memory allocation returns false. Each section uses up to two node positions
// to sample the light. The center parameter is unused.
// @retail 0x23690
bool __stdcall light_transfer_light_object(s_coefficient_layout const *layout, long order, long object_index,
    s_render_model_matrix_set const *vertices, long count, byte const *indices, long tag, point3f const *center)
{
    bool result = true;
    {
        bool found = false;
        for (short i = 0; i < g_light_transfer_entry_count; ++i)
            if (g_light_transfer_objects[i].key == object_index) found = true;
        if (found || g_light_transfer_entry_count >= 24) goto done;
        g_light_transfer_objects[g_light_transfer_entry_count].key = object_index;
        *(short *)&g_light_transfer_objects[g_light_transfer_entry_count].detail_level = order;
        bool use_samples = false;
        if (structure_has_matching_samples()) use_samples = true;
        real red[16], green[16], blue[16];
        // Unmatched lighting gives white light from above. A matching structure with no samples
        // gives green light from above in light_samples_evaluate_at_point.
        if (!use_samples)
        {
            vector3f direction = { 0.0f, 0.0f, -1.0f };
            spherical_harmonics_evaluate_directional_light(&direction, layout->order,
                1.0f, 1.0f, 1.0f, red, green, blue);
        }
        real const *coefficients = layout->data;
        long level = MIN(5 - order, layout->level_count - 1);
        s_coefficient_level const *const &level_record = &layout->levels[level];
        long level_offset = level_record->offset;
        long const &offset = level_offset;
        coefficients += offset;
        long stride = layout->groups * (layout->columns * 3 + 4);
        s_bucket_source const *buckets = (s_bucket_source const *)vertices;
        long total = light_transfer_set_section_offsets(count, buckets, &g_light_transfer_objects[g_light_transfer_entry_count], stride);
        long bytes = total * stride * sizeof(real);
        if (!bytes) goto done;
        long handle = render_memory_allocate(bytes);
        if (handle != NONE)
        {
            real *output = table_entry_data(handle);
            g_light_transfer_objects[g_light_transfer_entry_count].data_handle = handle;
            long bucket = 0;
            if (bucket < count)
            for (; bucket < count; ++bucket)
            {
                byte const *pair = (byte const *)vertices + 4 + bucket * 4;
                long available_samples = *(word const *)(pair + 2);
                real const *source = (real const *)((byte const *)vertices + 0x44 + *(short const *)pair * 0x30);
                if (!available_samples) continue;
                transform4x3f matrix;
                matrix3x3 rotation;
                real rotated_red[16], rotated_green[16], rotated_blue[16];
                real determinant;
                transform_from_matrix_rows(source, &matrix);
                if (use_samples)
                {
                    byte *bsp = *(byte **)((byte *)g_level_baked_lighting + 0x84);
                    point3f const *position = (point3f const *)object_section_get_node_position(tag, indices, bucket, object_index, 0);
                    if (position)
                    {
                        light_samples_evaluate_at_point((s_light_sample_source const *)(bsp + 0x38), red, green, blue,
                            layout->order, &g_light_transfer_objects[g_light_transfer_entry_count].scale, position);
                    }
                }
                determinant = basis_determinant(&matrix.rotation);
                matrix3x3_adjugate_over_determinant(&matrix.rotation, determinant, &rotation);
                spherical_harmonics_rotate(rotated_red, (real const *)&rotation, red, 3);
                spherical_harmonics_rotate(rotated_green, (real const *)&rotation, green, 3);
                spherical_harmonics_rotate(rotated_blue, (real const *)&rotation, blue, 3);
                light_transfer_apply_coefficients((s_block_layout const *)layout, coefficients, rotated_red, rotated_green, rotated_blue, output);
                output += stride;
                if (available_samples > 1)
                {
                    transform_from_matrix_rows(source + 12, &matrix);
                    determinant = basis_determinant(&matrix.rotation);
                    matrix3x3_adjugate_over_determinant(&matrix.rotation, determinant, &rotation);
                    if (use_samples)
                    {
                        byte *bsp = *(byte **)((byte *)g_level_baked_lighting + 0x84);
                        point3f const *position = (point3f const *)object_section_get_node_position(tag, indices, bucket, object_index, 1);
                        if (position)
                        {
                            light_samples_evaluate_at_point((s_light_sample_source const *)(bsp + 0x38), red, green, blue,
                                layout->order, &g_light_transfer_objects[g_light_transfer_entry_count].scale, position);
                        }
                    }
                    spherical_harmonics_rotate(rotated_red, (real const *)&rotation, red, 3);
                    spherical_harmonics_rotate(rotated_green, (real const *)&rotation, green, 3);
                    spherical_harmonics_rotate(rotated_blue, (real const *)&rotation, blue, 3);
                    light_transfer_apply_coefficients((s_block_layout const *)layout, coefficients, rotated_red, rotated_green, rotated_blue, output);
                    output += stride;
                }
            }
            ++g_light_transfer_entry_count;
        }
        else
        {
            result = false;
        }
        goto done;
    }
done:
    return result;
}

static inline real halve_coordinate(real value)
{
    return value * 0.5f;
}

/* Turns and scales a corner of the square from -1 to 1 and gives it as a texture coordinate, where the square
   is 0 to 1. */
static inline void texture_corner_rotate(real x, real y, real cosine, real sine,
    real scale, real *coordinates)
{
    coordinates[0] = halve_coordinate((x * cosine - y * sine) * scale + 1.0f);
    coordinates[1] = halve_coordinate((x * sine + y * cosine) * scale + 1.0f);
}

// Draws two bitmaps of a tag over each other in the middle of the screen, each with its own angle, size and
// opacity.
// @retail 0x29b00
void __stdcall screen_transition_draw_rotating_layers(long tag, long first_bitmap, real first_alpha,
    real first_angle, real first_scale, long second_bitmap, real second_alpha,
    real second_angle, real second_scale, bool screen_target)
{
    if ((!g_filter_buffer_storage.data[0] && !g_filter_buffer_storage.data[1]) || tag == NONE) return;
    byte *definition = g_tag_instances[tag & 0xffff].bytes;
    real width = 1.0f, height = 1.0f;
    if (*(long *)(definition + 0x44) > 0)
    {
        byte *bitmap = *(byte **)(definition + 0x48);
        width = (real)*(short *)(bitmap + 4);
        height = (real)*(short *)(bitmap + 6);
    }
    if (screen_target)
        surface_select_with_viewport(0, 0, false);
    else
        surface_select_with_viewport(*(short *)(g_filter_buffer_storage.data + 0x34), 0, false);
    device_state_write_cached(D3DRS_COLORWRITEENABLE, 0x10101);
    device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
    device_state_write_cached(D3DRS_SRCBLEND, 1);
    device_state_write_cached(D3DRS_DESTBLEND, 0x303);
    device_state_write_cached(D3DRS_BLENDOP, 0x8006);
    device_state_write_cached(D3DRS_ALPHATESTENABLE, 0);
    device_state_write_cached(D3DRS_CULLMODE, 0);
    device_state_write_cached(D3DRS_STENCILENABLE, 0);
    device_state_write_cached(D3DRS_ZENABLE, 0);
    device_state_write_cached(D3DRS_ZBIAS, 0);
    long stage = 0;
    do
    {
        texture_stage_bind_typed_bitmap((short)stage, 0, tag, 0,
            (short)(stage == 0 ? first_bitmap : second_bitmap), 0.0f);
        sampler_state_write(stage, D3DTSS_ADDRESSU, 3);
        sampler_state_write(stage, D3DTSS_ADDRESSV, 3);
        sampler_state_write(stage, D3DTSS_ADDRESSW, 3);
        sampler_state_write(stage, D3DTSS_MAGFILTER, 2);
        sampler_state_write(stage, D3DTSS_MINFILTER, 2);
        sampler_state_write(stage, D3DTSS_MIPFILTER, 2);
        sampler_state_write(stage, D3DTSS_MAXANISOTROPY, 0);
        sampler_state_write(stage, D3DTSS_MIPMAPLODBIAS, 0);
        sampler_state_write(stage, D3DTSS_MAXMIPLEVEL, 0);
        sampler_state_write(stage, D3DTSS_COLORSIGN, 0);
        sampler_state_write(stage, D3DTSS_ALPHAKILL, 0);
        ++stage;
    } while (stage < 2);
    texture_stages_apply();
    memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
    g_render_pixel_shader_definition.PSTextureModes = 0x21;
    g_render_pixel_shader_definition.PSCombinerCount = 0x11002;
    g_render_pixel_shader_definition.PSConstant0[0] = pack_alpha(first_alpha < 0.0f ? 0.0f : first_alpha > 1.0f ? 1.0f : first_alpha);
    g_render_pixel_shader_definition.PSConstant1[0] = pack_alpha(second_alpha < 0.0f ? 0.0f : second_alpha > 1.0f ? 1.0f : second_alpha);
    g_render_pixel_shader_definition.PSRGBInputs[0] = 0x8110912;
    g_render_pixel_shader_definition.PSRGBOutputs[0] = 0xc00;
    g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 0xc;
    g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0;
    pixel_shader_apply(&g_render_pixel_shader_definition);
    vertex_shader_load((s_shader_cache *)g_shader_storage.binding_cache,
        *(long *)(*(byte **)(g_render_globals_definition + 0x5c) + 0x64), 0);
    vertex_shader_apply(g_shader_storage.binding_cache);
    real scale = first_scale > second_scale ? first_scale : second_scale;
    if (scale > 0.0f)
    {
        real inverse_scale = 1.0f / scale;
        first_scale *= inverse_scale;
        second_scale *= inverse_scale;
    }
    real half_width = (scale * width) * 0.5f;
    real half_height = (scale * height) * 0.5f;
    real bounds[4];
    bounds[0] = 320.0f - half_width;
    bounds[2] = 240.0f - half_height;
    bounds[1] = 320.0f + half_width;
    bounds[3] = 240.0f + half_height;
    if (first_scale == 0.0f) first_scale = 1.0f;
    if (second_scale == 0.0f) second_scale = 1.0f;
    real first_coordinates[8], second_coordinates[8];
    real cosine = (real)cos(first_angle), sine = (real)sin(first_angle);
    texture_corner_rotate(-1.0f, -1.0f, cosine, sine, first_scale, &first_coordinates[0]);
    texture_corner_rotate(1.0f, -1.0f, cosine, sine, first_scale, &first_coordinates[2]);
    texture_corner_rotate(1.0f, 1.0f, cosine, sine, first_scale, &first_coordinates[4]);
    texture_corner_rotate(-1.0f, 1.0f, cosine, sine, first_scale, &first_coordinates[6]);
    real second_cosine = (real)cos(second_angle), second_sine = (real)sin(second_angle);
    texture_corner_rotate(-1.0f, -1.0f, second_cosine, second_sine, second_scale, &second_coordinates[0]);
    texture_corner_rotate(1.0f, -1.0f, second_cosine, second_sine, second_scale, &second_coordinates[2]);
    texture_corner_rotate(1.0f, 1.0f, second_cosine, second_sine, second_scale, &second_coordinates[4]);
    texture_corner_rotate(-1.0f, 1.0f, second_cosine, second_sine, second_scale, &second_coordinates[6]);
    D3DDevice_Begin(D3DPT_TRIANGLEFAN);
    D3DDevice_SetVertexData2f(1, first_coordinates[0], first_coordinates[1]);
    D3DDevice_SetVertexData2f(2, second_coordinates[0], second_coordinates[1]);
    D3DDevice_SetVertexData4f(0, bounds[0], bounds[2], 16777215.0f, 16777215.0f);
    D3DDevice_SetVertexData2f(1, first_coordinates[2], first_coordinates[3]);
    D3DDevice_SetVertexData2f(2, second_coordinates[2], second_coordinates[3]);
    D3DDevice_SetVertexData4f(0, bounds[1], bounds[2], 16777215.0f, 16777215.0f);
    D3DDevice_SetVertexData2f(1, first_coordinates[4], first_coordinates[5]);
    D3DDevice_SetVertexData2f(2, second_coordinates[4], second_coordinates[5]);
    D3DDevice_SetVertexData4f(0, bounds[1], bounds[3], 16777215.0f, 16777215.0f);
    D3DDevice_SetVertexData2f(1, first_coordinates[6], first_coordinates[7]);
    D3DDevice_SetVertexData2f(2, second_coordinates[6], second_coordinates[7]);
    D3DDevice_SetVertexData4f(0, bounds[0], bounds[3], 16777215.0f, 16777215.0f);
    D3DDevice_End();
}

struct s_bitmap_view;
struct s_bitmap_element;
D3DTexture *bitmap_get_texture_wait(s_bitmap_view *bitmap, real priority);
bool texture_stage_bind_bitmap(short stage, s_bitmap_element *bitmap, real priority);
#include "texture_stage_storage.h"


/* A strip of screen_transition_draw_scrolling_strips. y is the height of its top edge above the middle
   of the screen in pixels, and speed the bitmap widths it moves in a second. */
struct s_scrolling_strip
{
    long y;
    real speed;
    long unused;
};

// Draws the bitmaps of a tag as five strips across the whole screen that scroll with the game time.
// @retail 0x2a2f0
void __stdcall screen_transition_draw_scrolling_strips(long tag, real alpha)
{
    if (tag != NONE)
    {
        s_scrolling_strip records[5];
        records[0].y = 58; records[0].speed = 0.01f; records[0].unused = 0;
        records[1].y = 64; records[1].speed = 0.03f; records[1].unused = 0;
        records[2].y = -19; records[2].speed = 0.05f; records[2].unused = 0;
        records[3].y = -22; records[3].speed = 0.08f; records[3].unused = 0;
        records[4].y = 60; records[4].speed = 0.02f; records[4].unused = 0;
        surface_select_with_viewport(0, 0, false);
        device_state_write_cached(D3DRS_COLORWRITEENABLE, 0x10101);
        device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
        device_state_write_cached(D3DRS_SRCBLEND, 1);
        device_state_write_cached(D3DRS_DESTBLEND, 0x303);
        device_state_write_cached(D3DRS_BLENDOP, 0x8006);
        device_state_write_cached(D3DRS_ALPHATESTENABLE, 0);
        device_state_write_cached(D3DRS_CULLMODE, 0);
        device_state_write_cached(D3DRS_STENCILENABLE, 0);
        device_state_write_cached(D3DRS_ZENABLE, 0);
        device_state_write_cached(D3DRS_ZBIAS, 0);
        memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
        g_render_pixel_shader_definition.PSTextureModes = 1;
        g_render_pixel_shader_definition.PSCombinerCount = 0x11001;
        real unclamped_alpha = alpha;
        if (unclamped_alpha < 0.0f) alpha = 0.0f;
        else
        {
            alpha = 1.0f;
            if (!(unclamped_alpha > 1.0f)) alpha = unclamped_alpha;
        }
        g_render_pixel_shader_definition.PSConstant0[0] = pack_alpha(alpha);
        g_render_pixel_shader_definition.PSRGBInputs[0] = 0x8200000;
        g_render_pixel_shader_definition.PSRGBOutputs[0] = 0x80;
        g_render_pixel_shader_definition.PSAlphaInputs[0] = 0x18110000;
        g_render_pixel_shader_definition.PSAlphaOutputs[0] = 0x10080;
        g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 0x8180000;
        g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0x1800;
        D3DDevice_SetPixelShaderProgram(&g_render_pixel_shader_definition);
        vertex_shader_load((s_shader_cache *)g_shader_storage.binding_cache,
            *(long *)(*(byte **)(g_render_globals_definition + 0x5c) + 0x64), 0);
        vertex_shader_apply(g_shader_storage.binding_cache);
        long definition_index = tag & 0xffff;
        for (long i = 0; i < sizeof(records) / sizeof(records[0]); ++i)
        {
            byte *definition = g_tag_instances[definition_index].bytes;
            /* The sizes reuse the memory of the parameters to match the original's code. */
            real &height = *(real *)&tag;
            real &width = alpha;
            height = 1.0f;
            width = 1.0f;
            if (i < *(long *)(definition + 0x44))
            {
                byte *bitmap = *(byte **)(definition + 0x48) + i * 0x74;
                real local_62a74a_2 = (real)*(short *)(bitmap + 4);
                width = 1.0f;
                if (!(local_62a74a_2 < 1.0f)) width = local_62a74a_2;
                real raw_height = (real)*(short *)(bitmap + 6);
                height = 1.0f;
                if (!(raw_height < 1.0f)) height = raw_height;
            }
            long count = *(long *)(g_tag_instances[definition_index].bytes + 0x44);
            byte *selected;
            if (count > 0)
            {
                short index = (short)((short)i % count);
                byte *group = g_tag_instances[definition_index].bytes;
                selected = NULL;
                if (group && index >= 0 && index < *(long *)(group + 0x44))
                    selected = *(byte **)(group + 0x48) + index * 0x74;
            }
            if (count > 0 && *(short *)(selected + 0xa) == 0)
                texture_stage_bind_bitmap(0, (s_bitmap_element *)selected, 0.0f);
            else
            {
                long fallback = *(long *)(g_render_globals_definition + 0x64);
                if (fallback != NONE)
                {
                    byte *fallback_definition = g_tag_instances[fallback & 0xffff].bytes;
                    if (fallback_definition && *(long *)(fallback_definition + 0x44) > 0)
                    {
                        byte *bitmap = *(byte **)(fallback_definition + 0x48);
                        if (bitmap)
                        {
                            g_texture_stage_storage.textures[1][0] = bitmap_get_texture_wait((s_bitmap_view *)bitmap, 0.0f);
                            long width = *(short *)(bitmap + 4);
                            long height = *(short *)(bitmap + 6);
                            g_texture_stage_dimensions.width[0] = width;
                            g_texture_stage_dimensions.height[0] = height;
                        }
                    }
                }
            }
            sampler_state_write(0, D3DTSS_ADDRESSU, D3DTADDRESS_WRAP);
            sampler_state_write(0, D3DTSS_ADDRESSV, D3DTADDRESS_WRAP);
            sampler_state_write(0, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
            sampler_state_write(0, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
            sampler_state_write(0, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
            sampler_state_write(0, D3DTSS_MIPFILTER, D3DTEXF_NONE);
            sampler_state_write(0, D3DTSS_MAXANISOTROPY, 0);
            sampler_state_write(0, D3DTSS_MIPMAPLODBIAS, 0);
            sampler_state_write(0, D3DTSS_MAXMIPLEVEL, 0);
            sampler_state_write(0, D3DTSS_COLORSIGN, 0);
            sampler_state_write(0, D3DTSS_ALPHAKILL, 0);
            texture_stages_apply();
            s_scrolling_strip *line = &records[i];
            real center = 240.0f - ((real)line->y - height * 0.5f);
            box2f bounds;
            bounds.x0 = 0.0f; bounds.x1 = 640.0f;
            bounds.y0 = center - height * 0.5f;
            bounds.y1 = center + height * 0.5f;
            real time;
            if (g_game_time_globals && g_game_time_globals->active)
                time = g_game_time_globals->game_time * g_game_time_globals->rate;
            else
                time = 0.0f;
            real offset = 0.0f - line->speed * time;
#pragma inline_depth(0)
            D3DDevice_Begin(D3DPT_TRIANGLEFAN);
            D3DDevice_SetVertexData2f(1, offset, 0.0f);
            D3DDevice_SetVertexData4f(0, bounds.x0, bounds.y0, 16777215.0f, 16777215.0f);
            real right = 640.0f / width + offset;
            D3DDevice_SetVertexData2f(1, right, 0.0f);
            D3DDevice_SetVertexData4f(0, bounds.x1, bounds.y0, 16777215.0f, 16777215.0f);
            D3DDevice_SetVertexData2f(1, right, 1.0f);
            D3DDevice_SetVertexData4f(0, bounds.x1, bounds.y1, 16777215.0f, 16777215.0f);
            D3DDevice_SetVertexData2f(1, offset, 1.0f);
            D3DDevice_SetVertexData4f(0, bounds.x0, bounds.y1, 16777215.0f, 16777215.0f);
#pragma inline_depth(255)
            D3DDevice_End();
        }
    }
}


__declspec(noinline) double __stdcall real_whole_part_below(real value);
dword __cdecl pack_color4f(color4f const *color);


#define FILTER_PIN(x) ((x) < 0.0f ? 0.0f : (x) > 1.0f ? 1.0f : (x))

/* The output word of a combiner stage that multiplies its result by 1, 2 or 4, as exponent asks for. */
PRIVATE __forceinline dword filter_output_shift(long exponent, long threshold)
{
    return ((exponent > threshold + 1 ? 0x20 : exponent > threshold ? 0x10 : 0) << 12) | 0xd00;
}

PRIVATE __forceinline dword filter_output_first_shift(long exponent)
{
    // This stage has no step for a factor of 4.
    return ((exponent > 0 ? 0x10 : 0) << 12) | 0xd00;
}

/* The value rounded down and limited to 0 to 255. direct only changes how the first test rounds, to match the
   original's code. */
#define FILTER_QUANTIZED_BYTE(value, direct) \
    ((long)((direct) ? floor((double)(value)) : real_whole_part_below(value)) < 0 ? 0 : \
    (long)real_whole_part_below(value) > 255 ? 255 : (long)real_whole_part_below(value))

/* Sets the blending and depth states of a depth ramp, but for the depth bias, which each caller sets itself.
   The pragmas match the original's code. */
#pragma inline_depth(0)
PRIVATE __forceinline void set_filter_blending(bool additive)
{
    device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
    device_state_write_cached(D3DRS_SRCBLEND, additive ? 0x302 : 0x8001);
    device_state_write_cached(D3DRS_DESTBLEND, additive ? 1 : 0x303);
    device_state_write_cached(D3DRS_BLENDOP, 0x8006);
    if (!additive) device_state_write_cached(D3DRS_BLENDCOLOR, 0xffffff);
    device_state_write_cached(D3DRS_ZENABLE, 2);
    device_state_write_cached(D3DRS_ZWRITEENABLE, 0);
    device_state_write_cached(D3DRS_ZFUNC, 0x203);
}
#pragma inline_depth(255)

// Maps scene depth from low to high onto a ramp from 0 to 1. Modes 0 to 3 select sprites, layered fog,
// fog sheets and weather. The configuration supplies effect settings. An empty or unusable range fails.
// On success, depth_out receives the adjusted start distance clamped to the camera's near plane.
// @retail 0x3a5c0
bool __stdcall depth_ramp_set_pixel_shader(byte const *configuration, real low, real high, long mode,
    bool center, bool shift, bool clip, bool skip_state, real *depth_out)
{
    // The declaration order and single exit match the original's code.
    bool small = false;
    byte allow_small = false;
    bool allow_negative = false;
    real maximum = 1.0f;
    real offset = 0.0f;
    real inverse_distance = 1.0f / g_frame_storage.camera.far_distance;
    low *= inverse_distance;
    high *= inverse_distance;
    switch (mode)
    {
    case 0: maximum = 512.0f; allow_small = true; allow_negative = true; break;
    case 1: maximum = 64.0f; allow_small = false; allow_negative = true; break;
    case 2: maximum = 128.0f; allow_small = true; allow_negative = false; break;
    case 3: maximum = 128.0f; allow_small = false; allow_negative = false; break;
    }
    bool result = false;
    if (high * 256.0f <= 1.0f && allow_small)
    {
        low *= 256.0f;
        high *= 256.0f;
        small = true;
    }
    low = (real)(long)floor(low * 65536.0f) * (1.0f / 65536.0f);
    high = (real)(long)floor(high * 65536.0f) * (1.0f / 65536.0f);
    if (high > low)
    {
    real inverse_span = 1.0f / (high - low);
    if (inverse_span > maximum)
    {
        real width = 1.0f / maximum;
        inverse_span = maximum;
        // A narrow ramp in the magnified range fails. Otherwise center preserves the midpoint,
        // shift preserves the far end and clip permits widening from the near end.
        if (small) goto failure;
        if (center) low = (low + high) * 0.5f - width * 0.5f;
        else if (shift) low = high - width;
        else if (!clip) goto failure;
    }
    real const slope = inverse_span;
    if (low < 0.0f)
    {
        if (allow_negative)
        {
            real unclamped_offset = 0.0f - slope * low;
            if (unclamped_offset < 0.0f) offset = 0.0f;
            else
            {
                offset = 1.0f;
                if (!(unclamped_offset > 1.0f)) offset = unclamped_offset;
            }
        }
        else if (!shift || !clip) goto failure;
        low = 0.0f;
    }
    if (!skip_state)
    {
        surface_select_with_viewport((short)g_render_main_target_index, 0, true);
        texture_stage_bind_render_target(0, 3);
        sampler_state_write(0, D3DTSS_ADDRESSU, 3);
        sampler_state_write(0, D3DTSS_ADDRESSV, 3);
        sampler_state_write(0, D3DTSS_ADDRESSW, 3);
        sampler_state_write(0, D3DTSS_MAGFILTER, 1);
        sampler_state_write(0, D3DTSS_MINFILTER, 1);
        sampler_state_write(0, D3DTSS_MIPFILTER, 0);
        sampler_state_write(0, D3DTSS_MAXMIPLEVEL, 0);
        sampler_state_write(0, D3DTSS_MAXANISOTROPY, 0);
        sampler_state_write(0, D3DTSS_MIPMAPLODBIAS, 0);
        sampler_state_write(0, D3DTSS_COLORSIGN, 0);
        sampler_state_write(0, D3DTSS_ALPHAKILL, 0);
        device_state_write_cached(D3DRS_COLORWRITEENABLE, 0x1010101);
        device_state_write_cached(D3DRS_ALPHABLENDENABLE, 0);
        device_state_write_cached(D3DRS_ALPHATESTENABLE, 0);
        device_state_write_cached(D3DRS_CULLMODE, 0);
        device_state_write_cached(D3DRS_STENCILENABLE, 0);
        device_state_write_cached(D3DRS_ZENABLE, 0);
        device_state_write_cached(D3DRS_ZWRITEENABLE, 0);
#pragma inline_depth(0)
        device_state_write_cached(D3DRS_ZFUNC, 0x207);
#pragma inline_depth(255)
        device_state_write_cached(D3DRS_ZBIAS, 0);
        device_state_write_cached(D3DRS_DEPTHCLIPCONTROL, 0x10);
        vertex_shader_select_global(12);
        vertex_shader_apply(g_shader_storage.binding_cache);
    }
    long fixed = (long)floor(low * 65536.0f);
    long whole = fixed >> 8;
    long fraction = fixed & 0xff;
    long input = small ? 5 : 4;
    long alpha_input = small ? 4 : 24;
    if (whole > 255) fraction = whole = 255;
    memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
    g_render_pixel_shader_definition.PSTextureModes = 1;
    g_render_pixel_shader_definition.PSCombinerCount = 0x11108;
    g_render_pixel_shader_definition.PSConstant0[0] = 0xff0000;
    g_render_pixel_shader_definition.PSConstant1[0] = 0xff00;
    g_render_pixel_shader_definition.PSRGBInputs[0] = 0x8010802;
    g_render_pixel_shader_definition.PSRGBOutputs[0] = 0x3045;
    g_render_pixel_shader_definition.PSConstant0[1] = (dword)fraction << 24;
    g_render_pixel_shader_definition.PSRGBInputs[1] = PS_COMBINERINPUTS(input, 0x20, 0x11, 0x40);
    g_render_pixel_shader_definition.PSRGBOutputs[1] = 0xc00;
    g_render_pixel_shader_definition.PSAlphaInputs[1] = PS_COMBINERINPUTS(input, 0x20, 0x91, 0x40);
    g_render_pixel_shader_definition.PSAlphaOutputs[1] = 0xc00;
    g_render_pixel_shader_definition.PSConstant0[2] = (dword)whole << 24;
    g_render_pixel_shader_definition.PSRGBInputs[2] = 0x2020;
    g_render_pixel_shader_definition.PSRGBOutputs[2] = 0x4d00;
    g_render_pixel_shader_definition.PSAlphaInputs[2] = ((dword)alpha_input << 24) | 0x201140;
    g_render_pixel_shader_definition.PSAlphaOutputs[2] = 0xd00;
    g_render_pixel_shader_definition.PSConstant0[3] = 0x1000000;
    g_render_pixel_shader_definition.PSRGBInputs[3] = 0xcc202d20;
    g_render_pixel_shader_definition.PSRGBOutputs[3] = 0xc00;
    g_render_pixel_shader_definition.PSAlphaInputs[3] = 0xdd202df1;
    g_render_pixel_shader_definition.PSAlphaOutputs[3] = 0xd00;
    long exponent = 0;
    while (slope > (real)(1 << exponent))
        exponent++;
    if (mode == 0)
    {
        bool extra_texture = configuration == (byte const *)NONE;
        if (extra_texture)
        {
            if (!skip_state)
            {
                set_filter_blending(true);
                device_state_write_cached(D3DRS_ZBIAS, 0);
            }
            g_render_pixel_shader_definition.PSTextureModes = 0x21;
            g_render_pixel_shader_definition.PSAlphaInputs[0] = 0x19140000;
            g_render_pixel_shader_definition.PSAlphaOutputs[0] = 0x90;
        }
        g_render_pixel_shader_definition.PSConstant0[4] = 0x80000000;
        g_render_pixel_shader_definition.PSRGBInputs[4] = 0x1d201d00 | (exponent > 3 ? 0x20 : 0);
        g_render_pixel_shader_definition.PSRGBOutputs[4] = filter_output_shift(exponent, 1);
        g_render_pixel_shader_definition.PSAlphaInputs[4] = 0xdd201120;
        g_render_pixel_shader_definition.PSAlphaOutputs[4] = 0xc00;
        g_render_pixel_shader_definition.PSRGBInputs[5] = 0x2020;
        g_render_pixel_shader_definition.PSRGBOutputs[5] = 0x4400;
        g_render_pixel_shader_definition.PSAlphaInputs[5] = 0xd200d00 | (exponent > 6 ? 0x20 : 0);
        g_render_pixel_shader_definition.PSAlphaOutputs[5] = filter_output_shift(exponent, 4);
        real gain = 1.0f / (exponent > 8 ? 4.0f : exponent > 7 ? 2.0f : 1.0f);
        gain /= exponent > 0 ? 2.0f : 1.0f;
        gain /= slope / (real)(1 << exponent);
        g_render_pixel_shader_definition.PSConstant1[6] = pack_alpha(FILTER_PIN(gain * offset));
        g_render_pixel_shader_definition.PSConstant0[6] = 0x7f000000;
        g_render_pixel_shader_definition.PSRGBInputs[6] = 0x1d201220;
        g_render_pixel_shader_definition.PSRGBOutputs[6] = filter_output_shift(exponent, 7);
        g_render_pixel_shader_definition.PSAlphaInputs[6] = 0x18201120;
        g_render_pixel_shader_definition.PSAlphaOutputs[6] = 0xc00;
        long upper = FILTER_QUANTIZED_BYTE(slope * 256.0f / (real)(1 << exponent), true);
        long lower = FILTER_QUANTIZED_BYTE(slope * 0.5f, true);
        g_render_pixel_shader_definition.PSConstant1[7] = ((dword)upper << 24) | lower;
        g_render_pixel_shader_definition.PSRGBInputs[7] = PS_COMBINERINPUTS(0, 0, small ? 0x20 : 0, 0x20);
        g_render_pixel_shader_definition.PSRGBOutputs[7] = 0x4500;
        g_render_pixel_shader_definition.PSAlphaInputs[7] = 0xd120c02;
        g_render_pixel_shader_definition.PSAlphaOutputs[7] = filter_output_first_shift(exponent);
        g_render_pixel_shader_definition.PSFinalCombinerConstant0 = pack_alpha(offset);
        g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 0x41d1105;
        g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = (extra_texture ? 25 : 32) << 8;
    }
    else if (mode == 1)
    {
        color4f first, second;
        first.alpha = FILTER_PIN(*(real const *)(configuration + 0x28));
        first.red = FILTER_PIN(*(real const *)(configuration + 0x1c) * *(real const *)(configuration + 0x28));
        first.green = FILTER_PIN(*(real const *)(configuration + 0x20) * *(real const *)(configuration + 0x28));
        first.blue = FILTER_PIN(*(real const *)(configuration + 0x24) * *(real const *)(configuration + 0x28));
        second.alpha = FILTER_PIN(*(real const *)(configuration + 0x68));
        second.red = FILTER_PIN(*(real const *)(configuration + 0x5c));
        second.green = FILTER_PIN(*(real const *)(configuration + 0x60));
        second.blue = FILTER_PIN(*(real const *)(configuration + 0x64));
        if (!skip_state)
        {
            set_filter_blending(false);
            device_state_write_cached(D3DRS_ZBIAS, 0);
        }
        g_render_pixel_shader_definition.PSAlphaInputs[0] = 0x8200000;
        g_render_pixel_shader_definition.PSAlphaOutputs[0] = 0x40;
        g_render_pixel_shader_definition.PSAlphaInputs[4] = 0x1d201d00 | (exponent > 3 ? 0x20 : 0);
        g_render_pixel_shader_definition.PSAlphaOutputs[4] = filter_output_shift(exponent, 1);
        real gain = 1.0f / (exponent > 5 ? 4.0f : exponent > 4 ? 2.0f : 1.0f);
        gain /= exponent > 0 ? 2.0f : 1.0f;
        gain /= slope / (real)(1 << exponent);
        g_render_pixel_shader_definition.PSConstant1[5] = pack_alpha(FILTER_PIN(gain * offset));
        g_render_pixel_shader_definition.PSAlphaInputs[5] = 0x1d201220;
        g_render_pixel_shader_definition.PSAlphaOutputs[5] = filter_output_shift(exponent, 4);
        g_render_pixel_shader_definition.PSConstant0[6] = pack_color4f(&first);
        long upper = FILTER_QUANTIZED_BYTE(slope * 256.0f / (real)(1 << exponent), false);
        long lower = FILTER_QUANTIZED_BYTE(slope * 0.5f, false);
        g_render_pixel_shader_definition.PSConstant1[6] = ((dword)upper << 24) | lower;
        g_render_pixel_shader_definition.PSRGBInputs[6] = 0x1341134;
        g_render_pixel_shader_definition.PSRGBOutputs[6] = 0x45;
        g_render_pixel_shader_definition.PSAlphaInputs[6] = 0x1d120c02;
        g_render_pixel_shader_definition.PSAlphaOutputs[6] = filter_output_first_shift(exponent);
        g_render_pixel_shader_definition.PSConstant0[7] = pack_color4f(&second);
        g_render_pixel_shader_definition.PSAlphaInputs[7] = 0x11141d05;
        g_render_pixel_shader_definition.PSAlphaOutputs[7] = 0xc00;
        g_render_pixel_shader_definition.PSFinalCombinerConstant0 = pack_color4f(&second);
        g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 0x114000f;
        g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0x1d041c00;
    }
    else if (mode == 2)
    {
        if (!skip_state)
        {
            set_filter_blending(false);
            device_state_write_cached(D3DRS_ZBIAS, 0);
        }
        g_render_pixel_shader_definition.PSTextureModes = 0x21;
        g_render_pixel_shader_definition.PSConstant0[4] = small ? 0x7f0000ff : 0;
        g_render_pixel_shader_definition.PSRGBInputs[4] = 0x1d201d00 | (exponent > 3 ? 0x20 : 0);
        g_render_pixel_shader_definition.PSRGBOutputs[4] = filter_output_shift(exponent, 1);
        g_render_pixel_shader_definition.PSAlphaInputs[4] = 0x18011120;
        g_render_pixel_shader_definition.PSAlphaOutputs[4] = 0xc00;
        g_render_pixel_shader_definition.PSConstant0[5] = pack_alpha(*(real const *)configuration);
        g_render_pixel_shader_definition.PSConstant1[5] = pack_alpha(*(real const *)(configuration + 4));
        g_render_pixel_shader_definition.PSRGBInputs[5] = 0x39111912;
        g_render_pixel_shader_definition.PSRGBOutputs[5] = 0xd00;
        g_render_pixel_shader_definition.PSAlphaInputs[5] = 0xd200d00 | (exponent > 6 ? 0x20 : 0);
        g_render_pixel_shader_definition.PSAlphaOutputs[5] = filter_output_shift(exponent, 4);
        long upper = FILTER_QUANTIZED_BYTE(slope * 256.0f / (real)(1 << exponent), false);
        long lower = FILTER_QUANTIZED_BYTE(slope * 0.5f, false);
        g_render_pixel_shader_definition.PSConstant1[6] = ((dword)upper << 24) | lower;
        g_render_pixel_shader_definition.PSAlphaInputs[6] = 0x1d120c02;
        g_render_pixel_shader_definition.PSAlphaOutputs[6] = filter_output_first_shift(exponent);
        g_render_pixel_shader_definition.PSAlphaInputs[7] = 0x1d0d0d20;
        g_render_pixel_shader_definition.PSAlphaOutputs[7] = 0x4d00;
        if (configuration[0x14])
        {
            if (!skip_state)
            {
                surface_select_with_viewport(3, 0, true);
                device_state_write_cached(D3DRS_COLORWRITEENABLE, 1);
                device_state_write_cached(D3DRS_ALPHABLENDENABLE, 0);
            }
            g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 0x1d;
            g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0;
        }
        else
        {
            g_render_pixel_shader_definition.PSFinalCombinerConstant0 = pack_color3f((color3f const *)(configuration + 8));
            g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 0x1d010000;
            g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0x1d00;
        }
    }
    else if (mode == 3)
    {
        if (!skip_state)
        {
            set_filter_blending(false);
            device_state_write_cached(D3DRS_ZBIAS, 0);
        }
        g_render_pixel_shader_definition.PSTextureModes = 0x8421;
        g_render_pixel_shader_definition.PSConstant0[4] = pack_color3f((color3f const *)(configuration + 4));
        g_render_pixel_shader_definition.PSConstant1[4] = pack_color3f((color3f const *)(configuration + 0x10));
        g_render_pixel_shader_definition.PSRGBInputs[4] = PS_COMBINERINPUTS(configuration[0] ? 0x19 : 0x09, 0x01, configuration[0] ? 0x1a : 0x0a, 0x02);
        g_render_pixel_shader_definition.PSRGBOutputs[4] = 0x3045;
        g_render_pixel_shader_definition.PSAlphaInputs[4] = 0x1d201d00 | (exponent > 3 ? 0x20 : 0);
        g_render_pixel_shader_definition.PSAlphaOutputs[4] = filter_output_shift(exponent, 1);
        g_render_pixel_shader_definition.PSConstant0[5] = pack_color3f((color3f const *)(configuration + 0x1c));
        g_render_pixel_shader_definition.PSRGBInputs[5] = PS_COMBINERINPUTS(0x24, 0x25, configuration[0] ? 0x1b : 0x0b, 0x01);
        g_render_pixel_shader_definition.PSRGBOutputs[5] = 0x1045;
        g_render_pixel_shader_definition.PSAlphaInputs[5] = 0x1d201d00 | (exponent > 6 ? 0x20 : 0);
        g_render_pixel_shader_definition.PSAlphaOutputs[5] = filter_output_shift(exponent, 4);
        long upper = FILTER_QUANTIZED_BYTE(slope * 256.0f / (real)(1 << exponent), false);
        long lower = FILTER_QUANTIZED_BYTE(slope * 0.5f, false);
        g_render_pixel_shader_definition.PSConstant1[6] = ((dword)upper << 24) | lower;
        g_render_pixel_shader_definition.PSRGBInputs[6] = 0x4250000;
        g_render_pixel_shader_definition.PSRGBOutputs[6] = 0xd0;
        g_render_pixel_shader_definition.PSAlphaInputs[6] = 0x1d120c02;
        g_render_pixel_shader_definition.PSAlphaOutputs[6] = filter_output_first_shift(exponent);
        g_render_pixel_shader_definition.PSAlphaInputs[7] = 0x1d2d0000;
        g_render_pixel_shader_definition.PSAlphaOutputs[7] = 0xd0;
        g_render_pixel_shader_definition.PSFinalCombinerConstant0 = pack_color3f((color3f const *)(configuration + 0x28));
        g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 0x1d010000;
        g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0x1d00;
    }
    pixel_shader_apply(&g_render_pixel_shader_definition);
    if (depth_out)
    {
        real depth = g_frame_storage.camera.far_distance * low;
        if (small) depth *= 0.00390625f;
        if (g_frame_storage.camera.near_distance >= depth)
        {
            if (!skip_state) device_state_write_cached(D3DRS_ZENABLE, 0);
            depth = g_frame_storage.camera.near_distance;
        }
        *depth_out = depth;
    }
    result = true;
    }
failure:
    return result;
}


void layered_fog_update();
// Loads the fog ranges, amounts and plane into the vertex shader, sets the device fog color and updates
// the moving fog sheets.
// @retail 0x25a10
void fog_set_shader_constants(byte const *state, point3f const *position, vector3f const *direction)
{
    real constants[24];
    real const *settings = (real const *)state;
    real dot = dot3f((vector3f const *)position, direction);
    real first_span = settings[12] - settings[11];
    real first = 1.0f / (0.0001f > first_span ? 0.0001f : first_span);
    real second_span = settings[18] - settings[17];
    real second = 1.0f / (0.0001f > second_span ? 0.0001f : second_span);
    real third = 1.0f / (0.0001f > settings[44] ? 0.0001f : settings[44]);
    real fourth = 1.0f / (0.0001f > settings[45] ? 0.0001f : settings[45]);
    constants[0] = direction->i * first;
    constants[1] = direction->j * first;
    constants[2] = direction->k * first;
    constants[3] = 0.0f - (settings[11] + dot) * first;
    constants[4] = 0.0f - settings[61] * fourth;
    constants[5] = 0.0f - settings[62] * fourth;
    constants[6] = 0.0f - settings[63] * fourth;
    constants[7] = settings[64] * fourth;
    constants[8] = direction->i * third;
    constants[9] = direction->j * third;
    constants[10] = direction->k * third;
    constants[11] = 0.0f - (settings[68] + dot) * third;
    real fade = 0.0f - settings[66] * fourth;
    constants[12] = fade < 0.0f ? 0.0f : (fade > 1.0f ? 1.0f : fade);
    constants[13] = 0.0f;
    constants[14] = settings[10];
    constants[15] = settings[43];
    constants[16] = direction->i * second;
    constants[17] = direction->j * second;
    constants[18] = direction->k * second;
    constants[19] = 0.0f - (dot + settings[17]) * second;
    constants[20] = settings[16];
    constants[21] = 0.0f;
    constants[22] = 0.0f;
    constants[23] = 0.0f;
    D3DDevice_SetVertexShaderConstant(-84, constants, 6);
    g_render_state_cache[_render_state_fog_color] = pack_color3f((color3f const *)(state + 0x1c));
    D3DDevice_SetRenderState(D3DRS_FOGCOLOR, g_render_state_cache[_render_state_fog_color]);
    layered_fog_update();
}


dword __cdecl pack_color4f(color4f const *color);


// Sets the states for fogging the view by depth, with a depth ramp or a lookup for two layers.
// @retail 0x25e50
bool __stdcall fog_layers_begin(void *context)
{
    if (g_frame_storage.second_layer_amount == 0.0f)
    {
        if (depth_ramp_set_pixel_shader((byte const *)&g_frame_storage.fog_mode, g_frame_storage.first_layer_start, g_frame_storage.first_layer_end, 1,
                false, false, false, false, &g_fullscreen_pass_depth))
            return true;
    }
    g_fullscreen_pass_depth = g_render_far_depth;
    surface_select_with_viewport((short)g_render_main_target_index, 0, true);
    texture_stage_bind_render_target(0, 3);
    sampler_state_write(0, D3DTSS_ADDRESSU, 3);
    sampler_state_write(0, D3DTSS_ADDRESSV, 3);
    sampler_state_write(0, D3DTSS_ADDRESSW, 3);
    sampler_state_write(0, D3DTSS_MAGFILTER, 1);
    sampler_state_write(0, D3DTSS_MINFILTER, 1);
    sampler_state_write(0, D3DTSS_MIPFILTER, 0);
    sampler_state_write(0, D3DTSS_MAXANISOTROPY, 0);
    sampler_state_write(0, D3DTSS_MIPMAPLODBIAS, 0);
    sampler_state_write(0, D3DTSS_MAXMIPLEVEL, 0);
    sampler_state_write(0, D3DTSS_COLORSIGN, 0);
    sampler_state_write(0, D3DTSS_ALPHAKILL, 0);
    texture_stage_bind_tag_bitmap(*(long *)(g_render_globals_definition + 0x14), 0, 2, 0.0f);
    sampler_state_write(2, D3DTSS_ADDRESSU, 3);
    sampler_state_write(2, D3DTSS_ADDRESSV, 3);
    sampler_state_write(2, D3DTSS_ADDRESSW, 3);
    sampler_state_write(2, D3DTSS_MAGFILTER, 2);
    sampler_state_write(2, D3DTSS_MINFILTER, 2);
    sampler_state_write(2, D3DTSS_MIPFILTER, 0);
    sampler_state_write(2, D3DTSS_MAXANISOTROPY, 0);
    sampler_state_write(2, D3DTSS_MIPMAPLODBIAS, 0);
    sampler_state_write(2, D3DTSS_MAXMIPLEVEL, 0);
    sampler_state_write(2, D3DTSS_COLORSIGN, 0);
    sampler_state_write(2, D3DTSS_ALPHAKILL, 0);
    g_render_state_cache[_render_state_color_write_mask] = 0x1010101; D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1010101);
    g_render_state_cache[_render_state_alpha_blend_enabled] = 1; D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 1);
    g_render_state_cache[_render_state_source_blend] = 0x8001; D3DDevice_SetRenderState(D3DRS_SRCBLEND, 0x8001);
    g_render_state_cache[_render_state_destination_blend] = 0x303; D3DDevice_SetRenderState(D3DRS_DESTBLEND, 0x303);
    g_render_state_cache[_render_state_blend_operation] = 0x8006; D3DDevice_SetRenderState(D3DRS_BLENDOP, 0x8006);
    device_state_write_cached(D3DRS_BLENDCOLOR, 0xffffff);
    g_render_state_cache[_render_state_alpha_test_enabled] = 0; D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
    g_render_state_cache[_render_state_cull_mode] = 0; D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
    g_render_state_cache[_render_state_stencil_enabled] = 0; D3DDevice_SetRenderState(D3DRS_STENCILENABLE, 0);
    g_render_state_cache[_render_state_depth_mode] = g_frame_storage.covers_sky ? 0 : 2; D3DDevice_SetRenderState(D3DRS_ZENABLE, g_render_state_cache[_render_state_depth_mode]);
#pragma inline_depth(0)
    device_state_write_cached(D3DRS_ZWRITEENABLE, 0);
    device_state_write_cached(D3DRS_ZFUNC, g_frame_storage.covers_sky ? 0x207 : 0x204);
#pragma inline_depth(255)
    g_render_state_cache[_render_state_depth_bias] = 0; D3DDevice_SetRenderState(D3DRS_ZBIAS, 0);
    byte const *settings = (byte const *)&g_frame_storage.fog_mode;
    vector3f const &first_color = *(vector3f const *)(settings + 0x1c);
    real const &second_scale = *(real const *)(settings + 0x40);
    real const &first_scale = *(real const *)(settings + 0x28);
    real const &mix = *(real const *)(settings + 0x11c);
    vector3f const &second_color = *(vector3f const *)(settings + 0x34);
    color3f const &third_color = *(color3f const *)(settings + 0x5c);
    color4f colors[3];
    colors[0].alpha = FILTER_PIN((1.0f - mix) * second_scale);
    colors[0].red = FILTER_PIN(first_color.i * first_scale);
    colors[0].green = FILTER_PIN(first_color.j * first_scale);
    colors[0].blue = FILTER_PIN(first_color.k * first_scale);
    colors[1].alpha = FILTER_PIN(first_scale * mix);
    colors[1].red = FILTER_PIN(second_color.i * second_scale);
    colors[1].green = FILTER_PIN(second_color.j * second_scale);
    colors[1].blue = FILTER_PIN(second_color.k * second_scale);
    real first_alpha = FILTER_PIN(first_scale);
    real second_alpha = FILTER_PIN(second_scale);
    colors[2].alpha = FILTER_PIN(*(real const *)(settings + 0x68));
    colors[2].red = FILTER_PIN(third_color.red);
    colors[2].green = FILTER_PIN(third_color.green);
    colors[2].blue = FILTER_PIN(third_color.blue);
    memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
    dword *fields = (dword *)&g_render_pixel_shader_definition;
    fields[0xd8 / 4] = 0x2621;
    fields[0xdc / 4] = 0x44;
    fields[0xd4 / 4] = 0x11004;
    fields[0x28 / 4] = pack_color4f(&colors[0]);
    fields[0x48 / 4] = pack_color4f(&colors[1]);
    fields[0x88 / 4] = 0x10a021a;
    fields[0xb4 / 4] = 0xcd;
    fields[0x0 / 4] = 0x111a120a;
    fields[0x68 / 4] = 0xcd;
    fields[0x2c / 4] = pack_alpha(first_alpha);
    fields[0x4c / 4] = pack_alpha(second_alpha);
    fields[0x6c / 4] = 0xcd;
    fields[0x70 / 4] = 0xcd;
    fields[0x8c / 4] = 0xc3c0d3d;
    fields[0xb8 / 4] = 0xc00;
    fields[0x4 / 4] = 0x110a121a;
    fields[0x8 / 4] = 0x3c3d0820;
    fields[0x34 / 4] = pack_color4f(&colors[2]);
    fields[0x94 / 4] = 0x3d0c1d01;
    fields[0xc0 / 4] = 0xc00;
    fields[0xc / 4] = 0x3d3c1d11;
    fields[0x74 / 4] = 0xc00;
    fields[0x20 / 4] = 0xc;
    fields[0x24 / 4] = 0x1c00;
    pixel_shader_apply(&g_render_pixel_shader_definition);
    vertex_shader_load((s_shader_cache *)g_shader_storage.binding_cache, *(long *)(*(byte **)(g_render_globals_definition + 0x5c) + 0x64), 0);
    vertex_shader_apply(g_shader_storage.binding_cache);
    return true;
}


dword __cdecl pack_color4f(color4f const *color);

// Sets the states for cutting the fog sheets by scene depth, onto the screen or saved for later.
// @retail 0x26e50
bool __stdcall fog_sheets_depth_begin(void *context)
{
    bool separate = !g_fog_sheets_draw_to_screen;
    if (!g_filter_kernel_storage.cuts_sheets_separately)
    {
        byte configuration[0x18];
        memset(configuration, 0, sizeof(configuration));
        *(real *)(configuration + 0) = g_frame_storage.minimum_sheet_amount;
        *(real *)(configuration + 4) = g_frame_storage.maximum_sheet_amount;
        *(color3f *)(configuration + 8) = g_frame_storage.sheet_color;
        configuration[0x14] = separate;
        bool filtered = depth_ramp_set_pixel_shader(configuration, g_frame_storage.bounds.lo, g_frame_storage.bounds.hi, 2,
            false, false, true, false, &g_fullscreen_pass_depth);
        if (filtered)
        {
            texture_stage_bind_render_target(1, 19);
    sampler_state_write(1, D3DTSS_ADDRESSU, 3);
    sampler_state_write(1, D3DTSS_ADDRESSV, 3);
    sampler_state_write(1, D3DTSS_ADDRESSW, 3);
    sampler_state_write(1, D3DTSS_MAGFILTER, 2);
    sampler_state_write(1, D3DTSS_MINFILTER, 2);
    sampler_state_write(1, D3DTSS_MIPFILTER, 0);
    sampler_state_write(1, D3DTSS_MAXANISOTROPY, 0);
    sampler_state_write(1, D3DTSS_MIPMAPLODBIAS, 0);
    sampler_state_write(1, D3DTSS_MAXMIPLEVEL, 0);
    sampler_state_write(1, D3DTSS_COLORSIGN, 0);
    sampler_state_write(1, D3DTSS_ALPHAKILL, 0);
            return true;
        }
    }
    g_fullscreen_pass_depth = g_render_far_depth;
    surface_select_with_viewport((short)(separate ? 3 : g_render_main_target_index), 0, false);
    texture_stage_bind_render_target(0, 3);
    sampler_state_write(0, D3DTSS_ADDRESSU, 3);
    sampler_state_write(0, D3DTSS_ADDRESSV, 3);
    sampler_state_write(0, D3DTSS_ADDRESSW, 3);
    sampler_state_write(0, D3DTSS_MAGFILTER, 1);
    sampler_state_write(0, D3DTSS_MINFILTER, 1);
    sampler_state_write(0, D3DTSS_MIPFILTER, 0);
    sampler_state_write(0, D3DTSS_MAXANISOTROPY, 0);
    sampler_state_write(0, D3DTSS_MIPMAPLODBIAS, 0);
    sampler_state_write(0, D3DTSS_MAXMIPLEVEL, 0);
    sampler_state_write(0, D3DTSS_COLORSIGN, 0);
    sampler_state_write(0, D3DTSS_ALPHAKILL, 0);
    texture_stage_bind_tag_bitmap(*(long *)(g_render_globals_definition + 0x14), 0, 2, 0.0f);
    sampler_state_write(2, D3DTSS_ADDRESSU, 3);
    sampler_state_write(2, D3DTSS_ADDRESSV, 3);
    sampler_state_write(2, D3DTSS_ADDRESSW, 3);
    sampler_state_write(2, D3DTSS_MAGFILTER, 2);
    sampler_state_write(2, D3DTSS_MINFILTER, 2);
    sampler_state_write(2, D3DTSS_MIPFILTER, 0);
    sampler_state_write(2, D3DTSS_MAXANISOTROPY, 0);
    sampler_state_write(2, D3DTSS_MIPMAPLODBIAS, 0);
    sampler_state_write(2, D3DTSS_MAXMIPLEVEL, 0);
    sampler_state_write(2, D3DTSS_COLORSIGN, 0);
    sampler_state_write(2, D3DTSS_ALPHAKILL, 0);
    texture_stage_bind_render_target(3, 19);
    sampler_state_write(3, D3DTSS_ADDRESSU, 3);
    sampler_state_write(3, D3DTSS_ADDRESSV, 3);
    sampler_state_write(3, D3DTSS_ADDRESSW, 3);
    sampler_state_write(3, D3DTSS_MAGFILTER, 2);
    sampler_state_write(3, D3DTSS_MINFILTER, 2);
    sampler_state_write(3, D3DTSS_MIPFILTER, 0);
    sampler_state_write(3, D3DTSS_MAXANISOTROPY, 0);
    sampler_state_write(3, D3DTSS_MIPMAPLODBIAS, 0);
    sampler_state_write(3, D3DTSS_MAXMIPLEVEL, 0);
    sampler_state_write(3, D3DTSS_COLORSIGN, 0);
    sampler_state_write(3, D3DTSS_ALPHAKILL, 0);
    device_state_write_cached(D3DRS_COLORWRITEENABLE, 0x1010101);
    device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
    device_state_write_cached(D3DRS_SRCBLEND, 0x8001);
#pragma inline_depth(0)
    device_state_write_cached(D3DRS_DESTBLEND, 0x303);
    device_state_write_cached(D3DRS_BLENDOP, 0x8006);
    device_state_write_cached(D3DRS_BLENDCOLOR, 0xffffff);
    device_state_write_cached(D3DRS_ALPHATESTENABLE, 0);
#pragma inline_depth(255)
    device_state_write_cached(D3DRS_CULLMODE, 0);
    device_state_write_cached(D3DRS_STENCILENABLE, 0);
    g_render_state_cache[_render_state_depth_mode] = 0;
#pragma inline_depth(0)
    D3DDevice_SetRenderState_ZEnable(0);
#pragma inline_depth(255)
    device_state_write_cached(D3DRS_ZBIAS, 0);
    color4f first, second, third;
    first.alpha = g_filter_kernel_storage.rows[1][5] < 0.0f ? 0.0f : (g_filter_kernel_storage.rows[1][5] > 1.0f ? 1.0f : g_filter_kernel_storage.rows[1][5]);
    first.red = g_filter_kernel_storage.rows[2][5] < 0.0f ? 0.0f : (g_filter_kernel_storage.rows[2][5] > 1.0f ? 1.0f : g_filter_kernel_storage.rows[2][5]);
    first.green = g_filter_kernel_storage.rows[3][5] < 0.0f ? 0.0f : (g_filter_kernel_storage.rows[3][5] > 1.0f ? 1.0f : g_filter_kernel_storage.rows[3][5]);
    first.blue = g_filter_kernel_storage.rows[4][5] < 0.0f ? 0.0f : (g_filter_kernel_storage.rows[4][5] > 1.0f ? 1.0f : g_filter_kernel_storage.rows[4][5]);
    second.alpha = g_frame_storage.minimum_sheet_amount < 0.0f ? 0.0f : (g_frame_storage.minimum_sheet_amount > 1.0f ? 1.0f : g_frame_storage.minimum_sheet_amount);
    second.red = g_frame_storage.minimum_sheet_amount < 0.0f ? 0.0f : (g_frame_storage.minimum_sheet_amount > 1.0f ? 1.0f : g_frame_storage.minimum_sheet_amount);
    second.green = g_frame_storage.minimum_sheet_amount < 0.0f ? 0.0f : (g_frame_storage.minimum_sheet_amount > 1.0f ? 1.0f : g_frame_storage.minimum_sheet_amount);
    second.blue = g_frame_storage.minimum_sheet_amount < 0.0f ? 0.0f : (g_frame_storage.minimum_sheet_amount > 1.0f ? 1.0f : g_frame_storage.minimum_sheet_amount);
    third.alpha = g_frame_storage.maximum_sheet_amount < 0.0f ? 0.0f : (g_frame_storage.maximum_sheet_amount > 1.0f ? 1.0f : g_frame_storage.maximum_sheet_amount);
    third.red = g_frame_storage.maximum_sheet_amount < 0.0f ? 0.0f : (g_frame_storage.maximum_sheet_amount > 1.0f ? 1.0f : g_frame_storage.maximum_sheet_amount);
    third.green = g_frame_storage.maximum_sheet_amount < 0.0f ? 0.0f : (g_frame_storage.maximum_sheet_amount > 1.0f ? 1.0f : g_frame_storage.maximum_sheet_amount);
    third.blue = g_frame_storage.maximum_sheet_amount < 0.0f ? 0.0f : (g_frame_storage.maximum_sheet_amount > 1.0f ? 1.0f : g_frame_storage.maximum_sheet_amount);
    memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
    dword *fields = (dword *)&g_render_pixel_shader_definition;
    fields[0xd8 / 4] = 0xa621;
    fields[0xdc / 4] = 0x44;
    fields[0xd4 / 4] = 0x11006;
    fields[0x28 / 4] = pack_color4f(&first);
    fields[0x0 / 4] = 0x1a20b120;
    fields[0x68 / 4] = 0x10c00;
    fields[0x88 / 4] = 0xa20a120;
    fields[0xb4 / 4] = 0x10c00;
    fields[0x8c / 4] = 0xb0c1b1c;
    fields[0xb8 / 4] = 0xcd;
    fields[0x8 / 4] = 0x2c2d0000;
    fields[0x70 / 4] = 0x40;
    fields[0x30 / 4] = 0xff0000;
    fields[0x50 / 4] = 0xff00;
    fields[0x90 / 4] = 0x10c020c;
    fields[0xbc / 4] = 0x3045;
    fields[0xc / 4] = 0x24251a1a;
    fields[0x74 / 4] = 0x58;
    fields[0x38 / 4] = pack_color4f(&second);
    fields[0x58 / 4] = pack_color4f(&third);
    fields[0x10 / 4] = 0x14150000;
    fields[0x78 / 4] = 0xc0;
    fields[0x98 / 4] = 0xa010a02;
    fields[0xc4 / 4] = 0xcd;
    fields[0x9c / 4] = 0x1c0c3c0d;
    fields[0xc8 / 4] = 0xc00;
    if (separate)
    {
        device_state_write_cached(D3DRS_COLORWRITEENABLE, 1);
        device_state_write_cached(D3DRS_ALPHABLENDENABLE, 0);
        fields[0x20 / 4] = 0xc;
        fields[0x24 / 4] = 0;
    }
    else
    {
        fields[0xac / 4] = pack_color3f(&g_frame_storage.sheet_color);
        fields[0x20 / 4] = 0xc010000;
        fields[0x24 / 4] = 0xc00;
    }
    pixel_shader_apply(&g_render_pixel_shader_definition);
    vertex_shader_load((s_shader_cache *)g_shader_storage.binding_cache, *(long *)(*(byte **)(g_render_globals_definition + 0x5c) + 0x64), 0);
    vertex_shader_apply(g_shader_storage.binding_cache);
    return true;
}


extern long g_render_world_view_count, g_render_view_stack_top, g_geometry_cache_missing_structure_count, g_effect_beam_queue_count;
void __stdcall view_stack_activate_frame(s_saved_frame_view const *frame);
void view_stack_pop();
void render_view_draw_scene(bool skip_effects);
void render_state_set_stencil_mode(short mode);
void render_state_set_stipple_mode(short mode);
void material_detail_update_scales();
void first_person_render_models_update();
void sky_model_build_nodes();
void lights_update_distance_fades();
void bink_playback_present_frame();
real __stdcall effect_beam_on_shader_input(long track, long type);
void first_person_geometry_reset();
void render_view_build_visibility(long object);
void screen_flash_draw();
void hud_draw_for_current_player();
class c_render_window;
void window_manager_render(long first, long second, c_render_window *window);
struct s_view_camera_fields;
void view_compute_projection_matrices(s_view_camera_fields const *view, box2f const *clip, byte *out);

// Sets the state of a view, puts its frame on the view stack and runs all the passes that draw the world and
// the player's interface. While a movie plays, only the movie is drawn.
// @retail 0x2ba10
void render_world_view(s_render_camera_viewport const *view, long cluster, long player,
    byte const *camera, bool enabled, long leaf, bool invalid, vector3f const *sky_color,
    long unknown0, long object, long object_index, byte kind, long sky_index,
    byte const *geometry, bool unknown1, long unknown2, byte const *lighting,
    long unknown3, s_speed_result const *speed)
{
    if (!camera) camera = (byte const *)view;
    g_render_view_storage.view_context.player_index = player;
    g_render_view_storage.view_context.cluster = cluster;
    g_render_view_storage.view_context.leaf = leaf;
    g_render_view_storage.view_context.invalid = invalid;
    g_render_view_storage.view_context.local_user = object;
    g_render_view_storage.view_context.object_index = object_index;
    ++*(dword *)&g_render_world_view_count; /* This form matches the original's code. */
    g_render_view_storage.view_context.kind = kind;
    g_render_view_storage.view_context.sky_index = sky_index;
    memcpy(&g_render_view_storage.view_context.mode, geometry, 0x120);
    *(byte *)&g_render_view_storage.is_interface_scene = 0; /* This form matches the original's code. */
    memcpy(&g_render_view_storage.camera.position, view, 0x74);
    view_compute_projection_matrices((s_view_camera_fields const *)&g_render_view_storage.camera.position, (box2f const *)sky_color, (byte *)&g_render_view_storage.projection.camera);
    first_person_render_models_update();
    sky_model_build_nodes();
    lights_update_distance_fades();
    s_saved_frame_view frame;
    memset(&frame, 0, sizeof(frame));
    memcpy(frame.view, camera, sizeof(frame.view));
    view_compute_projection_matrices((s_view_camera_fields const *)frame.view, (box2f const *)sky_color, frame.projection);
    frame.mode = (short)unknown0;
    frame.flag06 = unknown1;
    frame.index = (short)player;
    frame.unknown04 = (word)unknown2;
    frame.position = *(point3f const *)(geometry + 4);
    frame.scaled = enabled;
    frame.location = 2;
    memcpy(frame.records, g_render_view_storage.view_context.frame_records, sizeof(frame.records));
    frame.view_effects[0] = 1;
    memcpy(frame.view_effects + 4, speed, 24);
    *(byte const **)(frame.view_effects + 0x24) = lighting;
    frame.view_effects[0x28] = (byte)unknown3;
    long saved_index = ++g_render_view_stack_top;
    g_saved_frames_storage.frames[saved_index] = frame;
    view_stack_activate_frame(&g_saved_frames_storage.frames[saved_index]);
    material_detail_update_scales();
    if (g_movie_player_state.movie)
    {
        bink_playback_present_frame();
        view_stack_pop();
        return;
    }
    g_geometry_cache_missing_structure_count = 0;
    g_effect_beam_queue_count = 0;
    render_context_initialize((s_interface_function_context *)&g_function_context_storage.entry);
    g_function_context_storage.callback = (void *)effect_beam_on_shader_input;
    first_person_geometry_reset();
    render_view_build_visibility(object);
    render_view_draw_scene(enabled);
    render_state_set_stencil_mode(0);
    render_state_set_stipple_mode(0);
    if (g_render_view_storage.view_context.local_user != NONE) hud_draw_for_current_player();
    screen_flash_draw();
    window_manager_render(NONE, object_index, (c_render_window *)(camera + 0x30));
    view_stack_pop();
}
