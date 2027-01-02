/* port/graphics/vulkan/light_reads.h: how the lighter way (../docs/shaders.md) reads
   textures. The card's own samplers filter them, one made for each set of a
   stage's states. Here are those samplers, which reads the shader has to make by
   hand all the same, and the numbers that make a filtered texel the game's value.
   Part of graphics_vulkan.c. */

#include "../graphics_shader_internal.h"   /* PORT_LOD_* fields shared with the shader */

/* a sampler as a stage's states ask for it: Vulkan's numbers for the filters and
   the address modes, the reads along a slant, the levels' bias and ends */
struct port_vk_sampler_state
{
	uint32_t magnified, minified, between, address[3], border, reads;
	float bias, least, most;
};
#define PORT_VK_SAMPLERS 256             /* (the game's own states make some twenty) */
static struct
{
	struct port_vk_sampler_state state;
	VkSampler sampler;
} port_vk_samplers[PORT_VK_SAMPLERS];
static int port_vk_sampler_count;

/* Converts a game address mode to the card's sampler setting. */
static uint32_t port_vk_address_mode(DWORD mode)
{
	switch (mode)
	{
	case D3DTADDRESS_WRAP: return VK_SAMPLER_ADDRESS_MODE_REPEAT;
	case PORT_VK_ADDRESS_MIRROR: return VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT;
	case D3DTADDRESS_BORDER: return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
	default: return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	}
}

/* Maps the game's border color to transparent black, opaque black or opaque white.
   The objects' shadows on the ground ask for a white border with a different
   alpha, which they never use. */
static uint32_t port_vk_border_color(DWORD word)
{
	if (word & 0xffffffu)
		return VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
	return word >> 24 ? VK_BORDER_COLOR_FLOAT_OPAQUE_BLACK : VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK;
}

/* Returns 1 when the shader must filter by hand. Only flat images have the
   right view for this. A cube map or volume that needs it goes to software.
   floats means four floats per texel. Except for shadows, any linear filter
   needs this path if the card cannot filter floats, even between mip levels.
   unbiased_bytes means color bytes stored without a sign bias. Signed
   channels need conversion. When stencils are written, filtering these bytes
   by hand on flat linear textures without mip reads preserves the fog edge.
   Other flat, non-shadow reads need it for borders the card cannot supply. */
static int port_vk_light_by_hand(struct port_sampler const *s, int unbiased_bytes, int floats, int stencils)
{
	DWORD const black = s->border == 0 || s->border == 0xff000000u, white = (s->border & 0xffffffu) == 0xffffffu;
	if (floats && port_vk_cannot_filter_floats(s) && s->format != PORT_SHADOW_FORMAT)
		return 1;
	if (stencils && unbiased_bytes && s->linear && !s->mip_reads && !s->cube && !s->volume)
		return 1;
	if (s->signs & 15)
		return unbiased_bytes;
	return (s->address_u == D3DTADDRESS_BORDER || s->address_v == D3DTADDRESS_BORDER) && !black && !white &&
		!s->cube && !s->volume && s->format != PORT_SHADOW_FORMAT;
}

/* Works out the sampler that a stage's states ask for. mode is the stage's texture
   mode: PORT_MODE_CUBE, PORT_MODE_DOT_CUBE and PORT_MODE_REFLECTION read a cube map.
   The levels follow the game's rule (port_stage_lod). A stage that reads no level
   past the first still has two filters, and the card takes the smaller picture's
   from a level just above 0 on: so its last level is 0.25 */
static void port_vk_sampler_state_of(struct port_sampler const *s, DWORD mode, struct port_vk_sampler_state *state)
{
	int const cube = port_pixel_mode_reads_cube(mode), shadow = s->format == PORT_SHADOW_FORMAT;
	float numbers[PORT_LOD_FIELDS];
	port_stage_lod_numbers(s, numbers);
	memset(state, 0, sizeof(*state));
	state->magnified = s->mag_filter == D3DTEXF_LINEAR && !shadow ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
	state->minified = s->min_filter == D3DTEXF_LINEAR && !shadow ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
	state->between = !shadow && numbers[PORT_LOD_MIP_LINEAR] > 0.5f ?
		VK_SAMPLER_MIPMAP_MODE_LINEAR : VK_SAMPLER_MIPMAP_MODE_NEAREST;
	state->address[0] = cube ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE : port_vk_address_mode(s->address_u);
	state->address[1] = cube ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE : port_vk_address_mode(s->address_v);
	state->address[2] = s->volume ? port_vk_address_mode(s->address_w) : VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	state->border = port_vk_border_color(s->border);
	state->reads = port_vk_slants ? port_vk_spread_of(s, mode) : 1;
	/* Clamp the bias to the range every card supports. */
	state->bias = numbers[PORT_LOD_BIAS] < -2.0f ? -2.0f :
		numbers[PORT_LOD_BIAS] > 2.0f ? 2.0f : numbers[PORT_LOD_BIAS];
	state->least = numbers[PORT_LOD_HELD] > 0.5f ? numbers[PORT_LOD_FIRST] : 0.0f;
	state->most = numbers[PORT_LOD_MIP_READS] > 0.5f ? numbers[PORT_LOD_LAST] : 0.25f;
	if (state->most < state->least)
		state->most = state->least;
}

/* the stage's sampler, made the first time; the plain one where the table is full
   or the driver makes none. The last sampler the stage found in the table is
   checked first and skipped in the subsequent search. */
static VkSampler port_vk_light_sampler(struct port_sampler const *s, DWORD stage, DWORD mode)
{
	static int last[PORT_TEXTURE_STAGES];
	struct port_vk_sampler_state state;
	VkSamplerCreateInfo info;
	int i;
	port_vk_sampler_state_of(s, mode, &state);
	if (last[stage] < port_vk_sampler_count && !memcmp(&port_vk_samplers[last[stage]].state, &state, sizeof(state)))
		return port_vk_samplers[last[stage]].sampler;
	for (i = 0; i < port_vk_sampler_count; i++)
		if (i != last[stage] && !memcmp(&port_vk_samplers[i].state, &state, sizeof(state)))
		{
			last[stage] = i;
			return port_vk_samplers[i].sampler;
		}
	if (i == PORT_VK_SAMPLERS)
		return port_vk_the_sampler;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
	info.magFilter = state.magnified;
	info.minFilter = state.minified;
	info.mipmapMode = state.between;
	info.addressModeU = state.address[0];
	info.addressModeV = state.address[1];
	info.addressModeW = state.address[2];
	info.mipLodBias = state.bias;
	info.anisotropyEnable = state.reads > 1;
	info.maxAnisotropy = (float)state.reads;
	info.minLod = state.least;
	info.maxLod = state.most;
	info.borderColor = state.border;
	if (vkCreateSampler(port_vk_device, &info, NULL, &port_vk_samplers[i].sampler) != VK_SUCCESS)
		return port_vk_the_sampler;
	last[stage] = i;
	port_vk_samplers[i].state = state;
	port_vk_sampler_count++;
	return port_vk_samplers[i].sampler;
}

/* The numbers of the lighter way's reads, in the uniform vectors.
   PORT_U_LIGHT_PLACE scales linear coordinates by the inverse texture size.
   For byte texels PORT_U_LIGHT_SCALE, a factor and an addend per channel, makes
   the card's byte over 255 the game's value: the byte over the format's own
   divisor, or twice a signed byte over 255, which the image holds plus 128
   (port_vk_texels_rounded). A stage read by hand keeps the exact way's numbers */
static void port_vk_light_numbers(struct port_pixel_state const *pixel, struct port_shader_key const *shape,
	struct port_vulkan_texture *const textures[], float *u)
{
	int k, c;
	for (k = 0; k < PORT_TEXTURE_STAGES; k++)
	{
		struct port_sampler const *s = &pixel->samplers[k];
		struct port_vulkan_texture const *texture = textures[k];
		float *place = u + 4 * PORT_U_LIGHT_PLACE + k, *scale = u + 4 * (PORT_U_LIGHT_SCALE + 2 * k);
		if (!texture || (shape->fixed[k] & PORT_FIXED_SET))
			continue;
		place[0] = s->linear ? 1.0f / (float)s->width : 1.0f;
		place[4] = s->linear ? 1.0f / (float)s->height : 1.0f;
		for (c = 0; c < 4; c++)
		{
			int const biased = texture->biased & port_vk_channel_sign_bit(c);
			float const divisor = texture->texel_bytes == PORT_VK_BYTE_TEXEL ? texture->divisors[c] : 255.0f;
			scale[c] = biased ? 2.0f : 255.0f / divisor;
			scale[4 + c] = biased ? -256.0f / 255.0f : 0.0f;
		}
	}
}
