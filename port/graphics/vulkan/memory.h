/* port/graphics/vulkan/memory.h: memory asked of the driver, and what is done when there is none */

/* ---- images ---- */

static int port_vk_textures_release(int all);
static int port_vk_short;                /* the last memory asked for was not to be had */

/* where the host device is the processor its memory is the program's own
   addresses, 4 GB for everything. The software driver counts a piece's bytes
   when it is allocated and looks for its addresses only when it is first
   mapped, by the port or, for an image, by the driver itself. With none left
   both calls say success and the bytes are at the system's own word for
   failure, all bits set: the next write there ended the game with no word.
   So a piece is asked for its addresses at once; one without them is given
   back and counts as not to be had */
static int port_vk_reached(VkDeviceMemory memory, VkDeviceSize size, VkFlags kind)
{
	void *bytes = NULL;
	if (!port_vk_processor || !(kind & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT))
		return 1;
	if (vkMapMemory(port_vk_device, memory, 0, size, 0, &bytes) != VK_SUCCESS || !bytes || bytes == (void *)(uintptr_t)-1)
		return 0;
	vkUnmapMemory(port_vk_device, memory);
	return 1;
}

/* a piece of a kind, with its addresses */
static int port_vk_piece(VkMemoryAllocateInfo const *info, VkDeviceMemory *memory)
{
	if (vkAllocateMemory(port_vk_device, info, NULL, memory) == VK_SUCCESS)
	{
		if (port_vk_reached(*memory, info->allocationSize, port_vk_memory.memoryTypes[info->memoryTypeIndex].propertyFlags))
			return 1;
		vkFreeMemory(port_vk_device, *memory, NULL);
	}
	*memory = VK_NULL_HANDLE;
	return 0;
}

/* The window's watch over the addresses (port/window/window_room.c) asks once a second whether a
   piece would still fit, and ends the game with a word to the player where nothing is lost. Under
   Wine a Windows program cannot tell by itself, as the driver's memory does not come out of the
   part Windows programs are given. So where the processor draws the driver is asked here, on the
   presenting thread between two presents. WHAT: whether a piece of so many megabytes fits, one held
   back for the end, that one let go. Before a no, what no draw has read lately goes and the driver
   is asked once more: a level left behind is no reason to end the game */
static VkDeviceMemory port_vk_room_held;
static unsigned long port_vk_room_asked[3];      /* questions, those that let something go first, those answered no */
static int port_vk_room_for(unsigned megabytes, VkDeviceMemory *memory)
{
	VkMemoryAllocateInfo info;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
	info.allocationSize = (VkDeviceSize)megabytes << 20;
	while (info.memoryTypeIndex + 1 < port_vk_memory.memoryTypeCount &&
		!(port_vk_memory.memoryTypes[info.memoryTypeIndex].propertyFlags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT))
		info.memoryTypeIndex++;
	return port_vk_piece(&info, memory);
}
static int port_vk_room_make(void);

int PORT_WINDOW_CALL port_vulkan_room(int what, unsigned megabytes)
{
	VkDeviceMemory memory;
	int fits;
	if (!port_vk_device || !port_vk_processor)
		return 1;
	if (what != PORT_WINDOW_ROOM_FITS)
	{
		if (port_vk_room_held)
			vkFreeMemory(port_vk_device, port_vk_room_held, NULL);
		port_vk_room_held = VK_NULL_HANDLE;
		return what == PORT_WINDOW_ROOM_LET_GO || port_vk_room_for(megabytes, &port_vk_room_held);
	}
	port_vk_room_asked[0]++;
	fits = port_vk_room_for(megabytes, &memory);
	if (!fits && port_vk_room_make())
	{
		port_vk_room_asked[1]++;
		fits = port_vk_room_for(megabytes, &memory);
	}
	if (fits)
		vkFreeMemory(port_vk_device, memory, NULL);
	else
		port_vk_room_asked[2]++;
	return fits;
}

void port_vulkan_room_asks(unsigned long counts[3])
{
	memcpy(counts, port_vk_room_asked, sizeof(port_vk_room_asked));
}

/* host memory of a kind the requirements allow, with the properties
   wanted (or, failing those, any kind allowed) */
static int port_vk_allocate(VkMemoryRequirements const *requirements, VkFlags wanted, VkDeviceMemory *memory)
{
	VkMemoryAllocateInfo info;
	uint32_t i;
	int pass, found = 0;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
	info.allocationSize = requirements->size;
	/* the kinds wanted; those again once the textures that no draw of this frame or of the last one
	   read are let go; then, for the card's own memory, any kind allowed (slower, the same pixels);
	   and only then every texture but this draw's goes, and both are tried once more. In this
	   order, as a view that wants a little more than the card has would else make all of its
	   textures again in every frame */
	port_vk_short = 0;
	for (pass = 0; pass < 5; pass++)
	{
		int const any = pass == 2 || pass == 4;
		if (any && (wanted & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT))
			continue;
		if ((pass == 1 || pass == 3) && (!found || !port_vk_textures_release(pass == 3)))
			continue;
		for (i = 0; i < port_vk_memory.memoryTypeCount && i < 32; i++)
			if ((requirements->memoryTypeBits & port_vk_kinds_usable & (1u << i)) &&
				(any || (port_vk_memory.memoryTypes[i].propertyFlags & wanted) == wanted))
			{
				found = 1;
				info.memoryTypeIndex = i;
				if (port_vk_piece(&info, memory))
					return 1;
			}
	}
	port_vk_short = 1;
	return 0;
}

/* for what the processor writes once, in order, and the card reads
   several times in the same frame: the card's own memory where the
   processor sees it, all of it on new PCs and a window of 256 MB on others.
   In the PC's memory each read of a corner (the vertex shader's, and the
   fragment shader's at every pixel its cache has lost) crossed to the card.
   One try, that lets nothing go for it; 0 where the card has no such kind
   or no room there, or HALO2_PORT_VULKAN_CARD_WRITES is 0 */
static int port_vk_allocate_written(VkMemoryRequirements const *requirements, VkDeviceMemory *memory)
{
	VkFlags const wanted = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT | VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
		VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
	char const *v = getenv("HALO2_PORT_VULKAN_CARD_WRITES");
	VkMemoryAllocateInfo info;
	uint32_t i;
	if (port_vk_processor || (v && !strcmp(v, "0")))
		return 0;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
	info.allocationSize = requirements->size;
	for (i = 0; i < port_vk_memory.memoryTypeCount && i < 32; i++)
		if ((requirements->memoryTypeBits & port_vk_kinds_usable & (1u << i)) && (port_vk_memory.memoryTypes[i].propertyFlags & wanted) == wanted)
		{
			info.memoryTypeIndex = i;
			return port_vk_piece(&info, memory);
		}
	return 0;
}

/* Memory the processor reads: a kind it reads quickly (cached). Many phones
   have a cached kind only where the two sides do not see each other's writes
   by themselves (it is not coherent), and their coherent kind is read ten
   times as slowly: a frame for the window then takes some ms to read. So
   where BY_HAND allows it such a kind is taken before that one, and each side
   is told by hand (port_vk_written, port_vk_to_read) */
static int port_vk_told_by_hand;
static int port_vk_allocate_read(VkMemoryRequirements const *requirements, int by_hand, VkDeviceMemory *memory)
{
	VkFlags const seen = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT, coherent = VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
	if (port_vk_allocate(requirements, seen | coherent | VK_MEMORY_PROPERTY_HOST_CACHED_BIT, memory))
		return 1;
	if (by_hand && vkFlushMappedMemoryRanges && vkInvalidateMappedMemoryRanges &&
		port_vk_allocate(requirements, seen | VK_MEMORY_PROPERTY_HOST_CACHED_BIT, memory))
	{
		port_vk_told_by_hand = 1;
		return 1;
	}
	return port_vk_allocate(requirements, seen | coherent, memory);
}

/* all of a piece. It has to be mapped to its end for that: a mapping that
   ends earlier must end on a step of the card's own (nonCoherentAtomSize) */
static VkMappedMemoryRange port_vk_all_of(VkDeviceMemory memory)
{
	VkMappedMemoryRange range;
	memset(&range, 0, sizeof(range));
	range.sType = VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE;
	range.memory = memory;
	range.size = VK_WHOLE_SIZE;
	return range;
}

/* the processor wrote in such memory, and the card is to read it */
static void port_vk_written(VkDeviceMemory memory)
{
	VkMappedMemoryRange const range = port_vk_all_of(memory);
	if (port_vk_told_by_hand)
		vkFlushMappedMemoryRanges(port_vk_device, 1, &range);
}

/* the card wrote there and is done, and the processor is to read it */
static void port_vk_to_read(VkDeviceMemory memory)
{
	VkMappedMemoryRange const range = port_vk_all_of(memory);
	if (port_vk_told_by_hand)
		vkInvalidateMappedMemoryRanges(port_vk_device, 1, &range);
}
