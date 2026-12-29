/* port/graphics/vulkan/texture_memory.h manages the texture table and the memory behind its images.
   Part of graphics_vulkan.c.

   Start at port_vk_texture_room. It makes room by removing the least recently read texture first.
   A failed allocation can make port_vk_textures_release remove many textures. Both protect the
   current draw's textures and wait for the card before freeing them. The draw number in used_at
   records the last read. See port_vk_block_take for how an image gets space in a shared block. */

/* ---- when a texture may go ---- */

/* Returns 1 if a finished submission proves that the card has finished
   every draw that read the texture. Later submissions may still be running.
   A draw can span submissions, so the draw count at submission must be
   greater than the number of the last draw that read the texture.
   With HALO2_PORT_VULKAN_TEXTURE_UNREAD=0 this function always returns 0.
   The caller then looks for the earliest pending submission whose draw
   count exceeds the texture's last draw. If it finds none, it can still
   skip the wait. Otherwise the wait can take most of a frame on a card
   with a full frame to draw. */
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

/* Waits for the card to finish reading a texture before it is destroyed.
   Usually the last read was many frames ago and there is no need to wait.
   A full ring buffer can split a draw across two submissions.
   port_vk_draws_given counts the draws that have begun at submission time.
   Only draws with smaller numbers are sure to be fully submitted.
   If necessary, wait for the earliest pending submission whose count exceeds
   the texture's last draw number. If that wait fails or the last read may
   still be in the commands being recorded, submit and wait for all work. */
static void port_vk_texture_settle(struct port_vulkan_texture const *texture)
{
	int k, earliest = -1;
	if (texture->used_at < port_vk_draws_given_last)
	{
		port_vk_finished_look();
		if (port_vk_texture_unread(texture))
		{
			port_vk_texture_lets[PORT_VK_WAITED_NONE]++;
			return;
		}
		for (k = 0; k < PORT_VULKAN_SUBMITS; k++)
			if (port_vk_pending[k] && port_vk_draws_given[k] > texture->used_at &&
				(earliest < 0 || port_vk_numbers[k] < port_vk_numbers[earliest]))
				earliest = k;
		if (earliest < 0 || port_vk_wait_number(port_vk_numbers[earliest]))
		{
			port_vk_texture_lets[earliest < 0 ? PORT_VK_WAITED_NONE : PORT_VK_WAITED_ONE]++;
			return;
		}
	}
	port_vk_texture_lets[PORT_VK_WAITED_ALL]++;
	port_vk_flush(PORT_DRAIN_TEXTURE);
}

/* A check of that wait: whether a draw that is not finished may still read the
   texture. It must be no, and the notes count each yes. A software driver reads
   an image that was let go without a complaint, so a wait left out would show in
   no picture */
static int port_vk_texture_may_still_be_read(struct port_vulkan_texture const *texture)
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

   A card's driver takes its time over each piece of memory, whatever the size,
   and a view may bring ninety new textures at once. So on a card the textures'
   images lie in blocks, each asked of the driver once, and a texture takes the
   first run of free units that is long enough. A block with nothing left in it
   goes back, but for one, so that a texture made and let go by turns asks for
   nothing. An image of more than a quarter of a block has a piece of its own.
   So has every image where the driver gives no block (the card's memory is
   nearly full), and where the processor draws: there a piece costs little, and
   what is let go has to give the program its addresses back at once.
   HALO2_PORT_VULKAN_TEXTURE_BLOCKS: a block's megabytes, 1 to 64; 0, no
   blocks; unset, 32 on a card and 0 where the processor draws */
#define PORT_VK_BLOCK_MAX_MB 64
#define PORT_VK_BLOCKS 64                /* the most blocks at a time */
#define PORT_VK_BLOCK_UNIT 16384u        /* the bytes of a unit */
static struct port_vk_block
{
	VkDeviceMemory memory;               /* 0: none here */
	uint32_t kind;                       /* its kind of memory */
	unsigned units, taken;
	unsigned char *busy;                 /* a byte a unit */
} port_vk_blocks[PORT_VK_BLOCKS];
static int port_vk_block_megabytes = -1;         /* not read yet */
static uint64_t port_vk_block_refused;           /* failed request's second plus 1, to skip retries in that same second */
enum { PORT_VK_BLOCKS_OBTAINED, PORT_VK_BLOCKS_FREED, PORT_VK_BLOCK_RESERVATIONS, PORT_VK_BLOCKS_HELD };
/* The final count, blocks still held, is computed from the table on request. */
static unsigned long port_vk_block_counts[PORT_VK_BLOCKS_HELD];
static uint64_t port_vk_second;                  /* the last present's second (pipelines.h) */

/* Return the configured block size in bytes, or zero when blocks are disabled. */
static VkDeviceSize port_vk_block_bytes(void)
{
	if (port_vk_block_megabytes < 0)
	{
		char const *v = getenv("HALO2_PORT_VULKAN_TEXTURE_BLOCKS");
		port_vk_block_megabytes = v && *v >= '0' && *v <= '9' ? atoi(v) : port_vk_processor ? 0 : 32;
		if (port_vk_block_megabytes > PORT_VK_BLOCK_MAX_MB)
			port_vk_block_megabytes = PORT_VK_BLOCK_MAX_MB;
	}
	return (VkDeviceSize)port_vk_block_megabytes << 20;
}

static void port_vk_block_free(struct port_vk_block *block)
{
	vkFreeMemory(port_vk_device, block->memory, NULL);
	free(block->busy);
	memset(block, 0, sizeof(*block));
	port_vk_block_counts[PORT_VK_BLOCKS_FREED]++;
}

/* frees the blocks with nothing in them, but for the first `keep` of them; says how many went */
static int port_vk_empty_blocks_free(int keep)
{
	int i, gone = 0;
	for (i = 0; i < PORT_VK_BLOCKS; i++)
		if (port_vk_blocks[i].memory && !port_vk_blocks[i].taken && --keep < 0)
		{
			port_vk_block_free(&port_vk_blocks[i]);
			gone++;
		}
	return gone;
}

/* one block more, of one of these kinds of memory; NULL where there is no place
   for it or the driver gives none */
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
	info.allocationSize = port_vk_block_bytes();
	block->units = (unsigned)(info.allocationSize / PORT_VK_BLOCK_UNIT);
	block->busy = calloc(block->units, 1);
	for (i = 0; block->busy && i < port_vk_memory.memoryTypeCount && i < 32; i++)
		if ((kinds & port_vk_kinds_usable & (1u << i)) &&
			(port_vk_memory.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT))
		{
			info.memoryTypeIndex = block->kind = i;
			if (port_vk_piece(&info, &block->memory))
			{
				port_vk_block_counts[PORT_VK_BLOCKS_OBTAINED]++;
				return block;
			}
		}
	free(block->busy);
	memset(block, 0, sizeof(*block));
	port_vk_block_refused = port_vk_second + 1;
	return NULL;
}

/* Reserves space in a block and binds the texture's image to it.
   On failure, a zero texture->block lets the caller try a separate
   allocation. A nonzero block means the bind failed after reservation. */
static int port_vk_block_take(struct port_vulkan_texture *texture, VkMemoryRequirements const *wanted)
{
	VkDeviceSize const most = port_vk_block_bytes() / 4;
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
			/* the first unit there that is taken: on behind it */
			unsigned char const *in_way = memchr(block->busy + at, 1, units);
			if (!in_way)
			{
				memset(block->busy + at, 1, units);
				block->taken += units;
				texture->block = (unsigned)(block - port_vk_blocks) + 1;
				texture->block_at = at;
				texture->block_units = units;
				port_vk_block_counts[PORT_VK_BLOCK_RESERVATIONS]++;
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
		port_vk_empty_blocks_free(1);
}

void port_vulkan_block_counts(unsigned long counts[4])
{
	int i;
	pthread_mutex_lock(&port_vulkan_lock);
	memcpy(counts, port_vk_block_counts, sizeof(port_vk_block_counts));
	counts[PORT_VK_BLOCKS_HELD] = 0;
	for (i = 0; i < PORT_VK_BLOCKS; i++)
		counts[PORT_VK_BLOCKS_HELD] += port_vk_blocks[i].memory != 0;
	pthread_mutex_unlock(&port_vulkan_lock);
}

/* Indices in port_vk_room_counts, reported after the table capacity and the number of slots reached. */
enum { PORT_VK_PEAK_TEXTURE_BYTES, PORT_VK_TEXTURES_EVICTED };

/* Add the image to the running total and record the peak in bytes. */
static void port_vk_texture_bytes_add(struct port_vulkan_texture const *texture)
{
	port_vk_texture_total += texture->bytes;
	if (port_vk_texture_total > port_vk_room_counts[PORT_VK_PEAK_TEXTURE_BYTES])
		port_vk_room_counts[PORT_VK_PEAK_TEXTURE_BYTES] = port_vk_texture_total;
}

static void port_vk_texture_destroy(struct port_vulkan_texture *texture)
{
	if (!texture->used)
		return;
	/* nothing recorded or not finished may still read it */
	port_vk_texture_settle(texture);
	port_vk_texture_lets[PORT_VULKAN_SETTLES] += (unsigned long)port_vk_texture_may_still_be_read(texture);
	PORT_VK_DESTROY_AND_CLEAR(vkDestroyImageView, texture->view);
	if (!texture->target)   /* A target owns its image even when a texture uses it. */
		PORT_VK_DESTROY_AND_CLEAR(vkDestroyImage, texture->image);
	PORT_VK_DESTROY_AND_CLEAR(vkFreeMemory, texture->memory);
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

/* ---- which one goes ---- */

/* The count of draws at the present before the last ([0]) and at the last ([1]), of the presents that had any. In a run
   that leaves frames out (HALO2_PORT_DRAW_FRAMES) most have none: with those too, every texture of the view would look
   unread at the start of each drawn frame */
static uint64_t port_vk_draws_shown[2];
/* and at the first present of each of the last seconds that had one, the newest first */
#define PORT_VK_TEXTURE_SECONDS 10
static uint64_t port_vk_draws_second[PORT_VK_TEXTURE_SECONDS + 1];

/* Frees texture memory for port_vk_allocate. Returns 0 if nothing goes.
   Only textures with their own allocation or a reservation in a block
   can go. A texture under construction has no memory yet.
   Always keep textures the current draw reads. Unless all is set, also
   keep those read since the next-to-last present that had draws.
   Free every block that is empty afterward. */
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
	any += port_vk_empty_blocks_free(0);
	return any;
}

/* Returns 1 if the proposed total of image bytes calls for eviction.
   Above the hard limit, age does not matter. Above the lower limit alone,
   the oldest candidate must pass two tests. Its last read must be at or
   before the next-to-last present with draws. It must also be at or before
   the first present of the tenth previous second with a present. */
static int port_vk_texture_over(size_t bytes, struct port_vulkan_texture const *oldest)
{
	size_t const soft_limit_bytes = port_vk_texture_megabytes ? port_vk_texture_megabytes << 20 :
		port_vk_processor ? PORT_VULKAN_TEXTURE_BYTES_PROCESSOR : PORT_VULKAN_TEXTURE_BYTES;
	return bytes > PORT_VULKAN_TEXTURE_BYTES || (bytes > soft_limit_bytes && oldest &&
		oldest->used_at <= port_vk_draws_shown[0] &&
		oldest->used_at <= port_vk_draws_second[PORT_VK_TEXTURE_SECONDS]);
}

/* a place in the texture table for a texture of need bytes: those unread for
   longest go for it, but none that this draw reads. NULL when that is not
   enough */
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
		port_vk_room_counts[PORT_VK_TEXTURES_EVICTED]++;
		port_vk_texture_destroy(oldest);
		if (!slot)
			slot = oldest;
	}
	/* (what went was waited for, and a card may be found to hang in that wait: nothing more is asked of it) */
	return port_vk_hung ? NULL : slot;
}
