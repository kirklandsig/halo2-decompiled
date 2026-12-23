// @flags /O2 /arch:SSE /Gr
#include "shader_storage.h"
#include "timed_effect.h"
#include "visibility_storage.h"
/* UNKNOWN_02B400.CPP: vector math and rectangular grid placement */

#include "unknown_11c920.h"
#include "frame_storage.h"
#include "reset_storage.h"
#include "unknown_0259d0.h"
#include <math.h>
#include "globals.h"
#include "render_view_storage.h"
#include "vector_products.h"
#include "matrix_transform.h"

struct s_masked_list;
typedef void (__stdcall *masked_list_proc)(long value, short mask);
void masked_list_iterate(s_masked_list const *list, long mask, masked_list_proc proc);
void __stdcall function_c3340(long light_index, long unused);
void function_3eec0();

// @retail 0x2c340
void function_2c340(bool enabled)
{
	if (enabled)
	{
		masked_list_iterate(g_547f98, 0xffff, (masked_list_proc)function_c3340);
		function_3eec0();
	}
}

struct s_2f800_source
{
	point3f position;
	byte unknown0c[0x14];
	vector3f forward;
	vector3f up;
	byte unknown38[0x14];
	real angle;
	real scale;
};

struct s_2f800_view
{
	point3f position;
	vector3f forward;
	vector3f up;
	bool flag24;
	byte unknown25[3];
	real angle;
	real scale;
	byte unknown30[0x10];
	real near_distance;
	real far_distance;
	byte unknown48[0x10];
	bool flag58;
};

struct s_2f800_size
{
	short width, height;
};

extern real const g_45e628;
real g_5234dc;
// Retail startup at 0x3763b0 copies the default view angle.
static bool const initialize_default_view_angle = (g_5234dc = g_45e628, true);

struct s_2f970_view
{
	byte unknown00[0x30];
	short top, left, bottom, right;
	short outer_top, outer_left, outer_bottom, outer_right;
	byte unknown40[0x18];
	bool crop;
	byte unknown59[3];
	real center_x, center_y, crop_scale;
	bool offset;
	byte unknown69[3];
	real offset_x, offset_y;
};

struct s_short_bounds_3f660
{
	short top, left, bottom, right;
};

// The volatile crop pointer, the two volatile out[3] reads and the reference that delays the offset arm's out[1]
// store stand for retail's reloads after the g_4ba019 store: in retail the flag lives in a larger address-taken
// aggregate (0x13c20 copies 0x120 bytes to 0x4b9ef0, ending at 0x4ba010), so its store may alias view and out.
// Without each of them: crop pointer 77, crop out[3] 30, offset out[3] 51, reference 19, all four 88 (492 B).
// Earlier forms (score 33 before the match): 0.5f in XMM4 (retail XMM5) and crop arm schedule; caller 0x13c20 passes
// global &g_4b9da0 as view. Tried (22 trials, 14 matched peers MATCH): splitting `new_width = view->crop_scale * width;` and
// `new_height = view->crop_scale * height;` with `out[0..3] = x/y +/- new_w/h * 0.5f` fixes 0.5f in XMM5 and all crop
// arithmetic/stores (6, first +0x106); ordering x before height and dropping crop_scale's volatile and right_result hits
// 0 (MATCH, not kept: still uses main's volatile crop pointer through view); same clean body with zero volatile and a
// diagnostic escaped g_4ba019 hits 0 (MATCH, not kept); clean body without escape 86-88 (492-494 B), only out[3]
// volatile 77 (503 B, +0xbd); early return in crop 40; x-then-y crop 55; inline width/height 74; box2f view 55;
// vertical_scale first 129; inline crop helper 61; local box2f copy 166; scenario helper 123 (loses 0x3f660).
// M3 lane 15 r149 (MATCH): the crop sizes named once (new_width/new_height, each read twice) with the crop_scale volatiles
// dropped 21; the half step parenthesised, `((center + 1.0f) * 0.5f) * size`, 9 (the chain no longer reassociates
// the size ahead of 0.5f); the four outputs in index order 0 (every other order of the four 10-25).
// @retail 0x2f970
bool function_2f970(s_2f970_view const *view, real *out)
{
    real center_x = (view->outer_right + view->outer_left) * 0.5f;
    real center_y = (view->outer_top + view->outer_bottom) * 0.5f;
    real vertical_scale = 2.0f / (view->outer_bottom - view->outer_top);
    real horizontal_scale = (real)(view->bottom - view->top) / (view->right - view->left) * vertical_scale;
    out[0] = (view->left - center_x) * horizontal_scale;
    out[1] = (view->right - center_x) * horizontal_scale;
    out[2] = (center_y - view->bottom) * vertical_scale;
    out[3] = (center_y - view->top) * vertical_scale;
    g_4ba019 = view->crop || view->offset;
    if (g_4e0350)
        g_4ba019 |= *(short *)((byte *)g_4e0350 + 0x10) == 2;
    bool const volatile *crop = &view->crop;
    if (*crop)
    {
        real width = out[1] - out[0];
        real height = *(real const volatile *)&out[3] - out[2];
        real new_width = view->crop_scale * width;
        real new_height = view->crop_scale * height;
        real x = ((view->center_x + 1.0f) * 0.5f) * width + out[0];
        real y = ((view->center_y + 1.0f) * 0.5f) * height + out[2];
        out[0] = x - new_width * 0.5f;
        out[1] = new_width * 0.5f + x;
        out[2] = y - new_height * 0.5f;
        out[3] = new_height * 0.5f + y;
    }
    else if (view->offset)
    {
        real x = (real)((out[1] - out[0]) * (1.0f / 640.0f)) * view->offset_x;
        real y = (real)((*(real const volatile *)&out[3] - out[2]) * (1.0f / 480.0f)) * view->offset_y;
        out[0] += x;
        real right = out[1] + x;
        real const &right_result = right;
        out[2] -= y;
        out[3] -= y;
        out[1] = right_result;
    }
    return true;
}

// @retail 0x2f800
void function_2f800(s_2f800_view *view, s_2f800_source const *source, s_2f800_size const *first, s_2f800_size const *second)
{
	(void)&second;
	if (source)
	{
		view->position = source->position;
		view->forward = source->forward;
		view->up = source->up;
		view->angle = source->angle;
		view->scale = source->scale;
		real factor = 0.785f;
		if (first && second)
		{
			long ratio = first->width * second->height * 100 / (first->height * second->width);
			if (ratio == 200)
				factor = 0.5f;
			else if (ratio == 50)
				factor = 0.8f;
		}
		view->angle *= factor;
		view->scale *= factor;
	}
	else
	{
		view->position = *g_468788;
		view->forward = *g_4687a8;
		view->up = *g_4687b0;
		view->scale = 1.0f;
		view->angle = (real)(2.0 * atan2((double)(tan(g_5234dc * 0.5f) * 0.75f), 1.0));
	}
	view->flag24 = false;
	view->near_distance = g_485ad4.lo;
	view->far_distance = g_485ad4.hi;
	view->flag58 = false;
}

extern byte g_485ac2;
struct s_unknown_13bf00;
extern s_unknown_13bf00 *g_510c50;

struct s_projection_scalars
{
	box2f clip;
	real width, height;
	real half_width, half_height;
	real offset_x, offset_y;
	real scale_x, scale_y;
	real left, right, bottom, top;
};

byte function_016a90();

// @retail 0x2fb70
void function_2fb70(s_2f800_view const *view, box2f const *clip, s_projection_scalars *out)
{
    short const *viewport = (short const *)view->unknown30;
    out->width = (real)(viewport[3] - viewport[1]);
    out->height = (real)(viewport[2] - viewport[0]);
    if (!clip)
    {
        out->clip.x0 = out->clip.y0 = -1.0f;
        out->clip.x1 = out->clip.y1 = 1.0f;
    }
    else
        out->clip = *clip;
    out->half_width = (out->clip.x1 - out->clip.x0) * 0.5f;
    out->half_height = (out->clip.y1 - out->clip.y0) * 0.5f;
    out->offset_x = (out->clip.x1 + out->clip.x0) / out->half_width * -0.5f;
    out->offset_y = (out->clip.y0 + out->clip.y1) / out->half_height * -0.5f;
    real tangent = (real)tan((double)(view->angle * 0.5f));
    real aspect = out->width / out->height;
    if (function_016a90())
    {
        aspect *= 4.0f / 3.0f;
        if (g_510c50 && ((byte *)g_510c50)[5])
            tangent = 0.5625f * (tangent * (4.0f / 3.0f));
    }
    else if (g_510c50 && ((byte *)g_510c50)[5])
    {
        real scale = out->height * (1.0f / 480.0f);
        out->clip.y0 = out->clip.y0 * scale;
        out->clip.y1 = scale * out->clip.y1;
    }
    out->scale_x = 1.0f / (out->half_width * aspect * tangent);
    out->scale_y = 1.0f / (out->half_height * tangent);
    out->left = 0.0f - (out->offset_x + 1.0f) * (1.0f / out->scale_x);
    out->right = 0.0f - (out->offset_x - 1.0f) * (1.0f / out->scale_x);
    out->bottom = 0.0f - (out->offset_y + 1.0f) * (1.0f / out->scale_y);
    out->top = 0.0f - (out->offset_y - 1.0f) * (1.0f / out->scale_y);
}

#define k_real_epsilon 0.0001f

/* rounds a real up to a long, from its bits. `inline`: retail's callers get no register summary for this
   function. 0x48ee0 reads the clamped size back from its stack home after the first call (`movss xmm0, [esp + 0xc]`
   at 0x490f5) and takes the aspect from memory at both, and 0x184440 reloads its inverse spacing and both clamp
   constants after each call (0x184f0d, 0x184f68); without the keyword both keep those values in XMM registers
   across the calls. With it 0x48ee0 matches byte for byte. */
// @retail 0x48e70
inline long function_48e70(real value)
{
	long bits = *(long *)&value;
	long exponent = (bits >> 23) & 255;
	long shift = 150 - exponent;
	long mantissa = ((bits & 0x7fffff) | 0x800000) >> shift;
	long sign = bits >> 31;
	long result = ((mantissa ^ sign) - sign) & ~((exponent - 127) >> 31);
	long increment;
	if (!sign && bits && (((exponent - 127) >> 31) || (((1 << shift) - 1) & bits & 0x7fffff)))
		increment = 1;
	else
		increment = 0;
	return result + increment;
}

struct s_sphere_plane_volume
{
	point3f center;
	real radius;
	long count;
	plane3f *planes;
};

// @retail 0x38390
bool function_38390(point3f const *point, s_sphere_plane_volume const *volume)
{
	vector3f delta;
	delta.i = point->x - volume->center.x;
	delta.j = point->y - volume->center.y;
	delta.k = point->z - volume->center.z;
	real distance = delta.i * delta.i;
	distance += delta.k * delta.k;
	distance += delta.j * delta.j;
	bool result = false;
	if (distance < volume->radius * volume->radius)
	{
		bool outside = false;
		for (long i = 0; i < volume->count; ++i)
		{
			plane3f const *plane = &volume->planes[i];
			real distance_to_plane = point->x * plane->i + plane->j * point->y + plane->k * point->z - plane->d;
			if (distance_to_plane > k_real_epsilon)
			{
				outside = true;
				break;
			}
		}
		result = !outside;
	}
	return result;
}

// @retail 0x1c1a0
double __cdecl function_1c1a0(real value)
{
	return fabs(value);
}

// @retail 0x1d6d0
double __stdcall function_1d6d0(real value)
{
	return ceil(value);
}

// @retail 0x2b460
double __cdecl function_2b460(real value)
{
	return floor(value);
}

__declspec(noinline) double __stdcall function_2b480(real value);

// @retail 0x2b480
double __stdcall function_2b480(real value)
{
	return floor(value);
}

/* Preserve the retail call boundary used by 0x2c2a70. */
__declspec(noinline) inline real normalize2d(point2f *v);

// @retail 0x2b400
inline real normalize2d(point2f *v)
{
	real m = (real)sqrt(v->x * v->x + v->y * v->y);
	if (!(fabs(m) < k_real_epsilon))
	{
		real inv = 1.f / m;
		v->x = v->x * inv;
		v->y = inv * v->y;
		return m;
	}
	return 0.f;
}

// @retail 0x4efb0
inline vector3f *function_4efb0(vector3f *v)
{
	real length_squared = v->i * v->i + v->j * v->j + v->k * v->k;
	if (length_squared != 0.0f)
	{
		real inverse = (real)(1.0f / sqrt(length_squared));
		v->i = (real)(v->i * inverse);
		v->j = (real)(v->j * inverse);
		v->k = (real)(v->k * inverse);
	}
	return v;
}

// @retail 0x461c0
long function_461c0(point3f const *a, point3f const *b, real radius)
{
	/* Retail receives the radius on the stack. */
	real const *radius_reference = &radius;
	vector3f delta;
	vector3d_from_points3d(a, b, &delta);
	real distance_squared = delta.i * delta.i;
	distance_squared += delta.k * delta.k;
	distance_squared += delta.j * delta.j;
	if (distance_squared <= *radius_reference * *radius_reference)
		return 1;
	return 0;
}

struct s_grid_pair
{
	short x;
	short y;
};

// @retail 0x2f600
void function_2f600(long count, long mode, s_grid_pair *out)
{
	long x = 1;
	long y = 1;
	bool narrow = mode == 1;
	while (x * y < count)
	{
		bool grow;
		if (narrow)
			grow = x < y;
		else
			grow = x <= y;
		if (grow)
			++x;
		else
		{
			x = 1;
			++y;
		}
	}
	out->x = (short)x;
	out->y = (short)y;
}

// @retail 0x2f640
void function_2f640(long index, s_grid_pair const *dimensions, s_grid_pair *extent,
	long count, long mode, s_grid_pair *out)
{
	extent->x = extent->y = 1;
	long width = dimensions->x;
	long area = width * dimensions->y;
	long offset = 0;
	if (count < area)
	{
		if (mode == 1)
		{
			if (!index)
				extent->x = 2;
			else
				offset = 1;
		}
		else if (!index)
			extent->y = 2;
		else
			offset = index / width;
	}
	long position = index + offset;
	out->x = (short)(position % dimensions->x);
	out->y = (short)(position / dimensions->x);
}


#include <string.h>
void function_141590(transform4x3f const *in, transform4x3f *out);

PRIVATE __forceinline void normalize_projection_axis(vector3f *axis)
{
    real length = (real)sqrt(axis->k * axis->k + axis->j * axis->j + axis->i * axis->i);
    if (!(fabs(length) < 0.0001f))
    {
        real inverse = 1.0f / length;
        axis->i *= inverse;
        axis->j *= inverse;
        axis->k *= inverse;
    }
}

struct s_2fd90_projection
{
    transform4x3f inverse;
    transform4x3f camera;
    real bounds[4];
    real matrix[16];
    real half_width, half_height;
};

PRIVATE inline void rotate_projection_plane(transform4x3f const *matrix, plane3f const *source, plane3f *result)
{
    real distance = source->d;
    vector3f *normal = &result->n;
    matrix_transform_vector(matrix, &source->n, normal);
    result->d = distance * matrix->scale + dot3f(normal, (vector3f const *)&matrix->position);
}

// @retail 0x2fd90
void function_2fd90(s_2f800_view const *view, box2f const *clip, byte *out)
{
    s_2fd90_projection *projection = (s_2fd90_projection *)out;
    s_projection_scalars scalars;
    function_2fb70(view, clip, &scalars);
    vector3f right, up, backward;
    cross3f(&view->forward, &view->up, &right);
    cross3f(&right, &view->forward, &up);
    vector3f_negate_ab(&view->forward, &backward);
    normalize_projection_axis(&right);
    normalize_projection_axis(&up);
    normalize_projection_axis(&backward);
    projection->camera.forward = right;
    projection->camera.left = up;
    projection->camera.up = backward;
    projection->camera.position = view->position;
    projection->camera.scale = 1.0f;
    function_141590(&projection->camera, &projection->inverse);
    projection->half_width = scalars.width * scalars.scale_x * 0.5f;
    projection->half_height = scalars.height * scalars.scale_y * 0.5f;
    memcpy(projection->bounds, &scalars.left, sizeof(projection->bounds));
    plane3f plane;
    if (view->near_distance == 0.0f)
    {
        rotate_projection_plane(&projection->inverse, (plane3f const *)view->unknown48, &plane);
    }
    else
    {
        plane.i = 0.0f;
        plane.j = 0.0f;
        plane.k = 1.0f;
        plane.d = 0.0f - view->near_distance;
    }
    real near_value = 0.0f - plane.d / plane.k;
    real far_distance = view->far_distance;
    real scale = (real)(far_distance / ((far_distance - near_value) *
        (fabs(plane.i / plane.k) + fabs(plane.j / plane.k) + 1.0f)));
    plane.i = scale * plane.i / plane.k;
    plane.j = scale * plane.j / plane.k;
    plane.k = scale;
    plane.d = 0.0f - scale * near_value;
    if (plane.d > 0.0f && view->near_distance == 0.0f)
    {
        plane.i = 0.0f - plane.i;
        plane.j = 0.0f - plane.j;
        plane.k = 0.0f - plane.k;
        plane.d = 0.0f - plane.d;
    }
    memset(projection->matrix, 0, 64);
    projection->matrix[0] = scalars.scale_x;
    projection->matrix[2] = 0.0f - plane.i;
    projection->matrix[5] = scalars.scale_y;
    projection->matrix[6] = 0.0f - plane.j;
    projection->matrix[8] = 0.0f - scalars.offset_x;
    projection->matrix[9] = 0.0f - scalars.offset_y;
    projection->matrix[10] = 0.0f - plane.k;
    projection->matrix[11] = -1.0f;
    projection->matrix[14] = plane.d;
}

struct s_view_setup;
struct s_view_collection_1733e0;
struct s_predicted_resource_block;
struct s_planar_camera_source;
struct s_planar_camera
{
    bool disabled;
    byte unknown01[3];
    transform4x3f inverse;
    transform4x3f matrix;
    bool has_plane;
    byte unknown6d[3];
    real offset;
    plane3f plane;
    byte unknown84[4];
    real depth;
    bool valid;
    byte unknown8d[3];
    byte frustum[0x108];
    long count;
    point2f corners[4];
};
void function_441b0(s_planar_camera_source const *source, s_planar_camera *state, byte const *view);
void function_1726d0(s_view_setup *view, point3f const *position, vector3f const *forward, vector3f const *up);
void __stdcall function_173130(long camera_count, byte *cameras, long cluster_index, s_view_collection_1733e0 *collection);
bool function_16e5e0(s_predicted_resource_block const *block, short mode);
void function_146de0(void);
void function_146b80(void);
extern byte *g_510c44;
extern bool g_510c48;

// Matched in a full build with stand-in SDK headers (was 97), without the five volatile reads: the rectangle is
// copied as a struct and the cluster index is a named local behind a barrier reference.
// @retail 0x3f660
void function_3f660(transform4x3f const *matrix)
{
    bool restore = g_47989c != NULL;
    if (restore)
        function_146de0();
    byte *collection = g_510c44;
    g_510c48 = true;
    byte setup[0x54];
    function_1726d0((s_view_setup *)setup, &matrix->position,
        &matrix->forward, &matrix->up);
    s_2f970_view view;
    function_2f800((s_2f800_view *)&view, (s_2f800_source const *)setup, NULL, NULL);
    view.top = view.left = 0;
    view.right = 640;
    view.bottom = 480;
    *(s_short_bounds_3f660 *)&view.outer_top = *(s_short_bounds_3f660 const *)&view.top;
    view.outer_left = (short)(view.outer_left + 48.0f);
    view.outer_top = (short)(view.outer_top + 48.0f);
    view.outer_right = (short)(view.outer_right - 48.0f);
    view.outer_bottom = (short)(view.outer_bottom - 48.0f);
    view.crop = false;
    view.center_x = view.center_y = 0.0f;
    view.offset = false;
    view.offset_x = view.offset_y = 0.0f;
    box2f clip;
    function_2f970(&view, (real *)&clip);
    byte projection[0xc0];
    function_2fd90((s_2f800_view *)&view, &clip, projection);
    s_planar_camera camera;
    long cluster_index = *(short *)(setup + 0x10);
    long const &kept = cluster_index;
    function_441b0((s_planar_camera_source const *)&view, &camera, projection);
    function_173130(1, (byte *)&camera, kept, (s_view_collection_1733e0 *)collection);
    byte *structure = (byte *)g_4e0348;
    for (long i = 0; i < *(short *)(collection + 0xa6c); ++i)
    {
        short cluster = *(short *)(collection + 0xa6e + i * 0x1a);
        byte *entry = *(byte **)(structure + 0xa0) + cluster * 0xb0;
        function_16e5e0((s_predicted_resource_block *)(entry + 0x84), 0);
    }
    g_510c48 = false;
    if (restore)
        function_146b80();
}

struct s_28580_view
{
    bool initialized;
    byte field_01[3];
    transform4x3f previous;
    long ring;
    real angle;
    real phase;
    real previous_time;
    point2f points[4];
    point2f direction;
    point2f target_direction;
    real speed;
    real target_speed;
    real changed_time;
    real duration;
};

struct s_28580_definition
{
    byte field_00[0x2c];
    real speed_low, speed_high;
    real duration_low, duration_high;
    real blend;
    real turn;
};

static __forceinline dword random_next_28580(dword *seed)
{
    *seed = *seed * 1664525 + 1013904223;
    return *seed >> 16;
}

static __forceinline real random_real_28580(void)
{
    return (real)random_next_28580(&g_4e7408->seed) * (1.0f / 65535.0f);
}


static __forceinline real random_real_range_28580(real lower, real upper)
{
    real random = random_real_28580();
    return lower + (upper - lower) * random;
}

long g_4b9a00;
s_28580_view g_4b9a04[5];

// Matched (was 151): M3 lane 12 r224, finishing lane 4 r288's held form at 13 (its turn block read by lanes 16 r216, 3
// r339 and 8 r268, and GB r45's changed_time move). What its bytes need: the first normalize written out with its own
// result (`length` scaled in place or zeroed, then copied into `magnitude` for the test at the join, as retail's zero
// arm copies 0.0f into the result register; the second stays a call to 0x2b400); `target` taken after the x read (the x
// blend row then loads the target ahead of the frame push); the x blend product parenthesized (it ranks the speed
// lerp's blend above the target speed load); the perpendicular's y member written through a pointer to that member
// ahead of `side`, so the member is numbered at its later direct use: the allocator then sees it live with the sign and
// gives the sign xmm2, and the y product puts the member ahead of `side` while the x product puts `side` ahead of the x
// member; the two members scaled in place (retail copies `side` before the x product); changed_time stored after the
// new target speed.
// @retail 0x28580
void function_28580(long tag, real time, vector3f *out)
{
    s_28580_definition const *definition =
        (s_28580_definition const *)g_4e3b44[tag & 0xffff].data;
    long view_index = g_4b9a00;
    point2f *direction = &g_4b9a04[view_index].direction;
    real delta = time - g_4b9a04[view_index].previous_time;
    g_4b9a04[view_index].previous_time = time;
    if (definition->speed_high > 0.0f)
    {
        real x = direction->x;
        point2f *target = &g_4b9a04[view_index].target_direction;
        real y = direction->y;
        real keep = 1.0f - definition->blend;
        x *= keep;
        y *= keep;
        direction->x = x;
        direction->y = y;
        real blend = definition->blend;
        direction->x = (target->x * blend) + x;
        direction->y = target->y * blend + y;
        real length = (real)sqrt(direction->x * direction->x +
            direction->y * direction->y);
        if (!(fabs(length) < k_real_epsilon))
        {
            real inverse = 1.0f / length;
            direction->x *= inverse;
            direction->y *= inverse;
        }
        else length = 0.0f;
        real magnitude = length;
        if (magnitude == 0.0f)
        {
            direction->x = 1.0f;
            direction->y = 0.0f;
        }
        real speed_blend = definition->blend;
        g_4b9a04[view_index].speed = (1.0f - speed_blend) * g_4b9a04[view_index].speed + speed_blend * g_4b9a04[view_index].target_speed;
        if (time - g_4b9a04[view_index].changed_time >= g_4b9a04[view_index].duration)
        {
            real turn = (real)pow(random_real_28580(), 1.0f - definition->turn);
            g_4e7408->seed = g_4e7408->seed * 1664525 + 1013904223;
            real sign = (g_4e7408->seed & 0x80000000) > 0 ? -1.0f : 1.0f;
            point2f perpendicular;
            perpendicular.x = 0.0f - direction->y;
            real *perpendicular_y = &perpendicular.y;
            *perpendicular_y = direction->x;
            real side = sign * turn;
            perpendicular.x *= side;
            perpendicular.y *= side;
            real straight = 1.0f - turn;
            target->x = direction->x * straight + perpendicular.x;
            target->y = direction->y * straight + perpendicular.y;
            if (normalize2d(target) == 0.0f)
            {
                target->x = 1.0f;
                target->y = 0.0f;
            }
            g_4b9a04[view_index].target_speed = random_real_range_28580(definition->speed_low, definition->speed_high);
            g_4b9a04[view_index].changed_time = time;
            g_4b9a04[view_index].duration = random_real_range_28580(definition->duration_low, definition->duration_high);
        }
    }
    out->i = direction->x * g_4b9a04[view_index].speed * delta;
    out->j = direction->y * g_4b9a04[view_index].speed * delta;
    out->k = 0.0f;
}

#include <string.h>
extern transform4x3f *g_4687d0;

void function_141590(transform4x3f const *in, transform4x3f *out);
int __fastcall function_142a60(transform4x3f const *a, transform4x3f const *b, transform4x3f *result);

struct s_27aa0_record
{
    long bitmap;
    real fraction;
    real weights[4];
    real coordinates[8];
};
#include "filter_kernel_storage.h"
s_filter_kernel_storage g_filter_kernel_storage;
byte g_55e6c4;

PRIVATE __forceinline double filter_random_fraction(void)
{
    g_4e7408->seed = g_4e7408->seed * 1664525 + 1013904223;
    return (double)(g_4e7408->seed >> 16) * (1.0f / 65535.0f);
}

inline void point2f_set(point2f *point, real x, real y);

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

/* standard (frame alignment): retail's prologue realigns this frame itself
   (and esp, -8), which our build does for such a function only when its
   address escapes. It takes no arguments, so the marker changes no call. */
/* The weights and the two coordinate rows of each record are filled through
   a four-real setter: retail evaluates each row's values right to left, keeps
   the weight clamps inside each arm, and loads the point's coordinates as reals
   ahead of the stores. The floor results are converted through parenthesized
   casts; with `(real)floor(...)` the fraction clamp's second test pops the
   floor call's argument ahead of the 1.0f load, which retail does after it. */
PRIVATE __forceinline void vector4f_set(real *vector, real i, real j, real k, real l)
{
    vector[0] = i;
    vector[1] = j;
    vector[2] = k;
    vector[3] = l;
}

// @retail 0x27aa0 standard
void function_27aa0(void)
{
    if (g_4857b8 == NONE || !g_4857b8) return;
    real time = (real)g_4858a0;
    s_28580_view *state = g_4b9a04 + g_4b9a00;
    s_27aa0_record *records = (s_27aa0_record *)g_4b9c74 + 1;
    byte *definition = g_4e3b44[g_4857b8 & 0xffff].bytes;
    byte *bitmap = g_4e3b44[*(long *)(definition + 0x18) & 0xffff].bytes;
    g_4b9a00 = g_485600;
    if (g_485607) g_4b9a00 = 4;
    /* retail takes the cosine of the unrounded product */
    real blend = (cosf(g_485618.forward.k * 3.1415927f) + 1.0f) * 0.5f;
    g_4b9d8c = 19;
    g_4b9d90 = 0.5f;
    g_4b9d94 = *(real *)(definition + 0x20) * (1.0f - blend) + *(real *)(definition + 0x1c) * blend;
    g_4b9d98 = *(real *)(definition + 0x24) * (1.0f - blend) + blend;
    g_4b9d9c = (definition[0] & 1) != 0;
    transform4x3f identity = *g_4687d0;
    transform4x3f *previous = &state->previous;
    if (!state->initialized)
    {
        memset(state, 0, sizeof(*state));
        point2f_set(&state->points[0], random_real_28580(), random_real_28580());
        point2f_set(&state->points[1], random_real_28580(), random_real_28580());
        point2f_set(&state->points[2], random_real_28580(), random_real_28580());
        point2f_set(&state->points[3], random_real_28580(), random_real_28580());
        *previous = *(transform4x3f *)g_48568c;
        state->initialized = true;
    }
    vector3f motion;
    function_28580(g_4857b8, time, &motion);
    identity.position.x = *(real *)(definition + 0x44) + motion.i;
    identity.position.y = *(real *)(definition + 0x48) + motion.j;
    identity.position.z = *(real *)(definition + 0x4c) + motion.k;
    transform4x3f relative;
    function_141590(previous, &relative);
    function_142a60(&identity, &relative, &relative);
    function_142a60((transform4x3f *)g_48568c, &relative, &relative);
    *previous = *(transform4x3f *)g_48568c;
    real_bounds const *bounds = &g_frame_storage.field_1dc_bounds.value;
    if (!(bounds->hi > bounds->lo)) return;
    real step = (bounds->hi - bounds->lo) * 0.25f;
    real inverse_span = 1.0f / (0.0001f > bounds->hi - bounds->lo ? 0.0001f : bounds->hi - bounds->lo);
    real aspect = ((real)(short)g_48564c - (real)(short)g_485648) /
        ((real)(short)g_48564e - (real)(short)g_48564a);
    real largest_distance = 0.0001f > bounds->hi ? 0.0001f : bounds->hi;
    real radius = (real)(*(real *)(definition + 0x10) * 0.5f /
        (tan(g_485640 * 0.5f) * largest_distance * aspect));
    vector3f forward_axis = { 1.0f, 0.0f, 0.0f };
    vector3f heading;
    matrix_transform_vector(&relative, &forward_axis, &heading);
    real *angle = &state->angle;
    /* retail keeps the turned angle unrounded for the cosine and sine */
    double turned = *angle - -(atan2(heading.j, heading.i) * *(real *)(definition + 4));
    *angle = (real)turned;
    real cosine = (real)cos(turned);
    real sine = (real)sin(turned);
    real stepped_phase = state->phase - *(real *)(definition + 0xc) / (step < 0.0001f ? 0.0001f : step) * relative.position.z;
    state->phase = stepped_phase;
    real crossing = (real)(floor((double)stepped_phase));
    state->phase = (real)((double)state->phase - crossing);
    long *ring = &state->ring;
    *ring -= (long)crossing;
    while (*ring < 0) *ring += 4;
    while (*ring >= 4) *ring -= 4;
    if (crossing < 0.0f)
    {
        long wrapped = (*ring + 3) % 4;
        point2f_set(&state->points[wrapped], random_real_28580(), random_real_28580());
    }
    else if (crossing > 0.0f) point2f_set(&state->points[*ring], random_real_28580(), random_real_28580());
    if (state->phase < 0.0f || state->phase >= 1.0f) return;
    long i = 0;
    real offsets[4] = { 0.0f, 0.7135000228881836f, 0.34220001101493835f, 0.579800009727478f };
    for (; i < 4; ++i)
    {
        if (*(real *)(definition + 0x28) > 0.0f)
        {
            real rounded = *(long *)(bitmap + 0x44) * offsets[i] +
                state->previous_time / *(real *)(definition + 0x28);
            double value = rounded;
            records[i].bitmap = (long)floor(value) % *(long *)(bitmap + 0x44);
            records[i].fraction = PIN(rounded - (real)(floor(value)), 0.0f, 1.0f);
            if (records[i].bitmap < 0)
            {
                if (!g_55e6c4) g_55e6c4 = 1;
                records[i].bitmap = 0;
            }
        }
        else
        {
            records[i].bitmap = i % *(long *)(bitmap + 0x44);
            records[i].fraction = 0.0f;
        }
    }
    for (long j = 0; j < 4; ++j)
    {
        long index = (*ring + j) % 4;
        real distance = (j + state->phase) * step + bounds->lo;
        real fraction = (distance - bounds->lo) * inverse_span;
        real centered = fraction * 2.0f - 1.0f;
        real offset_from_center = centered >= 0.0f ? centered : 0.0f - centered;
        real cubed_offset = (real)pow((double)offset_from_center, 3.0);
        real weight = (real)pow((double)(1.0f - cubed_offset), 2.0);
        weight *= g_4b9d98;
        real size = *(real *)(definition + 0x10) / (bounds->hi < 0.0001f ? 0.0001f : bounds->hi) * distance;
        point3f pt;
        real_point3d_set(&pt, 0.0f, 0.0f, 0.0f - distance);
        real x = pt.x, y = pt.y, z = pt.z;
        if (relative.scale != 1.0f) { x *= relative.scale; y *= relative.scale; z *= relative.scale; }
        real dx = relative.up.i * z + relative.left.i * y + relative.forward.i * x + relative.position.x;
        real dy = relative.up.j * z + relative.left.j * y + relative.forward.j * x + relative.position.y;
        state->points[index].x -= (dy * sine * g_4b9d94 + dx * cosine) * *(real *)(definition + 8) * radius * 0.5f;
        state->points[index].y -= (dy * cosine * g_4b9d94 - dx * sine) * *(real *)(definition + 8) * radius * 0.5f;
        if (*(real *)(definition + 0x28) != 0.0f)
        {
            real t = ((s_27aa0_record *)g_4b9c74 + 1)[index].fraction;
            real bounded = PIN(fraction, 0.0f, 1.0f);
            real weight_third = PIN(t * t * weight, 0.0f, 1.0f);
            real weight_second = PIN((t * 2.0f) * (1.0f - t) * weight, 0.0f, 1.0f);
            real weight_first = PIN(((1.0f - t) * (1.0f - t)) * weight, 0.0f, 1.0f);
            vector4f_set(((s_27aa0_record *)g_4b9c74 + 1)[index].weights, weight_first, weight_second, weight_third,
                bounded);
        }
        else
        {
            real bounded = PIN(fraction, 0.0f, 1.0f);
            real clamped = PIN(weight, 0.0f, 1.0f);
            vector4f_set(((s_27aa0_record *)g_4b9c74 + 1)[index].weights, 0.0f, clamped, 0.0f, bounded);
        }
        vector4f_set(&((s_27aa0_record *)g_4b9c74 + 1)[index].coordinates[0], size * cosine * 0.5f,
            size * sine * aspect * 0.5f, 0.0f, state->points[index].x);
        vector4f_set(&((s_27aa0_record *)g_4b9c74 + 1)[index].coordinates[4], size * sine * -0.5f,
            size * cosine * aspect * 0.5f, 0.0f, state->points[index].y);
    }
}

#include <xmmintrin.h>
#include "geometry_cache.h"
extern real g_509418, g_4670fc;

struct s_38450_vertex
{
    point3f position;
    real size;
    dword color;
};
struct s_38450_particle
{
    vector3f velocity;
    real jitter_x, jitter_y, jitter_z;
    real lifetime, age;
};
struct s_38450_records
{
    long count;
    s_38450_vertex *vertices;
    long field_08;
    s_38450_particle *particles;
};

PRIVATE __forceinline real particle_inverse_sqrt(real magnitude)
{
    real result;
    __asm
    {
        rsqrtss xmm0, magnitude
        movss result, xmm0
    }
    return result;
}

// score 822 (was 832): the duration read from the definition at each use and the volume scan written as a search
// loop (`while (k < nearby_count && !function_38390(...)) ++k; inside = k < nearby_count;`), m3 lane 3 r356, at
// retail's 3483 B. Left: the 0x38390 call still expands, so the state stays on the stack where retail passes it in
// EBX. Earlier at 832: the 0xd0 frame agrees. Retail uses XMM2 for zero and receives the state
// in EBX, while the build uses XMM3 and loads the state into EBP. Named fade progress 832; fade
// from separate progress branches 833; geometry-success scope 850; promoted player divisor 857;
// radius through the extent view 832; horizontal radius local 860 at retail length; partition-relative
// index 832; volume count initialized after the lock 860. The state parameter remains on the stack.
// Active fade initialized to zero 832, fade before the snapshots 832, explicit fade results 845
// (zero in XMM2, still a stack-passed state), named extent and camera 832, typed emitter 832,
// shared volume distance with a local camera sample 962, shared exclusion distance 891,
// absolute partition end 863. The opening extent and camera homes still differ.
// Extent copy through memcpy 832, scalar camera snapshot 846, camera-first copy 833,
// named live extent axes 858, explicit player divisor 857, explicit extent maximum 832,
// shared scaled velocity update 831, staged velocity increment 885, array element
// references 832. The scaled update gains one at the same extent; the stacked state remains.
// M3 lane 5 r247 (fast screen; aligned rows against retail in brackets, main 745): retail references no double constant
// here (one double global load) where ours has 41; its random fraction runs in x87 with float constants and doubles
// by `fadd st0, st0` after the 1/65535 multiply. The file's random fraction returning real with float call sites
// 854 (816; ours folds the doubling into the constant); the header's existing random real for every draw 853 (814);
// the float helper dividing by 65535 854 (816, still folded); `2.0f * r` 854 (816); only the three jitter draws through
// the header's random real 832 (736). Registers: retail keeps the state in EBX (register argument, `ret 4`), the
// vertex ESI, the seed pointer EDI and the particle EBP; the link-time colouring here ranks the seed pointer 1272,
// the particle 682, the vertex 492 and the state 185 (left with EBP, so it is passed on the stack), while a
// compile-only first pass of this file already gives the state EBX.
// M3 lane 13 r162 (h2m fast with 0x27aa0 and 0x22bbca; control 832, masked-aligned 462). The convention lever: the
// vertex pointer declared in each arm of the age test (no shared web) drops it below the state, which then takes EBX
// and the function returns `ret 4` as retail does: 858 (3504 B, masked 424; the extent and camera cells sit 8 and 4
// bytes higher than retail's; a declaration moved into the branches, held as a lead). Retail's jitter draws are float
// x87 math with the doubling as `fadd st0, st0` after the 1/65535 multiply: the file's existing
// random_real_range_28580(-1.0f, 1.0f) gives exactly that block, 839 for the three jitter draws, 842 for all nine
// plus-or-minus-one draws (3503 B, masked 431); the jitter field read into `varied` before the draw is added (retail
// loads it ahead of the seed step) with the helper 869 (block exact, 3507 B); those with the per-arm vertex 908 (3532 B,
// masked 381). The maximum speed read from the state at both uses 832 (same code). Body unchanged.
// M3 lane 11 r175 (h2m fast with 0x36b50, 0x38390, 0x27aa0, 0x22bbca): retail's draws are x87 float with the random value
// complete first (scale by 1/65535, then `fadd st0, st0` or `fld high; fsub low; fmulp; fadd low` on float memory
// operands, low read twice); ours folds the scale into the following product. The draws in float (the fraction helper
// returning real, 2.0f, no double casts) 854 (3506 B; the doubling still folds), the helper returning the header's
// random real 854 (same code); the double helper returning the header's random real 852 (3504 B); the float draws with
// the vertex pointer declared in each arm 849 (3498 B, 0x36b50 258 -> 286), plus the clamp into a long divisor 832
// (3514 B, 0x36b50 286). Re-measured: the long divisor alone 857. Body unchanged.
// M3 lane 7 r237 (h2m fast with 0x36b50, 0x38390, 0x27aa0 and 0x22bbca; control 832): the particle loop as a plain
// `j < start + count` loop 863; the tick delta read once ahead of the loop 852 (3507 B); the drift read once ahead of
// the loop 881 (3523 B); the limit as `g_4670fc * count` 832 (same code); the admission test as `!inside && active <=
// limit` 844 at retail's 3483 B (state still on the stack), with the vertex pointer declared in each arm of the age
// test as well 851 (3492 B: the state takes EBX and the function returns `ret 4` as retail, but 0x36b50 258 -> 286).
// M3 lane GB r36 lead, HELD (a build-flag change, kept only on a byte match): with /Ob1 on this file 0x38390 stays
// out of line as retail calls it, the state takes EBX and the function returns `ret 4` (/Ob1 alone 985, 3321 B, all
// four loop registers as retail's). On that base the lane's form reaches 742 (3431/3483 B, al=595, mk=163; every matched
// function in this file and the layout flippers 0x185be0/0x1c4590/0x24cf66 MATCH; 0x36b50 258 -> 286 from the `ret 4`):
// the existing random_real_range_28580 at all 15 draws (no double constants), the body inside
// `if (function_12de70(...)) { ... } return true;` as 0x391f0 writes it, a plain player divisor and `j < start + count`
// loop, the volume scan reading g_4e0348 directly, each jitter field loaded before its draw, the lifetime scale per
// branch through a two-use local, the existing vector3f_add_scaled and vector3f_rotate_into_axes for the first
// transform, and retail's `if (!wrapped)` branch order. Writing the scale with vector3f_scale (normalize3d.h) gives 741
// but flips 0x1c4590 and 0x24cf66. Left: the fade product folds 25.0f * 256.0f, the two lifetime arms tail-merge, and
// transform 2's operand order.
// M3 lane 1 r183 (fast screens with 0x36b50, 0x38390, 0x27aa0, 0x22bbca and 0x25a10; body unchanged), combinations of forms
// measured alone above: the three jitter draws through random_real_range_28580(-1.0f, 1.0f) with the admission test as
// `!inside && active <= limit` 844 at retail's 3483 B (aligned rows 565 -> 562); all nine plus-or-minus-one draws through
// it 842 (3503 B), with the admission order 844 (3486 B); that with the vertex pointer declared in each arm 866 (3504 B:
// the state in EBX and `ret 4` as retail, but the frame 0xd4 against 0xd0 and 0x36b50 258 -> 286); the spawn arm then
// reading the vertex element at each use 888. Every register after the entry follows from the state's register.
// M3 lane 1 r186 (h2m fast with 0x36b50, 0x38390, 0x27aa0 and 0x22bbca; control 832, 305 of 856 rows equal once aligned
// with stack offsets masked; body unchanged): every draw through the file's random helpers (the nine plus-or-minus-one
// draws, the two state ranges and the 0.1 to 0.8 lifetime through random_real_range_28580, the three velocity draws as
// random_real_28580() times the state's scale, no double constant left) 874 at 3512 B (aligned 335, the most so far);
// with the admission test as `!inside && active <= limit` 843 (3494 B, aligned 246); with the plain `j < start + count`
// loop as well 855; with the vertex pointer declared in each arm instead 900 (3528 B: the state in EBX, 0x36b50 258 ->
// 286); the admission order alone re-measured 844 at retail's 3483 B (aligned 211); the structure global read at both
// uses with no local 832 (same code); the body under `if (function_12de70(...))` with one `return true` 850 (3504 B).
// Retail's latch keeps both element offsets and the down counter in memory, pushes only ESI, EDI and EBP, and never
// writes EBX: the state arrives there and stays for the whole function.
// M3 lane 12 r208 (one-file link-time builds searching for the smallest inlining threshold that expands the 0x38390
// call here, without the ballast, which pins the link's threshold; then fast screens with 0x38390, 0x36b50, 0x391f0,
// 0x27aa0 and 0x22bbca). The call's cost is 56 in a small link (the palette call of 0x15b10 reads 72 there and 92 in
// the full image, so this one sits under the build's 81 and is expanded) and no call-site or callee form moves it: all
// fifteen draws through the file's float helpers 56, those helpers plain `inline` 56 (no inline budget runs out); the
// body under `if (function_12de70(...))` 56; the volume loop with the test nested under `if (!inside)` and no break,
// with `!inside` in the loop condition (either side), as `inside = inside || ...`, as an assignment with a separate
// break test, or with a leading `if (inside) break` 56 each; a second caller of 0x38390 56; 0x38390 in another source
// file of the same options 56; 0x38390 written with the existing point-difference, squared-length and plane-distance
// helpers 57 (56 with the plane helper alone). LEAD, HELD as a patch (a body moved for its file's inline level, kept
// only with a byte match of this function): 0x38390 moved alone into src/unknown_01cf50.cpp, the /Ob1 file that
// already holds its address neighbours 0x37a60 and 0x36880. It still matches there, stays a call here as in retail
// (retail's `call 0x38390` at 0x38ec8 with the vertex in ESI and the volume in ECX, in a loop two deep, is the
// evidence for that inline level), the state arrives in EBX and this function returns `ret 4`: 985 at 3321 B (aligned
// 408), 0x391f0 still MATCH, 0x36b50 258 -> 286. On that base: the float helpers at all fifteen draws 980 (3341 B,
// aligned 365); plus the body under the geometry test 956 (3353 B, aligned 362); plus the player divisor as the
// matched 0x391f0 writes it 916 (3369 B, aligned 352; the held patch); plus the plain `j < start + count` loop 923
// (aligned 367); plus the volume scan reading g_4e0348 directly 927 (3402 B, aligned 383). Body unchanged.
// M3 lane GA r47 (22 fast trials across 3 batches with 0x38390, 0x391f0, 0x25a10, 0x12de70 and 0x22bbca MATCH; control
// 832 at 3491/3483 B; body unchanged). In-place without /Ob1 (8 trials): (dword) alpha pack 832; (byte) alpha pack 845;
// distance / (0.2f * 0.2f) * fade * 256.0f 851 (3507 B); vector3f_add_scaled + vector3f_rotate_into_axes on transform 1
// 937; !wrapped + (dword) color 857; vector3f_rotate_into_axes on transform 2 849; guarded direct volume scan 926; full
// clean body without /Ob1 980. Under /Ob1 (14 trials, NOT kept: flag without byte match): writing the alpha product as
// `(distance / (0.2f * 0.2f)) * fade * 256.0f` stops MSVC from folding 25.0f * 256.0f and matches retail's x87 alpha
// block (0x38d4a..0x38d81: fld, fmul 24.999998f, fmul fade, fmul 256.0f, call __ftol2) instruction-for-instruction;
// separate `rotated_pos` output in transform 1 restores the 0xd0 frame (in-place grew it to 0xe8: 806..851); adding a
// local `volume_count > 0` guard fixes the late `push edi`, `camera` at [esp+0x3c..0x44], `fade` at [esp+0x1c] and
// `[esp+0x10]=0` (830 at 3433 B, aligned 354; with transform 2 through `vector3f_rotate_into_axes` 829, aligned 337;
// through `transform4x3f const *` 838 at 3420 B, aligned 328, masked 194).
// M3 lane 11 r190 (h2m fast with 0x36b50, 0x38390, 0x391f0, 0x27aa0 and 0x22bbca; control 832, 0x36b50 242 here):
// the volume scan through a `volume` pointer to the element (four uses) 832 (same code); the exclusion scan as
// `for (k = 0; !inside && k < nearby_count; ++k) inside = function_38390(...)` 848 (3470 B); the exclusion distance
// from the camera copy 841, with the volume scan from it as well 866; the player clamp through PIN 832 (same code).
// Still the expanded 0x38390 call (retail calls it, the state then arrives in EBX); body unchanged.
// M3 lane 11 r192 (fast screen with 0x36b50, 0x38390, 0x391f0, 0x27aa0 and 0x22bbca; control 832, aligned 745, masked 367):
// the velocity's squared length through the existing length_sq3f and the position step through the existing
// vector3f_add_scaled, in place of their bodies written out, 832 (same code; kept); the inverse lifetime applied with
// `*=` 832 and the player clamp as an if/else chain 832 (same code each). Still the expanded 0x38390 call.
// M3 lane 1 r192 (h2m fast with 0x38390, 0x36b50, 0x391f0, 0x27aa0 and 0x22bbca; control 832, 305 of 856 rows equal once
// aligned with stack offsets masked): one more test around the volume loop keeps 0x38390 a call as retail does:
// `if (!inside && nearby_count > 0)` (match-only, it repeats the loop's own test) 985 at 3321 B (aligned 455, the same
// code as the inline-level leads above); on the initialised index (`long k = 0; if (!inside && k < nearby_count)`) 990
// (the index store still follows the entry test). The scan as a search loop (`while (k < nearby_count &&
// !function_38390(...)) ++k; inside = k < nearby_count;`) 827 at retail's 3483 B but aligned 211 (a length coincidence,
// the call still expands); with `k` declared ahead and `if (k < nearby_count) inside = true;` 883; a for loop with a bare
// break and `inside = k < nearby_count;` 849; the search with `!inside && active <= limit` 839; the search with the three
// jitter draws through random_real_range_28580(-1.0f, 1.0f) 829 (aligned 215), with all nine plus-or-minus-one draws 858,
// with every draw through the file's helpers 891. Body unchanged.
// M3 lane 7 r257 (h2m fast with 0x38390, 0x36b50, 0x391f0, 0x27aa0 and 0x22bbca; control 832, aligned 745): the volume
// loop in the else arm of `if (exclusion > 0.0f && exclusion * exclusion > distance) inside = true;` (retail's hit jumps
// straight to the flag store) 845; the flag set in a nested `if` instead of assigned from the comparison 845; the file's
// random fraction helper plain `inline` 832 (same code: its fifteen sites spend no inline budget); 0x38390's definition
// placed below this function 832 (same code); the exclusion distance through the existing vector3d_from_points3d and
// length_sq3f 833. The 0x38390 call still expands in every form. Body unchanged.
// M3 lane 7 r259 (fast screen with 0x38390, 0x36b50, 0x391f0, 0x27aa0 and 0x22bbca; control 832, aligned 745). Ranking:
// the hoisted seed pointer 1272, the particle 682, the vertex 492, the state 185 (EBP, so it stays on the stack); the
// zero constant (12) loses XMM2 to the duration (16) because retail loads the definition pointer in the entry block.
// Forms: the volume test as `z*z + y*y + x*x < combined * combined` 853 (aligned 686: the volume block then loads and
// orders as retail's); the scan as an inline search helper returning true on a hit 846 (3483 B); the exclusion test
// and the scan in one inline helper with early returns 1186 (the helper stays out of line); `!inside` in the scan's
// loop condition with no outer test 839; the duration read ahead of the remaining test 832 (same code). The 0x38390
// call still expands in every form. Body unchanged.
// M3 lane GB r57 (65 fast trials across 7 batches with 0x38390 and 0x391f0 MATCH; control 832 at 3491/3483 B; body
// unchanged): on the plain file without /Ob1, combining `if (volume_count > 0)` (which keeps `call 0x38390` out of
// line with `state` in EBX and `ret 4`), `z*z+y*y+x*x < combined*combined` (exact 4x-unrolled volume loop),
// `random_real_range_28580` draws, `(distance / (0.2f*0.2f)) * fade * 256.0f` alpha, `dz*dz+dy*dy+dx*dx < exclusion*exclusion`,
// a `real_bounds const *` helper for the spawn lifetime/size draws (eliminates all 20 x87 `fld`/`fxch`/`fstp` diffs),
// inline `*(real *)(state + 0x18)` max-speed reads, `point3f local` via a point-transform helper for transform 1, and
// inline `m1` on `local` for transform 2 reaches aligned 315 and masked 68 (850/856 insns, 3451/3483 B, raw 839; exact
// 0xd0 frame with `extent` at [esp+0x24] and `limit` at [esp+0x34], exact wrap, alpha, transform-2 rows, exclusion,
// `call 0x38390` loop, and spawn arm; held as a patch; match-only because of the repeated volume guard and one-caller
// helpers; dropping the volume guard inlines 0x38390 at 950/3644 B). Also tried on that base: calling the existing
// `transform4x3f_apply_point` (0x142570) 1200 (3085 B, stays a call because its file is /Ob1); single point helper for
// both transforms 838 (masked 82); transform 1 with forward-left-up, named terms, 2-step accumulators, and
// `vector3f_rotate_into_axes` 839-877 (masked 70-108); inline/helper/local-xyz/real-s transform 2 838-839 (masked 68-76);
// lifetime split via 3-way `/`, single-if `/`, per-use `1.0f/`, `vector3f` scale helper, `vz - grav` in arms, velocity
// updates in arms, arm-1 `/` vs arm-2 `1.0f/`, `accel` struct, and inline `g_509418` 825-854 (masked 68-95: MSVC still
// tail-merges `vx*inv` and `vz*inv` after the join in every form); typed definition struct 839 (masked 77); /Ob1 without
// the volume guard 799 (3452 B, aligned 331, masked 84) and with it 839 (masked 68, identical to no-/Ob1). Left in the
// held patch: entry definition preload, non-tail-merged lifetime scaling, transform 1 row 2/3 scheduling, and 5 extra
// `movaps` in transform 2's scale guard.
// M3 lane GB r59 (23 untried fast trials across 2 batches with 0x38390, 0x391f0, 0x27aa0 and 0x22bbca MATCH; control
// 832 at 3491/3483 B, mk=68 held lead re-measured 839 at 3451/3483 B, autojunk-free al=134, mk=68; body unchanged):
// on the mk=68 lead: `vy = inv * vy` after `vz -= gravity` drops al 134 -> 126 (852, 3437 B, mk=71: snaps all 6
// pre-lifetime SSE regs `xmm2..xmm7` and puts `vy * inv` after gravity, while MSVC still tail-merges `vx*inv`/`vz*inv`);
// scalar `sx, sy, sz` copy in transform 2 838 (3452 B, al=220, mk=78: eliminates 3 of 5 `movaps` but recolors T2);
// `real s = m1->scale` 839 (al=138, mk=72); T2 helper 838 (al=224); staged/2-step/forward-first T1 rows 838/840/839
// (al=224/228/134); inline scalar T1 852 (3419 B, al=229; + /Ob1 no-guard 832 at 3420 B, al=252); entry fade helper
// 839 (al=138; on T01 837), `fade_ptr` 838, early `duration` 836 (none preloads `definition` ahead of `push esi`);
// local `mass` 839 (al=152), single-if `inv` 848 (al=147), arm1 `/` + post-grav `vy` 834, `vector3f_add_scaled`
// velocity update 834, swapped spawn velocity mul 839 (al=134, same code). Replacing `if (volume_count > 0)` with
// `if (g_4e0348)` also keeps `call 0x38390` out of line without `/Ob1` at 798 (3453 B, al=239, mk=90; not kept:
// retail does not null-check `g_4e0348`). Clean main combo (alpha + exclusion + volume compare + inline max-speed,
// no `/Ob1` or guard) 867 (3491 B, 0x38390 still inlined). Body unchanged.
// M3 lane 11 r204 (fast screen with 0x38390, 0x391f0 and 0x36b50; control 832). One-file link-time builds searching
// for the smallest inlining threshold that expands the 0x38390 call (as lane 12 r208): 56 on this body; the forms that
// keep it a call in the full image read 57 (`if (volume_count > 0)` around the volume loop) and 58 (`!inside &&
// nearby_count > 0`, or a count test around the particle loop), so the image's limit sits between 56 and 57. At 56 (no
// change): the body under the geometry test, the velocity clamp's two tests nested, the exclusion flag set in a nested
// if, the admission tests swapped, the structure read without a local, the volume list read from the global inside the
// scan, an extra test at the top; the exclusion hit with the scan in an else arm 55, a capacity break in the volume
// loop 55. Retail has a zero-trip `test ebp, ebp; jle` ahead of the unrolled volume loop that this build lacks; the
// volume-count test reproduces it. Forms: the volume list read from the global inside the scan (no locals; retail
// re-reads the list pointer in each loop version) 863 (3507 B); the volume-count test alone 951 (3337 B: the call out
// of line, the state in EBX, `ret 4`); that with the scan in the else arm of the exclusion hit 851 (3491 B, the call
// expands again); with the plain `j < start + count` loop 974 (3322 B); the vertex position named once for the
// exclusion test and the scan 832 (same code), with the volume-count test 951. Body unchanged.
// M3 lane 4 r302 (fast screen with 0x36b50, 0x38390, 0x391f0, 0x27aa0, 0x22bbca and 0x25a10; control 832, aligned 745):
// the volume loop on a down counter (`for (i = 0, left = volume_count; left > 0; ++i, --left)`, as the particle loop)
// 858 at retail's 3483 B (aligned 872; no zero-trip test, the 0x38390 call still expands); 0x38390 written with the
// existing point-difference, squared-length and plane-distance helpers 832 here (still expanded; 0x38390 itself 11);
// with the point-difference and plane-distance helpers only 832 (0x38390 2); the admission written inverted (`if (active
// > limit || inside) age = -1; else ++active;`) 832 and as `active = active + 1` 832 (same code each: retail's
// `mov eax, edx; inc eax` reuses the compare's load because its flag load goes to AL while the count sits in EDX, an
// allocator pick that follows the state's register). Body unchanged.
// M3 lane 12 r227 (fast screen with 0x38390, 0x36b50, 0x391f0, 0x27aa0 and 0x22bbca; control 832, aligned 745 of 856;
// 0x36b50 stays 242, the others MATCH). Retail reads the structure global three times around the volume scan: once for
// the count (EBP, with the zero-trip `test ebp, ebp; jle` to the end of both loop versions), and again with the list
// pointer in the entry of the unrolled version and of the remainder version. The count read once and the list read
// from the global for each element (`volume = list + i`) 863 (3507 B, aligned 740: both versions then load the list
// pointer and walk two pointers with the index in memory as retail, but the global is not read again and there is no
// zero-trip test); the count read in the loop condition too 863 and the count through a structure local 863 (same
// code); the element fields read through the list expression at each use, no element pointer, 1004 (3603 B). On the
// 863 form: the admission test as `!inside && active <= limit` 836 (3490 B, aligned 751); the three jitter draws
// through random_real_range_28580(-1.0f, 1.0f) 884 (3523 B, aligned 687); the volume test as `z*z + y*y + x*x <
// combined * combined` 878 (aligned 676), that with the jitter draws 899 (3523 B, aligned 623) or with the admission
// order 851 (3490 B, aligned 687). The 0x38390 call expands in every form and the state stays on the stack. Body
// unchanged.
// Inactive-first or continuing after optional spawn scored 837, live-first continuation 832, early quota
// rejection 837. Remaining quota scored 838, or 848 with either inactive-first form. Dispatching a cached
// live or spawn decision scored 843/846, immediate live rejection 832. Scanning nearby volumes by pointer,
// stopping at the first hit, or publishing the end before the particle loop scored 868/873/874. Appending by
// end pointer scored 853 with a break, 848 with a first-hit search, and 864 with a derived count at 3483
// bytes. All forms still inline the volume test, zero XMM3 and return with ret 8.
// A positive source-volume range with a one-past end scored 1470, with an inclusive last element 1014,
// or with the base as the empty end 1244. Candidate indices scored 869 and a null-terminated list 873.
// An empty player partition returned before the gather at 978. Rejecting over-quota particles before
// containment scored 1003, gathering on the first live query 966. The positive ranges and the empty-
// partition return produce the volume call and ret 4, but shorten the body and raise the caller's score.
// M3 lane GC r1 (46 fast trials across 4 batches with 0x38390, 0x391f0 and 0x28580 MATCH; control 832 at 3491/3483 B,
// al=565, mk=235; body unchanged). Solved the entry definition preload (`0x38464`): dropping the one-use `duration`
// local and reading `*(real *)(definition + 0xac)` directly snaps `xorps xmm2, xmm2`, `comiss xmm0, xmm2`, `mov eax,
// [esp+0xd4]` before `push esi`, and `movss xmm3, [eax+0xac]` to retail (`827` at `+0x17` on clean HEAD, -5 under the
// keep bar; same with ternary fade `827`, with `point_offset_along_vector` `827`, with `fade` declared between `extent`
// and `camera` `827`). Direct `g_4e0348` volume scan under `if (volume_count > 0)` alone `946` (`ret 4`). On the
// match-pursuit lead (held as a patch, match-only because of the repeated volume guard and one-caller helpers):
// combining the direct duration read, `fade` declared between `extent` and `camera`, direct `g_4e0348` volume scan,
// jitter preloads, `if (particle->lifetime > 0.0001f)` arms with `vz -= gravity` inside, `point_offset_along_vector`,
// forward-first row-2/3 Transform 1 helper, `real s = m1->scale` Transform 2, `if (exclusion > 0.0f && ... < ...)
// inside = true`, `r * (hi - lo) + lo` bounds helper, `random_real_range_28580(0.0f, ...)` spawn velocities, and
// `if (function_12de70(...)) { ... } return true;` reaches `first=+0xbe` (first 42 insns / 190 B byte-exact), `855/856`
// insns (`3463/3483 B`), `score=795`, `al=104`, **`mk=39`** (with `vector3f accel` in lifetime arms **`al=88`**, `mk=45`,
// `795`; with scalar `px, py, pz` Transform 2 **`score=699`**, `856/856` insns, `mk=44`; without `two_ret` `807`,
// `mk=43`; direct `*(long *)((byte *)g_4e0348 + 0x8c)` `795`, `mk=39`; ternary lifetime `849`, `mk=101`; `/Ob1` no-guard
// diag `768`, `856/856` insns, `mk=59`). Remaining in the held patch: lifetime tail-merge (`delta` in `xmm5` vs `xmm3`),
// 6 Transform 1 scheduling insns, and 5 Transform 2 scale-guard `movaps`.
// M3 lane 11 r209 (fast screen with 0x38390, 0x391f0, 0x28580, 0x27aa0 and 0x36b50; control 832, aligned 745, masked
// 367). The allocator still ranks the seed pointer 1272, the particle 682, the vertex 492 and the state 185, so the
// state takes EBP and is passed on the stack; retail's order is vertex (ESI), seed pointer (EDI), state (EBX), particle
// (EBP). Forms: the duration read from the definition at each use 827 (aligned 732: the entry preload as retail; five
// lower, under the keep bar of eight); on it, the particle pointer declared in each arm of the age test 827 (the state
// stays on the stack); the spawn ranges without the double conversion 849 (3506 B); the velocity scaled with `*=` 827
// and the frame delta read from its global at each use 827 (same code each); the wrap test as `if (!wrapped)` with the
// alpha arm first 852 (3507 B, aligned 707, masked 327: retail's block order, but the alpha product still folds its two
// constants). Body unchanged.
// M3 lane 4 r309 (fast screen with 0x38390, 0x391f0, 0x28580, 0x27aa0 and 0x36b50; control 832, aligned 745): the
// duration read from the definition at each use 827 (aligned 732); on it, the position update through the existing
// point_offset_along_vector (the vertex position is a point, so no casts) 827, the particle pointer declared ahead of
// the vertex pointer 841, the three jitter clamps through PIN 827 (same code); the point helper alone 832 (same code).
// Body unchanged.
// M3 lane GD r10 (31 compiled fast trials across 3 batches with 0x38390/0x391f0/0x28580 MATCH and 0x36b50 listed;
// control 832 at 3491/3483 B, +0x8; body unchanged): on the `if (volume_count > 0)` + direct-duration + `fade`-first
// match-pursuit lead (`+0xbe`, 0xd0 frame), capturing `real life = random_real_range_28580(0.1f, 0.8f); particle->lifetime
// = life;` before `1.0f / life` matches Arm 2's `fst [esp+0xc]; divss xmm, [esp+0xc]; fstp [ebp+0x18]` verbatim; per-arm
// `vector3f_scale` + `accel.k -= gravity` + `vector3f_add_scaled` snaps all eight lifetime SSE registers (`xmm0..xmm7`)
// and Arm 1's `divss xmm0, [ebp+0x18]` (`807`, `al=98, mk=60`), while MSVC still tail-merges `vx*inv` and `vz*inv` even
// with per-arm `/` by `particle->lifetime` vs `life` (`807`, `al=114..130`), scalar `vx/vy/vz` per-arm velocity updates
// (`825`), or separate `inv` in both arms (`689`, `3483/3483 B`, `al=213`). Direct `g_48568c[13]` eliminates all five
// extra `movaps` in Transform 2's scale guard (`798`, `3419 B`, `al=160`; `transforms` pointer `869`, inline T1 `820`,
// `vector3f_rotate_into_axes` / `matrix_transform_vector` T1 `818` each, T2 `vector3f_scale`/`vector3f_rotate_into_axes`
// `816`/`809`, `px/py/pz` copy `811..842`), though raw `g_48568c[14..25]` folds Transform 2 row loads where `m1->` matches
// them; capturing `real r = random_real_28580()` in the bounds helper and spawn velocities matches the entire spawn block
// verbatim (clean main + direct duration + float spawn velocities `827`, -5 under the keep bar, `0x38390` still inlined).
// M3 lane 3 r356 (fast screen with 0x38390, 0x391f0, 0x28580, 0x27aa0 and 0x36b50; control 832, aligned 745): the
// duration read at each use 827 and the search loop alone 827 (3483 B) re-measured; together 822 (3483 B, aligned
// 741; plain check 822, kept); the lifetime test written `<= 0.0001f` 846, with the duration form 841. On the kept
// form: the three jitter draws through random_real_range_28580(-1.0f, 1.0f) 824 (aligned 726); all nine plus-or-minus-
// one draws through it 853 (3495 B); every draw through the float helpers 886 (3519 B); the 0.1 to 0.8 lifetime
// through random_real_range_28580 824; that with the jitter draws 856 (3499 B); the three spawn velocities as
// random_real_28580() times the scale 822 (same score).
// M3 lane 16 r237 (fast screen with 0x38390, 0x391f0, 0x28580, 0x27aa0 and 0x36b50; control 822, aligned 741): the
// volume count read from the structure in the loop condition 822 (same code); the scan as `for (k ...) if (call) {
// inside = true; break; }` under `if (!inside)` 827 (3491 B); the wrap test as `if (!wrapped) { alpha } else {
// transform }`, retail's block order, 839 (3499 B, aligned 715), with the alpha product as `distance / (0.2f * 0.2f)
// * fade * 256.0f` 839 (same code); the structure pointer read ahead of the radius (retail reads the global there)
// 822, with the count as well 822. The 0x38390 call expands in every form (`ret 8`). Body unchanged.
// M3 lane GD r13 (32 fast trials across 4 batches with 0x38390, 0x391f0 and 0x28580 MATCH; control 822 at 3483/3483 B,
// +0x17; body unchanged): on clean HEAD (822): combined point_offset_along_vector + `<` volume/exclusion + `/(0.2f*0.2f)`
// alpha 869 (3499 B), split lifetime arms 854 (3499 B), direct g_509418 + point_offset_along_vector 822 (same code). On the
// `if (volume_count > 0)` lead (`b3_t06`: `al=75, mk=43`; `b4_t01`: `al=74, mk=53`; `3435..3451/3483 B`, `+0xbe`,
// `0x38390` out-of-line, `3/3` calls): `1.0f / (particle->lifetime = random_real_range_28580(0.1f, 0.8f))` drops `al`
// `90 -> 84` (`mk 58 -> 52`); direct `g_509418` + `vector3f_scale(&particle->velocity, scale, &particle->velocity)` +
// `r * *(real *)(state + 0x30..0x38)` eliminates all 11 spawn diffs and reaches **0 masked diffs across the entire
// second half (`R[498..855]`, 358 insns)** (`al=75, mk=43`, `825`); `vector3f_scale(&accel, g_509418, &accel)` +
// `vector3f_add` snaps `length_sq3f`, velocity clamp `.j`, and position step `.j` verbatim (`al=74`, `809`); raw `g_48568c`
// Transform 1 sinks `pz` past the extent guard (`798`, `al=185, mk=97`); Arm 1/2 `vz * inv`, `vz` before `vy`, `/=`,
// post-gravity `vector3f_scale`, outside `inv`, and ternary `inv` all still tail-merge `vx*inv`/`vz*inv` (`791..841`,
// `mk=54..101`); dropping the volume guard still inlines `0x38390` (`942`, `3596 B`). Body unchanged.
// M3 lane 2 r201 (H2M_FAST with 0x38390, 0x391f0, 0x28580 and 0x36b50; control 822): the particle loop as `for (j = start;
// j < start + count; ++j)` (retail's `lea; cmp; jge` entry) with the scan as a for loop that breaks on a hit under
// `if (!inside)` 831 (3491 B); the volume element read through the structure global per element, with that loop, 866
// (3499 B); the structure global read ahead of the radius with the for-break scan 827 (3491 B), with the loop as well
// 830, alone 822 (same code); the element per global read, the loop and the for-break scan 863 (3507 B). The 0x38390
// call expands in every form. Body unchanged.
// M3 lane GA r80 (13 compiled untried fast trials across 2 batches with 0x38390, 0x391f0, 0x28580 and 0x142570 MATCH;
// control 822 at 3483/3483 B, +0x17; body unchanged): cross-TU transform4x3f_apply_point stays out of line (1171 at
// 3141 B, + !wrapped + for/break 1152); main + long divisor + for(j=start; j<start+count; ++j) 831 (3483 B). Full clean
// retail bundle without if(volume_count>0) (long divisor, direct g_4e0348, for-j, random_real_28580/range, split
// lifetime, vector3f_scale/add, point_offset_along_vector, if(!wrapped), for/break scan): 1ret 969 (3605 B), 2ret 949
// (3591 B), direct g_48568c[13..25] 941 (al=367, mk=141), vector3f_rotate_into_axes 1057 (3687 B, fr=0xe8), bool
// geometry_ready 979, else-scan exclusion 941 -- all still inline 0x38390 (c=2, ret 8) despite exceeding retail size,
// confirming the volume-loop zero-trip branch itself stops inlining. On if(volume_count>0) diag (c=3, ret 4, fr=0xd0),
// moving accel.k -= gravity outside if/else collapses /=, vector3f_scale and asymmetric inv*k vs k*inv to identical
// 825 (3437 B, al=177, mk=82; + vector3f_rotate_into_axes 794, fr=0xe8). Body unchanged.
// M3 lane GC r17 (20 untried fast trials across 2 batches with 0x38390, 0x391f0 and 0x28580 MATCH; control 822 at
// 3483/3483 B, +0x17; body unchanged): on clean HEAD (no volume guard): `if (!outside) result = true;` in 0x38390 840
// (breaks 0x38390, still inlines); pre-radius `volume_count` + direct `g_4e0348` volume loop 870 (`c=2`). On the
// `if (volume_count > 0)` match-pursuit lead (`c=3, ret 4, fr=0xd0, +0xbe`): refined base (GC r1 + GD r13) 784 (`al=124,
// mk=44`); pre-radius `volume_count` 698 (`3483 B`, `al=159, mk=52`); direct `g_4e0348` in `if`/`for` 791 (`mk=40`);
// Transform 1 left-first row 2/3 (`left*y + forward*x + up*z`) + no-`s` Transform 2 787 (`mk=42`), + raw `g_48568c[13]`
// scale guard with `m1->` rows 809 (`mk=40`, eliminates all 5 extra `movaps` while keeping Transform 2 row loads);
// single-if `/=` lifetime 795 (`al=87, mk=44`); Arm 1 `inv*` + Arm 2 `/= life` 809 (`mk=40`); both-arms full velocity
// update (`vector3f_scale` + `accel.k -= grav` + `vector3f_scale` + `vector3f_add`, both operand orders) 804 (**`al=59,
// mk=34`**); `g_509418 * accel + velocity` inside both arms 818 (**`mk=33`**, `al=72`, 0 masked diffs across `R[642..855]`
// and `R[500..605]`; outside 818 `al=89`; `lo`-first bounds 818 `mk=33`; no-`r` bounds + inline jitter 841; `z*up` T1 +
// `local.x*forward` T2 818 `mk=39`; `real life; inv=1/life; lifetime=life` 818 `mk=41`; + direct `g_4e0348` 824);
// ternary `vector3f_scale` 828 (`mk=59`); mixed Arm 2 `k*inv` 809 (`mk=40`). Still blocked by `0x38390` inlining and
// lifetime-arm tail-merging. Body unchanged.
// M3 lane 3 r362 (fast screen with 0x38390, 0x391f0, 0x28580, 0x27aa0 and 0x36b50; control 822). The volume loop
// written as `long i = 0; while (i < volume_count) { ...; ++i; }` keeps the 0x38390 call out of line with no extra
// test (the `for` ahead of the particle loop is what makes the site hot enough to expand): 986 at 3316 B, but the state
// is still passed on the stack (`ret 8`): the allocator ranks the seed pointer 1378, the particle 788, the vertex 428
// and the state 279, where retail's registers (vertex ESI, seed EDI, state EBX, particle EBP) need the state above the
// particle. On the while loop: each volume read through the structure global 998; the maximum speed read from the state
// at both uses (retail reads it twice) 983; the particle loop as `for (j = start; j < start + count; ++j)` 989; the
// structure and count read ahead of the radius 986; the particle pointer declared in each arm 995; the vertex pointer
// declared in each arm 972 (3337 B), with the two-use maximum and the plain particle loop 970; both pointers per arm 968.
// Body unchanged.
// M3 lane GC r19 (18 compiled untried fast trials across 2 batches with 0x38390, 0x391f0 and 0x28580 MATCH unless noted;
// control 822 at 3483/3483 B, +0x17; body unchanged): on clean HEAD (no volume guard): `vector3d_from_points3d` +
// `basis_dot_xzy` in `0x38390` (with/without `plane_distance_to_point`) 822 (`0x38390` 2, still `c=2`); `result`-only /
// early-return `0x38390` 840 (`0x38390` 51/74, `c=2`); no-`break` `for (... && !outside)` `0x38390` 1026 (`c=3`,
// `0x38390` 381); `vector3d_from_points3d` + `length_sq3f` volume loop 858 (`c=2`); `real_truncate` wrap 906 (`fr=0xdc`,
// same with typed `g_4e0348` struct); per-arm asymmetric velocity update without volume guard 873 (`c=2`; + vol/excl vec
// helpers 868, `c=2`). On the `if (volume_count > 0)` lead (`c=3, ret 4, fr=0xd0, +0xbe`): velocity clamp `*= scale` 818
// (`al=74, mk=35`, fixes clamp load order); Arm 1 `inv*k` vs Arm 2 `k*inv` with per-arm `g_509418 * accel + velocity`
// (and with `real life` local or direct `g_4e0348` count) 798 (`3435 B`, `al=81/84, mk=38/34`; scalar `vx/vy/vz` 815);
// both-arm `/=` (`particle->lifetime` vs `life`) outside 815 (`mk=35`), inside 818 (`mk=35`), Arm 1 `/=` vs Arm 2
// `vector3f_scale` 815 (`mk=35`) -- all still tail-merge `vx*inv`/`vz*inv`. Still blocked by `0x38390` inlining and
// lifetime-arm tail-merging. Body unchanged.
// M3 lane GA r87 (23 compiled untried fast trials across 3 batches with 0x38390, 0x391f0 and 0x28580 MATCH throughout;
// control 822 at 3483/3483 B, +0x17; body unchanged): on clean HEAD (no volume guard): `nearby_count < 32` in volume
// `for` / `if` 883/865 (`c=2, ret 8`), `for/break` exclusion 827 (`c=2`), single `for (!inside && k < nearby_count)` 844
// (`c=2`), direct `g_4e0348` volume loop + `for/break` 865 (`c=2`). Clean guard-free `while (i < volume_count)`
// breakthrough (solves lane 3 r362's `ret 8`): pairing `while (i < volume_count)` + `for/break` exclusion + two-read
// `*(real *)(state + 0x18)` keeps `0x38390` out of line (`c=3`), 4x-unrolls the volume loop, puts `state` in EBX
// (`ret 4`), and hits exact `fr=0xd0` with zero extra guard and no `/Ob1` (`975`, `3321 B`, `al=373, mk=236`; without
// `extent` copy `1069, fr=0xbc, ret 8`; with direct `g_4e0348` inside `while` `971, al=368, mk=229`, identical to `/Ob1`
// no-guard diag `971`); adding `random_real_28580`/`random_real_range_28580` `956 (mk=197)`, + `if (!wrapped)` `945
// (mk=178)`, + `for (j = start; j < start + count; ++j)` + `long divisor` `900 (al=296)`, + split lifetime +
// `point_offset_along_vector` + `vector3f_scale` + direct `g_509418` `845 (3391 B, +0x52, al=285, mk=190; single life
// 900; m0/m1 879)`, + direct `g_4e0348` volumes inside `while` reaches **`al=233, mk=121`** (`901`, `3405 B, fr=0xd0,
// ret 4, c=3, 842/856 insns` — closest clean guard-free build; `m0/m1` `884`, + alpha `/(0.2f*0.2f)` `884`, pre-radius
// `volume_count` `889`, `remaining_count` `922`; unaligned score stays above 822 only from the -14 insn shift due to
// missing `test ebp, ebp; jle` and lifetime tail-merge). On `if (volume_count > 0)` diag: Arm 1 `inv*` vs Arm 2 `/= life`
// `901`, double `0.7/0.1` + `vector3f_add_scaled` `910`, `inv` before `particle->lifetime = life` `910` (all still
// tail-merge). Still blocked by volume zero-trip branch and lifetime-arm tail-merge. Body unchanged.
// M3 lane 5 r302 (H2M_FAST with 0x38390 and 0x391f0 MATCH; control 822): the spawn arm's vertex writes through the
// records' vertex element at each use 885 (3544 B); its particle writes the same way 996 (3621 B, frame 0xd8); both
// 957 (3599 B); the exclusion radius read from the state at each use 849 (3499 B); the wrapped position copied as one
// point3f aggregate ahead of the transform 866 (3509 B). Still the expanded 0x38390 call. Body unchanged.
// M3 lane 11 r219 (fast screen with 0x38390, 0x391f0 and 0x36b50; control 822): retail's scan block clears the inside
// byte, jumps from the exclusion hit straight to the flag store, and otherwise runs a zero-trip-tested for loop over the
// nearby list with the index in memory. That shape (`if (exclusion > 0.0f && exclusion * exclusion >
// length_sq3f(&offset)) inside = true; else for (k ...) if (function_38390(...)) { inside = true; break; }`, the offset
// through vector3d_from_points3d) 841 (3491 B, the call still expands); with 0x38390's plane test through
// plane_distance_to_point 841 (same code); with the gather test as `z*z + y*y + x*x < combined * combined` 862; with the
// plain `j < start + count` particle loop 845; with the gather as `while (i < volume_count) { ...; ++i; }` 991 (3305 B:
// the call out of line, the state in EBX and `ret 4`, but no zero-trip test ahead of the unrolled gather and the cells
// 4 bytes off). Body unchanged.
// M3 lane GC r26 (25 compiled untried fast trials across 3 batches with 0x38390, 0x391f0 and 0x28580 MATCH throughout;
// control 822 at 3483/3483 B, +0x17; body unchanged): clean guard-free `while (i < *(long *)((byte *)g_4e0348 + 0x8c))`
// with direct `g_4e0348` volumes, `if (function_12de70(...))`, `fade`-before-`camera`, `for (j = start; ...)`, jitter
// preloads, `random_real_28580`/`random_real_range_28580`, two-read max speed, `point_offset_along_vector`, `!wrapped`
// alpha, `for/break` exclusion and raw `g_48568c` transforms reaches `al=168, mk=71` (`833`, `3420 B, fr=0xd0, ret 4,
// c=3`; with `m0`/`m1` `836, al=193, mk=79`; with `point3f local` `803` at `3452 B, fr=0xdc`; with `while` count local
// `815` at `3439 B, fr=0xdc`; with single-if lifetime `819` at `3404 B, fr=0xd0`; with `while` exclusion `933, ret 8`;
// minimal `while` + two-read max on `822` `983, ret 8`; typed `s_vol_bsp` + `point3f const *cam` `for` `881, c=2`).
// Lifetime tail-merge breakthrough on the `if (volume_count > 0)` lead (`c=3, ret 4, fr=0xd0`): writing
// `particle->lifetime = life;` after `vz = vz * inv - gravity;` in Arm 2 stops MSVC from tail-merging `vx*inv` and
// `vz*inv` while keeping `vy*inv` at the join (`828, mk 68 -> 64`; scalar `vx/vy/vz` + `g_509418 * v + vel` `811,
// al=164, mk=55`, also restoring `divss [ebp+0x18]`; + 2-site transform helper `791, al=138, mk=38`; store after full
// velocity update `777` at `3483 B, al=161, mk=62`; on clean `while` `806` at `3452 B, al=171, mk=73`, NOT kept: length
// off 3483 B and parts regress; on `822` `874, c=2`; store after mul without gravity inside `817`, mid-store `824`,
// `x,z,y` arms `820`, direct vel `818`, `/=` + gravity `820`, single-if `mass` `835`, `accel.k -= grav` inside `833`,
// vel-in-arms mid-store `840` still tail-merge). Retail's `0x385a3 test ebp, ebp; jle` before `cmp ebp, 4` is unique in
// retail outside `0x16dce0`'s explicit `else if (count > 1)`. Body unchanged.
// M3 lane GC r29 (20 compiled untried fast trials across 2 batches with 0x38390, 0x391f0 and 0x28580 all MATCH;
// control 822 at 3483/3483 B, +0x17, fr=0xd0, ins=864/856, al=869, mk=611, c=2, ret 8; body unchanged). Testing whether
// full retail particle-loop complexity or alternative volume loops keep `0x38390` out of line or emit `test ebp, ebp;
// jle` (`zt=1`) without a volume guard: on full retail particle body (`for j=start..`, two-arm post-gravity lifetime,
// `random_real_range_28580`, `/(0.2f*0.2f)` alpha, two-read max speed, `for/break` exclusion): plain `for`, outer-`i`
// `for`, unsigned `dword i` `for`, and a block-record `for` all 1012 (`3607 B, c=2, ret 8, zt=0`); pointer-range volume
// `for` 907 (`3575 B, c=2, ret 8, zt=0`; on HEAD 883 at `3451 B`, with `end` local 883); `while` with `i++` at top
// 1297 (`2989 B, c=3, ret 4, zt=0`, disables 4x unroll); clean `while` (with/without `real_bounds` helper) 884/884
// (`3440 B, c=3, ret 4, zt=0`); guarded `if (volume_count > 0)` control 807 (`3453 B, c=3, ret 4, zt=1`). On HEAD 822:
// `static inline` volume-gather helper 1630 (`2703 B, c=4`, stays out of line); `transform4x3f`,
// `point_offset_along_vector`, and `real_bounds` spawn 822 each (same length); `max_real` radius helper 871; `!wrapped`
// first 839 (`mk=576`); `if (function_12de70)` + plain `for (j = start; ...)` 849 (`c=2`; + `while` vol loop 964 at
// `c=3, ret 8, zt=0`); two-arm post-gravity lifetime 874 (`c=2`). Body unchanged.
// M3 lane GA r96 (19 compiled untried fast trials across 2 batches with 0x38390, 0x391f0 and 0x28580 MATCH unless noted;
// control 822 at 3483/3483 B, +0x17, fr=0xd0, c=2, ret 8; body unchanged): on HEAD 822: `radius` from `extent` fields
// 821 (3468 B, -1 under keep bar), `radius` if-chain 871, typed `s_38450_state` struct 822 (same code), sibling
// `0x391f0`-style `bool result = true; bool geometry_ready = function_12de70(...); if (geometry_ready)` and bare
// `if (function_12de70(...))` block 840 each (3496 B, `c=2`; + `long divisor` + `for j=start` + `for/break` 849 `c=2`),
// `for (i = 0; i != volume_count; ++i)` 1281 (`fr=0xd4`), `camera` copy + direct `g_4e0348` volumes 853,
// `vector3d_from_points3d` + direct `g_4e0348` volumes 861, `if (!inside && nearby_count > 0)` around `while` scan 859
// (`c=2`), asymmetric `inv*vz`/`vz*inv` lifetime arms and `vector3f accel` per-arm `/=` (gravity outside) 854 each
// (`c=2`). Clean `while` volume loop combos: + `bool geometry_ready` 973 (`fr=0xcc, c=3, ret 8, zt=0`), + `for j` +
// `for/break` + two-read max speed 919 (`3349 B, fr=0xd0, c=3, ret 4, zt=0`), typed `s_38450_state` + `while` +
// `for/break` + two-read max speed 975 (`3321 B, fr=0xd0, c=3, ret 4, zt=0`). Equivalent `0x38390` spellings: `planes +
// i` and `while (i < volume->count)` keep `0x38390` MATCH and stay 822 (`c=2`); single-expression `distance` and
// `radius_sq` local break `0x38390` while leaving `0x38450` 822 (`c=2`). Body unchanged at 822.
// M3 lane GC r33 (34 compiled untried fast trials across 4 batches with 0x38390, 0x391f0 and 0x28580 all MATCH;
// control 822 at 3483/3483 B, +0x17, fr=0xd0, c=2, ret 8; body unchanged). On the `if (volume_count > 0)` match-pursuit
// lead (`c=3, ret 4, fr=0xd0, zt=1`, held as a patch; match-only because of the repeated guard and one-caller helpers):
// combining GC r26's post-gravity `particle->lifetime = life;` with raw `g_48568c[13]` scale guard + `m1->` rows, direct
// `point3f local`, `*= scale` clamp (no `normalize3d.h`), and `real r` spawn velocities reaches `804` (`3453 B, +0xbe,
// al=95, mk=44`, 0 masked diffs across the first 68 insns, `R[498..600]`, and the last 250 insns `R[605..855]`; with
// `px/py/pz` copy `810`, `al=181, mk=70`; `vy` after join `824`; `vector3f accel` scale `810`; full velocity in arms
// `802..808`; `structure` before `radius` `810`; raw T1+T2 `809`; `vector3f_scale`+`vector3f_add` `790`; mid-store `x,z,y`
// `829`); moving `vz -= gravity` outside `if/else` with `particle->lifetime = life;` after `vz * inv`, after `vx/vy/vz`,
// or with Arm-2 `/=` all tail-merge again (`797`, `3435 B, al=94..106, mk=48..49`), proving MSVC hoists the lifetime store
// past register-only `mulss` unless a memory read (`*(real *)(definition + 0x9c)`) sits ahead of it. On clean guard-free
// `while` (`c=3, ret 4, fr=0xd0, zt=0`, `0x36b50 242 -> 249`): with helper/one-use combos `753..799` (`3450..3468 B, +0x9,
// al=223..300, mk=97..124`); spotless (no one-caller helpers, no one-use locals, consistent transforms): plain jitter
// `873..909` (`mk=130..238`), `varied = particle->jitter_*; varied += ...;` + post-gravity store `792` (`raw12`, `3466 B,
// al=281, mk=117`) / `802` (`m01`, `3451 B`), single-if lifetime `809` (`3434 B, al=270, mk=133`) -- NOT kept (length off
// retail's 3483 B, early `push edi` regresses entry `+0x17 -> +0x9`, `0x36b50` rises `242 -> 249`, and post-gravity store
// is non-retail). `__forceinline` volume gather helper keeps `0x38390` out of line without a guard (`785`, `3450 B, +0x26,
// c=3, ret 4, zt=0, mk=120`), still lacking `test ebp, ebp; jle`. HEAD-based clamp/bounds combos stay `842..881` (`c=2,
// fr=0xd4`). Body unchanged at 822.
// M3 lane GC r35 (14 compiled untried fast trials with 0x38390, 0x391f0 and 0x28580 all MATCH throughout; control 822 at
// 3483/3483 B, +0x17, fr=0xd0, c=2, ret 8, 0x36b50 242; body unchanged). Binary scan of all 11,159 matched game functions
// confirms 0 of 12 matched 4x-unrolled loops emit `test r, r; jle` before `cmp r, 4`. On HEAD: pre-radius typed volume
// block `for` `856` (`c=2, zt=0`) and `while` `998` (`fr=0xcc, c=3, ret 8, zt=0`); `if (volume_count > 0) do ... while`
// `1472` (`2863 B`, disables 4x unroll); `point3f const *cam` + direct `g_4e0348` `for` `882` (`c=2, zt=0`); both-arm
// `/= particle->lifetime` (scalar or `vector3f accel`) `893`/`893` (`3531 B, c=2`). On the `if (volume_count > 0)` lead
// (`c=3, ret 4, fr=0xd0, 0x36b50 249`, without one-caller helpers): both-arm `/= particle->lifetime`, Arm-1 `/=` vs Arm-2
// `1/life`, `vector3f accel` mixed `/=`, mid-store `particle->lifetime = life` between `vx` and `vy/vz`, and direct
// `particle->lifetime = ...; inv = 1/particle->lifetime` all collapse to identical tail-merged `828` (`3433 B, zt=1`,
// proving MSVC hoists `fstp [ebp+0x18]` past register-only `vx * inv` whenever `vz -= gravity` sits outside `if/else`);
// post-gravity lead + `real delta` local `814` (`3449 B, zt=1, mk=108`), + `vector3f scaled` + `vector3f_add` `797`
// (`3465 B, zt=1, mk=123`), + pre-radius `volume_count` + grouped T1/T2 `713` (`3465 B, zt=0`, spills `volume_count` to
// `[esp+8]` and reloads `g_4e0348` into `eax` at both preheaders). Body unchanged at 822.
// M3 lane GC r38 (21 compiled untried fast trials across 2 batches with 0x38390, 0x391f0, 0x28580 and 0x12de70 all MATCH
// throughout; control 822 at 3483/3483 B, +0x17, fr=0xd0, c=2, ret 8, 0x36b50 242; body unchanged): on HEAD (`c=2, ret 8`),
// `PIN` macro `822` (same code), `vector3f_scale` (+ `vector3f_add_scaled` or direct velocity) `827`/`827` (`3483 B`),
// `random_real_28580`/`random_real_range_28580` `887` (`+ for j=start + PIN 864`), direct `g_4e0348` in `for` header `894`
// (`1064` on full retail body with or without `particle_direction_squared_2b`, still `c=2`). On `if (volume_count > 0)`
// (`c=3, ret 4, zt=1, fr=0xd0, 0x36b50 249`): `x, z-grav, y` in both arms `771` (`3497 B`; re-read lifetime `803`; full
// velocity `799`; Arm-2 `/=` `781`; `store-after-div` `781`; `vector3f_scale`+`/=` `773`; `vector3f_scale` both `788` at
// `3483 B`; ternary `inv` `789`; ternary `mass` `789` at `3483 B`; diag `vx/vz` in arms with `vy` in join `744` at `3484 B`)
// -- every one still tail-merges `vx*inv` and `vz*inv` into the join unless `particle->lifetime = life` follows `vz -=
// gravity` (`832`). On clean guard-free `while` (`c=3, ret 4, zt=0, 0x36b50 249`): `x, z-grav, y` `838` (`3483 B`),
// `vector3f_scale` both `776` (`3466 B, +0x9`, NOT kept: off length, `+0x9` entry and `0x36b50 249`). Body unchanged at 822.
// M3 lane GA r104 (33 compiled untried fast trials across 3 batches + full-check confirmation with 12630 matched,
// 0 lost, 0x38390/0x391f0/0x28580/0x12de70/0x142570/0xc2d00 and flippers 0x1c4590/0x24cf66/0x214ac0/0x214b80 all MATCH,
// 0x2fd90 122, 0x185be0 2; control 822 at 3483/3483 B, +0x17, fr=0xd0, c=2, ret 8, 0x36b50 242): HELD 822 -> 691 (-131,
// 3449/3483 B, +0x26, exact fr=0xd0, exact 856/856 insns, ret 4, c=3, al=331, mk=268, 0x36b50 249): file-scope
// `s_38450_vol_block`/`s_38450_bsp` + guard-free `while (i < block->count)` + `nearby_count` next to `nearby[32]`
// (clearing early `push edi`), `if (function_12de70(...))`, `for (j = start; j < start + count; ++j)`,
// `random_real_range_28580`/`random_real_28580`/`PIN`, `vector3f accel` scaled by shared `inv` (direct `inv *` without
// `#include "normalize3d.h"`, which triggers a 2-pt LTCG flip on `0xc2d00`) + `vector3f_add_scaled`,
// `point_offset_along_vector`, `!wrapped` alpha `/(0.2f*0.2f)`, and `for/break` exclusion (`fade`-before-`camera` 688,
// kept HEAD `camera`-first 691). Other untried trials: cross-TU `transform4x3f_apply_point` (0x142570) stays out of line
// (`1171` both / `1012` T1 / `1152` combo on HEAD, `1209` on `while`, `1138` on `ifvol`); `matrix_transform_vector` on
// HEAD `878`; on `if (volume_count > 0)` lead (`c=3, ret 4`), asymmetric Arm-1 `inv*vz`/Arm-2 `vz*inv` (`x,y,z` 799,
// `x,z,y` 801), Arm-2 post-mul `801`, Arm-2 `/= life` (`x,z,y`, gravity outside) `801`, `mass` local `801`, `vector3f
// accel` + `vector3f_scale` / `/=` + `vector3f_add_scaled` `786`/`786` (`3483 B`), and full velocity in both arms `798`
// (`+0xbe`) all still tail-merge `vx`/`vz`; clean `s_38450_vol_block` `for` `987` (`c=2`), `while` early `nearby_count`
// `800` (`+0x9`; + `vector3f_scale` clamp `800`, + `accel` `816`, + `remaining_count` `897`); clean direct-`g_4e0348`
// `for` / outer-`i` `for` `1050`/`1050` (`c=2`); clean late-`nearby_count` `while` variants: split arms `784` (`al=399`),
// scalar shared `inv` block/raw `774`/`821` (+ `vector3f_scale` clamp `774`), single-if `807`, `accel` raw `792` (`3483
// B`), flat `s_38450_bsp` with/without `normalize3d.h` `885`/`885`; HEAD `vector3f_scale` clamp +
// `point_offset_along_vector` `822` (same code), HEAD `accel` `vector3f_scale` + `vector3f_add_scaled` `827`.
// HELD by machine 3 (GA r104 review): the 691 bundle mixes real forms (existing helpers) with match-only ones (the
// while loop, moved declarations, the early return turned into a block) and a partial struct over the structure block;
// saved as a lead, body back at 822.
// M3 lane GC r42 (21 compiled untried fast trials across 2 batches; control 822 at 3483/3483 B, +0x17, fr=0xd0, c=2,
// ret 8; 4/4 matched peers 0x38390/0x391f0/0x28580/0x12de70 MATCH every run): on clean HEAD (c=2, ret 8): volume loop
// `continue`, `transform4x3f const *m0, *m1`, and `real progress = remaining / ...` all tie `822` (same code; `m0/m1`
// identical 3483 B); `extent.field_14` for `exclusion` `827` (3483 B); `short k` scan `836` (3491 B); single-expr
// ternary `fade` `837` (3483 B, `+0x8`); inactive-first + `continue` `840` (3483 B); `if/else` `for/break` exclusion
// (`>` kept) `840` (3491 B); `vector3d_from_points3d` + `length_sq3f` `<` volume & exclusion `859` (3499 B); clean
// retail combo (`long divisor` + `<` vol + `for j=start` + `if/else for/break` exclusion) `865` (3491 B, `al=758,
// mk=317`, still `c=2, ret 8`); stepped `volume` ptr in body `886` (3435 B); direct `records->particles[j]` in live
// arm `1001` (3622 B); `short i` volume loop `1268` (3066 B, `fr=0xd4`). Diagnostic on `if (volume_count > 0)` lead
// (`c=3, ret 4, fr=0xd0, 3449 B`): base `inv*` (`x,y,z`), both `/=` (`x,y,z`), and `particle->lifetime = life` after
// multiplies (`x,y,z`) all emit identical tail-merged `814` (`al=377, mk=101`, 6 `divss`); Arm-1 `/=` vs Arm-2 `inv*`,
// Arm-1 `inv*` vs Arm-2 `/=`, both `/=`, `inv` before store + `vz * inv`, and `particle->lifetime = life` after
// multiplies (all `x,z,y`) all collapse to identical tail-merged `811` (`al=413, mk=106`, 6 `divss`), proving MSVC
// tail-merges all three scales regardless of `/=` vs `inv*` or store placement. Body unchanged at 822.
// M3 lane 5 r308 (reduced-image screen with 0x38390, 0x391f0, 0x28580 and 0x12de70, MATCH each run; control 822 at
// 3483/3483 B, +0x17). Bottom-tested loops and one-caller helpers, none listed above: the volume loop as `if
// (volume_count > 0) { long i = 0; do { ... } while (++i < volume_count); }` 1468 (2865 B, +0x2: retail's zero-trip
// test appears, but the loop is no longer unrolled by four, which retail's is); that with the volume list read from
// the global at each pass and no `structure` or `volumes` local 1472 (2863 B); the exclusion scan as `if (!inside &&
// nearby_count > 0) { long k = 0; do { if (function_38390(...)) { inside = true; break; } } while (++k <
// nearby_count); }` 838 (3500 B, the call still expands); both do-while loops 1419 (2879 B, +0x26), with the list read
// from the global 1436 (2863 B); the exclusion scan in a file-local inline helper returning bool (a for loop with an
// early `return true`) 841 (3483 B, same length, the call expands inside it); the volume collection in a file-local
// inline helper returning the count 1633 (2703 B, +0x2); both helpers 1668 (2666 B). A do-while spelling costs the
// four-way unrolling, so retail's zero-trip test over an unrolled loop is a top-tested loop under a guard, as the
// volume-count leads above have it. Body unchanged.
// M3 lane 13 r215 (reduced-image screens with 0x38390, 0x391f0, 0x28580 and 0x12de70, MATCH each run; control 822 at
// 3483/3483 B, +0x17; body unchanged). Two readings of retail's bytes. Its exclusion scan is one if/else: the
// exclusion test's hit and the scan's hit share the store that sets the flag (0x38ef2; the scan's hit reaches it
// through the reload at 0x38eeb), and the scan is a counted loop with the index in a frame cell around the 0x38390
// call. Its volume loop reads the count through the structure global ahead of the radius select, tests it for zero
// (`test ebp, ebp; jle`), and reads the global again for the volume list inside that test, so the list is not a local
// read beside the count. Forms: the hit written as `if (...) inside = true;` with the scan as a for with a break under
// `if (!inside)` 840 (3491 B, re-measure of the recorded form); the flag assigned from the compare with that for scan
// 827 (3491 B); the volume list read from the global in the loop body with the count in a local 856 (3499 B, first
// difference +0x9: the unrolled loop then steps retail's two cursors, `lea edx, [ecx + 8]; add ecx, 0x20`, but there
// is still no zero test and the global is read once); the count read from the global in the loop test as well 856
// (3499 B, the volume loop is the same code); the list form with the first scan form 864 (3507 B), with the second
// 864, the global-count form with the first scan form 865. 0x38390 expands in every one and the state stays a stack
// argument. Not kept: all are above 822.
// M3 lane GA r118 (22 compiled untried fast trials across 2 batches with 0x38390, 0x391f0, 0x28580 and 0x12de70 all
// MATCH unless noted, 0x36b50 242 on HEAD / 249 on ret-4 leads; control 822 at 3483/3483 B, +0x17, fr=0xd0, c=2,
// ret 8; body unchanged): on HEAD (c=2, ret 8): equivalent `0x38390` spellings -- swapped parameter order (`volume,
// point`) keeps `0x38390` MATCH and ties 822 (`c=2`), `vector3d_from_points3d`+`real radius` (`0x38390` 2) 822 (`c=2`),
// hoisted `count`/`planes` (`0x38390` 23) 855 (`c=2`), and value-copied `plane3f plane` (`0x38390` 105) stops inlining
// (`c=3`, 993 at 3318 B, `fr=0xcc, ret 8, zt=0`); clean HEAD forms (`structure` before `radius` + direct `g_4e0348`
// volumes 871, `vector3f_scale`+`vector3f_add`+`point_offset_along_vector` 827, `vector3d_from_points3d`+`length_sq3f`
// direct-global `for` 877, spawn `r * (hi - lo) + lo` 842 at `fr=0xd4`, `extent` radius + `point3f local` T1 + `m1->`
// T2 854 at `856/856`) all stay `c=2, ret 8`. On the `if (volume_count > 0)` match-pursuit lead (`c=3, ret 4, fr=0xd0,
// zt=1`, match-only): pre-radius `structure` + direct `g_4e0348` volumes 806 (`3453 B, +0x26, 853/856`, same without
// `volume_count` local and with `0x142570` `scale*x`/rows, matching all 4 unrolled volume iterations reg-for-reg);
// dropping `structure` + `g_509418 * v + velocity` + `point3f local` T1 + `m1->` T2 + spawn `r * (hi - lo) + lo`
// (`random_real_28580()`, eliminating spawn `fxch`/`fstp st(0)` and matching `R[403..434]` verbatim) 828 (`3439 B,
// al=226, mk=92`, `extent` radius 900); lifetime split: separate `vector3f force`/`accel` 830, inline-normalize-style
// `k = force.k * inv` (both arms or Arm 2 only, with `vector3f_scale`+`vector3f_add` inside both arms) 822 (`al=184,
// mk=111`), and `x,z,y` without duplicated velocity update 841..842 all still tail-merge `vx`/`vz`; duplicating the full
// velocity update with `x,z-grav,y` in Arm 2 stops tail-merging (`825`, `3517 B`, `867/856`). Body unchanged at 822.
// M3 lane GB r116 (16 compiled untried fast source trials + 1 inline-depth diag across 2 batches with 0x38390,
// 0x391f0, 0x28580 and 0x12de70 MATCH throughout, 0x36b50 242 on ret-8 / 249 on ret-4, 0 caveats; control 822 at
// 3483/3483 B, +0x17, fr=0xd0, c=2, ret 8; body unchanged): moving `function_38390` below `function_38450` in this file
// ties `822` (`c=2`, same code, `0x38390` MATCH); `_mm_store_ss`/`_mm_rsqrt_ss` realigns the frame (`896`, `3517 B`;
// + `if/else` inverse lifetime `915`), confirming inline asm `rsqrtss` for `particle_inverse_sqrt`; clean `if/else`
// single-`inverse` lifetime (`random_real_range_28580(0.1f, 0.8f)` `fst`/`divss`/`fstp`) `873` (`3515 B`), asymmetric
// per-arm `inv_a`/`inv_b` `848` each (`3499 B`, still tail-merges `vx`/`vz`); `for (j = start; j < start + count; ++j)`
// alone `831` (`3483 B`), + single `if/else` exclusion `for/break` `845` (`3491 B, al=920, mk=595`); single `if/else`
// exclusion `for/break` alone `841` (`3491 B, al=923`, same with `vector3d_from_points3d`+`length_sq3f` `841`, or
// `else if (nearby_count > 0)` `841`); `for (k < nearby_count && !inside)` `840` (`3501 B`); clean bundle of all real
// retail forms (`PIN` divisor, `for (j = start)`, `random_real_range_28580`/`random_real_28580`/`PIN`,
// `point_offset_along_vector`, `/(0.2f*0.2f)`, single `if/else` exclusion) `897` (`3527 B, al=919, mk=577`, same with
// `function_38390` moved below; + asymmetric lifetime `909` at `mk=557`), all keeping `0x38390` inlined (`c=2, ret 8`).
// Adding `nearby_count > 0` to `if (!inside)` around `for/break` stops `0x38390` inlining without touching the volume
// loop (`975` at `3321 B, fr=0xd0, ret 4, c=3, al=755, mk=547, 0x36b50 249`; match-only repeated guard). Diagnostic
// `#pragma inline_depth(1)` around the function ties `822` (`c=2`). Body unchanged at 822.
// M3 lane GC r54 (20 compiled untried fast trials across 2 batches with 0x38390, 0x391f0, 0x28580, 0x12de70 and
// 0x259d0 MATCH throughout, 0x36b50 242 on ret-8 / 249 on ret-4, 0 caveats; control 822 at 3483/3483 B, +0x17,
// fr=0xd0, c=2, ret 8; body unchanged): on HEAD (`c=2, ret 8`): cross-TU `function_259d0`+`function_x82e52f` 886
// (`3519 B, mk=393`), `function_x82e52f` alone 875 (`3511 B`), `function_259d0` for spawn velocities too 904 (`3531 B`);
// inline `1.0f / particle->lifetime` per component and single-if `/=` both tie 822 (`3483 B`); `real mass` local +
// `/=` 850 and flipped `if (particle->lifetime <= 0.0001f)` 850 (`3499 B`); `reciprocal_normalize.h`
// (`particle_direction_squared_2b`+`inverse_sqrt_2b96`+`scale_particle_vector_2b`) 827 (`3483 B, 858/856`, +
// `scale_particle_vector_2b` lifetime 834, + outer `k` & `bool hit` 833); outer `k` & `bool hit` alone 827 (`3491 B`).
// On `if (volume_count > 0)` lead (`zt=1`): with `if/else` exclusion `0x38390` still inlines (`c=2, fr=0xd8`, inline
// `1.0f /` 1012, flipped `<=` 1015, single `/=` 963, `double life` 998, `function_259d0` 1012); with `if (!inside)`
// (`c=3, ret 4, fr=0xd0`) `reciprocal_normalize.h` + `scale_particle_vector_2b` (both arms or asymmetric) 814 (`3423 B,
// mk=152`, + `function_259d0` 815), `vector3f *` pointer alias around mid-arm lifetime store 830 (`3407 B`, still
// hoists store and tail-merges `vx`/`vz`). Body unchanged at 822.
// M3 lane 12 r247 (reduced-image screens with 0x38390 MATCH; control 822 at 3483/3483 B, +0x17; body unchanged):
// the state parameter as `void *` with a `byte *` local cast from it, as the matched draw function 0x391f0 takes it,
// 822 (same code); the parameters as (remaining, state, definition), the order retail's caller setup implies (EBX
// set before XMM0), with the declaration and the one call changed together, 822 (same code), as (definition, state,
// remaining) 821; the exclusion hit and the search loop as one if/else (`exclusion > 0 && within` sets the flag, the
// search in the else arm, the three deltas computed ahead) 822 (same code); the maximum speed read ahead of the
// magnitude 822 (same code); the search as `for (k = 0; !inside && k < nearby_count; ++k) inside = 0x38390(...)`
// 844 (3470 B). Retail's call to 0x38390 passes the point in ESI and the volume in ECX; its vertex stays in ESI for
// that call. All five keep 0x38390 expanded and the state on the stack.
// M3 lane 16 r255 (fast screen with 0x38390, 0x391f0, 0x28580 and 0x12de70, all MATCH; control 822 at 3483 B; still
// expands 0x38390, the inliner calibration the notes above record): the admission count declared at the top beside
// the volume count 848 (+0x9); the nearby-volume array declared at the top 822; the nearby append as a store and a
// separate increment 822; the player count clamped by two ifs 822 (the three 822s the same code); the exclusion radius
// read from the state at each use with no local 849 (3499 B). Body unchanged.
// M3 lane 12 r249 (fast screen with 0x38390, 0x391f0, 0x28580 and 0x12de70, all MATCH; control 822 at 3483 B): the
// player count as a `long` local 817 (not kept: under the bar, and retail keeps it a short, `cmp ax, 1` and `movsx ecx,
// ax` ahead of the divide); the gather's volume centre through a named point pointer 821; the exclusion deltas from a
// named vertex position pointer 822; the three jitter draws in their own named locals 822; the alpha test as
// `distance < 0.04f` 822 (the last three the same code). The 0x38390 call still expands in every form. Body unchanged.
// M3 lane 8 r302 (reduced-image screen with 0x38390, 0x391f0 and 0x2fd90; control 822 at 3483 B; 0x38390 still
// expanded in every form). Retail's only calls here are 0x12de70, the float-to-integer helper and 0x38390, and its
// jitter draws keep the doubling as `fadd st0, st0` on float constants. Forms: the velocity clamp's scale as one
// product (`particle_inverse_sqrt(magnitude) * maximum`) 822; `active` declared at the top beside the nearby count 848;
// the lifetime scaling as `vx *= inverse` (three) 822; the gather reading each volume through a named element pointer
// used four times 821; the drift read from the definition at each of its three draws 832. Body unchanged.
// M3 lane 8 r303 (reduced-image screen with 0x38390, 0x391f0, 0x28580 and 0x12de70, MATCH each run; control 822 at
// 3483 B, +0x17; 0x38390 still expanded in every form, the inliner calibration recorded above). Forms: the partition
// start as `count * g_485600` 822 (same code); `inside` declared at the top of the live arm 822 (same code); the
// particle pointer formed ahead of the vertex pointer 827; the age test as `!(particle->age < 0.0f)` 827; the tick
// delta read into its local ahead of the age test (inside the loop) 846 (3499 B, +0x2). Body unchanged.
// M3 lane 3 r376 (fast screen with 0x38390, 0x391f0, 0x28580 and 0x12de70, MATCH each run; control 822 at 3483 B,
// 0x38390 still expanded in every form). Forms: the culling radius from the extent copy's three fields 821 (3468 B);
// the gather's deltas from the camera copy 838; the exclusion deltas from the camera copy 823; the fade's ratio in a
// local 822; the clamp test with the small-magnitude compare first 822. Body unchanged.
// M3 lane 8 r305 (H2M_FAST with 0x38390, 0x391f0, 0x28580 and 0x12de70 MATCH, 0x36b50 242, each run; control 822
// at 3483 B). Retail calls 0x38390 (184 B) and still measures 3483 B, so its other code is about 160 B longer than
// ours. Forms: the extent read through a const pointer to the state's fields 868 (3469 B); each jitter row's draw
// named as a real offset ahead of the add, all three rows, 820 (-2); the culling radius's inner maximum named 871
// (3467 B); the exclusion distance named ahead of its compare 822 (same code); the spawn positions from the camera
// global with no camera copy 877 (3457 B). Body unchanged.
// M3 lane 16 r264 (H2M_FAST with 0x38390, 0x391f0, 0x28580 and 0x12de70, MATCH each run; control 822 at 3483 B,
// aligned 741): the three jitter rows through a file-local helper taking the drift and the three fields' addresses
// (z, x, y) 826 (aligned 739); through a value helper called once per field 858 (3499 B); the exclusion hit and the
// scan as one if/else (deltas computed ahead, the scan a for loop that sets the flag and breaks on a hit) 840 (3491
// B); that with the three-address helper 835 (3483 B); the nearby count declared beside the array, after the radius,
// 855. The 0x38390 call expands in every form (`ret 8`, the state on the stack). Body unchanged.
// Compare each axis loop on the original and on a while loop collecting volumes, a for loop
// breaking at the first hit, two speed-limit reads, zero-based partition and float draws.
// Initial velocity 822/956, speed clamp 822/956,
// scale acceleration 823/885, add to velocity 854/887, both 823/887, reciprocal inside
// the loop 854/887, inverse transform 822/948, all velocity loops 823/887. The gather with
// spawn, clamp or transform keeps EBX and the 0x38390 call but is 142 bytes short and raises
// 0x36b50 to 249. Acceleration loops restore the extra stack argument and expand the call.
// M3 lane 5 r321 (fast screen with 0x38390, 0x391f0, 0x27aa0 and 0x22bbca MATCH, 0x36b50 242 each run; control 822).
// Retail's 0x38390 has this function as its only caller and still calls it. Forms: the scan under `if (!inside &&
// volume_count > 0)` (implied by the scan's own count) 879 (3499 B, frame 0xd4; 0x38390 still expands, unlike the
// nearby-count guard above); the exclusion distance computed ahead of one `if (exclusion > 0.0f && ...) inside = true;
// else` with the scan as a `for` that sets the flag and breaks 840 (3491 B); the spawn arm's lifetime and size draws
// through random_real_range_28580 847 (3491 B); `inside` initialised from the whole exclusion test 822; the scan
// index declared at the top of the particle loop 822. Body unchanged.
// M3 lane 3 r382 (fast screen with 0x38390, 0x391f0, 0x28580 and 0x12de70, MATCH each run; control 822 at 3483 B).
// Retail's draws run on float constants: the jitter is loaded on the x87 stack ahead of the draw, the fraction is
// multiplied by the float 1/65535 and doubled by `fadd st0, st0` (no fold), and the new lifetime is `r * 0.7f + 0.1f`
// with 0.7f exact. The file's random_real_range_28580 (its result named inside) keeps the doubling unfolded. Forms: the
// three jitter draws through random_real_range_28580(-1, 1) 824 (row arithmetic retail's, jitter loaded late); as
// `random_real_28580() * 2.0f - 1.0f` 822 (still folded); the jitter read into `varied` first, then `+=` the draw 856
// (3499 B, rows exact); a three-call inline taking the jitter by value 856 (same code); that with every other draw
// through the two float helpers 892 (3535 B); the same with the jitter rows of the first form 887 (3519 B). On the
// `while` gather (0x38390 a call): alone 986 (3316 B, `ret 8`); with every draw through the float helpers 926 (3354 B,
// `ret 8`); + the nearby scan as for/break + the speed limit read from the state at each use 941 (3357 B, state in
// EBX, `ret 4`, frame 0xd0; without the float draws 975); + the players clamp as a `long divisor` 924; + the particle
// loop `for (j = start; j < start + count; ++j)` 874 (3389 B); + a two-arm lifetime (`inverse` in each arm, the new
// life through random_real_range_28580(0.1f, 0.8f), divided, then stored) 865 (3405 B); with `random_real_28580() *
// 0.7f + 0.1f` 871 (0.7 folded into the 1/65535); the new life stored ahead of the divide 861 (3405 B); stored to the
// particle and divided from it 861; + the alpha as `distance / (0.2f * 0.2f) * fade * 256.0f` 861 (still folded); as a
// named `alpha` 846 (3421 B); as a named ratio (`ratio * fade * 256.0f`, retail's fld/fmul order) 846; + the alpha arm
// first under `if (!wrapped)` 846 (arms swapped: match-only). Left on that form: the gather's two cursors and its
// `test ebp, ebp; jle`, the lifetime arms' duplicated `vx * inverse` / `vz * inverse`, the extent copy's cell order.
// Held as a patch. Body unchanged.
// M3 lane GC r57 (22 compiled untried fast trials across 2 batches with 0x38390, 0x391f0, 0x28580 and 0x12de70 MATCH
// unless noted, 0x36b50 242 on ret-8 / 249 on ret-4, 0 caveats; control 822 at 3483/3483 B, +0x17, fr=0xd0, c=2, ret
// 8; body unchanged): making `function_38390` `PRIVATE` (`0x38390` MATCH) and adding a const extent pointer beside the
// extent copy both tie `822` (`c=2`); flipping `0x38390`'s radius compare with a plane reference `822` (`0x38390` 18,
// `c=2`); wrapping `0x38390`'s plane loop in `if (volume->count > 0)` `855` (`0x38390` 40, `c=2`); on HEAD (`c=2`): a
// file-local three-pointer float jitter helper using `random_real_range_28580` `1128` as plain `inline` (outlines,
// `3207 B, c=3`), `857` as `__forceinline` (`3499 B`), and `867` with preloaded current values (`3515 B, mk=353`); a
// file-local bounds-pointer spawn helper `842` (`3498 B, fr=0xd4`); clean guard-free retail bundle with the three-
// pointer jitter helper `960` (plain `inline`, outlines) and `982` (`__forceinline`, `3628 B, fr=0xd8, c=2`). On the
// `if (volume_count > 0)` match-pursuit lead (`c=3, ret 4, fr=0xd0, zt=1`, match-only): plain `inline` three-pointer
// jitter `1104` (`3150 B, c=4`); `__forceinline` three-pointer jitter `810` (`3449 B, +0xbe, al=368, mk=71`; +
// asymmetric `x,z,y` lifetime `805` at `mk=80`; + plain `inline` scale helper or velocity update in arms `826`/`826` at
// `3433 B`); adding preloaded jitter, a bounds-pointer helper, `scale *= max` clamp, and pre-radius `structure` `808`
// (`3451 B, +0xbe, al=270, mk=46`; identical with inline preloaded jitter, forward-first T1, or direct `g_4e0348`);
// 3-iteration `accel.n[axis]` loop re-inlines `0x38390` (`930`, `3643 B, c=2, ret 8`); post-gravity / post-velocity
// `particle->lifetime = life` on the fixed base `790` (`3467 B, 853/856, mk=54`) / `804` (`3453 B, mk=59`). Still
// BLOCKED-BY `0x38390` inlining and lifetime-arm tail-merging. Body unchanged at 822.
// M3 lane 1 r242 (H2M_FAST with 0x38390, 0x391f0, 0x28580 and 0x12de70, MATCH each run; control 822 at 3483 B,
// +0x17; 0x38390 still expanded in every form). Forms: the player count read through a file inline getter at each of
// the clamp's three uses 822 (aligned 730 against 741: only the inverse transform's rows move); the gather's deltas
// declared z, y, x 830; the exclusion radius read ahead of the `inside` clear 822 (same code); the exclusion deltas
// declared z, y, x 822 (retail's z-first schedule there, nothing else moves); the structure pointer read ahead of the
// culling radius 822. Body unchanged.
// M3 lane GC r61 (32 compiled untried fast trials + 1 repro across 3 batches with 0x38390, 0x391f0, 0x28580 and
// 0x12de70 MATCH throughout, 0x36b50 242 on ret-8 / 249 on ret-4 / 269 on __cdecl; control 822 at 3483/3483 B,
// +0x17, fr=0xd0, c=2, ret 8, al 741, mk 374; body unchanged): on HEAD: tag-block count reload and direct
// `g_4e0348` reload in `for` 872 each (`3499 B, c=2`), `nearby_count < 32` cap 883 (`3515 B, c=2`), `__cdecl`
// (with caller declaration) 824 (`ret`, `0x36b50` 269), `__fastcall` (with caller declaration) 822 (same code),
// direct `g_4e0348` reload + `for/break` exclusion 881 (`c=2`), `long divisor` + `<` volume/exclusion compares 843
// (`3483 B, al 668, mk 341, c=2`), and `while` reloading `g_4e0348` count 1015 (`3318 B, fr=0xcc, c=3, ret 8`:
// keeps `0x38390` out of line without an `if (volume_count > 0)` guard). On `while (i < volume_count)` with real
// retail forms (`long divisor`, `<` volume/exclusion compares, float random draws, direct speed limit,
// `point_offset_along_vector`, `for/break` exclusion, `!wrapped` alpha-first): clean zero-helper form 829
// (`3421 B, fr=0xd0, c=3, ret 4, al 252, mk 131`), with one-if lifetime 840 (`3405 B`), with file-local three-pointer
// jitter 822 (`al 242, mk 122`) or + bounds-pointer spawn 820 (`al 276, mk 161`), and with post-gravity lifetime
// store 804 (`3437 B, 851/856, al 243, mk 128`, match-only swapped arms/moved store, not kept). On the
// `if (volume_count > 0)` match-pursuit lead (`c=3, ret 4, fr=0xd0`): `z,y,x` base 877 (`3392 B`, same with
// tag-block count reload), + file-local `transform4x3f` helper 851 (`+0x52, al 357`), + `!wrapped` alpha-first 867
// (`mk 207`), + single `if/else` exclusion 979 (re-inlines `0x38390`, `c=2, fr=0xd8`), + post-gravity store 853;
// adding `long divisor` + `<` compares 868 (`al 329, mk 199`), + `!wrapped` 858 (`al 267, mk 160`, same with
// exclusion `<` at `al 257, mk 158` and `vector3f` force/accel scale helper), + `transform4x3f` helper 841
// (`3424 B, +0x52, al 242, mk 137`), + post-gravity store 825 (`3439 B, mk 150`), + inner `volumes` local 860;
// with `x,y,z` order + `point_offset_along_vector` + direct speed limit + `random_real_range_28580` spawn 845
// (`al 223, mk 120`, same with fwd-first T1; zero-helper jitter 840 `mk 118`; temp-`r` spawn velocities 845
// `al 217, mk 114`; post-gravity store 824 `mk 110`; wrapping the body in `if (function_12de70(...))` 833 at
// `3433 B, 849/856, al 219, mk 116`, recovering the second `ret 4` epilogue). Still blocked by lifetime-arm
// tail-merging and `0x38390` inlining on `for`. Body unchanged at 822.
// M3 lane 6 r318 (reduced-image screen with 0x38390/0x391f0/0x28580, all MATCH each run; control 822): a scan of the
// image finds one call to 0x38390 (at 0x38ec8) and no stored address, so retail keeps a one-caller function out of
// line. Forms: the nearby scan as `for (k ...) if (function_38390(...)) { inside = true; break; }` 827 (3491 B); the
// gather's hit stored and then counted in two statements 822 (same code); the gather through a named volume pointer
// (`&volumes[i]`, five uses) 821; that with the scan form above 826; a `point3f const *position` for the exclusion and
// the scan 822 (same code); the volume pointer with that position pointer 821, with the split store 821. Body
// unchanged.
// The state still arrives on the stack. With and without a separate sphere test, the nonnegative
// count gives 907/886, the list helper 892/877, the list copy 1286/1281. The test alone gives
// 875. The guarded sphere test gives 792 at 3531 bytes, still ret 8.
// On the guarded list with float draws, vector3f_assign for both branch results keeps all three
// products in each lifetime arm, 795 before or after the store. Retail shares only the y product.
// One inverse 875, return by value 836 either way, vector3f_scale 871. A component jitter helper
// stays out of line three times, 1136 to 1186. With real_point3d_set on the transform input,
// direct, in-place, scaled-add and live tick 824, vector3f_scale 859, step then vector3f_add 809,
// force fields 818, x and z per branch 822. A coordinate helper for the first, second or both
// transforms gives 795/824/795, field stores 824, axis loops 929, with vector3f_scale 858,
// force fields 815 and split products 818. NOT kept: order, repeated guard and one-caller helpers.
// The 792 and 795 forms are held as patches. The 795 with the coordinate helper keeps EBX and
// the call but is 64 bytes short and takes 0x36b50 from 242 to 249.
// M3 lane GB r128 (18 compiled untried fast trials across 2 batches with 0x38390, 0x391f0, 0x28580 and 0x12de70
// MATCH unless noted, 0x36b50 242 on ret-8 / 249 on ret-4, 0 caveats; control 822 at 3483/3483 B, +0x17, fr=0xd0,
// c=2, ret 8; body unchanged): making 0x38450 a `__thiscall` method on the state struct (untyped or typed, caller
// updated together) ties 822 on HEAD (`c=2, ret 8`), 893 on the `if (volume_count > 0)` bundle (`al=259, mk=198, c=3,
// ret 4`, same as `__stdcall` 893 at `al=257, mk=196`), and 967 without the volume guard (`c=2, ret 8`); making
// 0x38390 a `__thiscall` method regresses 0x38390 to 2 while tying 822 on HEAD (alone or with `__thiscall` 0x38450),
// 977 without the volume guard (`c=2, ret 8`), and 814 with `if (volume_count > 0)` (`c=3, ret 4`). On HEAD (`c=2`):
// `PIN` on an inline player-count getter 822, pre-gravity lifetime store inside `else` 848 (`al=813, mk=640`), a
// forced-inline four-argument jitter helper 857, and an inline structure getter 871. On `if (volume_count > 0)`
// (`c=3, ret 4, fr=0xd0`, match-only): mid-arm lifetime store and a vector-scale helper tie 893, a forced-inline
// point-transform helper 863 (`+0x52, al=257, mk=188`), and `transform4x3f const &` references with `short` player
// clamp, preloaded jitter, and bounds-pointer spawn 814 (`3451 B, +0x26, al=307, mk=229`; plain `inline`
// `random_real_range_28580` breaks 0x28580 at 193 and ties 814). Still blocked by `0x38390` inlining on `for` and
// lifetime-arm tail-merging. Body unchanged at 822.
// The definition still comes from ESP+0xd8 instead of +0xd4. Signed positive count before
// list access with i != count / unsigned index / inclusive last index / unsigned size
// 1280/845/868/845. On the separate volume call with float draws and vector3f_assign
// 1282/795/735/795. Lifetime from a sampler / conditional update / early return / field
// 871/854/871/880, returned reciprocal 875, sampled scale through vector3f_scale 854.
// Dividing the setter inputs by the field or a local 854 each, right multiplier on all
// or k only 795 each, force copy 799, per-input reciprocal 872. Gravity in the k argument
// before or after moving the lifetime store past the divide 778 each. Both divisions use
// XMM0 but each branch now subtracts gravity. Rotation by function_2477b1 on the first /
// second / both / both in place 821/819/846/1066, with the volume call 815/815/820/939.
// On the vertical argument form, gravity read once / subtracted after the setter 805/782,
// divided inputs / force fields 855/855, combined scale and gravity helper 870, gravity
// read once with left multiplier 805. Held 735 and 778 as patches. NOT kept: order, changed
// arms, one-caller helper and the repeated guard on 778. Both shorten the body and raise
// 0x36b50 from 242 to 249.
// M3 lane GD r69 (24 compiled untried fast trials across 2 batches with 0x38390, 0x391f0, 0x28580 and 0x12de70 MATCH
// except the `0x38390` compare probe, 0x36b50 242 throughout, 0 caveats; control 822 at 3483/3483 B, +0x17, fr=0xd0,
// c=2, ret 8; body unchanged): standalone on main (`c=2, ret 8`): `long end = start + count; for (long j = start; j <
// end; ++j)` 831 (3483 B); `vector3f_assign` acceleration + `vector3f_add_scaled` velocity 826 (3483 B); explicit
// `((r + r) - 1.0f)` via `random_real_28580()` emits retail's unfolded `fadd st(0), st(0)` at all 3 jitter draws 857
// (3499 B) and all 9 `[-1, 1]` draws 875 (3511 B, masked 421 -> 398); typed definition view +
// `point_offset_along_vector` 822 (3483 B, same code); asymmetric `x, z, y` lifetime arms (`inv * vz` vs `vz * inv`,
// `inv` before `particle->lifetime = life`) 848 (3499 B); `vector3f` force/accel split (`i, k, j` vs `vector3f_assign`)
// 895 (3531 B); `vector3d_from_points3d` + `length_sq3f` in both volume loop and exclusion 840 (3483 B); `point3f
// const *` camera pointer 847 (3499 B); `0x38390` inline-cost probes: `vector3d_from_points3d` inside `0x38390` keeps
// `0x38390` MATCH and ties 822 (`c=2`), swapped radius compare breaks `0x38390` while tying 822 (`c=2`). On the
// `if (volume_count > 0)` (`c=3, ret 8, fr=0xcc`) and guard-free `while (i < volume_count)` (`c=3, ret 8, fr=0xcc`)
// retail-shaped bases: `if (volume_count > 0)` base 854 (`nearby_count` beside `nearby[32]` 847); `vector3f_assign`
// symmetric/asymmetric lifetime arms 880/880 (873 late `nearby_count`), `x, z, y` asymmetric 845, Arm-1 `/` vs Arm-2
// `vector3f_assign` 873, and explicit `vy = inv * vy` at the join 874 all still tail-merge `vx * inv` and `vz * inv`;
// only splitting Arm 1 `accel.i/k/j` against Arm 2 `vector3f_assign` stops tail-merging without moving
// `particle->lifetime = life` after gravity (846 / 839 at exact 3483 B, keeping all three products in both arms);
// `(r + r) - 1.0f` on all 9 draws emits all 9 `fadd st(0), st(0)` at 890 (3435 B); guard-free `while` with asymmetric
// `vector3f_assign` / `x, z, y` 887 / 869. Body unchanged at 822.
// State still arrives on the stack when the volume call expands. Using vector3d_from_points3d
// and particle_direction_squared_2b for the gather / exclusion / both 827/822/827, the latter
// helper for wrapped distance / speed 847/822. All three distances 821, also with speed or
// point_offset_along_vector 821 each. Held as patches, one point at 3483 bytes.
// Jitter as vector3f / initialized by axis 822/822. Force by axis 826, vector3f_add of the
// base after field / setter / loop products 849/827/848. Integrating by vector3f_add_scaled
// after field products / both axis loops 849/826.
// Horizontal force by planar_scale with separate vertical gravity, direct velocity / through
// vector3f_assign and vector3f_add_scaled 827/823, same in place. With two lifetime arms all
// four 854, vertical multiplier on right 854, vertical first / gravity in arms 855/855.
// All share the products after the join, 3403 bytes with ret 4, caller 249.
// scale_vector_by_double on speed limit / inverse lifetime / both / lifetime and time step
// 840/892/877/903. With two lifetime arms, separate / in place / double reciprocal / time step
// 903/901/883/819. Held 819 as a patch, frame 0xe4 at 3487 bytes, caller 249. NOT kept:
// changed precision, repeated volume guard, order, swapped arms and one-caller range helper.
// M3 lane GC r70 (24 untried compiled fast trials across 2 batches with 0x38390, 0x391f0, 0x28580 and 0x12de70 all
// MATCH throughout, 0x36b50 242 on ret-8 / 249 on ret-4, 0 caveats; control 822 at 3483/3483 B, +0x17, fr=0xd0,
// ret 8; body unchanged): on HEAD without a volume guard, `0x38390` still inlines (`ret 8`) under `if
// (function_12de70(...))` wrapping (840, + nested exclusion & `for/break` 862), clean retail bundle (967 wrapped / 949
// early return), nested exclusion `if` (822, same code), two-arm `vector3f_scale` in-place or out-of-place (854/854),
// scale-left transforms (822, same code), and reloading `g_4e0348` volumes inside `for` (889, 3515 B, reloads at the
// tail loop as retail); switching to guard-free `while (i < volume_count)` with direct `g_4e0348` volumes keeps
// `0x38390` out of line (969 on HEAD at 3348 B, `fr=0xcc`; 912/916 on retail bundles at 3530 B, `fr=0xd4`). On the
// `if (volume_count > 0)` match-pursuit lead (`ret 4`, `0x36b50` 249): `vector3f_scale` (in-place or separate),
// assignment-in-divisor, and named `mass` all still tail-merge all three products (864 at 3417 B); `transform4x3f
// const &` with direct `px/py/pz` second transform 858 (3404 B; 879 with one-`if` float lifetime); ternary fade 881;
// reloading `g_4e0348` volumes with `vector3f_assign` lifetime arms (gravity after join or inside arms, with or without
// pre-radius `g_4e0348`) 884..895 (3545 B, `fr=0xd4`). Body unchanged at 822.
// M3 lane 1 r244 (fast screen with 0x38390, 0x391f0, 0x28580 and 0x12de70, MATCH each run; control 822 at 3483 B,
// 0x38390 still expanded in every form): the gather test written `x * x + y * y + z * z` 822; the gather radius sum
// written `radius + volumes[i].radius` 822; the player clamp as an if / else-if 822 (the three the same code); the
// gather deltas from the camera copy 838; the gather radius sum named ahead of the deltas 843. Body unchanged.
// M3 lane GB r137 (32 untried compiled fast trials + 1 repro across 3 batches with 0x38390, 0x391f0, 0x28580 and
// 0x12de70 all MATCH throughout, 0x36b50 242 on ret-8 / 249 on ret-4, 0 caveats; control 822 at 3483/3483 B, +0x17,
// fr=0xd0, c=2, ret 8; body unchanged): on clean HEAD without a repeated guard: direct `g_4e0348` reload inside `for`
// 856 (`c=2`), fade `duration`/`ratio` locals 827 (`3483 B`), sequential-`if` radius 871, `point3f local` wrap 847,
// `if/else if` jitter clamps 822 (same code), and guard-free `while (i < volume_count)` with cached `volumes` 986
// (`3316 B, fr=0xcc, c=3, ret 8`). Clean guard-free `while` + direct `g_4e0348` + plain `j < start + count` + existing
// float random helpers + `point_offset_along_vector` (no one-caller helpers or swapped arms): 942 (`fr=0xd0, c=3, ret
// 4`, `for/break` exclusion), 929 (wrapping body in `if (function_12de70(...))`), 912 (+ symmetric two-arm lifetime),
// 886 (+ `matrix_transform_vector` for transform 2, `3434 B, 851/856 insns`), and 930/942 with `while` exclusion
// (`fr=0xcc, ret 8`). Match-pursuit leads (NOT kept: repeated volume guard, one-caller helpers, swapped `!wrapped`, or
// one-use locals): `matrix_transform_vector` on transform 1/2/both 868/819/847 (`c=3, ret 4`); right-operand `fz * inv`
// in arm 2 ties 851 (still tail-merged); `if (function_12de70(...))` + float-range draws + scalar transform-2 locals
// 825 (`3438 B`, same with helper transform-2/transform-1 or vector-scale clamp), gravity in arms 814, arm-1 `i/k/j`
// vs arm-2 `vector3f_assign` 814, `accel.i/k` in arms + late `accel.j = inv * fy` 799 (`3467 B, 855/856 insns`; early
// return 821 inline / 811 scalar T2), arm-2 late lifetime store 825 / mid-arm store + late `vy` 814 (early return 822,
// `al=296, mk=105`), and guard-free `while` on the helper base 871 (`M06`) / 790 (`B2_10`, `3452 B, 854/856 insns`).
// Body unchanged at 822.
// M3 lane GD r78 (37 compiled untried fast trials across 4 batches with 0x38390, 0x391f0, 0x28580 and 0x12de70 all
// MATCH throughout, 0x36b50 242 on ret-8 / 249 on ret-4, 0 caveats; control 822 at 3483/3483 B, +0x17, fr=0xd0,
// c=2, ret 8; body unchanged): on clean HEAD (`c=2, ret 8`): typed state/definition/structure views, `transform4x3f`
// array view, `vector3f_scale` speed clamp + `point_offset_along_vector`, `vector3d_from_points3d` + `length_sq3f`
// exclusion, `length_sq3f` alpha distance, and `random_real_28580` spawn velocities all tie `822` (`3483 B`); `fade`
// `PIN` + sequential-max `radius` `834` (`3467 B`); `real_point3d_set` position step `872` (`3429 B`); two-cursor
// gather (`vol = *(s_sphere_plane_volume **)((byte *)g_4e0348 + 0x90) + i; point3f const *c = &vol->center;`) on HEAD
// `871` (`3499 B`) and with the full wrapped retail body without a volume guard `1029` (`3660 B, fr=0xd8, c=2, ret 8`,
// still expanding `0x38390`). On the `if (volume_count > 0)` match-pursuit lead (`c=3, ret 4, fr=0xd0`): `x, y, z`
// two-cursor gather (`vol` + `point3f const *c = &vol->center` with `<` compare) reproduces all 157 instructions of
// retail's unrolled two-cursor volume gather and tail loop instruction-for-instruction and register-for-register (`820`
// symmetric / `821` late `ay` / `831` post-gravity lifetime store at `mk=95`, `820` `vector3f_assign`, `853` / `820`
// with tick local, `865` early return); adding `fade`-before-`camera`, `if (function_12de70(...))`,
// `vector3f_add_scaled`, and a file-local two-site point-transform helper hits `760` at exact `3483/3483 B` (`+0x26,
// 858/856 insns, al=364, mk=69`; same with renamed limit; direct `point3f local` without the helper `828`, `mk=92`),
// matching prologue fade/setup (`24..71`), all 157 gather instructions, transform 2, and all 250 exclusion/scan/spawn
// instructions, leaving only the `extent`/`limit` frame slot swap, pre-radius structure load, lifetime tail-merge, and
// transform 1 row scheduling; `i, k, j` vs `k, i, j` lifetime arms (`813` scalar / vec / inline-divisor), `i, k, j` vs
// `vector3f_assign` (`806`, `mk=70`), and a by-value vector-scale helper (`1073`, `fr=0x118`) still tail-merge `vx`/`vz`
// when gravity sits outside `if/else`; `do-while` under the guard disables 4x unrolling (`1376`, `2959 B`); earlier
// tag-block gather variants scored `795..843`. Guard-free `while` on the same two-cursor gather reaches `824` (`3420 B`)
// and `770` with the helper bundle (`3484 B, +0x9, mk=78`, `0x36b50 249`). Held `760` and `770` as patches; NOT kept:
// match-only repeated volume guard / `while` loop, file-local transform helper, moved declarations, wrapped `0x12de70`
// block, swapped `!wrapped` arms, and post-gravity lifetime store. Body unchanged at 822.
// M3 lane GC r79 (30 untried compiled real fast trials + 1 repro across 3 batches with 0x38390, 0x391f0, 0x28580 and
// 0x12de70 all MATCH throughout, 0x36b50 242 on ret-8 / 249 on ret-4, 0 caveats; control 822 at 3483/3483 B, +0x17,
// fr=0xd0, c=2, ret 8; body unchanged): on clean HEAD (`c=2, ret 8`): moving `byte *structure = (byte *)g_4e0348;`
// ahead of `radius` ties 822 (`3483 B`, same code); exclusion using `camera` 823 (`3483 B`); existing float
// `random_real_28580`/`random_real_range_28580` across jitter, lifetime and spawn 862 (`3507 B`); asymmetric-`z` +
// late-`y` lifetime 853 (`3499 B`). On the `if (volume_count > 0)` two-cursor gather match-pursuit lead (`c=3, ret 4,
// fr=0xd0, 0x36b50 249`): dropping `&local` via direct retail Transform-1 rows (`up*z+left*y+fwd*x`, `left*y+fwd*x+
// up*z`, `left*y+fwd*x+up*z`) fixes the `+0x26` `extent`/`limit` frame slot swap all the way to `+0xbe` (`821` at
// `3437 B`, matching all 60 opening instructions verbatim; `830` with pre-radius structure + asymmetric-`z`/late-`y`,
// `882` on guard-free `while` at `+0x9`); `random_real_range_28580(-1.0f, 1.0f)` 810 (`3433 B`); explicit local
// `(r + r) - 1.0f` + direct `delta * accel` + split `scale` + `alpha` local 828 (`3433 B`, same with pre-radius
// structure, two-step `alpha`, or `up*z+left*y+fwd*x` T1; `885` on guard-free `while`); by-value transform helper 918
// (`fr=0x100, c=4`); pre-multiply `particle->lifetime = life` inside `else` (with or without asymmetric `z` or scalar
// `ax/ay/az`) 838 (`3417 B`, still tail-merged); a file-local inline signed-random `(r + r) - 1.0f` helper + float
// spawn ranges + `rv * vel` restores all 9 `fadd st(0), st(0); fsub 1.0f` and 3 spawn velocity draws (`857` direct /
// `813` with transform helper at `mk=241` / `803` with `ik`+late-`j` / `877` pre-multiply lifetime store / `882`
// guard-free `while`); `fwd*x+left*y+up*z`, `left*y+fwd*x+up*z`, and `0x142570`-body transform helpers all tie `827`
// (`3437 B`, `832` with asymmetric-`z`/late-`y`). Still blocked by `0x38390` auto-inlining on clean `for` and lifetime
// tail-merging. Body unchanged at 822.
// Collected count as a byte with long / byte scan 854/861, signed byte 854. All get EBX and ret 4
// with 0x38390 still expanded. Promote once 873, short or word 883, scan of the same width 895.
// Unsigned count and scan / scan only / equality stop 822, byte scan alone 835, break 827.
// Reload record header absolute / relative 863/862, partition / table bases 862/864.
// Separate hit index while / break 871/891, short-circuit for 822, acceptance through scan
// 824, continue on admission while / break 837/855, hit pointer 893, cursor and count 863.
// function_293d31 for gather / exclusion / speed 827/822/822, with two lifetime arms for
// gather / exclusion / all three 816/795/816. function_11c471 clamp 822, acceleration 827,
// split in place or separate 869, also scaling by the step 854.
// Typed scale and gravity 822, split with vector3f_assign 797, also live step or typed center.
// Split force by fields or aggregate 856, vector3f_add 854. Jitter updates in place 873, float
// range 874, component operation 867/875. Split 825/854/839. The 854 aligns all 98 jitter
// instructions. Clamped scalars or vector 822/840, local updates 855/852, field pointers 822/795.
// Same vector in both arms 795. Delay j 871, aggregate transfer 815 gets two products per
// arm and shared j but spills in a 0xf4 frame. Fields or setter 856 merge again. Velocity by
// vector3f_assign 822, split 795, delayed j 871, field transfer 856, component operation 854,
// scalar-first scale 869. Divide j at the join 856, reciprocal from the field 856/855,
// all with a seventh division. One lifetime local 853 gives six in the 0xd0 frame.
// Scale all three before transfer 798, apply the branch inverse during transfer 795.
// Recompute 1/lifetime for j or divide j in each arm 857/855. Both give retail's two XMM0
// divides and share only the j multiply after gravity, but XMM0 and XMM2 swap roles there.
// Volume block subscript 871. Counted or while member loop 1010, guarded 856. All three
// keep the 0x38390 call with ret 8. With the single-component updates and split divisions,
// subscript 854, counted or while method 774, guarded 901. Typed block count live / once
// 854/854, items after test 824. At 774 the count initialization leaves the prologue (+0x60).
// With one lifetime local and no temporary vector, i/k in each arm and j after gravity
// 810, same with live step, separate field test 814, typed scales 812. Partial setter 853,
// three direct divisions 855, full setter / full transfer 835/800. Input force by fields
// 870. Component update with or without transfer 817 keeps two products but shifts jitter.
// On the original loop one lifetime local with scalars / fields / transfer / full setter
// 848/894/895/877. Fields and transfer still split the products here but expand 0x38390.
// All quotients in an initializer or j divided on transfer, by fields or setter 854. On
// the original loop both 853, inverse products for i/k with a quotient for j 882.
// Lower forms held as patches. NOT kept: repeated guard or one-caller collection method,
// one-caller range helper, order and swapped wrap arms. All raise 0x36b50 from 242 to 249.
// M3 lane GA r143 (30 untried compiled fast trials + 1 repro across 2 batches with 0x38390, 0x391f0, 0x28580 and
// 0x12de70 all MATCH throughout, 0x36b50 242 on ret-8 / 249 on ret-4, 0 caveats; control 822 at 3483/3483 B, +0x17,
// fr=0xd0, c=2, ret 8; body unchanged): on clean HEAD (`c=2, ret 8`): scalar `vertex->position += velocity * delta`,
// matrix-left transform-1 row 1, and single-expression `particle_inverse_sqrt(magnitude) * maximum` all tie 822 (same
// code); plain `for (j = start; j < start + count; ++j)` alone 831 (`3483 B`); `<` volume and exclusion tests alone
// 843 (`3483 B`); `(distance / (0.2f * 0.2f)) * fade * 256.0f` alone 849 (`3499 B`); pointer-walk gather (`vol < end`)
// 883 (`3451 B`); unfolded float `(r + r) - 1.0f` across all 9 draws with `for (j = start)` and preloaded jitter 862
// (`3503 B`); combined direct `g_4e0348` count + direct `state + 0x18` speed clamp + `if (...) inside = true;` 827
// (`3483 B`). On the `if (volume_count > 0)` two-cursor gather match-pursuit lead (`c=3, ret 4, fr=0xd0, 0x36b50 249`):
// combining a file-local three-pointer signed-random `(r + r) - 1.0f` jitter helper with the two-cursor gather matches
// all 157 gather instructions, all 98 jitter instructions (including `delta` in `xmm3` and `fld` preloads), and the
// 240-instruction exclusion/scan/spawn/epilogue tail verbatim (`790` at `3467/3483 B, +0x26, 854/856 insns` with a
// file-local two-site point-transform helper, scalar or `vector3f` force, retail-row transform helper, or a bounds
// random helper + direct position step; `785` at `3483/3483 B` with inline preloaded jitter + Arm-1 `i,k,j` vs Arm-2
// `vector3f_assign` or `3497 B` post-gravity; `791` with direct T1/T2 + inline preloaded jitter, same with
// `point_offset_along_vector` + `vector3f_add_scaled` velocity or with an in-place transform helper at `fr=0xdc`; `808`
// / `811` direct/helper `vector3f_assign` pre-gravity; `809` direct T1 + helper T2 inside `else`; `813` direct T1/T2 +
// three-pointer jitter; `829`/`836`/`862`/`864` direct T1/T2 variants); guard-free `while` on the signed-random direct
// and helper bases reaches `750` (`3466 B, +0x9`) and `773` (`3468 B, +0x9`), held as patches. NOT kept: match-only
// repeated volume guard or `while` loop, file-local helpers, moved declarations, wrapped `0x12de70` block, swapped
// `!wrapped` arms, and post-gravity lifetime store. Body unchanged at 822.
// M3 lane GA r146 (28 untried compiled fast trials across 3 batches with 0x38390, 0x391f0, 0x28580, 0x12de70 and
// 0x259d0 all MATCH throughout, 0x36b50 242 on ret-8 / 249 on ret-4, 0 caveats; control 822 at 3483/3483 B, +0x17,
// fr=0xd0, c=2, ret 8; body unchanged): on clean HEAD (`c=2, ret 8`): inline `PIN` player divisor ties 822 (`3483 B`,
// same code); `nearby_count < 32` gather bound 865 (`3500 B`); direct two-cursor `for` 871 (`3499 B`); double-precision
// unfolded `(r + r) - 1.0f` random draws 870 (`3510 B, fr=0xd4`; combos 905/918, confirming retail uses float random
// constants); existing cross-TU `function_259d0` for signed and `0.1f..0.8f` draws 874 (`3511 B`; full clean `for`
// `function_259d0` bundles 934/972, still expanding `0x38390`). On the `if (volume_count > 0)` two-cursor gather
// match-pursuit lead (`c=3, ret 4, fr=0xd0, 0x36b50 249`): calling existing `function_259d0` reproduces retail's exact
// unfolded `fmul 1/65535; fmul 0.7f; fadd 0.1f` lifetime draw and all 9 `fadd st(0), st(0); fsub 1.0f` draws (`768` at
// `3484/3483 B, +0x26, al=767, mk=636` with or without pre-radius `structure`; `785` with `function_259d0` spawn
// velocities; `813..849` direct T1/T2 / inline jitter / `vector3f_assign` / in-place arm-2; `799` on guard-free
// `while`); adding a pointer `real_bounds` + `0..1` `function_259d0` draw helper reproduces all 15 retail random draws
// instruction-for-instruction (`774` / `771` fade-first at `3470 B`, `829` direct T1/T2, `755` at `3468 B, mk=578` on
// guard-free `while`), held as patches. Double-precision draws on the lead score `902..934` (`fr=0xd4`, `z_limit` rename
// ties `906`, inline `1.0f /` and in-place force tie `905`). NOT kept: match-only repeated volume guard or `while` loop,
// file-local helpers, wrapped `0x12de70` block, swapped `!wrapped` arms, and post-gravity lifetime store. Body unchanged
// at 822.
// M3 lane 1 r245 (fast screen with 0x38390, 0x391f0, 0x28580, 0x12de70, 0x36b50 and 0x142570, MATCH each run but
// 0x36b50 at 242; control 822 at 3483/3483 B, +0x17; 0x38390 still expanded in every form). Both point transforms as
// calls to the existing transform4x3f_apply_point (0x142570), with `inline` on its definition so that its /Ob1 file
// lets it expand here (0x142570 still MATCH): 827 at retail's 3483 B (two more expansions ahead of the scan do not
// keep the 0x38390 call out of line, so no inline budget runs out there); the first transform alone through it 827
// (3483 B); the second alone 846 (3467 B); both with the plain `j < start + count` particle loop 851 (3467 B); both
// with `if (volume_count > 0)` around the gather 850 (3483 B); both with that guard and the plain loop 844 (3483 B).
// The guard alone, screened in this image (0x142570's file added), 845 at 3483 B with the call still expanded, where
// earlier rounds read 951 with the call out of line: the reduced image's inline limit moves with the files in it, so
// a form that turns on that call needs the plain check. BLOCKED-BY 0x38390 (the link's inline limit). Body unchanged.
// M3 lane 1 r246 (fast screen with 0x38390, 0x391f0, 0x28580 and 0x12de70, MATCH each run; 0x36b50 242; control 822 at
// 3483/3483 B, +0x17, aligned 741, masked 374; 0x38390 expands in every form). The extent read through a const
// reference for the copy and the radius (retail forms `lea esi, [ebx + 8]` once for both) 822 (masked 380); the camera
// position through a const reference in the copy, the volume loop and the exclusion test 845 (3467 B); the volume scan
// walking a pointer up to the end of the list 869 (3511 B, frame 0xd4); the scan counting down 839 (3483 B); the live
// test as `active > limit || inside` with the cull first 822 (same code); the exclusion radius read from the state at
// each use 849 (3499 B); the player count read at each use in one divisor expression 822 (aligned 735, masked 381); the
// first transform's input as a whole point copy 865 (3509 B, frame 0xdc); extent reference, camera reference and direct
// exclusion radius together 822 (aligned 753, masked 415); extent reference, camera reference, one divisor expression
// and the cull first 845 (3467 B). None goes below 822 while the 0x38390 call expands. Still BLOCKED-BY 0x38390 (the
// link's inline limit). The same limit shows in 0x262ba0, where retail calls 0x25d700 and 0x25c820 and this link
// expands them. Body unchanged at 822.
// State still on stack, containment call expanded. Absolute or relative particle while 831/822,
// distance from start 883, end equal to start for nonpositive counts 875. Named quotients or negative depth 822.
// Horizontal magnitude or outside-range tests 878/877, two-axis loop by fraction, index or magnitude 866/886/872.
// Skip gather or zero its count for an empty partition 845/851. Gather and particle while loops 989/986
// (absolute/relative), with a break on first hit 933/975. Particle while alone with break 831.
// Stop on exclusion with one or both outer while loops 848. Three while loops with break 933.
// Both outer while loops and first-hit break recover the direct call, EBX and ret 4 but raise the caller
// from 242 to 249, also with a horizontal loop by fraction or index 914/905.
// M3 lane 6 r326 (H2M_FAST with 0x38390, 0x391f0, 0x28580 and 0x12de70 MATCH, 0x36b50 242, each run; control 822
// at 3483 B; 0x38390 still expands in every form): the player count clamped by an if / else-if chain 822; `wrapped`
// declared at the top of the live arm 820 (-2, under the bar; a moved declaration); the exclusion radius read ahead
// of the wrap block 850 (3499 B); the first transform's scale named 856 (3499 B), both transforms' scales named 877
// (3515 B). Body unchanged at 822.
// The definition still loads at ESP+0xd8 with the containment test expanded. Using s_tag_array for
// the volume list 856, indices 894, vector3f_assign with particle_direction_squared_2b 869, skip misses 856.
// After sphere exclusion, selecting the candidate count, end pointer or first index 851/862/828,
// separate miss count 874, pending count with a consuming pointer 863. All keep ret 8.
// With the guarded tag array, centre pointer, interval and jitter helpers and function_259d0 for the
// replacement lifetime, scaling by axis in both arms separately or in place 933/933, dividing 952/952,
// one quotient loop 929, one product loop after selecting the inverse 931. All grow the frame to 0xd8.
// Using vector3f_assign in each arm before or after the lifetime store 835/835, sharing the middle
// product after gravity 871. These restore the call and ret 4 but are short and raise 0x36b50 to 249.
// M3 lane 15 r235 (H2M_FAST with 0x38390, 0x28580, 0x391f0 and 0x12de70, MATCH each run, 0x36b50 242; control 822 at
// 3483/3483 B, +0x17; 0x38390 expands in every form). One group of draws at a time through the existing random
// helpers on the second seed, the rest as main has them: the live arm's new lifetime as function_259d0(seed, 0.1f,
// 0.8f) 846 (3499 B); the three jitter draws as function_259d0(seed, -1.0f, 1.0f) 857 (3499 B); the spawn lifetime and
// size as function_259d0 over the state's two bounds 847 (3491 B); the three spawn velocities as function_x82e52f(seed)
// times the state's scale 822 (3483 B); the spawn position and jitter draws as function_259d0(seed, -1.0f, 1.0f) 851
// (3495 B). Still BLOCKED-BY 0x38390 (the link's inline limit). Body unchanged.
// M3 lane 16 r280 (fast with 0x38390 MATCH each run; control 822 at 3483 B, +0x17; 0x38390 expands in every form):
// the volume gather through a named element pointer (four uses) 821 (-1, under the bar); the gather's store and count
// step as two statements 822 (same code); the frame step read from its global at each of its five uses 822; the drift
// read from the definition at each of its three uses 832; the velocity divided by the lifetime in place of the
// reciprocal product 822 (other code in the velocity rows). Still BLOCKED-BY 0x38390 (the link's inline limit). Body
// unchanged at 822.
// M3 lane 15 r240 (fast screen with 0x38390 MATCH each run; control 822 at 3483/3483 B, +0x17; 0x38390 expands in
// every form): the nearby list and the volume array typed as s_sphere_plane_volume const pointers 822 (same code); the
// live test as `!(particle->age < 0.0f)` 827; the clamp scale as the inverse square root times the maximum read again
// at the product 827; the volume gather through a named element pointer (four uses) with each jitter row's draw named
// as a real offset 819 (-3, under the bar); that with `wrapped` declared at the top of the live arm 819. Two
// diagnostics, removed at once: a second call of 0x38390 from a new unreferenced function 822, and the same function
// referenced through a function-pointer global 822; 0x38390 still expands here in both, so its single caller is not
// what makes the link expand it. Still BLOCKED-BY 0x38390 (the link's inline limit). Body unchanged at 822.
// M3 lane GB r179 (14 untried compiled fast trials with 0x38390, 0x391f0, 0x28580 and 0x12de70 all MATCH, 0x36b50 242,
// and 0 caveats every run; control 822 at 3483/3483 B, +0x17, fr=0xd0, ret 8; 0x38390 still expands in every form; body
// unchanged): inlining `combined`, `vx * delta` velocity updates, `maximum * particle_inverse_sqrt` with left-side
// `scale`, unary `-extent.depth`, nested extent guards, and left-side base addition in the spawn arm all tie 822 (same
// code); dropping the `structure` local, `for (long j = 0; j < count; ++j)` indexing `start + j`, three separate
// `varied` jitter locals, and `(dword)(long)` alpha with `1.0f / (0.2f * 0.2f)` all tie 822 (`3483 B`, minor schedule
// shifts); computing `radius` from the copied `extent` 821 (`3468 B`, -1 under bar, shorter because retail reads `state`
// directly); named volume pointer + three `varied` locals + left-side speed clamp 821 (`3483 B`, -1 under bar);
// short-circuit inline exclusion squared distance with `else { for ... break; }` 840 (`3491 B`); swapping the live and
// dead arms (`if (particle->age < 0.0f)`) 840 (`3483 B`). Still BLOCKED-BY 0x38390 (the link's inline limit). Body
// unchanged at 822.
// M3 lane GB r185 (12 untried compiled fast trials with 0x38390, 0x391f0, 0x28580, 0x12de70 and 0x259d0 all MATCH
// every run, 0 caveats; control 822 at 3483/3483 B, +0x17, fr=0xd0, calls=2, 0x36b50 242; body unchanged): on clean
// HEAD (`calls=2`, `0x38390` still expanded, `0x36b50` 242): all 15 random draws via existing `function_259d0` /
// `function_x82e52f` 885 (`3519 B`), + two-arm lifetime with a `life` local (`divs=6`, still tail-merging the scale
// products) 885 (`3535 B`), + assignment-in-divisor `1.0f / (particle->lifetime = ...)` 885 (`3520 B`), + plain `j <
// start + count` loop 887 (`3519 B`), + `for/break` exclusion scan 905 (`3543 B`), + live-count two-cursor `for`
// gather 923 (`3536 B, +0x9`). Guard-free `while` two-cursor gather with all 15 `function_259d0`/`function_x82e52f`
// draws keeps `0x38390` out of line (`calls=3`): single-arm lifetime 980 (`3354 B, fr=0xcc`), two-arm `life` local 938
// (`3368 B, fr=0xcc`), + `transform4x3f` view 965 (`3368 B, fr=0xcc`), assignment-in-divisor + plain `j` 967 (`3368 B,
// fr=0xcc`), and two-arm `life` + plain `j` + `for/break` exclusion scan 925 (`3389 B, fr=0xd0, +0x9`, `0x36b50` 249);
// guarded two-cursor `for` gather with the same two-arm `life` + plain `j` + `for/break` + `transform4x3f` view 886
// (`3392 B, fr=0xd0, +0x26, calls=3`, `0x36b50` 249). Still BLOCKED-BY 0x38390 (the link's inline limit). Body
// unchanged at 822.
// M3 lane GB r191 (26 untried compiled fast trials across 3 batches with 0x391f0, 0x28580, 0x12de70 and 0x259d0 MATCH
// every run and 0x38390 MATCH on all 22 body-only trials, 0 caveats; control 822 at 3483/3483 B, +0x17, fr=0xd0,
// calls=2, 0x36b50 242; body unchanged): in 0x38390, indexing `volume->planes[i]` directly (alone, with
// `vector3d_from_points3d`, without `delta`, or with inline distance) breaks 0x38390 (`2`/`2`/`15`/`13`) while still
// auto-inlining it here (`822, calls=2`). On clean HEAD (`calls=2, ret 8, 0x36b50 242`): Transform 1 all three rows
// `up*z + left*y + fwd*x`, direct `PIN(*(short *)((byte *)g_4e8c20 + 8), 1, 4)`, and a const extent pointer for both
// copy and radius tie 822 (`3483 B`); single-if `vector3f_assign` force/accel + `vector3f_add_scaled` 843 (`3467 B`);
// named `0.2f * 0.2f` alpha radius 849 (`3499 B`); `if (remaining < duration)` fade 864 (`3467 B`); preloaded `varied`
// + `function_259d0(-1, 1)` on the 3 jitter draws alone 867 (`3515 B`); two-arm `vector3f_assign` force/accel with
// right-side `k * inv` 877 (`3516 B`); full unguarded `function_259d0` + `vector3f_assign` + `if (function_12de70)` +
// `for (j = start)` + `for/break` 978 (`3621 B`, still expanding 0x38390). On the `if (volume_count > 0)` match-pursuit
// lead (`calls=3, ret 4, fr=0xd0, 0x36b50 249`, NOT kept: match-only repeated volume guard, moved declarations, wrapped
// 0x12de70 and swapped `!wrapped` arms): `vector3f_assign` force + two-arm `vector3f_assign` accel stops IR-level
// tail-merging without moving `particle->lifetime = life` past gravity, keeping all 3 products in both arms (`814` at
// `3449 B` with `function_x82e52f` jitter, identical for in-place `force`, `i,k,j`, and Arm-1 `inv*k`/Arm-2 `k*inv`;
// `809` at `3450 B, al=210, mk=106` with `function_259d0(-1, 1)` jitter, identical for `i,j,k`, right-side `k*inv`,
// direct `g_509418`, and `vector3f_add_scaled`), while direct `force.* / mass` divisions in `vector3f_assign` or
// `i,k,j` still tail-merge (`825`, `3433 B`); a plain `inline` three-pointer jitter helper outlines (`1118`, `3136 B,
// calls=4`). Still BLOCKED-BY 0x38390 (the link's inline limit). Body unchanged at 822.
// M3 lane 1 r269 (fast screens with 0x38390, 0x391f0, 0x28580 and 0x12de70, all MATCH each run; control 822 at 3483
// B, +0x17; aligned / register-masked rows in brackets, control [1285/421]). Everything here but the last three forms
// sits on the match-only lead (volume-count guard around the gather, body under the geometry test, alpha arm first,
// fade before camera), re-measured 760 [364/69], so it is NOT kept without a byte match.
// Solved on the lead: the lifetime arms, the velocity update and the clamp. A scalar's operand rank follows the place
// where it is FIRST set, not its declaration or name. Retail multiplies inverse first for all three products in the
// live arm, but force.k first and inverse first for i and j in the other arm: the second arm's inverse has to live in
// a scalar first set between force.j and force.k, and the live arm's in a new one. Written as `scale =
// definition[0x98] * jitter_z; force.k = scale + definition[0x38];` with `scale = 1.0f / life;` reused in the second
// arm, both arms come out as retail's and no longer merge: 575 (3467 B) on the vector form, 600 [362/66] (3467 B, 856
// of 856 instructions) with the gather compared `distance < combined * combined`. With the products written per
// member in each arm, gravity after the join and the time step read again into a local just ahead of the velocity
// update (used there and for the position): 769 [316/54] at 3483 B, retail's registers down to the clamp, and the
// live arm divides by the re-read lifetime as retail. With the jitter written in the body on two named values as
// well: 776 [308/46], the closest rows yet: the clamp, both position updates and the whole second transform then have
// retail's operand order.
// Left on that form: retail reads the structure global into EAX ahead of the radius and again in the loop's preheader
// (ours once, after the radius, then a copy); the first transform's y row (left.j and up.j loaded first in retail);
// the extent tests' constant register; the wrap block's colours; the first spawn draw's subtraction order; `limit` in
// the slot after `extent` where ours has it before; two alignment pads.
// The first transform's y row: the back end numbers the distinct global addresses in reference order into a table
// that ends at 64, and a member past the end is loaded first. left.j and up.j are its last two entries here.
// Diagnostic, removed: 1 / 2 / 3 / 4 more distinct global addresses read ahead of the transform give one, then all
// three products as retail (884 to 939 with the added stores); constant stores, field copies and a second read of the
// same global do not count, a copy of the camera by component takes one away (728 [336/79]). So retail likely names
// two to seven more global addresses ahead of it; not found.
// Numbering forms, on the vector form with the scale helper in each arm (788 at 3451 B; through the shared 0x142570
// with `inline` on its definition 832 at 3403 B): the inverse named in the second arm 788, after a named lifetime
// 786, in both arms 788, one shared 786, the lifetime reused 786, the live arm only 788; the scalar declared ahead of
// the force vector in six ways 786 each (declaration order is inert); set ahead of the vector as a dead 1.0f 748, as
// the jitter's drift 748, as the first product 592 (3470 B), as the lifetime 753 (all three products then turn force
// first); the vector declared before it 748, both vectors 748, the lifetime 753, both arms on it 787, gravity in each
// arm 755, shared transform 792; first set after force.k 786 / 788; the lifetime read between force.j and force.k
// 751; every component's product through it 754. On scalars: gravity in each arm 776 (lifetime stored late or early),
// order i, k, j 759, with gravity after the join 797, the lifetime read between 776.
// Earlier arm forms: count read through the structure at the guard and the loop with a three-pointer jitter helper
// 760; x and z products per arm, y and gravity after the join 796; lifetime stored before the products 808; the
// gather test as `<` on the shared transform 857, with 1 to 5 unused locals 857 / 857 / 857 / 857 / 855.
// Time step: named 779, used for the position too 778, through an inline getter 600 and per member 600 (same code),
// through a scaled step vector 768; on the per-member arms: position from the global 769 [374/64], a step vector 779
// / 760, gravity in each arm 781. Clamp on the 769 form: scale in one expression, in the shared scalar, or through
// vector3f_scale 769 each; the maximum named 771; one or two unused floats or longs 769 each. Jitter crosses: shared
// transform 823 / 823, gather through the structure pointer 768 / 768, one named value per draw 794.
// On the 776 form: nine transform helper texts: result returned, matrix array, in-place products, test reversed,
// reference input 776 each, scale named 800, rows named 767, input copied 921, result walked 768; camera pointer in
// the gather 768, point-difference helper there 772 / 773, in the exclusion 774, one matrix array pointer 823, camera
// reference 793, camera local in the exclusion 780; volume count read ahead of the radius 724 / 724 (3501 B, the
// count is spilled), block pointer with the list read from the global 768 / 768, the gather as an inline helper 816 /
// 816; `limit` or `extent` renamed, fade ahead of extent 776 each (the slot does not move), limit computed ahead of
// start 783.
// On the kept body: the time step named at the velocity update instead of at the age 827 (3484 B); with two lifetime
// arms 872 (3515 B); with the scalar order above 892 (3531 B). Body unchanged at 822.
// M3 lane 14 r270 (H2M_FAST with 0x38390, 0x391f0, 0x28580 and 0x12de70, MATCH each run, 0x36b50 242; control 822 at
// 3483/3483 B, +0x17): the three spawn speeds read through one `vector3f const *` 822; the fade's duration named once
// with the fade as one conditional 827 (+0x8); the two horizontal wraps testing the high side first 849 (3499 B); the
// exclusion offset as a vector3f with its squared length through length_sq3f 822; the live test with the exclusion ahead
// of the count 834; the spawn colour stored after the age 822. The volume gather through a named element pointer
// re-measured 821, with each jitter row's draw named 819 (lane 15 r240's form); on that the exclusion offset as a
// vector3f, the definition's jitter and force triples through two `vector3f const *`, or the exclusion vector with the
// spawn speeds through a pointer 819 each; the two definition pointers alone 822. Still BLOCKED-BY 0x38390. Body
// unchanged at 822.
// M3 lane GB r197 (14 untried compiled fast trials with 0x38390, 0x391f0, 0x28580, 0x12de70 and 0x259d0 all MATCH
// every run, 0 caveats; control 822 at 3483/3483 B, +0x17, fr=0xd0, ret 8, 0x36b50 242; body unchanged): on clean
// HEAD (0x38390 expanded, ret 8, 0x36b50 242): `> 1.0f` fade ternary and nested velocity-clamp ifs tie 822 (same
// code); `long end = start + count` with indexed particle/vertex pointers and `for/break` scan 831 (`3491 B`); live
// direct `g_4e0348` count and volumes in `for` 856 (`3499 B`); combined `px`/`py` out-of-range wrap 873 (`3515 B`);
// `if (count > 0)` around `for (j = start; j < start + count; ++j)` 878 (`3499 B`). Guard-free `while (i <
// volume_count)` with the `scale`-reused two-arm lifetime keeps 0x38390 out of line: plain `while` 961 (`3350 B,
// fr=0xcc, ret 8, 0x36b50 242`); two-cursor `while` + plain `j` + `for/break` scan 908 (`3385 B, fr=0xd0, ret 4,
// 0x36b50 249`), + `function_259d0`/`function_x82e52f` across all 15 draws 901 (`3421 B`, `3422 B` with
// `transform4x3f const *` for the first matrix). On the `if (volume_count > 0)` + `scale`-reused two-arm lifetime
// match-pursuit lead (0x38390 out of line, `ret 4, fr=0xd0, 0x36b50 249`; NOT kept: match-only repeated volume guard,
// moved declarations, wrapped 0x12de70 block and swapped wrap arms): `function_259d0`/`function_x82e52f` draws 809
// (`3449 B, +0x26`, same with pre-radius `g_4e0348` load), explicit real `(hi - lo) * rand + lo` spawn lifetime/size
// 827 (`3435 B`), + named `0.0001f` threshold and `limit` ahead of `start` 834 (`3435 B`). Still BLOCKED-BY 0x38390
// (the link's inline limit). Body unchanged at 822.
// AC802. The definition still loads at +0xd8 for +0xd4. Taking the next volume at volumes[i++]
// restores the call but loses four-way unrolling, 1469. Consuming nearby[k++] in the test 844,
// both 1490. With the source step and a break on hit 1461 (EBX, ret 4, 2855 bytes). Source step
// through a typed block or live array 1472 each, with vector3d_from_points3d 1487.
// function_184445 on the return transform 827, input 860, both 946, both with input fields
// or returning through the vertex 900/909. All draws via function_259a0 or function_180d82
// restore the nine doublings at 875 each, with random_real_range_28580 on ten draws 874 each.
// M3 lane GA r198 (15 untried compiled clean fast trials with 0x38390, 0x391f0, 0x28580, 0x12de70 and 0x259d0 all
// MATCH, 0x36b50 242 and 0 caveats every run; control 822 at 3483/3483 B, +0x17, fr=0xd0, al=877, mk=619; body
// unchanged): on HEAD 822: fade ratio local with ternary, `real *jitter = &particle->jitter_x`, named `long ix/iy/iz`
// wrap truncations, `fade * distance` alpha order, inverted `active > limit || inside` admission, `else`-arm `while`
// exclusion scan, typed `real_bounds const *` spawn lifetime/size, separate `transform4x3f const *` pointers for both
// matrices (`al=855`), inline `players` clamp inside `records->count / (...)`, and single-expression clamp `scale`
// with `point_offset_along_vector` position update all tie 822 (`3483/3483 B`); named volume pointer with
// `real_bounds` spawn 821 (`3483/3483 B`, NOT kept: under keep bar); jitter base pointer with `vector3f_add_scaled`
// velocity update 827 (`3483 B`); fade ratio `if/else` 841 (`3483 B`); hoisted `vertices`/`particles` base pointers
// ahead of the loop 862 (`3448 B, +0x2, fr=0xc4`); guard-free `while (i < volume_count)` with separate `transform4x3f
// const *` pointers 963 (`3348 B, +0x2, fr=0xcc`, keeps 0x38390 out of line, 0x36b50 242). Still BLOCKED-BY 0x38390.
// Body unchanged at 822.
// @retail 0x38450
bool __stdcall function_38450(byte *state, byte const *definition, real remaining)
{
    struct s_extent { real width, height, depth, field_14; };
    s_extent extent = *(s_extent *)(state + 8);
    point3f camera = g_485618.position;
    real fade = 1.0f;
    long nearby_count = 0;
    if (remaining > 0.0f)
    {
        if (*(real *)(definition + 0xac) > 0.0f)
            fade = 1.0f - (remaining / *(real *)(definition + 0xac) < 1.0f ? remaining / *(real *)(definition + 0xac) : 1.0f);
        else fade = 0.0f;
    }
    *(real *)(state + 0x80) += g_509418;
    if (!function_12de70((s_geometry_block_info *)(state + 0x40), 3)) return true;
    s_38450_records *records = *(s_38450_records **)(state + 0x68);
    short players = *(short *)((byte *)g_4e8c20 + 8);
    players = players < 1 ? 1 : players > 4 ? 4 : players;
    long count = records->count / players;
    long start = g_485600 * count;
    long limit = (long)(count * g_4670fc);
    real radius = (*(real *)(state + 8) > *(real *)(state + 0xc) ? *(real *)(state + 8) : *(real *)(state + 0xc)) > *(real *)(state + 0x10) ? (*(real *)(state + 8) > *(real *)(state + 0xc) ? *(real *)(state + 8) : *(real *)(state + 0xc)) : *(real *)(state + 0x10);
    s_sphere_plane_volume *nearby[32];
    byte *structure = (byte *)g_4e0348;
    long volume_count = *(long *)(structure + 0x8c);
    s_sphere_plane_volume *volumes = *(s_sphere_plane_volume **)(structure + 0x90);
    for (long i = 0; i < volume_count; ++i)
    {
        real x = volumes[i].center.x - g_485618.position.x;
        real y = volumes[i].center.y - g_485618.position.y;
        real z = volumes[i].center.z - g_485618.position.z;
        real combined = volumes[i].radius + radius;
        if (combined * combined > z * z + y * y + x * x)
            nearby[nearby_count++] = volumes + i;
    }
    long active = 0;
    for (long j = start, remaining_count = count; remaining_count > 0; ++j, --remaining_count)
    {
        s_38450_vertex *vertex = records->vertices + j;
        s_38450_particle *particle = records->particles + j;
        if (particle->age >= 0.0f)
        {
            real delta = g_509418;
            particle->age += delta;
            real drift = *(real *)(definition + 0xa8);
            real varied = particle->jitter_z + (filter_random_fraction() * 2.0 - 1.0f) * drift;
            particle->jitter_z = (real)(varied < -1.0f ? -1.0f : varied > 1.0f ? 1.0f : varied);
            varied = particle->jitter_x + (filter_random_fraction() * 2.0 - 1.0f) * drift;
            particle->jitter_x = (real)(varied < -1.0f ? -1.0f : varied > 1.0f ? 1.0f : varied);
            varied = particle->jitter_y + (filter_random_fraction() * 2.0 - 1.0f) * drift;
            particle->jitter_y = (real)(varied < -1.0f ? -1.0f : varied > 1.0f ? 1.0f : varied);
            real vx = *(real *)(definition + 0x90) * particle->jitter_x + *(real *)(definition + 0x30);
            real vy = *(real *)(definition + 0x94) * particle->jitter_y + *(real *)(definition + 0x34);
            real vz = *(real *)(definition + 0x98) * particle->jitter_z + *(real *)(definition + 0x38);
            if (!(particle->lifetime > 0.0001f))
                particle->lifetime = (real)(filter_random_fraction() * 0.7f + 0.1f);
            real inverse = 1.0f / particle->lifetime;
            vx = inverse * vx; vy = inverse * vy; vz = inverse * vz;
            vz -= *(real *)(definition + 0x9c);
            particle->velocity.i += delta * vx;
            particle->velocity.j += delta * vy;
            particle->velocity.k += delta * vz;
            real magnitude = length_sq3f(&particle->velocity);
            real maximum = *(real *)(state + 0x18);
            if (magnitude > maximum * maximum && magnitude > 9.99999905104687e-09f)
            {
                real scale = particle_inverse_sqrt(magnitude);
                scale *= maximum;
                particle->velocity.i *= scale;
                particle->velocity.j *= scale;
                particle->velocity.k *= scale;
            }
            vector3f_add_scaled((vector3f const *)&vertex->position, &particle->velocity, delta, (vector3f *)&vertex->position);
            real x = vertex->position.x, y = vertex->position.y, z = vertex->position.z;
            if (g_48568c[0] != 1.0f) { x *= g_48568c[0]; y *= g_48568c[0]; z *= g_48568c[0]; }
            real px = z * g_48568c[7] + y * g_48568c[4] + x * g_48568c[1] + g_48568c[10];
            real py = g_48568c[5] * y + g_48568c[2] * x + g_48568c[8] * z + g_48568c[11];
            real pz = g_48568c[6] * y + g_48568c[3] * x + g_48568c[9] * z + g_48568c[12];
            if (extent.width > 0.0001f && extent.height > 0.0001f && extent.depth > 0.0001f)
            {
                bool wrapped = false;
                px /= extent.width;
                px -= (long)px;
                if (px < -0.5f) { px += 1.0f; wrapped = true; }
                else if (px > 0.5f) { px -= 1.0f; wrapped = true; }
                px *= extent.width;
                py /= extent.height;
                py -= (long)py;
                if (py < -0.5f) { py += 1.0f; wrapped = true; }
                else if (py > 0.5f) { py -= 1.0f; wrapped = true; }
                py *= extent.height;
                if (pz < 0.0f - extent.depth) wrapped = true;
                pz /= extent.depth;
                pz -= (long)pz;
                if (pz > 0.0f) { pz -= 1.0f; wrapped = true; }
                pz *= extent.depth;
                if (wrapped)
                {
                    if (g_48568c[13] != 1.0f) { px *= g_48568c[13]; py *= g_48568c[13]; pz *= g_48568c[13]; }
                    vertex->position.x = g_48568c[20] * pz + g_48568c[17] * py + g_48568c[14] * px + g_48568c[23];
                    vertex->position.y = g_48568c[21] * pz + g_48568c[18] * py + g_48568c[15] * px + g_48568c[24];
                    vertex->position.z = g_48568c[22] * pz + g_48568c[19] * py + g_48568c[16] * px + g_48568c[25];
                }
                else if (*(short *)(state + 0x6c) != 2)
                {
                    real distance = pz * pz + py * py + px * px;
                    if (0.04000000283122063f > distance)
                        vertex->color = ((long)(distance * 24.999998092651367f * fade * 256.0f) << 24) | 0xffffff;
                }
            }
            bool inside = false;
            real exclusion = *(real *)(state + 0x14);
            if (exclusion > 0.0f)
            {
                real dx = g_485618.position.x - vertex->position.x;
                real dy = g_485618.position.y - vertex->position.y;
                real dz = g_485618.position.z - vertex->position.z;
                inside = exclusion * exclusion > dz * dz + dy * dy + dx * dx;
            }
            if (!inside)
            {
                long k = 0;
                while (k < nearby_count && !function_38390(&vertex->position, nearby[k]))
                    ++k;
                inside = k < nearby_count;
            }
            if (active <= limit && !inside) ++active;
            else particle->age = -1.0f;
        }
        else if (active < limit)
        {
            vertex->color = 0xffffffff;
            particle->lifetime = (real)(filter_random_fraction() *
                ((double)*(real *)(state + 0x20) - *(real *)(state + 0x1c)) + *(real *)(state + 0x1c));
            particle->velocity.i = (real)(filter_random_fraction() * *(real *)(state + 0x30));
            particle->velocity.j = (real)(filter_random_fraction() * *(real *)(state + 0x34));
            particle->velocity.k = (real)(filter_random_fraction() * *(real *)(state + 0x38));
            vertex->size = (real)(filter_random_fraction() *
                ((double)*(real *)(state + 0x28) - *(real *)(state + 0x24)) + *(real *)(state + 0x24));
            particle->age = 0.0f;
            vertex->position.x = (real)((filter_random_fraction() * 2.0 - 1.0f) * extent.depth + camera.x);
            vertex->position.y = (real)((filter_random_fraction() * 2.0 - 1.0f) * extent.width + camera.y);
            vertex->position.z = (real)((filter_random_fraction() * 2.0 - 1.0f) * extent.height + camera.z);
            particle->jitter_x = (real)(filter_random_fraction() * 2.0 - 1.0f);
            particle->jitter_y = (real)(filter_random_fraction() * 2.0 - 1.0f);
            particle->jitter_z = (real)(filter_random_fraction() * 2.0 - 1.0f);
        }
    }
    return true;
}


// Disabled: the shared camera is a 0x24-byte prefix, but 0x12fa0 reads through +0x36; shared addresses prohibited.
#if 0
#include <xtl.h>
extern byte g_4670bc;
extern byte *g_485a80;
extern long g_4858b8;
struct s_render_reset_state;
struct s_shader_cache;
void function_16b10(s_render_reset_state *);
void function_1c590(s_shader_cache *, long, long);
void function_12fa0(bool, byte const *, real const *, long);
bool function_39780(bool);
void function_1cf80();
bool function_143c0(long, short, short, real);

// Retail 0x391f0
bool __stdcall function_391f0(byte *state)
{
    bool lines = *(short *)(state + 0x6c) == 2;
    if (!function_12de70((s_geometry_block_info *)(state + 0x40), 3)) return true;
    s_38450_records *records = *(s_38450_records **)(state + 0x68);
    g_4670bc = 1;
    function_16b10((s_render_reset_state *)g_485b48);
    function_1c590((s_shader_cache *)g_51f0f0, *(long *)(*(byte **)(g_485a80 + 0x5c) + 0xb4), 0);
    function_12fa0(false, (byte *)&g_485618, g_48568c, g_4858b8);
    bool result = function_39780(lines);
    if (!lines)
    {
        D3DDevice_SetRenderState(D3DRS_POINTSPRITEENABLE, TRUE);
        D3DDevice_SetRenderState(D3DRS_POINTSCALEENABLE, TRUE);
        D3DDevice_SetRenderState(D3DRS_POINTSCALE_A, 0);
        D3DDevice_SetRenderState(D3DRS_POINTSCALE_B, 0);
        real scale = 1.0f;
        D3DDevice_SetRenderState(D3DRS_POINTSCALE_C, *(dword *)&scale);
    }
    dword first_alpha = (dword)(long)(*(real *)(state + 0x70) * 256.0f) << 24;
    dword second_alpha = (dword)(long)(*(real *)(state + 0x74) * 256.0f) << 24;
    D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
    D3DDevice_SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
    D3DDevice_SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, TRUE);
    D3DDevice_SetRenderState(D3DRS_ALPHAREF, 0);
    D3DDevice_SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATEREQUAL);
    D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
    D3DDevice_SetRenderState(D3DRS_ZENABLE, 2);
    D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
    if (!lines) function_143c0(*(long *)(state + 4), 0, 3, 0.0f);
    function_1cf80();
    if (lines) D3DDevice_SetRenderState(D3DRS_LINEWIDTH, *(dword *)(state + 0x7c));
    D3DDevice_Begin(lines ? D3DPT_LINELIST : D3DPT_POINTLIST);
    short players = *(short *)((byte *)g_4e8c20 + 8);
    long divisor = players < 1 ? 1 : players > 4 ? 4 : players;
    long count = records->count / divisor;
    long first = g_485600 * count;
    for (long i = first; i < first + count; ++i)
    {
        s_38450_vertex *vertex = records->vertices + i;
        s_38450_particle *particle = records->particles + i;
        if (!(particle->age > 0.0f)) continue;
        if (!lines)
        {
            D3DDevice_SetVertexDataColor(1, vertex->color);
            D3DDevice_SetVertexData4f(0, vertex->position.x, vertex->position.y,
                vertex->position.z, vertex->size * 16777215.0f);
        }
        else
        {
            real scale = g_509418;
            point3f previous;
            previous.x = vertex->position.x - particle->velocity.i * scale * *(real *)(state + 0x78);
            previous.y = vertex->position.y - particle->velocity.j * scale * *(real *)(state + 0x78);
            previous.z = vertex->position.z - particle->velocity.k * scale * *(real *)(state + 0x78);
            D3DDevice_SetVertexDataColor(1, (vertex->color & 0xffffff) | first_alpha);
            D3DDevice_SetVertexData4f(0, previous.x, previous.y, previous.z, 1.0f);
            D3DDevice_SetVertexDataColor(1, (vertex->color & 0xffffff) | second_alpha);
            D3DDevice_SetVertexData4f(0, vertex->position.x, vertex->position.y, vertex->position.z, 1.0f);
        }
    }
    D3DDevice_End();
    D3DDevice_SetRenderState(D3DRS_POINTSPRITEENABLE, FALSE);
    D3DDevice_SetRenderState(D3DRS_POINTSCALEENABLE, FALSE);
    D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
    g_4670bc = 1;
    function_16b10((s_render_reset_state *)g_485b48);
    return result;
}
#endif


#include <xtl.h>
#include "geometry_cache.h"
#include "shader_storage.h"
extern byte g_4670bc;
extern byte *g_485a80;
extern long g_4858b8;
struct s_render_reset_state;
struct s_shader_cache;
void function_16b10(s_render_reset_state *);
void function_1c590(s_shader_cache *, long, long);
void function_12fa0(bool, byte const *, real const *, long);
bool function_39780(bool);
void function_1cf80();
bool function_143c0(long, short, short, real);


dword function_1cbe0(long mode, dword index, long slot_index);

/* a real's bits passed by value: the point-scale zeroes go to the device
   straight from the SSE register, as retail stores them */
static __forceinline dword real_bits_391f0(real value)
{
    return *(dword *)&value;
}

// MATCH (M3 lane 6 r263, built on lane 3's 348 form; landed together with the 0x58ee0 and 0x146320 matches): the
// shader slot is set through the existing 0x1cbe0(0, 0, 22); point-scale A and B take a float zero's bits by value
// (retail stores the zero straight from an SSE register); the begin arms test the mode word again (`!= 2`, point arm
// first); the player count is a short; and the geometry call's result is named in a bool ahead of its test. Without
// any one of these pieces the function did not match (the earlier notes, in git history, list each form's score).
// Alone this form drops the matched 0x185be0 and 0x24cf66 in the whole-image link; with the 0x58ee0 and 0x146320
// matches in the same build all of them stay matched (0 lost).
/* draws the weather particles of one state as points or as lines
   (lines from each particle's previous position, faded by two alphas) */
// @retail 0x391f0
bool __stdcall function_391f0(void *state_address)
{
    byte *state = (byte *)state_address;
    bool result = true;
    bool lines = *(short *)(state + 0x6c) == 2;
    bool geometry_ready = function_12de70((s_geometry_block_info *)(state + 0x40), 3);
    if (geometry_ready)
    {
        s_38450_records *records = *(s_38450_records **)(state + 0x68);
        g_4670bc = 1;
        function_16b10((s_render_reset_state *)g_485b48);
        function_1cbe0(0, 0, 22);
        function_12fa0(false, (byte *)&g_485618, g_48568c, g_4858b8);
        result = function_39780(lines);
        if (!lines)
        {
            D3DDevice_SetRenderState(D3DRS_POINTSPRITEENABLE, TRUE);
            D3DDevice_SetRenderState(D3DRS_POINTSCALEENABLE, TRUE);
            D3DDevice_SetRenderState(D3DRS_POINTSCALE_A, real_bits_391f0(0.0f));
            D3DDevice_SetRenderState(D3DRS_POINTSCALE_B, real_bits_391f0(0.0f));
            real scale = 1.0f;
            D3DDevice_SetRenderState(D3DRS_POINTSCALE_C, *(dword *)&scale);
        }
        dword first_alpha = (dword)(long)(*(real *)(state + 0x70) * 256.0f) << 24;
        dword second_alpha = (dword)(long)(*(real *)(state + 0x74) * 256.0f) << 24;
        D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
        D3DDevice_SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
        D3DDevice_SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
        D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, TRUE);
        D3DDevice_SetRenderState(D3DRS_ALPHAREF, 0);
        D3DDevice_SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATEREQUAL);
        D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
        D3DDevice_SetRenderState(D3DRS_ZENABLE, 2);
        D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
        if (!lines) function_143c0(*(long *)(state + 4), 0, 3, 0.0f);
        function_1cf80();
        if (*(short *)(state + 0x6c) != 2)
        {
            D3DDevice::Begin(D3DPT_POINTLIST);
        }
        else
        {
            real width = *(real *)(state + 0x7c);
            D3DDevice_SetRenderState(D3DRS_LINEWIDTH, *(dword *)&width);
            D3DDevice::Begin(D3DPT_LINELIST);
        }
        short players = *(short *)((byte *)g_4e8c20 + 8);
        long divisor = players < 1 ? 1 : players > 4 ? 4 : players;
        long count = records->count / divisor;
        long first = g_485600 * count;
        for (long i = first; i < first + count; ++i)
        {
            s_38450_vertex *vertex = records->vertices + i;
            s_38450_particle *particle = records->particles + i;
            if (!(particle->age > 0.0f)) continue;
            if (!lines)
            {
                D3DDevice_SetVertexDataColor(1, vertex->color);
                D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, vertex->position.x, vertex->position.y,
                    vertex->position.z, vertex->size * 16777215.0f);
            }
            else
            {
                real scale = g_509418;
                point3f previous;
                previous.x = vertex->position.x - (particle->velocity.i * scale) * *(real *)(state + 0x78);
                previous.y = vertex->position.y - (particle->velocity.j * scale) * *(real *)(state + 0x78);
                previous.z = vertex->position.z - (particle->velocity.k * scale) * *(real *)(state + 0x78);
                D3DDevice_SetVertexDataColor(1, (vertex->color & 0xffffff) | first_alpha);
                D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, previous.x, previous.y, previous.z, 1.0f);
                D3DDevice_SetVertexDataColor(1, (vertex->color & 0xffffff) | second_alpha);
                D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, vertex->position.x, vertex->position.y, vertex->position.z, 1.0f);
            }
        }
        D3DDevice_End();
        D3DDevice_SetRenderState(D3DRS_POINTSPRITEENABLE, FALSE);
        D3DDevice_SetRenderState(D3DRS_POINTSCALEENABLE, FALSE);
        D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
        D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
        g_4670bc = 1;
        function_16b10((s_render_reset_state *)g_485b48);
    }
    return result;
}
