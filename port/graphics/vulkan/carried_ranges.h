/* port/graphics/vulkan/carried_ranges.h: which bytes of the console's memory the carry buffer holds in its
   place, and why there is such a buffer (shared_memory.h has what is done with it)

   ---- targets that share memory ----

   The game draws on several targets that lie over the same memory, one after another: on one level
   two of 160 by 120, two of 128 by 128 and a light's depth target of 512 by 512, all in every
   frame.

   An image stays for each of these shapes. It is parked (it holds nothing) while another target is
   over its memory, and is filled anew when its own target comes back. What it drew goes on to the
   next target on the card, without a wait, through the carry buffer: 64 MB that stand for the
   console's memory, byte for byte at the same offsets. A parked image's pixels are copied to where
   the memory would have them (port_vk_image_park), and those bytes are noted as carried: the buffer
   has them, the memory does not yet. An image filled over carried bytes takes them from the buffer,
   and the rest from the memory through the buffer (port_vk_upload_carried), so it holds what the
   memory would hold, whatever the two shapes are. Depth buffers and swizzled targets are carried
   too, where the card runs compute shaders beside its draws; without them such an image is copied
   back to the memory, with a wait.

   The carried bytes come to the memory (port_vk_carry_settle, a wait) before the game reads or
   writes them there: a lock, the surface found within a texture, a draw or clear the software path
   takes, a texture read from that memory. They are dropped when the memory is handed on
   (port_vulkan_handed_on) or when an image over them is copied back, as its pixels are newer. A
   target whose first use is a clear of all of it is not filled at all. The check
   (HALO2_PORT_GRAPHICS_CHECK) carries nothing: its images are never ahead of the memory. */

#define PORT_VULKAN_CARRY_BYTES 0x4000000u
#define PORT_VULKAN_CARRY_REACH 0x400000u   /* how far from an address a surface of unknown size is taken to reach */

/* physical addresses, up to END and not with it. The ranges of a set neither overlap nor touch */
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
static struct port_vk_ranges port_vk_carry_busy;  /* the buffer's bytes that commands recorded and not yet
                                                     finished read or write */
static int port_vk_carry_all_busy;                /* more of them than the table holds: any byte may be busy */

/* what is counted for the notes (port_vulkan_carry_counts, in this order) */
enum
{
	PORT_CARRY_PARKED,      /* images parked with their pixels carried */
	PORT_CARRY_FILLED,      /* images filled over carried bytes */
	PORT_CARRY_SETTLED,     /* times carried bytes came to the memory, each a wait */
	PORT_CARRY_REUSED,      /* parked images taken up again */
	PORT_CARRY_CLEARED,     /* targets not filled, as their first use cleared all of them */
	PORT_CARRY_SNAPSHOTS,   /* copies of a target for a draw into it that reads it (port_vk_target_snapshot) */
	PORT_CARRY_TURNS,       /* times a ring's part was used up and the commands went on (port_vk_ring_turn) */
	PORT_CARRY_COUNTS
};
static unsigned long port_vk_carry_count[PORT_CARRY_COUNTS];

/* whether any byte of start to end is in the set */
static int port_vk_ranges_touch(struct port_vk_ranges const *set, DWORD start, DWORD end)
{
	int i;
	for (i = 0; i < set->count; i++)
		if (set->at[i].start < end && start < set->at[i].end)
			return 1;
	return 0;
}

/* start to end joins the set, merged with the ranges it overlaps or
   touches; 0 (the set unchanged) when the table is full */
static int port_vk_ranges_add(struct port_vk_ranges *set, DWORD start, DWORD end)
{
	int i, merges = 0;
	if (start >= end)
		return 1;
	for (i = 0; i < set->count; i++)
		if (set->at[i].start <= end && start <= set->at[i].end)
			merges++;
	if (!merges && set->count >= PORT_VULKAN_RANGES)
		return 0;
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
	set->at[set->count].start = start;
	set->at[set->count].end = end;
	set->count++;
	return 1;
}

/* start to end leaves the set. A range it cuts in two needs a place more: with
   the table full its second part is lost, so a caller that may cut one makes
   room first (port_vk_copy_back) */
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

/* a command just recorded reads or writes the buffer's bytes start to end */
static void port_vk_carry_busy_add(DWORD start, DWORD end)
{
	if (!port_vk_ranges_add(&port_vk_carry_busy, start, end))
		port_vk_carry_all_busy = 1;
}
