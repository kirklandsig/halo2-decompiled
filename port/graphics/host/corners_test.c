/* Check that own, shared and chip supply the same triangle corners for
   lighter shading. Run python3 port/graphics/host/corners_test.py on the
   software Vulkan driver. Start at main. HALO2_PORT_VULKAN_CORNERS selects
   the initial mode on a fresh device for each run.

   With no arguments, capture the shader outputs for all input layouts.
   In chip mode also compare the finished corners with the processor's.
   With a second mode (0 own, 1 shared, 2 chip) and d32 or d24, draw twice
   and check for equal depth in the chosen format.
   With "ring", wrap the corner number buffer in one draw that spans
   several storage ranges. */
#include "../graphics_vulkan.c"
#include "../graphics_shader_internal.h"
#define TEST_NAME "corners"
#include "host_test.h"

/* Let the backend choose its fallback depth format for the second
   equality run. The real driver still checks support for that format. */
static __typeof__(vkGetPhysicalDeviceImageFormatProperties) image_properties;
static VkResult PORT_VKAPI without_float_depth(VkPhysicalDevice device, uint32_t format, uint32_t type,
	uint32_t tiling, VkFlags usage, VkFlags flags, VkImageFormatProperties *most)
{
	if (format == VK_FORMAT_D32_SFLOAT_S8_UINT)
		return -11;   /* VK_ERROR_FORMAT_NOT_SUPPORTED */
	return image_properties(device, format, type, tiling, usage, flags, most);
}

/* Only the capture test needs vertexPipelineStoresAndAtomics. */
static __typeof__(vkCreateDevice) open_device;
static VkResult PORT_VKAPI open_capture(VkPhysicalDevice physical, VkDeviceCreateInfo const *info,
	void const *allocator, VkDevice *out)
{
	enum { VERTEX_STORES = 25 };
	port_vk_physical_device_features has, wanted = *(port_vk_physical_device_features const *)info->pEnabledFeatures;
	VkDeviceCreateInfo copy = *info;
	vkGetPhysicalDeviceFeatures(physical, &has);
	if (!has.words[VERTEX_STORES])
		return -8;   /* VK_ERROR_FEATURE_NOT_PRESENT */
	wanted.words[VERTEX_STORES] = 1;
	copy.pEnabledFeatures = &wanted;
	return open_device(physical, &copy, allocator, out);
}

/* In the test vertex modules allow writes into the unused second half
   of binding 5. Use VertexIndex to capture each declared output vector.
   All other shaders are untouched. */
enum { VECTORS = PORT_PIXEL_CORNER_FLOATS / 4, CAPTURE_BYTE = PORT_VULKAN_VERTEX_BYTES / 2 };
static int capturing, wrong_reader;
static uint32_t storage, pointer_type, invocation, outputs[VECTORS];

uint32_t __real_port_declare_corners(struct port_spirv *, uint32_t, uint32_t, uint32_t *);
uint32_t __wrap_port_declare_corners(struct port_spirv *s, uint32_t type, uint32_t stride, uint32_t *pointer)
{
	size_t i = s->notes.count;
	uint32_t buffer = __real_port_declare_corners(s, type, stride, pointer);
	if (!capturing)
		return buffer;
	storage = buffer;
	pointer_type = *pointer;
	for (; i < s->notes.count; i += s->notes.words[i] >> 16)
	{
		uint32_t *op = s->notes.words + i;
		if ((op[0] & 65535) == OP_MEMBER_DECORATE && op[3] == DECORATION_NON_WRITABLE)
		{
			size_t n = op[0] >> 16;
			s->notes.count -= n;
			memmove(op, op + n, (s->notes.count - i) * sizeof(*op));
			return buffer;
		}
	}
	abort();
}

void __real_port_spirv_head(struct port_spirv *, uint32_t, uint32_t, uint32_t const *, int);
void __wrap_port_spirv_head(struct port_spirv *s, uint32_t model, uint32_t function, uint32_t const *ids, int n)
{
	uint32_t extended[VECTORS + 2];
	if (capturing && model == SHADER_VERTEX)
	{
		/* Put each output at its declared location, leaving holes for
		   the ones omitted. The last interface ID is the number input. */
		memset(outputs, 0, sizeof(outputs));
		outputs[0] = ids[0];
		for (size_t at = 0; at < s->notes.count; at += s->notes.words[at] >> 16)
		{
			uint32_t const *op = s->notes.words + at;
			if ((op[0] & 65535) == OP_DECORATE && op[2] == DECORATION_LOCATION && op[1] != ids[n - 1])
			{
				if (op[3] >= VECTORS - 1)
					abort();
				outputs[1 + op[3]] = op[1];
			}
		}
		memcpy(extended, ids, n * sizeof(*ids));
		if (port_vk_corner_mode == PORT_VK_CHIP)
			extended[n++] = invocation = port_vertex_index(s);
		else
			invocation = ids[n - 1];
		ids = extended;
	}
	__real_port_spirv_head(s, model, function, ids, n);
}

uint32_t *__real_port_shader_end(struct port_spirv *, size_t *);
uint32_t *__wrap_port_shader_end(struct port_spirv *s, size_t *count)
{
	if (invocation)
	{
		/* Plant a read of position instead of the first payload vector. */
		if (wrong_reader)
			for (size_t at = 0; at < s->code.count; at += s->code.words[at] >> 16)
			{
				uint32_t *op = s->code.words + at;
				if ((op[0] & 65535) == OP_IADD && op[4] == port_const_int(s, 1))
					op[4] = port_const_int(s, 0);
			}
		uint32_t first = port_binary_int(s, OP_IMUL, port_load(s, s->t_int, invocation), port_const_int(s, VECTORS));
		for (int i = 0; i < VECTORS; i++)
		{
			if (!outputs[i])
				continue;
			uint32_t at = port_new_id(s);
			PORT_OP(s, &s->code, OP_ACCESS, pointer_type, at, storage, port_const_int(s, 0),
				port_binary_int(s, OP_IADD, first, port_const_int(s, CAPTURE_BYTE / 16 + i)));
			PORT_OP(s, &s->code, OP_STORE, at, port_load(s, s->t_vec4, outputs[i]));
		}
		invocation = 0;
	}
	return __real_port_shader_end(s, count);
}

enum { SIDE = PORT_LAYER_SIDE, SAMPLES = SIDE * SIDE, TRIANGLES = 2048, VERTICES = 1027 };
static struct port_target color, depth;
static struct port_vertex_out vertices[VERTICES];
static unsigned places[TRIANGLES][3];
static float expected[2 * TRIANGLES * PORT_VULKAN_LIGHT_FLOATS];

static struct port_pixel_state surface(void)
{
	struct port_pixel_state p = { 0 };
	p.on = p.writes_depth = 1;
	p.depth = D3DZB_USEW;
	p.depth_function = D3DCMP_LESSEQUAL;
	p.depth_far = (float)PORT_DEPTH_MAX;
	p.depth_near_test = 1;
	p.depth_bits = depth.bits;
	p.depth_physical = depth.physical;
	p.depth_pitch = depth.pitch;
	p.depth_width = depth.width;
	p.depth_height = depth.height;
	return p;
}

static int clear_surface(void)
{
	return port_vulkan_clear(&color, 0, 0, SIDE, SIDE, 0) &&
		port_vulkan_clear_depth(&depth, 0, 0, SIDE, SIDE, PORT_VK_CLEAR_DEPTH | PORT_VK_CLEAR_STENCIL, 0xffffffffu);
}

static float fraction(void)
{
	return (test_next() & 65535) / 65536.0f;
}

static void make_triangles(void)
{
	/* Nonpositive w forces a multiplier of 1. Small positive values test
	   the near limit of 1, and three equal values also force a multiplier
	   of 1. The last groups straddle the largest depth word (16777215)
	   and go far beyond it to test clipping and the farthest depth.
	   The first 15 triangles each start one vertex farther along this list. */
	static float const awkward[] = { -1, -0.0f, 0, 1.0f / 65536, 0.75f, 1, 2, 2, 2,
		16777214, 16777215, 16777216, 2e8f, 1e12f, 2e12f };
	enum { AWKWARD_COUNT = sizeof(awkward) / sizeof(*awkward) };
	for (unsigned i = 0; i < VERTICES; i++)
	{
		struct port_vertex_out *v = &vertices[i];
		v->x = fraction() * 256 - 128;
		v->y = fraction() * 256 - 128;
		v->w = i < AWKWARD_COUNT ? awkward[i] : 1 + fraction() * 15000000;
		v->z = fraction() * PORT_DEPTH_MAX;
		for (int k = 0; k < 4; k++)
		{
			v->color[k] = fraction();
			v->specular[k] = fraction();
			for (int j = 0; j < 4; j++)
				v->texture[j][k] = fraction() * 64 - 32;
		}
		v->fog = fraction();
	}
	for (unsigned i = 0; i < TRIANGLES; i++)
		for (unsigned j = 0; j < 3; j++)
			places[i][j] = i < AWKWARD_COUNT ? i + j : test_next() % VERTICES;
}

/* Name each optional input independently, keeping the stage numbers even
   when there are holes. No images are needed for the coordinates mode. */
static void select_inputs(struct port_pixel_state *p, unsigned mask)
{
	p->program = 1;
	p->fog = 1;
	p->definition.PSFinalCombinerInputsABCD = (mask & 1 ? 4 : 0) | (mask & 2 ? 5 << 8 : 0);
	p->definition.PSFinalCombinerInputsEFG = mask & 64 ? 0x1300 : 0;
	for (unsigned i = 0; i < 4; i++)
		p->texture_modes[i] = mask & (4u << i) ? PORT_MODE_COORDINATES : 0;
}

static int read_outputs(void)
{
	enum { VERTEX_STAGE = 8 };
	port_vk_close_pass();
	port_vk_memory_barrier(VERTEX_STAGE, VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_HOST_BIT, VK_ACCESS_HOST_READ_BIT);
	return port_vk_flush(PORT_DRAIN_SYNC);
}

enum { GOOD, WRITER, READER, SIZE, PLACE };

/* Read three distinct vertices back in the original eight locations.
   Return the fault found, or -1 for a failure to draw or read back. */
static int check_layout(unsigned mask, int plant)
{
	static unsigned const order[][3] = { { 0, 1, 2 } };
	struct port_pixel_state p = { .on = 1 };
	float *got = port_vk_vertex_floats + CAPTURE_BYTE / sizeof(float);
	unsigned vectors = 1;
	select_inputs(&p, mask);
	for (int i = 0; i < 7; i++)
		vectors += (mask >> i) & 1;
	if (!clear_surface())
		return -1;
	memset(got, 0, 3 * VECTORS * 16);
	wrong_reader = plant == READER;
	/* A different key forces compilation for the planted reader. */
	p.alpha_test = wrong_reader;
	p.alpha_function = D3DCMP_GREATER;
	if (!port_vulkan_pixel_draw_places(&color, vertices, 3, order, 1, 0, 0, SIDE, SIDE, 0xffffff, &p))
		return -1;
	wrong_reader = 0;
	if (plant == WRITER)
		port_vk_vertex_floats[4] = -1;
	if (plant == PLACE)
		port_vk_vertex_floats[0] += 1;
	if (plant == SIZE)
		port_vk_vertex_used += 16;
	size_t const bytes = port_vk_vertex_used;
	if (!read_outputs())
		return -1;
	if (bytes != 3 * vectors * 16)
		return SIZE;
	/* the finished places, as the processor alone makes them */
	struct port_shader_key key;
	struct port_vk_corners from;
	float finished[PORT_VULKAN_LIGHT_FLOATS];
	port_shader_key_of(&p, &key);
	struct port_vk_light_writer const writer = port_vk_light_writer(&key);
	port_vk_corners_of_places(vertices, order[0], &from);
	port_vk_record_light(&p, &from, &writer, finished, finished);
	for (int i = 0; i < 3; i++)
	{
		if (memcmp(got + 4 * i * VECTORS, finished + i * writer.step, 16))
			return PLACE;
		struct port_vertex_out const *v = &vertices[i];
		float const fog[4] = { v->fog };
		float const *fields[] = { v->color, v->specular, v->texture[0], v->texture[1], v->texture[2], v->texture[3], fog };
		float const zero[4] = { 0 };
		for (int k = 0; k < 7; k++)
		{
			float const *value = got + 4 * (i * VECTORS + k + 1);
			if (memcmp(value, mask & (1u << k) ? fields[k] : zero, 16))
				return value[0] == -1 ? WRITER : READER;
		}
	}
	return GOOD;
}

static void layouts(void)
{
	int good = 1;
	for (int i = 0; i < 3; i++)
		vertices[i].w = 2 + i;
	for (unsigned mask = 0; mask < 128; mask++)
		if (check_layout(mask, GOOD) != GOOD)
		{
			printf("wrong corner layout for mask %u\n", mask);
			good = 0;
			break;
		}
	test_check("all 128 input sets reach their shader locations and use exactly their room", good);
	test_check("a wrong value in the writer is detected", check_layout(1, WRITER) == WRITER);
	test_check("a wrong place in the writer is detected", check_layout(0, PLACE) == PLACE);
	test_check("a wrong offset in the shader is detected", check_layout(1, READER) == READER);
	test_check("an extra vector reserved in the ring is detected", check_layout(1, SIZE) == SIZE);
}

/* Draw the triangles and compare the shader's corners with the processor's
   bit for bit, including the spare values beside fog. Return 1 if all agree.
   With plant set, flip one w flag and return 1 only if the first difference
   is at that corner. */
static int capture(struct port_pixel_state *pixel, int plant)
{
	enum { PLANTED_CORNER = 3 * 4 };
	struct port_shader_key key;
	select_inputs(pixel, 127);
	port_shader_key_of(pixel, &key);
	struct port_vk_light_writer const writer = port_vk_light_writer(&key);
	unsigned made = 0;
	float *got = port_vk_vertex_floats + CAPTURE_BYTE / sizeof(float);
	for (unsigned t = 0; t < TRIANGLES; t++)
	{
		struct port_vk_corners from;
		float plain[PORT_VULKAN_LIGHT_FLOATS], *at = expected + made * PORT_VULKAN_LIGHT_FLOATS;
		port_vk_corners_of_places(vertices, places[t], &from);
		if (port_vk_record_light(pixel, &from, &writer, plain, plain) == PORT_VK_CROSSES)
			made += port_vk_light_cut(plain, pixel->depth_far, writer.step, at);
		else
		{
			memcpy(at, plain, sizeof(plain));
			made++;
		}
	}
	if (!clear_surface() || !port_vulkan_pixel_draw_places(&color, vertices, VERTICES, places, TRIANGLES,
		0, 0, SIDE, SIDE, 0xffffff, pixel) || port_vk_number_count != 3 * made || port_vk_vertex_used > CAPTURE_BYTE)
		return 0;
	if (plant)
	{
		uint32_t *numbers = (uint32_t *)((BYTE *)port_vk_vertex_floats + port_vk_numbers_at(0));
		numbers[PLANTED_CORNER] ^= PORT_VK_CORNER_USE_W;
	}
	if (!read_outputs())
		return 0;
	for (unsigned i = 0; i < made * PORT_VULKAN_LIGHT_FLOATS; i++)
		if (memcmp(got + i, expected + i, sizeof(float)))
		{
			printf("corner %u word %u: %a expected %a\n", i / PORT_PIXEL_CORNER_FLOATS, i % PORT_PIXEL_CORNER_FLOATS,
				got[i], expected[i]);
			return plant && i / PORT_PIXEL_CORNER_FLOATS == PLANTED_CORNER;
		}
	printf("%u corners, %u words identical\n", 3 * made, made * PORT_VULKAN_LIGHT_FLOATS);
	return !plant;
}

static void captures(void)
{
	struct port_pixel_state p = surface();
	test_check("a planted wrong w flag is found at its corner", capture(&p, 1));
	test_check("w and far cuts", capture(&p, 0));
	p.depth_offset = 1;
	p.depth_offset_units = -200;
	p.depth_far = 3e38f;
	test_check("offset w and the farthest word", capture(&p, 0));
	p.depth_far = 9000000;
	test_check("offset w and cuts producing one or two triangles", capture(&p, 0));
	p.depth = PORT_VK_DEPTH_Z;
	test_check("finished window depths", capture(&p, 0));
	p.depth = 0;
	test_check("without a depth test", capture(&p, 0));
}

/* Draw a red square in the first mode, then draw it in green in the
   second mode with an equal depth test. Return 1 if every sample has
   both colors. Only this test switches modes within a render pass.
   The programs have distinct pipeline keys. */
static int equal_pass(int second)
{
	enum { A_SPECULAR = 5 << 24, D_VERTEX_COLOR = 4, G_VERTEX_ALPHA = 0x1400 };
	static struct port_vertex_out const v[] = {
		{ .w = 13000000, .color = {1,1,1,1} }, { .x = SIDE, .w = 4200000, .color = {1,1,1,1} },
		{ .x = SIDE, .y = SIDE, .w = 120000, .color = {1,1,1,1} }, { .y = SIDE, .w = 7000000, .color = {1,1,1,1} }
	};
	static unsigned const order[][3] = { {0,1,2}, {0,2,3} };
	struct port_pixel_state p = surface();
	if (!clear_surface() || !port_vulkan_pixel_draw_places(&color, v, 4, order, 2, 0, 0, SIDE, SIDE, 0xff0000, &p))
		return 0;
	port_vk_held_give();
	port_vk_state_forget();
	port_vk_corner_mode = second;
	p.writes_depth = 0;
	p.program = p.alpha_test = 1;
	/* Change the stride as well as the shader. B and C are both zero. */
	p.definition.PSFinalCombinerInputsABCD = A_SPECULAR | D_VERTEX_COLOR;
	p.definition.PSFinalCombinerInputsEFG = G_VERTEX_ALPHA;
	p.alpha_function = D3DCMP_GREATER;
	p.alpha_reference = 16;
	p.depth_function = D3DCMP_EQUAL;
	if (!port_vulkan_pixel_draw_places(&color, v, 4, order, 2, 0, 0, SIDE, SIDE, 0xff00, &p) ||
		!port_vulkan_read(&color, color.bits))
		return 0;
	for (int i = 0; i < SAMPLES; i++)
		if ((((DWORD *)color.bits)[i] & 0xffff00) != 0xffff00)
			return 0;
	return 1;
}

/* Check that one draw can wrap the corner number buffer and span several
   storage ranges. Return 1 for at least four submissions and the expected
   color at every pixel. With only 256 corners per descriptor, alternating
   colors expose a stale binding or a wrong starting index after a wrap. */
static int ring(void)
{
	struct port_pixel_state p = { .on = 1 };
	unsigned long long const before = port_vk_submitted;
	if (port_vk_corner_range != 8192 || !port_vk_parts || !clear_surface())
		return 0;
	for (int i = 0; i < 256; i++)
	{
		for (int k = 0; k < 4; k++)
		{
			struct port_vertex_out *v = &vertices[4 * i + k];
			v->x = 4 * (i % 16 + (k == 1 || k == 2));
			v->y = 4 * (i / 16 + (k >= 2));
			v->w = 1 + k;
			v->color[i % 2] = v->color[3] = 1;
		}
		for (int k = 0; k < 2; k++)
		{
			unsigned *at = places[2 * i + k];
			at[0] = 4 * i;
			at[1] = 4 * i + k + 1;
			at[2] = 4 * i + k + 2;
		}
	}
	port_vk_number_count = PORT_VULKAN_NUMBER_BYTES / sizeof(uint32_t) - 6;
	if (!port_vulkan_pixel_draw_places(&color, vertices, 1024, places, 512, 0, 0, SIDE, SIDE, 0xffffff, &p) ||
		port_vk_submitted - before < 4 || !port_vulkan_read(&color, color.bits))
		return 0;
	for (int i = 0; i < SAMPLES; i++)
		if ((((DWORD *)color.bits)[i] & 0xffffff) != ((i / 4) % 2 ? 0xff00 : 0xff0000))
			return 0;
	return 1;
}

int main(int argc, char **argv)
{
	int const record = argc == 1;
	int const fixed = argc == 3 && !strcmp(argv[2], "d24");
	BYTE *bits = port_video_alloc(2 * SAMPLES * 4, PORT_VIDEO_PAGE);
	if (!bits || !port_vulkan_load())
		return 1;
	color = (struct port_target){ port_video_physical(bits), bits, SIDE, SIDE, SIDE * 4, PORT_VK_LINEAR_ARGB8888, 0, 0 };
	bits += SAMPLES * 4;
	depth = (struct port_target){ port_video_physical(bits), bits, SIDE, SIDE, SIDE * 4, PORT_DEPTH_FORMAT, 1, 0 };
	if (record)
	{
		open_device = vkCreateDevice;
		vkCreateDevice = open_capture;
	}
	if (fixed)
	{
		image_properties = vkGetPhysicalDeviceImageFormatProperties;
		if (!image_properties)
			return 1;
		vkGetPhysicalDeviceImageFormatProperties = without_float_depth;
	}
	if (!port_vulkan_on() || !port_vk_light || (argc == 3 && port_vk_depth_float == fixed))
		return 1;
	int const first = port_vk_corner_mode;
	int const turn = !record && !strcmp(argv[1], "ring");
	int const second = record || turn ? first : atoi(argv[1]);
	if (second == PORT_VK_SHARED)
		port_vk_corner_mode = PORT_VK_SHARED;  /* include index usage in the buffer */
	if (!port_vk_drawing_ready())
		return 1;
	port_vk_corner_mode = first;
	capturing = record;
	if (!port_vk_pixel_start())
		return 1;
	if (record)
	{
		make_triangles();
		if (first == PORT_VK_CHIP)
			captures();
		layouts();
	}
	else if (turn)
		test_check("full number ring and a draw larger than the storage range", ring());
	else
		test_check("all 4096 samples drawn again with EQUAL", equal_pass(second));
	port_vulkan_end();
	port_video_free(color.bits);
	return test_done();
}
