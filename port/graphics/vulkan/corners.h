/* port/graphics/vulkan/corners.h: a draw's triangles written into the corners' buffer: 160 floats each */

/* ---- the record's planes for the stages read ----

   A triangle's planes of each coordinate over w (struct port_lod_planes) are read by the shader on
   two kinds of stage alone (graphics_shader.c): those a cube map or a dot-product read needs
   (port_pixel_lookup_needs: the planes' needs), and the flat stages whose level is worked out at
   each pixel, on a triangle weighed through 1/w (the planes' stages). So the draw's masks are
   worked out once (port_vk_record_stages_of), and a triangle's planes are made for those stages
   alone, with the steps of the software path's port_triangle_lod_planes in the same order: each
   number is the same, bit for bit. Where one is not a number, that call makes them all.

   The other stages' places in the record are not written; no shader reads them. A stage that takes
   several reads along the slant has its planes on any triangle (the needs have it), and a draw with
   one never goes to that call, which gives such stages by another way. */
/* the draw's masks: the stages on, of them those whose texture is flat (not a cube map's or a dot
   product's read: port_pixel_mode_looks_up), and the stages the reads need at the pixel */
struct port_vk_record_stages
{
	DWORD on, flat_on, needs;
	DWORD spreads;                /* those of the needs that take several reads along the slant, on any triangle */
	int depth_on_w;
};

static void port_vk_record_stages_of(struct port_pixel_state const *pixel, struct port_vk_record_stages *out)
{
	DWORD stage;
	out->on = 0;
	out->flat_on = 0;
	out->spreads = 0;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		if (pixel->samplers[stage].on)
		{
			out->on |= 1u << stage;
			if (port_vk_spread_of(&pixel->samplers[stage], pixel->texture_modes[stage]) > 1)
				out->spreads |= 1u << stage;
			if (!port_pixel_mode_looks_up(pixel->texture_modes[stage]))
				out->flat_on |= 1u << stage;
		}
	out->needs = port_pixel_lookup_needs(pixel->texture_modes, out->on) | out->spreads;
	out->depth_on_w = pixel->depth == 2;
}

/* graphics_raster.c's port_triangle_perspective, in line: the corners'
   w all above 0 and not all the same */
static inline int port_vk_perspective(struct port_triangle const *triangle)
{
	return triangle->w[0] > 0.0f && triangle->w[1] > 0.0f && triangle->w[2] > 0.0f &&
		!(triangle->w[0] == triangle->w[1] && triangle->w[1] == triangle->w[2]);
}

typedef int port_vk_four_bits __attribute__((vector_size(16)));

/* the planes of the stages read (made, a bit a stage): 1 with planes, 0 with none. The steps are
   those of graphics_raster.c's port_lod_planes_four; where a number made is not a number, its
   port_triangle_lod_planes (made: all four stages) */
static int port_vk_record_planes(struct port_triangle const *triangle, struct port_pixel_state const *pixel,
	struct port_vk_record_stages const *draw, struct port_lod_planes *planes, DWORD *made)
{
	DWORD make, stage;
	int through_w;
	planes->stages = port_vk_perspective(triangle) ? draw->flat_on : 0;
	planes->needs = draw->needs;
	make = planes->stages | planes->needs;
	*made = make;
	if (!make)
		return 0;
	through_w = draw->depth_on_w || (triangle->w[0] > 0.0f && triangle->w[1] > 0.0f && triangle->w[2] > 0.0f);
	{
		float fx0 = triangle->x[0] - 0.5f, fx1 = triangle->x[1] - 0.5f, fx2 = triangle->x[2] - 0.5f;
		float fy0 = triangle->y[0] - 0.5f, fy1 = triangle->y[1] - 0.5f, fy2 = triangle->y[2] - 0.5f;
		float dx01 = fx0 - fx1, dy01 = fy0 - fy1, dx20 = fx2 - fx0, dy20 = fy2 - fy0;
		float twice = dx01 * dy20 - dx20 * dy01;
		float inverse = twice != 0.0f ? 1.0f / twice : 0.0f;
		port_vk_four vdx01 = { dx01, dx01, dx01, dx01 }, vdy01 = { dy01, dy01, dy01, dy01 };
		port_vk_four vdx20 = { dx20, dx20, dx20, dx20 }, vdy20 = { dy20, dy20, dy20, dy20 };
		port_vk_four vinverse = { inverse, inverse, inverse, inverse }, d = { 1.0f, 1.0f, 1.0f, 1.0f };
		port_vk_four_bits nan = { 0, 0, 0, 0 };
		if (through_w)
		{
			port_vk_four w = { triangle->w[0], triangle->w[1], triangle->w[2], 1.0f };
			float da01, da20;
			d = d / w;
			da01 = d[0] - d[1];
			da20 = d[2] - d[0];
			planes->q[0] = d[0];
			planes->q[1] = (da01 * dy20 - dy01 * da20) * inverse;
			planes->q[2] = (da20 * dx01 - dx20 * da01) * inverse;
			if (planes->q[1] != planes->q[1] || planes->q[2] != planes->q[2])
				goto whole;
		}
		else
		{
			planes->q[0] = 1.0f;
			planes->q[1] = planes->q[2] = 0.0f;
		}
		planes->q[3] = fx0;
		planes->q[4] = fy0;
		{
			port_vk_four d0 = { d[0], d[0], d[0], d[0] }, d1 = { d[1], d[1], d[1], d[1] };
			port_vk_four d2 = { d[2], d[2], d[2], d[2] };
			for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			{
				port_vk_four t0, t1, t2, p0, p1, p2, da01, da20, across, down, low, high, middle, out[3];
				if (!(make & (1u << stage)))
					continue;
				memcpy(&t0, triangle->texture[0][stage], sizeof(t0));
				memcpy(&t1, triangle->texture[1][stage], sizeof(t1));
				memcpy(&t2, triangle->texture[2][stage], sizeof(t2));
				p0 = t0 * d0;
				p1 = t1 * d1;
				p2 = t2 * d2;
				da01 = p0 - p1;
				da20 = p2 - p0;
				across = (da01 * vdy20 - vdy01 * da20) * vinverse;
				down = (da20 * vdx01 - vdx20 * da01) * vinverse;
				/* each coordinate's three numbers in turn: at the first
				   corner, across, down */
				low = __builtin_shufflevector(p0, across, 0, 4, 1, 5);
				high = __builtin_shufflevector(p0, across, 2, 6, 3, 7);
				middle = __builtin_shufflevector(low, down, 3, 5, 3, 5);
				out[0] = __builtin_shufflevector(low, down, 0, 1, 4, 2);
				out[1] = __builtin_shufflevector(middle, high, 0, 1, 4, 5);
				out[2] = __builtin_shufflevector(down, high, 2, 6, 7, 3);
				nan |= (port_vk_four_bits)(p0 != p0) | (port_vk_four_bits)(across != across) |
					(port_vk_four_bits)(down != down);
				memcpy(planes->p[stage], out, sizeof(out));
			}
		}
		if (nan[0] | nan[1] | nan[2] | nan[3])
			goto whole;
	}
	return 1;
whole:
	/* (that call knows of no stage that takes several reads: the numbers
	   stay as they are) */
	if (draw->spreads)
		return 1;
	*made = 15u;
	return port_triangle_lod_planes(triangle, pixel, planes);
}

/* ---- a triangle's record ----

   What a draw's triangles share, worked out once a draw (port_vk_recording_begin). */
struct port_vk_past_stage
{
	DWORD stage;
	float scale[4];               /* the texel scale in u and v, twice (across x, across y) */
	float from;                   /* past level 0 from this rho on */
};
struct port_vk_recording
{
	struct port_pixel_state const *pixel;
	int shape_depth;              /* the shape's depth (graphics_shader.c's port_shader_key) */
	int wide;                     /* port_vk_record_wide may write its triangles */
	struct port_vk_record_stages stages;
	DWORD make;                   /* the stages whose planes a triangle weighed through 1/w takes */
	float lods[4];                /* such a triangle's levels: -1 on the flat stages on, 0 on the others */
	int past_always;              /* such a triangle reads past level 0 whatever its rho */
	unsigned past_stages;
	struct port_vk_past_stage past[PORT_TEXTURE_STAGES];
	unsigned long past_level0, wide_triangles, one_triangles;
};

/* one over the denominator of a triangle's planes (0 for a triangle with
   none), by the steps the software path takes for its own
   (graphics_raster.c's port_texture_planes_one and the others with its
   planes): the shader has it from here, so no pixel works it out again,
   and none does so by a card's own division */
static float port_vk_over_planes(struct port_triangle const *triangle)
{
	float fx[3], fy[3], twice;
	int i;
	for (i = 0; i < 3; i++)
	{
		fx[i] = triangle->x[i] - 0.5f;
		fy[i] = triangle->y[i] - 0.5f;
	}
	twice = (fx[0] - fx[1]) * (fy[2] - fy[0]) - (fx[2] - fx[0]) * (fy[0] - fy[1]);
	return twice != 0.0f ? 1.0f / twice : 0.0f;
}

/* a triangle's three corners and its record, 160 floats (PORT_PIXEL_TRIANGLE_FLOATS), one number at
   a time: the triangles port_vk_record_wide hands back. first_corner: where the triangle's first
   corner starts in the buffer (in floats: the buffer holds corners of other sizes too); the shader
   reads its three corners back from there (graphics_shader.c's port_weigh_ids) */
static __attribute__((noinline)) void port_vk_record_one(struct port_vk_recording *draw,
	struct port_triangle const *triangle, float *corner, float first_corner)
{
	struct port_pixel_state const *pixel = draw->pixel;
	/* the viewport's half (port_vk_draw_some) */
	float scale = 1.0f / (float)PORT_HOST_VIEWPORT_HALF;
	float *record = corner + PORT_PIXEL_RECORD;
	/* graphics_raster.c's test, in line, once */
	int perspective = port_vk_perspective(triangle);
	/* weighed through 1/w as the software path weighs it, or
	   evenly on the screen (w 1); with the depth on w always
	   through w, which the fragment shader reads back */
	int even = pixel->depth != 2 && !perspective;
	/* the triangle's level of detail on each stage, the software
	   path's own number, the same at its three corners */
	float dtdx[4][4], dtdy[4][4], lods[PORT_TEXTURE_STAGES];
	/* with the depth on w, the triangle's depth plane as the
	   software path takes it: the fragment shader works each
	   pixel's depth from it, and not from the host device's own
	   weighing of w, so the two paths' depths are one number */
	float plane[8] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
	/* weighed through 1/w, the level of detail at each pixel of
	   the flat stages that are on (-1 in their place in lods);
	   and whatever its w, at each pixel of the stages that read
	   a cube map or through a dot product: the plane of 1/w (the
	   same as the depth plane) and the planes of each coordinate
	   over w, which the shader works as the software path does
	   (port_pixel_lods_at, port_lookup_lod) */
	struct port_lod_planes lod_planes;
	int i;
	DWORD per_pixel, made_stages;
	/* with the depth on z, the window z's plane as
	   the software path takes it (the depth offset in it): its
	   first three numbers in a vector of their own, the place
	   less a half with the planes' (the plane of 1/w below has
	   the same) */
	float z_plane[5] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
	/* the levels' planes first: where they are made, their plane of 1/w is
	   the depth plane too */
	int made = port_vk_record_planes(triangle, pixel, &draw->stages, &lod_planes, &made_stages);
	if (pixel->depth != 2 && draw->shape_depth == 1)
		port_triangle_z_plane(triangle, pixel, z_plane);
	per_pixel = 0;
	if (made)
	{
		memcpy(plane, lod_planes.q, sizeof(lod_planes.q));
		per_pixel = lod_planes.stages;
	}
	else if (pixel->depth == 2)
		port_triangle_depth_plane(triangle, plane);
	else if (draw->shape_depth == 1)
		memcpy(plane, z_plane, sizeof(z_plane));
	/* the levels, -1 for the stages worked out at each pixel. With no stage
	   on no shader reads one */
	lods[0] = lods[1] = lods[2] = lods[3] = 0.0f;
	if (draw->stages.on)
	{
		port_triangle_texture_planes(triangle, dtdx, dtdy);
		if (port_pixel_lods(pixel, (float const (*)[4])dtdx, (float const (*)[4])dtdy, lods))
			draw->past_level0++;
		for (i = 0; i < PORT_TEXTURE_STAGES; i++)
			if (per_pixel & (1u << i))
				lods[i] = -1.0f;
	}
	/* whether the software path weighs it through 1/w */
	int through_w = perspective;
	long step_x[3] = { 0, 0, 0 }, step_y[3] = { 0, 0, 0 };
	/* one over each corner's w and one over the area (below) in one division of four lanes (1, 1, 1
	   and 0 where the triangle is not weighed through 1/w) */
	port_vk_four over = { 1.0f, 1.0f, 1.0f, 0.0f };
	long long area = 0;
	if (through_w)
	{
		port_vk_four ones = { 1.0f, 1.0f, 1.0f, 1.0f }, under;
		port_raster_snap_corners(triangle->x, triangle->y, step_x, step_y);
		area = (long long)(step_x[1] - step_x[0]) * (step_y[2] - step_y[0]) -
			(long long)(step_y[1] - step_y[0]) * (step_x[2] - step_x[0]);
		under[0] = triangle->w[0];
		under[1] = triangle->w[1];
		under[2] = triangle->w[2];
		under[3] = (float)(area < 0 ? -area : area);
		over = ones / under;
	}
	for (i = 0; i < 3; i++, corner += PORT_PIXEL_CORNER_FLOATS)
	{
		float w = even ? 1.0f : triangle->w[i];
		/* the middle of the host's depth range: the shader
		   writes the depth on w and on z itself, so
		   the host device cuts nothing at its depth range */
		float z = 0.5f;
		/* through 1/w, from the steps above */
		float x = even ? triangle->x[i] : through_w ? port_vk_from_step(triangle->x[i], step_x[i]) :
			port_vk_on_step(triangle->x[i]);
		float y = even ? triangle->y[i] : through_w ? port_vk_from_step(triangle->y[i], step_y[i]) :
			port_vk_on_step(triangle->y[i]);
		corner[0] = x * scale * w;
		corner[1] = y * scale * w;
		corner[2] = z * w;
		corner[3] = w;
		memcpy(corner + PORT_PIXEL_CORNER_COLOR, triangle->color[i], 4 * sizeof(float));
		memcpy(corner + PORT_PIXEL_CORNER_SPECULAR, triangle->specular[i], 4 * sizeof(float));
		memcpy(corner + PORT_PIXEL_CORNER_TEXTURE, triangle->texture[i], 16 * sizeof(float));
		corner[PORT_PIXEL_CORNER_FOG] = triangle->fog[i];
		/* one over the corner's w, as the software path works it out once a triangle
		   (graphics_raster.c's port_raster_band, over_w) */
		corner[PORT_PIXEL_CORNER_OVER_W] = over[i];
		/* the place as the software path takes it: as it is
		   for its planes, in steps for its edges */
		corner[PORT_PIXEL_CORNER_X] = triangle->x[i];
		corner[PORT_PIXEL_CORNER_Y] = triangle->y[i];
		if (through_w)
		{
			corner[PORT_PIXEL_CORNER_X] = (float)step_x[i];
			corner[PORT_PIXEL_CORNER_Y] = (float)step_y[i];
		}
	}
	/* the record: the triangle's own numbers, once */
	memcpy(record + PORT_PIXEL_RECORD_LODS, lods, sizeof(lods));
	memcpy(record + PORT_PIXEL_RECORD_PLANE, plane, sizeof(plane));
	record[PORT_PIXEL_RECORD_FIRST] = first_corner;
	record[PORT_PIXEL_RECORD_THROUGH_W] = through_w ? 1.0f : 0.0f;
	/* one over the area in steps, as the software path takes it (port_raster_band's over_area),
	   with the area's sign */
	record[PORT_PIXEL_RECORD_OVER_AREA] = !through_w ? port_vk_over_planes(triangle) : area < 0 ? -over[3] : over[3];
	/* the planes the shader reads, and nothing where the triangle has none */
	for (i = 0; i < PORT_TEXTURE_STAGES; i++)
		if (made && (made_stages & (lod_planes.stages | lod_planes.needs) & (1u << i)))
			PORT_VK_COPY_INLINE(record + PORT_PIXEL_RECORD_LOD_PLANES + 12 * i, lod_planes.p[i], sizeof(lod_planes.p[i]));
	record[PORT_PIXEL_RECORD_Z_PLANE] = z_plane[0];
	record[PORT_PIXEL_RECORD_Z_PLANE + 1] = z_plane[1];
	record[PORT_PIXEL_RECORD_Z_PLANE + 2] = z_plane[2];
	record[PORT_PIXEL_RECORD_Z_PLANE + 3] = 0.0f;
}

/* the wide form of port_vk_record_one: a triangle weighed through 1/w (nearly every triangle of a
   level's draws) written straight into the corners' buffer from the SSE registers:

   - the corners' places in steps, their differences and one over w come from one conversion and one
     division each;
   - the planes of 1/w and of the stages read (draw->make) go from the registers into the record;
   - the level is asked only whether it is past level 0, for the notes' count: rho against the least rho
     that is (port_vk_past_from), with no logarithm; the shader works the level itself out at each pixel;
   - each number written is the one port_vk_record_one writes, bit for bit: the same single-precision
     steps in the same order, a lane each. The area is taken in double precision, which holds the
     products of two steps' differences (each below 2^25) and their difference whole.

   A record's 40 vectors fill ten whole cache lines, and the buffer is far larger than a processor's
   caches, so each line has to be fetched before it is written: the lines of the triangle
   PORT_VK_RECORD_AHEAD on are asked for as each triangle is written, which takes a third off the
   time. (Stores past the caches, _mm_stream_ps, took three times as long.)

   Returns 0, and the triangle is port_vk_record_one's, where it is not weighed through 1/w (or a w
   is not above 0), a corner's place is not within 32,768 pixels (port_vk_from_step), or a number
   made is not a number. While the units do not both round to the nearest, the whole draw goes one
   number at a time. */

/* the layout port_vk_record_wide reads a triangle in, in floats */
typedef char port_vk_triangle_layout[offsetof(struct port_triangle, x) == 0 &&
	offsetof(struct port_triangle, y) == 3 * sizeof(float) && offsetof(struct port_triangle, z) == 6 * sizeof(float) &&
	offsetof(struct port_triangle, w) == 9 * sizeof(float) && offsetof(struct port_triangle, color) == 12 * sizeof(float) &&
	offsetof(struct port_triangle, specular) == 24 * sizeof(float) &&
	offsetof(struct port_triangle, texture) == 36 * sizeof(float) &&
	offsetof(struct port_triangle, fog) == 84 * sizeof(float) ? 1 : -1];
/* and the one it writes */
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
	   round to the nearest (graphics_raster.c's port_raster_both_nearest,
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

static inline __attribute__((always_inline)) void port_vk_corners_of_triangle(struct port_triangle const *triangle,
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

static inline __attribute__((always_inline)) void port_vk_corners_of_places(struct port_vertex_out const *vertices,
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

/* the triangle written out from its places, where one number at a time is
   asked for (graphics_raster.c's port_triangle_of) */
static void port_vk_triangle_of_places(struct port_vertex_out const *vertices, unsigned const place[3],
	struct port_triangle *out)
{
	int i;
	for (i = 0; i < 3; i++)
	{
		struct port_vertex_out const *corner = &vertices[place[i]];
		out->x[i] = corner->x;
		out->y[i] = corner->y;
		out->z[i] = corner->z;
		out->w[i] = corner->w;
		memcpy(out->color[i], corner->color, sizeof(out->color[i]));
		memcpy(out->specular[i], corner->specular, sizeof(out->specular[i]));
		memcpy(out->texture[i], corner->texture, sizeof(out->texture[i]));
		out->fog[i] = corner->fog;
	}
}

/* one triangle the wide way (above); *is_past: a stage reads past level 0 */
static inline __attribute__((always_inline)) int port_vk_record_wide(struct port_vk_recording const *draw,
	struct port_vk_corners const *from, float *out, float first_corner, int *is_past)
{
	float *record = out + PORT_PIXEL_RECORD;
	__m128 const half = _mm_set1_ps(0.5f), one = _mm_set1_ps(1.0f), none = _mm_setzero_ps();
	__m128 const size = _mm_castsi128_ps(_mm_set1_epi32(0x7fffffff)), far = _mm_set1_ps(32768.0f);
	__m128 const three = _mm_castsi128_ps(_mm_setr_epi32(-1, -1, -1, 0));
	__m128 x = _mm_and_ps(from->x, three), y = _mm_and_ps(from->y, three);
	__m128 w = from->w;   /* the fourth lane not read */
	__m128 fx, fy, dx, dy, dx01, dx20, dy01, dy20, twice, inverse, over, d0, d1, d2, plane, tail;
	__m128 bad = none;
	__m128i step_x, step_y;
	float area_sign;
	DWORD stage;
	int i;
	/* every w above 0, not all three the same (port_vk_perspective), and
	   every place within port_vk_from_step's reach */
	if ((_mm_movemask_ps(_mm_and_ps(_mm_cmpgt_ps(w, none), _mm_and_ps(_mm_cmplt_ps(_mm_and_ps(x, size), far),
		_mm_cmplt_ps(_mm_and_ps(y, size), far)))) & 7) != 7 ||
		(_mm_movemask_ps(_mm_cmpeq_ps(w, _mm_shuffle_ps(w, w, _MM_SHUFFLE(3, 0, 2, 1)))) & 3) == 3)
		return 0;
	fx = _mm_and_ps(_mm_sub_ps(x, half), three);
	fy = _mm_and_ps(_mm_sub_ps(y, half), three);
	/* the corners' places in steps (port_raster_snap_corners) */
	step_x = _mm_cvtps_epi32(_mm_mul_ps(fx, _mm_set1_ps((float)PORT_RASTER_STEP)));
	step_y = _mm_cvtps_epi32(_mm_mul_ps(fy, _mm_set1_ps((float)PORT_RASTER_STEP)));
	/* the area in steps: (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0) */
	{
		__m128i across = _mm_sub_epi32(step_x, _mm_shuffle_epi32(step_x, _MM_SHUFFLE(0, 0, 0, 0)));
		__m128i down = _mm_sub_epi32(step_y, _mm_shuffle_epi32(step_y, _MM_SHUFFLE(0, 0, 0, 0)));
		__m128d products = _mm_mul_pd(_mm_cvtepi32_pd(_mm_shuffle_epi32(across, _MM_SHUFFLE(3, 3, 2, 1))),
			_mm_cvtepi32_pd(_mm_shuffle_epi32(down, _MM_SHUFFLE(3, 3, 1, 2))));
		__m128d area = _mm_sub_sd(products, _mm_unpackhi_pd(products, products));
		__m128 room;
		area_sign = _mm_comilt_sd(area, _mm_setzero_pd()) ? -1.0f : 1.0f;
		area = _mm_andnot_pd(_mm_set_sd(-0.0), area);
		room = _mm_cvtsd_ss(none, area);
		/* one over each w and over the area's size, in one division */
		room = _mm_shuffle_ps(w, room, _MM_SHUFFLE(0, 0, 2, 2));
		over = _mm_div_ps(one, _mm_shuffle_ps(w, room, _MM_SHUFFLE(2, 0, 1, 0)));
	}
	/* the planes' shared numbers (graphics_raster.c's plane arithmetic) */
	dx = _mm_sub_ps(fx, _mm_shuffle_ps(fx, fx, _MM_SHUFFLE(3, 0, 2, 1)));
	dy = _mm_sub_ps(fy, _mm_shuffle_ps(fy, fy, _MM_SHUFFLE(3, 0, 2, 1)));
	dx01 = PORT_VK_SPLAT(dx, 0);
	dx20 = PORT_VK_SPLAT(dx, 2);
	dy01 = PORT_VK_SPLAT(dy, 0);
	dy20 = PORT_VK_SPLAT(dy, 2);
	twice = _mm_sub_ps(_mm_mul_ps(dx01, dy20), _mm_mul_ps(dx20, dy01));
	inverse = _mm_comineq_ss(twice, none) ? _mm_div_ss(one, twice) : none;
	inverse = PORT_VK_SPLAT(inverse, 0);
	d0 = PORT_VK_SPLAT(over, 0);
	d1 = PORT_VK_SPLAT(over, 1);
	d2 = PORT_VK_SPLAT(over, 2);
	/* the plane the record takes: 1/w's (with stages' planes, or the depth
	   on w), z's, or none; its fifth number and the triangle's own */
	tail = _mm_setr_ps(0.0f, first_corner, 1.0f, _mm_cvtss_f32(PORT_VK_SPLAT(over, 3)) * area_sign);
	if (draw->make || draw->pixel->depth == 2)
	{
		__m128 da01 = _mm_sub_ss(d0, d1), da20 = _mm_sub_ss(d2, d0);
		__m128 q1 = _mm_mul_ss(_mm_sub_ss(_mm_mul_ss(da01, dy20), _mm_mul_ss(dy01, da20)), inverse);
		__m128 q2 = _mm_mul_ss(_mm_sub_ss(_mm_mul_ss(da20, dx01), _mm_mul_ss(dx20, da01)), inverse);
		plane = _mm_movelh_ps(_mm_unpacklo_ps(d0, q1), _mm_unpacklo_ps(q2, fx));
		bad = _mm_cmpunord_ps(plane, plane);
		tail = _mm_move_ss(tail, fy);
	}
	else
		plane = none;
	{
		__m128 z_place = none;
		if (draw->pixel->depth != 2 && draw->shape_depth == 1)
		{
			/* (the call reads the corners' x, y and z alone) */
			struct port_triangle places;
			float z_plane[5];
			_mm_storeu_ps(places.x, x);
			_mm_storeu_ps(places.y, y);
			_mm_storeu_ps(places.z, from->z);
			port_triangle_z_plane(&places, draw->pixel, z_plane);
			z_place = _mm_and_ps(_mm_loadu_ps(z_plane), three);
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
		{
			float *to = record + PORT_PIXEL_RECORD_LOD_PLANES + 12 * stage;
			__m128 p0, p1, p2, da01, da20, across, down, low, high, middle;
			if (!(draw->make & (1u << stage)))
				continue;
			/* port_vk_record_planes's steps, straight to the record */
			p0 = _mm_mul_ps(_mm_loadu_ps(from->texture[0] + 4 * stage), d0);
			p1 = _mm_mul_ps(_mm_loadu_ps(from->texture[1] + 4 * stage), d1);
			p2 = _mm_mul_ps(_mm_loadu_ps(from->texture[2] + 4 * stage), d2);
			da01 = _mm_sub_ps(p0, p1);
			da20 = _mm_sub_ps(p2, p0);
			across = _mm_mul_ps(_mm_sub_ps(_mm_mul_ps(da01, dy20), _mm_mul_ps(dy01, da20)), inverse);
			down = _mm_mul_ps(_mm_sub_ps(_mm_mul_ps(da20, dx01), _mm_mul_ps(dx20, da01)), inverse);
			bad = _mm_or_ps(bad, _mm_or_ps(_mm_cmpunord_ps(p0, across), _mm_cmpunord_ps(down, down)));
			/* each coordinate's three numbers in turn: at the first
			   corner, across, down */
			low = _mm_unpacklo_ps(p0, across);
			high = _mm_unpackhi_ps(p0, across);
			middle = _mm_shuffle_ps(low, down, _MM_SHUFFLE(1, 1, 3, 3));
			_mm_storeu_ps(to, _mm_shuffle_ps(low, _mm_shuffle_ps(down, low, _MM_SHUFFLE(2, 2, 0, 0)),
				_MM_SHUFFLE(2, 0, 1, 0)));
			_mm_storeu_ps(to + 4, _mm_shuffle_ps(middle, high, _MM_SHUFFLE(1, 0, 2, 0)));
			_mm_storeu_ps(to + 8, _mm_shuffle_ps(_mm_shuffle_ps(down, high, _MM_SHUFFLE(2, 2, 2, 2)),
				_mm_shuffle_ps(high, down, _MM_SHUFFLE(3, 3, 3, 3)), _MM_SHUFFLE(2, 0, 2, 0)));
		}
		if (_mm_movemask_ps(bad))
			return 0;
		_mm_storeu_ps(record + PORT_PIXEL_RECORD_Z_PLANE, z_place);
	}
	/* past level 0: the flat planes' changes across a pixel in texels
	   (port_triangle_texture_planes, port_pixel_lods) against the least rho */
	*is_past = draw->past_always;
	for (i = 0; !*is_past && i < (int)draw->past_stages; i++)
	{
		struct port_vk_past_stage const *past = &draw->past[i];
		DWORD const at = 4 * past->stage;
		__m128 t0 = _mm_castsi128_ps(_mm_loadl_epi64((__m128i const *)(void const *)(from->texture[0] + at)));
		__m128 t1 = _mm_castsi128_ps(_mm_loadl_epi64((__m128i const *)(void const *)(from->texture[1] + at)));
		__m128 t2 = _mm_castsi128_ps(_mm_loadl_epi64((__m128i const *)(void const *)(from->texture[2] + at)));
		__m128 da01 = _mm_sub_ps(t0, t1), da20 = _mm_sub_ps(t2, t0);
		/* across x in the first two lanes, across y in the others */
		__m128 left = _mm_mul_ps(_mm_movelh_ps(da01, da20), _mm_movelh_ps(dy20, dx01));
		__m128 right = _mm_mul_ps(_mm_movelh_ps(dy01, dx20), _mm_movelh_ps(da20, da01));
		__m128 texels = _mm_mul_ps(_mm_mul_ps(_mm_sub_ps(left, right), inverse), _mm_loadu_ps(past->scale));
		__m128 squares = _mm_mul_ps(texels, texels);
		__m128 sums = _mm_add_ps(squares, _mm_shuffle_ps(squares, squares, _MM_SHUFFLE(2, 3, 0, 1)));
		/* the larger as a > b ? a : b gives it */
		*is_past = _mm_comige_ss(_mm_max_ss(sums, _mm_movehl_ps(sums, sums)), _mm_set_ss(past->from));
	}
	/* the three corners */
	{
		__m128 const step = _mm_set1_ps(1.0f / (float)PORT_RASTER_STEP);
		__m128 const scale = _mm_set1_ps(1.0f / (float)PORT_HOST_VIEWPORT_HALF);
		__m128 sx = _mm_cvtepi32_ps(step_x), sy = _mm_cvtepi32_ps(step_y);
		__m128 px = _mm_mul_ps(_mm_mul_ps(_mm_add_ps(_mm_mul_ps(sx, step), half), scale), w);
		__m128 py = _mm_mul_ps(_mm_mul_ps(_mm_add_ps(_mm_mul_ps(sy, step), half), scale), w);
		__m128 pz = _mm_mul_ps(half, w);
		__m128 fog = from->fog, place[3], last[3], a, b, c, d;
		a = _mm_unpacklo_ps(px, py);
		b = _mm_unpacklo_ps(pz, w);
		place[0] = _mm_movelh_ps(a, b);
		place[1] = _mm_movehl_ps(b, a);
		place[2] = _mm_movelh_ps(_mm_unpackhi_ps(px, py), _mm_unpackhi_ps(pz, w));
		c = _mm_unpacklo_ps(fog, over);
		d = _mm_unpacklo_ps(sx, sy);
		last[0] = _mm_movelh_ps(c, d);
		last[1] = _mm_movehl_ps(d, c);
		last[2] = _mm_movelh_ps(_mm_unpackhi_ps(fog, over), _mm_unpackhi_ps(sx, sy));
		for (i = 0; i < 3; i++, out += PORT_PIXEL_CORNER_FLOATS)
		{
			_mm_storeu_ps(out, place[i]);
			_mm_storeu_ps(out + PORT_PIXEL_CORNER_COLOR, _mm_loadu_ps(from->color[i]));
			_mm_storeu_ps(out + PORT_PIXEL_CORNER_SPECULAR, _mm_loadu_ps(from->specular[i]));
			_mm_storeu_ps(out + PORT_PIXEL_CORNER_TEXTURE, _mm_loadu_ps(from->texture[i]));
			_mm_storeu_ps(out + PORT_PIXEL_CORNER_TEXTURE + 4, _mm_loadu_ps(from->texture[i] + 4));
			_mm_storeu_ps(out + PORT_PIXEL_CORNER_TEXTURE + 8, _mm_loadu_ps(from->texture[i] + 8));
			_mm_storeu_ps(out + PORT_PIXEL_CORNER_TEXTURE + 12, _mm_loadu_ps(from->texture[i] + 12));
			_mm_storeu_ps(out + PORT_PIXEL_CORNER_FOG, last[i]);
		}
	}
	return 1;
}

/* how many triangles ahead of the one written the buffer's lines are asked for (3 to 12 took the
   same time; past the draw's end they are the next draw's, past the buffer's nothing) */
#define PORT_VK_RECORD_AHEAD 6

/* a draw's triangles into corners (160 floats each), the first of them the
   buffer's float number first_float: from TRIANGLES written out, or (NULL)
   from the draw's vertices and the places of each triangle's corners among
   them */
static inline __attribute__((always_inline)) void port_vk_record_each(struct port_vk_recording *draw,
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
			port_vk_triangle_of_places(vertices, places[t], &written);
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
