/* port/graphics/vulkan/memory.h: Allocates Vulkan memory and makes room when an
   allocation fails. Start at port_vk_allocate for the order in which it tries
   memory types and releases textures.
   When the processor draws, the driver uses the program's address space.
   Start at port_vulkan_room for the window's requests to test, reserve or
   release that space.
   Part of graphics_vulkan.c. */

static int port_vk_textures_release(int all);
static int port_vk_short;                /* the last call of port_vk_allocate failed */

/* Checks that host-visible memory has a usable address when the processor
   draws. Returns 1 without mapping on other devices or for memory the
   processor cannot see.
   In a 32-bit build the driver shares the 4 GB address space. It counts
   the bytes at allocation but looks for addresses only on the first mapping,
   by the port or, for an image, by the driver itself. With no addresses left,
   both calls can report success and give the system's failure address, with
   all bits set. A write there ends the game without a word.
   The test maps the memory at once and returns 0 on failure so the caller
   can give it back. */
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

/* Allocates memory and checks that it passes the mapping test.
   Returns 1 on success or 0 with *memory set to VK_NULL_HANDLE. */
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

/* Start an allocation request for this many bytes, with the memory type index at zero. */
PORT_VK_INLINE VkMemoryAllocateInfo port_vk_allocation_info(VkDeviceSize bytes)
{
	VkMemoryAllocateInfo info;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
	info.allocationSize = bytes;
	return info;
}

/* When enabled, the window's watch over the addresses (port/window/window_room.c)
   normally asks once a second whether a piece would still fit. If room runs short,
   it tries to end the game safely. Under Wine a Windows program cannot tell by
   itself, as the driver's memory does not come out of the part Windows programs
   are given. So where the processor draws the driver is asked, on the presenting
   thread during a present (port_vulkan_room) */
static VkDeviceMemory port_vk_room_held;         /* the piece held back for the end */
static unsigned long port_vk_room_asked[3];      /* questions, those that let something go first, those answered no */

/* Allocates the requested number of megabytes for the processor to access.
   Returns 1 with the allocation in *memory for the caller to free.
   Returns 0 with *memory set to VK_NULL_HANDLE on failure. */
static int port_vk_room_for(unsigned megabytes, VkDeviceMemory *memory)
{
	VkMemoryAllocateInfo info = port_vk_allocation_info((VkDeviceSize)megabytes << 20);
	while (info.memoryTypeIndex + 1 < port_vk_memory.memoryTypeCount &&
		!(port_vk_memory.memoryTypes[info.memoryTypeIndex].propertyFlags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT))
		info.memoryTypeIndex++;
	return port_vk_piece(&info, memory);
}
static int port_vk_room_make(void);

/* The window can call here without the backend's lock. Registering the
   callback can also request a reservation with that lock held. The program
   may end on another thread meanwhile. So the driver is asked, and the device goes
   (port_vk_release_device), with this lock held, and a device that is gone is
   not asked. It is taken with the backend's lock held or without, and that one
   never while this is held */
static pthread_mutex_t port_vk_room_lock = PTHREAD_MUTEX_INITIALIZER;

/* Tests whether the driver can allocate this many megabytes and immediately
   frees the allocation. Returns 0 only if allocation fails. If the device
   disappears before the lock is taken, there is nothing to test. */
static int port_vk_room_fits(unsigned megabytes)
{
	VkDeviceMemory memory;
	int fits = 1;
	pthread_mutex_lock(&port_vk_room_lock);
	if (port_vk_device)
	{
		fits = port_vk_room_for(megabytes, &memory);
		if (fits)
			vkFreeMemory(port_vk_device, memory, NULL);
	}
	pthread_mutex_unlock(&port_vk_room_lock);
	return fits;
}

/* Releases the old reservation. If HOLD is set, reserves this many
   megabytes in its place. Returns 0 only if the new allocation fails.
   Returns 1 if the device is already gone. */
static int port_vk_room_hold(int hold, unsigned megabytes)
{
	int held = 1;
	pthread_mutex_lock(&port_vk_room_lock);
	if (port_vk_device)
	{
		PORT_VK_DESTROY_AND_CLEAR(vkFreeMemory, port_vk_room_held);
		held = !hold || port_vk_room_for(megabytes, &port_vk_room_held);
	}
	pthread_mutex_unlock(&port_vk_room_lock);
	return held;
}

/* Answers the window's request to test, reserve or release memory.
   Returns 1 on success or when there is no processor device to ask.
   Returns 0 if the requested allocation fails. For a test, it tries
   again if the backend releases textures that no draw has read lately
   or frees empty memory blocks. */
int PORT_WINDOW_CALL port_vulkan_room(int what, unsigned megabytes)
{
	int fits;
	if (!port_vk_device || !port_vk_processor)
		return 1;
	if (what != PORT_WINDOW_ROOM_FITS)
		return port_vk_room_hold(what == PORT_WINDOW_ROOM_HOLD, megabytes);
	port_vk_room_asked[0]++;
	fits = port_vk_room_fits(megabytes);
	if (!fits && port_vk_room_make())
	{
		port_vk_room_asked[1]++;
		fits = port_vk_room_fits(megabytes);
	}
	if (!fits)
		port_vk_room_asked[2]++;
	return fits;
}

void port_vulkan_room_asks(unsigned long counts[3])
{
	memcpy(counts, port_vk_room_asked, sizeof(port_vk_room_asked));
}

/* Returns 1 if the resource and the device allow this memory type and it has every wanted property. */
PORT_VK_INLINE int port_vk_memory_eligible(VkMemoryRequirements const *requirements, uint32_t type,
	VkFlags wanted)
{
	return (requirements->memoryTypeBits & port_vk_kinds_usable & (1u << type)) &&
		(port_vk_memory.memoryTypes[type].propertyFlags & wanted) == wanted;
}

/* A piece of memory of a kind the requirements allow, with the properties wanted;
   0 where there is none to be had (port_vk_short). It is tried in this order:

   0. the kinds wanted,
   1. those again after freeing empty blocks and textures last read at or
      before the next-to-last Vulkan present with draws. Skipped frames do
      not count.
   2. for memory the processor need not see, any kind allowed (slower, the same
      pixels);
   3. the kinds wanted, after releasing empty blocks and every texture with
      its own allocation or space in a block except those this draw reads,
   4. any kind allowed, as in 2. Steps 1 and 3 need a prior match and a release.

   In this order, as a view that wants a little more than the card has would else
   make all of its textures again in every frame. Letting a texture go may give the
   commands recorded so far to the card, so port_vk_begin is called after this */
static int port_vk_allocate(VkMemoryRequirements const *requirements, VkFlags wanted, VkDeviceMemory *memory)
{
	VkMemoryAllocateInfo info = port_vk_allocation_info(requirements->size);
	uint32_t i;
	int pass, found = 0;
	port_vk_short = 0;
	for (pass = 0; pass < 5; pass++)
	{
		int const any = pass == 2 || pass == 4;
		if (any && (wanted & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT))
			continue;
		if ((pass == 1 || pass == 3) && (!found || !port_vk_textures_release(pass == 3)))
			continue;
		for (i = 0; i < port_vk_memory.memoryTypeCount && i < 32; i++)
			if (port_vk_memory_eligible(requirements, i, any ? 0 : wanted))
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

/* Memory for what the processor writes once, in order, and the card reads several
   times in the same frame (the corners): the card's own, where the processor sees
   it. The processor may see all or only part of that memory. From the PC's
   memory every read would have to cross to the card: the vertex shader's, and the
   fragment shader's at each pixel its cache has lost. The function tries
   once without freeing anything. It returns 0 if the processor draws,
   HALO2_PORT_VULKAN_CARD_WRITES is 0, or the card has no suitable memory
   type or no room in it. */
static int port_vk_allocate_written(VkMemoryRequirements const *requirements, VkDeviceMemory *memory)
{
	VkFlags const wanted = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT | VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
		VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
	char const *v = getenv("HALO2_PORT_VULKAN_CARD_WRITES");
	VkMemoryAllocateInfo info;
	uint32_t i;
	if (port_vk_processor || (v && !strcmp(v, "0")))
		return 0;
	info = port_vk_allocation_info(requirements->size);
	for (i = 0; i < port_vk_memory.memoryTypeCount && i < 32; i++)
		if (port_vk_memory_eligible(requirements, i, wanted))
		{
			info.memoryTypeIndex = i;
			return port_vk_piece(&info, memory);
		}
	return 0;
}

/* Allocates memory for the processor to read. Returns 1 with the allocation
   in *memory or 0 if no suitable allocation succeeds.
   Try cached, coherent memory first. If by_hand allows it and the driver
   supports both operations, try cached memory without requiring coherence.
   Finally, try coherent memory without requiring a cache.
   On many phones the processor reads coherent memory ten times as slowly,
   which costs several milliseconds per frame for the window. Cached memory
   on those phones lacks coherence. The processor and card need explicit
   calls to see each other's writes (port_vk_written and port_vk_to_read). */
static int port_vk_told_by_hand;         /* a piece of that kind was given */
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

/* Describes the whole allocation for a flush or invalidation. Callers map
   it through its end so the range needs no rounding to nonCoherentAtomSize. */
static VkMappedMemoryRange port_vk_all_of(VkDeviceMemory memory)
{
	VkMappedMemoryRange range;
	memset(&range, 0, sizeof(range));
	range.sType = VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE;
	range.memory = memory;
	range.size = VK_WHOLE_SIZE;
	return range;
}

/* Flushes what the processor wrote into this memory, so that the card can read it. Call it after the writes and before
   the card reads. It does nothing until port_vk_allocate_read has given memory that is told by hand */
static void port_vk_written(VkDeviceMemory memory)
{
	VkMappedMemoryRange const range = port_vk_all_of(memory);
	if (port_vk_told_by_hand)
		vkFlushMappedMemoryRanges(port_vk_device, 1, &range);
}

/* Invalidates the processor's view of this memory, so that it can read what the card wrote. Call it once the card is
   done and before the processor reads. Like port_vk_written, it does nothing until such memory was given */
static void port_vk_to_read(VkDeviceMemory memory)
{
	VkMappedMemoryRange const range = port_vk_all_of(memory);
	if (port_vk_told_by_hand)
		vkInvalidateMappedMemoryRanges(port_vk_device, 1, &range);
}
