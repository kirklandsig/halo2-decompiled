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
        matrix_transform_plane(&projection->inverse, (plane3f const *)view->unknown48, &plane);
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


/* a point at random. Retail steps the seed twice before it reads either
   result, so both coordinates are the second draw; a compiler that reads
   each result as it is drawn gives each coordinate its own. */
#if GAME_BUILD // the console's one number for both, in every compiler
static __forceinline void point2f_set_random_28580(point2f *point)
{
    random_next_28580(&g_4e7408->seed);
    real both = random_real_28580();
    point->x = both;
    point->y = both;
}
#else
#define point2f_set_random_28580(point) point2f_set(point, random_real_28580(), random_real_28580())
#endif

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
        point2f_set_random_28580(&state->points[0]);
        point2f_set_random_28580(&state->points[1]);
        point2f_set_random_28580(&state->points[2]);
        point2f_set_random_28580(&state->points[3]);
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
        point2f_set_random_28580(&state->points[wrapped]);
    }
    else if (crossing > 0.0f) point2f_set_random_28580(&state->points[*ring]);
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

/* the structure's volumes that no particle may enter, at +0x8c */
struct s_volume_list { long count; s_sphere_plane_volume *volumes; };

#define MAX(a, b) ((a) > (b) ? (a) : (b))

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

// Matched (was 822): M3 lane 11 r275, the body written again from retail's listing. The old body's first differing
// row was the state pointer: it stayed on the stack because 0x38390 was expanded here, where retail calls it. What
// the bytes need:
// - the volume count tested once ahead of the gather loop (retail has a zero test before the unrolled loop's own);
//   without that test 0x38390 is expanded and the state no longer arrives in EBX;
// - both point transforms in place through one helper with 0x142570's body (its own file never expands it); the
//   second matrix is a transform of its own at 0x4856c0 in the frame storage, not nine reals from 0x4856c4;
// - each jitter step reads the field into a named value, adds the draw, then stores the clamped value through a
//   pointer to the field; steps in the order z, x, y;
// - the force's k product named, and that variable used again for the inverse of a new lifetime, stored after it;
// - the wrap flag declared after x's first whole part is taken off, and the arm that did not wrap written first;
// - the exclusion distance named like the gather's, and the exclusion scan a loop with a break;
// - the definition's jitter and force triples, the extents, the volume list and the spawn spread read through
//   typed groups. The code is the same, but each group's address counts as a value of its own, and the operand
//   order in the first transform's sums and in the speed limit follows those numbers (without one of the groups
//   17).
// On the way: 78 and 7 (3483 B each). The guard, the pointers to a jitter field and the values used once stay
// because the bytes match with them. The shared random helpers stay as they were: with the record passed to them
// this function matched too, but 0x28580 fell to 104.
// @retail 0x38450
bool __stdcall function_38450(byte *state, byte const *definition, real remaining)
{
    struct s_extent { real width, height, depth, field_14; };
    s_extent extent = *(s_extent *)(state + 8);
    real fade = 1.0f;
    point3f camera = g_485618.position;
    long nearby_count = 0;
    if (remaining > 0.0f)
    {
        if (*(real *)(definition + 0xac) > 0.0f)
            fade = 1.0f - (remaining / *(real *)(definition + 0xac) < 1.0f ? remaining / *(real *)(definition + 0xac) : 1.0f);
        else fade = 0.0f;
    }
    *(real *)(state + 0x80) += g_509418;
    if (function_12de70((s_geometry_block_info *)(state + 0x40), 3))
    {
        s_38450_records *records = *(s_38450_records **)(state + 0x68);
        short players = *(short *)((byte *)g_4e8c20 + 8);
        long count = records->count / PIN(players, 1, 4);
        long start = g_485600 * count;
        long limit = (long)(count * g_4670fc);
        byte *structure = (byte *)g_4e0348;
        real radius = MAX(MAX(((s_extent const *)(state + 8))->width, ((s_extent const *)(state + 8))->height), ((s_extent const *)(state + 8))->depth);
        s_sphere_plane_volume *nearby[32];
        if (((s_volume_list const *)(structure + 0x8c))->count > 0)
        {
            for (long i = 0; i < ((s_volume_list const *)(structure + 0x8c))->count; ++i)
            {
                s_sphere_plane_volume *volume = &((s_volume_list const *)(structure + 0x8c))->volumes[i];
                real dx = volume->center.x - g_485618.position.x;
                real dy = volume->center.y - g_485618.position.y;
                real dz = volume->center.z - g_485618.position.z;
                real combined = volume->radius + radius;
                real distance = dz * dz + dy * dy + dx * dx;
                if (distance < combined * combined)
                    nearby[nearby_count++] = volume;
            }
        }
        long active = 0;
        for (long j = start; j < start + count; ++j)
        {
            s_38450_vertex *vertex = records->vertices + j;
            s_38450_particle *particle = records->particles + j;
            if (particle->age >= 0.0f)
            {
                particle->age += g_509418;
                real drift = *(real *)(definition + 0xa8);
                {
                    real *jitter = &particle->jitter_z;
                    real varied = particle->jitter_z;
                    varied += random_real_range_28580(-1.0f, 1.0f) * drift;
                    *jitter = PIN(varied, -1.0f, 1.0f);
                }
                {
                    real *jitter = &particle->jitter_x;
                    real varied = particle->jitter_x;
                    varied += random_real_range_28580(-1.0f, 1.0f) * drift;
                    *jitter = PIN(varied, -1.0f, 1.0f);
                }
                {
                    real *jitter = &particle->jitter_y;
                    real varied = particle->jitter_y;
                    varied += random_real_range_28580(-1.0f, 1.0f) * drift;
                    *jitter = PIN(varied, -1.0f, 1.0f);
                }
                vector3f force;
                force.i = ((vector3f const *)(definition + 0x90))->i * particle->jitter_x + ((vector3f const *)(definition + 0x30))->i;
                force.j = ((vector3f const *)(definition + 0x90))->j * particle->jitter_y + ((vector3f const *)(definition + 0x30))->j;
                real scale = ((vector3f const *)(definition + 0x90))->k * particle->jitter_z;
                force.k = scale + ((vector3f const *)(definition + 0x30))->k;
                vector3f accel;
                if (particle->lifetime > 0.0001f)
                {
                    real inverse = 1.0f / particle->lifetime;
                    accel.i = inverse * force.i;
                    accel.j = inverse * force.j;
                    accel.k = inverse * force.k;
                }
                else
                {
                    real life = random_real_range_28580(0.1f, 0.8f);
                    scale = 1.0f / life;
                    particle->lifetime = life;
                    accel.i = scale * force.i;
                    accel.j = scale * force.j;
                    accel.k = scale * force.k;
                }
                accel.k -= *(real *)(definition + 0x9c);
                real delta = g_509418;
                vector3f_add_scaled(&particle->velocity, &accel, delta, &particle->velocity);
                real magnitude = length_sq3f(&particle->velocity);
                if (magnitude > *(real *)(state + 0x18) * *(real *)(state + 0x18) && magnitude > 9.99999905104687e-09f)
                {
                    real scale = particle_inverse_sqrt(magnitude);
                    scale *= *(real *)(state + 0x18);
                    particle->velocity.i *= scale;
                    particle->velocity.j *= scale;
                    particle->velocity.k *= scale;
                }
                point_offset_along_vector(&vertex->position, &particle->velocity, delta, &vertex->position);
                point3f local;
                transform_point((transform4x3f const *)g_48568c, &vertex->position, &local);
                if (extent.width > 0.0001f && extent.height > 0.0001f && extent.depth > 0.0001f)
                {
                    local.x /= extent.width;
                    local.x -= (long)local.x;
                    bool wrapped = false;
                    if (local.x < -0.5f) { local.x += 1.0f; wrapped = true; }
                    else if (local.x > 0.5f) { local.x -= 1.0f; wrapped = true; }
                    local.x *= extent.width;
                    local.y /= extent.height;
                    local.y -= (long)local.y;
                    if (local.y < -0.5f) { local.y += 1.0f; wrapped = true; }
                    else if (local.y > 0.5f) { local.y -= 1.0f; wrapped = true; }
                    local.y *= extent.height;
                    if (local.z < 0.0f - extent.depth) wrapped = true;
                    local.z /= extent.depth;
                    local.z -= (long)local.z;
                    if (local.z > 0.0f) { local.z -= 1.0f; wrapped = true; }
                    local.z *= extent.depth;
                    if (!wrapped)
                    {
                        if (*(short *)(state + 0x6c) != 2)
                        {
                            real distance = local.z * local.z + local.y * local.y + local.x * local.x;
                            if (0.04000000283122063f > distance)
                            {
                                real ratio = distance * 24.999998092651367f;
                                vertex->color = ((long)(ratio * fade * 256.0f) << 24) | 0xffffff;
                            }
                        }
                    }
                    else
                    {
                        transform_point(&g_4856c0, &local, &vertex->position);
                    }
                }
                bool inside = false;
                real exclusion = *(real *)(state + 0x14);
                if (exclusion > 0.0f)
                {
                    real dx = g_485618.position.x - vertex->position.x;
                    real dy = g_485618.position.y - vertex->position.y;
                    real dz = g_485618.position.z - vertex->position.z;
                    real distance = dz * dz + dy * dy + dx * dx;
                    if (distance < exclusion * exclusion)
                        inside = true;
                }
                if (!inside)
                {
                    for (long k = 0; k < nearby_count; ++k)
                    {
                        if (function_38390(&vertex->position, nearby[k]))
                        {
                            inside = true;
                            break;
                        }
                    }
                }
                if (active <= limit && !inside) ++active;
                else particle->age = -1.0f;
            }
            else if (active < limit)
            {
                vertex->color = 0xffffffff;
                real r = random_real_28580();
                particle->lifetime = r * (*(real *)(state + 0x20) - *(real *)(state + 0x1c)) + *(real *)(state + 0x1c);
                r = random_real_28580();
                particle->velocity.i = r * ((vector3f const *)(state + 0x30))->i;
                r = random_real_28580();
                particle->velocity.j = r * ((vector3f const *)(state + 0x30))->j;
                r = random_real_28580();
                particle->velocity.k = r * ((vector3f const *)(state + 0x30))->k;
                r = random_real_28580();
                vertex->size = r * (*(real *)(state + 0x28) - *(real *)(state + 0x24)) + *(real *)(state + 0x24);
                particle->age = 0.0f;
                vertex->position.x = random_real_range_28580(-1.0f, 1.0f) * extent.depth + camera.x;
                vertex->position.y = random_real_range_28580(-1.0f, 1.0f) * extent.width + camera.y;
                vertex->position.z = random_real_range_28580(-1.0f, 1.0f) * extent.height + camera.z;
                particle->jitter_x = random_real_range_28580(-1.0f, 1.0f);
                particle->jitter_y = random_real_range_28580(-1.0f, 1.0f);
                particle->jitter_z = random_real_range_28580(-1.0f, 1.0f);
            }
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
