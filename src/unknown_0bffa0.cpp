#include "effects.h"
#include "unknown_11c920.h"
#include "unknown_0259d0.h"
#include "unknown_11cc90.h"
#include "camera_storage.h"
#include "globals.h"
#include "data_iterator.h"
#include <string.h>
#include <math.h>

#include "unknown_123b30.h"
#include "unknown_0b68c0.h"
#include "crc.h"
// @flags /O2 /arch:SSE /Gr
#include "projection_storage.h"
#include "normalize3d.h"
#include "vector_products.h"

/* Light pool queries and the shapes copied from definitions and placements. */
s_record_pool *g_4e030c;
#include "light_marks_storage.h"
s_light_marks_storage g_light_marks_storage;


// @retail 0xc0a50
real function_c0a50(point3f const *point, long index, real range, real radius, real const *table)
{
	real x = point->x - g_4b9da0.x;
	real y = point->y - g_4b9da0.y;
	real z = point->z - g_4b9da0.z;
	radius = (real)sqrt((z * z + x * x) + y * y) - radius - table[index];
#define LIGHT_FADE_AB (radius / (range > 0.1f ? range : 0.1f))
	return 1.0f - (LIGHT_FADE_AB < 0.0f ? 0.0f : LIGHT_FADE_AB > 1.0f ? 1.0f : LIGHT_FADE_AB);
#undef LIGHT_FADE_AB
}

struct s_5107e8
{
	bool flag0;
	byte unknown01[3];
	long time4;
	bool flag8;
};

extern s_5107e8 *g_5107e8;
real function_17ca10(real x, short curve);

__declspec(noinline) void function_c0040();

extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)
// @retail 0xc0040
void function_c0040()
{
	data_make_valid_inlined(g_4e030c);
	_ReadWriteBarrier();
	g_5107e8->flag8 = true;
	_ReadWriteBarrier();
	memset(g_4e0310, 0xff, 512 * sizeof(long));
	data_make_valid_inlined((s_record_pool *)g_4e0318);
	_ReadWriteBarrier();
	data_make_valid_inlined((s_record_pool *)g_4e0314);
	_ReadWriteBarrier();
	g_5107e8->flag0 = false;
	g_5107e8->time4 = 0;
}
#pragma function(_ReadWriteBarrier)

void __stdcall function_c2d00(long light_index);
void __stdcall function_c3260(long light_index, bool clear_object_flag);

// @retail 0xc00a0
void function_c00a0()
{
	s_record_pool_iterator iterator;
	iterator.data = g_4e030c;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	byte *light;
	while ((light = data_iterator_next_inlined(&iterator)) != 0)
	{
		if (*(long *)(light + 0x4c) == NONE && *(long *)(light + 0x58) == NONE)
			function_c2d00(iterator.datum_index);
	}
}

// @retail 0xc01c0
void function_c01c0()
{
	s_record_pool_iterator iterator;
	iterator.data = g_4e030c;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	byte *light;
	while ((light = data_iterator_next_inlined(&iterator)) != 0)
	{
		if (*(long *)(light + 0x4c) == NONE)
			function_c3260(iterator.datum_index, true);
	}
}

struct s_light_object_ab
{
	long tag_index;
	dword : 6;
	dword flag6 : 1;
	dword : 25;
};

struct s_light_object_header_ab
{
	byte unknown00[8];
	s_light_object_ab *object;
};

// @retail 0xc1670
void __stdcall function_c1670(long object_index)
{
	s_light_object_ab *object = ((s_light_object_header_ab *)g_4e0300->data)[object_index & 0xffff].object;
	// Preserve the saved pointer for the shared flag-clear exit.
	s_light_object_ab *volatile saved_object = object;
	if (TEST_FIELD_BIT(object->flag6))
	{
		s_record_pool_iterator iterator;
		iterator.data = g_4e030c;
		iterator.index = NONE;
		iterator.datum_index = NONE;
		byte *light;
		while ((light = data_iterator_next_inlined(&iterator)) != 0)
		{
			if (*(long *)(light + 0x58) == object_index)
				function_c3260(iterator.datum_index, false);
		}
	}
	saved_object->flag6 = false;
}

struct s_light_frame_ab
{
    point3f position;
    point3f endpoint;
    real clip_distance;
    point3f field_1c_3;
    vector3f forward;
    vector3f up;
    real radius;
};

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
	byte unknown44[0x84 - 0x44];
	s_light_frame_ab frame;
	byte unknownc8[0xd4 - 0xc8];
	vector3f colour_a;
	vector3f colour_b;
	byte unknownec[0xf8 - 0xec];
	real fade_f8;
	real fade_fc;
	real fade;
	real fade_104;
	real fade_108;
	byte unknown10c[4];
};

struct s_light_cone_ab
{
	real values[5];
};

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
	byte unknown3e[0x58 - 0x3e];
	s_light_cone_ab cone;
};

// @retail 0xc1930
void function_c1930(s_light_definition_ab const *definition, s_light_shape_ab *shape)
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

// @retail 0xc1980
void function_c1980(s_light_placement_ab const *placement, s_light_definition_ab const *definition, s_light_shape_ab *shape)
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

// @retail 0xc18e0
real function_c18e0()
{
	s_5107e8 *globals = g_5107e8;
	real time = (g_510c54->game_time - globals->time4) * g_510c54->rate;
	if (!(1.0f > time))
		time = 1.0f;
	real result = function_17ca10(time, 5);
	if (!globals->flag0)
		result = 1.0f - result;
	return result;
}

__declspec(noinline) bool function_c3110(long index);

// @retail 0xc3110
bool function_c3110(long index)
{
	s_light_ab *light = (s_light_ab *)g_4e030c->data + (index & 0xffff);
	if (light->stamp != g_4e0308)
	{
		light->stamp = g_4e0308;
		return true;
	}
	return false;
}

static inline real light_colour_magnitude_squared(vector3f const *colour)
{
	return colour->i * colour->i + colour->j * colour->j + colour->k * colour->k;
}

// @retail 0xc3140
bool function_c3140(long index)
{
	s_light_ab *light = (s_light_ab *)g_4e030c->data + (index & 0xffff);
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

// @retail 0xc19f0
void function_c19f0(long light_index, s_light_shape_ab *shape)
{
	s_light_ab *light = &((s_light_ab *)g_4e030c->data)[light_index & 0xffff];
	s_light_definition_ab *definition = (s_light_definition_ab *)g_4e3b44[light->tag_index & 0xffff].bytes;
    s_light_placement_ab *placement;
    bool from_definition = true;
    if (light->scenario_index != NONE)
    {
        placement = &((s_light_scenario_ab *)g_4e0350)->lights[light->scenario_index];
        if (placement->unknown3e[0] & 1)
            from_definition = false;
    }
    if (from_definition)
        function_c1930(definition, shape);
    else
        function_c1980(placement, definition, shape);
	switch (shape->kind)
	{
	case 1: shape->cone.values[2] = 0.0f; break;
	case 3: shape->cone.values[0] = 0.0f; break;
	}
}

// @retail 0xc38e0
long function_c38e0(short name_index)
{
	long result = NONE;
	if (name_index >= 0 && name_index < 0x280)
	{
		s_record_pool *array = g_4e030c;
		s_light_scenario_ab *scenario = (s_light_scenario_ab *)g_4e0350;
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


extern real const g_4405f0[] = { 20.0f, 15.0f, 10.0f, 5.0f, 0.0f };
extern real const g_440604[] = { 15.0f, 10.0f, 7.0f, 3.0f, 0.0f };
extern real const g_440618[] = { 2.5f, 2.0f, 1.5f, 1.0f, 0.5f };
extern real const g_44062c[] = { 2.5f, 2.0f, 1.5f, 1.0f, 0.5f };
extern real const g_440640[] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };

static __forceinline real light_distance_fade_ab(s_light_ab *light, long index, real range, real const *table)
{
    return function_c0a50(&light->fade_centre, index, range, light->fade_radius, table);
}

// @retail 0xc12d0
void function_c12d0(long light_index)
{
    s_light_ab *light = &((s_light_ab *)g_4e030c->data)[light_index & 0xffff];
    s_light_definition_ab volatile *definition = (s_light_definition_ab *)g_4e3b44[light->tag_index & 0xffff].bytes;
    light->fade = light_distance_fade_ab(light, definition->fade_distance, 10.0f, g_4405f0);
    light->fade_f8 = light_distance_fade_ab(light, definition->fade_colour, 5.0f, g_440604);
    light->fade_fc = light_distance_fade_ab(light, definition->fade_colour, light->fade_radius, g_440618);
    light->fade_104 = light_distance_fade_ab(light, definition->fade_range, 1.0f, g_44062c);
    light->fade_108 = light_distance_fade_ab(light, 0, light->fade_radius * 0.5f, g_440640);
    if (light->fade_f8 > light->fade) light->fade_f8 = light->fade;
    if (light->fade_f8 < light->fade_104) light->fade_104 = light->fade_f8;
}

bool function_31520(long index);

// @retail 0xc3950
long function_c3950(long object_index, long *indices, long maximum)
{
    long count = 0;
    if (object_index != NONE)
    {
        s_record_pool_iterator iterator;
        iterator.data = g_4e030c;
        iterator.index = NONE;
        iterator.datum_index = NONE;
        while (data_iterator_next_inlined(&iterator))
        {
            long index = iterator.datum_index;
            s_light_ab *light = &((s_light_ab *)iterator.data->data)[index & 0xffff];
            if (light->tag_index != NONE)
            {
                s_light_definition_ab *definition = (s_light_definition_ab *)g_4e3b44[light->tag_index & 0xffff].bytes;
                if (function_31520(index) && (definition->flags & 0x20) && (definition->flags & 0x40000) && count < maximum)
                    indices[count++] = index;
            }
        }
    }
    return count;
}


struct s_bsp3d;
extern s_bsp3d *g_4e033c;
long function_14a280(s_bsp3d *bsp, long index, point3f *point);
real function_30bf0(vector3f *vector);

static __forceinline void point_add_scaled_c35a0(point3f const *point, vector3f const *vector, real scale, point3f *result)
{
    result->x = point->x + vector->i * scale;
    result->y = point->y + vector->j * scale;
    result->z = point->z + vector->k * scale;
}

/* scales v to unit length and returns its old length, or 0 for a vector too short to normalize */
static inline real direction_normalize_c0840(vector3f *v)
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

/* steps along the segment from start to end, doubling the step up to 0.1, until a point lies in a
   BSP leaf with a cluster: that point and its distance along the segment */
// @retail 0xc0840
bool function_c0840(point3f const *start, point3f const *end, point3f *out, real *distance)
{
    bool result = false;
    real travelled = 0.0f;
    real step = 0.001f;
    vector3f direction;
    scaled_difference3f(start->n, end->n, 1.0f, direction.n);
    real length = direction_normalize_c0840(&direction);
    if (length > 0.0f)
    {
        s_bsp3d *bsp = g_4e033c;
        while (!result && length > travelled)
        {
            point3f point;
            point_add_scaled_c35a0(start, &direction, travelled, &point);
            if (g_4686c4 != NONE)
            {
                long leaf = function_14a280(bsp, 0, &point);
                short cluster = leaf != NONE ? *(short *)(*(byte **)((byte *)g_4e0348 + 0x30) + leaf * 8) : NONE;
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
real function_13b390(void const *function, real input, real range);
real function_13bb90(s_tag_data const *function, real input, real range);
dword function_13bc00(s_tag_data const *function, real input);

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
// @retail 0xc0b00
void function_c0b00(s_light_animation_ab const *animation, long seed, real range, real *intensity, vector3f *colour, real *pair)
{
    real time;
    if (animation->flags & 1)
        time = g_510c54->game_time * g_510c54->rate;
    else
        time = (((seed * 0x1387) & 0x7fffffff) % (60 * g_510c54->field_2_3) + g_510c54->game_time) * g_510c54->rate;
    if (animation->intensity_count > 0)
    {
        byte *function = animation->intensity;
        real value = function_13b390(function, time, range);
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
        dword value = function_13bc00(function, function_13b390(function, time, range));
        colour->i = (real)(((value >> 16) & 0xff) * colour->i * (1.0f / 255.0f));
        colour->j = (real)(((value >> 8) & 0xff) * colour->j * (1.0f / 255.0f));
        colour->k = (real)((value & 0xff) * colour->k * (1.0f / 255.0f));
    }
    if (animation->pair_count > 0)
    {
        byte *function = animation->pair;
        pair[0] = function_13bb90((s_tag_data *)function, time, range);
        pair[1] = function_13bb90((s_tag_data *)(function + 8), time, range);
    }
}
#pragma inline_depth()


// @retail 0xc15a0
void function_c15a0()
{
    s_record_pool *array = g_4e030c;
    long index = data_datum_index(array, function_16bc00(array, 0));
    while (index != NONE)
    {
        s_light_ab *light = &((s_light_ab *)array->data)[index & 0xffff];
        if (light->flags & 2)
            function_c12d0(index);
        index = data_datum_index(array, data_find_index(array, index == NONE ? 0 : (index & 0xffff) + 1));
    }
}

extern point2f *g_468774;

static inline real dot_product_c1a80(vector3f const *a, vector3f const *b)
{
    return a->k * b->k + a->j * b->j + a->i * b->i;
}

/* result = first x second; the second operand comes first */
static inline void cross_product_c1a80(vector3f const *second, vector3f const *first, vector3f *result)
{
    real k = first->i * second->j - first->j * second->i;
    real j = first->k * second->i - first->i * second->k;
    real i = first->j * second->k - first->k * second->j;
    result->i = i;
    result->j = j;
    result->k = k;
}

static inline void advance_along_vector_c1a80(point2f const *point, vector2f const *vector, real scale, point2f *result)
{
    result->x = vector->i * scale + point->x;
    result->y = vector->j * scale + point->y;
}

/* result = value scaled by the frame's radius */
static inline void scale_by_frame_c1a80(real value, s_light_frame_ab const *frame, real *result)
{
    *result = value * frame->radius;
}

// @retail 0xc1a80
void function_c1a80(s_light_frame_ab const *frame, s_light_shape_ab *shape, s_light_definition_ab const *definition)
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
        scale_by_frame_c1a80(shape->sphere.radius_a, frame, &shape->sphere_render.radius_a);
        scale_by_frame_c1a80(shape->sphere.radius_b, frame, &shape->sphere_render.radius_b);
        shape->sphere_render.radius = shape->sphere_render.radius_a > shape->sphere_render.radius_b ? shape->sphere_render.radius_a : shape->sphere_render.radius_b;
    }
    else
    {
        cone = (s_render_cone *)&shape->cone_render;
        vector3f *direction = &cone->direction;
        vector3d_from_points3d(&frame->position, &frame->endpoint, &cone->direction);
        cone->distance = dot_product_c1a80(&frame->forward, &cone->direction);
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
            byte *bitmap = g_4e3b44[definition->bitmap_index & 0xffff].bytes;
            byte *image = *(byte **)(bitmap + 0x48);
            cone->aspect = (real)*(short *)(image + 6) / (real)*(short *)(image + 4) * cone->aspect;
        }
        if (shape->kind == 1)
        {
            cone->slope.i = g_468774->x;
            cone->slope.j = g_468774->y;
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
        advance_along_vector_c1a80(&cone->size, &cone->slope, cone->far_distance, &cone->far_size);
        point_add_scaled_c35a0(&frame->position, direction, cone->far_distance, &cone->endpoint);
    }
    cross_product_c1a80(&frame->up, &frame->forward, &shape->left);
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

/* in unknown_241620.cpp, so that only link-time code generation inlines it */
bool lights_engine_enabled(bool respect_engine);

/* whether a light's shape covers anything */
static __forceinline bool light_shape_visible_c17f0(s_light_shape_ab const *shape)
{
    if ((short)shape->kind == 0)
        return shape->sphere_render.radius > 0.0001f;
    if (shape->cone_render.far_distance > 0.0001f &&
        shape->cone_render.far_width * shape->cone_render.far_width + shape->cone_render.far_height * shape->cone_render.far_height > 0.0001f * 0.0001f)
        return true;
    return false;
}

// @retail 0xc17f0
bool function_c17f0(long light_index, s_light_shape_ab *shape, bool respect_engine)
{
    bool result = false;
    s_light_ab *light = &((s_light_ab *)g_4e030c->data)[light_index & 0xffff];
    s_light_definition_ab *definition = (s_light_definition_ab *)g_4e3b44[light->tag_index & 0xffff].bytes;
    bool enabled = true;
    if (!(definition->flags & 0x100))
        enabled = lights_engine_enabled(respect_engine);
    if (g_5107e8->flag8 && enabled && (light->flags & 2))
    {
        function_c19f0(light_index, shape);
        function_c1a80((s_light_frame_ab *)((byte *)light + 0x84), shape, definition);
        result = light_shape_visible_c17f0(shape);
    }
    return result;
}

// @retail 0xc35a0
bool function_c35a0(long light_index, point3f *corners)
{
    s_light_ab *light = &((s_light_ab *)g_4e030c->data)[light_index & 0xffff];
    s_light_frame_ab *frame = (s_light_frame_ab *)((byte *)light + 0x84);
    s_light_shape_ab shape;
    bool result = false;
    if (function_c17f0(light_index, &shape, true))
    {
        long order[4];
        real far_width = (real)(shape.cone.values[4] * shape.cone_render.slope_x * 2.0f) + shape.cone_render.width;
        real far_height = shape.cone_render.aspect * far_width;
        vector3f direction = shape.cone_render.direction;
        function_30bf0(&direction);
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
            point_add_scaled_c35a0(&near_points[i], &shape.left, (real)(x * shape.cone_render.width), &near_points[i]);
            point_add_scaled_c35a0(&far_points[i], &shape.left, (real)(x * far_width), &far_points[i]);
            point_add_scaled_c35a0(&near_points[i], &frame->up, (real)(y * height), &near_points[i]);
            real far_y = (real)far_height * y;
            point_add_scaled_c35a0(&far_points[i], &frame->up, far_y, &far_points[i]);
        }
        memcpy(corners, near_points, sizeof(near_points));
        memcpy(corners + 4, far_points, sizeof(far_points));
        result = true;
    }
    return result;
}


void function_1df080(point3f const *points, long count, point3f *center, real *radius);

// @retail 0xc2c50
void function_c2c50(long light_index)
{
    s_light_ab *light = &((s_light_ab *)g_4e030c->data)[light_index & 0xffff];
    s_light_shape_ab shape;
    function_c19f0(light_index, &shape);
    if ((short)shape.kind == 0)
    {
        light->fade_centre = *(point3f *)((byte *)light + 0x18);
        light->fade_radius = light->radius;
    }
    else
    {
        point3f corners[8];
        if (function_c35a0(light_index, corners))
            function_1df080(corners, 8, &light->fade_centre, &light->fade_radius);
        else
        {
            light->fade_radius = 0.0f;
            light->fade_centre = *g_468788;
        }
    }
}

#include "object_markers.h"

struct s_first_person_marker;
short first_person_weapon_get_markers(long weapon_index, long marker_name, s_first_person_marker *markers, short count);
bool function_3e9c0(long object_index);
long function_b8c40(long object_index, short entry_index);
bool function_2dba0(long tag, bool alternate, long kind, long index, long marker_index, point3f const *position, vector3f const *direction, color3f const *color, real alpha, real amount, real scale);
void function_42850(long object_index, long tag_index, point3f const *position,
    vector3f const *first, vector3f const *second, real scale, real width,
    vector3f const *third);
byte g_55e708;

#define PIN(x, low, high) ((x) < (low) ? (low) : ((x) > (high) ? (high) : (x)))

/* for a light whose flag is set: the definition's first tag at each of its object's markers (at most one)
   or at the light itself, then its second tag with the clamped opacity; the object marker query reads the
   object index again into its own local */
// @retail 0xc3340
void __stdcall function_c3340(long light_index, long unused)
{
    long absolute_index = light_index & 0xffff;
    byte *light = g_4e030c->data + absolute_index * 0x110;
    byte *definition = g_4e3b44[*(long *)(light + 4) & 0xffff].bytes;
    if (function_31520(light_index) && (light[2] & 2))
    {
        if (*(long *)(definition + 0x94) != NONE)
        {
            if (*(short *)(light + 0x54) != NONE)
            {
                byte *object = *(byte **)(g_4e0300->data + (*(long *)(light + 0x4c) & 0xffff) * 12 + 8);
                long marker_name = function_b8c40(*(long *)(light + 0x4c), *(short *)(light + 0x54));
                s_object_marker markers[2];
                long count = 0;
                if (object[0xaa] == 2 && *(long *)(object + 0x14) != NONE)
                    count = first_person_weapon_get_markers(*(long *)(light + 0x4c), marker_name,
                        (s_first_person_marker *)markers, 1);
                if (!count)
                {
                    long object_index = *(long *)(light + 0x4c);
                    count = function_b8d30(object_index, marker_name, markers, 2, false);
                }
                if (count > 1)
                {
                    if (!g_55e708)
                        g_55e708 = 1;
                    count = 1;
                }
                s_object_marker *marker = markers;
                long i = 0;
                while (i < count)
                {
                    function_2dba0(*(long *)(definition + 0x94), function_3e9c0(*(long *)(light + 0x4c)), 2, absolute_index, i, &marker->matrix.position, &marker->matrix.forward, (color3f *)(light + 0xd4), 1.0f - *(real *)(light + 0xc8), *(real *)(light + 0xd0), 1.0f);
                    ++i;
                    ++marker;
                }
            }
            else
                function_2dba0(*(long *)(definition + 0x94), function_3e9c0(*(long *)(light + 0x4c)), 2, absolute_index, 0, (point3f *)(light + 0x84), (vector3f *)(light + 0xac), (color3f *)(light + 0xd4), 1.0f - *(real *)(light + 0xc8), *(real *)(light + 0xd0), 1.0f);
        }
        if ((light[2] & 2) && *(long *)(definition + 0xa0) != NONE)
        {
            real opacity = PIN((1.0f - *(real *)(light + 0xc8)) * *(real *)(light + 0xd0), 0.0f, 1.0f);
            function_42850(*(long *)(light + 0x4c), *(long *)(definition + 0xa0),
                (point3f *)(light + 0x84), (vector3f *)(light + 0xac), (vector3f *)(light + 0xb8),
                1.0f, opacity, (vector3f *)((byte *)g_4686cc + 4));
        }
    }
}

// @retail 0xc28b0
void function_c28b0(long light_index)
{
    s_light_ab *light = &((s_light_ab *)g_4e030c->data)[light_index & 0xffff];
    s_light_definition_ab *definition = (s_light_definition_ab *)g_4e3b44[light->tag_index & 0xffff].bytes;
    s_light_shape_ab shape;
    function_c19f0(light_index, &shape);
    if ((short)shape.kind == 0)
    {
        real radius = (definition->flags & 2) ? shape.sphere.radius_a :
            (shape.sphere.radius_a > shape.sphere.radius_b ? shape.sphere.radius_a : shape.sphere.radius_b);
        radius *= definition->radius_scale;
        radius = radius > definition->minimum_radius ? radius : definition->minimum_radius;
        if (light->frame.clip_distance > 0.0f)
        {
            light->centre = light->frame.field_1c_3;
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
        function_c1a80(&light->frame, &shape, definition);
        real width = shape.cone.values[4] * shape.cone_render.slope_x * 2.0f + shape.cone_render.width;
        real height = shape.cone_render.aspect * width;
        real side = dot3f(&shape.left, &shape.cone_render.direction);
        real side_sign = side >= 0.0f ? 1.0f : -1.0f;
        real up = dot3f(&shape.cone_render.direction, &light->frame.up);
        real up_sign = up >= 0.0f ? 1.0f : -1.0f;
        vector3f unit = shape.cone_render.direction;
        function_30bf0(&unit);
        point3f corner;
        corner.x = g_468788->x + unit.i * shape.cone.values[4];
        corner.y = g_468788->y + unit.j * shape.cone.values[4];
        corner.z = g_468788->z + unit.k * shape.cone.values[4];
        point_add_scaled_c35a0(&corner, &shape.left, side_sign * width * 0.5f, &corner);
        point_add_scaled_c35a0(&corner, &light->frame.up, up_sign * height * 0.5f, &corner);
        real radius = (real)(sqrt(corner.z * corner.z + corner.y * corner.y + corner.x * corner.x) * definition->radius_scale);
        radius = radius > definition->minimum_radius ? radius : definition->minimum_radius;
        if (light->frame.clip_distance > 0.0f)
        {
            light->centre = light->frame.field_1c_3;
            light->radius = radius;
        }
        else
        {
            light->centre = light->frame.position;
            light->radius = radius;
        }
        light->location_point = light->centre;
    }
    function_c2c50(light_index);
}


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
    bool flag84, flag85;
    byte unknown86[2];
    real depth;
    bool flag8c;
    byte unknown8d[3];
    byte frustum[0x108];
    long point_count;
    point2f points[4];
};
struct s_frustum_1648d0;
struct s_camera_163db0;
extern box2f *g_4687dc;
void function_11f5f0(box2f *bounds, point2f const *points, long count);
void function_141590(transform4x3f const *in, transform4x3f *out);
bool function_163db0(s_camera_163db0 const *camera, long identifier, box2f const *rectangle, s_frustum_1648d0 *result);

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
    vector3f transformed;
    transformed.i = matrix->forward.k * vk + matrix->forward.j * vj + matrix->forward.i * vi;
    transformed.j = matrix->left.k * vk + matrix->left.i * vi + matrix->left.j * vj;
    transformed.k = matrix->up.k * vk + matrix->up.i * vi + matrix->up.j * vj;
    real scale = -1.0f / transformed.k;
    result->x = scale * transformed.i;
    result->y = scale * transformed.j;
}

// score 290 (was 290; 315 before round 79; 482 before round 68; m3 lane 2 r79 and m3 lane 8 r164 notes at the end): (513 before round 91) the entry pointer's base (+0x4c), the direction cursor and the table stores
// now agree; retail stores the +radius vertex group first (so 1.0 lands in XMM2, not XMM1) and
// computes each projection's forward row first. Kept: the file's cross helper for both crosses
// (it sets the +0x4c base; the shared cross3f for the forward one gives +0x50), normalize3d for
// the left vector, depth copied from the shape field, an aggregate vertex table, the point and
// dot helpers with a plane3f for the plane, one negate helper for both up vectors. Tried: term
// and row orders in the projection (identical); y stored before x with each component
// declaration order 551-571; the radius field at each table use 645; a named negative radius 574.
// Round 64: the face table declared before the direction table 513 (kept; retail stores the rest of the
// faces before the directions). The projection helper through a local vector (rows forward, left, up)
// 511 with retail's x-first rows, -1.0 in XMM7 and the +radius vertex group first (the top matches to
// the first cross product); with y stored first 511; also the left.i product reversed 511; parenthesised
// rows 576; y first with parentheses 579; normalize_inline for the left vector 581 (alone), 586/587
// with the local vector; the shared cross3f for the left vector 570, 528 with the local vector; the
// other table orders 549-568. Next: the local vector plus retail's cross-product loads (up loaded into
// registers, up.i twice) and the normalize's i, k, j product order.
// Round 109: VC re-sorts each projection row (retail x = (forward.j vj + forward.i vi) + forward.k vk,
// z = (up.k vk + up.i vi) + up.j vj; ours x = (k + i) + j, z = (i + j) + k). A local vector with the
// rows through dot3f/dot_product_c1a80/dot3f(v first) 587/587/588; the scale through vector3f_scale
// 714; the up row computed first 513 (identical).
// Round 88: projection through a local vector of the three rows 619; depth stored first and the
// radius read back from it 611; the entry pointer before the bounds copy 511 (retail's store order
// there, two points: not kept); point3f vertex table 513 (identical); named 0 - radius 587.
// Round 73: the projection through the existing 0x1427f0 transform 1211 (kept out of line, also with a
// __forceinline declaration); cross-product operand orders 513 (identical: canonicalised); the
// cross product stored straight to the result 581 (0xc1a80 stops matching); the local-vector projection
// again 511: then the tables agree and the first cross product's loads (retail loads up.i, up.j and the
// reference into registers) and normalize3d's product order are next. Vertex forms with 0 - radius, a
// negative-radius local before or after radius, const radius: our -radius group stays first (harness).
// Round 91 (lane 7): kept the projection rows in a `vector3f transformed` plus the shared
// cross3f_staged for both crosses (the file's twin with swapped operands) 482: the top matches
// retail to the first cross product. Before that: the vertex copied into a local vector 622, with
// the rows too 619; rows alone 511; rows with normalize_inline 587; with cross3f for the left cross
// 537, also normalize_inline 419 (retail's length, 298 aligned). On 482: rows in retail's or natural
// term order 482/482 (canonicalised); y stored first 480; normalize_inline 575; rows through dot3f
// 605; the forward cross's i row with its operands swapped (diagnostic) 482. Left: the first cross
// folds up.i/up.j where retail loads them, normalize3d's sum (j, i, k against i, k, j), the forward
// cross's i-row loads, and the projection rows.
// Round 175 (one-file LTCG harness, exact here; plain where marked): a face row pointer for the four
// projections 481 (plain); a const matrix pointer for them 486, both 483; up / left vector pointers in
// the sphere arm 620/630 (with the face and/or matrix pointer 619-636); a plane pointer for the normal
// and distance 543; depth from the radius local 607; the projections as a corner loop 529 (plain),
// with depth from the radius 610; the projection's vector as one aggregate copy 624 (2892 bytes); one scale
// local for both projection scales 500; the inner scale named `inverse` 482 (identical); the scale as
// three divides 599. Diagnostic: dead initialised locals change it by count alone (+1..+12:
// 479/479/539/315/483/480/480/480/479/479/483/483, any position); +4 gives 2826 bytes and fixes most of
// the projection rows, so a natural form with that many more symbols is the lead.
// Round 68 (lane 12): the cone arm's four bounds values as named locals, each used for the bounds and two
// corners, 315 (2826 bytes; kept): the first cross now loads up/reference as retail, leaving register
// permutations, normalize3d's j, i, k sum and the projection rows' term order. On 315: the bounds in
// x0, y0, x1, y1 order (retail's store order) or after the corners 315/315; plane written through a plane
// pointer 543 (with corner order 543); normalize_inline 567; cross3f for the left cross 526, with
// normalize_inline 541; depth from the radius local 556; reference selected before the negate 498;
// unused-local probes +1/+2/+3/+4/+8/+12 483/480/480/480/483/467 (diagnostic). Before the named values:
// bounds in corner order alone 482.
// Round 133 (m3 lane 6, fast with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0; aligned counts from a difflib
// alignment, control 279): retail's left normalization loads k, j, i (normalize3d's loads) but sums i*i + k*k then
// j*j (normalize_inline's sum). normalize_inline 567 (2806 bytes, aligned 450: sum right, loads k, i, j); the
// existing 0x30bf0 called 695 (2734 bytes: stays a call); a one-caller normalize with the sum spelled
// i*i + k*k + j*j 315 (identical to normalize3d: the unparenthesised sum is re-sorted), i*i + (j*j + k*k) 568
// (aligned 448), (i*i + k*k) + j*j 567 (aligned 450).
// Round 136 (m3 lane 5, fast with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0): an instruction-shape histogram against
// retail shows the same shapes except 7 fewer `movss x, [m]`, 6 more `mulss x, [m]`, 4 more `movaps` and the x87 sum's
// stack order: no block is missing, only which operand folds. Half extents as width*scale then `*= 0.5f` 603 (2773 bytes);
// extents read first, scale after, `*=` steps 315 (same code); bounds stored after the corners in retail's x0, y0, x1, y1
// order 315 (aligned 279 -> 276); both 603; extents-first with bounds last 315; centre read into named x/y 568; plane
// distance through dot3f 315; depth stored after has_plane 377.
// Lane 17 r36 (fast): the file's direction_normalize_c0840 for the left vector 315 (same code as normalize3d: our
// scale keeps left.i in XMM5 from the cross where retail reloads it); reference picked by a ternary copy 647 (2793
// bytes); scale stored before position 331; orthogonal/has_plane stored after the matrix 589; the count as an
// if/else 323. Original body restored.
// Round 61 (m3 lane 10, fast): in the cone arm retail stores the four points, then the bounds as x0, y0, x1, y1,
// then the point count, and divides for the scale only after the centre projection: the bounds stores moved after
// the points in that order 315 (retail's store sequence there, same count); on it the far edges as `half + centre`
// 315; the scale computed before the centre projection 601 (2776 bytes); the edges declared x0, y0, x1, y1 315,
// with the far edges as `half + centre` 315. Retail's normalize sums i, k, j (normalize_inline's grouping, which
// earlier rounds found worse overall).
// Round 79 (m3 lane 9, plain): the plane distance as dot(plane point, normal) 290 (kept, 2830 bytes: the dot's
// loads and products are now retail's; left: the plane point is computed x, z, y where retail computes y, z, x,
// and the distance is stored through [esi + 0x80] where retail stores through the normal's pointer). Before it
// (315): the normal copied before the plane point 564. On 290: a plane3f pointer for n and d 543; plane point
// declared at the cone arm's top 290; the point scaled by the shape's offset field 554; projection products
// written point-first 290 (same code); the left vector through direction_normalize_c0840 290 (same code).
// Round 82 (m3 lane 16, fast with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0): the plane distance as dot(normal,
// plane point) 315 (2826 bytes); one `offset` local for the plane offset, has_plane, depth and scale 486 (2807 bytes);
// `orthogonal = has_plane = false` 292; half extents as `width * 0.5f * scale` 290 (same code); the centre point declared
// at the cone arm's top 290 (same code). Retail stores the plane distance through the plane's own pointer ([ecx + 0xc]).
// Round 81 (m3 lane 9, fast): the first cross through the file's cross_product_c1a80 (operands swapped) 290 (same
// code); both crosses through it 433 (2821 bytes); only the second 433; a one-caller cross with the i term written
// `b->k * a->j` (diagnostic, removed) 290 (same code: the operands re-sort; retail's first cross differs only in
// xmm colours, ref.i/ref.j/ref.k in xmm1/xmm4/xmm1 where ours has xmm4/xmm3/xmm4); a one-caller plane-point add
// computing y, z, then x as `scale * v->i` (diagnostic, removed) 297 (retail computes x last as `movaps xmm0,
// scale; mulss xmm0, [forward.i]` but in xmm0, y/z in xmm1/xmm2).
// Round 82 (m3 lane 16, fast with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0): the plane distance as dot(normal,
// plane point) 315 (2826 bytes); one `offset` local for the plane offset, has_plane, depth and scale 486 (2807 bytes);
// `orthogonal = has_plane = false` 292; half extents as `width * 0.5f * scale` 290 (same code); the centre point declared
// at the cone arm's top 290 (same code). Retail stores the plane distance through the plane's own pointer ([ecx + 0xc]).
// M3 lane 12 r90 (fast, base 290, masked 126): the projection's sum rows grouped, forward (j + i) + k, k + (j + i), (i + j) + k 561/561/561 (2815); left (i + k) + j, j + (i + k) 562/562;
// up (i + k) + j, j + (k + i) 561/561; forward and left 600; all three 554/554. The half extents with the scale inline twice 580, width read first 580, extents read then scaled 600, with the bounds after the
// points 600. Bounds stored after the points in x0, y0, x1, y1 order 290 (masked 119), the edges computed x0, y0, x1, y1 290 (masked 123), both 290 (masked 115); depth operands swapped 290. Diagnostics (identity chains
// in the helper, reverted): on the matrix 1-7 links 585/580/585/580/585/580/585, on the point 484/479/484/479/484/479/484.
// Round 148 (m3 lane 5, fast with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0; aligned 199): a one-caller normalize scaling as `inverse * i`, `j * inverse`, `k * inverse` (retail's
// product shapes) with dot3f 290, length_sq3f 290, the sum i, j, k 290, k, j, i 290 (same code each: product operands re-sort); with double products 463 (2817 bytes). Dead locals +13..+20
// at the loop top 470/470/466/466/466/467/467/472 (diagnostic). After the normalize retail reads left.j and left.k before up.*, and up.* before left.i; ours reads up.* first.
// Directions as `real [6][3]` 290; the 0x11f5f0 count as a constant 4 600 (2777 bytes). Lead, gains too small to keep: `entry` declared before `bounds` 288 (aligned 198); in the cone arm
// `entry = entries; memset(entry, 0, sizeof(*entry));` 290 but aligned 181: the loop tail after 0x141590 becomes retail's (entry reloaded into ECX, the cursors' slots); both 288, aligned 180.
// Round 56 (m3 lane 15, plain; masked = aligned diff with stack offsets and registers masked, 137 here): rows in stages (forward j, i, k; left i, k, j; up k, i, j) as retail's sum trees,
// x first 573 (2801 B, masked 167), y first 571 (2803 B, masked 174); plain rows with y stored first 299 at retail's 2840 B (masked 154); the reference as a ternary 643 (2797 B), as if/else
// 574 (2822 B). Harness with the 0x11f5f0, 0x141590, 0x163db0 files and the ballast is not exact (414 for 290): source term order is canonicalised (same code in five orders).
// Round 59 (m3 lane 15, fast, base 290): the plane normal copied before the plane point 560 (2817 B); the projection's matrix scale in a named local
// for its test and divide 521 (2809 B); the cone reciprocal from `entry->plane_offset` 562 (2815 B); chained flag stores 290 (same code); the cone depth
// summed from `entry->plane_offset` 291; at the first difference (+0x33, retail's memset `lea edi` inside the bounds copy) `memset(&entries[i], ..)`
// before the entry pointer 628 (2821 B). Retail divides for the cone scale after the centre projection, with 1.0 in XMM6 (ours XMM4).
// Statement walk against retail (f1E, base r709, 2840 bytes): no logic or structure difference. Checked: count 6/1 and the
// `i < *count` reload (0xc1da5-0xc1dc1, 0xc287e); entry stride 0x1bc and memset (0xc1e1c); the eight vertices (0xc1eb0-0xc1f57),
// six faces (0xc1f67-0xc1fcf) and six directions (0xc1fd6-0xc206f); depth = radius, orthogonal/has_plane cleared (0xc1ea9,
// 0xc2078, 0xc207b); up = -direction, reference g_4687a8 or g_4687ac for i == 1 or 3 (0xc20bc-0xc20e2); left = up x reference
// and forward = left x up (0xc20e2-0xc213c, 0xc21b0-0xc21fb); normalize skipped for |len| < 1e-4 (0xc216e-0xc2172); four
// projections through faces[i][0..3] (-1 / z, scale test against 1.0) into points[0..3], count 4, 0x11f5f0 (0xc2577); cone arm:
// count 1, forward = shape->left, left = frame->up, up = -frame->forward, orthogonal = (kind == 1), has_plane = offset > 0,
// plane n = frame->forward and d = n . (origin + offset * forward), depth = far_distance + offset, centre projection, half
// extents = size * (1 / offset) * 0.5, corners x0y0 x1y0 x1y1 x0y1, bounds x0 x1 y0 y1 (0xc258f-0xc2820); tail flags,
// 0x141590 (matrix -> ecx, inverse -> eax), 0x163db0 (0xc282a-0xc285f). The only differences are rounding-level:
// retail sums the length as (i*i + k*k) + j*j (ours (j*j + i*i) + k*k), and the projection rows as forward (j, i, k),
// left (i, k, j), up (k, i, j) (ours forward (k, i, j), left (j, k, i), up (j, i, k)); everything else left is
// operand folding and register colours. Callers 0x31c80 (184) and 0x32350 (448) and callees unchanged by this note.
// Permuter, 30 minutes (11-06): 277 only with the sphere radius read through a volatile pointer and word casts. Not kept.
// Round 160 (m3 lane 5, fast with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0): the cone plane through an inline (plane, normal, point)
// helper storing d through the plane pointer 563 (2795 bytes); cone bounds after the points in x0, y0, x1, y1 order with the far edges
// as `half + centre` 290 (masked aligned 126 -> 115); the projection's component locals renamed x/y/z 290 (identical); a face-row
// pointer for the four sphere projections 481 (2814 bytes); a `points` pointer local for the projections and the bounds call 555
// (2798 bytes). Retail's sphere arm sums the projection's forward row (j, i, k) but its cone arm (k, j, i): per-instance order.
// Round 97 (m3 lane 9, fast with 0xc1a80/0x141590/0x163db0/0x11f5f0; aligned in brackets, base [273]): the four sphere projections as a
// corner loop 528 (2810 bytes) [405]; a direction pointer for the negate 290 (same code); the sphere test in a bool 479 (2814) [293]; a
// matrix pointer set after the memset and passed to 0x141590 479 (2814) [293]; a points pointer for the cone corners 479 (2814) [288];
// the orthogonal test with the kind cast to short 599 (2778); the cone width and height read into named locals 576 (2800); the far
// distance in a named local 580 (2796); the sphere point count in a short local 575 (2801). As before, any added local moves the
// projection rows and the length; none below 290. Body unchanged.
// Round 161 (m3 lane 6, fast with 0xc1a80/0x141590/0x163db0/0x11f5f0, all matched): in the sphere arm the two flag clears
// before the depth 352; the reference picked before the up negate 508 (2828 bytes); the matrix scale stored before its
// position 306; the position and scale stored before the up negate 517 (2840 bytes); the tail flags as 84, 85, 8c 290
// (same code); the first three re-measure listed forms. New on top: has_plane as `0.0f < offset` 290 (same code); the cone
// corners read back from the bounds fields 290 (same code); the sphere depth stored right after the radius read 310.
// Body unchanged.
// Round 84 (m3 lane 1, fast with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0, 290 as the full check; aligned and masked aligned counts in brackets,
// base [199, 81]): r148's lead (`entry` declared before `bounds` with the cone arm's `entry = entries; memset(entry, 0, sizeof(*entry));`) re-measured
// 288 [180, 71]; new: those two with the cone bounds stored after the points as x0, y0, x1, y1 288 [178, 67] (everything up to the first cross and the
// loop tail are then retail's; only float operand folding, the length sum and the projection rows are left; two points, not kept:
// build/r84/lead-0xc1d90-288.patch); that with the far edges as `half + centre` 288 [178, 67] (same code); the cone-arm form with the bounds order,
// with or without the far edges, 290 [179, 68]; `entry` first with the bounds order and far edges 288 [196, 76]. Diagnostic on the 288 form: dead
// initialised locals +1..+8 at the top 477/478/478/482/481/481/477/477 (2809-2814 bytes) [189-196]: no symbol-count phase is nearer than the current
// one. On the 288 form: the reference as a pointer chosen by a ternary 701 (2749 bytes, first difference +0x2) [382, 173], chosen by an if 684 (2757)
// [313, 173], chosen by an if before the up negate 704 (2763) [357, 203]; the bounds copied after the memset 305 (2830) [186, 75]. The if-chosen pointer
// on the kept body 685 (2757) [330, 183]: a reference pointer changes the prologue (retail copies the reference). Body unchanged.
// Round 87 (m3 lane 1, fast with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0, base 290): `bounds` declared at function scope and
// assigned at the loop top 290 (same code); the entry pointer as a loop cursor (`entry = entries`, `entry++` in the for) 656
// (2807 bytes). On round 84's 288 lead (re-measured 288, aligned/masked 178/67): the projection storing y before x 297 (2840
// bytes, retail's length, aligned 195), the plane distance as dot(normal, plane point) 313, the sphere depth from the radius local
// 529. No other natural form that this note does not already list is left (projection rows, sums, normalize helpers, vertex and
// face tables, store orders, symbol-count probes). Body unchanged.
// Round 164 (m3 lane 6, fast with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0): light_projection_point_ab reading the point's
// components in the other five orders (it is used only here): k, j, i 531 (2815 bytes); j, i, k 479; i, k, j 293; k, i, j 481;
// j, k, i 532 (the declaration orders listed at 551-571 were on the old y-first base). The read order moves every
// projection's sum tree, but i, j, k stays best. Body unchanged.
// Round 166 (m3 lane 6, fast with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0; masked = register-masked aligned count, base 122):
// a `short` loop index 659 (2809 bytes); the forward cross through the plain shared cross3f 579 (2801 bytes); in the cone arm
// the up negate before the two copied axes 356 at 2840 bytes (masked 160); the bounds declared once outside the loop 290
// (same code); the cone plane point from the shape's origin instead of the matrix position 600 (2777 bytes). Body unchanged.
// m3 lane 2 r71 (fast with the same list): light_projection_point_ab with `transformed` declared first 290 (same
// code), with the rows as three named scalars 539 (2801 bytes), with the point copied as a vector3f 623 (2891); the
// point read in each arm of the scale test (if/else) 554 (2756); the face table declared first, then vertices and
// directions 424, then directions and vertices 442 (both at retail's 2840 bytes; the bounds copy and memset then
// misalign). Body unchanged.
// M3 lane 9 r109 (fast with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0, base 290, aligned 273, masked 148): what differs is
// unchanged (the entry pointer formed before the bounds' last stores, the projection rows' sum orders per instance, the left
// normalize's sum, the cone plane distance stored through [esi + 0x80] where retail stores through the plane's own pointer, the
// cone scale divided before the centre projection, the loop-end cursor registers); no untried natural form left and no
// existing plane setter in include/. Body unchanged.
// M3 lane 14 r83 (fast with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0/0xc35a0/0xc28b0; matched 0xc35a0 reads DIFF in every
// --fast run here, the unmodified file too): the cone half height before the half width 290 (different code); the plane
// distance as dot(plane point, frame->forward) 600 (2777 B); the plane point scaled by shape->origin_offset 554 (2803 B);
// the cone bounds computed into `bounds` and the corners read back from it 486 (2809 B); the scale before the centre
// projection re-measured 597 (2780 B). Round 84's 288 lead with the half height first 288 (masked 106 against 126); on it
// the cone scale from entry->plane_offset 560 (2815 B), depth stored before the plane 301, has_plane tested on
// entry->plane_offset after its store 560, the matrix scale stored before the position 305, the edges computed x0, y0,
// x1, y1 288 (masked 101). Same code: `real const radius`, `transformed` declared first in the projection helper, its
// -1/k local renamed.
// M3 lane 3 r236 (fast with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0/0xc35a0; aligned 273, register-masked 122): the
// existing vector3f_add_scaled (vector_products.h) for the cone plane point 290, with the distance through dot3f(plane
// point, normal) 290 (same code each: the file's point_add_scaled_c35a0 is the same expression). Checked the other include/
// vector helpers: vector3f_rotate_into_axes sums the matrix columns (not the projection's rows), plane_distance_to_point
// subtracts d (not the plane's own distance), magnitude3d is out of line (retail has no call), the reciprocal normalizers
// skip only a zero length (retail tests 1e-4). Re-measured on this base: cross3f for the left cross with normalize_inline
// 548 (2817 B, masked 146); the file's cross_product_c1a80 there with normalize_inline 566 (2810 B, masked 134). No unlisted
// helper or natural form is left.
// m3 lane 15 r79 (fast with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0, = full 290; masked = aligned rows with registers and
// constants masked, 108): `__forceinline` declarations on the projection helper, the negate helper, the file's dot helper
// (0xc1a80 and 0xc0520 stay matched), and forceinline redeclarations here of normalize3d and cross3f_staged: 290 each (same
// code). In the forward cross retail loads the left vector's component first in every product except those with left.i,
// and reloads left.i after the normalize where ours keeps it in XMM5 from the first cross. The direction table declared
// before the face table 322, declared first of the three 367.
// M3 lane 2 r79 (fast with the file's functions, 28 MATCH unchanged; base 290): retail's left normalization is 0x30bf0's own code
// (loads k, j, i, sums (i*i + k*k) + j*j, then `v->i * inv`, `inv * v->j`, `inv * v->k`), but that function's file is /Ob1 and
// LTCG keeps it a call here: function_30bf0 with a `__forceinline` redeclaration 701 (2730 B, still called); a private inline
// copy of its exact text 290 (same code as normalize3d: the x87 order follows the context, not the text). Also: the count test
// without its `(short)` cast 598 (2815 B, a dword compare for retail's word neg/sbb); the face and direction tables `const` 290
// (same code); one `vector3f const *` for frame->forward in the cone arm 579 (2797 B); the cone half extents as one point2f
// 480 (2813 B). Lane 1 r84's lead re-measured 288; the private normalize is round 148's listed form (290).
// m3 lane 8 r164 (fast with 0xc1a80, MATCH each time; base 290). Retail sums every projection's rows in one order, i
// (fj vj + fi vi) + fk vk, j (li vi + lk vk) + lj vj, k (uk vk + ui vi) + uj vj, where ours varies per instance: those rows
// parenthesised 554 (2801 B), with the left row as (lk vk + li vi) + lj vj 554. The projection storing y before x 299 at
// retail's 2840 bytes (retail stores y first in every instance); on it the cone corners stored before the bounds, both
// in retail's x0, y0, x1, y1 order, 303 (2832 B: that tail's stores are then retail's, but the cone scale is still divided
// ahead of the centre projection), with the far edges as `half + centre` 303 (same code). All restored.
// M3 lane 16 r117 (fast with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0): `vector3f reference;` declared at the top of the
// loop body, of the sphere arm or of the function (assigned in place) 290 each (same code); the cone scale declared ahead
// of `center` 290 (same code); the scale computed before the centre projection 597 (2780 B).
// M3 lane 7 r161: no unlisted natural form found (the first difference is the memset's `lea edi` scheduled inside the
// bounds copy; the rest is the listed float operand order, the normalize sum and the projection rows).
// m3 lane 8 r168 (fast with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0): in light_projection_point_ab each row's sum order
// moves with the order the three components are scaled: the scale statements as vk, vj,
// vi (match-only, a statement order) 281 at retail's 2840 bytes; the rows then use retail's register pattern but hold other
// components (ours fj vj + fk vk + fi vi, retail fj vj + fi vi + fk vk), and the point loads become i, j, then k where retail
// loads j, k, then i. Grid of read order by scale order (36 forms): reads ijk or ikj with scales kji 281/281, jik 286/286, kij
// 290/289, jki 297/297, ikj 299/298; reads beginning with j or k 479-532 (2814-2815 B). Also: the scale test `1.0f !=
// matrix->scale` 479 (2815 B; one phase step, like a dead local), with +1..+7 dead locals 505-510; dead locals on main +1..+7
// 479/480/480/484/483/483/479; the result products `transformed.i * scale` 290 and the scaling as `vi = scale * vi` 290 (same code);
// the reference by if/else 574 and by a ternary copy 643 (re-measured). Body unchanged.
// M3 lane 13 r95 (fast with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0, all matched; control 290): the reference test as
// `i == 3 || i == 1` 565 (2840 bytes); the arm test `shape->kind == 0` without its `(short)` cast 577 (2816); the sphere
// depth and flag clears after the matrix setup 575 (2831); in the cone arm the left copy ahead of the forward copy 300;
// the sphere point count stored ahead of the four projections 638 (2806). Body unchanged.
// M3 lane 9 r126 (fast with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0, control 290): the sphere depth from the `radius`
// local 531 (2831 B); `center` declared at the cone arm's top 290 (same code); `box2f bounds;` assigned after the entry
// pointer 288, with `entry` declared first 288 (two points, under the bar); `entries + i` 290 (same code). Body unchanged.
// M3 lane 8 r172 (fast with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0, all matched; the file's other matched functions
// build differently in the reduced image, so they are no guide there): the entry pointer and its clear ahead of the bounds
// copy 305; the element cleared through `&entries[i]` before the pointer is named 628 (2821 B); the cone scale written at
// both uses with no scale local 580 (2797 B); the cone arm without `entry = entries;` 721 (2744 B: the reassignment is
// retail's); the two true flags as one chained store 290 (same code). Body unchanged.
// M3 lane 11 r109 (fast with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0, all matched; control 290): in the cone arm
// `entry = entries;` ahead of its memset, cleared through `entry` 290 (same score); in light_projection_point_ab the
// pre-scale reciprocal renamed `inverse` (it shared the name `scale` with the perspective factor) 290 (names do not
// move it); the three transformed rows as named scalars (no `transformed` vector) 539 (2801 B); the sphere arm's
// reference copy declared at the arm's top, ahead of the radius and the tables, 418 (2831 B); the radius read at the
// loop top ahead of the entry pointer and its memset 304. Body unchanged.
// m3 lane 1 r115: no form run. Checked against this note: retail's left normalize reloads each component from memory after
// the length test (0x30bf0's code, whose declaration on main is noinline; its private copy was the same code as normalize3d,
// m3 lane 2 r79), and the projection rows, sums, store orders and helper forms are all listed above.
// m3 lane 5 r195 (fast with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0, all matched; control 290, aligned 273, register-masked
// 122): the two listed leads together, to see whether they add up. The helper's scale statements as vk, vj, vi (r168's
// 281, re-measured 281 at 2840 bytes) is not a real gain: its aligned count rises to 303 (masked 167). With `entry`
// declared before `bounds`, the cone arm's `entry = entries;` ahead of its clear and the cone bounds stored after the
// points as x0, y0, x1, y1 on top: 279 at 2840 bytes (aligned 278, masked 151: still worse aligned than the kept body);
// that with the projection storing y first 289 (aligned 288); that with the rows computed up, left, forward 313 (aligned
// 269, masked 137); that with a `0 < *count` guard around the loop 605 (2816 bytes, first difference +0x0). None kept:
// the positional gains ride on retail's length only. Diagnostic: light_projection_point_ab's parameters as (point,
// matrix, result) and as (result, matrix, point) at the definition and its five calls 290 each (same code: the helper's
// own symbol order does not move the rows). Body unchanged.
// M3 lane 8 r184 (fast with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0; control 290): a matrix pointer for every matrix
// access in the sphere arm 588 (2788 B); light_projection_point_ab's pre-scale through the existing vector3f_scale on a copied
// vector 715 (2962 B); the sphere bounds call given the constant 4 600 (2777 B); the cone depth as `origin_offset +
// far_distance` 290 (same code); a const up-vector pointer for both cross products 530 (2815 B). Body unchanged.
// M3 lane 13 r111 (fast, base 290; the one-file harness gives 2815 B here, not faithful): the negate helper returning
// its result pointer 290, the projection helper returning its result pointer 290, both 290 (same code: an unused pointer
// return adds no symbol); the projection storing y first re-measured 299 (2840 B), with those returns 299; named x and
// y locals in the projection 479 (2814 B), storing y first 469 (2819 B); a named depth for the divide 537 (2809 B), y
// first 533 (2812 B); the three rows as scalar locals 539 (2801 B), y first 567 (2775 B); scalar rows with x and y locals
// 552 (2794 B), y first 578 (2769 B); the result built in a local point and copied 701 (2977 B).
// M3 lane 12 r146 (fast with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0, all matched; control 290): in the sphere arm the
// up vector negated into a local copy used by both crosses and stored to the matrix 646 (2783 B); the left vector crossed
// and normalized in a local copy, then stored 611 (2811 B); both 639 (2865 B); the reference as a const reference to the
// selected global vector 698 (2751 B); in the cone arm the origin offset read once into a local for has_plane and the
// plane offset 484 (2809 B). Re-measured: the plane distance as dot(normal, plane point) 315.
// M3 lane 1 r123 (fast with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0/0x31c80; base 290): the loop-top clear as
// value-initialisation 648 (2840 B, a temporary and a new prologue), also in the cone arm 649 (2846 B); the bounds copied
// with memcpy 290 (same code); the sphere arm's two flag clears swapped 292; the sphere depth after the flag clears 352.
// A register-masked alignment puts the 10 missing bytes in operand folding (retail loads the matrix element and
// multiplies by the point register) and in the cone arm's reciprocal, which retail divides after the centre projection,
// reusing the projection's 1.0 in XMM6. Body unchanged.
// m3 lane 3 r262 (fast with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0, base 290): the sphere arm written through
// `entries[i].` with no entry pointer 592 (2786 B); the projection's result products as `transformed.i * scale` 290 (same
// code); the cone direction copied into a local vector before the centre projection 603 (2816 B); the sphere vertices as a
// point3f table filled through the existing real_point3d_set 566 (2807 B); the vertex table as `real [8][3]` 290 (same
// code). Diagnostic: dead initialised locals at the top of the cone arm, k = 1..8: 479/480/480/484/483/483/479/479
// (2809-2814 B): no phase, every extra local costs ~190. Body unchanged.
// M3 lane 3 r272 (fast with 0x11f5f0/0x141590/0x163db0/0x30bf0/0xc1a80, all matched; control 290, aligned 273, masked
// 103): the loop under a redundant `if (0 < *count)` 604 (2815 B); the sphere arm's up vector bound by `vector3f const &`
// for both crosses 530 (2815 B); the left vector bound by `vector3f &` for the cross, normalize and second cross 632 (2791
// B); the reference axis as one `vector3f const &` chosen by a conditional 698 (2751 B); the sphere radius as a `real
// const &` to the shape field 612 (2816 B). Each new frame symbol again shifts the whole body (~15 bytes shorter).
// M3 lane 16 r139 (fast with 0xc1a80; control 290): a `plane3f *plane = &entry->plane;` for the cone plane's normal copy,
// dot argument and distance store (retail's `[ecx + 0xc]` store) 543 (2810 B; the sphere arm's constant setup moves too),
// with 1 to 7 unused locals at the top 544/548/548/547/543/543/543 (diagnostic: not a symbol-count phase); declared at the
// loop top instead of in their arm: the plane point 290, the centre 290, the sphere radius 290, the cone scale 290 (same
// code each).
// M3 lane 12 r148 (fast with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0, all matched; control 290): in the projection
// helper the rows computed forward, up, left 491 (2809 B) and left, forward, up 295 (2832 B); the sphere arm as a forced-inline
// helper taking (shape, entry, i, bounds) 479 (2814 B); the cone arm as a forced-inline helper taking (frame, shape, entry,
// bounds) 485 (2812 B); the two arms swapped with the kind test negated 630 (2810 B). Reading: the cone arm's projection rows
// already sum in retail's order (forward (k, j), i; left (k, j), i; up (k, j), i); only the sphere arm's differ, and the
// left normalize there is 0x30bf0's code inlined by the linker, which its noinline declaration in src/unknown_030290.cpp
// (another lane's file this round) prevents: BLOCKED-BY 0x30bf0's noinline. Body unchanged.
// m3 lane 4 r224 (one-object LTCG screen with the reduced link's objects and the ballast: 0 rows from the full build,
// 199 aligned rows from retail; rows 140-235 are the left cross, its normalize and the forward cross, 34 of them off):
// 0x30bf0 called for the left normalize with its noinline declaration removed (a scratch copy of its file) is inlined at
// link time and gives exactly this body's code, also across dead-local counts K = 1..39 odd (the block stays 33-35 rows
// off), with the noinline kept it stays a call (424 aligned), `__forceinline` on its definition 316: the noinline is not
// what blocks the normalize. Dead initialised longs at the top, K = 21..40 and 44..64 step 4: 184-217 aligned, K = 31 330,
// K = 32 178 (masked 68), the cross block wrong in every state. Left cross/normalize helpers x K = 0/24/26/32 (block rows):
// normalize_inline 40-43, cross3f 35-38, cross3f + normalize_inline 37-39, direction_normalize_c0840 and the file's
// cross_product_c1a80 for the left cross the same code as the body; a named unused length 34. The forward cross through
// cross_product_c1a80(up, left, forward) puts that block right but for 13 rows (retail's left-first loads) and moves the
// projection rows (164 -> 196 rows off after the block): 433 (2821 B, aligned 210) on the fast check, 258-280 aligned
// at K = 1..40 in the screen. Body unchanged.
// M3 lane 11 r125 (fast with 0xc1a80/0x141590/0x163db0/0x11f5f0, all MATCH; control 290, aligned 273, masked 122): in the
// projection helper the forward row written j, i, k 290; all three rows written i, j, k 290; all three as `vi * row.i +
// vj * row.j + vk * row.k` 290 (the same code each: without parentheses the sums are reordered by operand, not by source);
// the forward row as `(j * vj + i * vi) + k * vk` 561 (2815 B: the grouping holds, but in both arms); the four corner
// projections as a plain loop over the face's corners 528 (2810 B, not unrolled as retail); re-measured the reference as a
// ternary copy 643. Retail's sphere-arm forward row sums (j, i), k where its cone arm sums (k, j), i, so the two arms do
// not compile one source order the same way. Body unchanged.
// M3 lane 4 r227 (fast with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0, all MATCH; control 290; a/s/r = LCS-aligned
// unmatched lines exact / stack-masked / register-masked, control 199/196/77). Re-measured: the forward cross through
// cross_product_c1a80(up, left, forward) 433 (2821 B, 210/208/78); lane 5 r195's four-piece statement-order form 279
// at 2840 B (185/183/89: register-masked worse). New: that cross with the projection helper's scaling as vk, vj, vi
// 433 (2822 B, 222/220/81); the cross on round 84's 288 lead (entry first, cone `entry = entries;` before its clear,
// cone bounds after the points) 431 (2821 B, 189/188/68); r195's form with the cone reciprocal from
// `entry->plane_offset` 558 (2816 B); the projection helper computing the up row (its depth) before the forward and
// left rows, on main 491 (2812 B), on r195's form 484. Retail loads the left vector's component first in every product
// of the forward cross; no helper or row order tried moves that. Body unchanged.
// M3 lane 13 r125 (fast with 0xc1a80/0x141590/0x163db0/0x11f5f0, all MATCH; control 290, aligned 273, masked 114): the cone
// plane through a file-private inline taking (plane, normal, point), as the code base's plane-through-a-point helper, re-measured
// 563 (2795 B; listed above), with the dot's operands the other way 563, the same inline computing the point from the matrix
// position and the offset itself 560 (2795 B); at the tail a frustum pointer named before the flag stores 479 (2814 B,
// masked 111), the flags and both calls through a fresh `&entries[i]` 672 (2782 B). Body unchanged.
// M3 lane 8 r202 (fast with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0, all MATCH; control 290, aligned 273, masked 126): in
// light_projection_point_ab the three rows through the file's dot_product_c1a80 on a copied, pre-scaled vector, row first 624
// (2877 B, the copy changes the prologue), vector first 623, with the scaled scalars gathered into a vector initialiser 606
// (2778 B); the left cross through the shared cross3f with the forward cross through cross_product_c1a80(up, left, forward)
// 554 (2817 B, masked 176); the left cross through cross3f alone 532 (2796 B).
// M3 lane 2 r120 (fast with 0xc1a80/0x141590/0x163db0/0x11f5f0, all MATCH; control 290, aligned/register-masked unmatched
// lines 199/81): the four sphere projections through a second, parenthesised copy of the projection helper (rows
// (fj vj + fi vi) + fk vk, (li vi + lk vk) + lj vj, (uk vk + ui vi) + uj vj) and the cone projection through the existing
// one 243 at 2830 B (145/61): the sphere rows then sum in retail's tree; every spelling inside the groups (operands swapped,
// products as `v * row`, the single term first) is the same code, since each pair is re-sorted; that with y stored first 267
// (161/70); with lane 1 r84's 288 lead on top 241 (124/47). Not kept: a second copy of an existing helper differing only in
// grouping is a steering form (kept only with a match); left on that form: the pair and product operand order inside every
// row, both crosses, the normalize's x87 sum, the cone arm's 1.0 register (XMM4 against XMM6) and plane point. Diagnostic:
// 1 to 8 and 16 unused locals at the top 479/480/480/484/483/483/479/479 and 466 (2809-2814 B): no count returns to 2830 B,
// so the symbol count is not a periodic phase here and a clean phase scan is not available. Body unchanged.
// M3 lane 4 r233 (h2m fast), at 290: one matrix pointer for every matrix use in the sphere arm 588 (2788 B); the two true
// flags as one chained assignment 290 (same code); the reference axis as an if/else of the two copies 574 (2822 B);
// `orthogonal = (short)shape->kind == 1` 599 (2778 B); the cone depth from `entry->plane_offset` 291.
// M3 lane 7 r197 (fast with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0, all MATCH; control 290, aligned 199, masked 77): the
// projection helper's rows through the existing 0x1427f0 inverse transform (the same k, j, i rows) re-measured 1273 (2143 B,
// out of line); with `inline` on 0x1427f0's definition 495 (2799 B: expanded, but its rows are not retail's, and matched
// 0x210770 then inlines it too, 48), `inline` alone (diagnostic) 290 here with 0x210770 at 48; the cone plane point through
// vector3f_add_scaled re-measured 290 (same code); the cone bounds as a box2f initialiser assigned after the corner points
// 579 (2840 B). Retail's cone arm stores the corner points first and the bounds after them in x0, y0, x1, y1 order, and
// forms the reciprocal after loading the cone's width and height.
// M3 lane 12 r162 (fast with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0, all MATCH; control 290): in the cone arm the bounds
// stored after the four corner points 290; the corners computed x0, y0, x1, y1 (retail's arithmetic order) 290; the
// half height computed before the half width 290 (the same count each); the reciprocal computed ahead of the centre
// projection 597 (2780 B); in the sphere arm the depth from the radius local 531 (2831 B). Retail keeps 1.0 in XMM6 and
// divides a copy after the centre (`movaps xmm2, xmm6; divss xmm2, [ebx+0x28]`), ours hoists the divide into XMM4
// mid-projection; retail's tail reloads the entry into ECX for the flag stores, ours EDI. Body unchanged.
// m3 lane 15 r120 (fast with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0, all MATCH; control 290, aligned 396, register-
// masked 160): every sphere row sums its products in exactly the reverse order of ours (x (fj vj + fi vi) + fk vk against
// (fk vk + fi vi) + fj vj, likewise y and z). The projection helper through forward/left/up axis pointers 604 (2780 B); y
// stored first with the pre-scale statements k, j, i 291 at 2840 B (aligned 430); the rows computed up, left, forward 318
// (2831 B); the cone half extents as `width / origin_offset * 0.5f` (one repeated divisor, no scale local) 515 (2813 B: the
// reciprocal still forms early); assumes at the top on count, shape and entries (1/2/3 of them) 562/600/554.
// M3 lane 8 r214 (h2m fast with 0xc1a80/0x141590/0x163db0/0x11f5f0, all MATCH; control 290, aligned/masked/frame-blind
// 273/126/122): the cone half extents as `width * 0.5f * scale` 290; the projection helper's scale test written
// `1.0f != matrix->scale` 479 (2815 B); the helper returning the depth (ignored) 290 (same code); the reference-axis test
// as `i == 3 || i == 1` 565 (at retail's 2840 B); the sphere radius bound as `real const &` to the shape field 612 (2816 B).
// M3 lane 16 r164 (fast with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0, all MATCH; control 290, aligned 199/196/77): the
// cone arm copying the left axis first 300; round 148's lead (`entry` declared before `bounds`, the cone arm's `entry =
// entries; memset(entry, ...)`) with the cone bounds stored after the four corner points 288 (aligned 178/176/67, the closest
// shape yet; a gain of 2); the point count stored before the fourth sphere projection 548 (2808 B); the projection helper's
// scale test as `!(matrix->scale == 1.0f)` 290 (same code); the projection helper without `inline` 290 (same code).
// M3 lane 1 r149 (H2M fast; control 290): in light_projection_point_ab the three scalars declared first in each of the six
// orders and assigned i, j, k afterwards: with the scales i, j, k 290 each, with the scales k, j, i 281 each (2840 B,
// lane 8 r168's form): the declaration order is inert, only the reads and the scale statements number the row leaves;
// the point as a whole vector copy scaled per component (scales ijk/kji/jik/kij) 623/583/577/576 (2891-2904 B: the copy
// goes through the frame); a vector local filled per field 484 (scales ijk) / 489 (kji) (2809 B).
// M3 lane 7 r208 (H2M_FAST with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0/0xc0840, all MATCH; control 290, aligned 273,
// masked 122): the left normalize through the file's existing direction_normalize_c0840 290 (same code); that with the
// projection storing y first 299 (2840 B, the listed y-first code); the cone reciprocal from `entry->plane_offset`
// re-measured 562 (2815 B), with y stored first 560 (2817 B); the sphere arm's bounds call given the literal 4 for the
// point count 600 (2777 B). Retail's cone arm holds 1.0 in XMM6 from the scale store
// through the reciprocal (ours XMM4, the divide hoisted into the centre projection). Body unchanged.
// M3 lane 6 r229 (H2M_FAST with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0, all MATCH; control 290): the cone corners'
// four x0..y1 locals dropped (bounds stored, the points read back from the bounds) 486 (2809 B: the sphere arm's cross
// products reorder, so the operand ranking follows the symbol numbering); the half extents written into the four corner
// expressions 576 (2800 B); the projection helper in 0x1427f0's own spelling (x, y, z, `inverse * x`, rows k, j, i) 290
// (same code); the face row named for the four projections 481 (2814 B); the entry's point array named for the four
// projections and the bounds call 555 (2798 B).
// M3 lane 8 r228 (H2M_FAST with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0, all MATCH; control 290): the sphere left
// axis crossed and normalized in a local vector, then assigned 590 (2822 B); the up axis negated into a local vector
// 625 (2862 B); the forward cross into a local vector 585 (2857 B); the cone half extents as `0.5f * (width * scale)`
// 600 (2777 B); the cone reciprocal computed before the centre projection 597 (2780 B). Body unchanged.
// M3 lane 11 r161 (H2M_FAST with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0, all MATCH; control 290): the cone plane test
// as `0.0f < origin_offset` 290; the tail flags in member order (84, 85, 8c) 290; the entry as `entries + i` 290; the cone
// depth as `origin_offset + far_distance` 290 (all the same code); the sphere depth stored after the up negate 411
// (2831 B). Body unchanged.
// M3 lane 15 r142 (H2M_FAST with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0, all MATCH; control 290): the projection
// helper's three row statements in other orders (the operand sorts follow the order values are first defined): up,
// forward, left 491 (2812 B); left, forward, up 295 (2832 B); up, then the perspective scale, then forward and left 502
// (2798 B); up, left, forward 318 (2831 B); forward, up, left 491 (2809 B). Body unchanged.
// M3 lane 11 r165 (H2M_FAST with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0, all MATCH; control 290, aligned 199 / 77).
// Operand-rank reading of the projection rows (each row's three products are sorted by rank, the second and third
// summed first, the top one added last): the products' ranks follow the matrix member loads' rank levels, with the
// scaled point's three locals (i, j, k in creation order) only breaking ties. In our sphere projections the levels are
// forward i 4, j 6, k 4; left i 0, j 2, k 0; up i 4, j 4, k 6, which gives the rows (k + i) + j, (k + i) + j, (j + i) + k;
// retail's rows need forward k, up j and left j on top. Since up i and up j share a level, no uniform shift of the late
// load levels (what extra parentheses or symbols do) can give retail's up row; the loads have to be numbered in another
// order. Forms (row pointers change those numbers): a `vector3f const *` for the forward row 589 (2791 B), for the up row
// 578 (2787 B), for the forward and left rows 575 (2791 B: the forward row then sums as retail's), for the forward and
// up rows 581 (2798 B), forward and left with the scale statements k, j, i 575. Body unchanged.
// M3 lane 15 r145 (H2M_FAST with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0, all MATCH; control 290): the projection
// helper's divide on the negated depth (`1.0f / -transformed.k`) 290 (same code); its projected point built in a local
// and assigned 701 (2977 B); the shape kind in a `short` local for the count and the arm test 661 (2807 B); the sphere
// arm's position copy ahead of the up negate 368 (2828 B); the loop bound read into a local 663 (2799 B); the sphere
// arm's scale store ahead of the position copy 306. Body unchanged.
// M3 lane 16 r194 (h2m fast with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0, all MATCH; control 290): the reference axis
// as one conditional of the two copies 643 (2797 B); the entry pointer and its memset ahead of the bounds copy 305; the
// sphere arm without its two false flag stores 670 (2766 B: retail stores them after the clear); the reference held as a
// pointer to the chosen table vector 685 (2757 B); the copy through a conditional pointer 654 (2785 B). Re-measured
// (listed): the tail flags in member order 290; the corner loop 528. Body unchanged.
// M3 lane 13 r165 (h2m fast with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0, all MATCH; control 290, aligned 396
// unpaired). Retail stores the cone plane's distance through the plane's own base (`[ecx + 0xc]` after the normal copy
// through ECX), ours through the entry (`[esi + 0x80]`). Forms: a `plane3f *` to the entry's plane for the normal copy
// and the distance 543 (2810 B, aligned 602 unpaired), with the dot's arguments normal-first 543; the plane built in a
// local and assigned 594 (2826 B); the orthogonal test on `(short)shape->kind` 599 (2778 B); the count's conditional
// written `!= 0 ? 1 : 6` 290 (same code). Body unchanged.
// M3 lane 4 r282 (H2M_FAST with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0, all MATCH; control 290; body unchanged).
// Reading of the cone arm's late reciprocal (allocator and scheduler views, own words): the scheduler runs after register
// allocation, so the reciprocal's divide can start only when its register is free. Ours divides in place in the 1.0
// constant's register (XMM4), free from the start, so the divide is hoisted into the centre projection; retail keeps 1.0
// in XMM6 and divides a copy into XMM2, which the projection rows hold until their end. Ours puts 1.0 in XMM4 because the
// direction's scaled y (coloured just before it) takes XMM5 although XMM4 is free; retail has the scaled direction in
// XMM0/XMM4/XMM5. A forced-ranking search (diagnostic, not source): scaled y into XMM4 alone 273, 1.0 into XMM7 285, the
// first row value of the cone block moved to XMM7 254 (the search's best). Forms: `real const radius` 290; the vertex
// table `const` 290; `real const scale` 290; the half extents `real const` 290 (same code each); the centre projected
// through `entries->matrix` 600 (2777 B).
// M3 lane 1 r190 (H2M_FAST with 0xc1a80, MATCH each run; control 290; body unchanged). Size map from the jump targets:
// ours is level with retail to +0x352, one byte short after the first sphere projection and about two more per
// projection (memory operands where retail loads a register), eight short at the cone arm, four of them won back there
// and ten short at the end. Forms: the entry pointer declared ahead of the bounds copy (alone) 288 (a gain of 2, a moved
// declaration: not kept); the bounds declared then assigned 290 (same code); the entry pointer and its clear ahead of the
// bounds copy 305; the reference axis copied ahead of the up negate 340 (2831 B); the sphere depth stored after the two
// false flags 352.
// M3 lane 13 r181 (H2M_FAST with 0xc1a80/0x141590/0x163db0/0x11f5f0, all MATCH; control 290): the cone plane pointer
// (`plane3f *plane = &entry->plane;` for the normal copy and the distance) together with one symbol fewer elsewhere, so
// the symbol count stays: with the radius field at each vertex use 591 (2801 B); with the x0..y1 locals dropped 543; with
// y stored first 540; with the half extents written into the corners 514; with the cone scale local dropped (`width /
// origin_offset * 0.5f`) 292 (2827 B): the distance is then stored through `[ecx + 0xc]` as retail and the sphere arm
// keeps its code, the reciprocal is still hoisted. On that 292 form: the bounds stored after the corner points as x0,
// y0, x1, y1 292; round 148's `entry` lead 292; both 292; y stored first 302 (2832 B); the plane pointer named ahead of
// the plane point 292. Body unchanged.
// M3 lane 14 r183 (fast screen with 0xc1a80/0x141590/0x163db0/0x11f5f0, all MATCH; control 290, aligned masked diff rows 196):
// the cone corners as two point2f locals (minimum, maximum) 484 (2809 B); the cone bounds assigned from a box2f local
// built from the four edges 579 (2840 B, first difference +0x2: the frame grows); the cone up negate ahead of the
// forward and left copies 356 (2840 B, but against retail's store order; aligned 214 rows); the cone plane point in a
// block of its own 290 and the cone scale in a block of its own 290 (the same code each). Re-measured: `i == 3 || i ==
// 1` 565; the face row named for the four projections 481. Body unchanged.
// M3 lane 6 r273 (H2M_FAST with 0xc1a80/0x141590/0x163db0/0x11f5f0, all MATCH; control 290). Node-count probes for the
// sphere arm's product ranks: the first vertex's `-radius` in one, two or three paren pairs 562 / 600 / 554 (the table
// stores change); the depth copy in one to three paren pairs 290 each (a parenthesised leaf adds no node); the depth
// from the radius local re-measured 531 (2831 B). Forms: the projection's scale test written `1.0f != matrix->scale`
// 479 (2815 B); the sphere arm's matrix scale stored ahead of the position copy 306. Body unchanged.
// M3 lane 4 r297 (H2M_FAST with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0, all MATCH; control 290). Cone arm forms
// reading the entry's stored copies or the shape's fields: the scale's divide on the entry's plane offset 562 (2815 B);
// the depth summed with the entry's plane offset 291; the plane distance's dot with the normal first 315 (2826 B); the
// plane point offset from the shape's origin instead of the matrix position 600 (2777 B); the plane point scaled by the
// shape's origin offset instead of the entry's copy 554 (2803 B). Body unchanged.
// M3 lane 14 r194 (H2M_FAST with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0, all MATCH; control 290). Cone arm: the
// bounds read back from corners 0 and 2 after the corner stores 290 (same count, aligned 267 against 273); the corners
// computed in place with the bounds read back from them 542 (2811 B); chained per-edge stores (`points[0].x =
// points[3].x = bounds.x0 = ...`) 486 (2809 B), with the bounds member first in each chain 486; corners and bounds each
// from the edge expressions 486 (2809 B). Every form without the four edge locals is 21-31 bytes short. Body unchanged.
// M3 lane 4 r303 (H2M_FAST with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0, all MATCH; control 290, aligned 199, masked
// 81). Cone arm forms: the far edges summed as half extent plus centre (retail's sums land in the half extents'
// registers) 290 and the reciprocal as `scale = 1.0f; scale /= origin_offset` 290 (same code each); the reciprocal
// divided from the entry's stored matrix scale 600 (2777 B); the depth stored after the centre projection 600 (2777 B);
// the half extents written into the four edge expressions, scale local kept, 576 (2800 B); one named `real const` 1.0
// for the matrix scale and the reciprocal 580 (2796 B). Body unchanged.
// M3 lane 1 r205 (fast screen with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0, all MATCH; control 290; body unchanged).
// Operand-rank readings of the sphere arm (diagnostic): every load of an entry member ranks by a per-address level
// (0..3, rank 0x10008 + 0x4000 x level), the same at each use of that member: ours forward (2,3,2), left (0,1,0), up
// (2,2,3) for (i,j,k). Products sort by descending rank (stable) and a product ranks x + 2y + 0x30 mod 0x10000, so one
// set of nine levels fixes the left cross, the normalize's scaling, the forward cross and the three projection rows
// together. Retail's orders in all four places need left (0,3,3) and up (2,1,2) (forward e.g. (2,2,1)): up.j below the
// reference's k and below up.i, left.j and left.k at or above the up row, left.i lowest. The gap from ours is not one
// shift (left +0,+2,+3; up +0,+3,+3), which is why no dead-local count put the block right. What moves the levels: the
// order in which the cross helper stores its result members (it also moves the walking pointer: i,j,k and j,k,i keep
// the left.j base, k,j,i and k,i,j give left.k). What does not: the negate's store order, the cross's row order, the
// scale store placed between the negate and the reference copy. Levels by store order, both crosses alike: k,j,i and
// k,i,j forward (0,0,1) left (2,3,3) up (0,2,1), 552 (2802 B); j,k,i and j,i,k forward (0,1,0) left (2,1,2) up (0,1,0),
// 603 (2772 B); i,k,j forward (2,2,3) left (0,1,0) up (2,2,3), 294. A different order per call (left cross : forward
// cross): k,j,i : i,j,k and j,k,i : i,j,k forward (1,2,1) left (3,1,3) up (1,1,2); i,j,k : k,j,i forward (1,1,2) left
// (3,0,3) up (1,3,2); i,j,k : j,k,i forward (1,2,1) left (3,1,3) up (1,2,1). None gives retail's set. Re-measured: the
// position and scale stored ahead of the up negate 517 (2840 B), the cross block's operand orders as the body's.
// M3 lane 8 r276 (H2M_FAST with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0, all MATCH; control 290 at 2830 B, aligned
// 273). Reading of the tail: retail keeps the entry pointer in ECX for the flag stores and re-reads its stack home after
// the 0x141590 call, where ours holds it in EDI across the call. Forms: the false flag stored ahead of the two true
// flags 290 (same code); the sphere arm's two false flags stored after the matrix scale 572 (2830 B); the cone arm's
// orthogonal test as `(short)shape->kind == 1` 599 (2778 B); the cone arm's plane flag stored ahead of the orthogonal
// flag 301; the plane flag as `0.0f < shape->origin_offset` 290 (same code). Body unchanged.
// M3 lane 14 r201 (H2M_FAST with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0, all MATCH; control 290). Tail reading: retail
// holds the entry pointer in ECX for the three flag stores and reloads its home after the 0x141590 call for both the
// pushed camera and the frustum; ours keeps it in EDI across the call and reloads it only for the push. Forms: lane 13
// r181's plane pointer with the cone scale local dropped re-measured 292 (2827 B); on it the dot's arguments normal
// first 292, the bounds stored after the corner points as x0, y0, x1, y1 292; the tail call through `&entries[i]` and
// its frustum (diagnostic: a second path to the entry) 604 (2795 B, first difference +0x1e), the same on the 292 form
// 607; only the frustum through `entries[i]` 557 (2799 B). Body unchanged.
// M3 lane 8 r279 (fast screen with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0, all MATCH; control 290 at 2830 B,
// aligned 273, stack-masked 268, register-masked 122). The normalize's store order moves the member-load levels too
// (diagnostic, a one-caller copy of normalize3d scaling in place): stores k, j, i 289 (2831 B, aligned 274); j, k, i
// 496 (2826 B, aligned 276); i, k, j 485 at retail's 2840 B, but 645 rows against retail's 639 and aligned 282, so
// the length is a coincidence. Forms: a `transform4x3f *matrix` local for the whole sphere arm (negate, both crosses,
// the normalize, position, scale and the four projections) 588 (2788 B); the loop counter as `short` 659 (2809 B,
// first difference +0x2). Body unchanged.
// M3 lane 1 r212 (fast screen with the same companions, all MATCH; control 290 at 2830 B, aligned 273,
// register-masked 122). Projection helper forms: the point read into a local vector scaled by vector3f_scale with
// the rows through dot3f 610 (2862 B); the components read in an if/else on the scale test 554 (2756 B); the rows as
// three scalars instead of the local vector 539 (2801 B); the up row computed first 491 (2812 B); each row written
// point-first (vi * forward.i + ...) 290 (identical, canonicalised). Body unchanged.
// M3 lane 15 r198 (H2M_FAST with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0, all MATCH; control 290, aligned 273). The
// shared cross helper's store order (six) crossed with the shared scale's store order inside normalize3d (six), both
// headers edited together: cross i, j, k with scale k, j, i 289 (2831 B, aligned 274), cross i, k, j with scale k, j, i
// 293, the other pairs 294 to 604. Round 84's lead (entry first, the cone arm's clear through `entry`, the cone bounds
// after the corners) re-measured 288 (aligned 247); on it the scale orders i, k, j 483, j, i, k 494, j, k, i 494, k, i, j
// 482, k, j, i 287 (2831 B, aligned 248); the entry move alone with scale k, j, i 287 (gains of 3, not kept). The
// projection helper's parameters as references 290 (same code); the tables declared directions, faces, vertices 424
// (2832 B), directions, vertices, faces re-measured 367; a face-row pointer declared after the tables, ahead of the up
// negate, 485 (2814 B). Rank reading: a projection row's products rank as the member load's weight plus twice the scaled
// component's weight, wrapped at 0x10000, so a level-3 member times the middle component sorts lowest (ours forward.j vj
// in the first sphere projection); retail's sphere rows need the forward members ranked j, i above k. Body unchanged.
// M3 lane 16 r241 (fast screen with 0xc1a80, 0x141590, 0x163db0, 0x11f5f0 and 0x30bf0, all MATCH; control 290).
// Retail keeps 1.0 in XMM6 from the cone arm's scale store through the late reciprocal (ours XMM4, the direction's y/z
// in XMM5/XMM6 against retail's XMM4/XMM5). The listed leads measured together for the first time: round 120's
// parenthesised second projection helper for the four sphere projections re-measured 243 (2830 B); with round 181's
// plane pointer and no cone scale local 245 (2827 B); with round 84's three pieces 243 (2827 B, the closest rows yet);
// the plane pointer with round 84's pieces and no helper copy 290 (2827 B); that with the copy's pre-scale order k, j,
// i 264. Left on the 243: the left cross, normalize and forward cross operand order, each projection's first product
// folding the point register where retail loads the matrix member into the destination, and the cone reciprocal
// hoisted into the centre projection. On the 243, the cone arm's centre projection through the same helper copy 555
// (2798 B). Body unchanged.
// M3 lane 6 r297 (fast screen with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0, all MATCH unless said; control 290 at
// 2830 B, aligned 273, register-masked 122; body unchanged). Callee parameter orders (diagnostic, the lever that matched
// 0x42cf0): 0x163db0 declared (rectangle, camera, result, identifier) 290 (same code) with its matched callers 0x1733e0
// 16 and 0x172ee0 11; (camera, rectangle, result, identifier) / (camera, result, identifier, rectangle) / (camera,
// identifier, result, rectangle) 290 each with 0x1733e0 14 / 19 / 8; (result, camera, identifier, rectangle) 294 (2826
// B) with 0x441b0 2: main's order is the only one the other callers accept and this tail does not follow it.
// Operand-rank readings of the sphere arm (diagnostic; levels as lane 1 r205, written here as each member's level minus
// retail's, mod 4, for forward (i,j,k) left (i,j,k) up (i,j,k); main is 011 021 011 and retail 000 000 000). In the
// first sort a load through a pointer weighs by its pointer's symbol number (mod 8 on a 0x2000 grid: the cross's first
// parameter is symbol 484 and its offset-0 load weighs 0x18008), so the +4/+8 members are loads through numbered
// address temporaries and the levels are the order those temporaries are numbered in. What moves that order:
// - the cross helper. Row order: nothing (six orders, re-measured). Store order of the left cross x store order of the
//   forward cross, all 36 pairs: 12 level sets, none retail's or a rotation of it. Both crosses as direct-store helpers
//   (no staging), 36 pairs: only the forward cross's row order counts, six sets, rows j, k, i gives 111 121 111. Staged
//   x direct and direct x staged, 25 pairs: the left cross staged with j or k stored first and the forward cross direct
//   with rows j, k, i gives 222 222 222, retail's nine levels two levels up; the left cross storing i first 333 323 333.
// - named float locals turn all nine together on that form: the cone scale local dropped +1, a named negative radius
//   +1, the cone half extents written into the four edge expressions +2, width/height named +2; integer and pointer
//   locals move only forward.i/j, left.i and up.i, and only in pairs; unused locals at the loop top 1, 4, 5, 6, 7
//   nothing, 2 and 3 a partial change; the sphere test in a named bool -1. 000 000 000 with the half extents in the edge
//   expressions (scale local kept), with the scale dropped + a named negative radius, and with all four: 524 at retail's
//   2840 B (aligned 355, masked 130) / 548 (2821 B) / 530 (2832 B); the bare form 592 (2784 B), with a named negative
//   radius alone 600 (2777 B), with the bool 617 (2840 B, the head changes). In the 524 listing every product of both
//   crosses and the three normalize scalings have retail's operand order, but both crosses are scheduled differently
//   (the direct one computes and stores row by row) and the vertex table loads 1.0 early. The left cross's row order
//   x store order on it, 24 pairs with j or k stored first: 524-525, and 454 at 2832 B for rows j,i,k / j,k,i / k,j,i
//   with k stored first; none has retail's schedule. A staged cross defers its first source store and keeps the other
//   two in source order, so retail's machine order j, k, i means stores written i, j, k: main's helper is the right
//   one for both crosses and the numbering has to come from somewhere else.
// - with main's helper for both crosses: float locals turn the six +4/+8 loads together (scale dropped 022 032 022,
//   half extents in the edges 033 003 033, both 100 110 100), a named negative radius 322 332 322, the plane pointer
//   100 110 100, a named point count or a named kind 211 221 211; round 84's three pieces move nothing. left.j stays
//   one level above the other five in all 19 combinations (retail: level with them): the left vector's j temporary is
//   numbered after its k temporary here and before it in retail.
// - the left normalize decides that. No change: the length sum's term order (five orders), the scale's store order
//   (three), the scale in place, 0x30bf0's own text, direction_normalize_c0840, length_sq3f, a named total. Any
//   parenthesised pair in the sum (the header's normalize_inline, `(i*i + k*k) + j*j`, `i*i + (j*j + k*k)`, four more,
//   the whole sum in one pair, a double total) gives 122 112 122: left.j one level below the five, and it stays there in
//   34 local-count combinations (best sets: half extents in the edges 100 130 100, named negative radius 033 023 033).
//   Parenthesised products: the first 300 310 300, the second or the third 122 112 122, the first two 011 001 011,
//   all three 122 132 122; a doubled pair 233 203 233; the squares in three named locals 211 201 211; the sum cast to
//   double 133 103 133; per-member double casts 022 032 022; sqrtf 300 330 300; the three members read into float
//   locals 211 231 211; into double locals 322 322 322 (a probe: the one form with main's helper where the nine move
//   as one; with the half extents in the edges 300 300 300, 504 at 2815 B; with scale dropped, half extents and plane
//   pointer 507). left.j minus the five is +1 or -1 in every other spelling.
// Scores of the natural forms that came out: normalize_inline for the left normalize 566 (2810 B); with the half extents
// in the edge expressions 535 (2817 B, masked 109); with the plane pointer 522 (2812 B); with the scale dropped + a
// named negative radius 548; with half extents + a named point count 549; with width/height named + the plane pointer
// 583 (2793 B). Left for the next round: a left-normalize spelling that numbers left.j level with left.k while both
// crosses stay main's helper, then the local counts above to turn the .i trio and the six onto retail's set.
// M3 lane 14 r207 (fast screen with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0, all MATCH; control 290). Reading: the
// entry pointer's tail web (priority 144) takes EDI and is held across the 0x141590 call, where retail loads it into
// ECX for the flag stores and re-reads its home after the call. Forms: the frustum pointer named between the two tail
// calls 479 (2814 B); the tail's matrix address in a named const pointer 479 (2814 B: any named tail pointer gives
// the 479 code); the cone plane's normal copied ahead of the plane point 560 (2817 B); the cone depth stored right
// after the plane offset 553 (2803 B); the cone arm's count store after the entry clear 296. Body unchanged.
// M3 lane 3 r364 (fast screen with 0xc1a80, 0x141590, 0x163db0, 0x11f5f0 and 0x30bf0, all MATCH each run; control 290):
// the cone arm's plane flag written `0.0f < offset` 290; the sphere radius read ahead of the arm test 294; the entry
// pointer as `entries + i` 290; the cone plane point and the sphere reference axis each renamed (same-size stack
// slots ordered by name) 290/290 (same code each). Body unchanged.
// M3 lane 2 r209 (fast screen with 0xc1a80, 0x141590, 0x163db0, 0x11f5f0 and 0x30bf0, all MATCH each run; control 290
// at 2830 B, aligned 273, 131 with stack offsets and XMM registers masked). Reading of the sphere arm's operand
// orders: retail writes every product with the left vector's j or k member first and its i member last (the second
// cross's `left.j * up.i`, `left.k * up.j`, `left.k * up.i`, `left.j * up.k` against `up.j * left.i`, `up.k * left.i`;
// the normalize's `left.j * s`, `left.k * s` against `s * left.i`; the projection's `vi * left.i`), and the length
// sum as i, k, j; this build writes the up member first in all six second-cross products, `s * left.k` in the
// normalize and the sum as j, i, k. The projection helper's point as a vector local scaled member by member, the rows
// as main has them, 484 (2809 B); its three rows through the existing basis_dot_xzy with the axis first 615
// (2770 B), with the point first 556 (2817 B); the left row alone through it 558 (2805 B); the point copied and
// scaled through vector3f_scale 726 (2971 B, the scaled copy is kept in memory). Body unchanged.
// M3 lane 7 r286 (reduced-image screen with 0xc1a80, 0x141590, 0x163db0, 0x11f5f0 and 0x30bf0, all MATCH each run;
// control 290 at 2830 B; round 84's lead re-measured 288, with the cone bounds after the points 288). Readings: for
// the cone's far edges retail adds the centre into each half extent's register (the near edge is subtracted in a copy
// of the centre), this build adds the half extent into the centre's register whatever the source order, so retail
// ranks the half extents below the centre; in the cone block the near x edge and the reciprocal are coloured ahead of
// the scaled direction and both take XMM4, the direction's y and z then take XMM5 and XMM6 and the 1.0 XMM4 (retail:
// y and z in XMM4 and XMM5, 1.0 in XMM6, the near x edge in XMM4 after them). Forms: a cross helper staging only j and
// k (the i row stored directly, first) for the left cross 530 (2815 B), for the forward cross 530 (2815 B), for both
// 483 (2810 B), and the left vector's i value still stays in a register from the cross through the normalize, where
// retail reloads it; the cone's far edges accumulated into the half extents (`x1 += centre.x`) with the edges
// computed x0, y0, x1, y1 483 (2810 B), x0, x1, y0, y1 483, on round 84's lead with the bounds after the points 481
// (the add still lands in the centre's register; two fewer float locals turn the sphere arm's operand levels).
// Diagnostic, removed: a normalize whose length has its address taken (tested through a one-caller pointer helper)
// 580 (2796 B): the j and k scalings become retail's load, multiply, store rows and the forward cross's first two
// products retail's, but 1.0 moves to XMM4 in the sphere arm and left.i is still not reloaded. Body unchanged.
// M3 lane 6 r302 (fast screen with 0xc1a80, 0x141590, 0x163db0, 0x11f5f0 and 0x30bf0, all MATCH each run; control 290).
// The sphere arm's depth from the radius local 531 (2831 B); the sphere arm's scale stored ahead of its position 306;
// the cone arm's the same 307; the three tail flags stored 84, 85, 8c 290 (same code); the orthogonal flag tested on
// the kind as a short 599 (2778 B). Body unchanged.
// M3 lane 8 r296 (reduced-image screen with 0xc1a80, 0x141590, 0x163db0, 0x11f5f0 and 0x30bf0, all MATCH each run;
// control 290). Block scopes for the sphere arm's address-taken tables: the reference axis and the first cross in a
// block of their own 290 (same code), with the normalize inside that block 290 (same code); the direction table and
// its negate in a block of their own 310; both blocks 310. The up axis copied from the direction table and negated in
// place 626 (2840 B, retail's length). Body unchanged.
// M3 lane 5 r310 (H2M_FAST with 0xc1a80, 0x141590, 0x163db0, 0x11f5f0 and 0x30bf0, MATCH each run; control 290,
// aligned 273): the cone corners written all x then all y 290 (aligned 271); the count's kind test inverted (`!= 0 ? 1
// : 6`) 290 (same code); the cone centre projected ahead of the flag and plane stores 609 (2784 B); the cone depth
// stored last in its arm 600 (2777 B); the cone point count stored ahead of the corners 290 (aligned 275). Body
// unchanged.
// M3 lane 11 r226 (H2M_FAST with 0xc1a80, 0x141590, 0x163db0, 0x11f5f0 and 0x30bf0, MATCH each run; control 290,
// aligned 273 / masked 122), the left normalize through a one-caller helper: the length sum and the scale both on
// the n[] subscripts 290; the sum on the subscripts with the header's scale 290; the subscripts in the scale only
// 290; the sum on the subscripts as i, k, j 290 (the same code each: a subscript numbers like its member); the
// small-length test as `m >= 0.0001f || m <= -0.0001f` 571 (2801 B). Body unchanged.
// M3 lane 4 r326 (H2M_FAST with 0xc1a80, 0x141590, 0x163db0, 0x11f5f0 and 0x30bf0, all MATCH each run; control 290,
// aligned 273, masked 122). The cone arm's plane offset stored first and the plane flag tested on the stored copy 562
// (2815 B); the 0.5 folded into the scale (`1.0f / offset * 0.5f`, extents `width * scale`) 564 (2794 B); the bounds
// declared bare and assigned from the global 290 (same code); the left row stored ahead of the forward row 300; the
// tail flags stored after the 0x141590 call 290 (aligned 277). Body unchanged.
// M3 lane 2 r220 (fast screen with 0xc1a80, 0x141590, 0x163db0, 0x11f5f0 and 0x30bf0, all MATCH each run; control 290).
// Read from retail: the cone arm's plane point computes j and k first and i last, the i product with the scale ahead of
// forward.i (a rank effect of the direction pointer's symbol). Forms: the sphere arm's matrix scale stored ahead of its
// position 306; the four sphere projections as a plain counted loop over the face's corners 528 (2810 B); the cone
// arm's matrix scale stored first 328; the cone half extents as `0.5f * (extent * scale)` 600 (2777 B); the cone arm's
// position copied ahead of the up negate 405 (2843 B). Body unchanged.
// M3 lane 1 r237 (H2M_FAST with 0xc1a80, 0x141590, 0x163db0, 0x11f5f0 and 0x30bf0, all MATCH each run; control 290).
// Retail's cone arm writes through `entries` and stores it into the entry pointer's home (0xc2633), so the arm's
// `entry = entries;` is retail's. Forms: the left normalize through the existing 0x30bf0 701 (2730 B; it stays a call);
// the face table `long const` 290, the direction table `vector3f const` 290, the vertex table's negatives written
// `0.0f - radius` 290 (same code each); the up negate written out per member (diagnostic) 602 (2780 B). Body unchanged.
// M3 lane 1 r239 (H2M_FAST with 0xc1a80, 0x141590, 0x163db0, 0x11f5f0 and 0x30bf0, all MATCH each run; control 290 at
// 2830 B, aligned 199, register-masked 87). Forms: the cone plane point written per member in retail's y, z, x order
// with the x product scale first 476 (2817 B); one forward pointer for the cone arm's up negate, plane point and plane
// normal 572 (2804 B); the loop test written `*count > i` 290; the cone half extents with the scale written first
// (`scale * width * 0.5f`) 290; the vertex table `vector3f const` 290 (same code each). Body unchanged.
// The vertex stores agree now. The entry address still comes after the bounds stores, left.i stays
// in XMM5 for normalization and the row products differ. The rotation member for construction,
// projection or both 290 each, pointers to it 584/472/581. Separate sphere or cone rotations 665/655,
// both 637 with either row view. Perspective via either planar_scale on the first two components
// or in place 315, independent numerator pair and depth 533, pair after the three rows 483.
// The length sum reaches i,k,j but the first cross still loads up.j separately and holds left.i.
// In the sphere block, magnitude3d or basis_dot_xzy with vector3f_scale 541/522. Complete the
// two perpendicular axes together with normalize3d or those lengths 484/523/517 (523 at 2840 B,
// first +0x7b). Build all three axes or the full transform out of line 989/1007 each, expanded
// 582/399/571 and 522/584/605. With magnitude3d, scale_particle_vector_2b in the sphere block
// or the two-axis operation 543/474.
// M3 lane 5 r323 (fast screen with 0xc1a80, 0x141590, 0x163db0, 0x11f5f0 and 0x30bf0, all MATCH each run; control 290
// at 2830 B). Forms: one pointer to the sphere arm's up axis for its negate and both crosses 629 (2807 B); one pointer
// to the left axis for the first cross, the normalize and the second cross 632 (2791 B); the sphere arm's two flags
// stored ahead of its depth 352; the sphere test held in a named bool for the count and the arm test 640 (2824 B); the
// direction table declared ahead of the face table re-measured 322. Body unchanged.
// M3 lane 8 r313 (reduced-image screen with 0xc1a80, 0x141590, 0x163db0, 0x11f5f0 and 0x30bf0 MATCH; control 290). In
// the sphere arm: `up` and `left` pointers to the matrix axes for the negate, both crosses and the normalize 607 (2818 B,
// first difference +0x2), with `left` declared first 625 (2801 B); the two flag clears dropped (the memset has zeroed
// them) 670 (2766 B); the depth stored after the matrix scale, ahead of the projections 437; the bounds call given the
// constant 4 with the point count stored after it 600 (2777 B). The entry pointer declared ahead of the bounds copy
// re-measured 288. Body unchanged.
// M3 lane 11 r240 (H2M_FAST with 0xc1a80, 0x141590, 0x163db0, 0x11f5f0 and 0x30bf0, all MATCH each run; control 290):
// the arm test as a switch on the kind with the cone arm as its default 612 (2828 B); light_projection_point_ab
// returning the point by value, assigned at its five calls, 707 (2982 B: the returned point goes through the frame);
// the loop counter as `dword` 290; the counter declared ahead of the count store 290 (same code each); round 84's
// three pieces re-measured 288, with the counter declared first 288. Body unchanged.
// M3 lane 3 r385 (H2M_FAST with 0xc1a80, 0x141590, 0x163db0, 0x11f5f0 and 0x30bf0, all MATCH each run; control 290,
// aligned 273, masked 122): the cone plane point through the existing point_offset_along_vector 290 (same code); round
// 84's three pieces re-measured 288 (aligned 247, masked 106), with point_offset_along_vector 288; the sphere arm's face
// row named once for its four projections 481 (2814 B), on round 84's pieces 479. Body unchanged.
// M3 lane 8 r317 (fast screens with 0xc1a80, 0x141590, 0x163db0, 0x11f5f0 and 0x30bf0, MATCH each run; control 290 at
// 2830 B): the sphere arm's reference axis declared bare at the arm's top 290, at the loop body's top 290; the cone
// arm's plane point and centre declared at the arm's top 290, at the loop body's top 290 (the four the same code); the
// entry cleared ahead of the bounds copy 305. Body unchanged.
// M3 lane 11 r241 (fast screen; control 290 at 2830 B): the sphere arm's left cross through the header's unstaged
// cross3f 532 (2796 B), the forward cross through it 579 (2801 B), both 570 (2811 B); the entry pointer declared
// ahead of the bounds copy 288 (re-measured, statement order: a lead); the entry cleared through `&entries[i]` with
// the entry pointer declared after the clear 628 (2821 B, first +0x1e). Body unchanged.
// M3 lane 6 r321 (h2m fast with 0xc1a80, 0x141590, 0x163db0, 0x11f5f0 and 0x30bf0, all MATCH each run; control 290 at
// 2830 B): the loop step `++i` 290; the four sphere projections' arguments as `vertices + faces[i][n]` and
// `entry->points + n` 290; the arm test `!(short)shape->kind` 290 (the three the same code); the reference-axis test
// written `i == 3 || i == 1` 565 (2840 B); the cone corners stored through a `point2f *` to the entry's points 479
// (2814 B). Body unchanged.
// M3 lane 13 r234 (fast screens with 0xc1a80, 0x141590, 0x163db0, 0x11f5f0 and 0x30bf0, all MATCH each run; control 290
// at 2830 B, +0x33). Forms: the loop counter as a `short` 659 (2809 B, first +0x2); the tail flags stored in member
// order (84, 85, 8c) 290; the sphere arm's two flag clears swapped 292; the cone arm's plane normal stored ahead of the
// plane point 560 (2817 B); the cone arm's up negate ahead of the left copy 309. Body unchanged.
// M3 lane 11 r245 (fast screen with 0xc1a80, 0x141590, 0x163db0, 0x11f5f0 and 0x30bf0, all MATCH each run; control 290
// at 2830 B, aligned 199, register-masked 77). Helper parameter orders, through file-local copies of the helpers
// (diagnostic copies, removed): the two crosses with their three parameters in all six orders each (36 pairs) give two
// codes only: 290 (same code) whenever the forward cross takes (a, b, result), (a, result, b) or (result, b, a), and
// the 433 code at 2821 B of the file's swapped-operand cross (aligned 210, masked 78) for (b, a, result), (b, result,
// a) and (result, a, b); the left cross's order never counts. The negate taking its result first 290 (same code). The
// left normalize's scale helper in all six parameter orders 290 (same code each; 433 each on the swapped forward
// cross). The left normalize taking separate source and result pointers, both the left vector, 540 (2813 B, aligned
// 305) in either parameter order; with the swapped forward cross 396 at retail's 2840 B (aligned 294, masked 81).
// Reading of the 433 code by product (first cross, normalize scalings, forward cross: fifteen products, of which main
// has eight as retail): it has twelve as retail, with the left vector's i reloaded from memory for its scaling and all
// three scalings in retail's load, multiply, store rows; the three still off are the first cross's first product
// (`ref.i * up.j` with the up member folded) and the forward cross's `left.k * up.i` and `left.j * up.k`, and the
// projection rows move. Body unchanged.
// AC769: At +0x38c retail folds up.j into the multiply and at +0x3f0 reloads left.i for scaling.
// copy_vector for the reference, cone axes, plane normal, all cone vectors or all vectors
// 593/378/608/575/588. Start the left axis in the matrix 637. Cross the reference in place and
// publish before or after normalization 582/577, keep it for the forward cross 609, reuse it for
// both crosses 613. Projection rows via vector3f_assign 499 or aggregate initialization 290.
// Scale or copy the input before the rows 689, then transform in place 726. Start the in-place
// transform with component, word or scaled component copies 586/736/586. Use dot_product_c1a80
// for forward and dot3f_kij for left and up after component scaling 611 (length sum i,k,j but
// entry base +0x40), in place 530, after a conditional vector scale or copy 758.
// M3 lane 2 r234 (reduced-image screen with 0xc1a80, 0x141590, 0x163db0, 0x11f5f0 and 0x30bf0, all MATCH each run;
// control 290 at 2830 B, aligned 199, register-masked 44): the face table as `short` 660 (2788 B, first difference
// +0x2); the direction table as `real [6][3]` 290 (same code); the count set by an if/else in place of the conditional
// 298 (first difference +0x7); the face row's four indices read into named locals ahead of the projections 551
// (2808 B); the face table flat, read as `faces[i * 4 + n]`, 290 (same code). Body unchanged.
// F644: The first cross still loads up.j separately and left.i stays in a register. Both crosses
// via cross_product_c1a80 with direction_normalize_c0840 reload left.i at 433. With normalize_inline
// 577, then cross3f for forward or both 449/606. Project by scaled columns with vector3f_add
// 822, vector3f_add_scaled 1317, transposed axes with vector3f_rotate_into_axes 1216. After vector3f_assign
// use dot3f, basis_dot_xzy and dot3f_kij 523, assign the three results together 495. Both recover all six
// forward products and the left and up sums but move the entry base to +0x40. For the cone, planar_scale
// for size or size and half size 481/477. Diagonal via advance_along_vector_c1a80 into points held
// locally 582 or into the corners after planar_scale 492. Horizontal dot_product2d for forward 595,
// paired components on every row 890, stepwise 903. Initialize the cone scale or inverse scale at 1
// before the inputs and divide later 562/560, perspective at -1 494. Input pair via planar_scale 483.
// M3 lane 15 r232 (fast screen with 0xc1a80, 0x141590, 0x163db0, 0x11f5f0 and 0x30bf0, all MATCH each run; control 290
// at 2830 B): the sphere arm's two false flags stored plane flag first 292; the left normalize through normalize_inline
// with the cone width and height read into named locals 536 (2817 B); the forward cross through the file's
// cross_product_c1a80(up, left, forward) with the cone half extents written into the four edge expressions 509 (2812 B);
// that with normalize_inline for the left vector 423 (2827 B); the forward cross helper with the cone width and height
// as named locals 509 (2812 B). Body unchanged.
// M3 lane 15 r235 (H2M_FAST with 0xc1a80, 0x141590, 0x163db0, 0x11f5f0 and 0x30bf0, all MATCH each run; control 290 at
// 2830 B, +0x33). Statement places in the sphere arm around the two crosses (moved statements, match-only) and one
// qualifier: the matrix position and scale stored between the normalize and the forward cross 484 (2840 B, retail's
// length); between the left cross and the normalize 557 (2842 B); the face and direction tables declared const 290
// (same code); the sphere depth stored after the fourth projection 535 (2830 B); the two false flags stored after the
// forward cross 581 (2830 B). Body unchanged.
// M3 lane 1 r256 (H2M_FAST with 0xc1a80, 0x141590, 0x163db0, 0x11f5f0 and 0x30bf0, all MATCH; control 290): `entry` and
// `i` declared at function scope and assigned in the loop 290; one file-local inline kind test taking a 16-bit kind for
// all nine `(short)...kind == 0` tests in this file 290 (0xc2c50 then 1 in the screen); the four cone corners through the
// existing point2f_set 290; the entry's first 0x90 bytes (orthogonal flag through flag8c) nested as their own camera
// record, read as `entry->camera.` and passed to 0x163db0 as `&entry->camera`, 290; the cone scale, half extents and
// edges declared first and assigned afterwards 290 (the same code each). Body unchanged.
// M3 lane 15 r240 (fast screen with 0xc1a80, 0x141590, 0x163db0, 0x11f5f0 and 0x30bf0, all MATCH each run; control 290
// at 2830 B, +0x33). Retail's cone arm keeps the 1.0 constant in XMM6 (ours XMM4), forms the plane point y, z, x with
// the x product's scale first, and stores the bounds after the corner points as x0, y0, x1, y1. The round 84 lead
// measured again (entry declared ahead of the bounds, the cone arm clearing its entry by pointer, the bounds stored
// after the points in that order) 288 (-2); that with the four corners written all x then all y 287; with the bounds
// read back from the stored corners 288; with both 287 (-3, under the bar); round 84's form with the four projections
// and the bounds call through a named point pointer 553 (2798 B); main with that pointer alone 555 (2798 B). The rest
// is commutative operand and sum order in the projection rows (the sphere and cone rows differ in sum order through one
// helper). Body unchanged.
// M3 lane 5 r345 (reduced-image screens with 0xc1a80, 0x141590, 0x163db0, 0x11f5f0 and 0x30bf0, all MATCH each run;
// control 290 at 2830 B, +0x33). Helpers returning their result pointer, with the pointer used: the left normalize on the
// first cross's returned pointer 603 (2814 B, +0x2); that pointer kept for the normalize and the forward cross 605 (2847
// B, +0x2); the first cross on the negate's returned pointer 616 (2823 B, +0x1e). The up axis copied into the matrix,
// then negated in place 626 (at retail's 2840 B). The cone's bounds through an inline box around a centre and its corners
// through an inline corners-of-a-box 467 (2812 B); the corners first, from the centre and half extents, then the box 467
// (2812 B); the first pair with the half extents written into the call 461 (2816 B), as `extent / origin_offset * 0.5f`
// 588 (2793 B). The forward cross through cross_product_c1a80(up, left, forward) re-measured 433 (2821 B); with the two
// box helpers 514 (2794 B), with the corners first 513 (2794 B). Body unchanged.
// AC789. +0x33 is the exit distance. Four projections still fold different left-axis products.
// Use the input directly at unit scale, otherwise vector3f_scale 660, with dot3f 671 or the
// three axis products 673, alternate input via vector3f_assign 664. All grow the frame to 0x174.
// Project with the point count as bound 1199 or cursor 1228, completed face span 1197 or
// output span 1176. Each leaves a loop. Perspective products through point2f_set 315, view
// coordinates through real_point3d_set 499, numerator pair through point2f_set 508 or with
// planar_scale 530. The 315 form still scales left.i from XMM5 instead of reloading it.
// M3 lane 1 r269 (fast screens with 0xc1a80, 0x141590, 0x163db0, 0x11f5f0 and 0x30bf0, all MATCH each run; control
// 290 at 2830 B; aligned / register-masked rows in brackets, control [297/108]). The forward cross through
// cross_product_c1a80(up, left, forward) (re-measured 433 at 2821 B) crossed with the note's other levers, pairs not
// listed before: + a plane pointer in the cone arm 400 (2830 B) [395/101], + round 84's three pieces on that 398
// [369/87]; + the cone scale local dropped 583, with the plane pointer 436; + a named negative radius 599, with the
// plane pointer 514; + the sphere test in a bool 510, with the plane pointer 390 (2829 B) [389/96]; plane pointer +
// the parenthesised projection copy 545, + round 84's pieces 543; plane pointer + half extents in the edges 583;
// plane pointer + width and height named 603; plane pointer + normalize_inline 516; scale dropped + half extents in
// the edges 411 (2832 B) [350/105]; scale dropped + normalize_inline 499, + plane pointer 580. With the left
// normalize on separate source and result pointers: + scale dropped 433, + bool 392, + round 84's pieces 394 (2840 B)
// [376/93], + the parenthesised copy 539, + half extents in the edges 576, + plane pointer 513, + both 400.
// Left normalize spellings not listed before, as one-caller copies: the square root through an inline wrapper 290, an
// early return for the short vector 290 (same code; 433 each on the swapped forward cross, 400 for the early return
// with the plane pointer), a double reciprocal through scale_vector_by_double 659 (2762 B, +0x2), the length through
// dot3f_kij 598 (2777 B; its stepwise sum gives an exchange form of the x87 sum that retail does not have), through
// basis_dot_xzy with the early return 583 (2794 B), with the swapped cross and plane pointer 599. dot3f_kij crossed:
// swapped cross 539, + plane pointer 602; scale dropped 564; plane pointer 581; negative radius 547; half extents in
// the edges 479 (2813 B) [278/139], on which round 84's pieces 477 [252/125] (the closest aligned rows of this set),
// swapped cross 518, negative radius 509, swapped cross + plane pointer 529, scale dropped + negative radius 574,
// parenthesised copy 516, scale dropped 579, plane pointer 564, bool 522. Nothing below 290. Body unchanged.
// M3 lane 14 r270 (H2M_FAST with 0xc1a80/0x141590/0x163db0/0x11f5f0/0x30bf0, all MATCH; control 290 at 2830/2840 B,
// +0x33): the reference axis chosen by a switch on the face index (cases 1 and 3) 651 (2776 B), chosen from the
// face's direction instead of its index 549 (2823 B, +0x1e); the half extents as `0.5f * size * scale` 290; the three
// tail flags stored after 0x141590's call 290; the cone's corners through a point2f cursor 487 (2806 B); the plane
// offset stored ahead of the has-plane flag 554 (2803 B). On lane 1 r84's 288 lead (re-measured 288): the edges computed
// x0, y0, x1, y1, the orthogonal flag as a conditional, the half height ahead of the half width or the tail flags in
// address order 288 each; the plane distance written out in place of the dot helper 538 (2813 B); the cone depth in two
// steps 590 (2785 B); a short loop index 660 (2808 B). Body unchanged.
// M3 lane 11 r274 (fast screens; control 290 at 2830/2840 B, +0x33, frame 0x138): the cone branch tested by the point
// count instead of the shape's kind 576 (2816 B); the plane point initialised from the matrix position, then moved in
// place by the add-scaled helper 607 (2810 B, frame 0x144); the plane built in a local and copied into the entry 594
// (2826 B, frame 0x148); the projected center written to the entry's first point, then copied to the local 561 (2859
// B, frame 0x140); the matrix's left vector assigned before its forward vector 300 (2830 B). None below 290. Body
// unchanged.
// F670. The +0x33 exit distance hides the first store at +0x7b. Retail forms the entry
// before storing the third bound. Use the indexed clear's return, the cone clear's or
// both 606/651/589, select the entry in each arm 633. Both origins via real_point3d_set
// 528. Cone axes, reference or plane normal via vector3f_assign 399/681/603. The 681
// reloads left.i and gets all six forward products but loses the reference slot (0x12c).
// The shared inverse vector transform 495, with point2f_set for projections or also
// corners 495/495, planar_scale in place 499 (retail's k,j,i loads and i,k,j length
// sum, still no left.i reload), four-corner loop 496 (unrolled), normalize_inline 593,
// local forward cross 525. memcpy for reference, cone vectors, origins or all 290
// (same code)/600/562/573. Reference components with the shared transform 701, with
// normalize_inline 662, with the transform and planar_scale 702, all with frame 0x12c.
// @retail 0xc1d90
void __stdcall function_c1d90(s_light_frame_ab const *frame, s_light_shape_ab const *shape, s_light_projection_ab *entries, short *count)
{
    *count = (short)shape->kind == 0 ? 6 : 1;
    for (long i = 0; i < *count; i++)
    {
        box2f bounds = *g_4687dc;
        s_light_projection_ab *entry = &entries[i];
        memset(entry, 0, sizeof(*entry));
        if ((short)shape->kind == 0)
        {
            real radius = shape->sphere_render.radius;
            vector3f vertices[8] = {
                { radius, radius, -radius }, { -radius, radius, -radius },
                { -radius, -radius, -radius }, { radius, -radius, -radius },
                { radius, radius, radius }, { -radius, radius, radius },
                { -radius, -radius, radius }, { radius, -radius, radius }
            };
            long faces[6][4] = {
                { 0, 1, 2, 3 }, { 0, 3, 7, 4 }, { 0, 4, 5, 1 },
                { 1, 5, 6, 2 }, { 2, 6, 7, 3 }, { 4, 7, 6, 5 }
            };
            vector3f directions[6] = {
                { 0, 0, -1 }, { 1, 0, 0 }, { 0, 1, 0 },
                { -1, 0, 0 }, { 0, -1, 0 }, { 0, 0, 1 }
            };
            entry->depth = shape->sphere_render.radius;
            entry->orthogonal = false;
            entry->has_plane = false;
            vector3f_negate_ab(&directions[i], &entry->matrix.up);
            vector3f reference = *g_4687a8;
            if (i == 1 || i == 3)
                reference = *g_4687ac;
            cross3f_staged(&entry->matrix.up, &reference, &entry->matrix.left);
            normalize3d(&entry->matrix.left);
            cross3f_staged(&entry->matrix.left, &entry->matrix.up, &entry->matrix.forward);
            entry->matrix.position = shape->origin;
            entry->matrix.scale = 1.0f;
            light_projection_point_ab(&entry->matrix, &vertices[faces[i][0]], &entry->points[0]);
            light_projection_point_ab(&entry->matrix, &vertices[faces[i][1]], &entry->points[1]);
            light_projection_point_ab(&entry->matrix, &vertices[faces[i][2]], &entry->points[2]);
            light_projection_point_ab(&entry->matrix, &vertices[faces[i][3]], &entry->points[3]);
            entry->point_count = 4;
            function_11f5f0(&bounds, entry->points, entry->point_count);
        }
        else
        {
            *count = 1;
            memset(entries, 0, sizeof(*entries));
            entry = entries;
            entry->matrix.forward = shape->left;
            entry->matrix.left = frame->up;
            vector3f_negate_ab(&frame->forward, &entry->matrix.up);
            entry->matrix.position = shape->origin;
            entry->matrix.scale = 1.0f;
            entry->orthogonal = shape->kind == 1;
            entry->has_plane = shape->origin_offset > 0.0f;
            entry->plane_offset = shape->origin_offset;
            point3f plane_point;
            point_add_scaled_c35a0(&entry->matrix.position, &frame->forward, entry->plane_offset, &plane_point);
            entry->plane.n = frame->forward;
            entry->plane.d = dot_product_c1a80((vector3f const *)&plane_point, &entry->plane.n);
            entry->depth = shape->cone_render.far_distance + shape->origin_offset;
            point2f center;
            light_projection_point_ab(&entry->matrix, &shape->cone_render.direction, &center);
            real scale = 1.0f / shape->origin_offset;
            real half_width = shape->cone_render.width * scale * 0.5f;
            real half_height = shape->cone_render.height * scale * 0.5f;
            real x0 = center.x - half_width;
            real x1 = center.x + half_width;
            real y0 = center.y - half_height;
            real y1 = center.y + half_height;
            bounds.x0 = x0;
            bounds.x1 = x1;
            bounds.y0 = y0;
            bounds.y1 = y1;
            entry->points[0].x = x0; entry->points[0].y = y0;
            entry->points[1].x = x1; entry->points[1].y = y0;
            entry->points[2].x = x1; entry->points[2].y = y1;
            entry->points[3].x = x0; entry->points[3].y = y1;
            entry->point_count = 4;
        }
        entry->flag8c = true;
        entry->flag84 = true;
        entry->flag85 = false;
        function_141590(&entry->matrix, &entry->inverse);
        function_163db0((s_camera_163db0 *)entry, 0, &bounds, (s_frustum_1648d0 *)entry->frustum);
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

void function_1cae40(s_cluster_partition *partition, long data_index, long *first_cluster_reference);

void __declspec(noinline) function_c3220(long light_index);

/* takes a light out of the cluster partition if it is in it (0xc3220; 0xc0110 inlines it) */
PRIVATE __forceinline void light_partition_clear(long light_index)
{
    s_light_ab *light = &((s_light_ab *)g_4e030c->data)[light_index & 0xffff];
    if (light->flags & 2)
    {
        function_1cae40(&g_4e0310_partition, light_index, &light->first_cluster_reference);
        light->flags &= ~8;
    }
}

// @retail 0xc3220
void function_c3220(long light_index)
{
    light_partition_clear(light_index);
}

// @retail 0xc0110
void function_c0110()
{
    s_record_pool_iterator iterator;
    iterator.data = g_4e030c;
    iterator.index = NONE;
    iterator.datum_index = NONE;
    byte *light;
    while ((light = data_iterator_next_inlined(&iterator)) != 0)
    {
        if (*(long *)(light + 0x4c) == NONE && *(long *)(light + 0x58) == NONE && (light[2] & 8))
            light_partition_clear(iterator.datum_index);
    }
}

// @retail 0xc3260
void __stdcall function_c3260(long light_index, bool clear_object_flag)
{
    s_light_delete_view *light = &((s_light_delete_view *)g_4e030c->data)[light_index & 0xffff];
    if (light->flags & 8)
        light_partition_clear(light_index);
    long object_index = light->object_index;
    if (object_index != NONE && clear_object_flag)
    {
        byte *object = (byte *)((s_light_object_header_ab *)g_4e0300->data)[object_index & 0xffff].object;
        bool remaining = false;
        s_record_pool_iterator iterator;
        iterator.data = g_4e030c;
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
    record_pool_release(g_4e030c, light_index);
}

#include "object_queries.h"
#include "object_markers.h"
#include "matrix_transform.h"
#include "slot_handler.h"
struct s_partition_location;
void function_1cac60(dword const *bits, s_cluster_partition *partition, long data_index,
    long *first_cluster_reference, point3f const *point, real radius, s_partition_location const *location,
    long payload_size, void const *payload, bool *overflow);
bool first_person_weapon_get_marker(long object_index, long marker_name, point3f *position, vector3f *forward, vector3f *up);
bool __stdcall function_16a8e0(long flags, point3f const *point, real radius, long a, long b, point3f *out, real *distance);
void function_11bed0(s_location *location, point3f const *point);
point3f *transform4x3f_apply_point(transform4x3f const *matrix, point3f const *point, point3f *out);

// score 2 (was 2): exact in the reduced (--fast) image; in the full image the two reloads after the
// marker call (light_index from its stack home into EBP, the definition spill into EBX) come out in
// the other order, a scheduling tie that the contents of other files flip. Round 76 (m3 lane 10):
// the light and definition through typed record fields 234 fast (1032 bytes: the weapon-marker byte
// test becomes a dword shift-and-test); the same with that test written in the if 156 (1007 bytes);
// the one-use weapon-marker bool removed alone 156 (1007); the marker declared in the else arm 8
// fast (the forward load moves ahead of the position copy); the parameter-address local declared
// before the marker 2 plain (the same tie).
// M3 lane 16 r181 (each fast MATCH unless marked, then plain): the flags read declared ahead of the definition 2; the
// marker aggregate declared after the flags 2; the weapon-marker bool ahead of the marker-name call 2 (same code); the
// definition local renamed to sort after `light` 2; 0xc28b0's argument read through the parameter-address local 151
// fast, 153 plain (1013 bytes). The reduced image's CAVEAT names callee 0x16a8e0 as building differently there.
// @retail 0xc2d00
void __stdcall function_c2d00(long light_index)
{
    s_object_marker marker;
    long const *light_reference = &light_index;
    byte *light = g_4e030c->data + (*light_reference & 0xffff) * 0x110;
    byte *definition = g_4e3b44[*(long *)(light + 4) & 0xffff].bytes;
    word flags = *(word *)(light + 2);
    if (!(flags & 2))
        return;
    if (flags & 4)
        function_c0840((point3f *)(light + 0x84), (point3f *)(light + 0x90),
            (point3f *)(light + 0xa0), (real *)(light + 0x9c));
    short marker_index = *(short *)(light + 0x54);
    if (marker_index != NONE)
    {
        long marker_name = function_b8c40(*(long *)(light + 0x4c), marker_index);
        bool uses_weapon_marker = (definition[0] & 0x20) != 0;
        if (uses_weapon_marker &&
            first_person_weapon_get_marker(*(long *)(light + 0x4c), marker_name,
                (point3f *)(light + 0x84), (vector3f *)(light + 0xac), (vector3f *)(light + 0xb8)))
        {
            point_add_scaled_c35a0((point3f *)(light + 0x84), (vector3f *)(light + 0xac), 1.0f, (point3f *)(light + 0x90));
        }
        else
        {
            function_b8d30(*(long *)(light + 0x4c), marker_name, &marker, 1, false);
            point3f *position = (point3f *)(light + 0x84);
            *position = marker.matrix.position;
            *(vector3f *)(light + 0xac) = marker.matrix.forward;
            *(vector3f *)(light + 0xb8) = marker.matrix.up;
            point_add_scaled_c35a0((point3f *)(light + 0x84), (vector3f *)(light + 0xac), 1.0f, (point3f *)(light + 0x90));
        }
    }
    else
    {
        long parent_index = *(long *)(light + 0x58);
        if (parent_index != NONE)
        {
            s_slot_object_view *object = object_get(parent_index);
            transform4x3f *matrix = object_node_matrix(object, *(short *)(light + 0x5c));
            transform4x3f_apply_point(matrix, (point3f *)(light + 0x60), (point3f *)(light + 0x84));
            matrix_transform_vector(matrix, (vector3f *)(light + 0x6c), (vector3f *)(light + 0xac));
            matrix_transform_vector(matrix, (vector3f *)(light + 0x78), (vector3f *)(light + 0xb8));
            point_add_scaled_c35a0((point3f *)(light + 0x84), (vector3f *)(light + 0xac), 1.0f, (point3f *)(light + 0x90));
        }
    }
    function_c28b0(light_index);
    if (!(light[2] & 8) && *(short *)(light + 0x48) == NONE &&
        (*(long *)definition & 0x8000) && *(real *)(light + 0x24) > 0.0f)
    {
        real distance;
        function_16a8e0(0xd800001, (point3f *)(light + 0x18), *(real *)(light + 0x24),
            light_index, NONE, (point3f *)(light + 0x18), &distance);
        *(point3f *)(light + 0x38) = *(point3f *)(light + 0x18);
    }
    s_location *location = (s_location *)(light + 0x44);
    function_11bed0(location, (point3f *)(light + 0x38));
    if (*(short *)(light + 0x48) == NONE && (!(light[2] & 1) || (*(long *)definition & 8)))
    {
        long owner_index = *(long *)(light + 0x4c);
        if (owner_index != NONE)
            object_get_root_location(owner_index, location);
        else
        {
            long parent_index = *(long *)(light + 0x58);
            if (parent_index != NONE)
                object_get_root_location(parent_index, location);
            else
                function_11bed0(location, (point3f *)(light + 0x18));
        }
    }
    bool overflow;
    function_1cac60(NULL, &g_4e0310_partition, light_index, (long *)(light + 0x10), (point3f *)(light + 0x18),
        *(real *)(light + 0x24), (s_partition_location *)location, 0, NULL, &overflow);
    light[2] |= 8;
}

#include "data_array.h"

void function_141ce0(real a, real b, real c, transform4x3f *out);
real function_30bf0(vector3f *vector);
void __stdcall function_c0c80(long light_index);

#define FLAG(bit) (1 << (bit))
#define SET_FLAG(flags, bit, value) ((value) ? ((flags) |= FLAG(bit)) : ((flags) &= ~FLAG(bit)))

/* creates the light of a scenario placement: its frame from the placement's
   rotation, aimed at the placement's target, and its far point; NONE when the
   pool is full or the light is not wanted */
// @retail 0xc0520
long __stdcall function_c0520(long tag_index, long placement_index, bool force,
    s_light_placement_ab *placement)
{
    byte const *source = (byte const *)placement;
    byte const *definition = g_4e3b44[tag_index & 0xffff].bytes;
    long result = NONE;
    bool create = true;
    if ((definition[0] & 1) || (*(short const *)(source + 0x40) == 3 && !force))
        create = false;
    if (*(long const *)(definition + 0x94) != NONE || create)
    {
        result = record_pool_allocate(g_4e030c);
        if (result != NONE)
        {
            byte *light = g_4e030c->data + (result & 0xffff) * 0x110;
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
            function_c19f0(result, &shape);
            transform4x3f matrix;
            function_141ce0(*(real const *)(source + 0x14), *(real const *)(source + 0x18),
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
            real length = function_30bf0(&direction);
            if (!(length != 0.0f))
                direction = matrix.up;
            else
            {
                if ((short)shape.kind != 0 && dot_product_c1a80(forward, &direction) < 0.5f)
                    direction = matrix.up;
            }
            if ((short)shape.kind == 0)
                distance = shape.sphere.radius_a > shape.sphere.radius_b ? shape.sphere.radius_a : shape.sphere.radius_b;
            else
                distance = dot_product_c1a80(forward, &direction) * shape.cone.values[4];
            point_add_scaled_c35a0(position, &direction, distance, (point3f *)(light + 0x90));
            if (!(definition[0] & 9))
            {
                point_add_scaled_c35a0(position, &direction, 0.001f, (point3f *)(light + 0x84));
            }
            function_c0c80(result);
            *(long *)(light + 0xc) = g_4e0308 - 1;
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

// @retail 0xc09c0
void function_c09c0(long mode)
{
    s_light_setup_scenario_ab *scenario = (s_light_setup_scenario_ab *)g_4e0350;
    bool force = mode == 5 || mode == 4;
    long *count = &scenario->placement_count;
    for (long i = 0; i < *count; ++i)
    {
        s_light_placement_ab *placement = &((s_light_setup_scenario_ab *)g_4e0350)->placements[i];
        long palette_index = placement->palette_index;
        if (palette_index != NONE && palette_index >= 0 &&
            palette_index < ((s_light_setup_scenario_ab *)g_4e0350)->palette_count)
        {
            s_light_palette_setup_ab const *entry =
                &((s_light_setup_scenario_ab *)g_4e0350)->palette[palette_index];
            if (entry->tag_index != NONE)
                function_c0520(entry->tag_index, i, force, placement);
        }
    }
}


bool __stdcall function_bab40(long object_index, long name, real *value);
bool function_bad50(long object_index, long index, point3f *out);
color3f *function_131c20(color3f *result, color3f const *a, color3f const *b, dword flags, real t);
color3f *function_131d60(color4f const *a, color4f const *b, dword flags, color3f *result,
    color3f const *tint, real t);
long function_baf80(long object_index);
bool object_or_parent_hidden(long object_index);
bool function_b9d20(long object_index);
struct s_object_list;
extern s_object_list *g_4de2f4;


// @retail 0xc0c80
void __stdcall function_c0c80(long light_index)
{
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
    s_light_dynamic *light = &((s_light_dynamic *)g_4e030c->data)[light_index & 0xffff];
    byte *definition = g_4e3b44[light->tag_index & 0xffff].bytes;
    long object_index = NONE;
    byte *object = NULL;
    if (light->owner != NONE)
    {
        object_index = light->owner;
        object = *(byte **)(g_4e0300->data + (object_index & 0xffff) * 12 + 8);
    }
    else if (light->parent != NONE)
    {
        object_index = light->parent;
        object = *(byte **)(g_4e0300->data + (object_index & 0xffff) * 12 + 8);
    }
    if (light->function_index != NONE)
    {
        color3f tint;
        color4f second, first, pair_second, pair_first;
        tint = *(color3f *)g_468710;
        *(color3f *)&first.red = *(color3f *)(definition + 0x58);
        *(color3f *)&second.red = *(color3f *)(definition + 0x64);
        second.alpha = 1.0f;
        first.alpha = 1.0f;
        *(color3f *)&pair_first.red = *(color3f *)(definition + 0x40);
        *(color3f *)&pair_second.red = *(color3f *)(definition + 0x4c);
        pair_second.alpha = 1.0f;
        pair_first.alpha = 1.0f;
        real *fraction = &light->fraction;
        function_bab40(object_index, light->name, fraction);
        function_bad50(object_index, light->colour_index, (point3f *)&tint);
        function_131d60(&first, &second, *(dword *)(definition + 0x34),
            &light->colour, &tint, *fraction);
        function_131d60(&pair_first, &pair_second, *(dword *)(definition + 0x34),
            &light->pair_colour, &tint, light->fraction);
        real blend = light->fraction;
        light->intensity = (1.0f - blend) *
            *(real *)(definition + 0x70) + *(real *)(definition + 0x74) * blend;
    }
    else if (light->flags & 0x10)
    {
        real elapsed = (real)(g_510c54->game_time - light->start_time);
        real duration = (real)g_510c54->field_2_3 * *(real *)(definition + 0xb0);
        real fraction = function_17ca10(elapsed / duration, *(short *)(definition + 0xb6));
        light->fraction = (1.0f - fraction) * light->scale;
        function_131c20(&light->colour, (color3f *)(definition + 0x58), (color3f *)(definition + 0x64), *(dword *)(definition + 0x34), light->fraction);
        function_131c20(&light->pair_colour, (color3f *)(definition + 0x40), (color3f *)(definition + 0x4c), *(dword *)(definition + 0x34), light->fraction);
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
    function_c0b00((s_light_animation_ab *)(definition + 0xc0), light_index,
        light->fraction, &light->intensity, (vector3f *)&light->colour, light->pair);
    light->fade = 0.0f;
    if (object)
    {
        byte *parent = *(byte **)(g_4e0300->data + (function_baf80(object_index) & 0xffff) * 12 + 8);
        if (((1 << parent[0xaa]) & 3) && *(real *)(parent + 0x2b0) > 0.0f &&
            !(g_4e3b44[light->tag_index & 0xffff].bytes[0] & 0x80))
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
            if ((object_index == NONE || (!object_or_parent_hidden(object_index) && function_b9d20(object_index))) &&
                g_4de2f4 && *(byte *)g_4de2f4)
                function_c2d00(light_index);
        }
    }
    else if (light->flags & 2)
    {
        if (light->flags & 8) function_c3220(light_index);
        light->flags &= ~2;
    }
}


void function_1cabc0(s_cluster_partition *partition, char const *name, long payload_size);

// @retail 0xbffa0
void function_bffa0()
{
    s_record_pool *lights = data_new_inlined("lights", 0x15e, 0x110, 0, g_510c2c);
    g_4e030c = lights;
    long size = 12;
    byte *allocation = game_state_globals.base_address + game_state_globals.cpu_allocation_size;
    game_state_globals.cpu_allocation_size += size;
    function_163ba0(&game_state_globals.allocation_size_checksum, &size, sizeof(size));
    g_5107e8 = (s_5107e8 *)allocation;
    g_5107e8->flag8 = true;
    if (lights)
    {
        function_1cabc0(&g_4e0310_partition, "light", 0);
    }
}


// @retail 0xc1720
long __stdcall function_c1720(long object_index, byte remove_from_partition, byte update)
{
    long count = 0;
    s_data_datum_iterator iterator;
    iterator.data = g_4e030c;
    iterator.datum_index = NONE;
    iterator.index = NONE;
    while (data_datum_iterator_next_inlined(&iterator))
    {
        if (*(long *)(iterator.datum + 0x58) == object_index)
        {
            if (remove_from_partition)
                light_partition_clear(iterator.datum_index);
            if (update)
                function_c2d00(iterator.datum_index);
            ++count;
        }
    }
    return count;
}


struct s_c0230_flags
{
    word low : 4;
    word bit4 : 1;
    word high : 11;
};

// @retail 0xc0230
long __stdcall function_c0230(long tag_index, long object_index, short node_index, long name, short value)
{
    byte *definition = g_4e3b44[tag_index & 0xffff].bytes;
    long result = NONE;
    bool permitted = g_4e6948->state == 5 || g_4e6948->state == 4;
    bool limited = *(short *)(definition + 0xa4) == 2;
    if ((definition[0] & 1) && *(long *)(definition + 0x94) == NONE)
        goto done;
    if (!permitted && limited)
        goto done;
    result = record_pool_allocate(g_4e030c);
    if (result != NONE)
    {
        byte *light = g_4e030c->data + (result & 0xffff) * 0x110;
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
        ((s_c0230_flags *)(light + 2))->bit4 = 0;
        *(long *)(light + 0x10) = NONE;
        function_c0c80(result);
        *(long *)(light + 0xc) = g_4e0308 - 1;
        *(long *)(light + 0x10c) = NONE;
    }
done:
    return result;
}



/* updates every light; a flag 8 light whose object (or its second object)
   has header bit 2 set leaves the cluster partition and goes to 0xc2d00, and
   a flag 0x10 light past its lifetime goes to 0xc3260 */
// @retail 0xc1400
void function_c1400()
{
    long time = g_510c54->game_time;
    s_record_pool *pool = g_4e030c;
    long index = data_datum_index(pool, function_16bc00(pool, 0));
    while (index != NONE)
    {
        byte *light = g_4e030c->data + (index & 0xffff) * 0x110;
        byte *definition = g_4e3b44[*(long *)(light + 4) & 0xffff].bytes;
        function_c0c80(index);
        if (light[2] & 8)
        {
            bool object_flagged;
            if (*(long *)(light + 0x4c) != NONE)
                object_flagged = (bool)(((dword)(g_4e0300->data + (*(long *)(light + 0x4c) & 0xffff) * 12)[2] >> 2) & 1);
            else if (*(long *)(light + 0x58) != NONE)
                object_flagged = (bool)(((dword)(g_4e0300->data + (*(long *)(light + 0x58) & 0xffff) * 12)[2] >> 2) & 1);
            else
                object_flagged = false;
            if (object_flagged)
            {
                light_partition_clear(index);
                function_c2d00(index);
            }
        }
        if ((light[2] & 0x10) && (real)(time - *(long *)(light + 0x14))
            > (real)*(short *)((byte *)g_510c54 + 2) * *(real *)(definition + 0xb0))
            function_c3260(index, true);
        index = data_datum_index(g_4e030c, data_find_index(g_4e030c, index == NONE ? 0 : (index & 0xffff) + 1));
    }
}



// @retail 0xc0350
long function_c0350(long tag_index, long object_index, long node_index, point3f const *position,
    vector3f const *forward, vector3f const *up, real scale)
{
    long result = record_pool_allocate(g_4e030c);
    if (result != NONE)
    {
        byte *light = g_4e030c->data + (result & 0xffff) * 0x110;
        byte *definition = g_4e3b44[tag_index & 0xffff].bytes;
        *(word *)(light + 2) = 0;
        *(long *)(light + 4) = tag_index;
        *(long *)(light + 0x14) = g_510c54->game_time;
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
            byte *object = *(byte **)(g_4e0300->data + (object_index & 0xffff) * 12 + 8);
            *(point3f *)(light + 0x60) = *position;
            *(vector3f *)(light + 0x6c) = *forward;
            *(vector3f *)(light + 0x78) = *up;
            *(long *)(light + 0x58) = object_index;
            *(short *)(light + 0x5c) = (short)node_index;
            *(dword *)(object + 4) |= 0x40;
        }
        function_c0c80(result);
        *(long *)(light + 0xc) = g_4e0308 - 1;
        *(long *)(light + 0x10c) = NONE;
    }
    return result;
}
