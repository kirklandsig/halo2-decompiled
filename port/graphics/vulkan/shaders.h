/* port/graphics/vulkan/shaders.h: Builds a key for each pixel shader shape and keeps one shader per key.
   Start at port_vk_key_of for the draw's state and port_vk_fixed_of for each texture stage.
   port_vk_shader_of finds or creates the table entry for a key. port_vk_shader_module makes
   its fragment shader only when a draw needs to build its own pipeline.
   On first use, port_vk_pixel_start makes the layouts and, on the exact path, the vertex shader.
   Part of graphics_vulkan.c. */

#include "../graphics_shader_internal.h"  /* PORT_LOD_ fields shared with the fragment shader */

/* ---- the pixel stage's shaders (graphics_shader_*.c) ----

   Each shape of pixel stage the game draws with (struct port_shader_key)
   has an entry that its pipelines share. It holds a fragment shader once a
   draw has made a pipeline itself. Exact shapes share one vertex shader.
   Lighter ones get theirs with the pipeline. All share a layout of the textures (bindings 0 to
   3), the uniform buffer (binding 4) and the corners' buffer (binding 5).
   A draw of the pixel stage is made with these (port_vulkan_pixel_draw). */

/* As many shapes as pipelines are kept at most, each of which may have one of
   its own; a map draws with 200 to 300. A shape goes with its last pipeline,
   and one past the room is left to the software path until a place is free */
#define PORT_VULKAN_SHADERS 4096
struct port_vulkan_shader
{
	struct port_shader_key key;
	VkShaderModule module;               /* none until a draw has to make a pipeline itself (port_vk_shader_module) */
	int pipelines;                       /* pipelines holding it, including those using an open shape; given back with the last */
	int gone;                            /* given back: the entry is free, its number kept */
};
static struct port_vulkan_shader *port_vk_shaders;
static int port_vk_shader_count;
static int port_vk_shaders_gone;         /* the free entries among them */
/* The tables of shapes and of pipelines are searched when a draw cannot use the last pipeline again. The list of shapes
   made ahead (shapes_ahead.h) is searched when a draw's own pipeline is not made yet. A search compares a whole key
   (memcmp) only where the hashes agree (port_vk_key_hash). The two tables keep their hashes in arrays of their own.
   No two entries hold the same key.
   A search first looks at the place where it last found a key with the same low bits of the hash (PORT_VK_HINTS).
   Entries move and go, so it checks that place like any other. It goes through the whole table only for a key that is
   new, whose entry has moved, or whose hint another key has taken (port_vk_find).
   port_vulkan_lookup_counts counts searches of the two tables only. It reports lookups, hash comparisons that
   differ and hash comparisons that match. A free shader slot can match the hash without a key comparison. */
#define PORT_VK_HINTS 4096
static uint32_t port_vk_shader_hashes[PORT_VULKAN_SHADERS];
static unsigned long long port_vk_lookups[3];

/* Returns a key's hash. It is FNV-1a with a 32-bit word at each step in place of a byte, and
   a shift mixed in after each (the keys are words) */
static uint32_t port_vk_key_hash(void const *key, size_t size)
{
	unsigned char const *bytes = (unsigned char const *)key;
	uint32_t hash = 2166136261u, word;
	size_t i;
	for (i = 0; i + 4 <= size; i += 4)
	{
		memcpy(&word, bytes + i, 4);
		hash = (hash ^ word) * 16777619u;
		hash ^= hash >> 13;
	}
	for (; i < size; i++)
		hash = (hash ^ bytes[i]) * 16777619u;
	return hash;
}

/* Returns whether an entry of the two tables has the hash that is looked for, and counts the look. */
PORT_VK_INLINE int port_vk_same_hash(uint32_t entry, uint32_t wanted)
{
	port_vk_lookups[entry == wanted ? 2 : 1]++;
	return entry == wanted;
}

/* Returns the place of a key among a table's first count entries, or -1 if it is not there. hash is the key's
   (port_vk_key_hash), hints the table's own PORT_VK_HINTS places. matches compares the key with the entry at one place. */
PORT_VK_INLINE int port_vk_find(int (*matches)(int place, void const *key, uint32_t hash), void const *key, uint32_t hash,
	unsigned short *hints, int count)
{
	unsigned short *const hint = &hints[hash % PORT_VK_HINTS];
	int i;
	if (*hint < count && matches(*hint, key, hash))
		return *hint;
	for (i = 0; i < count; i++)
		if (matches(i, key, hash))
		{
			*hint = (unsigned short)i;
			return i;
		}
	return -1;
}

/* new shape entries and requests that find the table full */
static unsigned long port_vk_shaders_drawn, port_vk_shaders_over;
/* the modules made for a draw's own pipeline, and failures to generate or create them */
static unsigned long port_vk_shaders_written, port_vk_shaders_refused;
/* of the new shape entries, those that blend the pixel with the target's themselves */
static unsigned long port_vk_shaders_blending;
static unsigned long port_vk_shaders_depth_reading;   /* those with the early depth test */
static VkShaderModule port_vk_pixel_vertex;
static VkDescriptorSetLayout port_vk_pixel_set_layout;
static VkPipelineLayout port_vk_pixel_layout;
static int port_vk_pixel_ready;          /* 0 not tried yet, 1 ready, -1 failed */

/* Makes the table of shapes, layouts and, for exact shading, the vertex shader.
   Returns 1 when ready. After a failure, calls on this device return 0 at once. */
static int port_vk_pixel_start(void)
{
	VkDescriptorSetLayoutBinding bindings[PORT_TEXTURE_STAGES + 4];
	VkDescriptorSetLayoutCreateInfo set_info;
	VkPipelineLayoutCreateInfo layout_info;
	/* (the target's and the depth buffer's places, on a card whose shaders read them) */
	uint32_t const places = PORT_TEXTURE_STAGES + 2 + (uint32_t)(port_vk_blend_reads != 0) + (uint32_t)(port_vk_depth_reads != 0);
	uint32_t *words, i;
	size_t count = 0;
	if (port_vk_pixel_ready)
		return port_vk_pixel_ready > 0;
	port_vk_pixel_ready = -1;
	port_vk_shaders = calloc(PORT_VULKAN_SHADERS, sizeof(*port_vk_shaders));
	if (!port_vk_shaders)
		return 0;
	if (!port_vk_light)
	{
		words = port_shader_vertex(&count);
		if (!port_vk_shader(words, count, &port_vk_pixel_vertex))
			return 0;
	}
	memset(bindings, 0, sizeof(bindings));
	/* the four textures, the uniform buffer, the corners' buffer and,
	   with port_vk_blend_reads, the target's color image as an input
	   attachment (binding 6, read by the shaders that blend themselves).
	   The uniform buffer and the corners' buffer are the vertex shader's
	   too, so it can read a triangle's corners and work out what is the
	   triangle's once a vertex rather than at every pixel (a vertex shader
	   reading a storage buffer asks no feature of the host). With
	   port_vk_depth_reads the depth buffer's depth part is an input
	   attachment too (binding 7, read by the shaders with the early depth
	   test) */
	for (i = 0; i < places; i++)
	{
		bindings[i].binding = i;
		bindings[i].descriptorType = i < PORT_TEXTURE_STAGES ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER :
			i == PORT_TEXTURE_STAGES ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER :
			i == PORT_TEXTURE_STAGES + 1 ? VK_DESCRIPTOR_TYPE_STORAGE_BUFFER : VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT;
		bindings[i].descriptorCount = 1;
		bindings[i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
		if (i == PORT_TEXTURE_STAGES || i == PORT_TEXTURE_STAGES + 1)
			bindings[i].stageFlags |= VK_SHADER_STAGE_VERTEX_BIT;
	}
	memset(&set_info, 0, sizeof(set_info));
	set_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
	set_info.bindingCount = places;
	set_info.pBindings = bindings;
	if (vkCreateDescriptorSetLayout(port_vk_device, &set_info, NULL, &port_vk_pixel_set_layout) != VK_SUCCESS)
		return 0;
	memset(&layout_info, 0, sizeof(layout_info));
	layout_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
	layout_info.setLayoutCount = 1;
	layout_info.pSetLayouts = &port_vk_pixel_set_layout;
	if (vkCreatePipelineLayout(port_vk_device, &layout_info, NULL, &port_vk_pixel_layout) != VK_SUCCESS)
		return 0;
	port_vk_pixel_ready = 1;
	return 1;
}

static uint32_t port_vk_stencil_operation(DWORD operation);

enum { PORT_VK_DEPTH_LESS = 0x201 };    /* the game's strict less-than test */

/* the draw's depth compare function where its shader may test the depth early
   (struct port_shader_key's depth_read), else 0. The shader works out its own
   depth (on z or on w); the draw is in the pass with the color image
   (color_pass: a draw that writes no color is in the depth buffer's pass
   alone, which has no input attachment); the host device reads the depth
   attachment in order; the function is one the test can fail a pixel under
   (less, equal, less or equal, greater, greater or equal: never, not equal and
   always have none); and a pixel that fails the depth test leaves the stencil
   as it was (the stencil test off, or keep when it fails and when the depth
   test fails, as port_vk_stencil_operation maps them), since a pixel the shader
   leaves out changes no stencil */
static DWORD port_vk_depth_read_of(struct port_pixel_state const *state, int color_pass)
{
	DWORD function = state->depth_function;
	if (!port_vk_depth_reads || !color_pass || !(state->depth == 1 || state->depth == 2) ||
		!(function >= PORT_VK_DEPTH_LESS && function <= D3DCMP_GREATEREQUAL && function != D3DCMP_NOTEQUAL))
		return 0;
	if (state->stencil && (port_vk_stencil_operation(state->stencil_fail) != VK_STENCIL_OP_KEEP ||
		port_vk_stencil_operation(state->stencil_depth_fail) != VK_STENCIL_OP_KEEP))
		return 0;
	return function;
}

/* the shape's key but for what its textures settle (port_vk_fixed_of).
   color_pass: the draw is in a pass with the color image
   (port_vk_depth_read_of) */
static void port_vk_key_of(struct port_pixel_state const *state, int color_pass, struct port_shader_key *key)
{
	port_shader_key_of(state, key);
	/* The lighter way starts with the card's depth. port_vk_draw_depth selects
	   shader conversion when the draw and the buffer use different kinds of depth. */
	if (port_vk_light)
	{
		key->light = PORT_LIGHT_VERSION;
		key->depth = 0;
		return;
	}
	key->first_lane = (DWORD)port_vk_first_lane;
	key->depth_read = port_vk_depth_read_of(state, color_pass);
	if (port_vk_blend_reads && state->blend)
	{
		key->blend = 1;
		key->blend_source = state->source_factor;
		key->blend_destination = state->destination_factor;
		key->blend_operation = state->operation;
	}
}

/* HALO2_PORT_VULKAN_FIXED_STATE controls which texture settings the exact shaders
   take from the key. Unset or 1 selects the settings described at port_vk_fixed_of.
   With 0, only the sampling spread stays in this part of the key.
   The initial value -1 means the setting has not been read yet. */
static int port_vk_fixed_state = -1;

/* port_vk_open_only makes draws use only open shapes (port_vk_open_shape).
   An open shape reads the texture level settings from the uniform buffer.
   Changes to those settings then need no new pipeline.

   This is the default when the processor draws. Its driver keeps several
   megabytes of address space per pipeline and does not return all of it.
   A graphics card defaults to shorter shaders with the settings in the key.

   On the processor, switching to a fixed shape once the settings stay the
   same saves 2% of the processor time per frame in a test where three quarters
   of the draws use a fixed shape. It costs a fifth more pipelines. Most open
   shapes are needed again soon, so their pipelines have to stay too.

   HALO2_PORT_VULKAN_OPEN_SHAPES overrides either default. 1 requires open
   shapes and 0 allows fixed shapes. */
static int port_vk_open_only;
static void port_vk_fixed_state_read(void)
{
	char const *v = getenv("HALO2_PORT_VULKAN_FIXED_STATE"), *open = getenv("HALO2_PORT_VULKAN_OPEN_SHAPES");
	port_vk_fixed_state = !(v && v[0] == '0' && !v[1]);
	port_vk_open_only = open && (*open == '0' || *open == '1') ? *open == '1' : port_vk_processor;
}

enum { PORT_VK_ADDRESS_MIRROR = 2 };

/* Unsupported address modes clamp to the edge, as in port_vk_address_mode. */
static DWORD port_vk_fixed_address(DWORD mode)
{
	return mode == D3DTADDRESS_WRAP || mode == PORT_VK_ADDRESS_MIRROR || mode == D3DTADDRESS_BORDER ?
		mode : D3DTADDRESS_CLAMP;
}

/* Is this size a power of two below 65536? 0 counts as one too. The shader can then wrap a
   coordinate by its low 16 bits alone (graphics_shader_texture.c) */
static int port_vk_fixed_power(DWORD size)
{
	return !(size & (size - 1)) && size < 65536;
}

/* Returns the most samples a pixel takes along the slant of a flat texture
   at the stage's own coordinates (graphics_samplers.c's port_pixel_spreads).
   Other modes take one sample here. */
static DWORD port_vk_spread_of(struct port_sampler const *s, DWORD mode)
{
	return mode == PORT_MODE_FLAT && s->on && !s->cube && !s->volume && s->format != PORT_SHADOW_FORMAT ? port_sampler_spread(s) : 1;
}

/* A native cube needs square faces. For a repeated rectangular face
   port_light_sample can use a flat image and the same cube coordinates. */
static int port_vk_six_faces(struct port_sampler const *s)
{
	return s->cube && (!port_vk_light || s->width == s->height);
}

/* Returns the PORT_FIXED_ bits for one texture stage in the shader key (graphics_shader.h).
   These encode flags and modes from port_vk_pixel_uniforms. Texture sizes stay in the uniform buffer.
   bytes means the stage reads the texel's channels as bytes. With fours, each texel holds
   its own bytes and those of three neighbors. fours gives the channel divisors for that
   image or is NULL for other images. by_hand means the lighter shader reads the texels itself. It
   makes one filtered read a pixel. Several reads along the slant would need the coordinates' changes
   from pixel to pixel, which it does not have.

   Omit settings the shader never uses so draws that need the same shader share a key.
   With one level and matching filters, the mip filter, bias and other level settings have no effect.
   Only a volume uses the third address mode. Cube faces always clamp.
   Mode 2 reads a volume unless it compares shadows. A flat texture then counts as one slice.
   A volume's depth is always a power of two. */
static DWORD port_vk_fixed_of(struct port_sampler const *s, DWORD mode, int shadow, int bytes, float const *fours,
	int by_hand)
{
	int const cube = port_pixel_mode_reads_cube(mode), volume = mode == PORT_MODE_VOLUME && !shadow;
	DWORD const linear_filters = PORT_FIXED_MAG_LINEAR | PORT_FIXED_MIN_LINEAR;
	float numbers[PORT_LOD_FIELDS];
	DWORD fixed = port_vk_light ? 0 : (port_vk_spread_of(s, mode) - 1u) << PORT_FIXED_SPREAD;
	/* in the lighter way the card's sampler has all of it, but for the one
	   read by hand */
	if (port_vk_light && !by_hand)
		return (DWORD)(port_vk_six_faces(s) ? PORT_IMAGE_CUBE : s->volume ? PORT_IMAGE_VOLUME : PORT_IMAGE_FLAT)
			<< PORT_FIXED_LIGHT_KIND;
	if (!port_vk_fixed_state && !port_vk_light)
		return fixed;
	fixed |= PORT_FIXED_SET;
	port_stage_lod_numbers(s, numbers);
	if (s->mag_filter == D3DTEXF_LINEAR)
		fixed |= PORT_FIXED_MAG_LINEAR;
	if (s->min_filter == D3DTEXF_LINEAR)
		fixed |= PORT_FIXED_MIN_LINEAR;
	if (bytes)
		fixed |= PORT_FIXED_BYTES;
	if (fours)
	{
		DWORD kind = 0, k;
		for (k = 0; k < 4; k++)
			if (fours[0] == port_four_divisors[k][0] && fours[1] == port_four_divisors[k][1] &&
				fours[2] == port_four_divisors[k][2] && fours[3] == port_four_divisors[k][3])
				kind = k;
		fixed |= PORT_FIXED_FOURS | kind << PORT_FIXED_DIVISORS;
	}
	if (!cube)
	{
		if (s->linear)
			fixed |= PORT_FIXED_TEXELS;
		if (port_vk_fixed_power(s->width) && port_vk_fixed_power(s->height))
			fixed |= PORT_FIXED_POWERS;
		fixed |= port_vk_fixed_address(s->address_u) << PORT_FIXED_ADDRESS_U;
		fixed |= port_vk_fixed_address(s->address_v) << PORT_FIXED_ADDRESS_V;
	}
	if (volume)
		fixed |= port_vk_fixed_address(s->address_w) << PORT_FIXED_ADDRESS_W;
	if (numbers[PORT_LOD_LAST] == 0.0f && numbers[PORT_LOD_FIRST] == 0.0f)
		fixed |= PORT_FIXED_ONE_LEVEL;
	if (numbers[PORT_LOD_BIAS] == 0.0f)
		fixed |= PORT_FIXED_NO_BIAS;
	if (numbers[PORT_LOD_MIP_READS] > 0.5f)
		fixed |= PORT_FIXED_MIP_READS;
	if (numbers[PORT_LOD_HELD] > 0.5f)
		fixed |= PORT_FIXED_HELD;
	if (numbers[PORT_LOD_MIP_LINEAR] > 0.5f)
		fixed |= PORT_FIXED_MIP_LINEAR;
	/* one level and one filter: the level of detail is not looked at
	   (port_shader_sample_lod), nor is anything it is made of */
	if ((fixed & PORT_FIXED_ONE_LEVEL) &&
		((fixed & linear_filters) == 0 || (fixed & linear_filters) == linear_filters))
		fixed = (fixed & ~(PORT_FIXED_MIP_READS | PORT_FIXED_HELD | PORT_FIXED_MIP_LINEAR)) | PORT_FIXED_NO_BIAS;
	return port_vk_open_only ? (fixed & ~PORT_FIXED_LEVELS) | PORT_FIXED_LEVELS_OPEN : fixed;
}

/* the draws made through a pattern with a hole */
static unsigned long port_vk_stipple_draws;

unsigned long port_vulkan_stipple_draws(void)
{
	return port_vk_stipple_draws;
}

/* Returns 1 if this slot still holds the shader of the requested key, a struct port_shader_key (port_vk_find).
   A released slot can have a matching zero key. */
PORT_VK_INLINE int port_vk_shader_matches(int index, void const *key, uint32_t hash)
{
	struct port_vulkan_shader const *shader = &port_vk_shaders[index];
	return port_vk_same_hash(port_vk_shader_hashes[index], hash) && !shader->gone && !memcmp(&shader->key, key, sizeof(shader->key));
}

/* Returns the slot of a shape in the table, or -1 if it has none. hash is the key's (port_vk_key_hash). */
static int port_vk_shader_find(struct port_shader_key const *key, uint32_t hash)
{
	static unsigned short hints[PORT_VK_HINTS];
	port_vk_lookups[0]++;
	return port_vk_find(port_vk_shader_matches, key, hash, hints, port_vk_shader_count);
}

/* the shape's entry in the table, made the first time (the lock held); -1 when the table cannot be started or is
   full */
static int port_vk_shader_of(struct port_shader_key const *key)
{
	struct port_vulkan_shader *shader;
	uint32_t hash;
	int i;
	if (!port_vk_pixel_start())
		return -1;
	hash = port_vk_key_hash(key, sizeof(*key));
	i = port_vk_shader_find(key, hash);
	if (i >= 0)
		return i;
	/* (an entry given back first: the pipelines' keys hold the numbers of
	   the others, so none moves) */
	i = port_vk_shader_count;
	if (port_vk_shaders_gone)
		for (i = 0; !port_vk_shaders[i].gone; i++)
		{
		}
	if (i >= PORT_VULKAN_SHADERS)
	{
		port_vk_shaders_over++;
		return -1;
	}
	shader = &port_vk_shaders[i];
	port_vk_shaders_gone -= shader->gone;
	memset(shader, 0, sizeof(*shader));
	shader->key = *key;
	port_vk_shader_hashes[i] = hash;
	port_vk_shaders_drawn++;
	port_vk_shaders_blending += key->blend != 0;
	port_vk_shaders_depth_reading += key->depth_read != 0;
	if (i == port_vk_shader_count)
		port_vk_shader_count++;
	return i;
}

/* Returns the shape's shader module, creating it on first use. Returns VK_NULL_HANDLE if shader generation fails
   or the driver refuses the module. Only a draw that builds its own pipeline asks for it. Each module costs the game
   about 60 us and 100 KB. Workers that build pipelines ahead make their own modules and release them at once
   (port_vk_shapes_make). */
static VkShaderModule port_vk_shader_module(struct port_vulkan_shader *shader)
{
	size_t count = 0;
	uint32_t *words;
	if (shader->module)
		return shader->module;
	words = port_shader_fragment(&shader->key, &count);
	if (port_vk_shader(words, count, &shader->module))
		port_vk_shaders_written++;
	else
	{
		shader->module = VK_NULL_HANDLE;
		port_vk_shaders_refused++;
	}
	return shader->module;
}

unsigned long port_vulkan_blending_shapes(void)
{
	return port_vk_shaders_blending;
}

unsigned long port_vulkan_depth_reading_shapes(void)
{
	return port_vk_shaders_depth_reading;
}

unsigned long port_vulkan_shaders_written(void)
{
	return port_vk_shaders_written;
}

void port_vulkan_shader_counts(unsigned long counts[3])
{
	counts[0] = port_vk_shaders_drawn;
	counts[1] = port_vk_shaders_refused;
	counts[2] = port_vk_shaders_over;
}
