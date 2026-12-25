/* port/graphics/vulkan/compared_pages.h: the 4,096-byte pages of the video memory that a compared texture may lie in,
   a bit each, so a busy test of other memory need not look through the textures (counts.h's port_vulkan_memory_marked;
   the game's memory pools ask every block at each allocation). Kept: a texture whose compared_epoch is not 0 has the
   bit of every page of the video memory that its kept range or its palette touches. Set where the epoch is set
   (textures.h), taken back where a test has cleared the epoch of every texture of a page; a bit left set only costs a
   look. Under port_vulkan_lock. HALO2_PORT_BUSY_PAGES=0: every test looks through the textures, as before */
#define PORT_VK_PAGE 4096u
#define PORT_VK_PAGE_WORDS (PORT_VIDEO_PHYSICAL_END / PORT_VK_PAGE / 64)
static uint64_t port_vk_compared_pages[PORT_VK_PAGE_WORDS];

/* the part of LOW to HIGH within the video memory, as offsets into it; 1 when that is all of it, and not nothing */
static int port_vk_video_part(void const *low, void const *high, size_t *from, size_t *to)
{
	uintptr_t const base = (uintptr_t)port_video_pointer(0), end = base + PORT_VIDEO_PHYSICAL_END;
	uintptr_t const a = (uintptr_t)low, b = (uintptr_t)high;
	*from = (a < base ? base : a > end ? end : a) - base;
	*to = (b < base ? base : b > end ? end : b) - base;
	return a >= base && b <= end && a < b;
}

/* the bits of the pages FIRST to before PAST: set (op 1), cleared (op 2); whether any was set */
static int port_vk_pages(size_t first, size_t past, int op)
{
	uint64_t any = 0;
	size_t page;
	for (page = first; page < past; page = (page | 63) + 1)
	{
		uint64_t mask = ~(uint64_t)0 << (page & 63);
		if (past - (page & ~(size_t)63) < 64)
			mask &= ~(~(uint64_t)0 << (past & 63));
		any |= port_vk_compared_pages[page / 64] & mask;
		if (op == 1)
			port_vk_compared_pages[page / 64] |= mask;
		if (op == 2)
			port_vk_compared_pages[page / 64] &= ~mask;
	}
	return any != 0;
}

/* a compared texture's BYTES from LOW: every page they touch */
static void port_vk_pages_compared(void const *low, size_t bytes)
{
	size_t from, to;
	port_vk_video_part(low, (char const *)low + (bytes ? bytes : 1), &from, &to);
	if (from < to)
		port_vk_pages(from / PORT_VK_PAGE, (to - 1) / PORT_VK_PAGE + 1, 1);
}

static int port_vk_busy_pages(void)
{
	static int on = -1;
	if (on < 0)
	{
		char const *asked = getenv("HALO2_PORT_BUSY_PAGES");
		on = !asked || strcmp(asked, "0") != 0;
	}
	return on;
}
