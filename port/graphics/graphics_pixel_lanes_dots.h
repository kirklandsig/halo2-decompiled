/* port/graphics/graphics_pixel_lanes_dots.h: run texture stages that look
   at an earlier stage's texel, one pixel per lane. graphics_pixel_lanes.h
   includes this file for each vector width.

   PORT_W(dots) runs the stages in order, processing all lanes together at
   each step. Mode 6, the water's, moves its own coordinates by the earlier
   texel. The others take dot products with it: mode 17 saves one without
   reading a texture, mode 9 uses two as texture coordinates, and modes 11
   and 12 read a cube map along the normal or the reflected eye vector.
   graphics_lod.h computes how fast these coordinates change across each
   pixel.

   Vector and scalar arithmetic can preserve different bits of a NaN.
   Those bits do not affect the level-of-detail comparisons. A lane with
   a NaN sampling coordinate uses the single-pixel reader. Mappings that
   convert its texel to bytes go through port_dot_vector. */

/* Map each lane's texel to a three-component vector.
   Mapping 0 uses red, green and blue unchanged. Mapping 1 maps byte
   128 to 0 and 255 to 1. Mappings 2 and 3 read signed bytes. For a
   signed byte b, they give (b + 0.5) / 127.5 and b / 127 respectively.

   Mappings 4 through 7 form two 16-bit numbers, alpha above red and
   green above blue. Mapping 4 divides each by 65535 and sets z to 1.
   The others divide signed numbers by 32767 and choose the nonnegative
   z that gives unit length, or 0 if x and y alone exceed that length.

   ODD combines the exception masks from earlier stages. A texture
   that always reads lanes separately does not by itself set any bits.
   For mappings that convert to bytes, redo the marked lanes with
   port_dot_vector. */
PORT_W_INLINE void PORT_W(dot_vector)(wide_vec const texel[4], DWORD mapping, int odd, wide_vec out[3])
{
	wide_vec bytes[4];
	int c, lane;
	if (mapping == 0)
	{
		for (c = 0; c < 3; c++)
			out[c] = texel[c];
		return;
	}
	/* Round each clamped component to the nearest byte, rounding halves up. */
	for (c = 0; c < (mapping < 4 ? 3 : 4); c++)
		bytes[c] = port_w_float(port_w_whole(PORT_W(clamp)(texel[c]) * port_w_splat(255.0f) + port_w_splat(0.5f)));
	if (mapping < 4)
		for (c = 0; c < 3; c++)
		{
			wide_vec byte = bytes[c];
			if (mapping == 1)
				out[c] = (byte - port_w_splat(128.0f)) / port_w_splat(127.0f);
			else if (mapping == 2)
				out[c] = port_w_select(byte >= port_w_splat(128.0f), byte - port_w_splat(255.5f),
					byte + port_w_splat(0.5f)) / port_w_splat(127.5f);
			else
				out[c] = port_w_select(byte >= port_w_splat(128.0f), byte - port_w_splat(256.0f), byte) /
					port_w_splat(127.0f);
		}
	else
	{
		wide_vec high = bytes[3] * port_w_splat(256.0f) + bytes[0], low = bytes[1] * port_w_splat(256.0f) + bytes[2];
		if (mapping == 4)
		{
			out[0] = high / port_w_splat(65535.0f);
			out[1] = low / port_w_splat(65535.0f);
			out[2] = port_w_splat(1.0f);
		}
		else
		{
			wide_vec most = port_w_splat(32768.0f), turn = port_w_splat(65536.0f), rest;
			out[0] = port_w_select(high >= most, high - turn, high) / port_w_splat(32767.0f);
			out[1] = port_w_select(low >= most, low - turn, low) / port_w_splat(32767.0f);
			rest = port_w_splat(1.0f) - out[0] * out[0] - out[1] * out[1];
			out[2] = port_w_root(port_w_most(port_w_splat(0.0f), rest));
		}
	}
	if (__builtin_expect(odd, 0))
		for (lane = 0; lane < PORT_WIDE_LANES; lane++)
			if (odd & (1 << lane))
			{
				float own[4], got[3];
				for (c = 0; c < 4; c++)
					own[c] = texel[c][lane];
				port_dot_vector(own, mapping, got);
				for (c = 0; c < 3; c++)
					out[c][lane] = got[c];
			}
}

/* a vector's product with a stage's first three coordinates */
PORT_W_INLINE wide_vec PORT_W(dot)(wide_vec const at[3], wide_vec const vector[3])
{
	return at[0] * vector[0] + at[1] * vector[1] + at[2] * vector[2];
}

/* For each stage in planes->needs, store the four texture coordinates
   at each pixel in point[stage][0] and their changes across one pixel
   in x and y in point[stage][1] and point[stage][2]. */
static __attribute__((noinline)) void PORT_W(points)(struct port_lod_planes const *planes, int const *columns,
	int const *rows, wide_vec point[PORT_TEXTURE_STAGES][3][4])
{
	struct PORT_W(lod_place) at = PORT_W(locate_pixels)(planes, columns, rows);
	DWORD stage;
	int c;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		if (planes->needs & (1u << stage))
			for (c = 0; c < 4; c++)
			{
				float const *p = planes->p[stage][c];
				struct PORT_W(coordinate) coordinate = PORT_W(evaluate_coordinate)(&at,
					port_w_splat(p[0]), port_w_splat(p[1]), port_w_splat(p[2]));
				point[stage][0][c] = coordinate.value;
				point[stage][1][c] = coordinate.dx;
				point[stage][2][c] = coordinate.dy;
			}
}

/* Compute each lane's level of detail from port_stage_lod_numbers and count only live lanes. */
PORT_W_INLINE wide_vec PORT_W(lookup_lod)(struct port_pixel_state const *state, float const n[PORT_LOD_FIELDS],
	DWORD stage, DWORD mode, wide_vec const (*point)[3][4], wide_vec const (*vectors)[3], int live)
{
	wide_vec rho, lod;
	/* Level 0 suffices when it is the only level read and both filters agree. */
	if (port_level_free(&state->samplers[stage]))
		return port_w_splat(0.0f);
	rho = PORT_W(lod_lookup_rho)(stage, mode, point, vectors,
		port_w_splat(n[PORT_LOD_U_SCALE]), port_w_splat(n[PORT_LOD_V_SCALE]));
	if (PORT_W(all_magnified)(rho, n))
		return port_w_splat(0.0f);
	lod = PORT_W(choose_lod)(rho, n);
	PORT_W(count_lod)(state, lod, live);
	return lod;
}

/* Sample a flat texture at PLACE for modes 6 and 9, which get their
   coordinates from an earlier texel. Return a bit for each lane whose
   coordinates fall outside the vector reader's range at either level.
   Return 0 if all lanes are read together. Reading all lanes separately
   because the texture has no vector reader sets no bits by itself. */
PORT_W_INLINE int PORT_W(placed)(struct port_pixel_state const *state, struct port_plan_texture const *t,
	struct port_sampler const *sampler, wide_vec const place[3], wide_vec const *lod, int live, unsigned band, DWORD stage,
	wide_vec out[4])
{
	struct port_plan_level const *base[PORT_WIDE_LANES];
	int lane;
#if PORT_WIDE_LANES == 8
	/* as a flat stage's read (the menus' warp reads a level of
	   16 by 16 texels this way) */
	if (t->flat && PORT_W(flat)(state, t, sampler, t->level, place[0], place[1], lod, live, band, stage, out))
		return 0;
#endif
	for (lane = 0; lane < PORT_WIDE_LANES; lane++)
		base[lane] = t->level;
	return PORT_W(sample)(state, t, sampler, base, place, lod, live, band, stage, out);
}

/* the place mode 6 reads, by port_pixel_push's steps: AT, the stage's coordinates, over q and moved by the TEXEL's
   blue and green */
PORT_W_INLINE void PORT_W(push)(DWORD stage, wide_vec const at[4], wide_vec const texel[4], wide_vec place[3])
{
	wide_vec const one = port_w_splat(1.0f), over = one / port_w_select(at[3] != port_w_splat(0.0f), at[3], one);
	float m[4];
	port_pixel_push_numbers(stage, m);
	place[0] = at[0] * over + (port_w_splat(m[0]) * texel[2] + port_w_splat(m[2]) * texel[1]);
	place[1] = at[1] * over + (port_w_splat(m[1]) * texel[2] + port_w_splat(m[3]) * texel[1]);
	place[2] = place[1];
}

/* Mode 11 needs stage 3's dot product before stage 2 writes its texture register.
   Stage 3 will read its source again after that write. */
PORT_W_INLINE void PORT_W(dot_normal)(wide_vec const *in, wide_vec const dots[PORT_TEXTURE_STAGES],
	wide_vec const texel[4], DWORD mapping, int odd, wide_vec third_vector[3], wide_vec normal[3])
{
	PORT_W(dot_vector)(texel, mapping, odd, third_vector);
	normal[0] = dots[1];
	normal[1] = dots[2];
	normal[2] = PORT_W(dot)(&in[8 + 4 * 3], third_vector);
}

/* Mode 12 reflects the eye vector about the normal formed by the three dot products.
   The fourth coordinate of each stage supplies one component of the eye vector. */
PORT_W_INLINE void PORT_W(reflect_eye)(wide_vec const *in, wide_vec const dots[PORT_TEXTURE_STAGES],
	wide_vec reflection[3])
{
	int c;
	wide_vec eye[3], length_squared, along;
	for (c = 0; c < 3; c++)
		eye[c] = in[8 + 4 * (1 + c) + 3];
	length_squared = dots[1] * dots[1] + dots[2] * dots[2] + dots[3] * dots[3];
	along = dots[1] * eye[0] + dots[2] * eye[1] + dots[3] * eye[2];
	along = (wide_vec)((wide_ivec)(port_w_splat(2.0f) * along *
		(port_w_splat(1.0f) / length_squared)) & (length_squared > port_w_splat(0.0f)));
	for (c = 0; c < 3; c++)
		reflection[c] = dots[1 + c] * along - eye[c];
}

/* Run the span's texture stages into the texture registers in S.
   POINT supplies coordinates and their changes for dot-product lookups.
   Without it those lookups use level 0. Return the combined lane masks
   for coordinate and shadow filter exceptions across all stages.
   A stage that always reads lanes separately sets bits only for
   those exceptions. */
static __attribute__((noinline)) int PORT_W(dots)(struct port_pixel_plan const *plan,
	struct port_pixel_state const *state, wide_vec const *in, wide_vec const lods[PORT_PIXEL_LEVELS],
	wide_vec const (*point)[3][4], int live, unsigned band, wide_vec (*s)[4])
{
	wide_vec zero = port_w_splat(0.0f), vectors[PORT_TEXTURE_STAGES][3], dots[PORT_TEXTURE_STAGES];
	wide_vec const nothing[4] = { zero, zero, zero, zero };
	unsigned made = 0;   /* stages with a result, including mode 4's coordinates. Other sources read as zero. */
	DWORD u;
	int odd = 0;
	for (u = 0; u < PORT_TEXTURE_STAGES; u++)
		dots[u] = vectors[u][0] = vectors[u][1] = vectors[u][2] = zero;
#define PORT_W_SOURCE(which) (made & (1u << state->input_textures[which]) ? \
	(wide_vec const *)s[PORT_REG_T0 + state->input_textures[which]] : nothing)
	for (u = 0; u < plan->used_count; u++)
	{
		DWORD stage = plan->used[u], mode = state->texture_modes[stage];
		struct port_plan_texture const *t = &plan->textures[stage];
		struct port_sampler const *sampler = &state->samplers[stage];
		wide_vec *out = s[PORT_REG_T0 + stage];
		wide_vec lod = zero;
		if (mode <= 4)
		{
			odd |= PORT_W(texture)(plan, state, in, lods, live, band, stage, mode, s);
			if (mode == 4 || port_wide_reads(t) || t->shadow)
				made |= 1u << stage;
			continue;
		}
		if (mode == 6)
		{
			wide_vec place[3];
			if (!sampler->on)
				continue;
			PORT_W(push)(stage, &in[8 + 4 * stage], PORT_W_SOURCE(stage), place);
			odd |= PORT_W(placed)(state, t, sampler, place, &lods[stage], live, band, stage, out);
			made |= 1u << stage;
			continue;
		}
		PORT_W(dot_vector)(PORT_W_SOURCE(stage), state->dot_mappings[stage], odd, vectors[stage]);
		dots[stage] = PORT_W(dot)(&in[8 + 4 * stage], vectors[stage]);
		if (mode == 17)
			continue;
		state->counts->dot_lookups += (unsigned long)__builtin_popcount((unsigned)live);
		if (!sampler->on)
			continue;
		if (mode == 9)
		{
			wide_vec const place[3] = { dots[1], dots[2], dots[2] };
			if (point)
				lod = PORT_W(lookup_lod)(state, t->numbers, stage, 9, point,
					(wide_vec const (*)[3])vectors, live);
			odd |= PORT_W(placed)(state, t, sampler, place, &lod, live, band, stage, out);
		}
		else
		{
			/* Keep each mode constant so the compiler can specialize its level calculation. */
			wide_vec direction[3];
			if (mode == 11)
			{
				PORT_W(dot_normal)(in, dots, PORT_W_SOURCE(3), state->dot_mappings[3], odd, vectors[3], direction);
				if (point)
					lod = PORT_W(lookup_lod)(state, t->numbers, stage, 11, point,
						(wide_vec const (*)[3])vectors, live);
			}
			else
			{
				PORT_W(reflect_eye)(in, dots, direction);
				if (point)
					lod = PORT_W(lookup_lod)(state, t->numbers, stage, 12, point,
						(wide_vec const (*)[3])vectors, live);
			}
			odd |= PORT_W(cube)(state, t, sampler, direction, &lod, live, band, stage, out);
		}
		made |= 1u << stage;
	}
#undef PORT_W_SOURCE
	return odd;
}
