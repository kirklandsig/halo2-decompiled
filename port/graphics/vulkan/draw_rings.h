/* port/graphics/vulkan/draw_rings.h: the pixel stage's own rings: uniform slots, descriptor sets, texels on their way to an image */

/* ---- the pixel stage's draws ----

   A draw through the pixel stage is drawn on the target's image by its shape's shader (shaders.h),
   with

   - its textures as images: every level of each, a cube map as six flat layers, a volume's slices as
     layers. The texels are the ones the software path's reader gives (port_sampler_decode);
   - one sampler for every stage (the nearest texel, the edges clamped): the shader fetches each texel
     whole and does the filter, the address modes and the border colour itself (graphics_shader_texture.c). It
     reads at the level of detail the software path works out, not at the card's own;
   - its constants (the program's, the fog colour, the coordinate scales, the alpha reference, the depth
     clip planes) in a uniform slot of its own;
   - one pipeline per shape and state, made when first needed; the blend colour and the stencil's
     reference and masks are set for the draw. Where the card reads its colour attachment in the order
     pixels are drawn (port_vk_blend_reads) the shader blends too, in the software path's steps: a card's
     blend unit rounds in its own way;
   - with a depth or stencil test, the depth buffer's image beside the colour image in one pass.

   Every such draw comes here first, so the depths a later equal-depth test compares were all
   written by one rasteriser. What the backend cannot take (a shader the driver refused, a texture
   larger than the staging ring, a target larger than the depth buffer or overlapping it) goes to
   the software path, counted by its reason. */

#define PORT_VULKAN_TEXTURES 1024                /* the most kept (port_vk_texture_rooms) */
#define PORT_VULKAN_TEXTURE_BYTES (768u << 20)   /* the texture images together, at most */
/* the same where the processor draws, whose memory is the program's own addresses: past this many
   bytes those textures go that no draw has read for ten seconds. What a view reads stays, up to the
   bound above: a level may read 700 MB, and with a lower bound for all they would be made again in
   every frame */
#define PORT_VULKAN_TEXTURE_BYTES_PROCESSOR (384u << 20)
#define PORT_VULKAN_STAGING_BYTES (32u << 20)    /* the ring the textures' texels pass through */
#define PORT_VULKAN_UNIFORM_SLOTS 4096           /* one for each draw that is not joined to the one before (like_draws.h):
                                                    four players' 4,600 draws of a frame take some 500 */
#define PORT_VULKAN_UNIFORM_SLOT 1024            /* PORT_U_VECTORS vectors of four floats (graphics_shader.h) and 8
                                                    of the stipple pattern's rows, rounded up to 256 bytes, the
                                                    largest alignment a host may ask of a slot */
#define PORT_VULKAN_PIPELINES 4096
/* a pixel stage triangle in the corners' buffer: its three corners (the place, the two colours,
   four coordinates, the fog factor, one over w, the place as the software path takes it) and its
   record (four levels of detail, its depth plane or its plane of 1/w, its first float, its flag,
   one over its area, the planes of each coordinate over w, the window z's plane):
   PORT_PIXEL_TRIANGLE_FLOATS */
#define PORT_VULKAN_TRIANGLE_FLOATS PORT_PIXEL_TRIANGLE_FLOATS
/* and one of the lighter way: its corners alone */
#define PORT_VULKAN_LIGHT_FLOATS (3 * PORT_PIXEL_CORNER_FLOATS)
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
	int volume;                          /* a volume: its slices as layers, depth of them at level 0 */
	DWORD depth;
	uint32_t layers;                     /* the image's layers: 6 a cube map, depth a volume, else 1 */
	uint64_t hash;
	unsigned char *kept;                 /* a copy of the bytes its image was filled from, which the
	                                        next draw compares with the memory (port_vk_texture_spans) in place
	                                        of the hash, */
	size_t kept_size;                    /* and their count */
	unsigned long compared_epoch;        /* the memory's epoch at which the kept copy was last found the
	                                        memory's bytes (compared, or filled); 0 none */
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
	int depth_colour;                    /* an image that holds the depth buffer's words as colour
	                                        bytes, made on the host device (port_vk_depth_colour) */
	int snapshot;                        /* an image of a render target's format that holds a copy of
	                                        a target, made on the host device for a draw into that target,
	                                        or, with levels, of the targets its levels are */
	struct port_vulkan_image const *snapshot_of;  /* the target it was last copied from (level 0's), */
	uint64_t snapshot_at;                /* and the draw it was copied for */
	unsigned long snapshot_changes;      /* and the target's change stamp then (the levels' latest) */
	int raw_depths;                      /* a shadow map's raw depths (a float a texel, read in all
	                                        four parts: port_vk_depth_colour) */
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
/* the textures kept. The fourth level reads more than 512; with room for
   fewer than a view reads, some are let go and made anew at every frame.
   HALO2_PORT_VULKAN_TEXTURE_ROOM: how many the backend keeps (8 to 1,024;
   unset, 1,024) and, after a comma, the megabytes of images past which
   those go that no draw has read lately (port_vk_texture_over). On a
   software host device their images lie in the game's own address space
   (about 1 MB each: a texel of an image of fours is 16 bytes); where that
   runs out the textures no draw needs are let go and the memory asked for
   again (port_vk_allocate). The table's loops go to port_vk_texture_top,
   past the last entry used so far. The counts for the notes: the most
   bytes of their images, those let go to make room for another */
static int port_vk_texture_top;
static unsigned long long port_vk_room_counts[2];

static size_t port_vk_texture_megabytes;         /* HALO2_PORT_VULKAN_TEXTURE_ROOM's, after its comma */
static int port_vk_texture_rooms(void)
{
	static int rooms = 0;
	if (!rooms)
	{
		char const *v = getenv("HALO2_PORT_VULKAN_TEXTURE_ROOM");
		char const *bytes = v ? strchr(v, ',') : NULL;
		rooms = v && *v ? atoi(v) : PORT_VULKAN_TEXTURES;
		port_vk_texture_megabytes = bytes ? strtoul(bytes + 1, NULL, 10) & 4095 : 0;
		rooms = rooms < 8 ? 8 : rooms > PORT_VULKAN_TEXTURES ? PORT_VULKAN_TEXTURES : rooms;
	}
	return rooms;
}
/* HALO2_PORT_VULKAN_TEXTURE_BYTES (port_vk_texture_bytes_on, below): 1 textures as images of bytes
   where they are whole numbers, 0 not; -1 not read yet */
static int port_vk_texture_bytes_mode = -1;
/* HALO2_PORT_VULKAN_TEXTURE_FOURS (port_vk_texture_fours_on, below): unset or 1 textures as images of
   fours where they are whole numbers, 0 not; -1 not read yet */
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

static VkSampler port_vk_the_sampler;    /* every stage's (draw_states.h) */

/* a pipeline's shape and state */
struct port_vulkan_pipeline_key
{
	int shader;                          /* its entry in port_vk_shaders */
	int pass;                            /* 0 the colour pass, 1 the pass with the depth buffer, 2 the depth
	                                        buffer's pass alone (no colour written) */
	uint32_t write, blend, source, destination, operation;
	uint32_t depth_test, depth_write, depth_compare;
	uint32_t stencil, stencil_compare, stencil_fail, stencil_depth_fail, stencil_pass;
};
struct port_vulkan_pipeline
{
	struct port_vulkan_pipeline_key key;
	VkPipeline pipeline;
	int made;
	/* the submission its last draw goes in, and that draw's
	   second and present (port_vk_pipelines_give_back) */
	uint64_t number, second, shown;
	int stands;                          /* not made yet, its draws use its open shape's (port_vk_pipeline_open) */
	int refused;                         /* how often the host device did not make it (PORT_VK_REFUSED_MOST) */
	int drawn;                           /* its place in port_vk_drawn and one more; 0 none */
};
static struct port_vulkan_pipeline *port_vk_pipeline_table;
static int port_vk_pipeline_last;        /* the entry the last lookup gave */
static int port_vk_pipeline_count;
/* the pipelines' keys' hashes (as the shapes', above) */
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
   never change for a slot and are written when the set is made; the textures and the attachments a
   draw reads are written at every draw. A binding a draw does not write keeps what an earlier draw
   wrote, and no shader reads one: graphics_shader_fragment.c declares a sampler for the stages a shape reads
   alone */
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
   for both to do both, or for the processor to read what the card wrote (memory.h). 0, and nothing
   left of it, where there is no room */
static int port_vk_host_buffer(VkDeviceSize size, VkFlags usage, int use, VkBuffer *buffer, VkDeviceMemory *memory,
	unsigned char **bytes)
{
	VkBufferCreateInfo info;
	VkMemoryRequirements requirements;
	void *mapped = NULL;
	*memory = VK_NULL_HANDLE;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
	info.size = size;
	info.usage = usage;
	info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
	if (vkCreateBuffer(port_vk_device, &info, NULL, buffer) != VK_SUCCESS)
		return 0;
	vkGetBufferMemoryRequirements(port_vk_device, *buffer, &requirements);
	if (!(use != PORT_VK_FOR_CARD ? port_vk_allocate_read(&requirements, use == PORT_VK_FOR_PROCESSOR, memory) :
		port_vk_allocate(&requirements, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, memory)) ||
		vkBindBufferMemory(port_vk_device, *buffer, *memory, 0) != VK_SUCCESS ||
		vkMapMemory(port_vk_device, *memory, 0, VK_WHOLE_SIZE, 0, &mapped) != VK_SUCCESS || !mapped)
	{
		PORT_VK_GO(vkDestroyBuffer, *buffer);
		PORT_VK_GO(vkFreeMemory, *memory);
		return 0;
	}
	*bytes = mapped;
	return 1;
}

/* what the pixel stage's draws need besides the shapes: the pipelines'
   table, the uniform buffer, the descriptor pool, the textures' staging
   ring and the pass with the depth buffer; the first time a draw needs
   them (the lock held). The textures are images of four floats a texel,
   each texel fetched whole (the shaders filter): a host device that
   cannot read that format leaves the pixel stage to the software path. */
static void port_vk_shapes_begin(void);

static int port_vk_pixel_draw_ready(void)
{
	VkFormatProperties properties;
	VkDescriptorPoolSize sizes[4];
	VkDescriptorPoolCreateInfo pool_info;
	VkFlags wanted = VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
	if (port_vk_pixel_drawing)
		return port_vk_pixel_drawing > 0;
	port_vk_pixel_drawing = -1;
	if (!port_vk_pixel_start() || !port_vk_drawing_ready())
		return 0;
	memset(&properties, 0, sizeof(properties));
	vkGetPhysicalDeviceFormatProperties(port_vk_physical, VK_FORMAT_R32G32B32A32_SFLOAT, &properties);
	if ((properties.optimalTilingFeatures & wanted) != wanted)
	{
		port_graphics_note("graphics: the host device cannot read textures of four floats a texel: the pixel stage "
			"stays in the software path");
		return 0;
	}
	/* the images of bytes (port_vk_texture_divisors), where
	   the host device reads them; else four floats for every texture */
	memset(&properties, 0, sizeof(properties));
	vkGetPhysicalDeviceFormatProperties(port_vk_physical, VK_FORMAT_R8G8B8A8_UNORM, &properties);
	if ((properties.optimalTilingFeatures & wanted) != wanted)
		port_vk_texture_bytes_mode = 0;
	memset(&properties, 0, sizeof(properties));
	vkGetPhysicalDeviceFormatProperties(port_vk_physical, VK_FORMAT_R32G32B32A32_SINT, &properties);
	if ((properties.optimalTilingFeatures & wanted) != wanted)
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
	sizes[3].descriptorCount = 2 * PORT_VULKAN_UNIFORM_SLOTS;   /* the colour image's and the depth's */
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
