/* port/graphics/vulkan/carried_ranges.h: which bytes of the console's memory the carry buffer holds in its
   place, and why there is such a buffer (shared_memory.h has what is done with it).
   Part of graphics_vulkan.c.

   ---- targets that share memory ----

   The game draws on several targets that lie over the same memory, one after another: on one level
   two of 160 by 120, two of 128 by 128 and a light's depth target of 512 by 512, all in every
   frame.

   Keep an image for each target shape. When another target takes over its memory, park the
   old image and refill it when its target returns. The 64 MB carry buffer uses the same byte
   offsets as console memory, so targets of different shapes can exchange pixels on the card.

   When the image has newer pixels, port_vk_image_park copies them to the carry buffer if it can.
   The carried ranges mark bytes that are newer in the buffer than in console memory.
   port_vk_upload_carried fills gaps from console memory before copying the buffer to the next image.
   Carrying depth or swizzled pixels requires compute shaders. If an image cannot be carried,
   the host tries to copy the pixels back to console memory. A successful copy requires a wait for the card.
   The image is parked even if the copy fails.

   Before the game reads or writes carried bytes, the host tries to copy them back to memory
   (port_vk_carry_settle, which waits if needed). This applies to a lock, a surface found within a texture,
   a draw or clear the software path takes, or a texture read from that memory.
   The carried bytes are dropped when the memory is handed on
   (port_vulkan_handed_on) or when an image over them is copied back, as its pixels are newer. A
   target whose first use is a clear of all of it needs no fill outside the check. The check
   (HALO2_PORT_GRAPHICS_CHECK) carries nothing: its images are never ahead of the memory. */

#define PORT_VULKAN_CARRY_BYTES 0x4000000u
#define PORT_VULKAN_CARRY_REACH 0x400000u   /* how far from an address a surface of unknown size is taken to reach */

/* Each range contains physical addresses [start, end). Ranges in a set never overlap or touch. */
struct port_vk_range
{
	DWORD start, end;
};
#define PORT_VULKAN_RANGES 64
struct port_vk_ranges
{
	int count;
	struct port_vk_range at[PORT_VULKAN_RANGES];
};

static int port_vk_carry_state;           /* 0 not tried yet, 1 made, -1 none */
static VkBuffer port_vk_carry;
static VkDeviceMemory port_vk_carry_memory;
static unsigned char *port_vk_carry_bytes;
static struct port_vk_ranges port_vk_carried;     /* the bytes the buffer has and the memory lacks */
static struct port_vk_ranges port_vk_carry_busy;  /* bytes that unfinished commands may read or write */
static int port_vk_carry_all_busy;                /* the ranges overflowed the table, so treat every byte as busy */

/* what is counted for the notes (port_vulkan_carry_counts, in this order) */
enum
{
	PORT_CARRY_PARKED,      /* colour images parked with pixels carried, including swizzled ones */
	PORT_CARRY_FILLED,      /* images filled over carried bytes */
	PORT_CARRY_SETTLED,     /* times carried bytes came to the memory, with a wait if needed */
	PORT_CARRY_REUSED,      /* parked images taken up again */
	PORT_CARRY_CLEARED,     /* full clears that skip a fill from memory or the carry buffer */
	PORT_CARRY_SNAPSHOTS,   /* copies of a target for a draw into it that reads it (port_vk_target_snapshot) */
	PORT_CARRY_TURNS,       /* attempts to submit without waiting when a ring part fills (port_vk_ring_turn) */
	PORT_CARRY_COUNTS
};
static unsigned long port_vk_carry_count[PORT_CARRY_COUNTS];

/* Tests whether [start, end) overlaps a stored range. The caller must supply
   a nonempty range. Adjacent ranges share no bytes. */
static int port_vk_ranges_overlap(struct port_vk_ranges const *set, DWORD start, DWORD end)
{
	int i;
	for (i = 0; i < set->count; i++)
		if (set->at[i].start < end && start < set->at[i].end)
			return 1;
	return 0;
}

/* Adds [start, end) to the set, merging overlapping and adjacent ranges.
   Returns 0 without changing the set only if a new entry is needed and the table is full. */
static int port_vk_ranges_add(struct port_vk_ranges *set, DWORD start, DWORD end)
{
	int i;
	if (start >= end)
		return 1;
	for (i = 0; i < set->count;)
	{
		if (set->at[i].start <= end && start <= set->at[i].end)
		{
			if (set->at[i].start < start)
				start = set->at[i].start;
			if (set->at[i].end > end)
				end = set->at[i].end;
			set->at[i] = set->at[--set->count];
		}
		else
			i++;
	}
	/* Still full means nothing merged, so failure leaves the set unchanged. */
	if (set->count >= PORT_VULKAN_RANGES)
		return 0;
	set->at[set->count].start = start;
	set->at[set->count].end = end;
	set->count++;
	return 1;
}

/* Removes the nonempty range [start, end) from the set. A stored range that
   extends past both ends splits in two. The upper part is lost if the table
   has no free entry. In shared_memory.h, port_vk_carry_split_room tries to
   make room first. If its wait fails, port_vk_copy_back stops, but
   port_vk_carry_drop still removes the range. */
static void port_vk_ranges_remove(struct port_vk_ranges *set, DWORD start, DWORD end)
{
	int i;
	for (i = 0; i < set->count;)
	{
		struct port_vk_range r = set->at[i];
		if (r.end <= start || end <= r.start)
			i++;
		else if (r.start >= start && r.end <= end)
			set->at[i] = set->at[--set->count];
		else if (r.start < start && end < r.end)
		{
			set->at[i].end = start;
			if (set->count < PORT_VULKAN_RANGES)
			{
				set->at[set->count].start = end;
				set->at[set->count].end = r.end;
				set->count++;
			}
			i++;
		}
		else
		{
			if (r.start < start)
				set->at[i].end = start;
			else
				set->at[i].start = end;
			i++;
		}
	}
}

/* Marks the carry buffer's bytes [start, end) as busy until the backend waits for all outstanding commands.
   If the ranges no longer fit in the table, the whole buffer counts as busy. */
static void port_vk_carry_busy_add(DWORD start, DWORD end)
{
	if (!port_vk_ranges_add(&port_vk_carry_busy, start, end))
		port_vk_carry_all_busy = 1;
}
