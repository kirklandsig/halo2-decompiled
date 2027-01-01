/* port/graphics/graphics_lod.h: finds a cube map's face and coordinates
   and measures how far a texture read moves across one screen pixel.
   The read can use a direction, dot products for a flat texture or cube
   map, or a reflection for a cube map.

   lookup_rho returns the larger squared distance in the x and y screen
   directions, measured in level 0 texels. Each caller uses this value
   to choose the filter and level of detail.

   The same calculations compile in three forms.
   graphics_plan.h uses single-precision C arithmetic for one pixel.
   graphics_pixel_lanes_levels.h uses vectors for several pixels at once.
   graphics_shader_lod.c emits SPIR-V and marks the arithmetic
   NoContraction in the drawing backend's exact fragment shader.
   The software renderer and the exact shader follow the same rules
   for face selection, filtering and level of detail.
   graphics_plan_levels.c is not one of the three forms. It also works on
   several values at once but uses separate arithmetic for its plane
   calculations (graphics_pixel_lanes_levels.h).

   The includer defines, before the include:
     LOD_T                a value: a float, a vector of floats or an instruction's id
     LOD_B                a condition: an int, a vector of masks or an id
     LOD_PARAM, LOD_ARG   the functions' leading parameter and argument
                          (nothing; the words being written)
     LOD_FN(name)         the functions' names
     LOD_CONST(x)         a float constant
     LOD_ADD LOD_SUB LOD_MUL (a, b); LOD_NEG LOD_ABS (a)
     LOD_OVER(a)          1 divided by a
     LOD_GT LOD_GE (a, b); LOD_AND (a, b) of two conditions
     LOD_SEL(condition, a, b)   a when the condition holds, else b
   It has no include guard: each form includes it afresh. No
   name here may be s: that is the leading parameter's name in the shader.

   What the game's code shows is in graphics_pixel.c (the texture modes its
   programs use) and graphics_texel_reads.c (a cube map's faces); the rules here are the
   port's own choices where it shows no value (port/graphics/docs/picture_rules.md):
   the vector a dot-product mode reads from an earlier stage's texel is
   taken as the same at the pixel's neighbors, so a lookup's place changes
   across a pixel only as the contributing stages' coordinates change. */

/* a coordinate at the pixel from its plane over w (at the first corner,
   its change a pixel in x, in y): out[0] its value there, out[1] and
   out[2] its change across one pixel in x and in y. w is one over the
   plane of 1/w at the pixel, qx and qy that plane's changes; across and
   down the pixel's distance from the first corner. The steps are
   port_pixel_lods_at's. */
static void LOD_FN(value)(LOD_PARAM LOD_T const plane[3], LOD_T across, LOD_T down, LOD_T w, LOD_T qx, LOD_T qy,
	LOD_T out[3])
{
	LOD_T p = LOD_ADD(LOD_ADD(plane[0], LOD_MUL(plane[1], across)), LOD_MUL(plane[2], down));
	out[0] = LOD_MUL(p, w);
	out[1] = LOD_MUL(LOD_SUB(plane[1], LOD_MUL(out[0], qx)), w);
	out[2] = LOD_MUL(LOD_SUB(plane[2], LOD_MUL(out[0], qy)), w);
}

/* the product of two vectors of three, summed in port_pixel_shade's order */
static LOD_T LOD_FN(dot3)(LOD_PARAM LOD_T const a[3], LOD_T const b[3])
{
	return LOD_ADD(LOD_ADD(LOD_MUL(a[0], b[0]), LOD_MUL(a[1], b[1])), LOD_MUL(a[2], b[2]));
}

/* the larger of the two directions' squared changes (texels of level 0
   a pixel, squared): what port_stage_lod takes */
static LOD_T LOD_FN(rho)(LOD_PARAM LOD_T ux, LOD_T vx, LOD_T uy, LOD_T vy)
{
	LOD_T a = LOD_ADD(LOD_MUL(ux, ux), LOD_MUL(vx, vx));
	LOD_T b = LOD_ADD(LOD_MUL(uy, uy), LOD_MUL(vy, vy));
	return LOD_SEL(LOD_GT(a, b), a, b);
}

/* which face of a cube map a direction reads: the largest part and its
   sign, x before y before z where two are equally large */
struct LOD_FN(face)
{
	LOD_B is_x, is_y;            /* the x faces; else the y faces; else the z faces */
	LOD_B plus_x, plus_y, plus_z;
	LOD_T major;                 /* the largest part's size */
	LOD_B valid;                 /* it is above 0 */
	LOD_T safe;                  /* the same, or 1 where it is not above 0 */
};

static void LOD_FN(face_of)(LOD_PARAM LOD_T const d[3], struct LOD_FN(face) *face)
{
	LOD_T zero = LOD_CONST(0.0f);
	LOD_T ax = LOD_ABS(d[0]), ay = LOD_ABS(d[1]), az = LOD_ABS(d[2]);
	face->is_x = LOD_AND(LOD_GE(ax, ay), LOD_GE(ax, az));
	face->is_y = LOD_GE(ay, az);
	face->plus_x = LOD_GE(d[0], zero);
	face->plus_y = LOD_GE(d[1], zero);
	face->plus_z = LOD_GE(d[2], zero);
	face->major = LOD_SEL(face->is_x, ax, LOD_SEL(face->is_y, ay, az));
	face->valid = LOD_GT(face->major, zero);
	face->safe = LOD_SEL(face->valid, face->major, LOD_CONST(1.0f));
}

/* on that face, a vector's three parts as the public cube map rules lay
   them out: the part across the face, the part down it, and the part
   along the face's own axis (out[0..2]). Given the direction itself they
   are its place before the division; given its change across a pixel,
   the change of each. */
static void LOD_FN(face_parts)(LOD_PARAM struct LOD_FN(face) const *face, LOD_T const g[3], LOD_T out[3])
{
	LOD_T nx = LOD_NEG(g[0]), ny = LOD_NEG(g[1]), nz = LOD_NEG(g[2]);
	out[0] = LOD_SEL(face->is_x, LOD_SEL(face->plus_x, nz, g[2]),
		LOD_SEL(face->is_y, g[0], LOD_SEL(face->plus_z, g[0], nx)));
	out[1] = LOD_SEL(face->is_x, ny, LOD_SEL(face->is_y, LOD_SEL(face->plus_y, g[2], nz), ny));
	out[2] = LOD_SEL(face->is_x, LOD_SEL(face->plus_x, g[0], nx),
		LOD_SEL(face->is_y, LOD_SEL(face->plus_y, g[1], ny), LOD_SEL(face->plus_z, g[2], nz)));
}

/* Choose the face, resolve the direction along its axes and return the reciprocal
   of the safe major component. Keep the products in the callers so the shader
   emits the face index before scaling the coordinates in cube_place. */
static inline __attribute__((always_inline)) LOD_T LOD_FN(cube_projection)(LOD_PARAM LOD_T const d[3],
	struct LOD_FN(face) *face, LOD_T parts[3])
{
	LOD_FN(face_of)(LOD_ARG d, face);
	LOD_FN(face_parts)(LOD_ARG face, d, parts);
	return LOD_OVER(face->safe);
}

/* a direction's face (0 to 5: +x, -x, +y, -y, +z, -z) and its place on
   it, 0 to 1 across and down; *valid: the direction has a size */
static void LOD_FN(cube_place)(LOD_PARAM LOD_T const d[3], LOD_T *index, LOD_T *u, LOD_T *v, LOD_B *valid)
{
	struct LOD_FN(face) face;
	LOD_T parts[3], over, one = LOD_CONST(1.0f), half = LOD_CONST(0.5f);
	over = LOD_FN(cube_projection)(LOD_ARG d, &face, parts);
	*index = LOD_SEL(face.is_x, LOD_SEL(face.plus_x, LOD_CONST(0.0f), one),
		LOD_SEL(face.is_y, LOD_SEL(face.plus_y, LOD_CONST(2.0f), LOD_CONST(3.0f)),
			LOD_SEL(face.plus_z, LOD_CONST(4.0f), LOD_CONST(5.0f))));
	*u = LOD_MUL(LOD_ADD(LOD_MUL(parts[0], over), one), half);
	*v = LOD_MUL(LOD_ADD(LOD_MUL(parts[1], over), one), half);
	*valid = face.valid;
}

/* Returns the larger of the two squared distances a cube map read moves
   in level 0 texels for one screen pixel in x or y.
   d[0] is the direction. d[1] and d[2] are its changes in x and y.
   On the chosen face, divide the component across or down by the
   component along the face's axis, using 1 for a zero denominator.
   Subtract the ratio times the change in the denominator from the
   change in the numerator. Divide by the denominator. Multiply by
   half the face's width or height to get the change in texels. */
static LOD_T LOD_FN(cube_rho)(LOD_PARAM LOD_T const d[3][3], LOD_T width, LOD_T height)
{
	struct LOD_FN(face) face;
	LOD_T parts[3], over, change[2][3], place_u, place_v, half_width, half_height, texels[2][2];
	int k;
	over = LOD_FN(cube_projection)(LOD_ARG d[0], &face, parts);
	place_u = LOD_MUL(parts[0], over);
	place_v = LOD_MUL(parts[1], over);
	half_width = LOD_MUL(width, LOD_CONST(0.5f));
	half_height = LOD_MUL(height, LOD_CONST(0.5f));
	for (k = 0; k < 2; k++)
	{
		LOD_FN(face_parts)(LOD_ARG &face, d[1 + k], change[k]);
		texels[k][0] = LOD_MUL(LOD_MUL(LOD_SUB(change[k][0], LOD_MUL(place_u, change[k][2])), over), half_width);
		texels[k][1] = LOD_MUL(LOD_MUL(LOD_SUB(change[k][1], LOD_MUL(place_v, change[k][2])), over), half_height);
	}
	return LOD_FN(rho)(LOD_ARG texels[0][0], texels[0][1], texels[1][0], texels[1][1]);
}

/* the eye's reflection about a vector (port_pixel_shade's mode 12: twice
   the vector times its product with the eye over its own length squared,
   less the eye), with its changes: n and e are the vector and the eye,
   each with its change across one pixel in x and in y; out the same
   three of the reflection. For zero length squared the result is -e. */
static void LOD_FN(reflection)(LOD_PARAM LOD_T const n[3][3], LOD_T const e[3][3], LOD_T out[3][3])
{
	LOD_T zero = LOD_CONST(0.0f), two = LOD_CONST(2.0f);
	LOD_T length_squared = LOD_FN(dot3)(LOD_ARG n[0], n[0]);
	LOD_T product = LOD_FN(dot3)(LOD_ARG n[0], e[0]);
	LOD_B has_length = LOD_GT(length_squared, zero);
	LOD_T over = LOD_OVER(LOD_SEL(has_length, length_squared, LOD_CONST(1.0f)));
	LOD_T along = LOD_SEL(has_length, LOD_MUL(LOD_MUL(two, product), over), zero);
	int k, c;
	for (c = 0; c < 3; c++)
		out[0][c] = LOD_SUB(LOD_MUL(n[0][c], along), e[0][c]);
	for (k = 1; k < 3; k++)
	{
		/* the change of twice the product over the squared length: twice the
		   product's change, less that quotient times the squared length's change,
		   over the squared length */
		LOD_T product_change = LOD_ADD(LOD_FN(dot3)(LOD_ARG n[k], e[0]), LOD_FN(dot3)(LOD_ARG n[0], e[k]));
		LOD_T length_squared_change = LOD_MUL(two, LOD_FN(dot3)(LOD_ARG n[0], n[k]));
		LOD_T along_change = LOD_SEL(has_length,
			LOD_MUL(LOD_SUB(LOD_MUL(two, product_change), LOD_MUL(along, length_squared_change)), over), zero);
		for (c = 0; c < 3; c++)
			out[k][c] = LOD_SUB(LOD_ADD(LOD_MUL(n[k][c], along), LOD_MUL(n[0][c], along_change)), e[k][c]);
	}
}

/* rho of a stage's read in a texture mode that works its place out at
   the pixel. point[stage][k][c]: each stage's four coordinates at the
   pixel (k 0) and their changes across one pixel in x and in y (k 1 and
   2), from the triangle's planes; vectors[stage]: the vector each
   dot-product stage made of the texel it read (held still across the
   pixel); width and height: the texture's size in texels (1 and 1 for a
   flat texture whose coordinates are in texels).
     mode 3: a cube map at the stage's own first three coordinates;
     mode 9: a flat texture at stage 1's and stage 2's dot products;
     mode 11: a cube map at the dot products of stages 1, 2 and 3;
     mode 12: a cube map at the eye's reflection about those three, the
              eye being the three stages' fourth coordinates. */
static LOD_T LOD_FN(lookup_rho)(LOD_PARAM DWORD stage, DWORD mode, LOD_T const point[PORT_TEXTURE_STAGES][3][4],
	LOD_T const vectors[PORT_TEXTURE_STAGES][3], LOD_T width, LOD_T height)
{
	LOD_T d[3][3], n[3][3], e[3][3];
	int k, c;
	switch (mode)
	{
	case 3:
		for (k = 0; k < 3; k++)
			for (c = 0; c < 3; c++)
				d[k][c] = point[stage][k][c];
		return LOD_FN(cube_rho)(LOD_ARG (LOD_T const (*)[3])d, width, height);
	case 9:
	{
		LOD_T u[3], v[3];
		for (k = 1; k < 3; k++)
		{
			u[k] = LOD_MUL(LOD_FN(dot3)(LOD_ARG point[1][k], vectors[1]), width);
			v[k] = LOD_MUL(LOD_FN(dot3)(LOD_ARG point[2][k], vectors[2]), height);
		}
		return LOD_FN(rho)(LOD_ARG u[1], v[1], u[2], v[2]);
	}
	case 11:
	case 12:
		for (k = 0; k < 3; k++)
			for (c = 0; c < 3; c++)
			{
				n[k][c] = LOD_FN(dot3)(LOD_ARG point[1 + c][k], vectors[1 + c]);
				e[k][c] = point[1 + c][k][3];
			}
		if (mode == 11)
			return LOD_FN(cube_rho)(LOD_ARG (LOD_T const (*)[3])n, width, height);
		LOD_FN(reflection)(LOD_ARG (LOD_T const (*)[3])n, (LOD_T const (*)[3])e, d);
		return LOD_FN(cube_rho)(LOD_ARG (LOD_T const (*)[3])d, width, height);
	default:
		return LOD_CONST(0.0f);
	}
}
