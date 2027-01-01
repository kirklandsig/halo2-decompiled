/* port/graphics/vulkan/corners_wide.h: writes a triangle's three corners and record to the buffer
   using SSE, 160 floats in all. Start at port_vk_record_each for a draw and port_vk_record_wide
   for one triangle. host/wide_test.c checks that every float the shader uses matches
   port_vk_record_one (corners.h) bit for bit.
   Part of graphics_vulkan.c.

   - Use one lane per corner for positions. Compute the area in double precision so the products
     of step differences (each difference below 2^25) and their difference are exact.
   - The shader computes the texture level at each pixel. For the notes (port_pixel_counts.past_level0),
     count triangles with a flat stage whose triangle level exceeds 0.25. For that count, measure the
     change in texture coordinates in texels across one pixel in x and in y. The larger of the
     two squared lengths is rho. Compare it with a cached threshold to avoid taking a logarithm
     for each triangle.
   - Prefetch the ten cache lines of a triangle PORT_VK_RECORD_AHEAD triangles ahead.

   Use port_vk_record_one for the whole draw unless both x87 and SSE round to nearest.
   It also handles individual triangles with equal w values, any nonpositive w, a window
   coordinate outside (-32768, 32768), or a NaN in the 1/w or texture planes. */

/* The four-lane loads of three coordinates also read the next field's first float.
   Check the layout used by those loads and the overlapping stores in port_vk_corner_z_plane. */
typedef char port_vk_triangle_layout[offsetof(struct port_triangle, x) == 0 &&
	offsetof(struct port_triangle, y) == 3 * sizeof(float) && offsetof(struct port_triangle, z) == 6 * sizeof(float) &&
	offsetof(struct port_triangle, w) == 9 * sizeof(float) &&
	offsetof(struct port_triangle, color) == 12 * sizeof(float) &&
	offsetof(struct port_triangle, specular) == 24 * sizeof(float) &&
	offsetof(struct port_triangle, texture) == 36 * sizeof(float) &&
	offsetof(struct port_triangle, fog) == 84 * sizeof(float) ? 1 : -1];
/* The same check for the places in the buffer that port_vk_wide_corners and port_vk_wide_record
   write, several of them in one store. */
typedef char port_vk_record_layout[PORT_PIXEL_CORNER_FLOATS == 32 && PORT_PIXEL_CORNER_W == 3 &&
	PORT_PIXEL_CORNER_COLOR == 4 && PORT_PIXEL_CORNER_SPECULAR == 8 && PORT_PIXEL_CORNER_TEXTURE == 12 &&
	PORT_PIXEL_CORNER_FOG == 28 && PORT_PIXEL_CORNER_OVER_W == 29 && PORT_PIXEL_CORNER_X == 30 &&
	PORT_PIXEL_CORNER_Y == 31 && PORT_PIXEL_RECORD_FLOATS == 64 && PORT_PIXEL_RECORD_LODS == 0 &&
	PORT_PIXEL_RECORD_PLANE == 4 && PORT_PIXEL_RECORD_FIRST == 9 && PORT_PIXEL_RECORD_THROUGH_W == 10 &&
	PORT_PIXEL_RECORD_OVER_AREA == 11 && PORT_PIXEL_RECORD_LOD_PLANES == 12 && PORT_PIXEL_RECORD_Z_PLANE == 60 ? 1 : -1];

/* Does this stage count as reading past level 0? port_pixel_lods uses 0.25
   for level 0 under the minifying filter (graphics_pixel.c). */
static int port_vk_past_at(float rho, float const numbers[PORT_LOD_FIELDS])
{
	return port_stage_lod(rho, rho == 0.0f ? -INFINITY : 0.5f * log2f(rho), numbers) > 0.25f;
}

/* Finds the smallest rho at which the stage counts as reading past level 0. Returns 0 if every rho passes
   and sets *never if none passes. The test is monotonic, so a binary search of the float bits works.
   The cache omits the first two numbers because they only scale rho. */
static float port_vk_past_from(float const numbers[PORT_LOD_FIELDS], int *never)
{
	static struct { float numbers[PORT_LOD_FIELDS - PORT_LOD_BIAS]; float from; int never, used; } kept[16];
	DWORD bias, last;
	unsigned slot;
	memcpy(&bias, &numbers[PORT_LOD_BIAS], sizeof(bias));
	memcpy(&last, &numbers[PORT_LOD_LAST], sizeof(last));
	slot = ((bias >> 20) ^ (bias >> 12) ^ (last >> 19) ^ (numbers[PORT_LOD_MIP_LINEAR] > 0.5f ? 5u : 0)) & 15u;
	if (!kept[slot].used || memcmp(kept[slot].numbers, numbers + PORT_LOD_BIAS, sizeof(kept[slot].numbers)) != 0)
	{
		DWORD low = 0, high = 0x7f800000u;   /* the bits of 0 and of infinity */
		memcpy(kept[slot].numbers, numbers + PORT_LOD_BIAS, sizeof(kept[slot].numbers));
		kept[slot].used = 1;
		kept[slot].never = !port_vk_past_at(INFINITY, numbers);
		if (port_vk_past_at(0.0f, numbers))
			high = 0;
		while (high - low > 1)
		{
			DWORD middle = low + (high - low) / 2;
			float rho;
			memcpy(&rho, &middle, sizeof(rho));
			if (port_vk_past_at(rho, numbers))
				high = middle;
			else
				low = middle;
		}
		memcpy(&kept[slot].from, &high, sizeof(high));
	}
	*never = kept[slot].never;
	return kept[slot].from;
}

/* Returns the stages that need planes for a perspective triangle. */
PORT_VK_INLINE DWORD port_vk_perspective_mask(struct port_vk_record_stages const *stages)
{
	return stages->flat_on | stages->needs;
}

/* Prepares the texture stage masks and resets the triangle counts for one draw.
   Enables the wide writer only if requested and both x87 and SSE round to nearest.
   For that writer, it also computes the shared plane mask, texture levels and
   thresholds for counting triangles that read past level 0. */
static void port_vk_recording_begin(struct port_vk_recording *draw, struct port_pixel_state const *pixel,
	int shape_depth, int wide)
{
	DWORD stage;
	draw->pixel = pixel;
	draw->shape_depth = shape_depth;
	port_vk_record_stages_of(pixel, &draw->stages);
	draw->past_level0 = draw->wide_triangles = draw->one_triangles = 0;
	/* the wide form's conversion to steps is lrintf's where both units
	   round to the nearest */
	draw->wide = wide && port_raster_both_nearest();
	if (!draw->wide)
		return;
	draw->make = port_vk_perspective_mask(&draw->stages);
	draw->past_always = 0;
	draw->past_stages = 0;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		float numbers[PORT_LOD_FIELDS], from;
		int never;
		draw->lods[stage] = 0.0f;
		if (!(draw->stages.flat_on & (1u << stage)))
			continue;
		draw->lods[stage] = -1.0f;   /* the shader computes this stage's level at each pixel */
		port_stage_lod_numbers(&pixel->samplers[stage], numbers);
		if (!(numbers[PORT_LOD_MIP_READS] > 0.5f))
			continue;   /* it reads level 0 alone */
		from = port_vk_past_from(numbers, &never);
		if (never)
			continue;
		if (from == 0.0f)
			draw->past_always = 1;
		else
		{
			struct port_vk_past_stage *past = &draw->past[draw->past_stages++];
			past->stage = stage;
			past->scale[0] = past->scale[2] = numbers[PORT_LOD_U_SCALE];
			past->scale[1] = past->scale[3] = numbers[PORT_LOD_V_SCALE];
			past->from = from;
		}
	}
}

#define PORT_VK_SPLAT(v, lane) _mm_shuffle_ps((v), (v), _MM_SHUFFLE(lane, lane, lane, lane))
#define PORT_VK_WIDE static inline __attribute__((always_inline))

/* Lanes 0 to 2 hold the three corners' x, y, z, w and fog values. Lane 3 is unused.
   Colors and texture coordinates stay in the source triangle or vertex array.
   The wide writer gathers indexed corners directly from the vertices (port_vulkan_pixel_draw_places).
   The z-plane calculation and the fallback writer still use a port_triangle. */
struct port_vk_corners
{
	__m128 x, y, z, w, fog;
	float const *color[3], *specular[3], *texture[3];
};

/* The fourth lane lands on the next row's first corner. Write the rows in order.
   port_triangle_z_plane reads only x, y and z, so the last spare lane can land on w. */
PORT_VK_WIDE void port_vk_corner_z_plane(struct port_vk_corners const *from, struct port_pixel_state const *pixel,
	float plane[5])
{
	struct port_triangle places;
	_mm_storeu_ps(places.x, from->x);
	_mm_storeu_ps(places.y, from->y);
	_mm_storeu_ps(places.z, from->z);
	port_triangle_z_plane(&places, pixel, plane);
}

typedef char port_vk_vertex_layout[offsetof(struct port_vertex_out, x) == 0 &&
	offsetof(struct port_vertex_out, w) == 3 * sizeof(float) &&
	offsetof(struct port_vertex_out, color) == 4 * sizeof(float) &&
	offsetof(struct port_vertex_out, specular) == 8 * sizeof(float) &&
	offsetof(struct port_vertex_out, texture) == 12 * sizeof(float) &&
	offsetof(struct port_vertex_out, fog) == 28 * sizeof(float) ? 1 : -1];

/* Load the three corners into lanes 0 to 2 and point to their colors and texture coordinates. */
PORT_VK_WIDE void port_vk_corners_of_triangle(struct port_triangle const *triangle,
	struct port_vk_corners *out)
{
	__m128 fog;
	int i;
	out->x = _mm_loadu_ps(triangle->x);
	out->y = _mm_loadu_ps(triangle->y);
	out->z = _mm_loadu_ps(triangle->z);
	out->w = _mm_loadu_ps(triangle->w);
	/* Fog ends the triangle. Start one float early to keep the load inside it. */
	memcpy(&fog, (unsigned char const *)triangle + offsetof(struct port_triangle, fog) - sizeof(float), sizeof(fog));
	out->fog = _mm_shuffle_ps(fog, fog, _MM_SHUFFLE(3, 3, 2, 1));
	for (i = 0; i < 3; i++)
	{
		out->color[i] = triangle->color[i];
		out->specular[i] = triangle->specular[i];
		out->texture[i] = triangle->texture[i][0];
	}
}

/* Gather the same inputs from the three vertices named by the draw. */
PORT_VK_WIDE void port_vk_corners_of_places(struct port_vertex_out const *vertices,
	unsigned const place[3], struct port_vk_corners *out)
{
	__m128 a, b, c, d = _mm_setzero_ps();
	int i;
	a = _mm_loadu_ps(&vertices[place[0]].x);
	b = _mm_loadu_ps(&vertices[place[1]].x);
	c = _mm_loadu_ps(&vertices[place[2]].x);
	_MM_TRANSPOSE4_PS(a, b, c, d);
	out->x = a;
	out->y = b;
	out->z = c;
	out->w = d;
	out->fog = _mm_movelh_ps(_mm_unpacklo_ps(_mm_load_ss(&vertices[place[0]].fog), _mm_load_ss(&vertices[place[1]].fog)),
		_mm_load_ss(&vertices[place[2]].fog));
	for (i = 0; i < 3; i++)
	{
		out->color[i] = vertices[place[i]].color;
		out->specular[i] = vertices[place[i]].specular;
		out->texture[i] = vertices[place[i]].texture[0];
	}
}

/* Copies one corner's color, specular color and texture coordinates unchanged. */
PORT_VK_WIDE void port_vk_copy_colors_and_texcoords(struct port_vk_corners const *from, int i, float *corner)
{
	_mm_storeu_ps(corner + PORT_PIXEL_CORNER_COLOR, _mm_loadu_ps(from->color[i]));
	_mm_storeu_ps(corner + PORT_PIXEL_CORNER_SPECULAR, _mm_loadu_ps(from->specular[i]));
	_mm_storeu_ps(corner + PORT_PIXEL_CORNER_TEXTURE, _mm_loadu_ps(from->texture[i]));
	_mm_storeu_ps(corner + PORT_PIXEL_CORNER_TEXTURE + 4, _mm_loadu_ps(from->texture[i] + 4));
	_mm_storeu_ps(corner + PORT_PIXEL_CORNER_TEXTURE + 8, _mm_loadu_ps(from->texture[i] + 8));
	_mm_storeu_ps(corner + PORT_PIXEL_CORNER_TEXTURE + 12, _mm_loadu_ps(from->texture[i] + 12));
}

/* what the steps below share of a triangle, a lane a corner */
struct port_vk_wide
{
	__m128 fx, fy;                /* corner positions less a half, as the planes take them */
	__m128i step_x, step_y;       /* the same in the rasterizer's steps */
	__m128 over;                  /* one over each w, and over the size of the area in steps */
	float area_sign;
	float corners_z;              /* the corners' z on the card (port_vk_one_corners_z) */
	/* the planes' shared numbers, each in all four lanes: the edges (of corners 0 and 1, and of 2 and 0), one over
	   the denominator, one over each corner's w */
	__m128 dx01, dx20, dy01, dy20, inverse, over_w[3];
};

enum { PORT_VK_ALL_CORNERS = 7, PORT_VK_ADJACENT_PAIRS = 3 };

/* Did all three corners pass the comparison? Ignore the spare fourth lane. */
PORT_VK_WIDE int port_vk_all_corners(__m128 comparison)
{
	return (_mm_movemask_ps(comparison) & PORT_VK_ALL_CORNERS) == PORT_VK_ALL_CORNERS;
}

/* Tells whether all three corners have the same w. Corner 0 against 1 and 1 against 2 is enough for that. */
PORT_VK_WIDE int port_vk_equal_w(__m128 w)
{
	__m128 const next = _mm_shuffle_ps(w, w, _MM_SHUFFLE(3, 0, 2, 1));
	return (_mm_movemask_ps(_mm_cmpeq_ps(w, next)) & PORT_VK_ADJACENT_PAIRS) == PORT_VK_ADJACENT_PAIRS;
}

/* whether every w is above 0, not all three the same (port_triangle_perspective), and every place within
   port_vk_from_step's reach */
PORT_VK_WIDE int port_vk_wide_fits(struct port_vk_corners const *from)
{
	__m128 const magnitude_mask = _mm_castsi128_ps(_mm_set1_epi32(0x7fffffff));
	__m128 const limit = _mm_set1_ps(PORT_VK_SNAP_LIMIT), w = from->w;
	__m128 const near = _mm_and_ps(_mm_cmplt_ps(_mm_and_ps(from->x, magnitude_mask), limit),
		_mm_cmplt_ps(_mm_and_ps(from->y, magnitude_mask), limit));
	return port_vk_all_corners(_mm_and_ps(_mm_cmpgt_ps(w, _mm_setzero_ps()), near)) && !port_vk_equal_w(w);
}

/* Works out the corners' places in steps (port_raster_snap_corners), and one over each w and over the area's size in
   those steps, in one division. The area is (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0).
   across and down hold each corner's steps less the first corner's. products holds the area's two products, one a lane.
   last holds the third w and the area's size. The division's four lanes are w0, w1, w2 and the area's size. */
PORT_VK_WIDE void port_vk_wide_steps(struct port_vk_corners const *from, struct port_vk_wide *t)
{
	__m128 const half = _mm_set1_ps(0.5f), step = _mm_set1_ps((float)PORT_RASTER_STEP), w = from->w;
	__m128 const three = _mm_castsi128_ps(_mm_setr_epi32(-1, -1, -1, 0));
	__m128 const x = _mm_and_ps(from->x, three), y = _mm_and_ps(from->y, three);
	__m128i across, down;
	__m128d products, area;
	__m128 last;
	t->fx = _mm_and_ps(_mm_sub_ps(x, half), three);
	t->fy = _mm_and_ps(_mm_sub_ps(y, half), three);
	t->step_x = _mm_cvtps_epi32(_mm_mul_ps(t->fx, step));
	t->step_y = _mm_cvtps_epi32(_mm_mul_ps(t->fy, step));
	across = _mm_sub_epi32(t->step_x, _mm_shuffle_epi32(t->step_x, _MM_SHUFFLE(0, 0, 0, 0)));
	down = _mm_sub_epi32(t->step_y, _mm_shuffle_epi32(t->step_y, _MM_SHUFFLE(0, 0, 0, 0)));
	products = _mm_mul_pd(_mm_cvtepi32_pd(_mm_shuffle_epi32(across, _MM_SHUFFLE(3, 3, 2, 1))),
		_mm_cvtepi32_pd(_mm_shuffle_epi32(down, _MM_SHUFFLE(3, 3, 1, 2))));
	area = _mm_sub_sd(products, _mm_unpackhi_pd(products, products));
	t->area_sign = _mm_comilt_sd(area, _mm_setzero_pd()) ? -1.0f : 1.0f;
	last = _mm_cvtsd_ss(_mm_setzero_ps(), _mm_andnot_pd(_mm_set_sd(-0.0), area));
	last = _mm_shuffle_ps(w, last, _MM_SHUFFLE(0, 0, 2, 2));
	t->over = _mm_div_ps(_mm_set1_ps(1.0f), _mm_shuffle_ps(w, last, _MM_SHUFFLE(2, 0, 1, 0)));
}

/* Computes the edge differences, reciprocal denominator and three 1/w values that the planes
   share. Each value fills all four lanes. The arithmetic follows graphics_planes.c. */
PORT_VK_WIDE void port_vk_wide_edges(struct port_vk_wide *t)
{
	__m128 const none = _mm_setzero_ps();
	__m128 const dx = _mm_sub_ps(t->fx, _mm_shuffle_ps(t->fx, t->fx, _MM_SHUFFLE(3, 0, 2, 1)));
	__m128 const dy = _mm_sub_ps(t->fy, _mm_shuffle_ps(t->fy, t->fy, _MM_SHUFFLE(3, 0, 2, 1)));
	__m128 twice;
	t->dx01 = PORT_VK_SPLAT(dx, 0);
	t->dx20 = PORT_VK_SPLAT(dx, 2);
	t->dy01 = PORT_VK_SPLAT(dy, 0);
	t->dy20 = PORT_VK_SPLAT(dy, 2);
	twice = _mm_sub_ps(_mm_mul_ps(t->dx01, t->dy20), _mm_mul_ps(t->dx20, t->dy01));
	t->inverse = _mm_comineq_ss(twice, none) ? _mm_div_ss(_mm_set1_ps(1.0f), twice) : none;
	t->inverse = PORT_VK_SPLAT(t->inverse, 0);
	t->over_w[0] = PORT_VK_SPLAT(t->over, 0);
	t->over_w[1] = PORT_VK_SPLAT(t->over, 1);
	t->over_w[2] = PORT_VK_SPLAT(t->over, 2);
}

/* Writes the four texture coordinate planes for one stage directly into the record.
   It follows the steps in port_vk_planes_four. Each returned lane has all bits set if any
   of that coordinate's three plane values is NaN and all bits clear otherwise. */
PORT_VK_WIDE __m128 port_vk_wide_stage(struct port_vk_corners const *from, struct port_vk_wide const *t, DWORD stage,
	float *to)
{
	__m128 const p0 = _mm_mul_ps(_mm_loadu_ps(from->texture[0] + 4 * stage), t->over_w[0]);
	__m128 const p1 = _mm_mul_ps(_mm_loadu_ps(from->texture[1] + 4 * stage), t->over_w[1]);
	__m128 const p2 = _mm_mul_ps(_mm_loadu_ps(from->texture[2] + 4 * stage), t->over_w[2]);
	__m128 const da01 = _mm_sub_ps(p0, p1), da20 = _mm_sub_ps(p2, p0);
	__m128 const across = _mm_mul_ps(_mm_sub_ps(_mm_mul_ps(da01, t->dy20), _mm_mul_ps(t->dy01, da20)), t->inverse);
	__m128 const down = _mm_mul_ps(_mm_sub_ps(_mm_mul_ps(da20, t->dx01), _mm_mul_ps(t->dx20, da01)), t->inverse);
	/* each coordinate's three numbers in turn: at the first corner, across, down */
	__m128 const low = _mm_unpacklo_ps(p0, across), high = _mm_unpackhi_ps(p0, across);
	__m128 const middle = _mm_shuffle_ps(low, down, _MM_SHUFFLE(1, 1, 3, 3));
	_mm_storeu_ps(to, _mm_shuffle_ps(low, _mm_shuffle_ps(down, low, _MM_SHUFFLE(2, 2, 0, 0)), _MM_SHUFFLE(2, 0, 1, 0)));
	_mm_storeu_ps(to + 4, _mm_shuffle_ps(middle, high, _MM_SHUFFLE(1, 0, 2, 0)));
	_mm_storeu_ps(to + 8, _mm_shuffle_ps(_mm_shuffle_ps(down, high, _MM_SHUFFLE(2, 2, 2, 2)),
		_mm_shuffle_ps(high, down, _MM_SHUFFLE(3, 3, 3, 3)), _MM_SHUFFLE(2, 0, 2, 0)));
	return _mm_or_ps(_mm_cmpunord_ps(p0, across), _mm_cmpunord_ps(down, down));
}

/* Write the triangle's record. The main plane holds 1/w for texture planes or depth on w,
   otherwise z for depth on z, otherwise zeros. tail packs the fifth plane value with the
   first corner's float offset, the perspective flag and the signed reciprocal of the area.
   Set t->corners_z too, which follows from that plane.
   Return 0 if the 1/w or texture plane calculations produce a NaN. */
PORT_VK_WIDE int port_vk_wide_record(struct port_vk_recording const *draw, struct port_vk_corners const *from,
	struct port_vk_wide *t, float first_corner, float *record)
{
	__m128 plane = _mm_setzero_ps(), z_place = plane, bad = plane;
	__m128 tail = _mm_setr_ps(0.0f, first_corner, 1.0f, _mm_cvtss_f32(PORT_VK_SPLAT(t->over, 3)) * t->area_sign);
	DWORD stage;
	t->corners_z = 0.5f;
	if (draw->make || draw->pixel->depth == PORT_VK_DEPTH_W)
	{
		__m128 const da01 = _mm_sub_ss(t->over_w[0], t->over_w[1]), da20 = _mm_sub_ss(t->over_w[2], t->over_w[0]);
		__m128 const q1 = _mm_mul_ss(_mm_sub_ss(_mm_mul_ss(da01, t->dy20), _mm_mul_ss(t->dy01, da20)), t->inverse);
		__m128 const q2 = _mm_mul_ss(_mm_sub_ss(_mm_mul_ss(da20, t->dx01), _mm_mul_ss(t->dx20, da01)), t->inverse);
		plane = _mm_movelh_ps(_mm_unpacklo_ps(t->over_w[0], q1), _mm_unpacklo_ps(q2, t->fx));
		bad = _mm_cmpunord_ps(plane, plane);
		tail = _mm_move_ss(tail, t->fy);
		if (draw->pixel->depth == PORT_VK_DEPTH_W)
		{
			float const over[3] = { _mm_cvtss_f32(t->over_w[0]), _mm_cvtss_f32(q1), _mm_cvtss_f32(q2) };
			t->corners_z = port_vk_nearest(over, _mm_cvtss_f32(t->dx01), _mm_cvtss_f32(t->dy01), _mm_cvtss_f32(t->dx20),
				_mm_cvtss_f32(t->dy20), draw->pixel->depth_offset ? draw->pixel->depth_offset_units : 0.0f);
		}
	}
	if (draw->pixel->depth != PORT_VK_DEPTH_W && draw->shape_depth == PORT_VK_DEPTH_Z)
	{
		float z_plane[5];
		port_vk_corner_z_plane(from, draw->pixel, z_plane);
		z_place = _mm_and_ps(_mm_loadu_ps(z_plane), _mm_castsi128_ps(_mm_setr_epi32(-1, -1, -1, 0)));
		if (!draw->make)
		{
			plane = _mm_loadu_ps(z_plane);
			tail = _mm_move_ss(tail, _mm_load_ss(z_plane + 4));
		}
	}
	_mm_storeu_ps(record + PORT_PIXEL_RECORD_LODS, _mm_loadu_ps(draw->lods));
	_mm_storeu_ps(record + PORT_PIXEL_RECORD_PLANE, plane);
	_mm_storeu_ps(record + PORT_PIXEL_RECORD_PLANE + 4, tail);
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		if (draw->make & (1u << stage))
			bad = _mm_or_ps(bad, port_vk_wide_stage(from, t, stage,
				record + PORT_PIXEL_RECORD_LOD_PLANES + PORT_VK_STAGE_PLANE_FLOATS * stage));
	_mm_storeu_ps(record + PORT_PIXEL_RECORD_Z_PLANE, z_place);
	return !_mm_movemask_ps(bad);
}

/* Returns 1 if any flat texture stage makes this triangle count as reading past
   level 0. Measure the change in texels across one pixel as port_triangle_texture_planes
   and port_pixel_lods do. Compare rho with the smallest value that qualifies for
   that stage, unless a stage always qualifies. */
PORT_VK_WIDE int port_vk_wide_past(struct port_vk_recording const *draw, struct port_vk_corners const *from,
	struct port_vk_wide const *t)
{
	int is_past = draw->past_always;
	unsigned i;
	for (i = 0; !is_past && i < draw->past_stages; i++)
	{
		struct port_vk_past_stage const *past = &draw->past[i];
		DWORD const at = 4 * past->stage;
		__m128 const t0 = _mm_castsi128_ps(_mm_loadl_epi64((__m128i const *)(void const *)(from->texture[0] + at)));
		__m128 const t1 = _mm_castsi128_ps(_mm_loadl_epi64((__m128i const *)(void const *)(from->texture[1] + at)));
		__m128 const t2 = _mm_castsi128_ps(_mm_loadl_epi64((__m128i const *)(void const *)(from->texture[2] + at)));
		__m128 const da01 = _mm_sub_ps(t0, t1), da20 = _mm_sub_ps(t2, t0);
		/* across x in the first two lanes, across y in the others */
		__m128 const left = _mm_mul_ps(_mm_movelh_ps(da01, da20), _mm_movelh_ps(t->dy20, t->dx01));
		__m128 const right = _mm_mul_ps(_mm_movelh_ps(t->dy01, t->dx20), _mm_movelh_ps(da20, da01));
		__m128 const texels = _mm_mul_ps(_mm_mul_ps(_mm_sub_ps(left, right), t->inverse), _mm_loadu_ps(past->scale));
		__m128 const squares = _mm_mul_ps(texels, texels);
		__m128 const sums = _mm_add_ps(squares, _mm_shuffle_ps(squares, squares, _MM_SHUFFLE(2, 3, 0, 1)));
		/* the larger as a > b ? a : b gives it */
		is_past = _mm_comige_ss(_mm_max_ss(sums, _mm_movehl_ps(sums, sums)), _mm_set_ss(past->from));
	}
	return is_past;
}

/* Writes the three corners to the buffer. For the card, convert x and y from rasterizer steps to window
   coordinates, divide by half the viewport size and multiply by w. Multiply the corner depth by w too.
   Each corner also carries its colors, texture coordinates, fog factor, 1/w and position in steps. */
PORT_VK_WIDE void port_vk_wide_corners(struct port_vk_corners const *from, struct port_vk_wide const *t, float *out)
{
	__m128 const half = _mm_set1_ps(0.5f), step = _mm_set1_ps(1.0f / (float)PORT_RASTER_STEP), w = from->w;
	__m128 const scale = _mm_set1_ps(1.0f / (float)PORT_HOST_VIEWPORT_HALF);
	__m128 const sx = _mm_cvtepi32_ps(t->step_x), sy = _mm_cvtepi32_ps(t->step_y);
	__m128 x = _mm_mul_ps(_mm_mul_ps(_mm_add_ps(_mm_mul_ps(sx, step), half), scale), w);
	__m128 y = _mm_mul_ps(_mm_mul_ps(_mm_add_ps(_mm_mul_ps(sy, step), half), scale), w);
	__m128 z = _mm_mul_ps(_mm_set1_ps(t->corners_z), w), last = w;
	__m128 fog = from->fog, over = t->over, place_x = sx, place_y = sy;
	__m128 place[3], rest[3];
	int i;
	_MM_TRANSPOSE4_PS(x, y, z, last);
	place[0] = x;
	place[1] = y;
	place[2] = z;
	_MM_TRANSPOSE4_PS(fog, over, place_x, place_y);
	rest[0] = fog;
	rest[1] = over;
	rest[2] = place_x;
	for (i = 0; i < 3; i++, out += PORT_PIXEL_CORNER_FLOATS)
	{
		_mm_storeu_ps(out, place[i]);
		port_vk_copy_colors_and_texcoords(from, i, out);
		_mm_storeu_ps(out + PORT_PIXEL_CORNER_FOG, rest[i]);
	}
}

/* Write one triangle and set *is_past if any stage counts as reading past level 0.
   Return 0 if the caller must rewrite the triangle with port_vk_record_one. */
PORT_VK_WIDE int port_vk_record_wide(struct port_vk_recording const *draw, struct port_vk_corners const *from,
	float *out, float first_corner, int *is_past)
{
	struct port_vk_wide t;
	if (!port_vk_wide_fits(from))
		return 0;
	port_vk_wide_steps(from, &t);
	port_vk_wide_edges(&t);
	if (!port_vk_wide_record(draw, from, &t, first_corner, out + PORT_PIXEL_RECORD))
		return 0;
	*is_past = port_vk_wide_past(draw, from, &t);
	port_vk_wide_corners(from, &t, out);
	return 1;
}

/* Prefetch one 64-byte cache line at a time. Distances of 3 to 12 triangles took
   the same time. Stop before the lines ahead could fall outside the buffer. */
enum { PORT_VK_RECORD_AHEAD = 6, PORT_VK_CACHE_LINE_FLOATS = 64 / sizeof(float) };

/* Write count triangles at corners, 160 floats each. first_float is the offset
   of corners in floats from the start of this ring part. If triangles is NULL,
   places gives three indices into vertices for each triangle. */
PORT_VK_WIDE void port_vk_record_each(struct port_vk_recording *draw,
	struct port_triangle const *triangles, struct port_vertex_out const *vertices, unsigned const (*places)[3],
	unsigned count, float *corners, size_t first_float)
{
	unsigned t, pasts = 0, wide = 0;
	for (t = 0; t < count; t++, corners += PORT_PIXEL_TRIANGLE_FLOATS)
	{
		float const first_corner = (float)(first_float + (size_t)t * PORT_PIXEL_TRIANGLE_FLOATS);
		int line, wrote_wide = 0, is_past = 0;
		if (count - t > PORT_VK_RECORD_AHEAD)
			for (line = 0; line < PORT_PIXEL_TRIANGLE_FLOATS; line += PORT_VK_CACHE_LINE_FLOATS)
				_mm_prefetch((char const *)(corners + PORT_VK_RECORD_AHEAD * PORT_PIXEL_TRIANGLE_FLOATS + line), _MM_HINT_T0);
		if (draw->wide)
		{
			struct port_vk_corners from;
			if (triangles)
				port_vk_corners_of_triangle(triangles, &from);
			else
				port_vk_corners_of_places(vertices, *places, &from);
			wrote_wide = port_vk_record_wide(draw, &from, corners, first_corner, &is_past);
		}
		if (wrote_wide)
		{
			wide++;
			pasts += (unsigned)is_past;
		}
		else if (triangles)
			port_vk_record_one(draw, triangles, corners, first_corner);
		else
		{
			struct port_triangle written;
			port_triangle_of_places(&written, vertices, *places);
			port_vk_record_one(draw, &written, corners, first_corner);
		}
		if (triangles)
			triangles++;
		else
			places++;
	}
	draw->past_level0 += pasts;
	draw->wide_triangles += wide;
	draw->one_triangles += count - wide;
}

static __attribute__((noinline)) void port_vk_record_triangles(struct port_vk_recording *draw,
	struct port_triangle const *triangles, unsigned count, float *corners, size_t first_float)
{
	port_vk_record_each(draw, triangles, NULL, NULL, count, corners, first_float);
}

static __attribute__((noinline)) void port_vk_record_places(struct port_vk_recording *draw,
	struct port_vertex_out const *vertices, unsigned const (*places)[3], unsigned count, float *corners,
	size_t first_float)
{
	port_vk_record_each(draw, NULL, vertices, places, count, corners, first_float);
}

/* Records a draw for host/wide_test.c. A zero wide forces port_vk_record_one.
   counts[0] counts triangles with a flat stage whose triangle level exceeds 0.25.
   counts[1] counts triangles written by port_vk_record_wide.
   counts[2] counts triangles written by port_vk_record_one.
   counts[3..4] are the active stage mask and the plane mask for perspective triangles. */
void port_vulkan_record_test(struct port_pixel_state const *pixel, int wide, struct port_triangle const *triangles,
	struct port_vertex_out const *vertices, unsigned const (*places)[3], unsigned count, float *corners,
	size_t first_float,
	unsigned long counts[5])
{
	struct port_vk_recording draw;
	port_vk_recording_begin(&draw, pixel, (int)pixel->depth, wide);
	if (triangles)
		port_vk_record_triangles(&draw, triangles, count, corners, first_float);
	else
		port_vk_record_places(&draw, vertices, places, count, corners, first_float);
	counts[0] = draw.past_level0;
	counts[1] = draw.wide_triangles;
	counts[2] = draw.one_triangles;
	counts[3] = draw.stages.on;
	counts[4] = port_vk_perspective_mask(&draw.stages);
}
