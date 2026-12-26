/* port/graphics/graphics_pixel_lanes_dots.h: the dot-product stages side by side.
   A part of graphics_pixel_lanes.h, which includes it once a form.

   A dot-product stage's (modes 9, 11, 12 and 17) place, and so its level
   of detail, come from the texel an earlier stage has just read, so the
   stages cannot each be read for the whole span at once. port_wideN_dots
   takes the span's stages in their order as port_plan_textures does, each
   step on every lane: the vector a texel makes (port_dot_vector), the
   products, the reflection, the level of detail from the coordinates'
   changes at the pixels (graphics_lod.h's lookup_rho, compiled at this
   width as the cube map's steps are), and the read. Each lane takes its
   pixel's own steps on its own numbers.

   A number that is not one may keep other bits here than there (which
   operand's it keeps is the compiler's), and nothing kept depends on
   those bits: a level of detail comes out of compares, which answer the
   same for any of them; a place that is not a number is read by itself,
   as in the stages above, through the reads of a pixel alone; and the
   vector of a texel such a lane read comes from port_dot_vector itself. */

/* the vectors a stage's mapping makes of the lanes' texels
   (port_dot_vector); ODD: the lanes some texel of which was read by
   itself, whose parts may be any number */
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
	/* (a half or more, and below 256: cut to the whole number below) */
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

/* the coordinates the stages of planes->needs have at the span's pixels
   and their changes across one, a coordinate a vector
   (port_pixel_plan_lods_at's point) */
static __attribute__((noinline)) void PORT_W(points)(struct port_lod_planes const *planes, int const *columns,
	int const *rows, wide_vec point[PORT_TEXTURE_STAGES][3][4])
{
	wide_vec across = port_w_float(*(wide_ivec const *)columns) - port_w_splat(planes->q[3]);
	wide_vec vd = port_w_float(*(wide_ivec const *)rows) - port_w_splat(planes->q[4]);
	wide_vec vq1 = port_w_splat(planes->q[1]), vq2 = port_w_splat(planes->q[2]);
	wide_vec vw = port_w_splat(1.0f) / ((port_w_splat(planes->q[0]) + vq1 * across) + vq2 * vd);
	DWORD stage;
	int c;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		if (planes->needs & (1u << stage))
			for (c = 0; c < 4; c++)
			{
				wide_vec p1 = port_w_splat(planes->p[stage][c][1]), p2 = port_w_splat(planes->p[stage][c][2]);
				wide_vec v = ((port_w_splat(planes->p[stage][c][0]) + p1 * across) + p2 * vd) * vw;
				point[stage][0][c] = v;
				point[stage][1][c] = (p1 - v * vq1) * vw;
				point[stage][2][c] = (p2 - v * vq2) * vw;
			}
}

/* a dot-product stage's level of detail (port_lookup_lod_with), counted */
PORT_W_INLINE wide_vec PORT_W(lookup_lod)(struct port_pixel_state const *state, float const n[8], DWORD stage,
	DWORD mode, wide_vec const (*point)[3][4], wide_vec const (*vectors)[3], int live)
{
	wide_vec rho, half, lod;
	/* (no level of its can matter) */
	if (port_level_free(&state->samplers[stage]))
		return port_w_splat(0.0f);
	rho = PORT_W(lod_lookup_rho)(stage, mode, point, vectors, port_w_splat(n[0]), port_w_splat(n[1]));
	if (n[2] == 0.0f && !(n[6] > 0.5f) && !port_w_bits(rho > port_w_splat(1.0f)))
		return port_w_splat(0.0f);
	if (n[5] > 0.5f || (!(n[6] > 0.5f) && n[2] != 0.0f))
		half = port_w_splat(0.5f) * PORT_W(log2)(rho);
	else
		half = port_w_splat(0.0f);
	lod = PORT_W(stage_lod)(rho, half, n);
	PORT_W(count_lod)(state, lod, live);
	return lod;
}

/* the texture stages of a span with dot products among them. POINT: the
   coordinates' changes at the pixels (none: a triangle without planes,
   whose levels are 0) */
static __attribute__((noinline)) int PORT_W(dots)(struct port_pixel_plan const *plan,
	struct port_pixel_state const *state, wide_vec const *in, wide_vec const lods[PORT_TEXTURE_STAGES],
	wide_vec const (*point)[3][4], int live, unsigned band, wide_vec (*s)[4])
{
	wide_vec zero = port_w_splat(0.0f), vectors[PORT_TEXTURE_STAGES][3], dots[PORT_TEXTURE_STAGES];
	wide_vec const nothing[4] = { zero, zero, zero, zero };
	unsigned made = 0;   /* the stages whose registers hold a texel; the others' are 0 */
	DWORD u;
	int odd = 0, c;
	for (u = 0; u < PORT_TEXTURE_STAGES; u++)
		dots[u] = vectors[u][0] = vectors[u][1] = vectors[u][2] = zero;
#define PORT_W_SOURCE(which) (made & (1u << state->input_textures[which]) ? \
	(wide_vec const *)s[PORT_REG_T0 + state->input_textures[which]] : nothing)
	for (u = 0; u < plan->used_count; u++)
	{
		DWORD stage = plan->used[u], mode = state->texture_modes[stage];
		struct port_plan_texture const *t = &plan->textures[stage];
		struct port_sampler const *sampler = &state->samplers[stage];
		wide_vec *out = s[PORT_REG_T0 + stage], lod = zero;
		if (mode <= 4)
		{
			odd |= PORT_W(texture)(plan, state, in, lods, live, band, stage, mode, s);
			if (mode == 4 || t->fetch || t->fetch_volume || t->shadow)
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
			struct port_plan_level const *base[PORT_WIDE_LANES];
			wide_vec place[3];
			if (point)
				lod = PORT_W(lookup_lod)(state, t->numbers, stage, 9, point, (wide_vec const (*)[3])vectors, live);
			place[0] = dots[1];
			place[1] = dots[2];
			made |= 1u << stage;
#if PORT_WIDE_LANES == 8
			/* from one level as a flat stage's (the menus' warp reads a
			   level of 16 by 16 texels this way) */
			if (t->flat && PORT_W(flat)(state, t, sampler, t->level, place[0], place[1], &lod, live, band, stage, out))
				continue;
#endif
			for (c = 0; c < PORT_WIDE_LANES; c++)
				base[c] = t->level;
			odd |= PORT_W(sample)(state, t, sampler, base, place, &lod, live, band, stage, out);
		}
		else if (mode == 11)
		{
			wide_vec normal[3];
			PORT_W(dot_vector)(PORT_W_SOURCE(3), state->dot_mappings[3], odd, vectors[3]);
			normal[0] = dots[1];
			normal[1] = dots[2];
			normal[2] = PORT_W(dot)(&in[8 + 4 * 3], vectors[3]);
			if (point)
				lod = PORT_W(lookup_lod)(state, t->numbers, stage, 11, point, (wide_vec const (*)[3])vectors, live);
			odd |= PORT_W(cube)(state, t, sampler, normal, &lod, live, band, stage, out);
		}
		else
		{
			wide_vec eye[3], reflection[3], length, along;
			for (c = 0; c < 3; c++)
				eye[c] = in[8 + 4 * (1 + c) + 3];
			length = dots[1] * dots[1] + dots[2] * dots[2] + dots[3] * dots[3];
			along = dots[1] * eye[0] + dots[2] * eye[1] + dots[3] * eye[2];
			along = (wide_vec)((wide_ivec)(port_w_splat(2.0f) * along * (port_w_splat(1.0f) / length)) & (length > zero));
			for (c = 0; c < 3; c++)
				reflection[c] = dots[1 + c] * along - eye[c];
			if (point)
				lod = PORT_W(lookup_lod)(state, t->numbers, stage, 12, point, (wide_vec const (*)[3])vectors, live);
			odd |= PORT_W(cube)(state, t, sampler, reflection, &lod, live, band, stage, out);
		}
		made |= 1u << stage;
	}
#undef PORT_W_SOURCE
	return odd;
}
