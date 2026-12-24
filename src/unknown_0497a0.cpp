// @flags /O2 /arch:SSE /Gr
#include "projection_storage.h"
/* UNKNOWN_0497A0.CPP: view parameter computation */

#include "unknown_11c920.h"
#include "camera_storage.h"
#include <math.h>
#include "unknown_11cc90.h"
#include "unknown_0494b0.h"
#include "globals.h"
#include "object_tag_definitions.h"


#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

#include "vector_products.h"
#include "normalize3d.h"

// @retail 0x497a0
void function_0497a0(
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
	point3f v1 = special ? g_4b9da0 : source->v2c;
	vector3f v2 = special ? g_4b9dac : camera->v28;
	vector3f v3 = special ? g_4b9dac : (shape1 ? shape1->v4 : camera->v28);
	vector3f v4 = special ? g_4b9db8 : camera->v34;
	vector3f w;

	if (special)
	{
		vector3f c;
		cross3f_staged(&v4, &v2, &c);
		/* retail 0x498a7-0x498d7 keeps x * 5.6 + y on the x87 stack up to fsin (no float rounding of the sum) */
		real s1 = sinf(g_4b9da0.x * 5.6f + g_4b9da0.y);
		real s0 = (real)((sin(g_4b9da0.x * 8.2f) * sin(g_4b9da0.x) * cos(g_4b9da0.y * 7.8f) + cos(g_4b9da0.y * 7.75f)) * 0.5f);
		vector3f_add_scaled((vector3f const *)&v1, &v4, s0 * 0.03f, (vector3f *)&v1);
		vector3f_add_scaled((vector3f const *)&v1, &c, s1 * 0.025f, (vector3f *)&v1);
		cross3f_staged(&v2, &v4, &w);
	}
	else
	{
		w = source->v1c;
	}

#if GAME_BUILD
	/* the console tests for mode 1 alone, so any other runs case 2; the light views have mode 0 when a level gives way
	   to the next, and another compiler may drop a mode that has no case */
	switch (flags->w8e == 1 ? 1 : 2)
#else
	switch (flags->w8e)
#endif
	{
		case 1:
			if (shape1)
			{
				inv = -1.0f / (shape1->f2c - shape1->f28);
			}
			break;

		case 2:
		{
			inv = -1.0f / (shape0 ? shape0->f0c : shape1->f2c);
			break;
		}
		default:
			__assume(0);
	}

	if (source->type != 1)
	{
		result->p0 = v1;
		result->f0c = 1.0f;
		result->p10 = v1;
	}

	if (source->type == 0)
	{
		result->v20.i = source->v1c.i * inv;
		result->v20.j = source->v1c.j * inv;
		result->v20.k = source->v1c.k * inv;
		result->v30.i = camera->v34.i * inv;
		result->v30.j = camera->v34.j * inv;
		result->v30.k = camera->v34.k * inv;
		result->f2c = 0.0f;
		result->f3c = 0.0f;
	}
	else if (source->type != 1)
	{
		vector3f r;
		vector3f s;
		cross3f_staged(&v3, &v4, &r);
		cross3f_staged(&v3, &w, &s);
		real r_scale = -1.0f / shape1->f14;
		vector3f_add_scaled(&v2, &r, r_scale, &r);
		real s_scale = -1.0f / shape1->f18;
		vector3f_add_scaled(&v2, &s, s_scale, &s);
		vector3f_scale(&r, inv * 0.5f, &result->v20);
		vector3f_scale(&s, inv * 0.5f, &result->v30);
		result->f2c = 0.0f;
		result->f3c = 0.0f;
	}

#if GAME_BUILD
	switch (flags->w8e == 1 ? 1 : 2) /* as above */
#else
	switch (flags->w8e)
#endif
	{
	case 1:
	{
		vector3f const * up = special ? &g_4b9dac : &camera->v28;
		if (source->type != 1)
		{
			result->v40.i = up->i * inv;
			result->v40.j = up->j * inv;
			result->v40.k = up->k * inv;
			real depth_offset = shape1->f28 + source->f28;
			result->f4c = inv * depth_offset;
			if (0x20 & flags->flags)
			{
				result->v50 = *g_4687a4;
				result->f5c = 1.0f;
			}
			else
			{
				real h = 0.5f * ((shape1->f2c - shape1->f28) * 0.025f);
				result->v50.i = result->v40.i * h;
				result->v50.j = result->v40.j * h;
				result->v50.k = result->v40.k * h;
				real bias = source->f28 + 0.0078125f;
				result->f5c = bias * h * inv + 0.5f;
			}
		}
		break;
	}

	case 2:
	{
		result->v40.i = v2.i * inv;
		result->v40.j = v2.j * inv;
		result->v40.k = v2.k * inv;
		result->f4c = inv * 0.5f;
		result->v50 = *g_4687a4;
		result->f5c = 0.0f;
		break;
	}
	default:
		__assume(0);
	}

	*old20 = *(vector4f *)&result->v20;
	*old30 = *(vector4f *)&result->v30;
	vector3f_add_scaled(&result->v20, &result->v40, camera->f6c, &result->v20);
	vector3f_add_scaled(&result->v30, &result->v40, camera->f70, &result->v30);

	vector3f c = *c_in;
	vector3f d = *d_in;
	vector3f_scale(&c, scale, &c);
	vector3f_scale(&d, scale, &d);
	real mc = MAX(c.i, MAX(c.j, c.k));
	real md = MAX(d.i, MAX(d.j, d.k));
	real m = MAX(mc, md);

	if (m > 2.0f)
	{
		result->f60 = PIN(c.i * 0.25f, 0.0f, 1.0f);
		result->f64 = PIN(c.j * 0.25f, 0.0f, 1.0f);
		result->f68 = PIN(c.k * 0.25f, 0.0f, 1.0f);
		result->f70 = PIN(d.i * 0.25f, 0.0f, 1.0f);
		result->f74 = PIN(d.j * 0.25f, 0.0f, 1.0f);
		result->f78 = PIN(d.k * 0.25f, 0.0f, 1.0f);
		*mode = 2;
	}
	else if (m > 1.0f)
	{
		result->f60 = PIN(c.i * 0.5f, 0.0f, 1.0f);
		result->f64 = PIN(c.j * 0.5f, 0.0f, 1.0f);
		result->f68 = PIN(c.k * 0.5f, 0.0f, 1.0f);
		result->f70 = PIN(d.i * 0.5f, 0.0f, 1.0f);
		result->f74 = PIN(d.j * 0.5f, 0.0f, 1.0f);
		result->f78 = PIN(d.k * 0.5f, 0.0f, 1.0f);
		*mode = 1;
	}
	else
	{
		result->f60 = PIN(c.i, 0.0f, 1.0f);
		result->f64 = PIN(c.j, 0.0f, 1.0f);
		result->f68 = PIN(c.k, 0.0f, 1.0f);
		result->f70 = PIN(d.i, 0.0f, 1.0f);
		result->f74 = PIN(d.j, 0.0f, 1.0f);
		result->f78 = PIN(d.k, 0.0f, 1.0f);
		*mode = 0;
	}
}


real function_17ca10(real value, short curve);

// Fade factor of a ribbon point from the angle between its normal and the direction to the camera. The parameters
// are in the order retail's one call (in 0x42cf0) sets them up, last to first: the mode word is read, the flags
// pointer is pushed, then the normal's address is formed.
// @retail 0x42c50
real function_42c50(point3f const *position, vector3f const *normal, byte const *flags, short mode)
{
	(void)&flags;
	real result = 1.0f;
	if (mode)
	{
		real x = g_4b9da0.x - position->x;
		real y = g_4b9da0.y - position->y;
		real z = g_4b9da0.z - position->z;
		result = (real)fabs((z * normal->k + y * normal->j + x * normal->i) / sqrt(z * z + y * y + x * x));
		if (*flags & 0x40)
			result = function_17ca10(result, 2);
		if (mode == 2)
			result = 1.0f - result;
	}
	return result;
}


extern s_record_pool *g_4ea940;
bool function_bad50(long object_index, long index, point3f *out);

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
struct s_ribbon_state
{
    byte unknown00[0x18];
    real width;
    color4f lower, upper;
    dword flags;
};
struct s_ribbon_definition
{
    word flags00, flags02;
    byte unknown04[0x14];
    short mode;
    byte unknown1a[2];
    real u_step, v_width;
    byte unknown24[0xc4];
    long state_count;
    s_ribbon_state *states;
};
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

// Fills the two vertices of each ribbon point (edge positions, u/v and the packed colour) for the vertex
// callback that 0x43740 queues. Shapes the byte match needs: the scaled u step and the V end are the two members
// of one vector (retail keeps one 8-byte home for the pair at the top of its frame, the V end in its upper half),
// the half width is formed in two steps, the outer vertex's edge point is assigned ahead of the first vertex's in
// every case, and case 4 looks its neighbour up ahead of the view rows.
// @retail 0x42cf0
bool __stdcall function_42cf0(s_ribbon_vertex *vertices, long unknown, s_ribbon_input *input)
{
    s_ribbon_vertex *vertex = vertices;
    s_ribbon_source *source = input->source;
    s_ribbon_definition *definition = input->definition;
    real u = source->u;
    vector2f texture_scale;
    texture_scale.i = definition->u_step;
    if (definition->flags02 & 0x40)
        texture_scale.i *= source->scale;
    real u_step = -texture_scale.i;
    real v = source->v;
    texture_scale.j = definition->v_width;
    if (definition->flags02 & 0x80)
        texture_scale.j *= source->scale;
    texture_scale.j += v;
    long index = source->point_index[input->slot];
    s_ribbon_point *previous = NULL;
    while (index != NONE)
    {
        s_ribbon_point *point = (s_ribbon_point *)(g_4ea940->data + (index & 0xffff) * 0x38);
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
        if (object_index != NONE && !(definition->flags00 & 0x80))
        {
            point3f tint = *g_468710;
            byte *object = *(byte **)(g_4e0300->data + (object_index & 0xffff) * 12 + 8);
            s_object_definition *object_tag = (s_object_definition *)g_4e3b44[(*(long *)object) & 0xffff].bytes;
            byte *markers = (byte *)object_tag->attachments.address;
            function_bad50(object_index, *(short *)(markers + source->marker_index * 24 + 12), &tint);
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
                    s_ribbon_point *neighbor = (s_ribbon_point *)(g_4ea940->data + (point->next & 0xffff) * 0x38);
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
                    s_ribbon_point *neighbor = (s_ribbon_point *)(g_4ea940->data + (point->next & 0xffff) * 0x38);
                    side.i = point->position.y - neighbor->position.y;
                    side.j = neighbor->position.x - point->position.x;
                }
                normalize2d_fast(&side);
                real offset_x = side.i * half_width;
                real offset_y = side.j * half_width;
                second.x = point->position.x - offset_x; second.y = point->position.y - offset_y; second.z = point->position.z;
                first.x = point->position.x + offset_x; first.y = point->position.y + offset_y; first.z = point->position.z;
                if (input->normal) normal = *g_4687b0;
            }
            break;
        case 4:
            {
                vector3f view, direction, side;
                if (previous)
                {
                    view.i = g_4b9da0.x - previous->position.x; view.j = g_4b9da0.y - previous->position.y; view.k = g_4b9da0.z - previous->position.z;
                    direction.i = point->position.x - previous->position.x;
                    direction.j = point->position.y - previous->position.y;
                    direction.k = point->position.z - previous->position.z;
                }
                else
                {
                    s_ribbon_point *neighbor = (s_ribbon_point *)(g_4ea940->data + (point->next & 0xffff) * 0x38);
                    view.i = g_4b9da0.x - point->position.x; view.j = g_4b9da0.y - point->position.y; view.k = g_4b9da0.z - point->position.z;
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
        color.alpha *= function_42c50(&point->position, &normal, (byte *)definition, *(short *)(input->shader + 0x2c));
        color.alpha = PIN(color.alpha, 0.0f, 1.0f);
        outer->color = vertex[0].color = ribbon_pixel(&color);
        vertex += 2;
        u += u_step;
        previous = point;
        index = point->next;
    }
    vertex -= input->vertex_count;
    if (!(definition->flags00 & 1) && source->point_count[input->slot] > 2)
    {
        dword faded = vertex[0].color & 0xffffff;
        vertex[0].color = faded;
        vertex[1].color = faded;
    }
    if (!(definition->flags00 & 2))
    {
        dword faded = vertex[input->vertex_count - 1].color & 0xffffff;
        vertex[input->vertex_count - 1].color = faded;
        vertex[input->vertex_count - 2].color = faded;
    }
    return true;
}

long function_137590(long group_index, short frame_index, short sequence_index);
struct D3DTexture;
struct s_bitmap_view;
D3DTexture *function_12360(s_bitmap_view *bitmap, real priority);
void function_52d40(long bitmap_index, byte *shader, long tag, dword flags);
bool function_1e5e0(long size, long a, long b, long c,
    long d, long e, long f, long g, void const *data, point3f const *position);

struct s_43740_input
{
    s_ribbon_input vertices;
    long tag;
    long bitmap;
};

// @retail 0x43720
void __stdcall function_43720(s_43740_input *input)
{
    function_52d40(input->bitmap, input->vertices.shader, input->tag, false);
}

/* queues one slot of a ribbon for sorted drawing, once its bitmap's texture is available */
// score 62 (was 62): retail reads the object's field before the frame is set up
// and compares it with -1, ours loads it into ebp and compares ebp. Retail
// rereads the tag for input.tag (now matched), keeps the slot index in ebp after
// the texture test and tests the normal flag as shader + 0x2c. Tried: early
// return 63; the test reading the field and the tag read inside 62; the body as
// an inline helper taking the tag 62; the normal flag read through the shader
// pointer 66 (definition moves to the stack); a vertex count local first 64 (it
// swaps source and definition registers and 0x42b20 stops matching).
// Round 197 fast trials: Populated request definition readback, direct/stored source and slot x
// definition/shader normal x retained/removed slot anchor 62, 62, 67, 67, 62, 62, 67, 67.
// Round 121: the slot anchor `(void)&slot;` dropped (identical code, 0x42b20 still matches); on that:
// the tag as a dword 62; a slot index local for both arrays 62; the vertex count stored first 63; the
// parameters as (definition, source, slot) at the definition and the call 62 (identical code).
// Round 98: retail tests the tag in eax before `push ebp` and copies it to ebp after (ours keeps it
// in ebp from the load, so ebp is saved before the test). The test on the field with the tag read
// inside 62; the normal flag through the stored shader pointer or a shader pointer local 67 (the
// definition moves to the stack and 0x42b20 stops matching); the input record or the bitmap
// declared at the top 62/62; the record filled count, shader, normal, slot, tag, then source,
// definition, bitmap 63; the group lookup re-reading the tag field 62 (CSE gives the same code).
// Round 213: complete mutable request/zero aggregate/library zero/readonly request
// 91/100/105/91; direct-position counterparts 91/100/105/91. Original body restored;
// tag admission before saved EBP and signed-slot/shader-relative homes remain.
// Round 12: the tag field read at each use (test, call, group lookup) 62 and with a tag local
// inside 62 (the reads merge into one value); the normal flag read through the stored
// input.vertices.shader 67 (213 bytes, the definition moves to the stack, 0x42b20 62); the
// position computed before the input fill 62 (retail computes it before the pushes; ours
// still interleaves it); a named vertex count used for the field and the call 64, with the
// position first 64 (0x42b20 4).
// Round 443: Ordinary-inline declarations at lookup/texture/submission boundaries, seven
// subsets 62 each; all plus shader-relative normal 67 and matched caller 62. All declarations
// and original body restored; early tag/EBP and signed-slot homes remain.
// Round 49: normal flag through the stored shader member with (definition, source, slot) at the
// definition and call 67; tag field read at each use 62 (identical); shader pointer local 67, with
// the lookup rereading the field 67, with every tag use read from the field 67 (each still folds the
// read to [definition + 0x68] but makes the definition a stack argument held in EBP).
// Round 26: retail's EAX test / EBP copy head needs the tag's test read and the body's reads to be
// separate values: field test with the group lookup (field) before the index call (field) 68, or a
// tag local read before the call for the lookup only 68 (both split like retail but the tag outranks
// a parameter: ret 8, 0x42b20 60); either with the record's tag from the local 40 (head through the
// index call identical; the tag then lives across the texture call where retail re-reads the field,
// and it mixes local and field reads of one value); 36-form grid of those splits x normal read x slot
// local x fill order 68-70; early-return guard 68; recomputed count argument 68; tag local used
// everywhere 63, masked in place 62. The normal read through the stored shader (member, local,
// accessor inline) still folds to +0x68 under LTCG (compile-only harness gives [ecx+0x2c]) 67/70.
// Round 18 (m3 lane 2, fast; 0x42b20 and 0x43720 matched in each): the position through the sibling's
// `&((s_ribbon_point *)...)->position` 62; the bitmap address written `bitmap * 0x74 + base` 62; `long const tag`
// 62; the group lookup before the index call 62 (LTCG still loads it after the call); the record filled in retail's
// store order (shader, slot, normal, tag, source, definition, count, bitmap) 62.
// Round 40: record filled slot, shader, normal, count, tag, bitmap, then source and definition 64; with the normal
// read through the stored shader 67 (213 bytes, 0x42b20 62); filled count, shader, normal, slot, tag, source,
// definition, bitmap 63; arrays indexed through the stored slot 62 (same code); texture test as an early return 62.
// Round 101 (lane 8; exact LTCG harness through 0x42b20 with the generated stand-in TU, 58 = 62):
// beyond the head, retail keeps the slot index in EBP after the texture test, reads the normal flag as
// shader + 0x2c and computes the position before the pushes. The position computed before the record
// is declared 62; input.tag read through the definition parameter 62; the vertex count as `2 * count`
// 62; `NONE != tag` 62 (identical code each time; 0x42b20 still matches).
// Round 12 (lane 17, fast): the normal flag read through the stored input.vertices.shader 67 (213 bytes:
// still folded to +0x68, the definition moves to the stack, 0x42b20 62); the slot taken once into a long
// local before the texture call for both arrays 69 (215 bytes, 0x42b20 66); the position computed after
// the normal and before the tag, bitmap and count 62; that with the count right after the slot 63; the
// mid-fill position with both arrays indexed through the stored slot 62 (0x42b20 matched in the last three).
// Round 34 (lane 13, LTCG harness through 0x42b20, base 58 aligned 32 = 62; 0x42b20 0 in each): the
// definition given a typed sub-record at +0x3c with the normal flag at its +0x2c, shader and normal read
// through it 62; with the tag as a typed field 62; the typed tag alone 62; a second index local copied
// from the tag for the call and lookup 62; an early return on the field with the tag local after it 62;
// the tag as a dword 62 (all identical code); the lookup through `(word)tag` harness 60, aligned 53 (204 bytes).
// Round 188 (fast, 0x42b20 matched in each): the parameters as (slot, source, definition), (slot,
// definition, source), (source, slot, definition) and (definition, slot, source) at the definition
// and the call 62 each (identical code); the tag test on the field with a tag local for the call and
// the lookup (lookup first) in all six parameter orders 62 each.
// Round 42 (lane 11, fast): the field test with the tag local inside the block and the normal flag read
// back through the stored `input.vertices.shader + 0x2c` 67 (213 bytes; it still folds to the definition's
// +0x68, the definition becomes a stack argument in EBP, the tag takes EBX and 0x42b20 drops to 62); that
// with the record filled in retail's store order 67 (0x42b20 62); the field test with the tag local
// inside and the normal read from the definition 62, plus retail's fill order 62, plus the record declared
// at the top 62 (0x42b20 matched in each).
// Round 124 (fast, 0x42b20 checked each time): the image pointer written into the texture call 62; the
// group pointer written into the image expression 62; the call's count argument recomputed from the
// point count 62; the bitmap stored before the tag 62 (identical code each time); the slot stored
// last 64 (211 bytes, and 0x42b20 stops matching).
// Round 36 (lane 15, fast; 0x42b20 checked each time): the field test with a block-local tag used for
// the lookup (placed before the index call), the call and the record 63 (206 bytes, no split); the
// function-scope tag with the lookup first and the record's tag from it 63; the field read at each use
// with the lookup first (listed 68: the head splits like retail's, but the tag takes EBX, the source
// becomes a stack argument in EBP, ret 8, 0x42b20 60) with the record filled in retail's store order 68,
// with the position computed before the fill 68 (0x42b20 60 both); the texture test as an early return
// 62 (same code). The lookup-first field form is the only one that splits the head here; what keeps the
// split tag below both parameters in retail's colouring is open.
// Round 66 (m3 lane 16, fast; 0x42b20 checked each time): the tag assigned inside the test 62 (same
// code); the count named first with the record filled in retail's store order (shader, normal, slot,
// tag, position, then source, definition, count, bitmap) 64 (0x42b20 4); a long slot index with the
// named count for the field and the call 64 (0x42b20 4); the call's count recomputed 62 (again);
// the position computed before the record is declared 62. No matched retail function has this
// head's one-value EAX test / EBP copy.
// Round 31 (m3 lane 2, fast; 0x42b20 checked each time): on the split form (tag field tested, the
// index call on the field, a tag local for the group lookup and the record: 40, retail's head through
// the index call, a mix of field and local reads kept only with a match): the normal flag through the
// stored shader 67 (212 bytes, 0x42b20 62); the record filled in retail's store order (shader, slot,
// normal, tag, source, definition, count, bitmap) 42; a `long index = slot` for both arrays 40; the
// position computed before the record 40; the count stored first 41. The tag local for the lookup
// only 68 (the tag outranks the source: definition ESI, source stacked; 0x42b20 60).
// Round 64 (lane 9, fast; 0x42b20 checked each time): round 26's split rebuilt (field test and call
// argument, a tag local for the lookup and the record) 40, 208 bytes (retail's head through the call, but a
// field/local mix, and the local lives to the record so the lookup copies EBP where retail consumes it); the
// tag local for the lookup only with the record from the field 68 (retail's tag copy consumed in place, but
// the source parameter then takes EBP and is passed on the stack: ret 8, 0x42b20 60); that with the normal
// read through the stored shader pointer 70 (the definition takes EBP instead, 0x42b20 62); field test with
// the local for the call and lookup and the record from the field 62 (same code); the call argument from the
// field and the rest from the local 63; test, call and lookup on the field with a record-only local 50 (212
// bytes: frame 0x24, the tag spilled; positional).
// Round 68 (m3 lane 16, fast; 0x42b20 and 0x43720 checked each time): `long bitmap` declared ahead of the
// tag 62; the texture test as `!= NULL` 62 (same code each); test and call on the field with the tag local
// after the call 63; round 26's split re-measured (tag local read before the call, test and call on the
// field, the local for the lookup and the record) 40 (retail's head through the call; left: the tag kept for
// the record, so the lookup copies EBP into ECX, the slot index in EAX against retail's EBP, the normal flag
// at +0x68 and the count/position schedule; a mix of field and local reads, kept only with a match); that
// with the record's tag read through the stored definition pointer 68 (the definition takes ESI, the source
// goes to the stack: ret 8, 0x42b20 60).
// Round 135 (m3 lane 5): retail's 0x1e5e0 copies the record with an inline rep movs and calls nothing. Diagnostics
// only: the record passed to a scratch callee that stores the pointer 119 (152 bytes: VC drops the record stores),
// to one that only reads it 66. Renames (slot/register ties): tag 62, bitmap 62, group 62, image 62, the definition
// byte view 62.
// Round 509: Native tag-field/tag-entry/bitmap-table receiver subsets 1/2/4/3/5/6/7
// and all with the source array receivers 62 each. Original body restored;
// early tag EAX/EBP split, signed-slot residence and shader-relative test remain.
// Round 512: Native source snapshot mutable/read-only 81/81, definition
// snapshot mutable/read-only 100/100, both snapshots in four constness forms
// 124 each. Original body restored; all copies lose the matched caller.
// Early tag EAX/EBP admission and later slot/shader homes remain.
// Round 237: Actual owning source frame fields in short/word domains, with no additional layout,
// typed texture field, typed shader/normal record, both: 62/62/62/62/62/62/62/62. Every form includes
// the new source fields; old standalone tag/shader forms are excluded. Original layouts and full
// body restored; early tag EAX/EBP admission, signed-slot residence and shader-relative test remain.
// DL238: Entry source/definition, slot and shader request-header subsets 1/2/3/4/5/6/7/all plus
// shader-relative normal 66/59/68/67/66/73/73/79. Early slot alone reaches retail length at 59, a
// rejected three-point gain. On it, shared texture-pointer/Boolean admission 69/75; native
// count/slot/shader consumer subsets 59/59/59/69/69/69/69. Shader/admission forms lose matched
// 0x42b20. Complete original body restored; tag admission EAX/EBP split and signed-slot/shader
// homes remain.
// M319: Native subordinate header production via sparse member/mutable aggregate/
// readonly aggregate/sparse library copy, count from published request 79/105/105/79;
// count from producer header 81/105/105/81. Extra producer forms require exact
// equality; all restored. Entry tag/EBP split and signed-slot/shader homes remain.
// Y547: Fresh submitted identity reassigned to the original tag, with shader-relative
// normal/two-use signed count/direct position masks 0..7: 62/67/64/66/62/67/64/66.
// Exact-only field-result forms restored; early tag/EBP and signed-slot/shader homes remain.
// N334: Bitmap/texture phases share tag admission in bool/byte/short/long storage,
// nested then combined consumer guards: 73/73/76/75/73/73/76/75. All extend the body; original
// complete source restored. Early EAX/EBP tag admission and signed-slot/shader homes remain.
// Round 33 (m3 lane 18, fast; 0x42b20 checked each time): a long slot index declared at entry for
// both arrays 79 (223 bytes, 0x42b20 60); the record as one aggregate initializer 87 (229 bytes,
// padding zeroed); the group lookup through `(word)tag` 67 (204 bytes, 0x42b20 4); the record
// filled before the texture test 74 (218 bytes); the vertex count without the short cast 68
// (203 bytes). All restored; the early EAX/EBP tag split remains.
// Round 203 (fast; 0x42b20 checked each time): the tag field read at the test, the call and the lookup
// (no local) 62 (same code); a short vertex-count local computed first, used by the record and the call
// 64 (0x42b20 4); the position through a typed ribbon point pointer 62; the record declared at function
// scope 62; the group lookup folded into the image address 62.
// Round 35 (m3 lane 18, fast; 0x42b20 checked each time): the vertex count stored first 65; the slot
// stored after the shader and normal 62; an early `return` when the tag is NONE 62; the record declared
// at function scope 62; a block-local long point index for both arrays 62; the vertex count
// pushed from its own expression (no short store) 66 (215 bytes). All restored.
// Round 160 (fast; 0x42b20 checked each time): the tag test on the field with the tag local inside it 62 (same code);
// a long slot index for both arrays 62, with the vertex count named first 64 (0x42b20 4), the shader local and
// shader-relative normal too 65 (213 bytes, 0x42b20 62), the shader field-relative only 65 (213, 0x42b20 62); a named
// short vertex count without the slot index 64 (0x42b20 4), a long one 65. Retail's definition stays in EBX and its
// slot word in DX only without those; all restored.
// Round 146 (m3 lane 5, fast; aligned 22 at 62): the tag through a force-inline lookup helper masking its by-value
// parameter in place 62, with the test on the field and the tag local inside 62 (no split either way); the record's slot
// stored ahead of the tag test 59 (210 bytes, aligned 30: three points, not kept); a long index and a named short count
// ahead of the fill 64 (retail's slot/index/count opening, but source and definition swap EBX/ESI, 0x42b20 4); on
// that, eight fill orders with the shader, normal, tag and position in retail's sequence 62-64 (0x42b20 4 each);
// with the normal through the stored shader 66 (213 bytes, 0x42b20 62); the fill in a force-inline helper reading the
// normal through the stored shader 67 (213 bytes, 0x42b20 62).
// Y572: Joint original source/definition/slot formal-name priorities, seven
// subsets then complete tag/bitmap role names: eight 62s. NOT kept: native
// tag EAX/EBP split and signed-slot/shader homes stay wrong; body restored.
// Y583: Actual texture-return pointer/bool/byte/long ownership, original image local
// then direct image expression: 62/62/62/62/62/62/62/62. NOT kept: one-use return
// carriers miss equality; complete body restored; early tag/EBP and slot/shader homes remain.
// Y585: External tag/frame-pair/point-index field bindings, seven subsets and
// all read-only, eight 62s. NOT kept: exact-only identities do not match;
// original captured tag, field observations, complete body and matched caller preserved.
// Y587: Tag producer ending at group/image, positive/NONE admission and positive/failure
// texture admission: eight 62s. NOT kept: scoped lookup outputs do not recover
// early EAX/EBP split or signed-slot/shader homes; original full body restored.
// @retail 0x43740
void function_43740(s_ribbon_source *source, s_ribbon_definition *definition, short slot)
{
    byte *bytes = (byte *)definition;
    if (*(long *)(bytes + 0x34) != NONE)
    {
        long tag = *(long *)(bytes + 0x34);
        long bitmap = function_137590(*(long *)(bytes + 0x34), *(short *)((byte *)source + 0x1a), *(short *)((byte *)source + 0x18));
        byte *group = g_4e3b44[tag & 0xffff].bytes;
        s_bitmap_view *image = (s_bitmap_view *)(*(byte **)(group + 0x48) + bitmap * 0x74);
        if (function_12360(image, 0.0f))
        {
            s_43740_input input;
            short count = source->point_count[slot] * 2;
            input.vertices.source = source;
            input.vertices.definition = definition;
            input.vertices.shader = bytes + 0x3c;
            input.vertices.normal = *(short *)(input.vertices.shader + 0x2c) != 0;
            input.vertices.slot = slot;
            input.tag = *(long *)(bytes + 0x34);
            input.vertices.vertex_count = count;
            input.bitmap = bitmap;
            function_1e5e0(0x20, (long)function_43720, (long)function_42cf0, 0, 4, 0x28, 0x18, count, &input,
                (point3f *)(g_4ea940->data + (source->point_index[slot] & 0xffff) * 0x38 + 0x1c));
        }
    }
}

extern s_record_pool *g_4ea944;

// @retail 0x42b20
void __stdcall function_42b20(dword mask)
{
    long index = data_datum_index(g_4ea944, function_16bc00(g_4ea944, 0));
    while (index != NONE)
    {
        s_ribbon_source *source = (s_ribbon_source *)(g_4ea944->data + (index & 0xffff) * 0x48);
        long tag = *(long *)((byte *)source + 4);
        s_ribbon_definition *definition = (s_ribbon_definition *)g_4e3b44[tag & 0xffff].bytes;
        for (short slot = 0; slot < 4; slot++)
        {
            if ((mask & (1 << (byte)definition->mode)) && source->point_count[slot] >= 2)
                function_43740(source, definition, slot);
        }
        index = data_datum_index(g_4ea944,
            data_find_index(g_4ea944, index == NONE ? 0 : (index & 0xffff) + 1));
    }
}
