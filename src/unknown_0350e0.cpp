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
// @flags /O2 /arch:SSE /Gr
#include "flags_storage.h"
#include "filter_buffer_storage.h"
#include "light_visibility_storage.h"
#include "light_definition_storage.h"
#include "light_frame_storage.h"
#include "orientations_storage.h"
#include "projection_storage.h"
#include "view_context_storage.h"
/* UNKNOWN_0350E0.CPP: format conversion and geometry helpers */

#include "unknown_11c920.h"
#include "globals.h"
#include "depth_groups_storage.h"
#include <string.h>
#include <math.h>
#include <xtl.h>
#include "crc.h"
#include "visibility_slot.h"
#include "geometry_cache.h"
#include "unknown_0494b0.h"
#include "normalize3d.h"
#include "vector_products.h"
#include "axis_rotation.h"
#include "unknown_124f90.h"
#include "unknown_033a0b.h"
#include "bit_vector.h"
#include "object_tag_definitions.h"
bool __stdcall function_c6b90(long unit_index, long name, real *value, bool *active);



matrix3x3 g_467104 = {
    { 1.0f, 0.0f, 0.0f },
    { 0.0f, 1.0f, 0.0f },
    { 0.0f, 0.0f, 1.0f }
};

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

/* rotates g_467104 about g_485618.forward and g_485618.up by 0.5*step and 0.3*step */
// @retail 0x39e50
void __stdcall function_39e50(real step)
{
    transform4x3f first, second;
    real forward_angle = step * 0.5f;
    real up_angle = step * 0.3f;
    real forward_sine = sin(forward_angle);
    real forward_cosine = cos(forward_angle);
    real up_sine = sin(up_angle);
    real up_cosine = cos(up_angle);
    rotation_from_axis(&first, &g_485618.forward, forward_sine, forward_cosine);
    rotation_from_axis(&second, &g_485618.up, up_sine, up_cosine);
    rotate_axis_vector(&first, &g_467104.forward, &g_467104.forward);
    rotate_axis_vector(&first, &g_467104.left, &g_467104.left);
    rotate_axis_vector(&first, &g_467104.up, &g_467104.up);
    rotate_axis_vector(&second, &g_467104.forward, &g_467104.forward);
    rotate_axis_vector(&second, &g_467104.left, &g_467104.left);
    rotate_axis_vector(&second, &g_467104.up, &g_467104.up);
}

struct s_frustum_1648d0;
struct s_camera_163db0;
bool function_163db0(s_camera_163db0 const *camera, long identifier, box2f const *rectangle, s_frustum_1648d0 *result);
void function_141590(transform4x3f const *in, transform4x3f *out);
real function_30bf0(vector3f *vector);

void function_36f50(byte *state);
bool function_39a80(byte *state);

struct s_motion_state_groups
{
	long count;
	byte *entries;
	long large_count;
	byte *large_entries;
};

// @retail 0x39880
inline void function_39880(s_motion_state_groups *state)
{
    long i = 0;
    if (state->large_count > 0)
    {
        long offset = 0;
        do
        {
            function_36f50(state->large_entries + offset);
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
            function_39a80(state->entries + offset);
            ++i;
            offset += 0x8c;
        } while (i < state->count);
    }
}

real g_4670e4 = 0.85f;

struct s_355e0_function
{
	long size;
	byte *data;
};

struct s_355e0_curve
{
	real period;
	long input;
	real duration;
	s_355e0_function function;
};

real function_13b390(void const *function, real input, real range);

PRIVATE __forceinline real curve_endpoint(s_355e0_function const *curve, real input)
{
	real result = function_13b390(curve, input, 0.0f);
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

// @retail 0x355e0
bool function_355e0(long tag, long index, real *first, real *second)
{
	long count = 0;
	(void)&index;
	(void)&first;
	(void)&second;
	byte *definition = *(byte **)(g_4e3b44[tag & 0xffff].bytes + 0x24);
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
				s_355e0_curve const *curve = *(s_355e0_curve **)(definition + 0x40) + entry[0];
				real duration = 1.0f;
				if (curve->duration != 0.0f) duration = curve->duration;
				s_355e0_function const *function = &curve->function;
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

struct s_4ca40_colors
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

extern s_fade_record *g_50942c;
extern long g_509420, g_509424;
extern real g_4670fc, g_467100, g_509428;

// @retail 0x398d0
inline void function_398d0(real seconds)
{
	real const *time_reference = &seconds;
	/* referenced first in the order the path without a record loads them */
	(void)g_509424;
	(void)g_4670fc;
	(void)g_509428;
	(void)g_467100;
	s_fade_record *record = g_50942c;
	if (record && record->marker == 0xdeadbeef)
	{
		g_509420 = record->state;
		g_4670fc = record->current;
		g_467100 = record->target;
		g_509424 = record->next_state;
		g_509428 = record->rate;
	}
	if (g_509424)
	switch (g_509424)
	{
	case 1:
		g_4670fc += g_509428 * *time_reference;
		if (g_4670fc >= g_467100)
		{
			g_4670fc = g_467100;
			g_509424 = 0;
		}
		g_509420 = 0;
		break;
	case 2:
		g_4670fc += g_509428 * *time_reference;
		if (g_4670fc <= 0.0f)
		{
			g_4670fc = 0.0f;
			g_509424 = 0;
			g_509420 = 1;
		}
		break;
	case 3:
		g_4670fc += g_509428 * *time_reference;
		if (g_509428 > 0.0f && g_4670fc >= g_467100)
		{
			g_4670fc = g_467100;
			g_509424 = 0;
		}
		else if (g_509428 < 0.0f && g_4670fc <= g_467100)
		{
			g_4670fc = g_467100;
			g_509424 = 0;
			if (g_467100 == 0.0f)
				g_509420 = 1;
		}
		break;
	}
	if (record)
	{
		record->state = g_509420;
		record->current = g_4670fc;
		record->target = g_467100;
		record->next_state = g_509424;
		record->rate = g_509428;
		record->marker = 0xdeadbeef;
	}
}

// @retail 0x4ca40
void function_4ca40(s_4ca40_colors const *settings, long step, color3f *light, color3f *color)
{
	(void)&step;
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

// @retail 0x4ca00
void function_4ca00(s_4ca40_colors const *settings, byte const *data, color3f *light, color3f *color)
{
	s_4ca40_colors const *const *settings_reference = &settings;
	unpack_color3f(*(dword const *)(data + 0xc), light);
	unpack_color3f(*(dword const *)(data + 8), color);
	function_4ca40(*settings_reference, (*(dword const *)data >> 13) & 7, light, color);
}

struct s_2e3f0_record
{
	long tag;
	point3f position;
	byte direction[3];
	byte amount;
	dword color;
};

dword __cdecl function_131f40(real alpha, color3f const *color);

PRIVATE inline byte placement_byte(real value)
{
	real clamped = 0.0f > value ? 0.0f : value > 255.0f ? 255.0f : value;
	return (byte)clamped;
}

// @retail 0x2e230
void function_2e230(long tag, point3f const *position, vector3f const *direction,
	color3f const *color, real alpha, real amount, real scale, s_2e3f0_record *record)
{
	(void)&color;
	(void)&alpha;
	(void)&amount;
	(void)&scale;
	byte *definition = g_4e3b44[tag & 0xffff].bytes;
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
		record->color = function_131f40(alpha, color);
	}
}

// @retail 0x2e3f0
void function_2e3f0(s_2e3f0_record const *record, long *tag, point3f *position,
	vector3f *direction, color3f *color, real *alpha, real *amount, real *scale)
{
	(void)&direction;
	(void)&alpha;
	(void)&amount;
	(void)&scale;
	byte *definition = g_4e3b44[record->tag & 0xffff].bytes;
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
			*color = *(color3f const *)((byte const *)g_4686cc + 4);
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
long g_4ba01c;
byte g_4ba020, g_4ba021;
bool g_4ba022, g_4ba023, g_4ba024;
byte g_4ba025;
real g_4ba028, g_4ba02c;

// @retail 0x2c490
void function_2c490(long mode)
{
    bool enabled;
    real value;
    switch (mode)
    {
    case 2:
        g_4670e4 = 0.3f;
        g_4ba02c = 0.5f;
        value = 0.8f;
        g_4ba01c = 3;
        enabled = false;
        g_4ba021 = true;
        break;
    case 3:
        g_4670e4 = 0.3f;
        g_4ba02c = 0.5f;
        value = 0.8f;
        g_4ba01c = 3;
        enabled = false;
        g_4ba021 = true;
        break;
    case 4:
        g_4670e4 = 0.25f;
        g_4ba02c = 0.25f;
        value = 0.7f;
        g_4ba01c = 2;
        enabled = false;
        g_4ba021 = true;
        break;
    default:
        g_4670e4 = 0.85f;
        value = 1.0f;
        enabled = true;
        g_4ba021 = false;
        g_4ba02c = 1.0f;
        g_4ba01c = 4;
        break;
    }
    g_4ba020 = enabled;
    g_4ba022 = enabled;
    g_4ba024 = enabled;
    g_4ba023 = enabled;
    g_4ba025 = enabled;
    g_4ba028 = value;
}

struct s_object;
s_object *function_badc0(long object_index, dword type_mask);

struct s_scalar_object_header
{
    byte unknown00[8];
    byte *object;
};

// @retail 0x33670
real function_33670(long index)
{
    byte *object = (byte *)function_badc0(index, NONE);
    real result = 0.0f;
    while (object)
    {
        if (!object[0xaa])
        {
            byte *current = ((s_scalar_object_header *)g_4e0300->data)[index & 0xffff].object;
            result = *(real *)(current + 0x2b0);
            result = result < 0.0f ? 0.0f : result > 1.0f ? 1.0f : result;
            break;
        }
        long parent = *(long *)(object + 0x14);
        if (parent == NONE)
            break;
        index = parent;
        object = ((s_scalar_object_header *)g_4e0300->data)[index & 0xffff].object;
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
s_transition_filter g_4b99a0;

// @retail 0x28950
void function_28950(void)
{
	memset(&g_4670cc, 0, sizeof(g_4670cc));
	memset(g_4b99b0, 0, sizeof(g_4b99b0));
}

// @retail 0x28980
void function_28980(long index)
{
	memset(&g_4b99a0, 0, sizeof(g_4b99a0));
	g_4670cc.active = true;
	g_4670cc.changed = true;
	g_4670cc.index = index;
	real now;
	if (g_510c54 && g_510c54->active)
		now = g_510c54->game_time * g_510c54->rate;
	else
		now = 0.0f;
	g_4670cc.start.value = now;
	g_4670cc.elapsed.value = 0.0f;
	g_4670cc.output.value = 0.0f;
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

/* The flag, the count and the matrices are one block: the matrices are passed by address. In retail
   (0x4c5038) they are the end of the 0x6a8 bytes 0x2b540 clears from 0x4c5018 on, which leaves room
   for 32 matrices. */
struct s_node_matrix_cache
{
	bool valid;
	long count;
	transform4x3f matrices[32];
};
extern byte g_4c5018[0x6a8];
#define g_4c5038 (*(s_node_matrix_cache *)(g_4c5018 + 0x20))
typedef char assert_node_matrix_cache_size[0x20 + sizeof(s_node_matrix_cache) == 0x6a8 ? 1 : -1];

void function_4c690(long tag, transform4x3f const *nodes);
bool __stdcall function_3ebd0(vector3f const *offset, transform4x3f const *matrices, transform4x3f *out, long count);
void function_14bc0(short index, short element, bool use_depth);
extern long g_4858b8;

// @retail 0x3ede0
void function_3ede0(void)
{
	transform4x3f matrices[255];
	if (g_4b9ee9 && g_4b9eec != NONE)
	{
		long index = NONE;
		s_cluster_tag_table *table = (s_cluster_tag_table *)g_4e0350;
		if ((short)g_4b9eec >= 0 && (short)g_4b9eec < table->count)
			index = table->entries[(short)g_4b9eec].tag;
		byte *data = 0;
		if (index != NONE) data = g_4e3b44[index & 0xffff].bytes;
		byte *definition = g_4e3b44[*(long *)(data + 4) & 0xffff].bytes;
		if (*(long *)(definition + 0x48) != g_4c5038.count)
		{
			g_4c5038.count = *(long *)(definition + 0x48);
			g_4c5038.valid = false;
			return;
		}
		if (g_4c5038.valid)
		{
			function_3ebd0(g_4687a4, g_4c5038.matrices, matrices, *(long *)(definition + 0x48));
			function_14bc0((short)g_4858b8, 0, true);
			function_4c690(*(long *)(data + 4), matrices);
		}
	}
}

// @retail 0x3ea60
void function_3ea60(void)
{
	struct
	{
		long count;
		rigid_transform_scaled orientations[255];
	} scratch;
	if (g_4b9ee9 && g_4b9eec != NONE)
	{
		long index = NONE;
		s_cluster_tag_table *table = (s_cluster_tag_table *)g_4e0350;
		if ((short)g_4b9eec >= 0 && (short)g_4b9eec < table->count)
			index = table->entries[(short)g_4b9eec].tag;
		byte *data = NULL;
		if (index != NONE)
			data = g_4e3b44[index & 0xffff].bytes;
		byte *definition = g_4e3b44[*(long *)(data + 4) & 0xffff].bytes;
		scratch.count = *(long *)(definition + 0x48);
		render_model_get_default_orientations((s_render_model_definition *)definition, scratch.orientations);
		g_4c5038.valid = true;
		g_4c5038.count = *(long *)(definition + 0x48);
		render_model_build_node_matrices(g_4687a8, g_4687b0, g_468788,
			(s_render_model_definition *)definition, g_4c5038.matrices, scratch.orientations);
	}
}

__declspec(noinline) real function_3eb70(void);

// @retail 0x3eb70
real function_3eb70(void)
{
	real result = 1.0f;
	if (g_4b9ee9 && g_4b9eec != NONE)
	{
		long index = NONE;
		s_cluster_tag_table *table = (s_cluster_tag_table *)g_4e0350;
		if ((short)g_4b9eec >= 0 && (short)g_4b9eec < table->count)
			index = table->entries[(short)g_4b9eec].tag;
		byte *data = 0;
		if (index != NONE)
			data = g_4e3b44[index & 0xffff].bytes;
		result = *(real *)(data + 0x14);
	}
	return result;
}

// @retail 0x350e0
void function_350e0(real const *a, real const *b, real *out, real x)
{
	real scale;
	real v;
	real w;

	out[0] = (a[1] - a[0]) * b[0] + a[0];
	out[1] = (a[3] - a[2]) * b[1] + a[2];

	scale = g_485ad4.hi / (g_485ad4.hi - g_485ad4.lo);
	v = (scale * x - g_485ad4.lo * scale) / x * 16777215.0f;
	if (0.0f > v)
		v = 0.0f;
	else if (v > 16777215.0f)
		v = 16777215.0f;
	out[2] = v;

	w = x / g_485ad4.hi * 16777215.0f;
	if (0.0f > w)
		w = 0.0f;
	else if (w > 16777215.0f)
		w = 16777215.0f;
	out[3] = w;
}

// @retail 0x35510
long function_35510(long format)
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

extern byte g_485a77;
extern byte g_4858bc;
void function_1be50(void);
void function_1bd50(void *state);
bool __stdcall function_16610(long tag, long stage, long wanted_pass, long variant,
    long target, bool copy);

// @retail 0x3a550
void function_3a550(void)
{
    function_1be50();
    D3DDevice_SetVertexShaderConstantFast(-65, g_48597c, 9);
    if (*(long *)(g_4858c4 + 0xe0) != NONE && *(long *)(g_4858c4 + 0xe0) != 0 &&
        *(dword *)(g_4858c4 + 0xdc) == 0x73686164)
    {
        g_485a77 = true;
        function_1bd50(0);
        function_16610(*(long *)(g_4858c4 + 0xe0), 1, NONE, 0, 13, true);
        g_485a77 = false;
    }
}

// @retail 0x35790
long function_35790(long format)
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

// @retail 0x35850
long function_35850(long format)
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

// @retail 0x4dcd0
vector3f *function_4dcd0(vector3f *out, dword packed)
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

// @retail 0x4dd70
vector3f *function_4dd70(vector3f *out, dword packed)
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

// @retail 0x4cb80
long function_4cb80(long element_index, long tag_index)
{
	long result = NONE;
	if (tag_index != NONE)
	{
		s_format_element_table *table = (s_format_element_table *)g_4e3b44[tag_index & 0xffff].bytes;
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
// @retail 0x4cbb0
long function_4cbb0(long tag_index, dword block_index)
{
	if (tag_index != NONE)
	{
		s_format_block_table *table = (s_format_block_table *)g_4e3b44[tag_index & 0xffff].bytes;
		if (block_index < table->count && (dword)(table->blocks[block_index].size >> 4) > 0)
			return 1;
	}
	return 0;
}

// @retail 0x3fd20
bool function_3fd20(plane3f const *planes, point3f const *point, real radius)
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

// @retail 0x4dc60
s_primitive_header *function_4dc60(s_primitive_definition *data, long index, bool first, long element)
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

// @retail 0x288e0
real function_288e0(real value)
{
    real change = value - g_4b99a0.previous.value;
    if (0.0f > change)
        change = 0.0f;
    g_4b99a0.delta.value = g_4b99a0.delta.value * 0.92f + change * (1.0f - 0.92f);
    real result = g_4b99a0.delta.value + g_4b99a0.previous.value;
    if (value >= 0.999f)
        return 1.0f;
    if (0.0f > result)
        result = 0.0f;
    else if (result > 1.0f)
        result = 1.0f;
    return result;
}

// @retail 0x36a40
inline real function_36a40(real mean, real spread, real minimum, real maximum)
{
    real const *mean_reference = &mean;
    real const *spread_reference = &spread;
    real const *minimum_reference = &minimum;
    dword sample = random_next(&g_4e7408->seed);
    real random = (real)sample * (1.0f / 65535.0f);
    real result = (random + random - 1.0f) * *spread_reference + *mean_reference;
    if (result < *minimum_reference)
        return *minimum_reference;
    if (result > maximum)
        result = maximum;
    return result;
}


real g_45dd38 = 1.0f / 1023.0f;
real g_45dd44 = 1.0f / 4095.0f;


color3f *unpack_color3f(dword pixel, color3f *color);
dword __cdecl pack_color3f(color3f const *color);

PRIVATE __forceinline real color_delta(real value, real lower, real upper)
{
 return value < lower ? lower : value > upper ? upper : value;
}

// @retail 0x3e4e0
void function_3e4e0(dword *current, dword const *target, real step)
{
	(void)&target;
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

struct s_4b160_entry
{
	dword unknown00[2];
	long key;
	dword unknown0c;
	real depth;
	dword unknown14;
	real distance;
	dword unknown1c[2];
};

// @retail 0x4b160
void function_4b160(long first, s_4b160_entry *entries, long mode, long last)
{
	(void)&entries;
	(void)&mode;
	long const volatile *last_reference = &last;
    long bound = *last_reference;
	volatile long begin;
	{
    long i = first;
    if (i <= bound)
    {
        begin = first + 1;
        do
        {
		for (long j = begin; j <= bound; ++j)
		{
			s_4b160_entry *previous = &entries[j - 1];
			s_4b160_entry *current = &entries[j];
			bool swap;
			switch (mode)
			{
			case 0: swap = current->distance > previous->distance; break;
			case 1: swap = previous->key < current->key; break;
			default: swap = current->depth > previous->depth; break;
			}
			if (swap)
			{
				s_4b160_entry temporary = *previous;
				*previous = *current;
				*current = temporary;
                bound = *last_reference;
			}
		}
	
            ++i;
        } while (i <= bound);
    }
    }
}

real g_509418;
real function_30bf0(vector3f *vector);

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
// @retail 0x4b3d0
void function_4b3d0(s_vector_perturbation *state)
{
	state->speed_fraction = function_36a40(state->speed_fraction, state->speed_spread * g_509418, 0.0f, 1.0f);
	real speed = (state->speed_maximum - state->speed_minimum) * state->speed_fraction + state->speed_minimum;
	vector3f_scale(&state->direction, speed, &state->velocity);
	state->first_fraction = function_36a40(state->first_fraction, state->direction_spread * g_509418, -1.0f, 1.0f);
	state->second_fraction = function_36a40(state->second_fraction, state->direction_spread * g_509418, -1.0f, 1.0f);
	state->magnitude_fraction = function_36a40(state->magnitude_fraction, state->magnitude_spread * g_509418, 0.0f, 1.0f);
	vector3f_add_scaled(&state->base_direction, &state->first_axis, state->first_fraction * state->direction_scale, &state->perturbation);
	vector3f_add_scaled(&state->perturbation, &state->second_axis, state->second_fraction * state->direction_scale, &state->perturbation);
	function_30bf0(&state->perturbation);
	vector3f_scale(&state->perturbation, state->magnitude * state->magnitude_fraction, &state->perturbation);
	vector3f_add(&state->velocity, &state->perturbation, &state->velocity);
	state->step = state->step_scale * g_509418;
}

#include "interface_draw_inputs.h"
real g_4c19b0, g_4c19b4;

// a scalar for a selector: constants, frame values and their products, the clamped luminance of the
// view's two summed colours, an object value, a fade fraction or a per-player value
// score 88 (was 89, 153): the first colour is copied and the second added to it, green first (the other five
// orders of the three `+=` score 88 to 167, the six orders of the copies 89 to 166).
// What still differs: retail adds each second component straight from memory
// (`addss xmm0, [eax + 0x38]`); ours loads both into registers first and adds
// them there. Retail also shares only the `0 > value` exit with case 16,
// where ours shares the whole upper clamp (`jmp` into case 16's compare),
// which shifts the code after it. Summing in one expression, via vector or
// struct fields, through references, with a compiler barrier, if/return or
// assignment forms of the clamp, an inline clamp and reordered cases score
// 89 to 271. Tried 2026-10-31: the sums as three plain locals in any channel order and either operand order,
// or inside the weighted expression (all 147: the second operand then is a memory operand as in retail, but the
// loads and the muls are scheduled differently); if/return, nested ?: and `1.0f < value` spellings of the clamps
// (all 89: still the jump into case 16's compare). Also tried: a struct overlay for the two colours with the sums as
// one expression, as three reals or as a field-wise copy (146 to 147: the
// sums come out in the wrong order and the clamp still shares case 16's compare).
// Round 280: plain add/copy/both channel loops 89/88/89; library copy with add loop 278;
// complete selector result with original/add/both/library-copy producers 182/183/183/287.
// Original body restored; memory adds and upper-clamp sharing remain.
// @retail 0x336f0
real function_336f0(long selector)
{
    real result;
    switch (selector)
    {
    case 0: result = 0.0f; break;
    case 2: result = 0.0f; break;
    case 13: result = 0.0f; break;
    case 38: result = 0.0f; break;
    case 16: result = 1.0f > g_485a30 ? g_485a30 : 1.0f; break;
    case 23:
        if (g_485a58)
        {
            vector3f summed;
            vector3f_add(&g_485a58->vector10, &g_485a58->vector30, &summed);
            real value = summed.i * 0.299f + summed.j * 0.587f + summed.k * 0.114f;
            result = 0.0f > value ? 0.0f : value > 1.0f ? 1.0f : value;
        }
        else
            result = 1.0f;
        break;
    case 12: result = 1.0f; break;
    case 22: result = 1.0f; break;
    case 17: result = g_485a30; break;
    case 10: result = g_485774; break;
    case 24: result = g_485774; break;
    case 3: result = g_4857f8; break;
    case 33: result = g_4857f8; break;
    case 4: result = g_485864; break;
    case 25: result = g_485864; break;
    case 18: result = g_485864 * g_485774; break;
    case 27: result = g_485864 * g_485774; break;
    case 19: result = g_485858 * g_4857f8; break;
    case 36: result = g_485858 * g_4857f8; break;
    case 20: result = (1.0f - g_485858) * g_4857f8; break;
    case 35: result = (1.0f - g_485858) * g_4857f8; break;
    case 21: result = g_485a6c; break;
    case 26: result = (1.0f - g_485864) * g_4857f8; break;
    case 28: result = g_48578c; break;
    case 29: result = g_485868; break;
    case 30: result = (1.0f - g_485868) * g_48578c; break;
    case 31: result = g_485868 * g_485774; break;
    case 32: result = g_4857a4; break;
    case 34: result = g_485858; break;
    case 37: result = function_33670(*(long *)g_485a58); break;
    case 39:
        if (g_4b9f5c != NONE && g_4b9f84 > g_4b9f80)
            result = 0.0f - (1.0f / (g_4b9f84 - g_4b9f80)) * g_4b9f80;
        else
            result = 0.0f;
        break;
    case 40:
        if (g_4b9ed8 >= 0 && g_4b9ed8 < 4)
            result = g_4e69c0[g_4b9ed8];
        else
            result = 1.0f;
        break;
    case 41: result = g_4c19b0; break;
    case 42: result = g_4c19b4; break;
    default: __assume(0);
    }
    return result;
}

struct s_slot_key
{
    byte a;
    long b, c, d, e;
};
long function_0209b0(s_slot_key *key, void const *data, long size);
void function_020b40(long value, long index);

// @retail 0x2dba0
bool function_2dba0(long tag, bool alternate, long c, long d, long e, point3f const *position, vector3f const *direction, color3f const *color, real alpha, real amount, real scale)
{
    bool result = false;
    if (g_4b9ed4 != NONE && tag != NONE && alpha > 0.0f)
    {
        byte *definition = g_4e3b44[tag & 0xffff].bytes;
        if (amount > 0.0f || !(definition[0x2a] & 1))
        {
            bool hidden = (alternate && (definition[0x28] & 8)) || (!alternate && (definition[0x28] & 4));
            if (!hidden)
            {
                vector3f delta;
                vector3d_from_points3d(&g_4b9da0, position, &delta);
                if (*(real *)(definition + 0x18) == *(real *)(definition + 0x1c) ||
                    *(real *)(definition + 0x1c) > dot3f(&delta, &g_4b9dac))
                {
                    s_slot_key key;
                    memset(&key, 0, sizeof(key));
                    key.a = alternate;
                    key.b = g_4b9ed4;
                    key.c = c;
                    key.d = d;
                    key.e = e;
                    s_2e3f0_record record;
                    function_2e230(tag, position, direction, color, alpha, amount, scale, &record);
                    long index = function_0209b0(&key, &record, sizeof(record));
                    if (index != NONE)
                    {
                        long next = NONE;
                        if (*(short *)(definition + 0x16))
                        {
                            key.c = 4;
                            next = function_0209b0(&key, &record, sizeof(record));
                        }
                        function_020b40(next, index);
                        result = true;
                    }
                }
            }
        }
    }
    return result;
}

long function_baf80(long object_index);

// @retail 0x4baf0
void function_4baf0(long object_index, real distance, byte *first, byte *second)
{
    byte *object = ((s_scalar_object_header *)g_4e0300->data)[object_index & 0xffff].object;
    bool opaque = (bool)((*(dword *)(object + 4) >> 19) & 1) | g_4ba019;
    *first = 0;
    *second = 0;
    if (opaque)
    {
        *first = 0xff;
        *second = 0xff;
        return;
    }
    s_object_definition *definition = (s_object_definition *)g_4e3b44[*(long *)object & 0xffff].bytes;
    if (definition->model.tag_index != NONE)
    {
        byte *settings = g_4e3b44[definition->model.tag_index & 0xffff].bytes + 0x28;
        long parent = function_baf80(object_index);
        if (parent != object_index)
        {
            byte *parent_data = ((s_scalar_object_header *)g_4e0300->data)[parent & 0xffff].object;
            s_object_definition *parent_definition = (s_object_definition *)g_4e3b44[*(long *)parent_data & 0xffff].bytes;
            if (parent_definition->model.tag_index != NONE)
                settings = g_4e3b44[parent_definition->model.tag_index & 0xffff].bytes + 0x28;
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
#include "unknown_124f90.h"

extern transform4x3f *g_4687d0;
void function_146de0(void);
void function_146b80(void);
int __fastcall function_142a60(transform4x3f const *a, transform4x3f const *b, transform4x3f *result);

// @retail 0x3ebd0
bool __stdcall function_3ebd0(vector3f const *offset, transform4x3f const *matrices, transform4x3f *out, long count)
{
    bool result = false;
    bool restore = g_47989c != NULL;
    if (restore)
        function_146de0();
    if (g_4b9ee9 && g_4b9eec != NONE)
    {
        s_cluster_tag_table *table = (s_cluster_tag_table *)g_4e0350;
        long index = NONE;
        if ((short)g_4b9eec >= 0 && (short)g_4b9eec < table->count)
            index = table->entries[(short)g_4b9eec].tag;
        byte *definition = NULL;
        if (index != NONE)
            definition = g_4e3b44[index & 0xffff].bytes;
        vector3f forward;
        direction_from_angles(&forward, *(real *)(definition + 0x80), 0.0f);
        matrix3x3 axes;
        axes.forward = forward;
        axes.left.i = forward.k * g_4687b0->j - forward.j * g_4687b0->k;
        axes.left.j = forward.i * g_4687b0->k - forward.k * g_4687b0->i;
        axes.left.k = forward.j * g_4687b0->i - forward.i * g_4687b0->j;
        axes.up = *g_4687b0;
        transform4x3f transform = *g_4687d0;
        transform.rotation = axes;
        transform.scale = *(real *)(definition + 0x14);
        transform.position.x = *(real *)(definition + 0x18) * g_4b9da0.x;
        transform.position.y = *(real *)(definition + 0x18) * g_4b9da0.y;
        transform.position.z = *(real *)(definition + 0x18) * g_4b9da0.z;
        for (long i = 0; i < count; ++i)
        {
            memcpy(&out[i], &matrices[i], sizeof(transform4x3f));
            vector3f_add((vector3f const *)&out[i].position, offset, (vector3f *)&out[i].position);
            function_142a60(&transform, &out[i], &out[i]);
        }
        result = true;
    }
    if (restore)
        function_146b80();
    return result;
}

// @retail 0x3d480
bool function_3d480(long object_index, long count, transform4x3f const *matrices, transform4x3f *out)
{
    byte *object = *(byte **)((byte *)g_4e0300->data + (object_index & 0xffff) * 12 + 8);
    point3f const *position = (point3f const *)(object + 0x64);
    vector3f offset;
    offset.i = g_468788->x - position->x;
    offset.j = g_468788->y - position->y;
    offset.k = g_468788->z - position->z;
    return function_3ebd0(&offset, matrices, out, count);
}

#include "unknown_11cb00.h"
struct c_entry_list;


struct s_view;
struct s_bounds3d { real x0, x1, y0, y1, z0, z1; };
typedef point3f rectangle3d_edge[2];
long function_11fa40(box3f const *rectangle, long maximum_edge_count, rectangle3d_edge edges[]);
bool function_1652e0(s_view *view, real margin, point3f const *points, long point_count,
    point3f *projected_points, short *projected_count, s_bounds3d *bounds, bool use_plane0, bool use_plane1);
struct s_320b0_box
{
    transform4x3f matrix;
    vector3f radius;
};

// @retail 0x320b0
bool function_320b0(s_320b0_box const *box)
{
    byte *context = (byte *)g_547f88.context;
    box3f bounds;
    bounds.x0 = 0.0f - box->radius.i;
    bounds.x1 = box->radius.i;
    bounds.y0 = 0.0f - box->radius.j;
    bounds.y1 = box->radius.j;
    bounds.z0 = 0.0f - box->radius.k;
    bounds.z1 = box->radius.k;
    rectangle3d_edge edges[12];
    point3f transformed[24];
    function_11fa40(&bounds, 12, edges);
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
    bool visible = function_1652e0((s_view *)(context + 4), *(real *)(context + 0x74), transformed,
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

// @retail 0x36f50
void function_36f50(byte *state)
{
    struct signed_fraction {
        static __forceinline real evaluate(s_random_globals *state) {
            real fraction = (real)random_next(&state->seed) * (1.0f / 65535.0f);
            return fraction * 2.0f - 1.0f;
        }
    };
    s_random_globals *random = g_4e7408;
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

// score 127 (was 323): clamping the squared distance and the fraction with
// PIN, which reevaluates the clamped expression, and squaring the y offset
// in place gives retail's size and its repeated loads. What still differs:
// the floating-point registers (retail keeps 0.5 in xmm3 and the y centre in
// xmm2), the y centre's stack slot, and the operand order of the mode 0
// scaling (retail loads out[0] and multiplies by parameters[24]). Clamping
// with if/else on locals, a y local inside PIN and reordered products score
// 135 to 323.
// Matched in a full build with stand-in SDK headers (was 124): index is declared first (its read of mode's home comes
// before center_y is stored, so the center_y spill shares that home as in retail); in both arms the x sign is an
// if-form, out[0] is stored, and only then the y sign is chosen (retail uses the `test ebx, ~1` flags after the out[0]
// store), the weighted arm's y sign as `!(index & ~1) ? -0.5f : 0.5f` and its out[0] sum grouped explicitly; the radius
// has no x local; and case 0 multiplies both outputs through one const reference to parameters[24] (operand order of
// the two products).
// @retail 0x34100
bool __stdcall function_34100(long mode, real const *rectangle, real const *coordinates,
    real *out, real const *parameters)
{
    long index = mode - 1;
    real center_x = (rectangle[0] + rectangle[1]) * 0.5f;
    real center_y = (rectangle[2] + rectangle[3]) * 0.5f;
    switch (mode)
    {
    case 0:
        function_350e0(rectangle, coordinates, out, parameters[0]);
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


/* the direction's component across the camera's up vector:
   (direction x up) x direction */
PRIVATE inline void direction_perpendicular_to_up(vector3f const *direction, vector3f *perpendicular)
{
    vector3f cross;
    cross.i = direction->j * g_4b9e4c.k - direction->k * g_4b9e4c.j;
    cross.j = direction->k * g_4b9e4c.i - direction->i * g_4b9e4c.k;
    cross.k = direction->i * g_4b9e4c.j - direction->j * g_4b9e4c.i;
    perpendicular->k = direction->j * cross.i - direction->i * cross.j;
    perpendicular->j = direction->i * cross.k - direction->k * cross.i;
    perpendicular->i = direction->k * cross.j - direction->j * cross.k;
}
// The y sums of cases 1 and 3 read the perpendicular's k and j before the reference's j and k. The compiler
// numbers each component where the text first reads it, and those numbers choose each product's destination
// operand and the order of the sums: retail keeps the reference in the j and k products, adds the j product
// first, keeps the perpendicular in the i product, and adds x's k product first. Case 3 builds the
// perpendicular before its offsets. Every arm assigns y, so the default arm reaches the shared result load.
/* parameter order from retail's register setup at 0x2e9e0's call (mode in EDX first, then direction, then position) */
// @retail 0x2f2d0
real function_2f2d0(point3f const *position, vector3f const *direction, long mode, real scale)
{
    real result = 0.0f;
    real y;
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
        reference = g_4b9dac;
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
        y = g_4b9e4c.k * reference.k + g_4b9e4c.j * reference.j;
        y += g_4b9e4c.i * reference.i;
        x = g_4b9e64.k * reference.k + g_4b9e64.j * reference.j;
        x += g_4b9e64.i * reference.i;
        x = 0.0f - x;
        break;
    case 3:
        direction_perpendicular_to_up(direction, &perpendicular);
        reference.i = position->x - g_4b9da0.x;
        reference.j = position->y - g_4b9da0.y;
        reference.k = position->z - g_4b9da0.z;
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
        reference.i = position->x - g_4b9da0.x;
        reference.j = position->y - g_4b9da0.y;
        reference.k = position->z - g_4b9da0.z;
        y = g_4b9e4c.k * reference.k + g_4b9e4c.j * reference.j;
        y += g_4b9e4c.i * reference.i;
        x = g_4b9e64.k * reference.k + g_4b9e64.j * reference.j;
        x += g_4b9e64.i * reference.i;
        x = 0.0f - x;
        break;
    default:
        y = 0.0f;
        break;
    }
    if (y != 0.0f)
        result = (real)(atan2(y, x) * scale * 0.31830987334251404f);
    return result;
}

extern real g_5234c8;
byte g_4c19c0, g_55e6c6;
struct s_2e9e0_curve_block { long count; byte *elements; };
struct s_2e9e0_entry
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
struct s_2e9e0_definition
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
    s_2e9e0_entry *entries;
    dword timing_flags;
    s_2e9e0_curve_block opacity_curve, tint_curve, angle_curve;
};
struct s_2e9e0_saved { long tag; point3f position; };
/* the saved records and their count: one block, the count right behind the four records */
struct s_2e9e0_saved_records
{
    s_2e9e0_saved records[4];
    dword count;
};
s_2e9e0_saved_records g_4c19c4;
real function_020d80(s_slot *slot, bool skip);
struct s_tag_data;
real function_13bb90(s_tag_data const *curve, real input, real range);
void function_13be80(s_tag_data const *curve, real input, color3f *color);
bool function_47fd0(long tag, short stage, short fallback, byte flags);
void __stdcall function_480a0(point3f const *point, real width, real height, real cosine, real sine, dword color);

PRIVATE inline real clamp_2e9e0(real value)
{
    real result = value;
    if (value < 0.0f) result = 0.0f;
    else if (value > 1.0f) result = 1.0f;
    return result;
}

real game_time_get_seconds();
void function_0222d0(D3DRENDERSTATETYPE state, dword value);

// @retail 0x2e9e0
long __stdcall function_2e9e0(byte const *context, s_2e3f0_record const *record)
{
    long tag = NONE;
    real time = game_time_get_seconds();
    point3f position;
    vector3f direction;
    color3f color;
    real alpha, amount, scale;
    function_2e3f0(record, &tag, &position, &direction, &color, &alpha, &amount, &scale);
    if (tag == NONE) return 0;
    s_2e9e0_definition const *definition = (s_2e9e0_definition const *)g_4e3b44[tag & 0xffff].bytes;
    if (definition->entry_count <= 0) return 0;
    real visibility = 1.0f;
    if (!(definition->flags & 2))
    {
        visibility = function_020d80((s_slot *)context, false);
        if (!(visibility > 0.0f)) return 0;
    }
    real context_alpha = function_020d80((s_slot *)context, true);
    color3f animated = { 1.0f, 1.0f, 1.0f };
    real attenuation = 1.0f;
    vector3f delta;
    vector3d_from_points3d(&g_4b9da0, &position, &delta);
    real forward = dot3f(&delta, &g_4b9dac);
    vector3f reflected;
    vector3f_scale(&g_4b9dac, forward, &reflected);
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
        function_163ba0(&hash, &seed, 4);
        time = ((hash >> 8) & 0xff) + ((hash & 0xff) * (1.0f / 256.0f) + time);
    }
    if (definition->opacity_curve.count > 0)
        attenuation *= function_13bb90((s_tag_data *)definition->opacity_curve.elements, time, 0.0f);
    if (attenuation > 0.0f)
    {
        real base_angle = function_2f2d0(&position, &direction,
            definition->angle_mode, definition->angle_scale);
        real camera_angle = (real)atan2((double)dot3f(&delta, &g_4b9e4c), (double)dot3f(&delta, &g_4b9e58));
        if (definition->tint_curve.count > 0)
        {
            s_tag_data *curve = (s_tag_data *)definition->tint_curve.elements;
            color3f sampled;
            function_13be80(curve, function_13b390(curve, time, 0.0f), &sampled);
            animated.red = sampled.red;
            animated.green = sampled.green;
            animated.blue = sampled.blue;
        }
        if (definition->angle_curve.count > 0)
            base_angle += function_13bb90((s_tag_data *)definition->angle_curve.elements, time, 0.0f) * 3.1415927410125732f;
        for (long i = 0; i < definition->entry_count; ++i)
        {
            s_2e9e0_entry const *entry = &definition->entries[i];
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
                    size *= clamp_2e9e0((visibility + 1.0f) * 0.5f);
                }
                if (entry->flags & 2) size *= forward;
                point3f point;
                vector3f_add_scaled((vector3f const *)&position, &reflected, entry->offset, (vector3f *)&point);
                if (!function_47fd0(definition->image_tag, 0, entry->image, 0))
                {
                    if (entry->flags & 8)
                    {
                        if (!g_4c19c0)
                        {
                            function_0222d0(D3DRS_ZENABLE, 2);
                            g_4c19c0 = true;
                        }
                    }
                    else if (g_4c19c0)
                    {
                        function_0222d0(D3DRS_ZENABLE, 0);
                        g_4c19c0 = false;
                    }
                    D3DDevice::SetVertexData2f(8, PIN(1.0f - entry->fade, 0.0f, 1.0f), 0.0f);
                    real sine = angle == 0.0f ? 0.0f : (real)sin((double)angle);
                    real cosine = angle == 0.0f ? 1.0f : (real)cos((double)angle);
                    function_480a0(&point, axis_scale.x * size, axis_scale.y * size, cosine, sine,
                        function_131f40(opacity, &selected));
                }
            }
        }
    }
    if (definition->flags & 1)
    {
        if (g_4c19c4.count < 4)
        {
            s_2e9e0_saved *saved = &g_4c19c4.records[g_4c19c4.count++];
            saved->tag = tag;
            saved->position = position;
        }
        else if (!g_55e6c6) g_55e6c6 = true;
    }
    return 0;
}



// @retail 0x48b00
bool function_48b00(point3f const *point, real radius, real *screen, real *extent)
{
    bool result = false;
    if (radius > 0.0f)
    {
        short width = (short)(g_48564e - g_48564a);
        short height = (short)(g_48564c - g_485648);
        real x = point->x, y = point->y, z = point->z;
        if (g_48568c[0] != 1.0f)
        {
            x *= g_48568c[0];
            y *= g_48568c[0];
            z *= g_48568c[0];
        }
        real vx = g_48568c[7] * z + g_48568c[4] * y + g_48568c[1] * x + g_48568c[10];
        real vy = g_48568c[8] * z + g_48568c[5] * y + g_48568c[2] * x + g_48568c[11];
        real vz = g_48568c[9] * z + g_48568c[6] * y + g_48568c[3] * x + g_48568c[12];
        real py = g_48568c[39] * vz + g_48568c[35] * vy + g_48568c[31] * vx + g_48568c[43];
        real pz = g_48568c[40] * vz + g_48568c[36] * vy + g_48568c[32] * vx + g_48568c[44];
        real pw = (real)(g_48568c[37] * vy + g_48568c[41] * vz) + g_48568c[33] * vx + g_48568c[45];
        real rx = g_48568c[30] * radius;
        real ry = g_48568c[35] * radius;
        if (pz > 0.0f)
        {
            real px = g_48568c[38] * vz + g_48568c[34] * vy + g_48568c[30] * vx + g_48568c[42];
            real inverse = 1.0f / pw;
            screen[0] = ((px * inverse + 1.0f) * width + (short)g_48564a * 2.0f - 1.0f) * 0.5f;
            screen[1] = ((1.0f - py * inverse) * height + (short)g_485648 * 2.0f - 1.0f) * 0.5f;
            real depth = pz * inverse;
            screen[2] = (depth < 1.0f ? depth : 1.0f) * 16777215.0f;
            screen[3] = pw / g_48565c * 16777215.0f;
            extent[0] = width * inverse * rx * 0.5f;
            extent[1] = height * inverse * ry * 0.5f;
            result = true;
        }
    }
    return result;
}



extern byte g_4670bc;
struct s_render_reset_state;
void function_16b10(s_render_reset_state *state);
vector3f *function_11d000(vector3f const *v, vector3f *out);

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
    double cosine = cos(angles->elevation); /* unrounded, as on retail's float unit */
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

// @retail 0x3eec0
void function_3eec0()
{
    if (g_4b9ee9 && g_4b9eec != NONE && g_4c5038.valid)
    {
        s_cluster_tag_table *table = (s_cluster_tag_table *)g_4e0350;
        long index = NONE;
        if ((short)g_4b9eec >= 0 && (short)g_4b9eec < table->count)
            index = table->entries[(short)g_4b9eec].tag;
        s_direction_list *definition = NULL;
        if (index != NONE) definition = (s_direction_list *)g_4e3b44[index & 0xffff].bytes;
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
            axes.left.i = forward.k * g_4687b0->j - forward.j * g_4687b0->k;
            axes.left.j = forward.i * g_4687b0->k - forward.k * g_4687b0->i;
            axes.left.k = forward.j * g_4687b0->i - forward.i * g_4687b0->j;
            axes.up = *g_4687b0;
            vector3f_rotate_into_axes(&axes, &local, &local);
            if (1.0f > g_4b9f58)
            {
                g_4670bc = true;
                function_16b10((s_render_reset_state *)g_485b48);
                s_object_marker marker;
                marker.matrix.position.x = local.i * 1023.875f + g_4b9da0.x;
                marker.matrix.position.y = local.j * 1023.875f + g_4b9da0.y;
                marker.matrix.position.z = local.k * 1023.875f + g_4b9da0.z;
                marker.matrix.forward.i = 0.0f - local.i;
                marker.matrix.forward.j = 0.0f - local.j;
                marker.matrix.forward.k = 0.0f - local.k;
                function_11d000(&marker.matrix.forward, &marker.matrix.up);
                function_30bf0(&marker.matrix.up);
                function_2dba0(entry->tag, false, 3, 0, i, &marker.matrix.position, &marker.matrix.forward, (color3f const *)((byte const *)g_4686cc + 4), 1.0f - g_4b9f58, 1.0f, 1.0f);
            }
        }
    }
}



extern void *g_509438;
extern real const g_45dc10;
real g_525924;
struct s_octree_output
{
    long node;
    point3f center;
};
s_octree_output g_4c5700[256];

class c_octree_radius_view_ab
{
public:
    void function_3f970(short index, plane3f const *planes, real const *bounds, point3f const *center, real radius) const;
};
extern real const g_45dc98;
real g_525930;
// Retail startup at 0x376550 and 0x3765b0 copies the two octree radii.
static bool const initialize_octree_radii =
    (g_525924 = g_45dc10, g_525930 = g_45dc98, true);

// @retail 0x3f830
void __stdcall function_3f830(byte const *tree, point3f const *center)
{
    byte *context = (byte *)g_547f88.context;
    box3f original = *(box3f *)(context + 0xf4);
    box3f bounds = original;
    real radius = g_525930;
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
    g_509438 = NULL;
    if (*(long const *)(tree + 0x20) > 0)
    {
        real scaled_radius = (real)*(long const *)(tree + 0xc) * 8.0f;
        dword scaled_bits = *(dword const *)&scaled_radius;
        real tree_radius = *(real const *)&scaled_bits * 0.5f;
        ((c_octree_radius_view_ab const *)tree)->function_3f970( 0, (plane3f *)(context + 0x10c), (real *)&bounds,
            (point3f const *)tree, tree_radius);
    }
}

// @retail 0x3f970
void c_octree_radius_view_ab::function_3f970(short index, plane3f const *planes, real const *bounds, point3f const *center, real radius) const
{
    byte const *tree = (byte const *)this;
    if (index == NONE) return;
    short const *children = (short const *)(*(byte *const *)(tree + 0x24) + index * 24);
    if (bounds[0] > center->x + radius || center->x - radius > bounds[1] ||
        bounds[2] > center->y + radius || center->y - radius > bounds[3] ||
        bounds[4] > center->z + radius || center->z - radius > bounds[5]) return;
    real delta = radius - g_525924;
    if (0.0001f > delta && delta > -0.0001f)
    {
        if (function_3fd20(planes, center, radius)) return;
        long count = (long)g_509438;
        if (count < 256)
        {
            g_4c5700[count].node = index;
            g_4c5700[count].center = *center;
            g_509438 = (void *)(count + 1);
        }
        return;
    }
    real child_radius = radius * 0.5f;
    // each child center is its own brace-initialized local: assigning one shared point3f member by member
    // schedules the stores ahead of the argument pushes, retail interleaves them
    {
        point3f child = { center->x - child_radius, center->y - child_radius, center->z - child_radius };
        ((c_octree_radius_view_ab const *)tree)->function_3f970( children[0], planes, bounds, &child, child_radius);
    }
    {
        point3f child = { center->x - child_radius, center->y - child_radius, center->z + child_radius };
        ((c_octree_radius_view_ab const *)tree)->function_3f970( children[1], planes, bounds, &child, child_radius);
    }
    {
        point3f child = { center->x - child_radius, center->y + child_radius, center->z - child_radius };
        ((c_octree_radius_view_ab const *)tree)->function_3f970( children[2], planes, bounds, &child, child_radius);
    }
    {
        point3f child = { center->x - child_radius, center->y + child_radius, center->z + child_radius };
        ((c_octree_radius_view_ab const *)tree)->function_3f970( children[3], planes, bounds, &child, child_radius);
    }
    {
        point3f child = { center->x + child_radius, center->y - child_radius, center->z - child_radius };
        ((c_octree_radius_view_ab const *)tree)->function_3f970( children[4], planes, bounds, &child, child_radius);
    }
    {
        point3f child = { center->x + child_radius, center->y - child_radius, center->z + child_radius };
        ((c_octree_radius_view_ab const *)tree)->function_3f970( children[5], planes, bounds, &child, child_radius);
    }
    {
        point3f child = { center->x + child_radius, center->y + child_radius, center->z - child_radius };
        ((c_octree_radius_view_ab const *)tree)->function_3f970( children[6], planes, bounds, &child, child_radius);
    }
    {
        point3f child = { center->x + child_radius, center->y + child_radius, center->z + child_radius };
        ((c_octree_radius_view_ab const *)tree)->function_3f970( children[7], planes, bounds, &child, child_radius);
    }
}



/* retail keeps the fraction on the x87 stack, unrounded */
PRIVATE __forceinline double random_unit_fraction(s_random_globals *random)
{
    return (real)random_next(&random->seed) * (1.0f / 65535.0f);
}

// @retail 0x39a80
bool function_39a80(byte *state)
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
            motion[6] = function_259d0(&g_4e7408->seed, __FILE__, __LINE__, *(real *)(state + 0x1c), *(real *)(state + 0x20));
            motion[0] = (real)(random_unit_fraction(g_4e7408) * *(real *)(state + 0x30));
            motion[1] = (real)(random_unit_fraction(g_4e7408) * *(real *)(state + 0x34));
            motion[2] = (real)(random_unit_fraction(g_4e7408) * *(real *)(state + 0x38));
            real length = (real)sqrt(length_sq3f((vector3f const *)motion));
            if (!(fabs(length) < 0.0001f))
                for (long component = 0; component < 3; ++component)
                    motion[component] *= 1.0f / length;
            *(real *)(entry + 0xc) = (real)(random_unit_fraction(g_4e7408) *
                (*(real *)(state + 0x28) - *(real *)(state + 0x24)) + *(real *)(state + 0x24));
            motion[7] = 0.0f;
            if (0.0001f > *(real *)(state + 8)) *(real *)(state + 8) = 1.0f;
            if (0.0001f > *(real *)(state + 0xc)) *(real *)(state + 0xc) = 1.0f;
            if (0.0001f > *(real *)(state + 0x10)) *(real *)(state + 0x10) = 1.0f;
            real sample = (real)random_unit_fraction(g_4e7408);
            *(real *)entry = (sample + sample - 1.0f) * *(real *)(state + 0x10);
            sample = (real)random_unit_fraction(g_4e7408);
            *(real *)(entry + 4) = (sample + sample - 1.0f) * *(real *)(state + 8);
            sample = (real)random_unit_fraction(g_4e7408);
            *(real *)(entry + 8) = (sample + sample - 1.0f) * *(real *)(state + 0xc);
            motion[3] = function_259d0(&g_4e7408->seed, __FILE__, __LINE__, -1.0f, 1.0f);
            motion[4] = function_259d0(&g_4e7408->seed, __FILE__, __LINE__, -1.0f, 1.0f);
            motion[5] = function_259d0(&g_4e7408->seed, __FILE__, __LINE__, -1.0f, 1.0f);
        }
        state[0x86] = true;
    }
    *(real *)(state + 0x88) = 1.0f;
    return true;
}



real magnitude3d(vector3f const *v);

// The fallback names the j and k changes (delta_j, delta_k). Written inline in every row, the j row adds the
// component as a memory operand; retail loads it into a register first and adds the clamped change, as here.
// @retail 0x3e5a0
void function_3e5a0(vector3f *current, vector3f const *target, real step)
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
        function_30bf0(&axis);
        function_x84d9e8(&first, &axis, (real)sin(angle), (real)cos(angle));
        approach_126660(&a, b - a, step);
        vector3f_scale(&first, a, current);
    }
    else
    {
        approach_126660(&current->i, target->i - current->i, step);
        real delta_j = target->j - current->j;
        approach_126660(&current->j, delta_j, step);
        real delta_k = target->k - current->k;
        approach_126660(&current->k, delta_k, step);
    }
}



extern dword g_4ba034;
struct s_cached_input
{
    dword data[5];
};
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
bool function_31590(long index, s_light_shape_ab *shape);
bool function_3e9c0(long object_index);
extern s_record_pool *g_4e030c;
void function_4a7c0(s_cached_input_list *state, s_cached_input const *inputs, long count);
long __stdcall function_4ac30(s_cached_input_list *state, s_cached_input *output, long limit, real step);
s_cached_input_list g_5234e8[4];

// The loop as matched 0x33400 writes it: a long total and counter with the index list read at `(short)i` (retail
// keeps the counter 32-bit and indexes with movsx); the clamp as `!(depth >= 0.0f)` and `&g_5234e8[view]` at both
// calls (0x33400 again); the object read through the pool expression beside the entry pointer, as matched 0x1321f0
// reads a light field again beside its pointer (it gives retail's one `lea` for the entry and the object load ahead
// of it). Each is needed (any one undone scores 2 to 118).
// @retail 0x31910
long __stdcall function_31910(s_cached_input *output)
{
    long count = 0;
    long view = g_4b9ed4 < 0 ? 0 : g_4b9ed4 > 3 ? 3 : g_4b9ed4;
    byte *list = (byte *)g_547f98;
    long total = *(short *)(list + 4);
    for (long i = 0; i < total; ++i)
    {
        long index = (*(long **)(list + 0xc))[(short)i];
        byte shape[0x7c];
        if (index != NONE && function_31590(index, (s_light_shape_ab *)shape) && count < 128)
        {
            byte *entry = g_4e030c->data + (index & 0xffff) * 0x110;
            byte *definition = g_4e3b44[*(long *)(entry + 4) & 0xffff].bytes;
            long object = *(long *)(g_4e030c->data + (index & 0xffff) * 0x110 + 0x4c);
            long parent = function_baf80(object);
            point3f position = *(point3f *)(entry + 0x18);
            real radius = *(real *)(entry + 0x24);
            s_cached_input *result = &output[count];
            result->data[1] = index;
            result->data[2] = parent;
            result->data[3] = *(dword *)(entry + 0x100);
            real depth = g_4b9e2c * position.y + g_4b9e20 * position.x + g_4b9e38 * position.z + g_4b9e44;
            if (!(depth >= 0.0f)) depth = 0.0f - depth;
            if (!(depth > 0.1f)) depth = 0.1f;
            real score = (g_4b9ed0 / depth) * radius * 2.0f;
            *(real *)&result->data[4] = score;
            long object_flag = object != NONE && g_4e0300->data[(object & 0xffff) * 12 + 3] == 2;
            ((byte *)result)[2] = (byte)object_flag;
            ((byte *)result)[0] = function_3e9c0(parent);
            ((byte *)result)[1] = (byte)((*(dword *)definition >> 5) & 1);
            ((byte *)result)[3] = (byte)((*(dword *)definition >> 20) & 1);
            ++count;
        }
    }
    function_4a7c0(&g_5234e8[view], output, count);
    return function_4ac30(&g_5234e8[view], output, 3, 0.01f);
}

// Matches when function_117dd0's source (flexible_surface.cpp, which takes g_4ba034's address) is in the
// image: retail reloads the frame count from memory, and the other sources only do the same once that
// global is address-taken (check --fast 0x4a7c0 alone: 352). The simple counted loop is unrolled by the
// compiler; written out by hand it scored 385.
// @retail 0x4a7c0
void function_4a7c0(s_cached_input_list *state, s_cached_input const *inputs, long count)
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
                entry->last_seen = g_4ba034;
                used |= 1 << j;
                break;
            }
        }
    }
    for (long k = 0; k < state->count; ++k)
    {
        if (state->count > 0 && state->entries[k].last_seen != g_4ba034)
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
            state->entries[state->count].last_seen = g_4ba034;
            state->entries[state->count].created = g_4ba034;
            state->entries[state->count].initial = *(real *)&state->entries[state->count].input.data[3];
            state->entries[state->count].elapsed = 0.0f;
            ++state->count;
            used |= 1 << n;
        }
    }
}


struct s_unknown_13bf00;
extern s_unknown_13bf00 *g_510c50;
bool function_13cb40(void);

static void swap_cached_input(s_cached_input_entry *a, s_cached_input_entry *b)
{
	s_cached_input_entry temporary = *a;
	*a = *b;
	*b = temporary;
}

// The three passes that move entries test their own bounds first, as the matched 0x4a7c0 above does (`state->count > 0 &&`):
// pass 1 `last > i`, pass 3 `last >= i`, pass 4 `i > 0`. Pass 3's repeats the loop's own test; retail shows it only by the
// loop head at +0x12d, which is not aligned because the compare that stood there was dropped (without the test: 379).
// The gate is the expanded 0x13cb40. The mix of `entry->` and `state->entries[i].` in the last two loops decides which
// values retail reads back from memory.
// @retail 0x4ac30
long __stdcall function_4ac30(s_cached_input_list *state, s_cached_input *output, long limit, real step)
{
	if (state->count > 0 && !function_13cb40())
	{
		long first = 0;
		long last = state->count - 1;
		long requested = limit;
		if (limit > state->count) limit = state->count;
		bool found = false;
		long i;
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
		if (state->count > requested)
		{
			for (i = first; last >= i; ++i)
			{
				s_cached_input_entry *entry = &state->entries[i];
				if (last >= i && ((byte *)&entry->input.data[0])[2] && entry->created == g_4ba034)
				{
					entry->initial = 0.0f;
					swap_cached_input(entry, &state->entries[last--]);
					--i;
				}
			}
		}
		function_4b160(first, (s_4b160_entry *)state->entries, 1, last);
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
		function_4b160(first, (s_4b160_entry *)state->entries, 2, last);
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


/* what one view keeps of the three layers: where each stands, how it fades and how far it has drifted */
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

/* a definition: its groups of volumes and layers, then the wind that moves them */
struct s_motion_definition
{
    s_motion_state_groups groups;
    s_vector_perturbation wind;
};

typedef char assert_motion_view_size[(sizeof(s_motion_view) == 0xb8) ? 1 : -1];
typedef char assert_motion_layers_size[(sizeof(s_motion_layers) == 0x3a8) ? 1 : -1];
typedef char assert_motion_definition_step[(offsetof(s_motion_definition, wind.step) == 0xa8) ? 1 : -1];

/* a point through a matrix's scale, axes and position (the body of 0x142570, in place in retail) */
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

/* one random step of up to `step` either way, kept in [-1, 1] */
static inline void jitter_value(real *value, real step)
{
    *value = function_36a40(*value, step, -1.0f, 1.0f);
}

// Matched (was 486): M3 lane 11 r276, the body written again from retail's listing. The old body's first differing
// row was the frame (0x60 against 0x38): it kept the phase, the velocity and both projected points in locals where
// retail stores them in the records and reads them back. What the bytes need:
// - the flags read in the order cycle, reset, scale, ahead of the camera's copy;
// - the depth stored in each branch and read back at each use, and the same in the arm without the cycle;
// - the centre set by the shared point helper and moved through the matrix in place, both screen points too;
// - the three steps in the order z, x, y, each through a pointer to its component, with 0x36a40 in place;
// - jitter_force read through one pointer to the triple, gravity taken off in the same sum as its k component;
// - the change added through a pointer to the velocity, every later use reading the record again;
// - the half angle and the fade named. The compiler ranks the i component by the count of locals declared ahead
//   of the jitter_force pointer: none or one more leaves 2 rows (that product's operands swapped), two to five match.
// On the way (rows that differ): 277, 204, 103, 72, 50, 22, 8, 2.
// @retail 0x37260
bool __stdcall function_37260(byte *state, real step, byte const *parameters)
{
    s_motion_layers *layers = (s_motion_layers *)state;
    s_motion_definition const *definition = (s_motion_definition const *)parameters;
    long view_index = g_485600;
    layers->views[view_index].time = g_4670fc;
    bool cycle = layers->flags.cycle;
    bool reset_times = layers->flags.reset_times;
    bool scale_size = layers->flags.scale_size;
    point3f previous = layers->views[view_index].camera;
    layers->views[view_index].camera = g_485618.position;
    vector3f moved;
    moved.i = layers->views[view_index].camera.x - previous.x;
    moved.j = layers->views[view_index].camera.y - previous.y;
    moved.k = layers->views[view_index].camera.z - previous.z;
    real travel = g_485618.forward.i * moved.i + g_485618.forward.j * moved.j + g_485618.forward.k * moved.k;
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
        real half_angle = g_485640 * 0.5f;
        real radius = (real)(tan(half_angle) * distance);
        point3f *position = &layers->views[view_index].positions[i];
        point3f old = *position;
        vector3f *jitter = &layers->views[view_index].jitter[i];
        point3f center;
        real_point3d_set(&center, 0.0f, 0.0f, 0.0f - distance);
        transform_point(&g_4856c0, &center, position);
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
        transform_point((transform4x3f const *)g_48568c, &advanced, &from);
        transform_point((transform4x3f const *)g_48568c, position, &to);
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

real g_50941c;

// @retail 0x36ab0
void function_36ab0(void)
{
    s_motion_material_map *map = (s_motion_material_map *)g_4e0348;
    long i = 0;
    if (map->count > 0)
    {
        do
        {
            s_motion_material_entry *entry = (s_motion_material_entry *)((byte *)map->entries + i * 0x88);
            // Keep the entry address addition separate from the index read.
            long index = *(long const volatile *)&entry->state_index;
            if (index != NONE)
                function_39880((s_motion_state_groups *)g_4e3b44[index & 0xffff].bytes);
            ++i;
        } while (i < map->count);
    }
    g_4670fc = 1.0f;
    g_467100 = 1.0f;
    g_509420 = 0;
    g_509424 = 0;
    g_509428 = 0.0f;
    g_50941c = 0.0f;
}


real function_be6d0(long object_index, long attachment_index);
bool function_bad50(long object_index, long index, point3f *out);
void function_42850(long a, long b, point3f const *position, vector3f const *first,
    vector3f const *second, real scale, real width, vector3f const *third);
void function_429a0(byte type, long a, long b, long c, point3f const *position,
    point3f const *endpoint, vector3f const *first, vector3f const *second, real opacity);
byte g_55e6c7;

struct s_attached_render_entry
{
    dword type;
    long tag;
    long marker;
    short color_index;
    byte unknown0e[10];
};

void __stdcall function_d4cf0(long object_index, short group, dword flags);
void __stdcall function_41980(short type, long object_index);

// @retail 0x41c20
void __stdcall function_41c20(short type, long object_index, long value)
{
    while (true)
    {
        byte *object = ((s_scalar_object_header *)g_4e0300->data)[object_index & 0xffff].object;
        function_d4cf0(object_index, type, (dword)value);
        function_41980(type, object_index);
        long next = *(long *)(object + 0x10);
        if (next != NONE)
            function_41c20(type, next, value);
        long sibling = *(long *)(object + 0xc);
        if (sibling == NONE)
            return;
        object_index = sibling;
    }
}

struct s_41c80_objects
{
    long unknown00;
    short count;
    short unknown06;
    short const *values;
    long const *indices;
};

struct s_41c80_state
{
    byte unknown00[0x14];
    s_41c80_objects *objects;
};

// @retail 0x41c80
void function_41c80(short type, s_41c80_state const *state)
{
    s_41c80_objects const *objects = state->objects;
    long i = 0;
    if (objects->count > 0)
    {
        do
        {
            function_41c20(type, objects->indices[(short)i], objects->values[(short)i]);
            objects = state->objects;
            ++i;
        } while (i < objects->count);
    }
}

// @retail 0x41980
void __stdcall function_41980(short type, long object_index)
{
    s_object_marker markers[65];
    color3f color;
    
    if (type == 0)
    {
        byte *object = (byte *)((s_scalar_object_header *)g_4e0300->data)[object_index & 0xffff].object;
        byte *definition = g_4e3b44[*(long *)object & 0xffff].bytes;
        long added = 0;
        for (long i = 0; i < *(long *)(definition + 0x94); ++i)
        {
            s_attached_render_entry *entry = ((s_attached_render_entry *)*(byte **)(definition + 0x98)) + i;
            if ((entry->type == 0x6c656e73 || entry->type == 0x4d475332 || entry->type == 0x7464746c) && entry->tag != NONE)
            {
                long marker = entry->marker;
                long count = function_b8d30(object_index, marker, markers, 65, false);
                real amount = function_be6d0(object_index, i);
                color = *(color3f const *)g_468710;
                if (entry->color_index)
                    function_bad50(object_index, entry->color_index, (point3f *)&color);
                for (long j = 0; j < count; ++j)
                {
                    if (entry->type == 0x6c656e73)
                    {
                        if (added < 64)
                        {
                            byte *tag = g_4e3b44[entry->tag & 0xffff].bytes;
                            real scale = 1.0f;
                            if (tag[0x28] & 0x40)
                                scale = markers[j].matrix.scale;
                            function_2dba0(entry->tag, function_3e9c0(object_index), 0, object_index & 0xffff, added, &markers[j].matrix.position, &markers[j].matrix.forward, &color, 1.0f, amount, scale);
                            ++added;
                        }
                        else
                        {
                            if (!g_55e6c7)
                                g_55e6c7 = true;
                            break;
                        }
                    }
                    else if (entry->type == 0x4d475332)
                    {
                        byte *tag = g_4e3b44[entry->tag & 0xffff].bytes;
                        real scale = 1.0f;
                        if (*(long *)(tag + 8) > 0 && (**(byte **)(tag + 12) & 0x20))
                            scale = markers[j].matrix.scale;
                        function_42850(object_index, entry->tag, &markers[j].matrix.position, &markers[j].matrix.forward,
                            &markers[j].matrix.up, scale, amount, (vector3f *)&color);
                    }
                    else if (entry->type == 0x7464746c)
                        function_429a0(0, object_index, entry->tag, NONE, &markers[j].matrix.position,
                            NULL, &markers[j].matrix.forward, &markers[j].matrix.up, 1.0f);
                }
            }
        }
    }
}

void function_30c60(dword handle, point3f *position, long *out);

PRIVATE __forceinline real object_view_distance(point3f const *position)
{
    real x = position->x - g_4b9da0.x;
    real y = position->y - g_4b9da0.y;
    real z = position->z - g_4b9da0.z;
    return (real)sqrt(z * z + y * y + x * x) * g_4b9dcc;
}

// Matched in a full build with stand-in SDK headers (was 51): the fade is read with function_c6b90 (0xc6b90,
// inlined) whose two output pointers are passed through reference-bound locals, which keeps the getter's two zero
// stores as in retail; this function is not blocked by 0xff5f0.
// Before:
// MiniMax S (11-17): no new form, no lower score (51): the frame is still 0x18 against retail's 0x1c, because
// retail's final fade inlines the getter 0xc6b90 and keeps its two dead output stores, which take a float slot at
// +0xc; that getter lives in another file, and the initial alpha and kind homes still differ.
// MiniMax R (11-16): no new form, no lower score (51): the frame is still 0x18 against retail's 0x1c, because retail's final fade inlines the getter 0xc6b90 and keeps its two dead output stores, which take a float slot at +0xc; that getter lives in another file.
// score 51 (was 51): frame 0x18 versus 0x1c. Earlier 51 (was 62), 62 (was 177).
// Retail inlines the final fade getter 0xc6b90, which
// keeps its two dead output stores (`active = false`, then `fade = 0.0f`, a float slot at +0xc); the full build drops them
// (BLOCKED-BY 0xc6b90), so every offset from 0x1c up is 4 short. Earlier first line: frame 0x18 versus 0x1c; initial
// alpha/kind and final fade scratch homes remain.
// MiniMax E (11-16): no new form, no lower score (51); only the frame differs, 0x18 against retail's 0x1c, and
// retail's two dead getter stores; reading the fade once reproduces retail's tail instructions but leaves the frame
// and measures 62, so that body was reverted.
// MiniMax S (11-14): no new form, no lower score (62): the final fade through the existing 0xc6b90 getter still
// matches retail byte for byte on the reduced image, but the full build promotes the two output locals into registers
// and drops their dead zero stores, so the plain check gives 70 and the body stands: BLOCKED-BY 0xc6b90 (its body has
// to hold the two zero stores itself for the full build to keep them).
// MiniMax S (11-14): no new form, no lower score (62): the final fade through the existing 0xc6b90 getter (property
// 0x11000088, its two outputs zeroed) matches retail byte for byte on the reduced image, but the full build promotes
// those two output locals into registers and drops their dead zero stores, so the plain check gives 70: BLOCKED-BY
// 0xc6b90 (its body has to hold the two zero stores itself for the full build to keep them).
// frame 0x18 versus 0x1c; initial alpha/kind and final fade scratch homes remain.
// MiniMax C (11-09): no new form, no lower score (177).
// r136 lane 7 (fast): final fade through existing function_c6b90 (property 0x11000088, outputs zeroed) with kind not
// volatile 207 (789 bytes, frame 0x1c), with the volatile kind 237 (807 bytes; aligned 73 -> 59, the fade inside
// `kind == 0` is still read once where retail re-reads the field per use), with alpha before kind 205, kind not
// volatile alone 242 (747 bytes), the type test without reassigning `header` 237/207.
// MiniMax R (11-06): no new form, no lower score (177).
// MiniMax D (11-06, run 49): no new form, no lower score (177); the frame is still 0x18 against retail's 0x1c, and the initial alpha and kind stores and the final fade scratch stores keep our order.
// MiniMax R (11-01): no new form, no lower score: `kind` still has to be forced into memory to hold retail's frame, and the object table still rides in ebp.
// Earlier 177 (was 177): Frame 0x18 versus 0x1c; initial alpha/kind and final fade scratch homes remain.
// Earlier 175/194: the alpha is read from function_4baf0's second output (the byte pushed
// first, at [esp+0x30]). `result` is left unassigned until a branch sets it, so it stays in dl
// (the early `= false` made it a memory byte); the object is reached through a pointer to the table
// slot (retail reloads it from the slot after the alpha store); and `(real)sqrt(..) * g_4b9dcc`
// frees the x87 temporaries before the multiply, as retail does.
// Still open: retail keeps the object table in ebp and `kind` (spilled to [esp+0x18] after the
// flag test) in memory, with a frame 4 bytes larger (a float slot at +0x1c and the opacity byte get
// dead zero stores in the final fade block); ours needs `volatile` on kind to keep it out of ebp,
// which is why this stays a near miss. Retail loads the flag byte into al and tests it with
// `shr al,2; test dl,al` (dl == 1 from `result = true`), ours folds it to `test [esi+0x10a],4`
// whatever the spelling (bool cast, `& result`, byte local, `== 1`: all 175-190). Retail also reads
// the fade at [ecx+0x2b0] straight from memory at every use of the first clamp (no local); spelled
// that way (a repeated inline helper or a pointer local) the code matches there but swaps esi/edi
// (object / table offset) and scores 186-208.
// Round 109: object_view_distance's differences are `real` locals (they were `double`, which made LTCG keep the
// stack 8-byte aligned down from 0x335e0); the x87 block is byte for byte retail's either way, only the tail's pop
// placement moved: 175 -> 177 positional, LCS-aligned 76 -> 73. Its differences as `double` parameters change
// nothing (175, alignment kept); as one expression with no locals 176.
// Round 226: table already in EBP, frame 0x18 versus 0x1c and missing final fade scratch stores remain.
// Native object/mode/both 177; alpha first with those view subsets 212 each; byte result 173 at
// 768 bytes (four-point gain below the retention bar). Original body and shared helper restored.
// DH round 270: temporal/final/both clamps as PIN value expressions 177/177/177; each with live first-fade
// field reads 204/204/204; both with those reads and reversed cases/shared position lifetime 204/204. Frame
// stays 0x18 versus 0x1c; initial alpha/kind scheduling and final fade scratch stores remain. Entire
// original body, output roles and distance helper restored.
// P266: Entry float ownership for elapsed, the first fade pair and final fade, all seven
// nonempty subsets, then all with reversed declarations: 177 each. Producers stay at
// their original observations; frame remains 0x18 versus 0x1c. All original scopes restored.
// F320: native alpha/kind, position/region and output-byte role-name subsets 177 each (seven forms);
// all names with entry-declared byte outputs 177. Frame 0x18 versus 0x1c and fade scratch homes persist;
// all executable source restored.
// Round 360: elapsed accumulation/native signed-byte kind/result-from-alpha-test subsets,
// 177/208/177/208/177/208/208; all with byte result 213. Native byte kind reaches
// 773 bytes but retains the smaller frame. Earlier counts 175/194; original body restored.
// F327: Complete byte-to-alpha conversion, elapsed product/subtraction and both
// fade-complement producers, subsets 1/2/4/3/5/6/7, then immutable complements,
// 177 each. Original complete body and distance helper restored; four-byte frame gap remains.
// DL249: Existing final property getter with real+byte/real/byte/no receiver defaults
// 176/176/176/176; guarded-first 204; both property boundaries with both/real/byte defaults
// 206/206/206. Final getter plus alpha-tested final result 168 plain, 773/773 bytes: NOT kept
// (re-tests result after the fade, as J240's 168; retail clears dl after one comiss at 0x3dace).
// Both getters on that result graph 197; ordinary kind 143, 764 bytes: NOT kept because
// length moves away from the verified retail-length body. Inherited kind qualification restored.
// J240: Pure ordinal long/dword/word 177/177/203; with final logical result 168/168/192; shared point
// 168/192. Minimal original lookups plus only the logical result 168 (retail length 773) NOT kept:
// `result = result && !(alpha <= 0.0f)` re-tests result, which retail does not (0x3dace: one comiss,
// then xor dl, dl). Body restored at 177; frame and fade scratch homes remain.
// F339: Existing shared scalar-clamp producers for temporal/guarded-first/final
// fades, seven subsets, then the final producer consumed directly:
// 177/177/177/177/177/177/177/177. Original body and shared helper restored; the four-byte frame
// gap and initial/final scratch scheduling remain.
// Lane 16 r80 (fast unless marked plain): kind without volatile 242 (747 bytes); alpha declared ahead of kind 178;
// the final fade through existing 0xc6b90 (property 0x11000088) 176 plain; that with kind not volatile 242;
// with the getter's outputs zeroed (`real fade = 0.0f; bool active = false;`, retail's two dead stores and frame
// 0x1c) and kind not volatile 231 (758 bytes: kind takes EBP, the table is not cached). Diagnostic, NOT kept
// (re-tests result): that graph with `result = !(alpha <= 0.0f) && result;` 113 (775 bytes, first +0x58: entry,
// both cases and frame are retail's; left the folded `test [esi+0x10a],4` and the first fade), `result &= alpha >
// 0.0f` 116; on it the flag as word/dword/byte-cast/no bool cast/`!= 0` 113 each, the first fade read per use
// 144, kind as signed char 220. On the if-form graph: `!(alpha > 0.0f)`, `0.0f >= alpha`, a ternary, the getter's
// return tested, the header unnamed, result initialised false 231 each; kind as signed char 211 (773 bytes),
// short 226, declared after alpha 233. Body restored.
// DL257: Complete failure outcome in bool/byte/short/long, branch-set 167/167/210/208; entry-
// default 213/213/219/217. NOT kept: 167 reaches 773 bytes by an inverted failure carrier with
// recursive neg/sbb/inc and a final test/sete; retail copies and returns its positive byte
// directly. The other forms regress. Original complete body and positive result restored; frame
// and fade scratch homes remain.
// F370: Complete temporal lower/upper/interior result producer, with object/alpha/
// final outcome subsets 0/1/2/3/4/5/6/7: 176/218/176/218/176/218/176/218.
// NOT kept: one-point leads are below the bar and leave frame 0x18 versus 0x1c;
// all original positive result paths, local qualifier and full body restored.
// Y568: Existing two-use distance helper with native point-reference/value inputs and
// real/double/output-reference results: 177/177/185/177/177/177/185/177. NOT kept:
// no contract matches; original helper, both callers and complete body restored.
// Frame 0x18 versus 0x1c and fade scratch stores remain.
// P319: Existing distance producer through native/shared-difference magnitude, point
// distance and squared-length graphs: forced 177/236/236/177; ordinary inline
// 234/310/310/234. NOT kept: no gain; point snapshots grow the frame, ordinary
// expansion loses native arithmetic. Original distance helper and whole body restored.
// DH343: Positive signed-char/short/long/dword carrier, branch-defined then entry-default:
// 173/176/173/173/173/176/173/173. NOT kept: gains one/four are below the gate; original bool
// result and body restored. Frame 0x18 versus 0x1c and fade scratch homes remain.
// J252: Existing position/opacity/recursive inline contracts and own cdecl: 224/177/177/224/224/177/224/176.
// NOT kept: no qualifying native-frame gain or byte equality; original full graph restored.
// AC542: Final raw kind captured before alpha output in signed-char/short/long/dword
// 177/175/176/176; property equality in bool/byte/short/long 168/168/168/170.
// NOT kept: one-use output temporaries are unmatched; the equality forms materialize and
// re-test a Boolean before publication. Original result/body and frame 0x18/0x1c remain.
// AC544: Entry declarations for alpha, existing qualified kind and paired query bytes,
// seven subsets then reversed complete declarations: 177/177/177/177/177/177/177/177. NOT kept: no
// native frame repair or match; original producers, scopes, qualifiers and whole body restored.
// DH366: Original-site first raw/clamped fade equality, accepted/rejected bool/byte/short/long outcomes:
// 177/177/177/177/177/177/177/177. NOT kept: no byte match or qualifying native repair; original complete
// body restored.
// DH373: Lazy parent-presence/absence outcomes at their original recursive admission,
// bool/byte/short/long: eight at 177. NOT kept: no native frame repair or equality; original
// positive recursive result and full body restored. Initial/final fade scratch homes remain.
// AC546: Original-site case-zero kind admission/rejection outcomes in bool/byte/short/long:
// eight at 177. NOT kept: one-use outcomes do not match or repair the frame; original
// predicate, qualified kind observations, positive result and complete body restored.
// DH366: Original-site first raw/clamped fade equality, accepted/rejected bool/byte/short/long outcomes:
// 177/177/177/177/177/177/177/177. NOT kept: no byte match or qualifying native repair; original complete
// body restored.
// B453: Common opacity query after the two genuine position producers, short/long category and both
// complete admission/position arm orders: 311/322/310/299/312/323/311/300. NOT kept: no byte match;
// original complete body restored. Native frame and initial/final fade scratch homes remain.
// Y602: Standard min/max temporal/first/final clamp subsets and immutable consumers:
// 155/252/258/289/283/288/322/322.
// NOT kept: 155 restores frame 0x1c by adding two out-of-line clamp calls absent from retail; no native-
// shape keeper; original complete body and helpers restored.
// F397: Branch-owned first/opacity bytes and shared native position, seven subsets,
// then query-entry region output: 177/177/177/177/177/177/177/177. NOT kept: all tie;
// original output scopes and body restored. Native frame/fade scratch homes remain.
// R221 (lane 3): final fade through existing function_c6b90(index, 0x11000088, &fade, &active) after `real fade = 0.0f;
// bool active = false;` plain 176 (765): the full build drops both zero stores and keeps frame 0x18 (the one-file harness
// keeps them: 159, frame 0x1c). Harness: that with kind not volatile 231; first fade read per use 179; alpha before
// kind 160; the 0x10a flag through a word bit-field view 176 (retail's mov al/shr al,2/test dl,al), with the getter 166.
// Round 64 (lane 15, fast): temporal clamp as two separate ifs 177; `result` left true and `if (alpha <= 0.0f) result =
// false;` after the clamp 198 (743 bytes), with two ifs 198; `result = false` in the lower arm and the test only in
// the interior arm 178; the final fade read through `header->object` without reassigning `object` 177. Retail threads
// the alpha test into each clamp arm and keeps the final getter's two zero stores (frame 0x1c).
// Lane 5 r164 (plain unless marked): the final fade through 0xc6b90 after zeroed outputs is 176 plain but 159 fast because
// the reduced image leaves weapons.cpp out: with 0xff5f0 (the getter's default-path callee) in the image, even with its body
// reduced to `return false;`, both zero stores go and the frame stays 0x18, so the getter's own body decides it
// (BLOCKED-BY 0xc6b90, unmatched). That with kind not volatile 242 (fast 231). The 0x10a flag through a file-scope word
// bit-field view (the idiom of the unit and biped files) 176: retail's `mov al; shr al,2; test dl,al` exactly; with the first
// fade read at each use through a re-fetched object pointer (`PIN(field, 0, 1) == field`, then `alpha *= 1 - field`) 172 (775
// bytes; flag test through first fade is retail's sequence, only the shared false block sits elsewhere); on 172: the getter
// route 173 fast (171 without weapons.cpp), the alpha test false-arm first 172 (false block moves inline), one false arm for
// both tests 172 (same code), kind not volatile 230, case 0 reading the field directly 170 (byte compares, a mixed read).
// The per-use first fade without the view 185. On 170: the later kind test reading the field 173, alpha declared ahead of
// kind 211, case 2 through header->object 178, the getter route 171; `if (alpha <= 0.0f) result = false; else` 152 (151 on
// 172; NaN goes the other way from retail's jbe, so not retail's test; alone 183); `result = false` initialised with the
// else arms gone 200. Kept, 62: the 10a bit through the existing s_object_flags_10a (now in globals.h), the first fade read
// at each use (main's named fade/clamped on the kept body 147), `result = alpha > 0.0f; if (result && kind == 0)` (172 at
// 773 bytes with kind still volatile), and kind no longer volatile (230 on 172 before the result form). Without the view
// 175. The getter route on 62, `active` cleared first: fast MATCH, plain 70 (build/r164/0x3d7f0-getter-fastmatch.patch in
// the m3-lane5 worktree); the weapon getter's tail as `*active = *value > 0.0f` still 70.
// Lane 12 r102: kind not volatile, the final fade through the existing function_c6b90(index, 0x11000088, &fade,
// &active) after `real fade = 0.0f; bool active = false;`, `if (alpha <= 0.0f) result = false;` and the first fade
// read at each use through an object local: fast 139 at 773 bytes with retail's skeleton (frame 0x1c, kind spilled at
// entry, table in EBP, both zero stores), plain 238 (751 bytes: no zero stores, kind in EBP). A fast check listing
// 0xff5f0 as well (its source joins the image) also gives 238: the zero stores survive only while the getter's
// default-arm callee 0xff5f0 is outside the image. Retail links 0xff5f0 too and keeps them, so the lead is our
// unmatched 0xc6b90 (inlined here) and 0xff5f0 bodies: BLOCKED-BY 0xc6b90, 0xff5f0. Same graph with a pointer
// local to the field fast 155; with kind volatile plain 190; with kind as signed char plain 209 (object index in EBP);
// main body with the first fade read per use through the object local plain 185 (773 bytes).
// M3 lane 10 r104 (diagnostics only, all restored): the getter route (`bool active = false; real fade = 0.0f;` then
// function_c6b90(index, 0x11000088, &fade, &active)) with another lane's matched 0xc6b90 body applied (not on main) plain
// 70 (762 B, frame still 0x18); with 0xff5f0's tail as `*active = *value > 0.0f` as well 70. Fast bisection of the getter
// route on main: alone MATCH; with 0xd1210 or 0xd1410 in the image MATCH; with 0xff5f0 in the image 70; with 0xff5f0 also
// storing its `value` pointer in a scratch global 64 (768 B: the fade zero store returns). So the full build drops both
// zero stores because link-time code generation proves 0xff5f0 keeps its two output pointers to itself; retail's build
// did not. Retail's 0xff5f0 only stores through them at its tail, and src/weapons.cpp was link-time compiled in retail
// (50 of its 89 functions take register arguments), so the cause is still open: BLOCKED-BY 0xff5f0. Every other
// difference here is the frame offset, so no form inside this body was left to try.
// P489: Complete positive/default/failure-first/nested initial result regions, original then native branch-
// produced temporal clamp results: 230/201/232/62/231/203/233/62. NOT kept: No exact native result/frame
// repair; tested-result alternatives are equality-only. Original positive Boolean graph, ordinary kind, all
// per-use fade observations, distance helper, recursion and full body restored. The missing native final-query
// scratch remains.
// P489 continued: Native final query outputs through scalar value initialization, real/byte/paired
// memset, paired fill/fill-n/uninitialized-fill/uninitialized-fill-n: 70/70/70/70/70/70/70/70.
// NOT kept: no full-context native scratch/frame equality. Original direct final field
// clamp, positive result, recursive/query inputs, helpers and complete body restored.
// P508: Actual final getter fade/active outputs at entry, across recursion and after recursion,
// with original-site zero defaults, eight ownership/order forms: 70/70/70/70/70/70/70/70.
// NOT kept: no native scratch/frame equality with the default provider present; original complete body restored.
// M3 lane 12 r126 (fast, diagnostics only): the getter route (`real fade = 0.0f; bool active = false;` then
// function_c6b90(object_index, 0x11000088, &fade, &active)) re-measured 2 on the reduced image (only the two zero stores
// in the other order) and 70 with 0xff5f0 in the image. Retail's 0xff5f0 stores through its two output pointers only at
// its two found tails and passes neither to a call, and it is on no call cycle with this function or 0xc6b90 (its
// callees 0x102070, 0x10cf50, 0x162b10, 0x162b70 and 0x242140 reach neither), so its code comes ahead of this function's
// in the link either way; a dead call from 0xff5f0's default arm back into this function (a cycle) stops 0xc6b90
// inlining here at all (219). Retail keeps `active` in the dead object-index argument slot ([esp + 0x20] after the
// pops) and the fade at +0xc. No form inside this body changes more than those two stores. BLOCKED-BY 0xff5f0.
// New forms on this body, both worse: the first fade's range test as `field >= 0.0f && field <= 1.0f` 155 (724 bytes);
// the shadow-mode switch as `if (mode == 0) ... else if (mode == 2) ...` 115 (766 bytes).
// M3 lane 13 r97 (fast with 0xff5f0 and 0xc6b90 in the image; plain where marked): the getter route (`bool active = false;
// real fade = 0.0f;` then function_c6b90(object_index, 0x11000088, &fade, &active)) re-measured 70; on it, the alpha
// update under `if (function_c6b90(...))` 70; both outputs declared at function scope, after `alpha` or after `result`,
// 70/70; `real fade` first with `if (!(alpha > 0.0f))` 70. Kept: the final fade clamp through the file's PIN macro
// (`alpha *= 1.0f - PIN(field, 0.0f, 1.0f)`), 51 plain at retail's 773 bytes (0x33400 stays matched, 0x32350 stays
// 445). The differing-line count is unchanged (51): the field read at each use of the macro fills the 11 bytes that
// retail's two dead getter stores take, so the remaining difference is still the frame and those stores. On the 51
// body: the temporal clamp as PIN 92; PIN reading `header->object` with no object reassignment 51 (same code); PIN
// through the header table at each use 52 (774 B); `alpha = (1.0f - PIN(...)) * alpha` 51 (same code).
// MiniMax E (11-15): no new form, no lower score (62): the last difference is blocked by 0xc6b90, whose body lives in src/unit_object_type.cpp, a file this lane may not edit.
// M3 lane 1 r109 (fast with 0xff5f0 and 0xc6b90 in the image, = plain for this graph; 0xc6b90 is now matched on main): the
// getter route (`real fade = 0.0f; bool active = false;` then function_c6b90(object_index, 0x11000088, &fade, &active),
// `alpha *= 1.0f - fade`) re-measured 70 (762 B, both zero stores dropped, frame 0x18); on it, fade left uninitialised 70;
// the object re-fetch kept ahead of the getter 70. Diagnostics in 0xff5f0 (ours, restored): its tail as c6b90's
// single exit (`if (found) { clamp; stores } return found;`) 70 (0xff5f0 389 -> 430); its two stores under `if (value)` /
// `if (active)` 70 (0xff5f0 408). Neither a null test nor a single exit makes LTCG treat 0xff5f0's output pointers as
// escaping, so the stores still go: BLOCKED-BY 0xff5f0 (retail's 0xff5f0 passes neither pointer to a call: its five callees
// take only the weapon and an index).
// P557: Native final getter output lexical identities in four fade/active name pairs, both declaration
// orders: 70/70/70/70/70/70/70/70. NOT kept: no native scratch/frame equality with the default provider
// present; original direct fade clamp and full body restored.
// P559: Actual paired final-query output record, fade/active orders with aggregate/field/value/memset
// defaults: 70/70/70/70/70/70/70/70. NOT kept: unmatched grouped outputs; no native final-query scratch/frame
// equality; original direct fade and complete body restored.
// P561: Initial query byte outputs owned by each switch case, paired/either output,
// case-entry/call-site declarations and both pair orders: eight 51 at 773/773 bytes.
// NOT kept: no native frame word or final scratch recovery; original common
// byte outputs, final direct fade path and complete executable body restored.
// Stored point by byte-range copy, coordinate stores, setter or coordinate
// aggregate, then each with the region output scoped to its query:
// 51/205/205/205/51/205/205/205. NOT kept: the range copies tie; coordinate forms
// use SSE differences and grow the frame to 0x20. Final fade scratch remains.
// Round 615: frame 0x18 versus 0x1c; the final getter output stores are still absent.
// Position memcpy 51; direct position distance 221; opacity conversion after switch 262;
// named transmission 51; fade set in branches 51; header byte member 51;
// region scope limited to query 51; special result before alpha store 51.
// MiniMax R (11-17): no new form, no lower score (51): only the frame differs, 0x18 against retail's 0x1c, because retail's final fade keeps two dead stores (a byte 0 in the object index argument home and a float 0.0f in an extra frame slot) that this build eliminates; the fade block itself reproduces retail's sequence exactly when the fade value is named and clamped by hand, and the getter route that would keep them (function_c6b90 with zeroed outputs) is BLOCKED-BY 0xff5f0 in src/weapons.cpp.
// MiniMax A (11-18): no new form, no lower score (51); only the frame differs (0x18 against retail's 0x1c) and the two dead
// stores retail keeps (a byte 0 in the object index argument home and a float 0.0f in the extra frame slot); the getter route
// that would keep them is BLOCKED-BY 0xff5f0 in src/weapons.cpp, so the fade stays read at each use.
// @retail 0x3d7f0
bool __stdcall function_3d7f0(long object_index, real *out_alpha, bool *out_special)
{
    bool result;
    s_scalar_object_header *header = &((s_scalar_object_header *)g_4e0300->data)[object_index & 0xffff];
    byte **object_slot = &header->object;
    byte *object = *object_slot;
    s_object_definition *definition = (s_object_definition *)g_4e3b44[*(long *)object & 0xffff].bytes;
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
                function_30c60(object_index, &position, &region);
                function_4baf0(object_index, object_view_distance(&position), &first_output, &opacity);
                alpha = opacity * 0.003921568859368563f;
            }
            break;
        case 2:
        {
            point3f position = *(point3f *)(*object_slot + 0x30);
            function_4baf0(object_index, object_view_distance(&position), &first_output, &opacity);
            alpha = opacity * 0.003921568859368563f;
            break;
        }
        }
    }
    result = alpha > 0.0f;
    if (result && kind == 0)
    {
        if (TEST_FIELD_BIT(((s_object_flags_10a *)object)->bit2))
        {
            real elapsed = (g_510c54->game_time - *(long *)(object + 0xbc)) * g_510c54->rate - 2.0f;
            alpha = 1.0f - elapsed;
            if (alpha < 0.0f) alpha = 0.0f;
            else if (alpha > 1.0f) alpha = 1.0f;
            result = alpha > 0.0f;
        }
        // the fade is read from the object at each use, as retail does
        if (PIN(*(real *)(((s_scalar_object_header *)g_4e0300->data)[object_index & 0xffff].object + 0x2b0), 0.0f, 1.0f) ==
            *(real *)(((s_scalar_object_header *)g_4e0300->data)[object_index & 0xffff].object + 0x2b0))
            alpha *= 1.0f - *(real *)(((s_scalar_object_header *)g_4e0300->data)[object_index & 0xffff].object + 0x2b0);
    }
    if (!result && *(long *)(object + 0x14) != NONE)
        result = function_3d7f0(function_baf80(object_index), &alpha, out_special);
    header = &((s_scalar_object_header *)g_4e0300->data)[object_index & 0xffff];
    if ((1 << ((byte *)header)[3]) & 3)
    {
        bool active = false;
        real fade = 0.0f;
        real *fade_target = &fade;
        real *const &kept_fade = fade_target;
        bool *active_out = &active;
        bool *const &kept_active = active_out;
        function_c6b90(object_index, 0x11000088, kept_fade, kept_active);
        alpha *= 1.0f - fade;
        if (alpha <= 0.0f)
            result = false;
    }
    *out_alpha = alpha;
    *out_special = kind == 12;
    return result;
}

s_cached_input_list g_5246f8[4];

// @retail 0x33400
long function_33400(byte const *list, s_cached_input *output, long mode)
{
    long selected = 0;
    long view = g_4b9ed4 < 0 ? 0 : g_4b9ed4 > 3 ? 3 : g_4b9ed4;
    long count = *(short const *)(list + 4);
    for (long i = 0; i < count; ++i)
    {
        long object_index = (*(long const **)(list + 0xc))[(short)i];
        word flags = (*(word const **)(list + 8))[(short)i];
        if (mode == 0 || (mode == 1 && (flags & 0x4000)) || (mode == 2 && (flags & 0x8000)))
        {
            real alpha;
            bool special;
            if (function_3d7f0(object_index, &alpha, &special) && selected < 32)
            {
                byte *object = ((s_scalar_object_header *)g_4e0300->data)[object_index & 0xffff].object;
                point3f position = *(point3f *)(object + 0x30);
                real radius = *(real *)(object + 0x3c);
                s_cached_input *entry = &output[selected];
                entry->data[1] = object_index;
                entry->data[2] = object_index;
                *(real *)&entry->data[3] = alpha;
                real depth = g_4b9e2c * position.y + g_4b9e20 * position.x + g_4b9e38 * position.z + g_4b9e44;
                if (!(depth >= 0.0f)) depth = 0.0f - depth;
                if (!(depth > 0.1f)) depth = 0.1f;
                *(real *)&entry->data[4] = (g_4b9ed0 / depth) * radius * 2.0f;
                ((byte *)entry)[0] = function_3e9c0(object_index);
                ((byte *)entry)[2] = 0;
                ((byte *)entry)[1] = 0;
                ++selected;
            }
        }
    }
    function_4a7c0(&g_5246f8[view], output, selected);
    return function_4ac30(&g_5246f8[view], output, 4, 0.005f);
}

struct s_sort_record;
/* an entry of the scenario's tag reference block at +0x37c, indexed by a placement record's first byte */
struct s_placement_tag_reference
{
    dword group_tag;
    long tag_index;
};
typedef bool (__stdcall *t_41640_fill)(long, void *, long, long, long, void *, s_sort_record *);
typedef void (__stdcall *t_41640_draw)(long, long, long, long, long, dword, byte *);
bool __stdcall function_4de20(long, long, long, long, long, long, s_sort_record *);
bool __stdcall function_4dfa0(long, long, long, long, long, long, s_sort_record *);
bool __stdcall function_4e0d0(long, long, long, long, long, long, s_sort_record *);
void __stdcall function_4e260(long, long, long, long, long, dword, byte *);
void __stdcall function_4ebd0(long, long, long, long, long, dword, byte *);
void __stdcall function_4ede0(long, long, long, long, long, dword, byte *);
void __stdcall function_4efa0(long, long, long, long, long, dword, byte *);

// The draw callback of the sixth placement type, defined beside its twin function_4efa0 with the
// other draw callbacks: the two bodies are identical, so the linker folds them into one address;
// retail's table setup still treats them as two different addresses (both are stored as immediates).
void __stdcall draw_placement_type_5(long tag, long context, long first, long second,
    long third, dword handle, byte *material);

void function_40e30(short group, long tag, real distance, long level, long kind,
    dword and_mask, dword or_mask, t_41640_fill fill, dword value, void *context);
point3f *function_3f220(dword a, dword b, dword c, point3f *out);
struct s_frustum_set_view;
bool function_165010(s_frustum_set_view const *set, long section_index,
    point3f const *center, real radius, bool *contained);
real distance3d(point3f const *a, point3f const *b);
real g_525980[3];
struct s_1321f0;
bool function_1321f0(long index, s_1321f0 const *data);

// The stack homes of `table` and `definitions` follow the callbacks: the back end gives the loop's
// values the numbers freed by the callback addresses that are used once, so where the sixth draw
// callback is defined decides the two homes (defined in this file instead of beside its twin, the
// two homes change places: 4 differences at +0x6b).
// @retail 0x41640
void function_41640(void)
{
    t_41640_fill fill[6] = { (t_41640_fill)function_4de20, (t_41640_fill)function_4dfa0,
        (t_41640_fill)function_4dfa0, (t_41640_fill)function_4e0d0,
        (t_41640_fill)function_4e0d0, (t_41640_fill)function_4e0d0 };
    t_41640_draw draw[6] = { function_4e260, function_4ebd0, function_4ebd0,
        function_4ede0, function_4efa0, draw_placement_type_5 };
    byte *table = placement_table_get();
    if (!g_4ba025) return;
    byte *definitions = (byte *)g_4e0350;
    union
    {
        dword value;
        struct { dword view : 8; dword record : 22; dword distance : 2; } fields;
    } handle;
    for (long view = 0; view < (long)g_509438; ++view)
    {
        s_octree_output *node = &g_4c5700[view];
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
                || *(short *)(record + 0xa) <= 0 || !function_12de70(block, 3)) continue;
            s_placement_tag_reference const *reference =
                &(*(s_placement_tag_reference **)(definitions + 0x37c))[(signed char)record[0]];
            if (reference->tag_index == NONE) continue;
            long part_index = record[1];
            byte *definition = g_4e3b44[reference->tag_index & 0xffff].bytes;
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
            point3f position = *function_3f220(packed & 0x3ff, (packed >> 10) & 0x3ff, packed >> 20, &decoded);
            real radius = record[3] * 0.0313725508749485f;
            position.x = node->center.x - 4.0f + position.x;
            position.y = node->center.y - 4.0f + position.y;
            position.z = node->center.z - 4.0f + position.z;
            short section = *(short *)(record + 4);
            if (section == NONE || !function_1321f0(section, (s_1321f0 const *)&g_547f88)) continue;
            long frustum = ((signed char *)g_547f88.indices)[section];
            bool contained = false;
            if (function_165010((s_frustum_set_view *)g_547f88.context, frustum,
                    &position, radius, &contained))
            {
                long distance_class = entry[9];
                if (g_525980[distance_class] > distance3d(&g_4b9da0, &position) - radius)
                {
                    handle.fields.record = *(long *)(range + 0x14) + i;
                    handle.fields.distance = distance_class;
                    function_40e30(0, material, 10000.0f, 0, NONE, NONE, 0,
                        fill[part[4]], (dword)draw[part[4]], (void *)handle.value);
                }
            }
        }
    }
}

void function_0497a0(s_view_source *source, s_view_result *result, s_view_camera *camera,
    s_view_flags *flags, vector3f const *first, vector3f const *second, real scale,
    long *mode, vector4f *old_first, vector4f *old_second);
bool function_1650a0(s_view const *view, point3f const *point, s_bounds3d *bounds, real radius);
struct short_rect { short v0, v1, v2, v3; };
struct short_rect_pair { short_rect a, b; };
struct s_unknown_485a88
{
    byte flag;
    short_rect_pair rects;
};
extern s_unknown_485a88 g_unknown_485a88;
#define g_485a8a (g_unknown_485a88.rects)

PRIVATE __forceinline real clamp_4a1e0(real value, real lower, real upper)
{
    return value < lower ? lower : value > upper ? upper : value;
}

void matrix4x3_from_forward_and_up(transform4x3f *out, vector3f const *forward, vector3f const *up);
extern vector3f *g_4687bc;
struct s_collision_result_1697c0
{
    long type;
    real t;
    point3f point;
    byte unknown14[0x24 - 0x14];
    short unknown24;
    byte unknown26[0x5c - 0x26];
};
bool __stdcall function_1697c0(long flags, point3f const *point, vector3f const *vector,
    long ignore_object_index, long ignore_unit_index, s_collision_result_1697c0 *result);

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

// @retail 0x32ce0
void function_32ce0(long object_index, real opacity)
{
    s_collision_result_1697c0 collision;
    byte const *object = ((s_scalar_object_header *)g_4e0300->data)[object_index & 0xffff].object;
    collision.unknown24 = NONE;
    if (opacity > 0.05f && function_1697c0(0x4800001, (point3f const *)(object + 0x30),
            g_4687bc, NONE, NONE, &collision))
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

struct s_frame_4a1e0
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
    real field_74;
    real field_78;
    real fade;
    real limit;
    real field_84;
};

typedef char assert_frame_4a1e0[(sizeof(s_frame_4a1e0) == 0x88) ? 1 : -1];

struct s_clip_view_4a1e0
{
    byte unknown00[4];
    transform4x3f matrix;
    byte unknown38[0x70 - 0x38];
    real depth_70;
    byte unknown74[0x88 - 0x74];
    real depth_88;
    byte unknown8c[0xa0 - 0x8c];
    box2f clip;
};

struct s_clip_context_4a1e0
{
    short group_count;
    byte unknown02[2];
    s_clip_view_4a1e0 view;
};

typedef char assert_clip_4a1e0[(offsetof(s_clip_context_4a1e0, view.clip) == 0xa4) ? 1 : -1];

PRIVATE inline real clip_to_screen_x(short_rect const *screen, s_clip_context_4a1e0 const *context, real x)
{
    return (screen->v3 - screen->v1) * (x - context->view.clip.x0) / (context->view.clip.x1 - context->view.clip.x0) + screen->v1;
}

PRIVATE inline real clip_to_screen_y(short_rect const *screen, s_clip_context_4a1e0 const *context, real y)
{
    return (screen->v2 - screen->v0) * (y - context->view.clip.y0) / (context->view.clip.y1 - context->view.clip.y0) + screen->v0;
}

PRIVATE inline void screen_light_bounds(real *bounds, short_rect const *screen, s_clip_context_4a1e0 const *context)
{
    bounds[0] = screen->v1;
    bounds[1] = screen->v3;
    bounds[2] = screen->v0;
    bounds[3] = screen->v2;
    bounds[4] = 0.0f - context->view.depth_88;
    bounds[5] = 0.0f - context->view.depth_70;
}

// MATCH (was 196), M3 lane 1 r268. (1) The four edges are clamped in place before any of them is mapped, the
// inverted y pair through the saved y0. (2) The enabled flag and the light's centre are set by a second test of the
// resource, which is why retail's two default blocks sit after the return and jump back. (3) The two default blocks
// and the four conversions are shared inline helpers that take the screen rectangle by pointer: retail loads its
// shorts as 16-bit words and widens them at every use, which direct reads of the global never give (211). The helpers'
// parameter order does not matter. With the second test's arms the other way round 56, with both inverted edges named
// ahead of the clamps 167, with the clip box passed in place of the context 228.
// The index comes first: both open callers (0x404b0, 0x32350) set its register last, which only this order gives.
// @retail 0x4a1e0
void function_4a1e0(long resource_index, s_view_source *source, s_view_camera *camera,
    s_view_flags *flags, real unused_scale, bool enabled, real scale)
{
    /* the unused scale stays on the stack */
    real *unused_scale_reference = &unused_scale;
    byte *resource;
    if (resource_index == NONE)
        resource = 0;
    else
        resource = g_4e030c->data + (resource_index & 0xffff) * 0x110;
    s_clip_context_4a1e0 const *context = (s_clip_context_4a1e0 const *)g_547f88.context;
    g_4858bc = true;
    g_4858c4 = (byte *)flags;
    if (resource && *(short *)(resource + 0x54) != NONE)
        g_4858cc = *(long *)(resource + 0x4c);
    else
        g_4858cc = NONE;
    s_frame_4a1e0 const *input = (s_frame_4a1e0 const *)source;
    g_485944 = input->first;
    copy_vector(&g_485950, &input->second);
    g_48595c = input->intensity;
    g_485960 = 0.0f;
    g_4858c8 = *(short *)camera;
    if (resource)
    {
        g_485a30 = input->field_74;
        g_485a38 = input->fade * scale;
        g_485a3c = input->limit > input->fade
            ? input->fade : input->limit;
        g_485a34 = input->field_78;
        g_485a40 = input->field_84;
        g_485944.i *= g_485a38; g_485944.j *= g_485a38; g_485944.k *= g_485a38;
        g_485950.i *= g_485a3c; g_485950.j *= g_485a3c; g_485950.k *= g_485a3c;
    }
    else
    {
        g_485a30 = g_485a34 = g_485a38 = g_485a3c = 1.0f;
        g_485a40 = 0.0f;
    }
    /* retail passes the light's frame in eax (read above) and its shape in ecx
       (the short above); 0x497a0 takes the shape as its source (its kind at +0,
       its extent at +0x38) and the frame as its camera (forward +0x28, up
       +0x34) */
    function_0497a0((s_view_source *)camera, (s_view_result *)g_48597c, (s_view_camera *)source, flags,
        &g_485944, &g_485950, g_48595c, &g_485a2c, (vector4f *)g_485a0c, (vector4f *)(g_485a0c + 4));
    s_bounds3d bounds;
    short_rect const *screen = &g_485a8a.a;
    if (resource)
    {
        if (function_1650a0((s_view const *)&context->view,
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
            memcpy(g_485964, &bounds, sizeof(g_485964));
        }
        else
        {
            screen_light_bounds(g_485964, screen, context);
        }
    }
    else
    {
        screen_light_bounds(g_485964, screen, context);
    }
    if (!resource)
        g_4858d0 = false;
    else
    {
        g_4858d0 = true;
        g_485934 = *(point3f *)(resource + 0x18);
        g_485940 = *(real *)(resource + 0x24);
    }
    g_485a44 = enabled;
    function_3a550();
}


struct s_masked_list;
bool __stdcall function_38450(byte *state, byte const *definition, real remaining);
bool __stdcall function_37a60(void *state);
bool __stdcall function_391f0(void *state);

struct s_motion_cluster_list
{
    byte unknown00[4];
    short count;
    byte unknown06[6];
    long const *indices;
};

// Matched (was 249): M3 lane 11 r276, the body written again from retail's listing. The old body's first differing
// row was the frame (0x74 against 0x70), which came from the old 0x37260: its random step worked on doubles, so its
// callers kept an aligned stack. The next was a zero cleared ahead of the frame test and kept over the call to
// 0x398d0. What the bytes need:
// - 0x398d0 declared inline: it is called here, not expanded, and the caller then treats every scratch register as
//   lost over the call;
// - the flags cleared ahead of the distances;
// - the fog index read through the cluster's row at every use (one local for it leaves the row's address folded);
// - one counter for the four walks over the groups (a counter for each swaps the operands of the plane's x product).
// The four registers saved at entry, ahead of the early ways out, depend on the graphics code the callees reach: a
// link without it saves them late from the same body.
// On the way (rows that differ): 78, 65, 43, 40, 37.
// @retail 0x36b50
void function_36b50()
{
    long frame = g_485600;
    if (frame == 0)
    {
        double now = g_4858a0;
        if (g_50941c != 0.0f)
        {
            g_509418 = (real)(now - g_50941c);
            if (g_509418 < 0.0f)
                g_509418 = 0.0f;
        }
        else
            g_509418 = 0.0f;
        g_50941c = (real)now;
        function_398d0(g_509418);
    }
    if (!g_509420)
    {
        s_motion_material_map *structure = (s_motion_material_map *)g_4e0348;
        real distances[16];
        bool visible[16];
        memset(visible, 0, sizeof(visible));
        for (long i = 0; i < 16; ++i)
            distances[i] = 32767.0f;
        if (structure->count > 0)
        {
            long camera_cluster_index = g_547f88.location.cluster_index;
            if (camera_cluster_index != NONE)
            {
                s_motion_cluster_list const *clusters = (s_motion_cluster_list const *)g_547f94;
                s_motion_cluster const *camera_cluster = &structure->clusters[camera_cluster_index];
                for (long i = 0; i < clusters->count; ++i)
                {
                    long cluster_index = clusters->indices[(short)i];
                    s_motion_cluster const *cluster = &structure->clusters[cluster_index];
                    if (cluster->fog_index != NONE && structure->entries[cluster->fog_index].state_index != NONE)
                    {
                        visible[cluster->fog_index] = true;
                        if (cluster_index == g_547f88.location.cluster_index)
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
                                            real distance = 0.0f - plane_distance_to_point(&structure->collision->planes[portal->plane_index], &g_485618.position);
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
                            s_motion_definition *definition = (s_motion_definition *)g_4e3b44[fog->state_index & 0xffff].bytes;
                            if (frame == 0)
                                function_4b3d0(&definition->wind);
                            real distance = distances[i];
                            bool updated = true;
                            long j;
                            for (j = 0; j < definition->groups.large_count; ++j)
                            {
                                byte *layer = definition->groups.large_entries + j * 0x3a8;
                                updated = updated && function_37260(layer, g_509418, (byte const *)definition);
                            }
                            for (j = 0; j < definition->groups.count; ++j)
                            {
                                byte *particles = definition->groups.entries + j * 0x8c;
                                updated = updated && function_38450(particles, (byte const *)definition, distance);
                            }
                            bool rendered = true;
                            for (j = 0; j < definition->groups.large_count; ++j)
                            {
                                byte *layer = definition->groups.large_entries + j * 0x3a8;
                                rendered = rendered && function_37a60(layer);
                            }
                            for (j = 0; j < definition->groups.count; ++j)
                            {
                                byte *particles = definition->groups.entries + j * 0x8c;
                                rendered = rendered && function_391f0(particles);
                            }
                        }
                    }
                }
            }
        }
    }
}



// Disabled: render-clear 14b60 still has a protected bool-only interface; filter callbacks also need shared state addresses.
#if 0
PRIVATE inline real transition_time_r18()
{
    return g_510c54 && g_510c54->active ? g_510c54->game_time * g_510c54->rate : 0.0f;
}
// Retail 0x289e0

#endif



__declspec(noinline) bool function_0226d0();
__declspec(noinline) byte function_335c0();
void function_01ddd0(long index, dword width, dword height);
bool __stdcall function_32350(long index, real alpha);
extern byte g_485a46;
byte g_509413;

// @retail 0x335e0
void __stdcall function_335e0(long mode)
{
    if (!function_0226d0() || !function_335c0()) return;
    s_cached_input records[32];
    g_485a46 = true;
    function_01ddd0(9, 0x100, 0x100);
    g_509413 = true;
    long count = function_33400((byte const *)g_547f88.lists[2], records, mode);
    for (long i = 0; i < count; ++i)
        function_32350(records[i].data[2], *(real *)(records[i].data + 3));
    g_509413 = 0;
    g_485a46 = 0;
}



// Disabled: these passes publish persistent addresses of shared record-source groups; clear 14b60 also retains its incomplete protected interface.
#if 0
struct s_record_source;

extern s_record_sources *g_467138;
extern long g_467130, g_467134;
extern byte g_485a75, g_485a76;
extern bool g_4ba022, g_4ba023;
void __stdcall function_352e0(long target, bool multiple);
void __stdcall function_44c90(long group, dword selection, long level, dword mask, dword value, dword fallback_mask, dword fallback_value, bool force);

PRIVATE inline void draw_source_pass_r18(long group, long mode, bool extra_enabled, bool depth, bool normal_cull, long target, bool filter)
{
    bool enabled = (g_4c1a48[group].flags & (1 << mode)) && extra_enabled;
    if (enabled)
    {
        g_467130 = mode;
        g_467134 = group;
        g_467138 = &g_4c1a48[group];
        g_4858b4 = target;
        function_14bc0((short)target, 0, true);
        if (mode == 1 && !g_485a75 && !g_485a76) function_14b60(1, 0, 0.0f, 0);
        function_15680(normal_cull && (g_485898 < 4 || g_485898 > 7) ? 1 : 0);
        if (filter) function_496f0();
    }
    else g_467130 = 0;
    function_15370(depth ? 1 : 0);
    if (enabled) { function_44550(); function_445d0(); }
}
PRIVATE inline void draw_configured_pass_r18(long mode)
{
    if (function_44370(mode)) { function_44550(); function_445d0(); }
}
PRIVATE inline bool fog_pass_enabled_r18()
{
    real maximum = g_4b9f78 > g_4b9f7c ? g_4b9f78 : g_4b9f7c;
    return g_4b9f5c != NONE && !g_4b9f88 && maximum > 0.0f;
}

// Retail 0x423c0


// Retail 0x41cc0




// Retail 0x31170

#endif





// Disabled: shadow rendering requires persistent shared light-frame/definition storage and visibility/global-source addresses.
#if 0
PRIVATE inline vector3f shadow_cross_r18(vector3f const &a, vector3f const &b)
{
    vector3f c;
    c.i = a.j * b.k - a.k * b.j;
    c.j = a.k * b.i - a.i * b.k;
    c.k = a.i * b.j - a.j * b.i;
    return c;
}

// Retail 0x32350

#endif



extern s_record_pool *g_509434;
extern long g_4ba050;
long __stdcall function_3ddd0(long object_index);

// The level byte cached for the current view: the read counterpart of function_4c640.
PRIVATE inline signed char cached_level_4c450(long object_index)
{
    signed char result = -1;
    if (g_4ba050 >= 0 && g_4ba050 < 4)
    {
        byte *slot = NULL;
        long cache = function_3ddd0(object_index);
        if (cache != NONE)
            slot = g_509434->data + (cache & 0xffff) * 0x100 + 0xbc;
        result = (signed char)slot[g_4ba050];
    }
    return result;
}

// Match-only form (kept for the byte match): the previous level through the getter and the named distances,
// validity and fraction parts; with fewer named locals ahead of the cache read, the indexed byte load's base and
// index registers swap (score 1).
// @retail 0x4c450
long function_4c450(long object_index, real distance, real const *definition, real *fraction)
{
    (void)&object_index;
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
    signed char previous = cached_level_4c450(object_index);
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
real function_50650(real cosine);
bool function_30830(vector3f const *d, point3f const *a, s_camera const *camera,
    point2f const *scale, bool perspective, bool negate, point2f *out);

#ifndef PIN
#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))
#endif

// MATCH (was 20): function_30830 is declared (d, a, camera, scale, perspective, negate, out) and returns bool, as its
// retail code and its two callers set it up (`d` formed after `a`, `test al, al` on the result); the angle is computed at
// the cos and sin calls as 0x4f7e0 writes the same call (no double local, which kept every register save at entry).
// The form is M3 lane 3's (r313), held there only for the call line in 0x4f7e0, which is now in the claim that makes
// this change; M3 lane GA r18 and GB r21 had traced every remaining difference to that parameter order and return.
// Earlier: marioag0412 (#728) took it from 270 to 43 with the PIN clamps, which re-evaluate the clamped expression as
// retail does (function_50650 inlined twice and then called); the separate `if (facing && *strength > 0.0f)` projection
// block then took it from 43 to 20.
// @retail 0x4ff50
void function_4ff50(byte const *definition, byte const *state, bool facing, real time,
    real cosine, real *strength, real *horizontal, real *vertical, real *out)
{
    if (*(long const *)(definition + 0x38) > 0)
    {
        byte const *curve = *(byte **)(definition + 0x3c);
        if (facing)
        {
            real angle = PIN(function_50650(cosine) * 0.6366197466850281f, 0.0f, 1.0f);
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
            if (function_30830((vector3f const *)(state + 0x14), (point3f const *)(state + 8), &g_4b9e14,
                &g_4b9ecc, true, true, &projected) && (projected.x != 0.0f || projected.y != 0.0f))
            {
                *horizontal = (real)cos(atan2(projected.y, projected.x));
                *vertical = (real)sin(atan2(projected.y, projected.x));
            }
        }
        if (curve)
        {
            if (*strength > 0.0f)
            {
                real value = function_13bb90((s_tag_data const *)curve, time, 0.0f);
                out[0] = *(real const *)(curve + 0x10) - (*(real const *)(curve + 0x10) - value) * *strength;
                value = function_13bb90((s_tag_data const *)(curve + 8), time, 0.0f);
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

/* verified at 0x47fd18: the frame points down with y up, radius and both factors 1, a warm white
   first colour, no second colour, intensity 2 */
s_light_frame_storage g_light_frame_storage = {{{
    {0}, {0}, 0.0f, {0},
    {0.0f, 0.0f, -1.0f}, {0.0f, 1.0f, 0.0f}, 1.0f, 0.0f, 1.0f, 1.0f,
    {0.9f, 0.9f, 0.8f}, {0}, 2.0f, {0}, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f
}}};

s_light_definition_storage g_0047fda0 = {{{
    0x1000a, 2, {0}, {2.0f, 1.0f, 1.0f / 180.0f, 1.5f, 2.0f}, {0},
    {1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f},
    NONE, NONE, 1, 1.0f, {0}, 1, {NONE, NONE}, 0.0f, {NONE, NONE},
    {0}, 1.0f, {0}
}}};

s_filter_buffer_storage g_filter_buffer_storage;

extern byte g_485a75, g_485a76;
void function_15680(short mode);
void function_15370(short mode);
extern s_record_sources *g_467138;
extern long g_467130, g_4858b4;
extern void *g_467134;
void function_0496f0();
void function_44550();
void function_445d0();
bool __stdcall function_44370(long mode);
void __stdcall function_14b60(dword flags, dword color, real depth, byte stencil);
bool function_133790(s_bit_vector_pool *state, short index, bool flag, long *bounds, long context, bool final);
void __stdcall function_44ac0(long group, dword selection_mask, long level);
void function_0494b0(real const *window, real const *bounds);
void function_40e90(long mode);

extern long g_4ba134;

PRIVATE __forceinline void draw_source_pass_r18(long group, long mode, bool extra_enabled, bool depth, bool normal_cull, long target, bool filter)
{
    bool enabled = (g_4c1a48[group].flags & (1 << mode)) && extra_enabled;
    if (enabled)
    {
        g_467130 = mode;
        g_467134 = (void *)group;
        g_467138 = &g_4c1a48[group];
        g_4858b4 = target;
        function_14bc0((short)target, 0, true);
        if (mode == 1 && !g_485a75 && !g_485a76) function_14b60(1, 0, 0.0f, 0);
        function_15680(normal_cull && (g_485898 < 4 || g_485898 > 7) ? 1 : 0);
        if (filter) function_0496f0();
    }
    else g_467130 = 0;
    function_15370(depth ? 1 : 0);
    if (enabled) { function_44550(); function_445d0(); }
}
PRIVATE __forceinline void draw_configured_pass_r18(long mode)
{
    if (function_44370(mode)) { function_44550(); function_445d0(); }
}

/* the index of key in the list's keys, or NONE */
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

// MiniMax A (11-20): no new form, no lower score (47 in the nine-address fast set); the entry's key and value read into one-use locals before the 0xb8d30 call would put the value in eax and the key in ecx as retail has them (7 with the key local declared first, 2 with the value local declared first), but one-use locals are kept only with a byte match, so the form is left out; the 0x494b0 call's argument setup order (ours lea-ecx-then-mov-eax, retail mov-eax-then-lea-ecx) needs that callee's parameters in the other order in src/unknown_0494b0.cpp: BLOCKED-BY 0x494b0.
// MiniMax A (11-20), held (47 stands): the entry's key and value read into one-use locals before the
// 0xb8d30 call, which puts the radius in eax and the group field copies in ecx/edx as retail has
// them; the only difference left is 0x494b0's argument setup order (ours ecx-then-eax, retail
// eax-then-ecx), which needs the callee's parameters in the other order in src/unknown_0494b0.cpp:
// BLOCKED-BY 0x494b0. That form scores 2; one-use locals are kept only with a byte match, so it was
// reverted at review: try it again together with 0x494b0's parameter order.
// MiniMax B (11-19): no new form tried this round, no lower score (47): the 0x494b0 call's arguments are still set
// up ecx-then-eax where retail sets eax-then-ecx, the entry's radius still goes to edx where retail uses eax, and
// the three group fields are still loaded into eax and ecx where retail uses ecx and edx; the callee's own
// convention is in another file: BLOCKED-BY 0x494b0 (and by 0x44370's inlining, as in the passes below).
// MiniMax C (11-14): no new form, no lower score (47): the 0x494b0 call's arguments are still set up
// ecx-then-eax where retail sets eax-then-ecx, the entry's radius still goes to edx where retail uses eax,
// and the three group fields are still loaded into eax and ecx where retail uses ecx and edx.
// MiniMax G (11-20): no new form, no lower score (47): the group field copies still take their values in EAX and ECX where retail uses ECX and EDX, and the radius argument of 0x1650a0 is still loaded into EDX where retail loads it into EAX; the call to 0x494b0 still sets its registers up in the other order, which is that callee's parameter order in another file: BLOCKED-BY 0x494b0.
// score 47 (was 88): r136 lane 7: draw_light_source_pass (pass 11) follows 0x44370's body for its mode: the cull through
// MiniMax I (11-20): matches retail byte for byte (was 47): the entry's value and key are read into one-use
// locals before the 0xb8d30 call, the value local first, and 0x494b0 takes its window parameter first, so the
// call sets up eax before ecx as retail does; the parameter swap is in src/unknown_0494b0.cpp (outside this
// lane's files) with its declaration and the call site here, and 0x494b0 still matches.
// Earlier 47 (was 88): r136 lane 7: draw_light_source_pass (pass 11) follows 0x44370's body for its mode: the cull through
// two 0x15680 calls (retail's dead g_485898 load and arm order) and case 11's
// `enabled = true` before the 0x496f0 call; 655/659 bytes, the remaining differences are register choices.
// MiniMax R (11-06): no new form, no lower score (88).
// MiniMax D (11-05): no new form, no lower score (88); what is left is 0x494b0's swapped argument setup (window first gives 86 but the callee lives in another file) and pass 11's dead g_485898 load and late enabled store (BLOCKED-BY 0x44370).
// Earlier 88 (was 182): only difference left is one stack slot. Retail's frame is 4 bytes larger: it stores
// a second zero (the register that also holds the loop index) at [esp+0x1c] before the guard,
// never read in the loop, and compares the count against that register (`cmp edx, ecx`) where
// ours folds to `test`. Tried: the index declared before the loop, an explicit running group
// index (`++group_index` in the loop header), an extra counter bumped with `rendered` (all 182).
// Also tried 2026-10-31 (all 182): a second counter `j` bumped with `i` and used in the second call, a dead
// local assigned in the loop, `if (g_4ba134 > i)` around the loop with `i` declared first, a cached count; the
// optimizer drops every unused counter, so the slot is not an ordinary dead local. Retail's two other
// differences are in the inlined last pass (also seen in 0x31170): a dead `mov eax, [g_485898]` before
// `xor eax, eax; call 0x15680` and a `mov byte [esp+0x13], 1` after that call; five spellings of the
// `normal_cull && (g_485898 ...)` argument fold them away (182).
// The last pass is 0x44370's mode 11 inlined: its `case 11: enabled = true; function_0496f0();` is the
// late store (BLOCKED-BY 0x44370, see 0x423c0). Also tried: `enabled = true;` before the filter call in
// draw_light_source_pass (177; 0x31170 278 -> 274), with it `first_group + i` as a named group index (177),
// `rendered` declared last (177), direct g_4ba074[i] reads with no entry pointer (177), first_group declared
// first (174; without the helper change 179).
// 2026-11-01: the extra slot was 0x133790's counter argument: retail passes the address of a `long` set to 0 before
// the loop (as matched 0x133720 does), not the bounds; `long counter = 0;` passed as `&counter` gave retail's frame
// (182 -> 88). Still different: a one-register rotation in the group-field copy, the entry->x push and the `&counter`
// push; 0x494b0's arguments are set up ecx-then-eax (its parameters swapped everywhere, window first, gives retail's
// eax-then-ecx and 0x494b0 still matches, but only 86); pass 11's dead g_485898 load and late `enabled` store (BLOCKED-BY
// 0x44370). Also tried (88 unless noted): `counter` declared first (97), direct g_4c1a48[1] field accesses, a named
// `group_index = first_group + i`, the `group` reference declared before the loop.
// Y596: Actual body-stepped entry/group cursors and short list result, seven subsets then all in while:
// 177/170/179/176/127/173/171/174. NOT kept: no equality or gain; original full loop/pass body restored; scratch registers and pass-11 staging remain.
// Round J264: The radius, group mask and counter-address registers still differ. Four accumulator encodings account for the size gap.
// typed clip box 74, named view and projection bounds 74, typed clip bound pairs 54, first record before group save 46.
// accumulated projection success 118, positive projection guard 47, group save at submission 58, window-first callee on the current pass 45.
// scoped marker workspace 47.
// NOT kept: the window-first setup improves two points and the early first-record store improves one. The later group save reaches retail size with a higher score and moves the stores after clipping.
// Round 615: four EAX group flag load/store encodings account for the four missing bytes.
// Named bounds members 47; clip indices 74; first record before flag clear 46 (NOT kept:
// one point); positive lookup region 47; separate lookup guards 47; clamp assignments 58;
// shared marker key 147; typed view pointer 47.
// MiniMax A (11-18): no new form, no lower score (47); the whole four-byte gap is the group field copies (ours encode them
// in EAX at five bytes where retail uses ECX and EDX at six) and the first real divergence is the float temp for the radius
// argument of function_1650a0 (ours in EDX, retail in EAX); seven source forms (the group through a pointer, the statements
// reordered, the flags in a local, the restore through a local) move neither the length nor the register choice.
// Combined projection rejection/admission 47/47; radius value/reference 132/47;
// count sampled before flag reset 47; flags and count sampled together 47; clip
// view before group setup or between save and reset 47/47. The radius value adds
// a frame word and the four short accumulator encodings for the group flags remain.
// @retail 0x30ed0
void function_30ed0()
{
    bool rendered = false;
    byte *state = (byte *)g_4c0b78.state;
    byte *list = *(byte **)(state + 0x14);
    long first_group = g_4c19ac;
    long counter = 0;
    for (long i = 0; i < g_4ba134; ++i)
    {
        s_flag_entry const *entry = &g_4ba074[i];
        long index = key_list_find_index(list, entry->key);
        if (index == NONE || !(*(word *)(*(byte **)(list + 8) + (short)index * 2) & 0x1000))
            continue;
        s_object_marker marker;
        byte *frustum = *(byte **)state + 4;
        long entry_value = entry->value;
        long entry_key = entry->key;
        if (function_b8d30(entry_key, entry_value, &marker, 1, false) <= 0)
            continue;
        s_bounds3d bounds3d;
        if (!function_1650a0((s_view *)frustum, &marker.matrix.position, &bounds3d, entry->x))
            continue;
        s_record_sources &group = g_4c1a48[1];
        group.unknown10 = group.flags;
        group.flags = 0;
        group.first = group.count;
        real *r = (real *)&bounds3d;
        real *clip = (real *)(frustum + 0xa0);
        if (!(r[0] > clip[0])) r[0] = clip[0];
        if (r[1] > *(real *)(frustum + 0xa4)) r[1] = *(real *)(frustum + 0xa4);
        if (!(r[2] > *(real *)(frustum + 0xa8))) r[2] = *(real *)(frustum + 0xa8);
        if (r[3] > *(real *)(frustum + 0xac)) r[3] = *(real *)(frustum + 0xac);
        function_133790((s_bit_vector_pool *)state, index, false, &counter, first_group + i, true);
        function_44ac0(3, 2, first_group + i);
        function_0494b0((real const *)&bounds3d, clip);
        draw_configured_pass_r18(10);
        draw_render_mode(11);
        group.flags = group.unknown10;
        group.first = 0;
        rendered = true;
    }
    g_4c19ac = first_group;
    if (rendered) function_40e90(0);
}


#include "index_cache_storage.h"
long function_b8c40(long object, short node);
struct s_light_frame_ab;
struct s_light_shape_ab;
struct s_light_projection_ab;
struct s_index_state_31660;
struct s_view_camera;
struct s_view_source;
extern long g_509440;
bool function_c17f0(long light, s_light_shape_ab *shape, bool respect_engine);
void __stdcall function_c1d90(s_light_frame_ab const *frame, s_light_shape_ab const *shape, s_light_projection_ab *entries, short *count);
s_bit_vector_pool *function_1320f0(long kind, long mask, byte const *projections, long count,
    byte const *origin, real radius, void *filter, bool flag, real plane_offset, long bsp);
bool first_person_weapon_get_marker(long object, long marker, point3f *position, vector3f *forward, vector3f *up);
real function_31b40(vector3f const *direction, vector3f *up);
void function_31660(long light, long tag, s_index_state_31660 *visibility, long parent, long root, bool flag, bool *special);
void function_31c20(s_bit_vector_pool *visibility, bool flag, long parent);
void function_2cb30();
void function_133390(s_bit_vector_pool const *visibility);
void __stdcall function_133520(s_bit_vector_pool *visibility);
void function_133720(s_bit_vector_pool *visibility, bool enabled);
void function_44720();
void function_31170(long tag, s_view_camera *camera, long resource, s_view_source *source, bool special, real weight);

// @retail 0x31c80
void function_31c80()
{
    s_cached_input records[128];
    long count = function_31910(records);
    for (long i = 0; i < count; ++i)
    {
        long light_index = *(long const *)(records[i].data + 1);
        if (!(*(real *)(records[i].data + 3) > 0.07000000029802322f)) continue;
        byte *light = g_4e030c->data + (light_index & 0xffff) * 0x110;
        long parent = NONE, root = NONE;
        byte *definition = g_4e3b44[*(long *)(light + 4) & 0xffff].bytes;
        if (*(short *)(light + 0x54) != NONE)
        {
            parent = *(long *)(light + 0x4c);
            long top = NONE;
            for (long current = parent; current != NONE; current = *(long *)(((s_scalar_object_header *)g_4e0300->data)[current & 0xffff].object + 0x14))
                top = current;
            root = top;
            if ((*(dword *)definition & 0x20) && !(*(dword *)definition & 0x40000))
            {
                vector3f *offset = (vector3f *)(light + 0xac);
                point3f *position = (point3f *)(light + 0x84);
                long node = function_b8c40(parent, *(short *)(light + 0x54));
                first_person_weapon_get_marker(parent, node, position, offset, (vector3f *)(light + 0xb8));
                point3f *endpoint = (point3f *)(light + 0x90);
                endpoint->x = position->x + offset->i;
                endpoint->y = position->y + offset->j;
                endpoint->z = position->z + offset->k;
                function_31b40(offset, (vector3f *)(light + 0xb8));
            }
        }
        byte shape[0x7c], projections[6 * 0x1bc];
        function_c17f0(light_index, (s_light_shape_ab *)shape, true);
        if (g_509440 < 8) g_4c6b00[g_509440++].index = light_index;
        s_bit_vector_pool *parent_visibility = g_4ba010 ? 0 : &g_547f88;
        bool special = !(*(dword *)definition & 8) && g_4ba020 && *(real *)(light + 0xf8) > 0.0f && *(short *)shape != 0;
        long bsp = *(short *)(light + 0x48);
        if (bsp == NONE && (*(dword *)definition & 0x20) && (*(dword *)definition & 0x40000)) bsp = g_4b9ee4;
        long mask = (*(dword *)definition >> 12) & 0x400;
        short projection_count;
        function_c1d90((s_light_frame_ab *)(light + 0x84), (s_light_shape_ab *)shape, (s_light_projection_ab *)projections, &projection_count);
        s_bit_vector_pool *visibility = function_1320f0(1, mask, projections, projection_count,
            (byte const *)(light + 0x18), *(real *)(light + 0x24), parent_visibility, false, 0.0f, bsp);
        function_31660(light_index, *(long *)(light + 4), (s_index_state_31660 *)visibility, parent, root, *(short *)shape == 0, &special);
        if (*(dword *)definition & 0x400000) function_31c20(visibility, special, parent);
        s_bit_vector_pool *state = (s_bit_vector_pool *)g_4c0b78.state;
        function_2cb30();
        function_133390(state);
        function_133520(state);
        function_133720(state, true);
        function_44720();
        function_31170(*(long *)(light + 4), (s_view_camera *)shape, light_index,
            (s_view_source *)(light + 0x84), special, *(real *)(records[i].data + 3));
    }
}

void __stdcall function_352e0(long target, bool multiple);
void __stdcall function_44c90(long group, dword selection_mask, long level,
    dword and_mask, dword or_mask, dword fallback_and_mask, dword fallback_or_mask, bool force);


// MATCH (was 101): every pass is 0x44370's, expanded for a constant mode where retail expands it.
// @retail 0x423c0
void __stdcall function_423c0(void *payload)
{
    dword const *selection = (dword const *)payload;
    dword selection_mask = selection[1] | 0xffffffcf;
    long level = (long)selection[0];
    s_record_sources &group = g_4c1a48[0];
    group.unknown10 = group.flags;
    group.flags = 0;
    group.first = group.count;
    function_352e0(NONE, true);
    function_44c90(0, selection_mask, level, NONE, 0, NONE, 0, true);
    draw_render_mode(1);
    draw_render_mode(3);
    draw_render_mode(8);
    draw_render_mode(7);
    draw_render_mode(2);
    draw_render_mode(16);
    draw_configured_pass_r18(15);
    draw_configured_pass_r18(21);
    group.first = 0;
    group.flags = group.unknown10;
}

void function_48ee0(byte const *state, byte const *matrix, byte const *tag);
void __stdcall function_15720(real x, real y);

#if !GAME_BUILD // an entry of the render state table in the whole game (render_state_cache.h)
extern dword g_4b843c;
#endif

// @retail 0x31170
void function_31170(long tag, s_view_camera *camera, long resource, s_view_source *source, bool enabled, real scale)
{
    byte *definition = g_4e3b44[tag & 0xffff].bytes;
    function_40e90(0);
    if (enabled) enabled = (g_4c1a48[2].flags & 0x400) != 0;
    function_4a1e0(resource, source, camera, (s_view_flags *)definition, 1024.0f, enabled, scale);
    g_4ba018 = 1;
    g_4ba014 = 0;
    if ((!g_510c50 || !((byte *)g_510c50)[5]) && *(short *)(definition + 4) == 0)
        g_485950.k = g_485950.j = g_485950.i = 0.0f;
    g_4ba014 = *(short *)camera == 0 ? 1 : 0;
    bit_vector_set(&g_4ba014, 1, g_485950.i > 0.009999999776482582f || g_485950.j > 0.009999999776482582f || g_485950.k > 0.009999999776482582f);
    if (enabled && !(bool)((g_4ba014 >> 0) & 1))
    {
        g_4ba014 |= 0x24;
        bit_vector_set(&g_4ba014, 3, g_485a40 > 0.0f && *(short *)(definition + 0x14) != 2);
    }
    else g_4ba014 &= ~0x2c;
    g_4ba014 = g_4ba014 & ~0x10;
    if ((bool)((g_4ba014 >> 2) & 1))
    {
        function_48ee0((byte const *)source, (byte const *)camera, definition);
        draw_configured_pass_r18(10);
    }
    if ((bool)((g_4ba014 >> 2) & 1) || (bool)((g_4ba014 >> 1) & 1) || (definition[0] & 0x20))
        draw_render_mode(11);
    if (g_510c50 && ((byte *)g_510c50)[5] && (bool)((g_4ba014 >> 2) & 1) && g_4ba134 > 0) function_30ed0();
    draw_render_mode(14);
    draw_render_mode(12);
    if ((g_4ba014 & 1) && (bool)((g_4ba014 >> 1) & 1)) draw_render_mode(13);
    g_4858bc = 0;
    g_4b843c = 0;
    D3DDevice_SetRenderState(D3DRS_STENCILENABLE, FALSE);
    D3DDevice_SetScissors(0, false, 0);
    function_15720(0, 0);
    function_14bc0((short)g_4858b8, 0, true);
    g_4ba018 = 0;
    g_4ba014 = 0;
}

PRIVATE __forceinline bool fog_pass_enabled_41cc0()
{
    if (g_4b9f5c != NONE && !g_4b9f88)
    {
        real maximum = g_4b9f78 > g_4b9f7c ? g_4b9f78 : g_4b9f7c;
        return maximum > 0.0f;
    }
    return false;
}

// MATCH (was 96): every pass is 0x44370's, expanded for a constant mode where retail expands it.
// @retail 0x41cc0
void __stdcall function_41cc0(void *payload)
{
    byte const *levels = (byte const *)payload;
    long level_count = levels[0];
    dword mask = 0x40000;
    if (fog_pass_enabled_41cc0()) mask = 0xc0000;
    s_record_sources &group = g_4c1a48[0];
    g_485a75 = 1;
    group.unknown10 = group.flags;
    group.flags = 0;
    group.first = group.count;
    function_352e0(NONE, true);
    for (long i = 0; i < level_count; ++i)
        function_44c90(0, NONE, levels[i + 1], 0x11818e, mask, 0x8000, 0x40000, false);
    draw_render_mode(1);
    draw_render_mode(3);
    draw_render_mode(8);
    draw_render_mode(20);
    draw_render_mode(7);
    draw_configured_pass_r18(2);
    draw_configured_pass_r18(16);
    draw_configured_pass_r18(18);
    if (fog_pass_enabled_41cc0()) draw_configured_pass_r18(19);
    draw_configured_pass_r18(15);
    group.first = 0;
    g_485a75 = 0;
    group.flags = group.unknown10;
}

#include "depth_parameters_storage.h"
extern long g_4ba03c;
extern byte g_509430;
bool function_13450(s_depth_parameters_13450 const *parameters);
bool function_289e0();
bool function_159610();
void function_2c370(long mode);
void __stdcall function_335e0(long mode);
void function_25d50();
void function_25dc0(bool first, bool second);
bool function_3ba90(long bit, s_record_sources const *data);
bool __stdcall function_3c3c0(bool render, bool clear);
void function_2c340(bool enabled);
void function_c3e90();
void function_1595d0();
void __stdcall function_42b20(dword mask);
void function_1e370();
long function_155760(long local_player);
bool function_14ddc0(long local_player);
long function_14de70(long local_player);
long function_cbd50(long unit, short slot);
void function_2afa0(point2f const *scale);
bool function_3fdf0(long mode, bool single_pass);
bool function_404b0(long mode);
bool function_40870();
void function_2dd30();
void function_020770();
void __stdcall function_13870(bool finish, bool blur);
bool function_13630();

// MATCH (was 112): the second 0x25dc0 site is two calls, `if (g_4c19ac > 0) function_25dc0(false, true); else
// function_25dc0(true, true);`, which merge into retail's one call fed by `mov dl, 1; jle; xor cl, cl; jmp;
// mov cl, 1` (the first site's two calls merge the same way). 0x25dc0 is built /Ob1 in src/unknown_025dc0.cpp,
// as retail calls it out of line at both sites; an /Ob2 file expands its constant-false call here. The weapon
// tag pointer named and read through at both uses is @kierzo89's form (#1683), retail's esi load at 0x2c25c.
// @retail 0x2bcd0
void __stdcall function_2bcd0(long frame_mode, bool draw_ui, bool world_effects, bool finish,
    long context_mode, long filter_mode, real transition)
{
    long identifier = ++g_4ba03c;
    s_depth_parameters_13450 parameters;
    memset(&parameters, 0, sizeof(parameters));
    parameters.identifier = identifier;
    parameters.mode = filter_mode;
    parameters.distance = transition;
    function_13450(&parameters);
    if (!function_289e0() && !function_159610())
    {
        function_40e90(context_mode);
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
                function_2c370(0);
                function_335e0(filter_mode);
                draw_configured_pass_r18(7);
                function_31c80();
                function_2c370(1);
                draw_configured_pass_r18(2);
                function_2c370(2);
                function_2c370(3);
                function_2c370(4);
                function_2c370(5);
                function_2c370(6);
            }
            if (frame_mode != 2)
            {
                if (g_48575c && filter_mode != 2)
                {
                    function_15370(2);
                    function_3ede0();
                    function_15370(0);
                }
                if (filter_mode != 2)
                {
                    function_25d50();
                    draw_configured_pass_r18(16);
                }
                g_509430 = 0;
                if (!((byte)g_4b9fe0 & 0x10))
                {
                    bool last = function_3ba90(6, &g_4c1a48[0]);
                    draw_configured_pass_r18(6);
                    function_3c3c0(true, last);
                }
                else function_3c3c0(false, false);
                if (filter_mode != 2)
                {
                    if (g_4b9f88) function_25dc0(true, true);
                    else if (g_4c19ac > 0) function_25dc0(true, false);
                    function_2c340(world_effects);
                }
            }
            function_c3e90();
            function_36b50();
            draw_configured_pass_r18(15);
            function_1595d0();
            function_42b20(-13);
            if (draw_ui) function_1e370();
            if (frame_mode != 2)
            {
                if (filter_mode != 2 && !g_4b9f88)
                {
                    if (g_4c19ac > 0) function_25dc0(false, true);
                    else function_25dc0(true, true);
                }
                g_485a76 = 1;
                long local_player = g_4b9ed8;
                if (local_player != NONE && !function_155760(local_player) && function_14ddc0(local_player))
                {
                    long player = function_14de70(local_player);
                    long unit = *(long *)(g_4e8c24->data + (player & 0xffff) * 0x21c + 0x2c);
                    if (unit != NONE)
                    {
                        byte *unit_data = ((s_scalar_object_header *)g_4e0300->data)[unit & 0xffff].object;
                        long weapon = function_cbd50(unit, (signed char)unit_data[0x212]);
                        if (weapon != NONE)
                        {
                            long const *weapon_tag = (long *)((s_scalar_object_header *)g_4e0300->data)[weapon & 0xffff].object;
                            if (*weapon_tag != NONE)
                            {
                                byte *definition = g_4e3b44[*weapon_tag & 0xffff].bytes;
                                if (*(real *)(definition + 0x314) != 0.0f && *(real *)(definition + 0x318) != 0.0f)
                                    function_2afa0((point2f *)(definition + 0x314));
                            }
                        }
                    }
                }
                function_3fdf0(context_mode, false);
                function_404b0(context_mode);
                function_3fdf0(context_mode, true);
                if (draw_ui) function_40870();
                g_485a76 = 0;
                if (filter_mode != 2 && world_effects) function_2dd30();
                if (finish && filter_mode != 2) draw_configured_pass_r18(17);
                if (filter_mode != 2)
                {
                    function_020770();
                    function_13870(world_effects, finish);
                }
            }
        }
    }
    function_13630();
}

extern byte *g_485a80;
real game_time_get_seconds();
typedef bool (__stdcall *t_34770_begin)(long);
typedef bool (__stdcall *t_34770_vertex)(long, real const *, real const *, real *, long);
typedef void (__stdcall *t_34770_end)(long);
void function_34420(t_34770_begin begin, real const *bounds, t_34770_vertex vertex, t_34770_end end, long user);
bool __stdcall function_29080(long context);
bool __stdcall function_296c0(long context);
bool __stdcall function_29370(long context);
bool __stdcall function_298f0(long mode, real const *bounds, real const *t, real *out, long unused);
void __stdcall function_2a8d0(long tag, long bitmap, real const *source, real const *destination, long mask, color3f const *color, real strength, bool blend, bool inverse, bool alternate_target, bool screen_target, bool simple, bool preserve_alpha);
void __stdcall function_29b00(long tag, long first_bitmap, real first_alpha, real first_angle, real first_scale, long second_bitmap, real second_alpha, real second_angle, real second_scale, bool screen_target);
void __stdcall function_2a2f0(volatile long tag, volatile real alpha);
PRIVATE __forceinline real filter_transition_time_289e0()
{
    real result;
    if (g_510c54 && g_510c54->active)
        result = (real)g_510c54->game_time * g_510c54->rate;
    else
        result = 0.0f;
    return result;
}

void function_14ac0();

// @retail 0x289e0
bool function_289e0()
{
    bool active = g_4670cc.changed; // Retail's active flag is at +1 in the current canonical declaration.
    if (active && g_485a80)
    {
        byte *settings = (byte *)g_485a80;
        long first_tag = *(long *)(settings + 0x1c), rings_tag = *(long *)(settings + 0x24);
        long last_tag = *(long *)(settings + 0x2c), slide_tag = *(long *)(settings + 0x3c);
        long overlay_tag = *(long *)(settings + 0x44);
        g_filter_buffer_storage.state.field_00 = 1;
        g_filter_buffer_storage.state.field_01 = 0;
        g_filter_buffer_storage.state.color = *(color3f const *)((byte *)g_4686cc + 4);
        g_filter_buffer_storage.state.field_10 = 0.699999988079071f;
        g_filter_buffer_storage.state.field_14 = 0.699999988079071f;
        g_filter_buffer_storage.state.field_18 = 0.699999988079071f;
        g_filter_buffer_storage.state.field_1c = 0.05000000074505806f;
        g_filter_buffer_storage.state.field_20 = 0.05000000074505806f;
        g_filter_buffer_storage.state.field_24 = 0.0f;
        g_filter_buffer_storage.state.field_28 = 0.0f;
        if (g_4670cc.active)
        {
            g_filter_buffer_storage.state.field_34 = 1;
            g_filter_buffer_storage.state.field_38 = 3;
            function_14bc0(1, 0, false);
            function_14b60(1, 0, 1.0f, 0);
            if (g_filter_buffer_storage.state.field_01)
            {
                function_14bc0((short)g_filter_buffer_storage.state.field_38, 0, false);
                if (g_485607 && !g_4858b8) function_14ac0();
                D3DDevice_Clear(0, 0, 0xf0, 0x8080ff, 1.0f, 0);
            }
        }
        real fraction = 0.0f;
        real *override_value = (real *)g_4670cc.index;
        if (override_value)
        {
            if (*override_value < 0.0f) fraction = 0.0f;
            else if (*override_value > 1.0f) fraction = 1.0f;
            else fraction = *override_value;
        }
        else if (g_4670cc.output.value > 0.0f)
        {
            real elapsed = filter_transition_time_289e0() - g_4670cc.start.value;
            if (elapsed < 0.0f) elapsed = 0.0f;
            else elapsed = game_time_get_seconds() - g_4670cc.start.value;
            real ratio = elapsed / g_4670cc.output.value;
            if (ratio < 0.0f) fraction = 0.0f;
            else if (ratio > 1.0f) fraction = 1.0f;
            else fraction = ratio;
        }
        g_filter_buffer_storage.state.progress = function_288e0(fraction);
        if (g_filter_buffer_storage.state.progress > 0.15000000596046448f && g_4670cc.elapsed.value == 0.0f) g_4670cc.elapsed.value = filter_transition_time_289e0();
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
        g_filter_buffer_storage.state.field_2c = pow(g_filter_buffer_storage.state.progress, 3.0f) - 0.25f;
        real c = g_filter_buffer_storage.state.progress * 2.0f - 1.0f;
        real center = 1.0f - c * c;
        g_filter_buffer_storage.state.field_30 = 1.0f - center * center * 0.6600000262260437f;
        function_2a8d0(first_tag, 0, rectangle, rectangle, 0, (color3f const *)((byte *)g_4686cc + 4), 1.0f, false, false, false, false, false, false);
        real first_angle = fade * 0.2666666805744171f, second_angle = fade * 0.20392157137393951f;
        for (long i = 0; i < 3; ++i)
        {
            real phase = 0.0f;
            real started = g_4670cc.elapsed.value;
            if (started != 0.0f)
            {
                phase = filter_transition_time_289e0() - started < 0.0f ? 0.0f : filter_transition_time_289e0() - started;
                real period = (started - g_4670cc.start.value) * 1.100000023841858f + (real)i * 0.5f;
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
            function_29b00(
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
        function_2a8d0(rings_tag, 0, sliding, rectangle, 0, (color3f const *)((byte *)g_4686cc + 4), 1.0f, false, true, false, false, false, false);
        if (g_filter_buffer_storage.state.field_00 || g_filter_buffer_storage.state.field_01)
        {
            g_filter_buffer_storage.state.field_3c = 0.0f;
            g_filter_buffer_storage.state.field_40 = 0;
            g_filter_buffer_storage.state.field_41 = g_filter_buffer_storage.state.field_01;
            g_filter_buffer_storage.state.field_44 = g_filter_buffer_storage.state.field_34;
            function_34420(function_29080, 0, function_298f0, 0, 0);
            g_filter_buffer_storage.state.field_3c = 0.0f;
            g_filter_buffer_storage.state.field_40 = 0;
            g_filter_buffer_storage.state.field_41 = 0;
            g_filter_buffer_storage.state.field_44 = 0;
            function_34420(function_296c0, 0, function_298f0, 0, 0);
            function_2a8d0(slide_tag, 0, 0, 0, -14, (color3f const *)((byte *)g_4686cc + 4), fade, true, false, false, true, true, false);
            function_2a2f0(overlay_tag, fade);
            if (g_filter_buffer_storage.state.field_00)
            {
                g_filter_buffer_storage.state.field_3c = 1.0f;
                g_filter_buffer_storage.state.field_40 = 0;
                g_filter_buffer_storage.state.field_41 = 0;
                g_filter_buffer_storage.state.field_44 = g_filter_buffer_storage.state.field_38;
                function_34420(function_296c0, 0, function_298f0, 0, 0);
                g_filter_buffer_storage.state.field_3c = 2.0f;
                g_filter_buffer_storage.state.field_40 = 1;
                g_filter_buffer_storage.state.field_41 = 0;
                g_filter_buffer_storage.state.field_44 = g_filter_buffer_storage.state.field_34;
                function_34420(function_29370, 0, function_298f0, 0, 0);
            }
        }
        active = g_4670cc.changed;
        g_4670cc.active = 0;
    }
    if (!g_4670cc.index && g_filter_buffer_storage.state.progress == 1.0f)
    {
        memset(&g_4670cc, 0, sizeof(g_4670cc));
        memset(g_4b99b0, 0, sizeof(g_4b99b0));
        return g_4670cc.changed;
    }
    return active;
}

byte g_509414;
byte *g_4c5008;
extern vector3f *g_4687b4;
bool function_3d7c0(long object_index, bool *out);
byte *__stdcall function_3dc90(long object_index);
bool function_32ac0();
void __stdcall function_31f50(long index, point3f const *origin, vector3f const *axis, real *radial, real *axial);
struct s_light_definition_ab;
void function_30ca0(long bit, bool value);
void function_c1930(s_light_definition_ab const *definition, s_light_shape_ab *shape);
void function_c1a80(s_light_frame_ab const *frame, s_light_shape_ab *shape, s_light_definition_ab const *definition);
struct s_visibility_object_lists;
void visibility_object_lists_update_flags(s_visibility_object_lists *lists, long object, bool value, dword flags);
void __stdcall function_2cbc0(bool enabled);
void function_222a0();
void function_4a780();

// retail evaluates the sign test again in each place it uses the magnitude (four diamonds for |x| and |y|)
#define ABSOLUTE_32350(value) ((value) >= 0.0f ? (value) : 0.0f - (value))


/* the light frame a shadow is drawn from (0x47fd18, 0x88 bytes) */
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

/* the light definition it is drawn with (0x47fda0, 0xb8 bytes) */
struct s_shadow_light_definition
{
    byte unknown00[0x20];
    real shadow_fade_length;
    byte unknown24[0x2c - 0x24];
    real near_distance;
    real far_distance;
    byte unknown34[0xb8 - 0x34];
};

/* function_c1a80 writes the whole 0x7c-byte shape record */
struct s_shadow_light_shape
{
    byte unknown00[0x58];
    real width;
    real height;
    byte unknown60[0x7c - 0x60];
};

/* the lighting record of an object (function_3dc90) */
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
#define g_shadow_light (*(s_shadow_light_frame *)g_47fd18)
#define g_shadow_light_definition (*(s_shadow_light_definition *)g_47fda0)

// @retail 0x32350
bool __stdcall function_32350(long index, real input_alpha)
{
    s_shadow_object *object = (s_shadow_object *)((s_scalar_object_header *)g_4e0300->data)[index & 0xffff].object;
    bool result = false;
    real alpha = 0.0f;
    bool special;
    bool eligible = function_3d7f0(index, &alpha, &special);
    alpha *= input_alpha;
    if (eligible && object->parent == NONE && g_4ba020)
    {
        bool object_flag;
        bool matched = function_3d7c0(index, &object_flag);
        if (matched)
        {
            if (!special)
            {
                real axial = object->radius > 0.0002f ? object->radius : 0.0002f;
                real radial = axial;
                s_shadow_lighting const *lighting = (s_shadow_lighting const *)function_3dc90(index);
                bool object_type = object->type != 1;
                if (lighting && lighting->intensity > 0.0f)
                {
                    alpha *= lighting->intensity;
                    if (alpha > 0.09f)
                    {
                        vector3f const *direction = &lighting->direction;
                        function_31f50(index, &object->center, direction, &radial, &axial);
                        g_shadow_light.position = g_shadow_light.endpoint = object->center;
                        g_shadow_light.forward = *direction;
                        function_30bf0(&g_shadow_light.forward);
                        real largest = ABSOLUTE_32350(g_shadow_light.forward.i) > ABSOLUTE_32350(g_shadow_light.forward.j)
                            ? ABSOLUTE_32350(g_shadow_light.forward.i) : ABSOLUTE_32350(g_shadow_light.forward.j);
                        real diameter = axial * 2.0f;
                        real far_distance = (diameter + largest) + axial;
                        real near_distance = (diameter + largest);
                        g_shadow_light_definition.far_distance = far_distance - axial;
                        g_shadow_light_definition.near_distance = near_distance - axial;
                        real shadow_fade_length = radial * 2.0f;
                        g_shadow_light_definition.shadow_fade_length = shadow_fade_length;
                        if (fabs(dot3f_kij(&g_shadow_light.forward, g_4687ac)) < 0.9f)
                            cross3f_staged(&g_shadow_light.forward, g_4687ac, &g_shadow_light.up);
                        else
                            cross3f_staged(&g_shadow_light.forward, g_4687b4, &g_shadow_light.up);
                        function_30bf0(&g_shadow_light.up);
                        s_shadow_light_shape shape;
                        function_c1930((s_light_definition_ab *)&g_shadow_light_definition, (s_light_shape_ab *)&shape);
                        function_c1a80((s_light_frame_ab *)&g_shadow_light, (s_light_shape_ab *)&shape, (s_light_definition_ab *)&g_shadow_light_definition);
                        s_320b0_box box;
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
                        bool visible = function_320b0(&box);
                        if (visible)
                        {
                            byte projections[6 * 0x1bc];
                            short projection_count;
                            g_4858bc = 0;
                            g_shadow_light.opacity = alpha;
                            function_c1d90((s_light_frame_ab *)&g_shadow_light, (s_light_shape_ab *)&shape, (s_light_projection_ab *)projections, &projection_count);
                            function_1320f0(2, 0, projections, projection_count, (byte const *)&box.matrix.position,
                                (real)sqrt(box.radius.i * box.radius.i + box.radius.j * box.radius.j + box.radius.k * box.radius.k),
                                &g_547f88, false, 0, object->bsp_index);
                            s_visibility_object_lists *lists = (s_visibility_object_lists *)&g_54aa68;
                            visibility_object_lists_update_flags(lists, index, false, 0);
                            function_2cbc0(object_type);
                            function_44720();
                            g_4ba018 = 1;
                            g_4ba014 = 0;
                            short object_count = *(short const *)((byte const *)g_54aa68.lists[0] + 4);
                            if (object_count > 0)
                            {
                                g_4c5008 = g_47fda0;
                                g_4ba014 = 0x14;
                                function_30ca0(5, false);
                                function_4a1e0(NONE, (s_view_source *)&g_shadow_light, (s_view_camera *)&shape,
                                    (s_view_flags *)&g_shadow_light_definition, 1.0f, true, 1.0f);
                                function_48ee0((byte const *)&g_shadow_light, (byte const *)&shape, (byte const *)&g_shadow_light_definition);
                                g_485a30 = alpha;
                                function_40e90(0);
                                dword pass_flags = g_4c1a48[2].flags;
                                dword mode_flags = g_4c1a48[1].flags;
                                if (!(bool)((~(pass_flags >> 10)) & 1) && !(bool)((~(mode_flags >> 11)) & 1))
                                {
                                    draw_configured_pass_r18(10);
                                    function_222a0();
                                    draw_render_mode(11);
                                }
                                function_4a780();
                            }
                            g_4ba018 = 0;
                            g_4ba014 = 0;
                            result = true;
                        }
                    }
                }
                g_509413 = 1;
                g_509414 = 0;
            }
            else
            {
                if (g_509413)
                {
                    if (function_32ac0())
                    {
                        g_509414 = 1;
                        g_509413 = 0;
                    }
                    else g_509414 = 0;
                }
                if (g_509414) function_32ce0(index, alpha);
            }
        }
    }
    return result;
}
