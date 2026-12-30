/* port/graphics/vulkan/light_corners.h writes a draw's triangles for the lighter way.
   Each corner takes 32 floats in the corner buffer. Each triangle takes three corner
   numbers in the card's index buffer.
   Start at port_vk_record_lights. Most triangles go through port_vk_light_share_triangle.
   Within one call to port_vk_record_lights, it writes a shared vertex once for each
   form needed, with the vertex's own w or with w set to 1.
   port_vk_light_alone applies the full rule and gives a triangle
   corners of its own.
   Part of graphics_vulkan.c. */

/* Where a triangle with the depth on w lies, by its three w (the fourth lane is
   not read). OUTSIDE the depth clip planes it is not drawn; one that CROSSES the
   far one is cut there (the sea ends at it, and with it the horizon). FARTHEST:
   past the largest word all depths are that word, whose place in the buffer is 0 */
enum { PORT_VK_WITHIN, PORT_VK_OUTSIDE, PORT_VK_CROSSES, PORT_VK_FARTHEST };
static inline int port_vk_light_end(struct port_pixel_state const *pixel, __m128 w)
{
	int const past = _mm_movemask_ps(_mm_cmpgt_ps(w, _mm_set1_ps(pixel->depth_far))) & PORT_VK_ALL_CORNERS;
	if (pixel->depth != PORT_VK_DEPTH_W)
		return PORT_VK_WITHIN;
	if (past == PORT_VK_ALL_CORNERS || port_vk_all_corners(_mm_cmplt_ps(w, _mm_set1_ps(pixel->depth_near_test))))
		return PORT_VK_OUTSIDE;
	if (past)
		return PORT_VK_CROSSES;
	return port_vk_all_corners(_mm_cmpge_ps(w, _mm_set1_ps((float)PORT_DEPTH_MAX))) ? PORT_VK_FARTHEST : PORT_VK_WITHIN;
}

static inline __m128 port_vk_light_depth_w(struct port_pixel_state const *pixel, __m128 w)
{
	__m128 const one = _mm_set1_ps(1.0f);
	__m128 const word = pixel->depth_offset ? _mm_add_ps(w, _mm_set1_ps(pixel->depth_offset_units)) : w;
	return _mm_div_ps(one, _mm_max_ps(word, one));
}

/* Returns the corners' depths as the card gets them. With the depth on w that is one
   over the word (graphics_vulkan.h, port_vulkan_depth_over). A depth buffer without
   floats gets the same, and the shader turns it round. With the depth on z it is the
   word's fraction, with the depth offset, which port_triangle_z_plane adds to the first
   corner's z in plane[0]. Without a depth test it is the middle of the range. The console holds a
   depth past the range at the range's end, pixel by pixel. So does the card where
   it can (port_vk_clamps); else the corner is held, as the card would cut the
   triangle there */
static inline __m128 port_vk_light_depths(struct port_pixel_state const *pixel, struct port_vk_corners const *from)
{
	__m128 const one = _mm_set1_ps(1.0f);
	__m128 z = _mm_set1_ps(0.5f);
	if (pixel->depth == PORT_VK_DEPTH_W)
		z = port_vk_light_depth_w(pixel, from->w);
	else if (pixel->depth == PORT_VK_DEPTH_Z)
	{
		float plane[5];
		port_vk_corner_z_plane(from, pixel, plane);
		float const offset = plane[0] - _mm_cvtss_f32(from->z);
		z = _mm_mul_ps(_mm_add_ps(from->z, _mm_set1_ps(offset)), _mm_set1_ps(PORT_DEPTH_STEP));
		/* A 24-bit image needs word / 16777215 even when the card tests z directly. */
		if (!port_vk_depth_float)
			z = _mm_add_ps(z, _mm_mul_ps(z, _mm_set1_ps(PORT_DEPTH_REST)));
	}
	return port_vk_clamps ? z : _mm_min_ps(_mm_max_ps(z, _mm_setzero_ps()), one);
}

/* the corners' places on the rasterizer's step (port_vk_on_step), as parts of
   the viewport's half */
static inline __m128 port_vk_light_places(__m128 at)
{
	__m128 const half = _mm_set1_ps(0.5f), size = _mm_castsi128_ps(_mm_set1_epi32(0x7fffffff));
	__m128 const near = _mm_cmplt_ps(_mm_and_ps(at, size), _mm_set1_ps(PORT_VK_SNAP_LIMIT));
	__m128i const step = _mm_cvtps_epi32(_mm_mul_ps(_mm_sub_ps(at, half), _mm_set1_ps((float)PORT_RASTER_STEP)));
	__m128 const on = _mm_add_ps(_mm_mul_ps(_mm_cvtepi32_ps(step), _mm_set1_ps(1.0f / (float)PORT_RASTER_STEP)), half);
	return _mm_mul_ps(_mm_or_ps(_mm_and_ps(near, on), _mm_andnot_ps(near, at)),
		_mm_set1_ps(1.0f / (float)PORT_HOST_VIEWPORT_HALF));
}

/* Writes the last four floats of a corner: its fog factor, then three zeros */
PORT_VK_WIDE void port_vk_light_fog(float const *fog, float *corner)
{
	_mm_storeu_ps(corner + PORT_PIXEL_CORNER_FOG, _mm_load_ss(fog));
}

/* Writes a triangle's three corners. The card divides a place by its w, so x, y and z are multiplied by CLIP_W here */
PORT_VK_WIDE void port_vk_light_store(struct port_vk_corners const *from, __m128 x, __m128 y, __m128 z, __m128 clip_w,
	float *out)
{
	__m128 place[3];
	float fog[4];
	int i;
	x = _mm_mul_ps(x, clip_w);
	y = _mm_mul_ps(y, clip_w);
	z = _mm_mul_ps(z, clip_w);
	_MM_TRANSPOSE4_PS(x, y, z, clip_w);
	place[0] = x;
	place[1] = y;
	place[2] = z;
	_mm_storeu_ps(fog, from->fog);
	for (i = 0; i < 3; i++, out += PORT_PIXEL_CORNER_FLOATS)
	{
		_mm_storeu_ps(out, place[i]);
		port_vk_copy_colors_and_texcoords(from, i, out);
		port_vk_light_fog(&fog[i], out);
	}
}

/* Writes one triangle and returns its depth classification from port_vk_light_end.
   Each corner holds its position multiplied by w for the card to divide,
   followed by its colors, texture coordinates and fog factor.
   If all w values are equal or any is nonpositive, the card gets a w of 1
   at each corner. The depth of a draw with depth on w still comes from the
   corners' own, except that a triangle classified as PORT_VK_FARTHEST gets a
   depth of 0 at all three. A triangle that crosses the far plane can only be
   clipped by corners recorded with their own w (port_vk_light_cut), so one
   that got a w of 1 returns PORT_VK_WITHIN. */
static inline int port_vk_record_light(struct port_pixel_state const *pixel, struct port_vk_corners const *from, float *out)
{
	__m128 const w = from->w;
	int const through_w = port_vk_all_corners(_mm_cmpgt_ps(w, _mm_setzero_ps())) && !port_vk_equal_w(w);
	int const end = port_vk_light_end(pixel, w);
	/* (what is not drawn: its three corners to one line beside the window) */
	__m128 x = end == PORT_VK_OUTSIDE ? _mm_set1_ps(-4.0f) : port_vk_light_places(from->x), y = port_vk_light_places(from->y);
	__m128 z = end == PORT_VK_FARTHEST ? _mm_setzero_ps() : port_vk_light_depths(pixel, from);
	port_vk_light_store(from, x, y, z, through_w ? w : _mm_set1_ps(1.0f), out);
	return end == PORT_VK_CROSSES && !through_w ? PORT_VK_WITHIN : end;
}

/* a new corner on an edge, at the far plane: a corner's numbers all go evenly
   along the edge, as its place is held times its w. Always from the corner that
   stays, so that two triangles that share the edge still meet there */
static void port_vk_light_corner(float const *stays, float const *goes, float far, float *out)
{
	float const part = (far - stays[PORT_PIXEL_CORNER_W]) / (goes[PORT_PIXEL_CORNER_W] - stays[PORT_PIXEL_CORNER_W]);
	int i;
	for (i = 0; i < PORT_PIXEL_CORNER_FLOATS; i++)
		out[i] = stays[i] + part * (goes[i] - stays[i]);
}

/* a triangle that crosses the far plane, from its corners as recorded: what is
   left of it, one triangle or two. How many */
static unsigned port_vk_light_cut(float const *corners, float far, float *out)
{
	size_t const corner = PORT_PIXEL_CORNER_FLOATS * sizeof(float);
	float const *at[3];
	int i, first = 0, stay = 0;
	for (i = 0; i < 3; i++)
	{
		at[i] = corners + i * PORT_PIXEL_CORNER_FLOATS;
		stay += at[i][PORT_PIXEL_CORNER_W] <= far;
	}
	/* first: the corner that is alone on its side */
	for (i = 0; i < 3; i++)
		if ((at[i][PORT_PIXEL_CORNER_W] <= far) == (stay == 1))
			first = i;
	{
		float const *alone = at[first], *next = at[(first + 1) % 3], *last = at[(first + 2) % 3];
		if (stay == 1)
		{
			memcpy(out, alone, corner);
			port_vk_light_corner(alone, next, far, out + PORT_PIXEL_CORNER_FLOATS);
			port_vk_light_corner(alone, last, far, out + 2 * PORT_PIXEL_CORNER_FLOATS);
			return 1;
		}
		memcpy(out, next, corner);
		memcpy(out + PORT_PIXEL_CORNER_FLOATS, last, corner);
		port_vk_light_corner(last, alone, far, out + 2 * PORT_PIXEL_CORNER_FLOATS);
		memcpy(out + 3 * PORT_PIXEL_CORNER_FLOATS, next, corner);
		memcpy(out + 4 * PORT_PIXEL_CORNER_FLOATS, out + 2 * PORT_PIXEL_CORNER_FLOATS, corner);
		port_vk_light_corner(next, alone, far, out + 5 * PORT_PIXEL_CORNER_FLOATS);
		return 2;
	}
}

/* ---- a draw's triangles ----

   A triangle's neighbors share its vertices. For triangles that can share corners (port_vk_light_can_share), only one
   thing depends on the triangle: whether the card gets the vertex's own w or 1 (port_vk_record_light).
   So a shared vertex is written once for each form needed,
   when the first triangle needs that form, and a triangle is three numbers of written corners. A strip's or a mesh's
   corners
   take about a third of the room that three a triangle would, and the card's vertex shader runs once for each. */

/* what a draw's triangles have written so far, and the room that is left */
struct port_vk_light_out
{
	float *corner;                /* where the next corner goes, */
	uint32_t next, end;           /* its number, and the first number past the room */
	uint32_t *numbers;            /* where the next triangle's three numbers go */
	uint32_t *numbers_end;
};
/* the corners and the numbers one triangle may take: the far plane's cut makes two of it (port_vk_light_cut) */
#define PORT_VK_LIGHT_MOST 6

/* by the draw's vertices' numbers: where each has been written. It holds for the draw with this stamp */
struct port_vk_light_seen
{
	uint32_t stamp;
	float w;
	uint32_t corner[2];           /* the number of its corner with its own w, and with w 1; or none yet */
};
#define PORT_VK_LIGHT_NONE 0xffffffffu
static struct port_vk_light_seen *port_vk_light_seen;
static unsigned port_vk_light_seen_room;
static uint32_t port_vk_light_stamp;

/* Begins a draw of USED vertices, none of them written yet. Returns 0 where there is no memory for the list */
static int port_vk_light_begin(unsigned used)
{
	if (port_vk_light_seen_room < used)
	{
		unsigned const room = used + used / 2 + 64;
		struct port_vk_light_seen *more = calloc(room, sizeof(*more));
		if (!more)
			return 0;
		free(port_vk_light_seen);
		port_vk_light_seen = more;
		port_vk_light_seen_room = room;
		port_vk_light_stamp = 0;
	}
	if (++port_vk_light_stamp == 0)
	{
		/* (the stamps came round) */
		memset(port_vk_light_seen, 0, port_vk_light_seen_room * sizeof(*port_vk_light_seen));
		port_vk_light_stamp = 1;
	}
	return 1;
}

/* Returns whether a vertex with this w can be shared: it lies in front of the eye and, with the depth on w, within the
   depth clip planes and before the last depth word. The depth on z hangs on the whole triangle. */
PORT_VK_WIDE int port_vk_light_can_share(struct port_pixel_state const *pixel, float w)
{
	if (pixel->depth == PORT_VK_DEPTH_W)
		return w > 0.0f && w >= pixel->depth_near_test && w <= pixel->depth_far && w < (float)PORT_DEPTH_MAX;
	return !pixel->depth && w > 0.0f;
}

/* Writes a vertex that can be shared, with its own w or, for a triangle whose corners all have the same, with 1. Its x and
   y are on the rasterizer's grid already. The bits are those of port_vk_record_light. */
PORT_VK_WIDE void port_vk_light_vertex(struct port_pixel_state const *pixel, struct port_vertex_out const *vertex,
	int equal_w, float *corner)
{
	__m128 const from = _mm_loadu_ps(&vertex->x), one = _mm_set1_ps(1.0f);
	__m128 const w = PORT_VK_SPLAT(from, 3);
	__m128 const z = pixel->depth == PORT_VK_DEPTH_W ? port_vk_light_depth_w(pixel, w) : _mm_set1_ps(0.5f);
	__m128 const place = _mm_movelh_ps(_mm_mul_ps(from, _mm_set1_ps(1.0f / (float)PORT_HOST_VIEWPORT_HALF)),
		_mm_unpacklo_ps(z, one));
	_mm_storeu_ps(corner, _mm_mul_ps(place, equal_w ? one : w));
	PORT_VK_COPY_INLINE(corner + PORT_PIXEL_CORNER_COLOR, vertex->color,
		(PORT_PIXEL_CORNER_FOG - PORT_PIXEL_CORNER_COLOR) * sizeof(float));
	port_vk_light_fog(&vertex->fog, corner);
}

/* Writes one triangle: those of its corners that the draw has not written yet, and the numbers of all three. Returns 1.
   Returns 0 with nothing written to OUT if a vertex cannot be shared (port_vk_light_can_share). The caller must then use the
   full rule (port_vk_light_alone). */
PORT_VK_WIDE int port_vk_light_share_triangle(struct port_pixel_state const *pixel, struct port_vertex_out const *vertices,
	unsigned const place[3], struct port_vk_light_out *out)
{
	struct port_vk_light_seen *seen[3];
	int i, equal_w;
	for (i = 0; i < 3; i++)
	{
		seen[i] = &port_vk_light_seen[place[i]];
		if (seen[i]->stamp == port_vk_light_stamp)
			continue;
		if (!port_vk_light_can_share(pixel, vertices[place[i]].w))
			return 0;
		seen[i]->stamp = port_vk_light_stamp;
		seen[i]->w = vertices[place[i]].w;
		seen[i]->corner[0] = seen[i]->corner[1] = PORT_VK_LIGHT_NONE;
	}
	equal_w = seen[0]->w == seen[1]->w && seen[1]->w == seen[2]->w;
	for (i = 0; i < 3; i++)
	{
		if (seen[i]->corner[equal_w] == PORT_VK_LIGHT_NONE)
		{
			port_vk_light_vertex(pixel, &vertices[place[i]], equal_w, out->corner);
			seen[i]->corner[equal_w] = out->next++;
			out->corner += PORT_PIXEL_CORNER_FLOATS;
		}
		*out->numbers++ = seen[i]->corner[equal_w];
	}
	return 1;
}

/* a triangle by the full rule, with corners of its own; two where the far plane cuts it so */
static __attribute__((noinline)) void port_vk_light_alone(struct port_pixel_state const *pixel,
	struct port_vk_corners const *from, struct port_vk_light_out *out)
{
	unsigned made = 1, i;
	if (port_vk_record_light(pixel, from, out->corner) == PORT_VK_CROSSES)
	{
		/* (once more, to where it is quickly read back) */
		float whole[PORT_VULKAN_LIGHT_FLOATS];
		port_vk_record_light(pixel, from, whole);
		made = port_vk_light_cut(whole, pixel->depth_far, out->corner);
	}
	out->corner += made * PORT_VULKAN_LIGHT_FLOATS;
	for (i = 0; i < 3 * made; i++)
		*out->numbers++ = out->next++;
}

/* Writes a draw's triangles, from TRIANGLES written out or (NULL) from their places among its USED vertices, as far as
   there is room. Returns how many of the COUNT triangles it has dealt with. The far plane's cut can make two of one. */
static unsigned port_vk_record_lights(struct port_pixel_state const *pixel, struct port_triangle const *triangles,
	struct port_vertex_out const *vertices, unsigned used, unsigned const (*places)[3], unsigned count,
	struct port_vk_light_out *out)
{
	int const shares = port_vk_shares_corners && !triangles && port_vk_light_begin(used);
	unsigned t;
	for (t = 0; t < count && out->end - out->next >= PORT_VK_LIGHT_MOST &&
		out->numbers_end - out->numbers >= PORT_VK_LIGHT_MOST; t++)
	{
		struct port_vk_corners from;
		if (shares && port_vk_light_share_triangle(pixel, vertices, places[t], out))
			continue;
		if (triangles)
			port_vk_corners_of_triangle(&triangles[t], &from);
		else
			port_vk_corners_of_places(vertices, places[t], &from);
		port_vk_light_alone(pixel, &from, out);
	}
	return t;
}

/* Compares the shared corners with the full rule's for each triangle that can share vertices (host/wide_test.c).
   Returns how many triangles it compares, even if none reuse a vertex, or -1 for a difference or if there is no
   memory for the list. */
long port_vulkan_light_test(struct port_pixel_state const *pixel, struct port_vertex_out const *vertices, unsigned used,
	unsigned const (*places)[3], unsigned count, float *corners, uint32_t *numbers)
{
	struct port_vk_light_out out = { corners, 0, 3 * count, numbers, numbers + 3 * count };
	long shared = 0;
	unsigned t, i;
	if (!port_vk_light_begin(used))
		return -1;
	for (t = 0; t < count; t++)
	{
		uint32_t const *corner = out.numbers;
		struct port_vk_corners from;
		float plain[PORT_VULKAN_LIGHT_FLOATS];
		if (!port_vk_light_share_triangle(pixel, vertices, places[t], &out))
			continue;
		shared++;
		port_vk_corners_of_places(vertices, places[t], &from);
		if (port_vk_record_light(pixel, &from, plain) != PORT_VK_WITHIN)
			return -1;
		for (i = 0; i < 3; i++)
			if (memcmp(corners + corner[i] * PORT_PIXEL_CORNER_FLOATS, plain + i * PORT_PIXEL_CORNER_FLOATS,
				PORT_PIXEL_CORNER_FLOATS * sizeof(float)) != 0)
				return -1;
	}
	return shared;
}
