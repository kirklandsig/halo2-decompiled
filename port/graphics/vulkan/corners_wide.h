/* port/graphics/vulkan/corners_wide.h: a draw's triangles into the corners' buffer, 160 floats each: the wide form,
   which writes a triangle weighed through 1/w straight from the SSE registers.

   Nearly every triangle of a level's draws is one. Each number written is the one port_vk_record_one (corners.h)
   writes, bit for bit: the same single-precision steps in the same order, a lane a corner. host/wide_test.c holds
   the two against each other.

   - The corners' places in steps, their differences and one over w come from one conversion and one division each.
     The area is taken in double precision, which holds the products of two steps' differences (each below 2^25)
     and their difference whole.
   - The level is asked only whether it is past level 0, for the notes' count: rho against the least rho that is
     (port_vk_past_from), with no logarithm; the shader works the level itself out at each pixel.
   - A record's 40 vectors fill ten whole cache lines, and the buffer is far larger than a processor's caches, so
     each line has to be fetched before it is written: the lines of the triangle PORT_VK_RECORD_AHEAD on are asked
     for as each triangle is written, which takes a third off the time. (Stores past the caches, _mm_stream_ps, took
     three times as long.)

   A triangle goes to port_vk_record_one where it is not weighed through 1/w (or a w is not above 0), a corner's
   place is not within 32,768 pixels (port_vk_from_step), or a number made is not a number; a whole draw does while
   the units do not both round to the nearest. */

/* the layout a triangle is read in, in floats */
typedef char port_vk_triangle_layout[offsetof(struct port_triangle, x) == 0 &&
	offsetof(struct port_triangle, y) == 3 * sizeof(float) && offsetof(struct port_triangle, z) == 6 * sizeof(float) &&
	offsetof(struct port_triangle, w) == 9 * sizeof(float) && offsetof(struct port_triangle, color) == 12 * sizeof(float) &&
	offsetof(struct port_triangle, specular) == 24 * sizeof(float) &&
	offsetof(struct port_triangle, texture) == 36 * sizeof(float) &&
	offsetof(struct port_triangle, fog) == 84 * sizeof(float) ? 1 : -1];
/* and the one it is written in */
typedef char port_vk_record_layout[PORT_PIXEL_CORNER_FLOATS == 32 && PORT_PIXEL_CORNER_W == 3 &&
	PORT_PIXEL_CORNER_COLOR == 4 && PORT_PIXEL_CORNER_SPECULAR == 8 && PORT_PIXEL_CORNER_TEXTURE == 12 &&
	PORT_PIXEL_CORNER_FOG == 28 && PORT_PIXEL_CORNER_OVER_W == 29 && PORT_PIXEL_CORNER_X == 30 &&
	PORT_PIXEL_CORNER_Y == 31 && PORT_PIXEL_RECORD_FLOATS == 64 && PORT_PIXEL_RECORD_LODS == 0 &&
	PORT_PIXEL_RECORD_PLANE == 4 && PORT_PIXEL_RECORD_FIRST == 9 && PORT_PIXEL_RECORD_THROUGH_W == 10 &&
	PORT_PIXEL_RECORD_OVER_AREA == 11 && PORT_PIXEL_RECORD_LOD_PLANES == 12 && PORT_PIXEL_RECORD_Z_PLANE == 60 ? 1 : -1];

/* whether a stage with these eight numbers reads past level 0 at rho, by
   the levels' own steps (graphics_pixel.c's port_pixel_lods) */
static int port_vk_past_at(float rho, float const numbers[8])
{
	return port_stage_lod(rho, rho == 0.0f ? -INFINITY : 0.5f * log2f(rho), numbers) > 0.25f;
}

/* the least rho at which it does, searched for between 0 and infinity:
   port_stage_lod never falls as rho grows. 0 where it does at any rho,
   and *never set where at none. Kept for the numbers met last (the two
   texel scales are not among them: they make rho); a level's materials
   have few */
static float port_vk_past_from(float const numbers[8], int *never)
{
	static struct { float numbers[6]; float from; int never, used; } kept[16];
	DWORD bias, last;
	unsigned slot;
	memcpy(&bias, &numbers[2], sizeof(bias));
	memcpy(&last, &numbers[3], sizeof(last));
	slot = ((bias >> 20) ^ (bias >> 12) ^ (last >> 19) ^ (numbers[7] > 0.5f ? 5u : 0)) & 15u;
	if (!kept[slot].used || memcmp(kept[slot].numbers, numbers + 2, sizeof(kept[slot].numbers)) != 0)
	{
		DWORD low = 0, high = 0x7f800000u;   /* the bits of 0 and of infinity */
		memcpy(kept[slot].numbers, numbers + 2, sizeof(kept[slot].numbers));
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

/* a draw's recording: its stages and, for the wide form, what its
   triangles share */
static void port_vk_recording_begin(struct port_vk_recording *draw, struct port_pixel_state const *pixel,
	int shape_depth, int wide)
{
	DWORD stage;
	unsigned short control;
	draw->pixel = pixel;
	draw->shape_depth = shape_depth;
	port_vk_record_stages_of(pixel, &draw->stages);
	draw->past_level0 = draw->wide_triangles = draw->one_triangles = 0;
	/* the wide form's conversion to steps is lrintf's where both units
	   round to the nearest (graphics_planes.c's port_raster_both_nearest,
	   the start-up's rounding, which the game keeps) */
#if defined(__i386__) || defined(__x86_64__)
	__asm__ __volatile__("fnstcw %0" : "=m"(control));
#else
	control = port_x87_control_word();   /* port/compat/not_x86 */
#endif
	draw->wide = wide && !(control & 0x0c00u) && !(_mm_getcsr() & 0x6000u);
	if (!draw->wide)
		return;
	draw->make = draw->stages.flat_on | draw->stages.needs;
	draw->past_always = 0;
	draw->past_stages = 0;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		float numbers[8], from;
		int never;
		draw->lods[stage] = 0.0f;
		if (!(draw->stages.flat_on & (1u << stage)))
			continue;
		draw->lods[stage] = -1.0f;
		port_stage_lod_numbers(&pixel->samplers[stage], numbers);
		if (!(numbers[5] > 0.5f))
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
			past->scale[0] = past->scale[2] = numbers[0];
			past->scale[1] = past->scale[3] = numbers[1];
			past->from = from;
		}
	}
}

#define PORT_VK_SPLAT(v, lane) _mm_shuffle_ps((v), (v), _MM_SHUFFLE(lane, lane, lane, lane))
#define PORT_VK_WIDE static inline __attribute__((always_inline))

/* a triangle's corners as the wide form reads them: the three places and w's in registers (the
   fourth lane not read), the rest where it lies. They come from a triangle written out
   (port_triangle, the draws a cut touched) or from the draw's vertices with the triangle's three
   numbers among them, so that a draw no cut touches never writes its triangles out */
struct port_vk_corners
{
	__m128 x, y, z, w, fog;
	float const *color[3], *specular[3], *texture[3];
};

typedef char port_vk_vertex_layout[offsetof(struct port_vertex_out, x) == 0 && offsetof(struct port_vertex_out, w) == 3 *
	sizeof(float) && offsetof(struct port_vertex_out, color) == 4 * sizeof(float) &&
	offsetof(struct port_vertex_out, specular) == 8 * sizeof(float) &&
	offsetof(struct port_vertex_out, texture) == 12 * sizeof(float) &&
	offsetof(struct port_vertex_out, fog) == 28 * sizeof(float) ? 1 : -1];

PORT_VK_WIDE void port_vk_corners_of_triangle(struct port_triangle const *triangle,
	struct port_vk_corners *out)
{
	float const *from = (float const *)triangle;
	__m128 fog = _mm_loadu_ps(from + 83);   /* the last three floats, and the one before them */
	int i;
	out->x = _mm_loadu_ps(from);
	out->y = _mm_loadu_ps(from + 3);
	out->z = _mm_loadu_ps(from + 6);
	out->w = _mm_loadu_ps(from + 9);
	out->fog = _mm_shuffle_ps(fog, fog, _MM_SHUFFLE(3, 3, 2, 1));
	for (i = 0; i < 3; i++)
	{
		out->color[i] = from + 12 + 4 * i;
		out->specular[i] = from + 24 + 4 * i;
		out->texture[i] = from + 36 + 16 * i;
	}
}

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

/* a corner's colours and places, as they are */
PORT_VK_WIDE void port_vk_corner_carried(struct port_vk_corners const *from, int i, float *corner)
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
	__m128 x, y;                  /* the corners' places; the fourth lane is 0 */
	__m128 fx, fy;                /* and less a half, as the planes take them */
	__m128i step_x, step_y;       /* the same in the rasteriser's steps */
	__m128 over;                  /* one over each w, and over the size of the area in steps */
	float area_sign;
	/* the planes' shared numbers, each in all four lanes: the edges (of corners 0 and 1, and of 2 and 0), one over
	   the denominator, one over each corner's w */
	__m128 dx01, dx20, dy01, dy20, inverse, over_w[3];
};

/* whether every w is above 0, not all three the same (port_vk_perspective), and every place within
   port_vk_from_step's reach */
PORT_VK_WIDE int port_vk_wide_fits(struct port_vk_corners const *from)
{
	__m128 const size = _mm_castsi128_ps(_mm_set1_epi32(0x7fffffff)), far = _mm_set1_ps(32768.0f), w = from->w;
	__m128 const near = _mm_and_ps(_mm_cmplt_ps(_mm_and_ps(from->x, size), far), _mm_cmplt_ps(_mm_and_ps(from->y, size), far));
	return (_mm_movemask_ps(_mm_and_ps(_mm_cmpgt_ps(w, _mm_setzero_ps()), near)) & 7) == 7 &&
		(_mm_movemask_ps(_mm_cmpeq_ps(w, _mm_shuffle_ps(w, w, _MM_SHUFFLE(3, 0, 2, 1)))) & 3) != 3;
}

/* the corners' places in steps (port_raster_snap_corners), and one over each w and over the area's size in those
   steps, (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0), in one division */
PORT_VK_WIDE void port_vk_wide_steps(struct port_vk_corners const *from, struct port_vk_wide *t)
{
	__m128 const half = _mm_set1_ps(0.5f), step = _mm_set1_ps((float)PORT_RASTER_STEP), w = from->w;
	__m128 const three = _mm_castsi128_ps(_mm_setr_epi32(-1, -1, -1, 0));
	__m128i across, down;
	__m128d products, area;
	__m128 last;
	t->x = _mm_and_ps(from->x, three);
	t->y = _mm_and_ps(from->y, three);
	t->fx = _mm_and_ps(_mm_sub_ps(t->x, half), three);
	t->fy = _mm_and_ps(_mm_sub_ps(t->y, half), three);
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

/* what every plane is worked out with (graphics_planes.c's arithmetic) */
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

/* a stage's planes (port_vk_planes_four's steps), straight to the record. The lanes set where one is not a number */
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

/* The triangle's record. Its plane is that of 1/w (with stages' planes, or the depth on w), of z, or none; the
   plane's fifth number stands before the triangle's own three. 0 where a number is not one */
PORT_VK_WIDE int port_vk_wide_record(struct port_vk_recording const *draw, struct port_vk_corners const *from,
	struct port_vk_wide const *t, float first_corner, float *record)
{
	__m128 plane = _mm_setzero_ps(), z_place = plane, bad = plane;
	__m128 tail = _mm_setr_ps(0.0f, first_corner, 1.0f, _mm_cvtss_f32(PORT_VK_SPLAT(t->over, 3)) * t->area_sign);
	DWORD stage;
	if (draw->make || draw->pixel->depth == 2)
	{
		__m128 const da01 = _mm_sub_ss(t->over_w[0], t->over_w[1]), da20 = _mm_sub_ss(t->over_w[2], t->over_w[0]);
		__m128 const q1 = _mm_mul_ss(_mm_sub_ss(_mm_mul_ss(da01, t->dy20), _mm_mul_ss(t->dy01, da20)), t->inverse);
		__m128 const q2 = _mm_mul_ss(_mm_sub_ss(_mm_mul_ss(da20, t->dx01), _mm_mul_ss(t->dx20, da01)), t->inverse);
		plane = _mm_movelh_ps(_mm_unpacklo_ps(t->over_w[0], q1), _mm_unpacklo_ps(q2, t->fx));
		bad = _mm_cmpunord_ps(plane, plane);
		tail = _mm_move_ss(tail, t->fy);
	}
	if (draw->pixel->depth != 2 && draw->shape_depth == 1)
	{
		struct port_triangle places;      /* (the call reads the corners' x, y and z alone) */
		float z_plane[5];
		_mm_storeu_ps(places.x, t->x);
		_mm_storeu_ps(places.y, t->y);
		_mm_storeu_ps(places.z, from->z);
		port_triangle_z_plane(&places, draw->pixel, z_plane);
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
			bad = _mm_or_ps(bad, port_vk_wide_stage(from, t, stage, record + PORT_PIXEL_RECORD_LOD_PLANES + 12 * stage));
	_mm_storeu_ps(record + PORT_PIXEL_RECORD_Z_PLANE, z_place);
	return !_mm_movemask_ps(bad);
}

/* whether a stage reads past level 0: the flat planes' changes across a pixel in texels
   (port_triangle_texture_planes, port_pixel_lods) against the least rho that does */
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

/* the three corners: the place on the rasteriser's step times w, then what they carry, then the fog factor, one over
   w and the place in steps */
PORT_VK_WIDE void port_vk_wide_corners(struct port_vk_corners const *from, struct port_vk_wide const *t, float *out)
{
	__m128 const half = _mm_set1_ps(0.5f), step = _mm_set1_ps(1.0f / (float)PORT_RASTER_STEP), w = from->w;
	__m128 const scale = _mm_set1_ps(1.0f / (float)PORT_HOST_VIEWPORT_HALF);
	__m128 const sx = _mm_cvtepi32_ps(t->step_x), sy = _mm_cvtepi32_ps(t->step_y);
	__m128 x = _mm_mul_ps(_mm_mul_ps(_mm_add_ps(_mm_mul_ps(sx, step), half), scale), w);
	__m128 y = _mm_mul_ps(_mm_mul_ps(_mm_add_ps(_mm_mul_ps(sy, step), half), scale), w);
	__m128 z = _mm_mul_ps(half, w), last = w;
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
		port_vk_corner_carried(from, i, out);
		_mm_storeu_ps(out + PORT_PIXEL_CORNER_FOG, rest[i]);
	}
}

/* one triangle: 0 where it is port_vk_record_one's (above). *is_past: a stage reads past level 0 */
PORT_VK_WIDE int port_vk_record_wide(struct port_vk_recording const *draw, struct port_vk_corners const *from, float *out,
	float first_corner, int *is_past)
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

/* how many triangles ahead of the one written the buffer's lines are asked for (3 to 12 took the
   same time; past the draw's end they are the next draw's, past the buffer's nothing) */
#define PORT_VK_RECORD_AHEAD 6

/* a draw's triangles into corners (160 floats each), the first of them the
   buffer's float number first_float: from TRIANGLES written out, or (NULL)
   from the draw's vertices and the places of each triangle's corners among
   them */
PORT_VK_WIDE void port_vk_record_each(struct port_vk_recording *draw,
	struct port_triangle const *triangles, struct port_vertex_out const *vertices, unsigned const (*places)[3],
	unsigned count, float *corners, size_t first_float)
{
	unsigned t, pasts = 0, wide = 0;
	for (t = 0; t < count; t++, corners += PORT_PIXEL_TRIANGLE_FLOATS)
	{
		float first_corner = (float)(first_float + (size_t)t * PORT_PIXEL_TRIANGLE_FLOATS);
		struct port_vk_corners from;
		int is_past = 0, line;
		for (line = 0; line < PORT_PIXEL_TRIANGLE_FLOATS; line += 16)
			_mm_prefetch((char const *)(corners + PORT_VK_RECORD_AHEAD * PORT_PIXEL_TRIANGLE_FLOATS + line), _MM_HINT_T0);
		if (triangles)
			port_vk_corners_of_triangle(&triangles[t], &from);
		else
			port_vk_corners_of_places(vertices, places[t], &from);
		if (draw->wide && port_vk_record_wide(draw, &from, corners, first_corner, &is_past))
		{
			wide++;
			pasts += (unsigned)is_past;
		}
		else if (triangles)
			port_vk_record_one(draw, &triangles[t], corners, first_corner);
		else
		{
			struct port_triangle written;
			port_triangle_of_places(&written, vertices, places[t]);
			port_vk_record_one(draw, &written, corners, first_corner);
		}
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
	struct port_vertex_out const *vertices, unsigned const (*places)[3], unsigned count, float *corners, size_t first_float)
{
	port_vk_record_each(draw, NULL, vertices, places, count, corners, first_float);
}

/* for the host test (host/wide_test.c): count triangles of a draw of this
   state into corners, from triangles written out or (NULL) from their places
   among vertices; wide 0: each one number at a time. counts: past level 0,
   written wide, one number at a time, and the masks of the stages on and of
   those whose planes a triangle takes */
void port_vulkan_record_test(struct port_pixel_state const *pixel, int wide, struct port_triangle const *triangles,
	struct port_vertex_out const *vertices, unsigned const (*places)[3], unsigned count, float *corners, size_t first_float,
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
	counts[4] = draw.stages.flat_on | draw.stages.needs;
}
