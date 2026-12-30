/* port/graphics/vulkan/light_corners.h writes a draw's triangles for the lighter way.
   Start at port_vk_record_lights. In chip mode the card finishes a vertex
   from the program results and a number carrying the triangle's flags.
   Shared mode writes a finished vertex once per form (own w or 1) and
   uses an index buffer. Own mode gives each triangle finished corners.
   All three use port_vk_light_alone for cuts and other special cases.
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
	/* Both lists arrive on the raster grid (port_corner_look and port_corner_add for named corners,
	   port_target_step_corners for whole triangles). The layer trial uses whole pixels.
	   Put triangles outside the depth range on one line beside the window. */
	__m128 const scale = _mm_set1_ps(1.0f / (float)PORT_HOST_VIEWPORT_HALF);
	__m128 const x = end == PORT_VK_OUTSIDE ? _mm_set1_ps(-4.0f) : _mm_mul_ps(from->x, scale);
	__m128 const y = _mm_mul_ps(from->y, scale);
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

/* ---- a draw's triangles ---- */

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

/* Indexed draws keep separate slots for a vertex with its own w and
   with w = 1. A chip draw only needs this table for a sparse list or
   a split draw, and uses slot zero for both forms. */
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
		*out->numbers++ = out->next++ | (port_vk_corner_mode == PORT_VK_CHIP ? PORT_VK_CORNER_FINISHED : 0);
}

/* ---- corners finished by the vertex shader ---- */

/* Copy the program results through fog straight into mapped storage. The
   assembly pass has rounded x and y and may have added vertices at cuts.
   Keep the division here. Shader division can miss by a bit even when
   the following product is correctly rounded. */
PORT_VK_WIDE void port_vk_chip_four(struct port_pixel_state const *pixel, struct port_vertex_out const *const v[4],
	float *const to[4], unsigned n)
{
	float depth[4];
	__m128 z = _mm_set1_ps(0.5f);
	unsigned i;
	if (pixel->depth == PORT_VK_DEPTH_W)
	{
		__m128 const w = _mm_setr_ps(v[0]->w, v[1]->w, v[2]->w, v[3]->w);
		z = port_vk_light_depth_w(pixel, w);
		if (!port_vk_clamps)
			z = _mm_min_ps(_mm_max_ps(z, _mm_setzero_ps()), _mm_set1_ps(1.0f));
	}
	_mm_storeu_ps(depth, z);
	for (i = 0; i < n; i++)
	{
		PORT_VK_COPY_INLINE(to[i], v[i], (PORT_PIXEL_CORNER_FOG + 1) * sizeof(float));
		to[i][PORT_PIXEL_CORNER_OVER_W] = depth[i];
		to[i][PORT_PIXEL_CORNER_X] = to[i][PORT_PIXEL_CORNER_Y] = 0.0f;
	}
}

/* A whole list fits. The original numbers still name the vertices, relative
   to the start of this draw. Repeat the first input in unused lanes. */
static void port_vk_chip_vertices(struct port_pixel_state const *pixel, struct port_vertex_out const *v,
	unsigned used, struct port_vk_light_out *out)
{
	unsigned const step = PORT_PIXEL_CORNER_FLOATS;
	float *at = out->corner;
	out->corner += used * step;
	out->next += used;
	while (used >= 4)
	{
		struct port_vertex_out const *from[] = { v, v + 1, v + 2, v + 3 };
		float *to[] = { at, at + step, at + 2 * step, at + 3 * step };
		port_vk_chip_four(pixel, from, to, 4);
		used -= 4;
		v += 4;
		at += 4 * step;
	}
	if (used)
	{
		struct port_vertex_out const *from[] = { v, used > 1 ? v + 1 : v, used > 2 ? v + 2 : v, v };
		float *to[] = { at, used > 1 ? at + step : at, used > 2 ? at + 2 * step : at, at };
		port_vk_chip_four(pixel, from, to, used);
	}
}

/* A list larger than the remaining space, or mostly culled. Number only
   vertices actually needed in this piece. Reserve each slot immediately
   so a far cut can put finished corners between groups of four. */
struct port_vk_chip_group
{
	struct port_vertex_out const *from[4];
	float *to[4];
	unsigned count;
};

static __attribute__((noinline)) void port_vk_chip_gather(struct port_pixel_state const *pixel,
	struct port_vertex_out const *vertices, unsigned const place[3], uint32_t flags, struct port_vk_light_out *out,
	struct port_vk_chip_group *group)
{
	unsigned i;
	for (i = 0; i < 3; i++)
	{
		struct port_vk_light_seen *seen = &port_vk_light_seen[place[i]];
		if (seen->stamp != port_vk_light_stamp)
		{
			seen->stamp = port_vk_light_stamp;
			seen->corner[0] = out->next++;
			group->from[group->count] = &vertices[place[i]];
			group->to[group->count++] = out->corner;
			out->corner += PORT_PIXEL_CORNER_FLOATS;
			if (group->count == 4)
			{
				port_vk_chip_four(pixel, group->from, group->to, 4);
				group->count = 0;
			}
		}
		*out->numbers++ = flags | seen->corner[0];
	}
}

/* Compare only the three w values. Every corner gets the same flags.
   A crossing needs the full rule, including the case that uses w = 1
   and therefore cannot be cut. */
static __attribute__((noinline)) unsigned port_vk_chip_triangles(struct port_pixel_state const *pixel,
	struct port_vertex_out const *vertices, unsigned used, unsigned const (*places)[3], unsigned count,
	struct port_vk_light_out *out)
{
	uint32_t const base = out->next;
	/* port_vk_draw_find_room guarantees six slots. Leave those free
	   after the vertex list so even a first triangle cut in two fits. */
	int const dense = used <= out->end - base - PORT_VK_LIGHT_MOST && used <= 3 * count &&
		count <= (unsigned)(out->numbers_end - out->numbers) / 3;
	struct port_vk_chip_group group;
	unsigned t;
	group.count = 0;
	if (dense)
		port_vk_chip_vertices(pixel, vertices, used, out);
	else if (!port_vk_light_begin(used))
		return 0;
	for (t = 0; t < count && out->numbers_end - out->numbers >= PORT_VK_LIGHT_MOST &&
		out->end - out->next >= PORT_VK_LIGHT_MOST; t++)
	{
		unsigned const *p = places[t];
		float const a = vertices[p[0]].w, b = vertices[p[1]].w, c = vertices[p[2]].w;
		int end = PORT_VK_WITHIN;
		uint32_t flags;
		/* One vertex in range rules out both "all before" and "all
		   farthest". Only the far cut still needs all three tests. */
		if (pixel->depth == PORT_VK_DEPTH_W && (a < pixel->depth_near_test || a >= (float)PORT_DEPTH_MAX ||
			a > pixel->depth_far || b > pixel->depth_far || c > pixel->depth_far))
			end = port_vk_light_end(pixel, _mm_setr_ps(a, b, c, c));
		if (end == PORT_VK_CROSSES)
		{
			struct port_vk_corners from;
			port_vk_corners_of_places(vertices, p, &from);
			port_vk_light_alone(pixel, &from, out);
			continue;
		}
		flags = a > 0 && b > 0 && c > 0 && (a != b || b != c) ? PORT_VK_CORNER_USE_W : 0;
		if (end == PORT_VK_OUTSIDE)
			flags |= PORT_VK_CORNER_OUTSIDE;
		if (end == PORT_VK_FARTHEST)
			flags |= PORT_VK_CORNER_FARTHEST;
		if (dense)
		{
			*out->numbers++ = flags | (base + p[0]);
			*out->numbers++ = flags | (base + p[1]);
			*out->numbers++ = flags | (base + p[2]);
		}
		else
			port_vk_chip_gather(pixel, vertices, p, flags, out, &group);
	}
	if (group.count)
	{
		unsigned i;
		for (i = group.count; i < 4; i++)
			group.from[i] = group.from[0];
		port_vk_chip_four(pixel, group.from, group.to, group.count);
	}
	return t;
}

/* Writes a draw's triangles, from TRIANGLES written out or (NULL) from their places among its USED vertices, as far as
   there is room. Returns how many of the COUNT triangles it has dealt with. The far plane's cut can make two of one. */
static unsigned port_vk_record_lights(struct port_pixel_state const *pixel, struct port_triangle const *triangles,
	struct port_vertex_out const *vertices, unsigned used, unsigned const (*places)[3], unsigned count,
	struct port_vk_light_out *out)
{
	int const shares = port_vk_corner_mode == PORT_VK_SHARED && !triangles && port_vk_light_begin(used);
	unsigned t;
	/* Window z uses a triangle plane. Whole triangles have no shared
	   list. If the temporary numbering table cannot grow, the full rule
	   still makes progress in the same buffer. */
	if (port_vk_corner_mode == PORT_VK_CHIP && !triangles && pixel->depth != PORT_VK_DEPTH_Z)
	{
		t = port_vk_chip_triangles(pixel, vertices, used, places, count, out);
		if (t)
			return t;
	}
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
