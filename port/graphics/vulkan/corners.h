/* port/graphics/vulkan/corners.h: writes a triangle's three corners and shared record into
   the corners' buffer. Together they occupy 160 floats. graphics_shader.h defines the layout.
   Part of graphics_vulkan.c.

   Start at port_vk_record_one to follow one triangle from its input coordinates to the buffer.
   corners_wide.h writes nearly all the triangles in a level using vector registers. This file
   defines the results that writer must match and handles the triangles it passes back. */

/* The pixel state and the shader key use the same depth modes, but a shader can omit the depth write. */
enum { PORT_VK_DEPTH_Z = 1, PORT_VK_DEPTH_W = D3DZB_USEW };

/* ---- Texture coordinate planes in the triangle record ----

   Build planes only for the texture stages that the shader reads in graphics_shader_lod.c.
   port_vk_record_stages_of computes the masks once per draw.

   The needs mask includes stages required for cube maps, dot products and multiple samples
   along the slant of a texture. These stages need planes on every triangle. On a triangle
   with perspective interpolation, the stages mask also includes flat textures whose level
   of detail the shader computes at each pixel.

   port_vk_record_planes uses the union of these masks. Other stages keep their places in
   the record, but the writer leaves them untouched and the shader ignores them for level
   selection. The calculation follows the software path's operations in the same order
   so the results match bit for bit.

   If a result is NaN, port_triangle_lod_planes recomputes the planes. A draw with multiple
   samples along the slant keeps the original results instead. The software path supplies
   those stages separately, and port_triangle_lod_planes lacks that information. */
/* Each of the four texture coordinates has a value and two slopes in port_lod_planes.p. */
enum { PORT_VK_STAGE_PLANE_FLOATS = 4 * 3 };

/* The draw's masks, a bit for each stage. ON has the stages that are on, and FLAT_ON those of them whose level goes by
   the stage's own coordinates. A cube map's and a dot product's read take theirs from the lookup and are not among
   them (port_pixel_mode_uses_lookup_lod). NEEDS has the stages whose coordinates the reads need at the pixel. */
struct port_vk_record_stages
{
	DWORD on, flat_on, needs;
	DWORD spreads;                /* stages that can take several reads along the slant */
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
			if (!port_pixel_mode_uses_lookup_lod(pixel->texture_modes[stage]))
				out->flat_on |= 1u << stage;
		}
	out->needs = port_pixel_lookup_needs(pixel->texture_modes, out->on) | out->spreads;
	out->depth_on_w = pixel->depth == PORT_VK_DEPTH_W;
}

/* Returns 1 if all three corners are in front of the eye. */
PORT_VK_INLINE int port_vk_positive_w(struct port_triangle const *triangle)
{
	return triangle->w[0] > 0.0f && triangle->w[1] > 0.0f && triangle->w[2] > 0.0f;
}

typedef int port_vk_four_masks __attribute__((vector_size(16)));

struct port_vk_plane_edges
{
	float x, y, dx01, dy01, dx20, dy20;
};

/* Shifts each corner to pixel centers before subtracting, in the same order as graphics_planes.c. */
PORT_VK_INLINE struct port_vk_plane_edges port_vk_plane_edges_of(struct port_triangle const *triangle)
{
	float const x = triangle->x[0] - 0.5f, y = triangle->y[0] - 0.5f;
	return (struct port_vk_plane_edges){ x, y,
		x - (triangle->x[1] - 0.5f), y - (triangle->y[1] - 0.5f),
		(triangle->x[2] - 0.5f) - x, (triangle->y[2] - 0.5f) - y };
}

/* Returns the reciprocal plane denominator, or zero for a degenerate triangle.
   The shader uses this result so it need not repeat the division on the card at each pixel. */
PORT_VK_INLINE float port_vk_over_planes(struct port_vk_plane_edges edges)
{
	float const twice = edges.dx01 * edges.dy20 - edges.dx20 * edges.dy01;
	return twice != 0.0f ? 1.0f / twice : 0.0f;
}

/* Computes the four texture coordinate planes together for each stage selected
   by make. It also fills planes->q with the plane of 1/w. With divide_by_w set,
   divide each corner's coordinates by its w. Otherwise use 1 for w.
   Follow the calculations in graphics_planes.c's port_lod_planes_four.
   Returns 1 if the plane values pass the NaN checks and 0 otherwise. */
static int port_vk_planes_four(struct port_triangle const *triangle, DWORD make, int divide_by_w,
	struct port_lod_planes *planes)
{
	struct port_vk_plane_edges const edges = port_vk_plane_edges_of(triangle);
	float const dx01 = edges.dx01, dy01 = edges.dy01, dx20 = edges.dx20, dy20 = edges.dy20;
	float const inverse = port_vk_over_planes(edges);
	port_vk_four const vdx01 = { dx01, dx01, dx01, dx01 }, vdy01 = { dy01, dy01, dy01, dy01 };
	port_vk_four const vdx20 = { dx20, dx20, dx20, dx20 }, vdy20 = { dy20, dy20, dy20, dy20 };
	port_vk_four const vinverse = { inverse, inverse, inverse, inverse };
	port_vk_four d = { 1.0f, 1.0f, 1.0f, 1.0f };
	port_vk_four_masks nan = { 0, 0, 0, 0 };
	DWORD stage;
	planes->q[0] = 1.0f;
	planes->q[1] = planes->q[2] = 0.0f;
	planes->q[3] = edges.x;
	planes->q[4] = edges.y;
	if (divide_by_w)
	{
		port_vk_four const w = { triangle->w[0], triangle->w[1], triangle->w[2], 1.0f };
		float da01, da20;
		d = d / w;
		da01 = d[0] - d[1];
		da20 = d[2] - d[0];
		planes->q[0] = d[0];
		planes->q[1] = (da01 * dy20 - dy01 * da20) * inverse;
		planes->q[2] = (da20 * dx01 - dx20 * da01) * inverse;
	}
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		port_vk_four p0, p1, p2, da01, da20, across, down, low, high, middle, out[3];
		if (!(make & (1u << stage)))
			continue;
		memcpy(&p0, triangle->texture[0][stage], sizeof(p0));
		memcpy(&p1, triangle->texture[1][stage], sizeof(p1));
		memcpy(&p2, triangle->texture[2][stage], sizeof(p2));
		p0 *= d[0];
		p1 *= d[1];
		p2 *= d[2];
		da01 = p0 - p1;
		da20 = p2 - p0;
		across = (da01 * vdy20 - vdy01 * da20) * vinverse;
		down = (da20 * vdx01 - vdx20 * da01) * vinverse;
		/* each coordinate's three numbers in turn: at the first corner, across, down */
		low = __builtin_shufflevector(p0, across, 0, 4, 1, 5);
		high = __builtin_shufflevector(p0, across, 2, 6, 3, 7);
		middle = __builtin_shufflevector(low, down, 3, 5, 3, 5);
		out[0] = __builtin_shufflevector(low, down, 0, 1, 4, 2);
		out[1] = __builtin_shufflevector(middle, high, 0, 1, 4, 5);
		out[2] = __builtin_shufflevector(down, high, 2, 6, 7, 3);
		nan |= (port_vk_four_masks)(p0 != p0) | (port_vk_four_masks)(across != across) | (port_vk_four_masks)(down != down);
		memcpy(planes->p[stage], out, sizeof(out));
	}
	return planes->q[1] == planes->q[1] && planes->q[2] == planes->q[2] && !(nan[0] | nan[1] | nan[2] | nan[3]);
}

/* ---- a triangle's record ----

   struct port_vk_recording has what a draw's triangles share, worked out once a draw
   (port_vk_recording_begin). struct port_vk_past_stage is one flat stage's test for a triangle that
   reads past level 0. The wide writer uses it only to count such triangles (port_vk_wide_past). */
struct port_vk_past_stage
{
	DWORD stage;
	float scale[4];               /* the texel scale in u and v, twice (across x, across y) */
	float from;                   /* first rho past level 0, measured in squared texels per pixel squared */
};
struct port_vk_recording
{
	struct port_pixel_state const *pixel;
	int shape_depth;              /* the shape's depth (struct port_shader_key) */
	int wide;                     /* port_vk_record_wide may write its triangles */
	struct port_vk_record_stages stages;
	DWORD make;                   /* the stages whose planes a triangle weighed through 1/w takes */
	float lods[PORT_TEXTURE_STAGES];  /* such a triangle's levels: -1 on the flat stages on, 0 on the others */
	int past_always;              /* such a triangle reads past level 0 whatever its rho */
	unsigned past_stages;
	struct port_vk_past_stage past[PORT_TEXTURE_STAGES];
	unsigned long past_level0, wide_triangles, one_triangles;
};

/* Returns the nearest depth that any pixel of a triangle can have with the depth on w, as a depth buffer's fraction. All
   three corners get it as their z on the card. The shader writes each pixel's own depth, which the card sees only at the
   shader's end. With depth based on w and early depth tests enabled, the shader tells the card that it never writes
   a depth nearer than the corners' (DepthGreater in graphics_shader_fragment.c). The card may then test the corners'
   depth first and skip a pixel that is hidden even there. HALO2_PORT_VULKAN_DEPTH_READ=0 turns this off.

   The result must never be too far: the card would leave out pixels it should draw. A little too near only shades a
   hidden pixel now and then. OVER is the plane of 1/w that the shader evaluates at each pixel, largest at a corner of the
   triangle. dx01 and dy01 are the first corner's place less the second's, dx20 and dy20 the third's less the first's.
   Beyond the corners there is room for:
   - a pixel up to half a step (1/512) outside the triangle, as the card has its corners on steps. The reach is four times
     that, for what the shader's sums lose in their last places;
   - the word's rounding, and what the card loses as it weighs the corners' z: a part in 2^18 and four depth steps.
   Returns 0, before everything, where the plane reaches 0 or is NaN. */
#define PORT_VK_NEAREST_LIMIT ((1u << 24) - 8.0f)   /* keep eight depth steps below 1 */
#define PORT_VK_NEAREST_REACH (4.0f / 512.0f)
static inline float port_vk_nearest(float const over[3], float dx01, float dy01, float dx20, float dy20, float offset)
{
	float const second = over[0] - (over[1] * dx01 + over[2] * dy01), third = over[0] + (over[1] * dx20 + over[2] * dy20);
	float const reach = (fabsf(over[1]) + fabsf(over[2])) * PORT_VK_NEAREST_REACH;
	float most = over[0] > second ? over[0] : second, least = over[0] < second ? over[0] : second, word;
	most = most > third ? most : third;
	least = least < third ? least : third;
	if (!(least - reach > 0.0f))
		return 0.0f;
	word = (1.0f - 1.0f / 262144.0f) / (most + reach) + offset - 4.0f;
	return !(word > 0.0f) ? 0.0f : (word < PORT_VK_NEAREST_LIMIT ? word : PORT_VK_NEAREST_LIMIT) * PORT_DEPTH_STEP;
}

/* a triangle's numbers on their way to the buffer, in the order they are worked out */
struct port_vk_one
{
	/* Whether the software path weighs it through 1/w. If not it is weighed evenly on the screen: the card gets w 1.
	   But with the depth on w the card always gets the corners' own. The fragment shader gets w from its plane */
	int through_w, even;
	int divide_by_w;              /* divide texture coordinates by w before computing their planes */
	DWORD made;                   /* the stages whose planes it has, a bit each */
	struct port_lod_planes planes;
	float plane[5];               /* the plane of its depth, or of 1/w: five numbers */
	float z_plane[5];             /* with the depth on z, the window z's, the depth offset in it */
	float corners_z;              /* the corners' z on the card (port_vk_one_corners_z) */
	float lods[PORT_TEXTURE_STAGES];
	long step_x[3], step_y[3];    /* through 1/w: its corners in the rasteriser's steps (0 also where too far out) */
	/* one over each corner's w, and over the area in those steps with the area's sign (not through 1/w: 1, 1, 1, and
	   one over the planes' denominator) */
	float over_w[3], over_area;
};

/* Compute the texture planes that the shader reads.
   Return 0 if no stage needs planes. On NaN, use port_triangle_lod_planes unless a stage
   takes several reads along the slant, in which case keep the planes already computed. */
static int port_vk_record_planes(struct port_vk_recording const *draw, struct port_triangle const *triangle,
	struct port_vk_one *one)
{
	struct port_lod_planes *planes = &one->planes;
	planes->stages = one->through_w ? draw->stages.flat_on : 0;
	planes->needs = draw->stages.needs;
	if (!(planes->stages | planes->needs))
		return 0;
	return port_vk_planes_four(triangle, planes->stages | planes->needs, one->divide_by_w, planes) ||
		draw->stages.spreads || port_triangle_lod_planes(triangle, draw->pixel, planes);
}

/* Builds the planes the fragment shader uses for depth and texture levels. It follows
   the software path's calculations so both paths get the same values at each pixel.

   When texture levels need planes, plane holds their 1/w plane. Depth based on w
   shares it or gets its own 1/w plane if no texture stage needs one. Depth based
   on z has a separate z_plane so both planes can coexist. If no texture stage
   needs a plane, the z plane also goes in plane. */
static void port_vk_one_planes(struct port_vk_recording const *draw, struct port_triangle const *triangle,
	struct port_vk_one *one)
{
	struct port_pixel_state const *pixel = draw->pixel;
	int const on_z = !draw->stages.depth_on_w && draw->shape_depth == PORT_VK_DEPTH_Z;
	int const made = port_vk_record_planes(draw, triangle, one);
	one->made = made ? one->planes.stages | one->planes.needs : 0;
	memset(one->plane, 0, sizeof(one->plane));
	memset(one->z_plane, 0, sizeof(one->z_plane));
	if (on_z)
		port_triangle_z_plane(triangle, pixel, one->z_plane);
	if (made)
		memcpy(one->plane, one->planes.q, sizeof(one->planes.q));
	else if (draw->stages.depth_on_w)
		port_triangle_depth_plane(triangle, one->plane);
	else if (on_z)
		memcpy(one->plane, one->z_plane, sizeof(one->z_plane));
}

/* Works out the triangle's level of detail on each stage, the software path's own number, and counts the triangle in
   draw->past_level0 if a stage's triangle level exceeds 0.25. On a perspective triangle, each active flat stage gets
   -1 to tell the shader to calculate the level at each pixel.
   With no stage on no level is needed, and all are 0. */
static void port_vk_one_lods(struct port_vk_recording *draw, struct port_triangle const *triangle, struct port_vk_one *one)
{
	float dtdx[4][4], dtdy[4][4];
	int stage;
	memset(one->lods, 0, sizeof(one->lods));
	if (!draw->stages.on)
		return;
	port_triangle_texture_planes(triangle, dtdx, dtdy);
	if (port_pixel_lods(draw->pixel, (float const (*)[4])dtdx, (float const (*)[4])dtdy, one->lods))
		draw->past_level0++;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		if (one->made & one->planes.stages & (1u << stage))
			one->lods[stage] = -1.0f;
}

/* Returns the corners' z on the card. With depth on w it is a lower bound on every pixel's depth.
   Otherwise it is the middle of the card's depth range. The card cuts nothing at either.
   The shader writes the depth itself when depth is enabled. */
static float port_vk_one_corners_z(struct port_triangle const *triangle, struct port_pixel_state const *pixel,
	float const plane[5])
{
	struct port_vk_plane_edges edges;
	if (pixel->depth != PORT_VK_DEPTH_W)
		return 0.5f;
	edges = port_vk_plane_edges_of(triangle);
	return port_vk_nearest(plane, edges.dx01, edges.dy01, edges.dx20, edges.dy20,
		pixel->depth_offset ? pixel->depth_offset_units : 0.0f);
}

/* Computes the reciprocals the shader uses to interpolate the triangle.
   For perspective interpolation, round the corners to rasterizer steps and
   compute the three reciprocals of w and the reciprocal of the signed area
   in those steps with one four-lane division. Otherwise use 1 for each
   reciprocal of w and the reciprocal of the plane denominator for the area. */
static void port_vk_one_steps(struct port_triangle const *triangle, struct port_vk_one *one)
{
	port_vk_four under, over = { 1.0f, 1.0f, 1.0f, 1.0f };
	long const *x = one->step_x, *y = one->step_y;
	long long area;
	int i;
	for (i = 0; i < 3; i++)
		one->over_w[i] = 1.0f;
	if (!one->through_w)
	{
		one->over_area = port_vk_over_planes(port_vk_plane_edges_of(triangle));
		return;
	}
	memset(one->step_x, 0, sizeof(one->step_x));
	memset(one->step_y, 0, sizeof(one->step_y));
	port_raster_snap_corners(triangle->x, triangle->y, one->step_x, one->step_y);
	area = (long long)(x[1] - x[0]) * (y[2] - y[0]) - (long long)(y[1] - y[0]) * (x[2] - x[0]);
	under[0] = triangle->w[0];
	under[1] = triangle->w[1];
	under[2] = triangle->w[2];
	under[3] = (float)(area < 0 ? -area : area);
	over /= under;
	memcpy(one->over_w, &over, sizeof(one->over_w));
	one->over_area = area < 0 ? -over[3] : over[3];
}

/* Writes corner i of the triangle to corner, PORT_PIXEL_CORNER_FLOATS floats. The card gets the place divided by the
   viewport's half size, times w. The shader gets the place in steps if the triangle is weighed through 1/w, and the
   place as it is otherwise. The place in steps is what the software path takes for a triangle's edges, the place as it
   is what it takes for the planes. */
static void port_vk_one_corner(struct port_triangle const *triangle, struct port_vk_one const *one, int i, float *corner)
{
	float const scale = 1.0f / (float)PORT_HOST_VIEWPORT_HALF;     /* (port_vk_draw_set's viewport) */
	float const w = one->even ? 1.0f : triangle->w[i];
	float x = triangle->x[i], y = triangle->y[i];
	if (!one->even)
	{
		x = one->through_w ? port_vk_from_step(x, one->step_x[i]) : port_vk_on_step(x);
		y = one->through_w ? port_vk_from_step(y, one->step_y[i]) : port_vk_on_step(y);
	}
	corner[0] = x * scale * w;
	corner[1] = y * scale * w;
	corner[2] = one->corners_z * w;
	corner[PORT_PIXEL_CORNER_W] = w;
	memcpy(corner + PORT_PIXEL_CORNER_COLOR, triangle->color[i], 4 * sizeof(float));
	memcpy(corner + PORT_PIXEL_CORNER_SPECULAR, triangle->specular[i], 4 * sizeof(float));
	memcpy(corner + PORT_PIXEL_CORNER_TEXTURE, triangle->texture[i], 16 * sizeof(float));
	corner[PORT_PIXEL_CORNER_FOG] = triangle->fog[i];
	corner[PORT_PIXEL_CORNER_OVER_W] = one->over_w[i];
	corner[PORT_PIXEL_CORNER_X] = one->through_w ? (float)one->step_x[i] : triangle->x[i];
	corner[PORT_PIXEL_CORNER_Y] = one->through_w ? (float)one->step_y[i] : triangle->y[i];
}

/* Writes the triangle's three corners and shared record (PORT_PIXEL_TRIANGLE_FLOATS).
   first_corner is the offset of the first corner from the start of the current
   ring part. It counts floats because the buffer also holds corners of other sizes.
   The shader reads all three corners from that offset in graphics_shader_weigh.c's
   port_shader_weigh. */
static __attribute__((noinline)) void port_vk_record_one(struct port_vk_recording *draw,
	struct port_triangle const *triangle, float *corner, float first_corner)
{
	float *record = corner + PORT_PIXEL_RECORD;
	int const positive_w = port_vk_positive_w(triangle);
	struct port_vk_one one;
	int i;
	/* As in port_triangle_perspective, equal positive w values need no perspective interpolation.
	   The texture planes still require division by w in that case. */
	one.through_w = positive_w && (triangle->w[0] != triangle->w[1] || triangle->w[1] != triangle->w[2]);
	one.even = !draw->stages.depth_on_w && !one.through_w;
	one.divide_by_w = draw->stages.depth_on_w || positive_w;
	port_vk_one_planes(draw, triangle, &one);
	one.corners_z = port_vk_one_corners_z(triangle, draw->pixel, one.plane);
	port_vk_one_lods(draw, triangle, &one);
	port_vk_one_steps(triangle, &one);
	for (i = 0; i < 3; i++)
		port_vk_one_corner(triangle, &one, i, corner + i * PORT_PIXEL_CORNER_FLOATS);
	memcpy(record + PORT_PIXEL_RECORD_LODS, one.lods, sizeof(one.lods));
	memcpy(record + PORT_PIXEL_RECORD_PLANE, one.plane, sizeof(one.plane));
	record[PORT_PIXEL_RECORD_FIRST] = first_corner;
	record[PORT_PIXEL_RECORD_THROUGH_W] = one.through_w ? 1.0f : 0.0f;
	record[PORT_PIXEL_RECORD_OVER_AREA] = one.over_area;
	for (i = 0; i < PORT_TEXTURE_STAGES; i++)
		if (one.made & (1u << i))
			PORT_VK_COPY_INLINE(record + PORT_PIXEL_RECORD_LOD_PLANES + PORT_VK_STAGE_PLANE_FLOATS * i,
				one.planes.p[i], sizeof(one.planes.p[i]));
	memcpy(record + PORT_PIXEL_RECORD_Z_PLANE, one.z_plane, 3 * sizeof(float));
	record[PORT_PIXEL_RECORD_Z_PLANE + 3] = 0.0f;
}
