/* port/graphics/vulkan/light_corners.h: a draw's triangles written into the corners' buffer for the lighter
   way: three corners of 32 floats each.
   Part of graphics_vulkan.c. */

/* Where a triangle with the depth on w lies, by its three w (the fourth lane is
   not read). OUTSIDE the depth clip planes it is not drawn; one that CROSSES the
   far one is cut there (the sea ends at it, and with it the horizon). FARTHEST:
   past the largest word all depths are that word, whose place in the buffer is 0 */
enum { PORT_VK_WITHIN, PORT_VK_OUTSIDE, PORT_VK_CROSSES, PORT_VK_FARTHEST };
static inline int port_vk_light_end(struct port_pixel_state const *pixel, __m128 w)
{
	int const past = _mm_movemask_ps(_mm_cmpgt_ps(w, _mm_set1_ps(pixel->depth_far))) & 7;
	if (pixel->depth != PORT_VK_DEPTH_W)
		return PORT_VK_WITHIN;
	if (past == 7 || (_mm_movemask_ps(_mm_cmplt_ps(w, _mm_set1_ps(pixel->depth_near_test))) & 7) == 7)
		return PORT_VK_OUTSIDE;
	if (past)
		return PORT_VK_CROSSES;
	return (_mm_movemask_ps(_mm_cmpge_ps(w, _mm_set1_ps((float)PORT_DEPTH_MAX))) & 7) == 7 ? PORT_VK_FARTHEST :
		PORT_VK_WITHIN;
}

static inline __m128 port_vk_light_depth_w(struct port_pixel_state const *pixel, __m128 w)
{
	__m128 const one = _mm_set1_ps(1.0f);
	__m128 const word = pixel->depth_offset ? _mm_add_ps(w, _mm_set1_ps(pixel->depth_offset_units)) : w;
	return _mm_div_ps(one, _mm_max_ps(word, one));
}

/* The corners' depths as the card gets them: with the depth on w, one over the
   word (graphics_vulkan.h, port_vulkan_depth_over), and so on a depth buffer without
   floats too, where the shader turns it round; with the depth on z the word's
   fraction; without a depth test the middle of the range. The console holds a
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
		struct port_triangle places;
		float rows[4], plane[5];
		_mm_storeu_ps(places.x, from->x);      /* (the call reads x, y and z alone; each row's fourth */
		_mm_storeu_ps(places.y, from->y);      /* is the next one's first) */
		_mm_storeu_ps(places.z, from->z);
		port_triangle_z_plane(&places, pixel, plane);
		_mm_storeu_ps(rows, from->z);
		z = _mm_mul_ps(_mm_add_ps(from->z, _mm_set1_ps(plane[0] - rows[0])), _mm_set1_ps(PORT_DEPTH_STEP));
	}
	return port_vk_clamps ? z : _mm_min_ps(_mm_max_ps(z, _mm_setzero_ps()), one);
}

/* the corners' places on the rasteriser's step (port_vk_on_step), as parts of
   the viewport's half */
static inline __m128 port_vk_light_places(__m128 at)
{
	__m128 const half = _mm_set1_ps(0.5f), size = _mm_castsi128_ps(_mm_set1_epi32(0x7fffffff));
	__m128 const near = _mm_cmplt_ps(_mm_and_ps(at, size), _mm_set1_ps(32768.0f));
	__m128i const step = _mm_cvtps_epi32(_mm_mul_ps(_mm_sub_ps(at, half), _mm_set1_ps((float)PORT_RASTER_STEP)));
	__m128 const on = _mm_add_ps(_mm_mul_ps(_mm_cvtepi32_ps(step), _mm_set1_ps(1.0f / (float)PORT_RASTER_STEP)), half);
	return _mm_mul_ps(_mm_or_ps(_mm_and_ps(near, on), _mm_andnot_ps(near, at)),
		_mm_set1_ps(1.0f / (float)PORT_HOST_VIEWPORT_HALF));
}

PORT_VK_WIDE void port_vk_light_store(struct port_vk_corners const *from, __m128 x, __m128 y, __m128 z, __m128 clip_w,
	float *out)
{
	__m128 place[3], fog = from->fog;
	int i;
	x = _mm_mul_ps(x, clip_w);
	y = _mm_mul_ps(y, clip_w);
	z = _mm_mul_ps(z, clip_w);
	_MM_TRANSPOSE4_PS(x, y, z, clip_w);
	place[0] = x;
	place[1] = y;
	place[2] = z;
	for (i = 0; i < 3; i++, out += PORT_PIXEL_CORNER_FLOATS)
	{
		_mm_storeu_ps(out, place[i]);
		port_vk_copy_colors_and_texcoords(from, i, out);
		_mm_storeu_ps(out + PORT_PIXEL_CORNER_FOG, fog);
		fog = _mm_shuffle_ps(fog, fog, _MM_SHUFFLE(3, 3, 2, 1));
	}
}

/* Writes one triangle to out and returns 1 if the fast path can handle it.
   Returns 0 without writing if the caller must use the full rule.
   The vertices already have x and y on the rasterizer's grid. One test
   checks all three positive w values against the depth range. The full
   rule handles clipping, the last depth word and a depth plane on z. */
PORT_VK_WIDE int port_vk_light_within(struct port_pixel_state const *pixel, struct port_vk_corners const *from,
	float *out)
{
	__m128 const w = from->w, scale = _mm_set1_ps(1.0f / (float)PORT_HOST_VIEWPORT_HALF);
	__m128 const one = _mm_set1_ps(1.0f);
	__m128 inside = _mm_cmpgt_ps(w, _mm_setzero_ps()), z = _mm_set1_ps(0.5f), clip_w;
	if (pixel->depth == PORT_VK_DEPTH_W)
	{
		inside = _mm_and_ps(inside, _mm_cmpge_ps(w, _mm_set1_ps(pixel->depth_near_test)));
		inside = _mm_and_ps(inside, _mm_cmple_ps(w, _mm_set1_ps(pixel->depth_far)));
		inside = _mm_and_ps(inside, _mm_cmplt_ps(w, _mm_set1_ps((float)PORT_DEPTH_MAX)));
	}
	else if (pixel->depth)
		return 0;
	if ((_mm_movemask_ps(inside) & 7) != 7)
		return 0;
	if (pixel->depth == PORT_VK_DEPTH_W)
		z = port_vk_light_depth_w(pixel, w);
	clip_w = (_mm_movemask_ps(_mm_cmpeq_ps(w, _mm_shuffle_ps(w, w, _MM_SHUFFLE(0, 0, 0, 0)))) & 7) == 7 ? one : w;
	port_vk_light_store(from, _mm_mul_ps(from->x, scale), _mm_mul_ps(from->y, scale), z, clip_w, out);
	return 1;
}

/* Writes one triangle and returns its depth classification from port_vk_light_end.
   Each corner holds its position multiplied by w for the card to divide,
   followed by its colors, texture coordinates and fog factor.
   As in the exact path, all three corners use 1 in place of w if the three
   values are equal or any value is not positive. In that case a triangle
   that crosses the far plane returns PORT_VK_WITHIN. The caller cannot
   clip it because the recorded corners lack the original w values. */
static inline int port_vk_record_light(struct port_pixel_state const *pixel, struct port_vk_corners const *from, float *out)
{
	__m128 const w = from->w, turned = _mm_shuffle_ps(w, w, _MM_SHUFFLE(3, 0, 2, 1));
	int const through_w = (_mm_movemask_ps(_mm_cmpgt_ps(w, _mm_setzero_ps())) & 7) == 7 &&
		(_mm_movemask_ps(_mm_cmpeq_ps(w, turned)) & 3) != 3;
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

/* a draw's triangles, from TRIANGLES written out or (NULL) from their places
   among the vertices. How many were written: up to twice as many as came */
static unsigned port_vk_record_lights(struct port_pixel_state const *pixel, struct port_triangle const *triangles,
	struct port_vertex_out const *vertices, unsigned const (*places)[3], unsigned count, float *corners)
{
	unsigned t, written = 0;
	for (t = 0; t < count; t++)
	{
		float *out = corners + (size_t)written * PORT_VULKAN_LIGHT_FLOATS, whole[PORT_VULKAN_LIGHT_FLOATS];
		struct port_vk_corners from;
		if (triangles)
			port_vk_corners_of_triangle(&triangles[t], &from);
		else
			port_vk_corners_of_places(vertices, places[t], &from);
		if ((!triangles && port_vk_light_within(pixel, &from, out)) ||
			port_vk_record_light(pixel, &from, out) != PORT_VK_CROSSES)
		{
			written++;
			continue;
		}
		/* (once more, to where it is quickly read back) */
		port_vk_record_light(pixel, &from, whole);
		written += port_vk_light_cut(whole, pixel->depth_far, out);
	}
	return written;
}

int port_vulkan_light_test(struct port_pixel_state const *pixel, struct port_vertex_out const *vertices,
	unsigned const place[3])
{
	struct port_vk_corners from;
	float fast[PORT_VULKAN_LIGHT_FLOATS], plain[PORT_VULKAN_LIGHT_FLOATS];
	port_vk_corners_of_places(vertices, place, &from);
	if (!port_vk_light_within(pixel, &from, fast))
		return 0;
	return port_vk_record_light(pixel, &from, plain) == PORT_VK_WITHIN && !memcmp(fast, plain, sizeof(fast)) ? 1 : -1;
}
