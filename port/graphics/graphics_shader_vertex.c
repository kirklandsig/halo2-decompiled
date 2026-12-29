/* port/graphics/graphics_shader_vertex.c builds the vertex shader shared by all exact shapes.
   It reads a corner and its triangle's record from the corners' buffer (graphics_shader.h).
   Row 0 gives the position. Normally rows 1 to 23 supply fragment inputs 0 to 22,
   one vector of four floats each (see PORT_CORNER_VECTORS in graphics_shader_internal.h).
   If the device cannot pass all the vectors, the shader passes the record's first
   vector index in place of the rows shared by all three corners. The fragment
   shader reads those rows from the buffer itself. */

#define _GNU_SOURCE

#include "graphics_shader_internal.h"

/* Return row r's offset in floats from the start of the triangle record for flat rows,
   or from the start of the corner otherwise.
   Rows 0 to 6 are the position, the two colors and the four stages' coordinates. Row 7 has the levels
   of detail, 8 and 9 the depth or 1/w plane and the numbers after it, 10 the fog factor and the numbers
   after it, 11 to 22 the coordinates' planes and 23 the z plane (see PORT_CORNER_VECTORS). */
int port_corner_row(int r)
{
	if (r <= 6)
		return 4 * r;
	if (r == 10)
		return PORT_PIXEL_CORNER_FOG;
	return r <= 9 ? PORT_PIXEL_RECORD_LODS + 4 * (r - 7) : PORT_PIXEL_RECORD_LOD_PLANES + 4 * (r - 11);
}

/* the rows read one part of the record after another, each of whole vectors */
typedef char port_check_corner_rows[PORT_PIXEL_RECORD_PLANE == 4 && PORT_PIXEL_RECORD_LOD_PLANES == 12 &&
	PORT_PIXEL_RECORD_Z_PLANE == PORT_PIXEL_RECORD_LOD_PLANES + 48 && PORT_PIXEL_CORNER_FOG == 28 &&
	PORT_PIXEL_CORNER_X == 30 && PORT_PIXEL_CORNER_Y == 31 ? 1 : -1];
typedef char port_check_record_vectors[PORT_PIXEL_RECORD % 4 == 0 && PORT_PIXEL_RECORD_LODS % 4 == 0 &&
	PORT_PIXEL_RECORD_LOD_PLANES % 4 == 0 && PORT_PIXEL_TRIANGLE_FLOATS % 4 == 0 ? 1 : -1];

/* This is 1 when the device cannot pass all the rows. The vertex shader then passes the seven
   interpolated rows and one integer to the fragment shader. The integer indexes the record's first
   vector in the corners' buffer, so the fragment shader can fetch the flat rows itself.
   port_vulkan_pick sets it when the device's limit for vertex outputs or for fragment inputs
   is below 96 components, including the four for position. */
int port_shader_few_outputs;

void port_shader_set_few_outputs(int few)
{
	port_shader_few_outputs = few;
}

/* Declare the vertex outputs and return the number of IDs written to interface.
   outputs holds each ID at its row number. interface lists the declared IDs without gaps.
   With port_shader_few_outputs, leave zero in outputs for each omitted flat row and put the ID
   of the replacement integer output in *record_vector. That integer gives the index
   of the record's first vector. Otherwise *record_vector is zero. */
static uint32_t port_vertex_outputs(struct port_spirv *s, uint32_t outputs[PORT_CORNER_VECTORS], uint32_t interface[],
	uint32_t *record_vector)
{
	uint32_t i, n = 0, p_out_int;
	*record_vector = 0;
	for (i = 0; i < PORT_CORNER_VECTORS; i++)
	{
		outputs[i] = 0;
		if (port_shader_few_outputs && PORT_FLAT_ROW(i))
			continue;
		outputs[i] = port_declare(s, s->p_out_vec4, STORAGE_OUTPUT);
		interface[n++] = outputs[i];
		if (i == 0)
		{
			/* A later pass may use another fragment shader and still needs the same coverage. */
			PORT_OP(s, &s->notes, OP_DECORATE, outputs[i], DECORATION_BUILT_IN, BUILT_IN_POSITION);
			PORT_OP(s, &s->notes, OP_DECORATE, outputs[i], DECORATION_INVARIANT);
		}
		else
			PORT_OP(s, &s->notes, OP_DECORATE, outputs[i], DECORATION_LOCATION, i - 1);
		if (PORT_FLAT_ROW(i))
			PORT_OP(s, &s->notes, OP_DECORATE, outputs[i], DECORATION_FLAT);
	}
	if (!port_shader_few_outputs)
		return n;
	p_out_int = port_new_id(s);
	PORT_OP(s, &s->globals, OP_POINTER, p_out_int, STORAGE_OUTPUT, s->t_int);
	*record_vector = port_declare(s, p_out_int, STORAGE_OUTPUT);
	PORT_OP(s, &s->notes, OP_DECORATE, *record_vector, DECORATION_LOCATION, PORT_FEW_LOCATION);
	PORT_OP(s, &s->notes, OP_DECORATE, *record_vector, DECORATION_FLAT);
	interface[n++] = *record_vector;
	return n;
}

/* Declare the VertexIndex input and return its variable ID.
   The value loaded from it includes the draw's first vertex, so it indexes
   the corners' buffer directly. */
uint32_t port_vertex_index(struct port_spirv *s)
{
	uint32_t const p_in_int = port_new_id(s);
	uint32_t vertex_index;
	PORT_OP(s, &s->globals, OP_POINTER, p_in_int, STORAGE_INPUT, s->t_int);
	vertex_index = port_declare(s, p_in_int, STORAGE_INPUT);
	PORT_OP(s, &s->notes, OP_DECORATE, vertex_index, DECORATION_BUILT_IN, BUILT_IN_VERTEX_INDEX);
	return vertex_index;
}

/* Declare the read-only corners buffer at binding 5 and return its ID and element pointer type.
   The exact vertex shader addresses individual floats. The other readers address four floats at a time. */
uint32_t port_declare_corners(struct port_spirv *s, uint32_t type, uint32_t stride, uint32_t *pointer)
{
	uint32_t const t_elements = port_new_id(s), t_block = port_new_id(s), p_block = port_new_id(s);
	uint32_t corners;
	*pointer = port_new_id(s);
	PORT_OP(s, &s->globals, OP_RUNTIME_ARRAY, t_elements, type);
	PORT_OP(s, &s->notes, OP_DECORATE, t_elements, DECORATION_ARRAY_STRIDE, stride);
	PORT_OP(s, &s->globals, OP_STRUCT, t_block, t_elements);
	PORT_OP(s, &s->notes, OP_DECORATE, t_block, DECORATION_BUFFER_BLOCK);
	PORT_OP(s, &s->notes, OP_MEMBER_DECORATE, t_block, 0, DECORATION_OFFSET, 0);
	PORT_OP(s, &s->notes, OP_MEMBER_DECORATE, t_block, 0, DECORATION_NON_WRITABLE);
	PORT_OP(s, &s->globals, OP_POINTER, p_block, STORAGE_UNIFORM, t_block);
	PORT_OP(s, &s->globals, OP_POINTER, *pointer, STORAGE_UNIFORM, type);
	corners = port_declare(s, p_block, STORAGE_UNIFORM);
	PORT_OP(s, &s->notes, OP_DECORATE, corners, DECORATION_SET, 0);
	PORT_OP(s, &s->notes, OP_DECORATE, corners, DECORATION_BINDING, 5);
	return corners;
}

uint32_t *port_shader_vertex(size_t *count)
{
	struct port_spirv s;
	uint32_t outputs[PORT_CORNER_VECTORS], interface[PORT_CORNER_VECTORS + 2], record_vector, n, i;
	uint32_t vertex_index, corners, p_float, function;
	uint32_t index, triangle, which, start, corner, record;
	port_spirv_start(&s);
	n = port_vertex_outputs(&s, outputs, interface, &record_vector);
	vertex_index = port_vertex_index(&s);
	interface[n++] = vertex_index;
	corners = port_declare_corners(&s, s.t_float, 4, &p_float);
	function = port_new_id(&s);
	port_spirv_head(&s, SHADER_VERTEX, function, interface, (int)n);
	port_shader_begin(&s, function);
	/* which triangle and which of its corners this is, and where the corner and the record start */
	index = port_load(&s, s.t_int, vertex_index);
	triangle = port_binary_int(&s, OP_SDIV, index, port_const_int(&s, 3));
	which = port_binary_int(&s, OP_ISUB, index,
		port_binary_int(&s, OP_IMUL, triangle, port_const_int(&s, 3)));
	start = port_binary_int(&s, OP_IMUL, triangle, port_const_bits(&s, PORT_PIXEL_TRIANGLE_FLOATS));
	corner = port_binary_int(&s, OP_IADD, start,
		port_binary_int(&s, OP_IMUL, which, port_const_int(&s, PORT_PIXEL_CORNER_FLOATS)));
	record = port_binary_int(&s, OP_IADD, start, port_const_bits(&s, PORT_PIXEL_RECORD));

	/* The fragment shader addresses the buffer in vectors of four floats. */
	if (record_vector)
		PORT_OP(&s, &s.code, OP_STORE, record_vector,
			port_binary_int(&s, OP_SDIV, record, port_const_int(&s, 4)));
	for (i = 0; i < PORT_CORNER_VECTORS; i++)
	{
		int at = port_corner_row((int)i), c;
		uint32_t part[4], vector;
		if (!outputs[i])
			continue;
		vector = port_new_id(&s);
		for (c = 0; c < 4; c++)
		{
			uint32_t pointer = port_new_id(&s);
			PORT_OP(&s, &s.code, OP_ACCESS, p_float, pointer, corners, port_const_int(&s, 0),
				port_binary_int(&s, OP_IADD, PORT_FLAT_ROW(i) ? record : corner, port_const_int(&s, at + c)));
			part[c] = port_load(&s, s.t_float, pointer);
		}
		PORT_OP(&s, &s.code, OP_CONSTRUCT, s.t_vec4, vector, part[0], part[1], part[2], part[3]);
		PORT_OP(&s, &s.code, OP_STORE, outputs[i], vector);
	}
	return port_shader_end(&s, count);
}
