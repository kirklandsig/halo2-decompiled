/* port/graphics/vulkan/shaders.h: the pixel stage's shapes: a draw's key, and one shader for each */

/* ---- the pixel stage's shaders (graphics_shader.c) ----

   Each shape of pixel stage the game draws with (struct port_shader_key)
   is made into a fragment shader and a pipeline once, with the vertex
   shader that passes a corner's eleven vectors on and a layout of the
   textures (bindings 0 to 3) and the uniform buffer (binding 4): a
   draw of the pixel stage is made with these (port_vulkan_pixel_draw). */

/* room for 2048, before 512: with the texel reads' state in the
   key (port_vk_fixed_of) a map makes about 200 shapes where it made about
   130, none is let go, and a shape past the room is left to the software
   path for the rest of the run. As many as pipelines are kept at most, each
   of which may have one of its own */
#define PORT_VULKAN_SHADERS 4096
struct port_vulkan_shader
{
	struct port_shader_key key;
	VkShaderModule module;
	int made;
	int pipelines;                       /* those made of it; given back with the last */
	int gone;                            /* given back: the entry is free, its number kept */
};
static struct port_vulkan_shader *port_vk_shaders;
static int port_vk_shader_count;
static int port_vk_shaders_gone;         /* the free entries among them */
/* the shapes' and the pipelines' tables are searched at every draw.
   Each entry's key is compared whole (memcmp) only with a key of the
   same hash, which is kept beside the table in an array of its own
   (port_vk_key_hash): the entry found is the same, since no two
   entries hold the same key. The counts: lookups, entries passed by
   their hash, keys compared whole (port_vulkan_lookup_counts) */
static uint32_t port_vk_shader_hashes[PORT_VULKAN_SHADERS];
static unsigned long long port_vk_lookups[3];

/* a key's hash: its 32-bit words one after another (the keys are words) */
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
static unsigned long port_vk_shaders_made, port_vk_shaders_refused, port_vk_shaders_over;
/* of the shapes made, those that blend the pixel with the target's themselves */
static unsigned long port_vk_shaders_blending;
static unsigned long port_vk_shaders_depth_reading;   /* those with the early depth test */
static VkShaderModule port_vk_pixel_vertex;
static VkDescriptorSetLayout port_vk_pixel_set_layout;
static VkPipelineLayout port_vk_pixel_layout;
static int port_vk_pixel_ready;          /* 0 not tried yet, 1 ready, -1 failed */

static int port_vk_pixel_start(void)
{
	VkDescriptorSetLayoutBinding bindings[PORT_TEXTURE_STAGES + 4];
	VkDescriptorSetLayoutCreateInfo set_info;
	VkPipelineLayoutCreateInfo layout_info;
	uint32_t *words, i;
	size_t count = 0;
	int taken;
	if (port_vk_pixel_ready)
		return port_vk_pixel_ready > 0;
	port_vk_pixel_ready = -1;
	port_vk_shaders = calloc(PORT_VULKAN_SHADERS, sizeof(*port_vk_shaders));
	words = port_shader_vertex(&count);
	if (!port_vk_shaders || !words)
	{
		free(words);
		return 0;
	}
	taken = port_vk_shader(words, count * sizeof(uint32_t), &port_vk_pixel_vertex);
	free(words);
	if (!taken)
		return 0;
	memset(bindings, 0, sizeof(bindings));
	/* the four textures, the uniform buffer, the corners' buffer, the
	   target's colour image as an input attachment (binding 6, read by the
	   shaders that blend themselves). The uniform buffer and the corners'
	   buffer are the vertex shader's too, so it can read a triangle's
	   corners and work out what is the triangle's once a vertex rather
	   than at every pixel (a vertex shader reading a storage buffer asks
	   no feature of the host). The depth buffer's depth part as an input
	   attachment too (binding 7, read by the shaders with the early depth
	   test) */
	for (i = 0; i <= PORT_TEXTURE_STAGES + 3; i++)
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
	set_info.bindingCount = PORT_TEXTURE_STAGES + 4;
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

/* the draw's depth compare function where its shader may test
   the depth early (struct port_shader_key's depth_read), else 0. The
   shader works out its own depth (on z or on w); the draw is in the pass
   with the colour image (depth_pass: a draw that writes no colour is in
   the depth buffer's pass alone, which has no input attachment); the
   host device reads the depth attachment in order; the function is one
   the test can fail a pixel under (less, equal, less or equal, greater,
   greater or equal: never, not equal and always have none); and a pixel
   that fails the depth test leaves the stencil as it was (the stencil
   test off, or keep when it fails and when the depth test fails, as
   port_vk_stencil_operation maps them), since a pixel the shader leaves
   out changes no stencil */
static DWORD port_vk_depth_read_of(struct port_pixel_state const *state, int depth_pass)
{
	DWORD function = state->depth_function;
	if (!port_vk_depth_reads || !depth_pass || !(state->depth == 1 || state->depth == 2) ||
		!(function >= 0x201 && function <= 0x206 && function != 0x205))
		return 0;
	if (state->stencil && (port_vk_stencil_operation(state->stencil_fail) != VK_STENCIL_OP_KEEP ||
		port_vk_stencil_operation(state->stencil_depth_fail) != VK_STENCIL_OP_KEEP))
		return 0;
	return function;
}

/* the shape's key but for what its textures settle (port_vk_fixed_of).
   depth_pass: the draw is in the pass with the colour image and the depth
   buffer's (port_vk_depth_read_of) */
static void port_vk_key_of(struct port_pixel_state const *state, int depth_pass, struct port_shader_key *key)
{
	port_shader_key_of(state, key);
	key->wide_integers = port_vk_wide_integers;
	key->first_lane = (DWORD)port_vk_first_lane;
	key->depth_read = port_vk_depth_read_of(state, depth_pass);
	if (port_vk_blend_reads && state->blend)
	{
		key->blend = 1;
		key->blend_source = state->source_factor;
		key->blend_destination = state->destination_factor;
		key->blend_operation = state->operation;
	}
}

/* what a draw settles of a stage's texel reads, for the shape's key
   (graphics.h's PORT_FIXED_ bits): the numbers port_vk_pixel_uniforms
   writes for the stage that are flags or modes and not sizes. bytes: the
   stage reads an image of bytes; fours: the divisors of the image of fours
   it reads, or NULL. What the read never looks at is left out (one level:
   the mip filter, the bias and the rest; no volume: the third address
   mode; a volume: whether its sizes are powers of two; a cube map's faces
   always clamp), so that two draws whose shaders would be the same have
   the same key. A read under mode 2 is a volume's, all three of its
   address modes its own, also where the texture is a flat one (one slice).
   HALO2_PORT_VULKAN_FIXED_STATE: unset or 1, so; 0, the shaders read all
   of it from the uniform buffer. -1 not read yet */
static int port_vk_fixed_state = -1;

/* open shapes alone (port_vk_open_shape): a draw's own shape
   leaves the levels' numbers to the uniform buffer, and no pipeline is made
   for each state its bitmaps were in. So where the processor draws, whose
   driver keeps several megabytes of the program's addresses for a pipeline
   and does not give all of them back; a card has the shorter shaders.
   Nor does a settled one take over there once the bitmaps have kept one
   state for a while: three quarters of the draws had one then, and a frame
   took 2% less of the processor's time, for a fifth more pipelines. The open
   one could not go for it, as most were soon needed again.
   HALO2_PORT_VULKAN_OPEN_SHAPES: 1 and 0, so on either */
static int port_vk_open_only;
static void port_vk_fixed_state_read(void)
{
	char const *v = getenv("HALO2_PORT_VULKAN_FIXED_STATE"), *open = getenv("HALO2_PORT_VULKAN_OPEN_SHAPES");
	port_vk_fixed_state = !(v && v[0] == '0' && !v[1]);
	port_vk_open_only = open && (*open == '0' || *open == '1') ? *open == '1' : port_vk_processor;
}

static DWORD port_vk_fixed_address(DWORD mode)
{
	return mode == 1 || mode == 2 || mode == 4 ? mode : 3;
}

static int port_vk_fixed_power(DWORD size)
{
	return !(size & (size - 1)) && size < 65536;
}

/* a flat texture read at the stage's own coordinates: the most reads a
   pixel takes along its slant (graphics_pixel.c's port_pixel_spreads) */
static DWORD port_vk_spread_of(struct port_sampler const *s, DWORD mode)
{
	return mode == 1 && s->on && !s->cube && !s->volume && s->format != PORT_SHADOW_FORMAT ? port_sampler_spread(s) : 1;
}

static DWORD port_vk_fixed_of(struct port_sampler const *s, DWORD mode, int shadow, int bytes, float const *fours)
{
	int cube = mode == 3 || mode == 11 || mode == 12, volume = mode == 2 && !shadow;
	float numbers[8];
	DWORD fixed = (port_vk_spread_of(s, mode) - 1u) << PORT_FIXED_SPREAD;
	if (!port_vk_fixed_state)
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
		if (!volume && port_vk_fixed_power(s->width) && port_vk_fixed_power(s->height))
			fixed |= PORT_FIXED_POWERS;
		fixed |= port_vk_fixed_address(s->address_u) << PORT_FIXED_ADDRESS_U;
		fixed |= port_vk_fixed_address(s->address_v) << PORT_FIXED_ADDRESS_V;
	}
	if (volume)
		fixed |= port_vk_fixed_address(s->address_w) << PORT_FIXED_ADDRESS_W;
	if (numbers[3] == 0.0f && numbers[4] == 0.0f)
		fixed |= PORT_FIXED_ONE_LEVEL;
	if (numbers[2] == 0.0f)
		fixed |= PORT_FIXED_NO_BIAS;
	if (numbers[5] > 0.5f)
		fixed |= PORT_FIXED_MIP_READS;
	if (numbers[6] > 0.5f)
		fixed |= PORT_FIXED_HELD;
	if (numbers[7] > 0.5f)
		fixed |= PORT_FIXED_MIP_LINEAR;
	/* one level and one filter: the level of detail is not looked at
	   (port_read_ids), nor is anything it is made of */
	if ((fixed & PORT_FIXED_ONE_LEVEL) &&
		!(fixed & PORT_FIXED_MAG_LINEAR) == !(fixed & PORT_FIXED_MIN_LINEAR))
		fixed = (fixed & ~(PORT_FIXED_MIP_READS | PORT_FIXED_HELD | PORT_FIXED_MIP_LINEAR)) | PORT_FIXED_NO_BIAS;
	return port_vk_open_only ? (fixed & ~PORT_FIXED_LEVELS) | PORT_FIXED_LEVELS_OPEN : fixed;
}

/* the stipple pattern the game has set (32 rows of 32 pixels), as the shaders of a shape with
   key->stipple read it: each row's bits turned round, so that a column's bit is its number. 1 where
   the draw goes through it: the stipple is on and the pattern has a hole. The game keeps it on for
   all of its objects' draws, nearly all of them under a pattern with no hole, which are drawn as
   without it. The pattern is read when the draw is made, as the software path reads it
   (graphics_raster.c) */
static int port_vk_stipple_of(DWORD rows[32])
{
	DWORD const *pattern = port_graphics.stipple;
	DWORD all = ~(DWORD)0;
	int k;
	if (!pattern || !D3D__RenderState[D3DRS_STIPPLEENABLE])
		return 0;
	for (k = 0; k < 32; k++)
		all &= pattern[k];
	if (all == ~(DWORD)0)
		return 0;
	for (k = 0; k < 32; k++)
	{
		DWORD word = pattern[k];
		word = (word >> 1 & 0x55555555u) | (word & 0x55555555u) << 1;
		word = (word >> 2 & 0x33333333u) | (word & 0x33333333u) << 2;
		word = (word >> 4 & 0x0f0f0f0fu) | (word & 0x0f0f0f0fu) << 4;
		rows[k] = __builtin_bswap32(word);
	}
	return 1;
}

/* the draws made through a pattern with a hole */
static unsigned long port_vk_stipple_draws;

unsigned long port_vulkan_stipple_draws(void)
{
	return port_vk_stipple_draws;
}

/* the shape's entry in the table, made the first time (the lock held); -1 when the shapes cannot be
   made or the table is full. Whether the driver takes the shader shows when the draw's pipeline is
   made (port_vk_pixel_pipeline): refused, the draw is the software path's */
static int port_vk_shader_of(struct port_shader_key const *wanted)
{
	struct port_shader_key key = *wanted;
	struct port_vulkan_shader *shader;
	size_t count = 0;
	uint32_t *words, hash;
	int i;
	if (!port_vk_pixel_start())
		return -1;
	hash = port_vk_key_hash(&key, sizeof(key));
	port_vk_lookups[0]++;
	for (i = 0; i < port_vk_shader_count; i++)
	{
		if (port_vk_shader_hashes[i] != hash)
		{
			port_vk_lookups[1]++;
			continue;
		}
		port_vk_lookups[2]++;
		if (!port_vk_shaders[i].gone && !memcmp(&port_vk_shaders[i].key, &key, sizeof(key)))
			return i;
	}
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
	/* the shader's words written: the pipelines' time */
	port_time_enter(PORT_TIME_PIPELINE);
	words = port_shader_fragment(&key, &count);
	port_time_leave();
	shader = &port_vk_shaders[i];
	port_vk_shaders_gone -= shader->gone;
	memset(shader, 0, sizeof(*shader));
	shader->key = key;
	port_vk_shader_hashes[i] = hash;
	shader->made = words && port_vk_shader(words, count * sizeof(uint32_t), &shader->module);
	free(words);
	if (shader->made)
		port_vk_shaders_made++;
	else
		port_vk_shaders_refused++;
	if (shader->made && key.blend)
		port_vk_shaders_blending++;
	if (shader->made && key.depth_read)
		port_vk_shaders_depth_reading++;
	if (i == port_vk_shader_count)
		port_vk_shader_count++;
	return i;
}

int port_vulkan_pixel_shader(struct port_pixel_state const *state)
{
	int made = 0, i;
	pthread_mutex_lock(&port_vulkan_lock);
	if (port_vulkan_state > 0)
	{
		struct port_shader_key key;
		port_vk_key_of(state, state->depth != 0, &key);
		i = port_vk_shader_of(&key);
		made = i >= 0 && port_vk_shaders[i].made;
	}
	pthread_mutex_unlock(&port_vulkan_lock);
	return made;
}

unsigned long port_vulkan_blending_shapes(void)
{
	return port_vk_shaders_blending;
}

unsigned long port_vulkan_depth_reading_shapes(void)
{
	return port_vk_shaders_depth_reading;
}

void port_vulkan_shader_counts(unsigned long counts[3])
{
	counts[0] = port_vk_shaders_made;
	counts[1] = port_vk_shaders_refused;
	counts[2] = port_vk_shaders_over;
}
