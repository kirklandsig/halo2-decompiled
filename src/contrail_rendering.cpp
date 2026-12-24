// @flags /O2 /arch:SSE /Gr
// Draws the contrails: turns the points of each contrail into a ribbon of two vertices per point and queues
// it with the transparent geometry. Also computes the shader constants of the light that is about to be
// drawn.

#include "projection_storage.h"

#include "base_definitions.h"
#include "camera_storage.h"
#include <math.h>
#include "vector_magnitudes.h"
#include "render_pass_states.h"
#include "globals.h"
#include "object_tag_definitions.h"

#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

#include "vector_products.h"
#include "normalize3d.h"

// Builds the light's projection and falloff from its shape and placement. old20 and old30 receive the
// texture rows before the offset. The largest scaled color component sets *mode to the number of halvings
// before clamping to [0, 1]. Values in (1, 2] get one halving and values above 2 get two.
// @retail 0x497a0
void light_build_projection_constants(
	s_view_source *source,
	s_view_result *result,
	s_view_camera *camera,
	s_view_flags *flags,
	vector3f const *c_in,
	vector3f const *d_in,
	real scale,
	long *mode,
	vector4f *old20,
	vector4f *old30)
{
	s_view_shape_0 *shape0 = NULL;
	s_view_shape_1 *shape1 = NULL;
	real inv = -1.0f;
	if (source->type_low == 0)
		shape0 = &source->shape0;
	else
		shape1 = &source->shape1;

	bool special = ((0x20 & flags->flags)) && (0x40000 & flags->flags);
	point3f light_origin = special ? g_render_view_storage.camera.position : source->origin;
	vector3f frame_forward = special ? g_render_view_storage.camera.forward : camera->forward;
	vector3f light_direction = special ? g_render_view_storage.camera.forward : (shape1 ? shape1->direction : camera->forward);
	vector3f frame_up = special ? g_render_view_storage.camera.up : camera->up;
	vector3f w;

	if (special)
	{
		vector3f c;
		cross3f_staged(&frame_up, &frame_forward, &c);
		/* The light sways with the position of the camera. As in the original, the sum x * 5.6 + y goes to
		   the sine without being rounded to a float. */
		real s1 = sinf(g_render_view_storage.camera.position.x * 5.6f + g_render_view_storage.camera.position.y);
		real s0 = (real)((sin(g_render_view_storage.camera.position.x * 8.2f) * sin(g_render_view_storage.camera.position.x) * cos(g_render_view_storage.camera.position.y * 7.8f) + cos(g_render_view_storage.camera.position.y * 7.75f)) * 0.5f);
		vector3f_add_scaled((vector3f const *)&light_origin, &frame_up, s0 * 0.03f, (vector3f *)&light_origin);
		vector3f_add_scaled((vector3f const *)&light_origin, &c, s1 * 0.025f, (vector3f *)&light_origin);
		cross3f_staged(&frame_forward, &frame_up, &w);
	}
	else
	{
		w = source->left;
	}

#if GAME_BUILD
	/* The original tests for mode 1 alone, so any other mode runs case 2, and lights have mode 0 while one
	   level gives way to the next. The PC version spells this out, because its compiler may drop a mode
	   without a case. */
	switch (flags->projection_mode == 1 ? 1 : 2)
#else
	switch (flags->projection_mode)
#endif
	{
		case 1:
			if (shape1)
			{
				inv = -1.0f / (shape1->far_distance - shape1->near_distance);
			}
			break;

		case 2:
		{
			inv = -1.0f / (shape0 ? shape0->radius : shape1->far_distance);
			break;
		}
		default:
			__assume(0);
	}

	if (source->type != 1)
	{
		result->origin = light_origin;
		result->origin_w = 1.0f;
		result->origin_copy = light_origin;
	}

	if (source->type == 0)
	{
		result->texture_u_axis.i = source->left.i * inv;
		result->texture_u_axis.j = source->left.j * inv;
		result->texture_u_axis.k = source->left.k * inv;
		result->texture_v_axis.i = camera->up.i * inv;
		result->texture_v_axis.j = camera->up.j * inv;
		result->texture_v_axis.k = camera->up.k * inv;
		result->texture_u_bias = 0.0f;
		result->texture_v_bias = 0.0f;
	}
	else if (source->type != 1)
	{
		vector3f r;
		vector3f s;
		cross3f_staged(&light_direction, &frame_up, &r);
		cross3f_staged(&light_direction, &w, &s);
		real r_scale = -1.0f / shape1->slope_x;
		vector3f_add_scaled(&frame_forward, &r, r_scale, &r);
		real s_scale = -1.0f / shape1->slope_y;
		vector3f_add_scaled(&frame_forward, &s, s_scale, &s);
		vector3f_scale(&r, inv * 0.5f, &result->texture_u_axis);
		vector3f_scale(&s, inv * 0.5f, &result->texture_v_axis);
		result->texture_u_bias = 0.0f;
		result->texture_v_bias = 0.0f;
	}

#if GAME_BUILD
	switch (flags->projection_mode == 1 ? 1 : 2) /* Mode 0 also uses case 2 here. */
#else
	switch (flags->projection_mode)
#endif
	{
	case 1:
	{
		vector3f const * up = special ? &g_render_view_storage.camera.forward : &camera->forward;
		if (source->type != 1)
		{
			result->depth_axis.i = up->i * inv;
			result->depth_axis.j = up->j * inv;
			result->depth_axis.k = up->k * inv;
			real depth_offset = shape1->near_distance + source->origin_offset;
			result->depth_bias = inv * depth_offset;
			if (0x20 & flags->flags)
			{
				result->falloff_axis = *g_real_math_zero_vector3d;
				result->falloff_bias = 1.0f;
			}
			else
			{
				real h = 0.5f * ((shape1->far_distance - shape1->near_distance) * 0.025f);
				result->falloff_axis.i = result->depth_axis.i * h;
				result->falloff_axis.j = result->depth_axis.j * h;
				result->falloff_axis.k = result->depth_axis.k * h;
				real bias = source->origin_offset + 0.0078125f;
				result->falloff_bias = bias * h * inv + 0.5f;
			}
		}
		break;
	}

	case 2:
	{
		result->depth_axis.i = frame_forward.i * inv;
		result->depth_axis.j = frame_forward.j * inv;
		result->depth_axis.k = frame_forward.k * inv;
		result->depth_bias = inv * 0.5f;
		result->falloff_axis = *g_real_math_zero_vector3d;
		result->falloff_bias = 0.0f;
		break;
	}
	default:
		__assume(0);
	}

	*old20 = *(vector4f *)&result->texture_u_axis;
	*old30 = *(vector4f *)&result->texture_v_axis;
	vector3f_add_scaled(&result->texture_u_axis, &result->depth_axis, camera->texture_offset_u, &result->texture_u_axis);
	vector3f_add_scaled(&result->texture_v_axis, &result->depth_axis, camera->texture_offset_v, &result->texture_v_axis);

	vector3f c = *c_in;
	vector3f d = *d_in;
	vector3f_scale(&c, scale, &c);
	vector3f_scale(&d, scale, &d);
	real mc = MAX(c.i, MAX(c.j, c.k));
	real md = MAX(d.i, MAX(d.j, d.k));
	real m = MAX(mc, md);

	if (m > 2.0f)
	{
		result->primary_red = PIN(c.i * 0.25f, 0.0f, 1.0f);
		result->primary_green = PIN(c.j * 0.25f, 0.0f, 1.0f);
		result->primary_blue = PIN(c.k * 0.25f, 0.0f, 1.0f);
		result->secondary_red = PIN(d.i * 0.25f, 0.0f, 1.0f);
		result->secondary_green = PIN(d.j * 0.25f, 0.0f, 1.0f);
		result->secondary_blue = PIN(d.k * 0.25f, 0.0f, 1.0f);
		*mode = 2;
	}
	else if (m > 1.0f)
	{
		result->primary_red = PIN(c.i * 0.5f, 0.0f, 1.0f);
		result->primary_green = PIN(c.j * 0.5f, 0.0f, 1.0f);
		result->primary_blue = PIN(c.k * 0.5f, 0.0f, 1.0f);
		result->secondary_red = PIN(d.i * 0.5f, 0.0f, 1.0f);
		result->secondary_green = PIN(d.j * 0.5f, 0.0f, 1.0f);
		result->secondary_blue = PIN(d.k * 0.5f, 0.0f, 1.0f);
		*mode = 1;
	}
	else
	{
		result->primary_red = PIN(c.i, 0.0f, 1.0f);
		result->primary_green = PIN(c.j, 0.0f, 1.0f);
		result->primary_blue = PIN(c.k, 0.0f, 1.0f);
		result->secondary_red = PIN(d.i, 0.0f, 1.0f);
		result->secondary_green = PIN(d.j, 0.0f, 1.0f);
		result->secondary_blue = PIN(d.k, 0.0f, 1.0f);
		*mode = 0;
	}
}

real curve_evaluate_transition(real value, short curve);

// The opacity of a ribbon point by the angle between its normal and the direction to the camera. Mode 0 does
// not fade, mode 1 fades a ribbon seen from its edge, mode 2 one seen from its face. Bit 0x40 of flags bends
// the fade along a curve. The order of the parameters and the unused address match the original's code.
// @retail 0x42c50
real contrail_point_get_angle_fade(point3f const *position, vector3f const *normal, byte const *flags, short mode)
{
	(void)&flags;
	real result = 1.0f;
	if (mode)
	{
		real x = g_render_view_storage.camera.position.x - position->x;
		real y = g_render_view_storage.camera.position.y - position->y;
		real z = g_render_view_storage.camera.position.z - position->z;
		result = (real)fabs((z * normal->k + y * normal->j + x * normal->i) / sqrt(z * z + y * y + x * x));
		if (*flags & 0x40)
			result = curve_evaluate_transition(result, 2);
		if (mode == 2)
			result = 1.0f - result;
	}
	return result;
}

extern s_record_pool *g_contrail_points;
bool object_get_tint_color(long object_index, long index, point3f *out);

/* The renderer reads these fields of s_contrail_datum from contrail_points.cpp. */
struct s_ribbon_source
{
    byte unknown00[8];
    long object_index;
    short marker_index;
    byte unknown0e[6];
    real scale;
    byte unknown18[4];
    real u, v;
    byte unknown24[12];
    short point_count[4];
    long point_index[4];
};

/* Flag 0x10 scales the width by the point's scale. Flag 0x20 uses that scale to blend from lower
   to upper, otherwise the color is upper. During a transition the current state's 0x20 controls both
   colors, while each state uses its own width flag. */
struct s_ribbon_state
{
    byte unknown00[0x18];
    real width;
    color4f lower, upper;
    dword flags;
};

/* By default the oldest point is transparent, as is the newest when there are more than two points.
   In render_flags, 1 preserves the newest point's alpha, 2 preserves the oldest's and 0x80 skips object
   tinting. In scale_flags, 0x40 and 0x80 let the contrail's scale multiply u_step and v_width. */
struct s_ribbon_definition
{
    word render_flags, scale_flags;
    byte unknown04[0x14];
    short mode;
    byte unknown1a[2];
    real u_step, v_width;
    byte unknown24[0xc4];
    long state_count;
    s_ribbon_state *states;
};

/* This view of s_contrail_point_datum uses state_time as the blend between states. */
struct s_ribbon_point
{
    short salt;
    byte flags;
    char state;
    real transition, unknown08, scale;
    byte unknown10[0xc];
    point3f position;
    vector3f velocity;
    long next;
};

/* For each ribbon, normal tells contrail_fill_vertices whether angle fading needs vertex normals. */
struct s_ribbon_input
{
    s_ribbon_source *source;
    s_ribbon_definition *definition;
    short slot, unknown0a;
    byte *shader;
    bool normal;
    byte unknown11[3];
    long vertex_count;
};

struct s_ribbon_vertex
{
    point3f position;
    real u, v;
    dword color;
};

/* Packs the color like pack_color4f, with alpha in the high byte and no clamping. */
PRIVATE __forceinline dword ribbon_pixel(color4f const *color)
{
    long b, g, r, a;
    real scale = 255.0f;
    dword pixel = 0;
    __asm
    {
        mov edx, color
        fld dword ptr [edx]
        fld dword ptr [edx + 4]
        fld dword ptr [edx + 8]
        fld dword ptr [edx + 12]
        fld scale
        fmul st(4), st(0)
        fmul st(3), st(0)
        fmul st(2), st(0)
        fmulp st(1), st(0)
        fistp b
        fistp g
        fistp r
        fistp a
        mov edx, b
        mov ebx, g
        mov ecx, r
        mov eax, a
        shl ebx, 8
        shl ecx, 0x10
        shl eax, 0x18
        or edx, ebx
        or edx, ecx
        or edx, eax
        mov pixel, edx
    }
    return pixel;
}

// contrail_queue_ribbon registers this callback to build both edges of the ribbon. Mode 0 is upright,
// modes 1 and 2 are flat and mode 4 faces the camera. Other modes return false.
// The order of operations and the vector for the two texture values match the original's code.
// @retail 0x42cf0
bool __stdcall contrail_fill_vertices(s_ribbon_vertex *vertices, long unknown, s_ribbon_input *input)
{
    s_ribbon_vertex *vertex = vertices;
    s_ribbon_source *source = input->source;
    s_ribbon_definition *definition = input->definition;
    real u = source->u;
    vector2f texture_scale;
    texture_scale.i = definition->u_step;
    if (definition->scale_flags & 0x40)
        texture_scale.i *= source->scale;
    real u_step = -texture_scale.i;
    real v = source->v;
    texture_scale.j = definition->v_width;
    if (definition->scale_flags & 0x80)
        texture_scale.j *= source->scale;
    texture_scale.j += v;
    long index = source->point_index[input->slot];
    s_ribbon_point *previous = NULL;
    while (index != NONE)
    {
        s_ribbon_point *point = (s_ribbon_point *)(g_contrail_points->data + (index & 0xffff) * 0x38);
        long state_index;
        if (point->state < 0)
            state_index = 0;
        else
        {
            state_index = point->state;
            if (state_index > definition->state_count - 1)
                state_index = definition->state_count - 1;
        }
        color4f color;
        real width;
        if (state_index != point->state)
        {
            width = 0.0f;
            memset(&color, 0, sizeof(color));
        }
        else
        {
            s_ribbon_state *state = &definition->states[point->state];
            real scale = 1.0f;
            if (state->flags & 0x20)
                scale = point->scale;
            real state_width = state->width;
            if (state->flags & 0x10)
                state_width *= point->scale;
            width = state_width;
            color.alpha = (state->upper.alpha - state->lower.alpha) * scale + state->lower.alpha;
            color.red = (state->upper.red - state->lower.red) * scale + state->lower.red;
            color.green = (state->upper.green - state->lower.green) * scale + state->lower.green;
            color.blue = (state->upper.blue - state->lower.blue) * scale + state->lower.blue;
            if (point->flags & 2)
            {
                s_ribbon_state *next = &definition->states[point->state + 1];
                real transition = point->transition;
                real next_width = next->width;
                if (next->flags & 0x10)
                    next_width *= point->scale;
                color4f next_color;
                next_color.alpha = (next->upper.alpha - next->lower.alpha) * scale + next->lower.alpha;
                next_color.red = (next->upper.red - next->lower.red) * scale + next->lower.red;
                next_color.green = (next->upper.green - next->lower.green) * scale + next->lower.green;
                next_color.blue = (next->upper.blue - next->lower.blue) * scale + next->lower.blue;
                width = (next_width - state_width) * transition + state_width;
                color.alpha += (next_color.alpha - color.alpha) * transition;
                color.red += (next_color.red - color.red) * transition;
                color.green += (next_color.green - color.green) * transition;
                color.blue += (next_color.blue - color.blue) * transition;
            }
        }
        long object_index = source->object_index;
        if (object_index != NONE && !(definition->render_flags & 0x80))
        {
            point3f tint = *g_color_rgb_white;
            byte *object = *(byte **)(g_object_headers->data + (object_index & 0xffff) * 12 + 8);
            s_object_definition *object_tag = (s_object_definition *)g_tag_instances[(*(long *)object) & 0xffff].bytes;
            byte *markers = (byte *)object_tag->attachments.address;
            object_get_tint_color(object_index, *(short *)(markers + source->marker_index * 24 + 12), &tint);
            for (long c = 0; c < 3; ++c)
                (&color.red)[c] *= (&tint.x)[c];
        }
        real half_width = width;
        half_width *= 0.5f;
        s_ribbon_vertex *outer = &vertex[1];
        vertex[0].u = u;
        vertex[0].v = v;
        outer->u = u;
        outer->v = texture_scale.j;
        point3f first, second;
        vector3f normal;
        switch (definition->mode)
        {
        case 0:
            second.x = point->position.x;
            second.y = point->position.y;
            second.z = point->position.z - half_width;
            first.x = point->position.x;
            first.y = point->position.y;
            first.z = point->position.z + half_width;
            if (input->normal)
            {
                if (previous)
                {
                    normal.i = previous->position.y - point->position.y;
                    normal.j = point->position.x - previous->position.x;
                }
                else
                {
                    s_ribbon_point *neighbor = (s_ribbon_point *)(g_contrail_points->data + (point->next & 0xffff) * 0x38);
                    normal.i = point->position.y - neighbor->position.y;
                    normal.j = neighbor->position.x - point->position.x;
                }
                normal.k = 0.0f;
                normalize3d(&normal);
            }
            break;
        case 1:
        case 2:
            {
                vector2f side;
                if (previous)
                {
                    side.i = previous->position.y - point->position.y;
                    side.j = point->position.x - previous->position.x;
                }
                else
                {
                    s_ribbon_point *neighbor = (s_ribbon_point *)(g_contrail_points->data + (point->next & 0xffff) * 0x38);
                    side.i = point->position.y - neighbor->position.y;
                    side.j = neighbor->position.x - point->position.x;
                }
                normalize2d_fast(&side);
                real offset_x = side.i * half_width;
                real offset_y = side.j * half_width;
                second.x = point->position.x - offset_x; second.y = point->position.y - offset_y; second.z = point->position.z;
                first.x = point->position.x + offset_x; first.y = point->position.y + offset_y; first.z = point->position.z;
                if (input->normal) normal = *g_real_math_up3d;
            }
            break;
        case 4:
            {
                vector3f view, direction, side;
                if (previous)
                {
                    view.i = g_render_view_storage.camera.position.x - previous->position.x; view.j = g_render_view_storage.camera.position.y - previous->position.y; view.k = g_render_view_storage.camera.position.z - previous->position.z;
                    direction.i = point->position.x - previous->position.x;
                    direction.j = point->position.y - previous->position.y;
                    direction.k = point->position.z - previous->position.z;
                }
                else
                {
                    s_ribbon_point *neighbor = (s_ribbon_point *)(g_contrail_points->data + (point->next & 0xffff) * 0x38);
                    view.i = g_render_view_storage.camera.position.x - point->position.x; view.j = g_render_view_storage.camera.position.y - point->position.y; view.k = g_render_view_storage.camera.position.z - point->position.z;
                    direction.i = neighbor->position.x - point->position.x;
                    direction.j = neighbor->position.y - point->position.y;
                    direction.k = neighbor->position.z - point->position.z;
                }
                cross3f(&view, &direction, &side);
                normalize3d(&side);
                second.x = point->position.x - side.i * half_width; second.y = point->position.y - side.j * half_width; second.z = point->position.z - side.k * half_width;
                first.x = point->position.x + side.i * half_width; first.y = point->position.y + side.j * half_width; first.z = point->position.z + side.k * half_width;
                if (input->normal)
                {
                    cross3f(&direction, &side, &normal);
                    normalize3d(&normal);
                }
            }
            break;
        default:
            return false;
        }
        vertex[0].position.x = first.x;
        vertex[0].position.y = first.y;
        vertex[0].position.z = first.z;
        outer->position.x = second.x;
        outer->position.y = second.y;
        outer->position.z = second.z;
        color.alpha *= contrail_point_get_angle_fade(&point->position, &normal, (byte *)definition, *(short *)(input->shader + 0x2c));
        color.alpha = PIN(color.alpha, 0.0f, 1.0f);
        outer->color = vertex[0].color = ribbon_pixel(&color);
        vertex += 2;
        u += u_step;
        previous = point;
        index = point->next;
    }
    vertex -= input->vertex_count;
    if (!(definition->render_flags & 1) && source->point_count[input->slot] > 2)
    {
        dword faded = vertex[0].color & 0xffffff;
        vertex[0].color = faded;
        vertex[1].color = faded;
    }
    if (!(definition->render_flags & 2))
    {
        dword faded = vertex[input->vertex_count - 1].color & 0xffffff;
        vertex[input->vertex_count - 1].color = faded;
        vertex[input->vertex_count - 2].color = faded;
    }
    return true;
}

long bitmap_tag_get_sequence_bitmap_index(long group_index, short frame_index, short sequence_index);
struct D3DTexture;
struct s_bitmap_view;
D3DTexture *bitmap_request_texture(s_bitmap_view *bitmap, real priority);
void contrail_set_shader(long bitmap_index, byte *shader, long tag, dword flags);
bool transparent_queue_add_geometry(long size, long a, long b, long c,
    long d, long e, long f, long g, void const *data, point3f const *position);

struct s_contrail_draw_input
{
    s_ribbon_input vertices;
    long tag;
    long bitmap;
};

// Sets the texture and render states for a queued ribbon, right before it is drawn.
// @retail 0x43720
void __stdcall contrail_set_draw_state(s_contrail_draw_input *input)
{
    contrail_set_shader(input->bitmap, input->vertices.shader, input->tag, false);
}

/* Queues the ribbon of one of the four markers of a contrail for sorted drawing. It is left out while its
   texture is not loaded yet. In the tag 0x34 is the bitmap and 0x3c the shader, whose value at 0x2c is the
   mode of the fade. */
// @retail 0x43740
void contrail_queue_ribbon(s_ribbon_source *source, s_ribbon_definition *definition, short slot)
{
    byte *bytes = (byte *)definition;
    if (*(long *)(bytes + 0x34) != NONE)
    {
        long tag = *(long *)(bytes + 0x34);
        long bitmap = bitmap_tag_get_sequence_bitmap_index(*(long *)(bytes + 0x34), *(short *)((byte *)source + 0x1a), *(short *)((byte *)source + 0x18));
        byte *group = g_tag_instances[tag & 0xffff].bytes;
        s_bitmap_view *image = (s_bitmap_view *)(*(byte **)(group + 0x48) + bitmap * 0x74);
        if (bitmap_request_texture(image, 0.0f))
        {
            s_contrail_draw_input input;
            short count = source->point_count[slot] * 2;
            input.vertices.source = source;
            input.vertices.definition = definition;
            input.vertices.shader = bytes + 0x3c;
            input.vertices.normal = *(short *)(input.vertices.shader + 0x2c) != 0;
            input.vertices.slot = slot;
            input.tag = *(long *)(bytes + 0x34);
            input.vertices.vertex_count = count;
            input.bitmap = bitmap;
            transparent_queue_add_geometry(0x20, (long)contrail_set_draw_state, (long)contrail_fill_vertices, 0, 4, 0x28, 0x18, count, &input,
                (point3f *)(g_contrail_points->data + (source->point_index[slot] & 0xffff) * 0x38 + 0x1c));
        }
    }
}

extern s_record_pool *g_contrails;

// Queues every ribbon of two or more points. The mask has a bit for each mode that is to be drawn.
// @retail 0x42b20
void __stdcall contrails_queue_all_ribbons(dword mask)
{
    long index = data_datum_index(g_contrails, record_pool_get_next_used_index(g_contrails, 0));
    while (index != NONE)
    {
        s_ribbon_source *source = (s_ribbon_source *)(g_contrails->data + (index & 0xffff) * 0x48);
        long tag = *(long *)((byte *)source + 4);
        s_ribbon_definition *definition = (s_ribbon_definition *)g_tag_instances[tag & 0xffff].bytes;
        for (short slot = 0; slot < 4; slot++)
        {
            if ((mask & (1 << (byte)definition->mode)) && source->point_count[slot] >= 2)
                contrail_queue_ribbon(source, definition, slot);
        }
        index = data_datum_index(g_contrails,
            data_find_index(g_contrails, index == NONE ? 0 : (index & 0xffff) + 1));
    }
}
