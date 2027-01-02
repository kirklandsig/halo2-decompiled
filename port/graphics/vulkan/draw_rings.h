/* port/graphics/vulkan/draw_rings.h: manages the pixel stage's uniform slots, descriptor sets
   and staging space for texels on their way to an image. It also defines the texture table,
   its storage limits and the keys and entries of the pipeline table.
   Start at port_vk_pixel_draw_ready to see how the backend prepares these resources.
   Part of graphics_vulkan.c. */

/* ---- the pixel stage's draws ----

   A draw through the pixel stage uses its shape's shader (shaders.h),
   with

   - its textures as images: in the exact way, a cube map as six flat layers, a volume's slices as
     layers. The lighter way uses the card's own cube maps and volumes and may round texels to bytes;
   - in the exact way, one sampler shared by all stages (the nearest texel, the edges clamped). The shader
     does the filter, the address modes and the border color itself (graphics_shader_texture.c), at the
     level of detail the triangle supplies or the shader calculates. The lighter way can use the card's
     filters (light_reads.h);
   - its constants (the program's, the fog color, the coordinate scales, the alpha reference, the depth
     clip planes) in a uniform slot shared by any draws merged into one command;
   - one pipeline per shape and state, made ahead or when needed. The blend color and the stencil's
     reference and masks are set for the draw. Where the card reads its color attachment in the order
     pixels are drawn (port_vk_blend_reads) the shader blends too, in the software path's steps. A card's
     blend unit rounds in its own way;
   - with a depth or stencil test, the depth buffer's image beside the color image, or alone if no color is written.

   While the backend is on, every such draw comes here first to keep draws that compare depths for equality
   on one rasterizer when possible. What the backend cannot take (a shader with no usable pipeline, a texture
   upload larger than the staging ring, a target larger than the depth buffer or overlapping it in a color pass
   except for a draw into its stencil bytes) goes to the software path. The backend counts the reason if it stays on. */

#define PORT_VULKAN_TEXTURES 1024                /* the most kept (port_vk_texture_rooms) */
#define PORT_VK_TEXTURE_MB_MASK ((1u << 12) - 1)  /* the requested megabytes keep twelve bits, so that their
                                                    number of bytes fits in 32 (port_vk_texture_over) */
#define PORT_VULKAN_TEXTURE_BYTES (768u << 20)   /* the limit used to make room for texture images */
/* This is the default lower limit when the processor draws and texture images use the program's
   address space. Above it, a texture can go if its last read is no later than both the next-to-last
   present with draws and the first present of the tenth previous second with a present.
   The higher limit above applies regardless of age. A level may read 700 MB of textures.
   A lower limit for all textures would force the backend to make some again every frame. */
#define PORT_VULKAN_TEXTURE_BYTES_PROCESSOR (384u << 20)
#define PORT_VULKAN_STAGING_BYTES (32u << 20)    /* the ring the textures' texels pass through */
#define PORT_VULKAN_UNIFORM_SLOTS 4096           /* one for each draw that is not joined to the one before (like_draws.h):
                                                    four players' 4,600 draws of a frame take some 500 */
#define PORT_VULKAN_UNIFORM_SLOT 1024            /* PORT_U_VECTORS vectors of four floats (graphics_shader.h) and 8
                                                    vectors for the stipple pattern's 32 rows, rounded up to 256 bytes, the
                                                    largest alignment a host may ask of a slot */
#define PORT_VULKAN_PIPELINES 4096
/* a pixel stage triangle in the corners' buffer: its three corners (the place, the two colors,
   four coordinates, the fog factor, one over w, the place as the software path takes it) and its
   record (four levels of detail, its depth plane or its plane of 1/w, its first float, its flag,
   one over its area, the planes of each coordinate over w, the window z's plane):
   PORT_PIXEL_TRIANGLE_FLOATS */
#define PORT_VULKAN_TRIANGLE_FLOATS PORT_PIXEL_TRIANGLE_FLOATS
/* Local room for one triangle before a cut. Only the vectors in
   port_light_layout go into the ring. */
#define PORT_VULKAN_LIGHT_FLOATS (3 * 4 * (1 + PORT_LIGHT_PARTS))
#if PORT_PIXEL_CORNER_FLOATS % 4 || PORT_PIXEL_RECORD_FLOATS % 4 || \
	PORT_PIXEL_RECORD_Z_PLANE + 4 > PORT_PIXEL_RECORD_FLOATS
#error "a pixel stage triangle's floats are not graphics_shader.h's"
#endif

struct port_vulkan_texture
{
	int used, filled;
	BYTE const *bits;
	DWORD const *palette;
	DWORD format, width, height, pitch, size, face_bytes;
	DWORD levels;                        /* the image's mip levels */
	int kind;                            /* how its texels are read (one format has kinds of its own,
	                                        some of a pair's parts signed) */
	int cube, swizzled;
	int volume;                          /* a volume: its slices as layers in the exact way, depth of them at level 0 */
	DWORD depth;
	uint32_t layers;                     /* 0 for a target's own image, 6 for a cube map,
	                                        depth for a volume in the exact way, otherwise 1 */
	unsigned char *kept;                 /* a copy of the bytes its image was filled from, which the
	                                        next draw in a new epoch compares with the memory, or sooner if marked, */
	size_t kept_size;                    /* and their count */
	unsigned long compared_epoch;        /* the memory's epoch at which the kept copy was last found the
	                                        memory's bytes (compared, or filled); 0 none. The epoch is a
	                                        count that moves on whenever the game may have written
	                                        textures (port_memory_epoch) */
	BYTE const *kept_low, *kept_high;    /* the memory the kept copy was taken from, from the first byte
	                                        of level 0 to past the last level of the last face (palette apart):
	                                        port_vulkan_memory_marked */
	VkImage image;
	VkDeviceMemory memory;
	VkImageView view;
	size_t bytes;
	uint32_t layout;
	uint64_t used_at;                    /* the last draw that read it */
	struct port_vulkan_image *target;    /* a render target's own image, read as it is: the view alone is this
	                                        entry's (image and layout are the target's) */
	int depth_copy;                      /* an image that holds the depth buffer's words as color
	                                        bytes or its raw depths, made on the host device (port_vk_depth_color) */
	int snapshot;                        /* an image of a render target's format that holds a copy of
	                                        a target, made on the host device for a draw into that target,
	                                        or, with levels, of the targets its levels are */
	struct port_vulkan_image const *snapshot_of;  /* the target it was last copied from (level 0's), */
	uint64_t snapshot_at;                /* and the last draw that made or reused the copy */
	unsigned long snapshot_changes;      /* the change stamp for a depth copy or the latest of the mip levels' */
	int raw_depths;                      /* a shadow map's raw depths (a float a texel, read in all
	                                        four parts: port_vk_depth_color) */
	DWORD texel_bytes;                   /* a texture's image: 4 bytes a texel (each channel a whole
	                                        number the shaders divide by its divisor), 16 four floats,
	                                        PORT_VK_FOURS four texels' bytes (16 bytes a texel too:
	                                        port_vk_texel_size) */
	float divisors[4];                   /* each channel's divisor, red first (an image of bytes or
	                                        of fours) */
	unsigned biased;                     /* the lighter way's: the channels that hold a signed byte plus
	                                        128, a bit each as port_sampler_signs has them */
	unsigned block, block_at, block_units;       /* its image's place where that lies in a block (the block's
	                                        number and one: port_vk_block_take); memory is none then */
};
static struct port_vulkan_texture port_vk_textures[PORT_VULKAN_TEXTURES];
static size_t port_vk_texture_total;
/* port_vk_texture_top is one past the last entry used so far. Most searches stop there.
   port_vk_room_counts is for the notes: the most bytes of the textures' images, and the
   textures let go to make room for another */
static int port_vk_texture_top;
static unsigned long long port_vk_room_counts[2];

static size_t port_vk_texture_megabytes;         /* HALO2_PORT_VULKAN_TEXTURE_ROOM's, after its comma */
/* Returns the maximum number of textures the table can hold. The first call reads
   HALO2_PORT_VULKAN_TEXTURE_ROOM. The first number sets the capacity, from 8 to 1,024.
   The default is 1,024. The low 12 bits of a number after a comma set the limit in megabytes
   above which the backend can discard images it has not read lately (port_vk_texture_over).
   A value of zero after masking selects the default limit.
   The fourth level reads more than 512. With room for fewer than a view reads, some are let go and
   made again at every frame. On a software host device their images lie in the game's own address
   space (about 1 MB each: a texel of an image of fours is 16 bytes). Where that runs out the
   textures no draw needs are let go and the memory asked for again (port_vk_allocate). */
static int port_vk_texture_rooms(void)
{
	static int rooms = 0;
	if (!rooms)
	{
		char const *v = getenv("HALO2_PORT_VULKAN_TEXTURE_ROOM");
		char const *comma = v ? strchr(v, ',') : NULL;
		rooms = v && *v ? atoi(v) : PORT_VULKAN_TEXTURES;
		port_vk_texture_megabytes = comma ? strtoul(comma + 1, NULL, 10) & PORT_VK_TEXTURE_MB_MASK : 0;
		rooms = rooms < 8 ? 8 : rooms > PORT_VULKAN_TEXTURES ? PORT_VULKAN_TEXTURES : rooms;
	}
	return rooms;
}
/* HALO2_PORT_VULKAN_TEXTURE_BYTES (port_vk_texture_bytes_on in texel_formats.h): 1 allows images of
   bytes, 0 disables them in the exact way, -1 not read yet */
static int port_vk_texture_bytes_mode = -1;
/* HALO2_PORT_VULKAN_TEXTURE_FOURS (port_vk_texture_fours_on in texel_formats.h): unset or 1 allows
   fours with fixed state where byte images are off, 0 disables them, -1 not read yet */
static int port_vk_texture_fours_mode = -1;
#define PORT_VK_FOURS 0x110u             /* texel_bytes of an image of fours: its low byte the bytes a texel */

static DWORD port_vk_texel_size(DWORD texel_bytes)
{
	return texel_bytes & 0xff;
}
/* for the notes: textures compared with the copy kept from their last
   filling, of them those whose bytes had changed (the image is filled
   again), and those not compared, as they were already in the memory's
   epoch */
static unsigned long port_vk_compare_count[3];

static VkSampler port_vk_the_sampler;    /* every stage's default (draw_states.h) */

/* These pass numbers are part of the pipeline key saved with each shape. */
enum { PORT_VK_PASS_COLOR, PORT_VK_PASS_COLOR_DEPTH, PORT_VK_PASS_DEPTH, PORT_VK_PASS_STENCIL_BYTES };
/* The kind of a draw's pass: into the stencil bytes' image, into the depth image alone, or into a color image with a depth
   image beside it or without one. */
static int port_vk_pass_kind(int stencil_bytes, int depth_only, int has_depth)
{
	return stencil_bytes ? PORT_VK_PASS_STENCIL_BYTES : depth_only ? PORT_VK_PASS_DEPTH :
		has_depth ? PORT_VK_PASS_COLOR_DEPTH : PORT_VK_PASS_COLOR;
}

/* a pipeline's shape and state */
struct port_vulkan_pipeline_key
{
	int shader;                          /* its entry in port_vk_shaders */
	int pass;                            /* PORT_VK_PASS_* */
	uint32_t write, blend, source, destination, operation;
	uint32_t depth_test, depth_write, depth_compare;
	uint32_t stencil, stencil_compare, stencil_fail, stencil_depth_fail, stencil_pass;
};
struct port_vulkan_pipeline
{
	struct port_vulkan_pipeline_key key;
	VkPipeline pipeline;
	int made;
	/* Submission number, second and present (port_vk_pipelines_give_back).
	   A level match refreshes the last two. A failed build updates the time. */
	uint64_t number, second, shown;
	int stands;                          /* not made yet, its draws use its open shape's (port_vk_pipeline_open) */
	int refused;                         /* failed builds at draw time (PORT_VK_REFUSED_MOST) */
	int drawn;                           /* its place in port_vk_drawn and one more; 0 none */
};
static struct port_vulkan_pipeline *port_vk_pipeline_table;
static int port_vk_pipeline_last;        /* the entry the last lookup gave */
static int port_vk_pipeline_count;
/* the pipelines' keys' hashes (as the shapes' in shaders.h) */
static uint32_t port_vk_pipeline_hashes[PORT_VULKAN_PIPELINES];

static int port_vk_pixel_drawing;        /* 0 not tried yet, 1 ready, -1 failed */
static VkBuffer port_vk_uniform_buffer;
static VkDeviceMemory port_vk_uniform_memory;
static unsigned char *port_vk_uniform_bytes;
static unsigned port_vk_uniform_used;
static VkDescriptorPool port_vk_descriptor_pools[PORT_VULKAN_SUBMITS];   /* one for each part */
static VkBuffer port_vk_texture_staging;
static VkDeviceMemory port_vk_texture_staging_memory;
static unsigned char *port_vk_texture_staging_bytes;
static size_t port_vk_texture_staging_used;

/* each part's descriptor sets, one for each uniform slot, made the first time the slot is used and
   kept. (llvmpipe maps a page to make a set and unmaps it when the pool is reset: two system calls
   for every draw.) A set is written again whenever its slot is (port_vk_pixel_set), which is only
   once the card has finished the commands that read the slot before. The two buffers' descriptors
   never change for a slot and are written when the set is made. Each time the slot is filled, every
   stage gets a texture, port_vk_nothing for an unused stage (draw_sets.h). An attachment binding the
   draw leaves alone may keep what an earlier draw wrote. Its shader does not read it */
static VkDescriptorSet port_vk_slot_sets[PORT_VULKAN_SUBMITS][PORT_VULKAN_UNIFORM_SLOTS];

/* the uniform slots and the textures' staging from the start: after a wait
   for everything, and when the other command buffer, with its own part,
   takes the next commands */
static void port_vk_pixel_flushed(void)
{
	port_vk_uniform_used = 0;
	port_vk_texture_staging_used = 0;
}

/* a buffer in the PC's memory, mapped: for the processor to write in order and the card to read,
   for both to do both, or for the processor to read what the card wrote (call port_vk_to_read first,
   memory.h). 0, and nothing
   left of it, where there is no room */
static int port_vk_host_buffer(VkDeviceSize size, VkFlags usage, int use, VkBuffer *buffer, VkDeviceMemory *memory,
	unsigned char **bytes)
{
	VkMemoryRequirements requirements;
	void *mapped = NULL;
	*memory = VK_NULL_HANDLE;
	if (!port_vk_create_buffer(size, usage, buffer, &requirements))
		return 0;
	if (!(use != PORT_VK_FOR_CARD ? port_vk_allocate_read(&requirements, use == PORT_VK_FOR_PROCESSOR, memory) :
		port_vk_allocate(&requirements, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, memory)) ||
		!port_vk_bind_and_map(*buffer, *memory, VK_WHOLE_SIZE, &mapped))
	{
		PORT_VK_DESTROY_AND_CLEAR(vkDestroyBuffer, *buffer);
		PORT_VK_DESTROY_AND_CLEAR(vkFreeMemory, *memory);
		return 0;
	}
	*bytes = mapped;
	return 1;
}

static int port_vk_float_linear;

/* Can a shader sample an image of this format in the card's own layout? */
static int port_vk_can_sample(uint32_t format)
{
	VkFormatProperties properties = { 0 };
	vkGetPhysicalDeviceFormatProperties(port_vk_physical, format, &properties);
	if (format == VK_FORMAT_R32G32B32A32_SFLOAT)
		port_vk_float_linear = (properties.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT) != 0;
	return (properties.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT) != 0;
}

static void port_vk_shapes_begin(void);

/* port_vk_pixel_draw_ready prepares the pipeline table, uniform buffer, descriptor pools
   and texture staging ring the first time a draw or advance preparation of shapes needs them.
   The caller holds the lock. The function returns 1 when the pixel stage is ready.
   Textures may need four floats per texel. A host device that cannot read that format
   leaves the pixel stage to the software path. */
static int port_vk_pixel_draw_ready(void)
{
	VkDescriptorPoolSize sizes[4];
	VkDescriptorPoolCreateInfo pool_info;
	if (port_vk_pixel_drawing)
		return port_vk_pixel_drawing > 0;
	port_vk_pixel_drawing = -1;
	if (!port_vk_pixel_start() || !port_vk_drawing_ready())
		return 0;
	if (!port_vk_can_sample(VK_FORMAT_R32G32B32A32_SFLOAT))
	{
		port_graphics_note("graphics: the host device cannot read textures of four floats a texel: the pixel stage "
			"stays in the software path");
		return 0;
	}
	/* the images of bytes and of fours (port_vk_texture_divisors),
	   each where the host device reads its format */
	if (!port_vk_can_sample(VK_FORMAT_R8G8B8A8_UNORM))
		port_vk_texture_bytes_mode = 0;
	if (!port_vk_can_sample(VK_FORMAT_R32G32B32A32_SINT))
		port_vk_texture_fours_mode = 0;
	port_vk_pipeline_table = calloc(PORT_VULKAN_PIPELINES, sizeof(*port_vk_pipeline_table));
	if (!port_vk_pipeline_table ||
		!port_vk_host_buffer((VkDeviceSize)PORT_VULKAN_UNIFORM_SLOTS * PORT_VULKAN_UNIFORM_SLOT * PORT_VK_PARTS,
			VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, PORT_VK_FOR_CARD, &port_vk_uniform_buffer, &port_vk_uniform_memory,
			&port_vk_uniform_bytes) ||
		!port_vk_host_buffer((VkDeviceSize)PORT_VULKAN_STAGING_BYTES * PORT_VK_PARTS,
			VK_BUFFER_USAGE_TRANSFER_SRC_BIT, PORT_VK_FOR_CARD, &port_vk_texture_staging,
			&port_vk_texture_staging_memory, &port_vk_texture_staging_bytes))
	{
		port_graphics_note("graphics: no room for the pixel stage's buffers: it stays in the software path");
		return 0;
	}
	sizes[0].type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
	sizes[0].descriptorCount = PORT_VULKAN_UNIFORM_SLOTS * PORT_TEXTURE_STAGES;
	sizes[1].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
	sizes[1].descriptorCount = PORT_VULKAN_UNIFORM_SLOTS;
	sizes[2].type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
	sizes[2].descriptorCount = PORT_VULKAN_UNIFORM_SLOTS;
	sizes[3].type = VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT;
	sizes[3].descriptorCount = 2 * PORT_VULKAN_UNIFORM_SLOTS;   /* the color image's and the depth's */
	memset(&pool_info, 0, sizeof(pool_info));
	pool_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
	pool_info.maxSets = PORT_VULKAN_UNIFORM_SLOTS;
	pool_info.poolSizeCount = 4;
	pool_info.pPoolSizes = sizes;
	{
		int part;
		for (part = 0; part < PORT_VK_PARTS; part++)
			if (vkCreateDescriptorPool(port_vk_device, &pool_info, NULL, &port_vk_descriptor_pools[part]) != VK_SUCCESS)
			{
				port_graphics_note("graphics: no descriptor pool: the pixel stage stays in the software path");
				return 0;
			}
	}
	port_vk_pixel_drawing = 1;
	port_vk_shapes_begin();
	return 1;
}
