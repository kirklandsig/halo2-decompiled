/* port/graphics/vulkan/texture_memory.h: how many textures are kept, when one may go, and the blocks of memory they lie in */

/* ---- the pixel stage's textures ---- */

/* Whether a submission that is finished holds every command of the last draw
   that read it: nothing given since then reads it, so a submission still at
   work is no reason to wait. HALO2_PORT_VULKAN_TEXTURE_UNREAD=0: a
   texture unread for long is let go after the submission at work too, which
   on a card with a full frame to draw is most of that frame */
static int port_vk_texture_unread(struct port_vulkan_texture const *texture)
{
	static int asks = -1;
	int k;
	if (asks < 0)
	{
		char const *v = getenv("HALO2_PORT_VULKAN_TEXTURE_UNREAD");
		asks = !v || strcmp(v, "0") != 0;
	}
	for (k = 0; asks && k < PORT_VULKAN_SUBMITS; k++)
		if (!port_vk_pending[k] && port_vk_numbers[k] <= port_vk_finished && port_vk_draws_given[k] > texture->used_at)
			return 1;
	return 0;
}

/* a texture is let go once the draws that read it are finished,
   where before the host device finished everything given (port_vk_flush).
   The one let go is the one unread for longest, most often for many
   frames: then there is nothing to wait for. used_at is the last draw
   that read it. A draw's commands may go into two submissions (a ring's
   turn between them), so the submission's count of draws begun is
   compared, not its number when the texture was looked up: a draw before
   that count was over when the submission was given. A draw that is not
   (the current one, or one of the commands being recorded) still needs
   everything given and finished. */
static void port_vk_texture_settle(struct port_vulkan_texture const *texture)
{
	int k, last = -1;
	if (texture->used_at < port_vk_draws_given_last)
	{
		port_vk_finished_look();
		if (port_vk_texture_unread(texture))
		{
			port_vk_texture_lets[0]++;
			return;
		}
		for (k = 0; k < PORT_VULKAN_SUBMITS; k++)
			if (port_vk_pending[k] && port_vk_draws_given[k] > texture->used_at &&
				(last < 0 || port_vk_numbers[k] < port_vk_numbers[last]))
				last = k;
		if (last < 0 || port_vk_wait_number(port_vk_numbers[last]))
		{
			port_vk_texture_lets[last < 0 ? 0 : 1]++;
			return;
		}
	}
	port_vk_texture_lets[2]++;
	port_vk_flush(PORT_DRAIN_TEXTURE);
}

/* whether a draw not finished yet may still read the texture, asked of the
   fences anew: a software host device reads an image it let go without a
   complaint, so a wait left out shows in no picture (the last of the
   notes' counts, never above 0) */
static int port_vk_texture_read_yet(struct port_vulkan_texture const *texture)
{
	int k;
	if (port_vk_recording && texture->used_at >= port_vk_draws_given_last)
		return 1;
	for (k = 0; k < PORT_VULKAN_SUBMITS; k++)
		if (port_vk_pending[k] && port_vk_draws_given[k] >= texture->used_at &&
			vkGetFenceStatus(port_vk_device, port_vk_fences[k]) != VK_SUCCESS)
		{
			/* given with the draw in it, or a later one: the first that
			   holds all of it has to be finished */
			int j, whole = 0;
			for (j = 0; j < PORT_VULKAN_SUBMITS; j++)
				whole |= j != k && port_vk_numbers[j] < port_vk_numbers[k] && port_vk_draws_given[j] > texture->used_at;
			if (!whole)
				return 1;
		}
	return 0;
}

/* ---- the textures' memory ----

   A card's driver takes its time over a piece of memory, whatever the size
   (the system has a part in it), and a view with ninety new textures asked
   for ninety of them in a frame. So on a card the textures' images lie in
   blocks, each asked of the driver once, and a texture takes the first run
   of free units that is long enough. A block with nothing left in it goes
   back, but for one, so that a texture made and let go by turns asks for
   nothing. An image of more than a quarter of a block has a piece of its
   own, as everything has where the driver gives no block (the card's memory
   nearly full), and where the processor draws: there a piece costs little,
   and what is let go has to give the program its addresses back at once.
   HALO2_PORT_VULKAN_TEXTURE_BLOCKS: a block's megabytes, 1 to 64; 0, no
   blocks; unset, 32 on a card and 0 where the processor draws */
#define PORT_VK_BLOCKS 64
#define PORT_VK_BLOCK_UNIT 16384u
static struct port_vk_block
{
	VkDeviceMemory memory;               /* 0: none here */
	uint32_t kind;                       /* its kind of memory */
	unsigned units, taken;
	unsigned char *busy;                 /* a byte a unit */
} port_vk_blocks[PORT_VK_BLOCKS];
static int port_vk_block_megabytes = -1;         /* not read yet */
static uint64_t port_vk_block_refused;           /* the second the driver gave none (none is asked for in the next) */
static unsigned long port_vk_block_counts[3];    /* blocks asked for, given back, images put into them */
static uint64_t port_vk_second;

static int port_vk_block_size(void)
{
	if (port_vk_block_megabytes < 0)
	{
		char const *v = getenv("HALO2_PORT_VULKAN_TEXTURE_BLOCKS");
		port_vk_block_megabytes = v && *v >= '0' && *v <= '9' ? atoi(v) : port_vk_processor ? 0 : 32;
		if (port_vk_block_megabytes > 64)
			port_vk_block_megabytes = 64;
	}
	return port_vk_block_megabytes;
}

static void port_vk_block_free(struct port_vk_block *block)
{
	vkFreeMemory(port_vk_device, block->memory, NULL);
	free(block->busy);
	memset(block, 0, sizeof(*block));
	port_vk_block_counts[1]++;
}

/* the blocks with nothing in them go, but for so many */
static void port_vk_blocks_empty(int but)
{
	int i;
	for (i = 0; i < PORT_VK_BLOCKS; i++)
		if (port_vk_blocks[i].memory && !port_vk_blocks[i].taken && --but < 0)
			port_vk_block_free(&port_vk_blocks[i]);
}

static struct port_vk_block *port_vk_block_more(uint32_t kinds)
{
	struct port_vk_block *block = NULL;
	VkMemoryAllocateInfo info;
	uint32_t i;
	if (port_vk_block_refused == port_vk_second + 1)
		return NULL;
	for (i = 0; i < PORT_VK_BLOCKS && !block; i++)
		if (!port_vk_blocks[i].memory)
			block = &port_vk_blocks[i];
	if (!block)
		return NULL;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
	info.allocationSize = (VkDeviceSize)port_vk_block_size() << 20;
	block->units = (unsigned)(info.allocationSize / PORT_VK_BLOCK_UNIT);
	block->busy = calloc(block->units, 1);
	for (i = 0; block->busy && i < port_vk_memory.memoryTypeCount && i < 32; i++)
		if ((kinds & (1u << i)) && (port_vk_memory.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT))
		{
			info.memoryTypeIndex = block->kind = i;
			if (port_vk_piece(&info, &block->memory))
			{
				port_vk_block_counts[0]++;
				return block;
			}
		}
	free(block->busy);
	memset(block, 0, sizeof(*block));
	port_vk_block_refused = port_vk_second + 1;
	return NULL;
}

/* a place for a texture's image in a block: its units taken, the image put
   there; 0 where it has to have a piece of its own */
static int port_vk_block_take(struct port_vulkan_texture *texture, VkMemoryRequirements const *wanted)
{
	VkDeviceSize const most = (VkDeviceSize)port_vk_block_size() << 18;
	unsigned const units = (unsigned)((wanted->size + PORT_VK_BLOCK_UNIT - 1) / PORT_VK_BLOCK_UNIT);
	unsigned const step = wanted->alignment > PORT_VK_BLOCK_UNIT ? (unsigned)(wanted->alignment / PORT_VK_BLOCK_UNIT) : 1;
	struct port_vk_block *block;
	int i;
	if (!wanted->size || wanted->size > most)
		return 0;
	for (i = 0; i <= PORT_VK_BLOCKS; i++)
	{
		unsigned at = 0;
		block = i < PORT_VK_BLOCKS ? &port_vk_blocks[i] : port_vk_block_more(wanted->memoryTypeBits);
		if (!block)
			return 0;
		if (!block->memory || !(wanted->memoryTypeBits & (1u << block->kind)))
			continue;
		while (at + units <= block->units && block->units - block->taken >= units)
		{
			unsigned char const *in_way = memchr(block->busy + at, 1, units);
			if (!in_way)
			{
				memset(block->busy + at, 1, units);
				block->taken += units;
				texture->block = (unsigned)(block - port_vk_blocks) + 1;
				texture->block_at = at;
				texture->block_units = units;
				port_vk_block_counts[2]++;
				return vkBindImageMemory(port_vk_device, texture->image, block->memory, (VkDeviceSize)at * PORT_VK_BLOCK_UNIT) ==
					VK_SUCCESS;
			}
			at = ((unsigned)(in_way - block->busy) + step) / step * step;
		}
	}
	return 0;
}

/* its image is gone: its units are free again */
static void port_vk_block_leave(struct port_vulkan_texture *texture)
{
	struct port_vk_block *block = &port_vk_blocks[texture->block - 1];
	memset(block->busy + texture->block_at, 0, texture->block_units);
	block->taken -= texture->block_units;
	texture->block = 0;
	if (!block->taken)
		port_vk_blocks_empty(1);
}

void port_vulkan_block_counts(unsigned long counts[4])
{
	int i;
	pthread_mutex_lock(&port_vulkan_lock);
	memcpy(counts, port_vk_block_counts, sizeof(port_vk_block_counts));
	counts[3] = 0;
	for (i = 0; i < PORT_VK_BLOCKS; i++)
		counts[3] += port_vk_blocks[i].memory != 0;
	pthread_mutex_unlock(&port_vulkan_lock);
}

/* an image's memory counted with the textures' */
static void port_vk_texture_held(struct port_vulkan_texture const *texture)
{
	port_vk_texture_total += texture->bytes;
	if (port_vk_texture_total > port_vk_room_counts[0])
		port_vk_room_counts[0] = port_vk_texture_total;
}

static void port_vk_texture_destroy(struct port_vulkan_texture *texture)
{
	if (!texture->used)
		return;
	/* nothing recorded or not finished may still read it */
	port_vk_texture_settle(texture);
	port_vk_texture_lets[PORT_VULKAN_SETTLES] += (unsigned long)port_vk_texture_read_yet(texture);
	if (texture->view)
		vkDestroyImageView(port_vk_device, texture->view, NULL);
	if (texture->image && !texture->target)
		vkDestroyImage(port_vk_device, texture->image, NULL);
	if (texture->memory)
		vkFreeMemory(port_vk_device, texture->memory, NULL);
	if (texture->block)
		port_vk_block_leave(texture);
	port_vk_texture_total -= texture->bytes;
	free(texture->kept);
	memset(texture, 0, sizeof(*texture));
}

/* a render target's image goes: the textures read from it go first */
static void port_vk_textures_forget(struct port_vulkan_image const *image)
{
	int i;
	for (i = 0; i < port_vk_texture_top; i++)
		if (port_vk_textures[i].used && port_vk_textures[i].target == image)
			port_vk_texture_destroy(&port_vk_textures[i]);
}

/* the draws up to the last present, and up to the one before it (of the presents that had any: in a run that leaves frames
   out, HALO2_PORT_DRAW_FRAMES, most have none, and every texture of the view counted as unread at the start of each drawn
   frame) */
static uint64_t port_vk_draws_shown[2];
/* and up to each of the last seconds with a present, the newest
   first (port_vk_texture_over) */
#define PORT_VK_TEXTURE_SECONDS 10
static uint64_t port_vk_draws_second[PORT_VK_TEXTURE_SECONDS + 1];

/* every texture the draw at hand does not read (ALL), or that no draw has
   read since the present before the last, let go: 0 when there was none
   (port_vk_allocate; one that is being made has no memory yet) */
static int port_vk_textures_release(int all)
{
	int i, any = 0;
	for (i = 0; i < port_vk_texture_top; i++)
		if (port_vk_textures[i].used && (port_vk_textures[i].memory || port_vk_textures[i].block) &&
			port_vk_textures[i].used_at != port_vk_draw_now && (all || port_vk_textures[i].used_at <= port_vk_draws_shown[0]))
		{
			port_vk_texture_destroy(&port_vk_textures[i]);
			any = 1;
		}
	port_vk_blocks_empty(0);
	return any;
}

/* whether so many bytes of images are too many, with this one read
   longest ago */
static int port_vk_texture_over(size_t bytes, struct port_vulkan_texture const *oldest)
{
	size_t const unread = port_vk_texture_megabytes ? port_vk_texture_megabytes << 20 :
		port_vk_processor ? PORT_VULKAN_TEXTURE_BYTES_PROCESSOR : PORT_VULKAN_TEXTURE_BYTES;
	return bytes > PORT_VULKAN_TEXTURE_BYTES || (bytes > unread && oldest && oldest->used_at <= port_vk_draws_shown[0] &&
		oldest->used_at <= port_vk_draws_second[PORT_VK_TEXTURE_SECONDS]);
}

/* a room in the texture table for a texture of need bytes: the textures
   unread for longest go first (not one this draw reads) */
static struct port_vulkan_texture *port_vk_texture_room(size_t need, uint64_t draw)
{
	struct port_vulkan_texture *slot = NULL;
	int const rooms = port_vk_texture_rooms();
	int i;
	for (i = 0; i < rooms && !slot; i++)
		if (!port_vk_textures[i].used)
			slot = &port_vk_textures[i];
	if (slot && slot - port_vk_textures >= port_vk_texture_top)
		port_vk_texture_top = (int)(slot - port_vk_textures) + 1;
	for (;;)
	{
		struct port_vulkan_texture *oldest = NULL;
		for (i = 0; i < rooms; i++)
		{
			struct port_vulkan_texture *entry = &port_vk_textures[i];
			if (entry->used && entry->used_at != draw && (!oldest || entry->used_at < oldest->used_at))
				oldest = entry;
		}
		if (slot && !port_vk_texture_over(port_vk_texture_total + need, oldest))
			break;
		if (!oldest)
			return NULL;
		port_vk_room_counts[1]++;
		port_vk_texture_destroy(oldest);
		if (!slot)
			slot = oldest;
	}
	return slot;
}
