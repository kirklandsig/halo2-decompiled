/* port/graphics/vulkan/compared_pages.h: which pages of the video memory a compared texture may lie in, a bit for each
   page of 4,096 bytes. A compared texture is one whose kept copy was last found or made the same as the memory
   (compared_epoch in draw_rings.h), so its draws in the same epoch need not compare it again. A busy test or a
   successful XPhysicalProtect on its memory ends that, as the game may write there then.
   The game's memory pools ask at each allocation of every block whether it is busy, and a busy test or XPhysicalProtect
   on memory without such a page need not look through the textures (textures.h's port_vulkan_memory_marked).
   Part of graphics_vulkan.c.

   The rule: a texture whose compared_epoch is not 0 has the bit of every page of the video memory that its kept range or
   its palette touches. The bits are set where the epoch is set (textures.h). They are cleared where port_vulkan_memory_marked
   has cleared the epoch of every texture on a page; one left set only costs a look. All of it is under port_vulkan_lock. */
#define PORT_VK_PAGE 4096u
#define PORT_VK_PAGE_WORDS (PORT_VIDEO_PHYSICAL_END / PORT_VK_PAGE / 64)
static uint64_t port_vk_compared_pages[PORT_VK_PAGE_WORDS];

/* The part of LOW to HIGH that lies in the video memory, as offsets into it (*from and *to are equal where there is
   none). 1 when the whole range lies there and is not empty */
static int port_vk_video_part(void const *low, void const *high, size_t *from, size_t *to)
{
	uintptr_t const base = (uintptr_t)port_video_pointer(0), end = base + PORT_VIDEO_PHYSICAL_END;
	uintptr_t const a = (uintptr_t)low, b = (uintptr_t)high;
	*from = (a < base ? base : a > end ? end : a) - base;
	*to = (b < base ? base : b > end ? end : b) - base;
	return a >= base && b <= end && a < b;
}

enum { PORT_VK_PAGES_LOOK, PORT_VK_PAGES_SET, PORT_VK_PAGES_CLEAR };
/* Tests, sets or clears the bits for pages from first up to but excluding past.
   A set bit tells port_vulkan_memory_marked that the page may hold a compared texture.
   Returns 1 if any of these bits was set before the operation. */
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
		if (op == PORT_VK_PAGES_SET)
			port_vk_compared_pages[page / 64] |= mask;
		if (op == PORT_VK_PAGES_CLEAR)
			port_vk_compared_pages[page / 64] &= ~mask;
	}
	return any != 0;
}

/* sets the bit of every page that these BYTES of a compared texture from LOW touch (0 bytes count as one) */
static void port_vk_pages_compared(void const *low, size_t bytes)
{
	size_t from, to;
	port_vk_video_part(low, (char const *)low + (bytes ? bytes : 1), &from, &to);
	if (from < to)
		port_vk_pages(from / PORT_VK_PAGE, (to - 1) / PORT_VK_PAGE + 1, PORT_VK_PAGES_SET);
}

/* Returns 1 if port_vulkan_memory_marked can skip the texture search when no page in the
   requested video memory range is marked. This is the default.
   HALO2_PORT_BUSY_PAGES=0 disables this shortcut for busy tests and XPhysicalProtect on known memory ranges. */
static int port_vk_busy_pages_wanted(void)
{
	static int on = -1;
	if (on < 0)
	{
		char const *asked = getenv("HALO2_PORT_BUSY_PAGES");
		on = !asked || strcmp(asked, "0") != 0;
	}
	return on;
}
