/* port/graphics/host/vulkan_watch_card.c simulates Vulkan cards for the backend's tests.
   Start with cards_read for the devices WATCH_CARDS lists. Start with made_cards for the card
   WATCH_CARD selects and its limits, features, formats, memory types and queue families.
   This file also creates and destroys instances and devices. See vkGetDeviceQueue for the point
   where the watch starts tracking a device as the open one. */

#include "vulkan_watch.h"

/* a kind of memory's properties: the card's own; the processor sees it; what it writes there is the card's at once; it
   reads it quickly; it is for targets that are never kept, which alone may lie there; it is for protected films, and a
   driver may list it for every image all the same */
enum { OWN = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, SEEN = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT,
	COHERENT = VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, CACHED = VK_MEMORY_PROPERTY_HOST_CACHED_BIT,
	NEVER_KEPT = VK_MEMORY_PROPERTY_LAZILY_ALLOCATED_BIT, PROTECTED = VK_MEMORY_PROPERTY_PROTECTED_BIT };
/* answers of the loader's and the drivers', kinds of device, formats, most unnamed in vulkan_api.h */
enum { NOT_STARTED = -3, NO_EXTENSION = -7, NO_FEATURE = -8, NO_DRIVER = -9, NO_FORMAT = -11 };
enum { DEVICE_OTHER = 0, DEVICE_VIRTUAL = 3 };
enum { FORMAT_DEPTH_24_ALONE = 125, FORMAT_DEPTH_16_STENCIL = 128 };

/* ---- the made-up cards and their memory ---- */

/* WATCH_CARD: the made-up cards. What each says is what public lists of the makers' drivers show for their usual cards
   (limits, features, formats, kinds of memory, queue families); nothing here was read off a card. Their vendor numbers
   are the makers' own, so that whatever tells cards apart by them does so here */
struct made_card const made_cards[MALI + 1] = {
	{ NULL, NULL, 0, 0, 0, NULL },
	{ "green", "watch green", 0x10de, 0x2484, VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU, "both,copies,computes" },
	{ "red", "watch red", 0x1002, 0x73bf, VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU, "both,computes,copies" },
	{ "blue", "watch blue", 0x8086, 0x9a49, VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU, "both" },
	{ "power", "watch power", 0x1010, 0x71061212, VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU, "both" },
	{ "adreno", "watch adreno", 0x5143, 0x43050a01, VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU, "both" },
	{ "mali", "watch mali", 0x13b5, 0xa8670000u, VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU, "both" },
};

/* the made-up card of this name; NO_CARD without one, and, with a word on the standard error, for one that is not here */
int card_named(char const *v)
{
	int k;
	for (k = 1; v && k <= MALI; k++)
		if (!strcmp(v, made_cards[k].word))
			return k;
	if (v && *v)
		fprintf(stderr, "vulkan_watch: WATCH_CARD is green, red, blue, power, adreno or mali\n");
	return NO_CARD;
}

static void kind_add(VkFlags flags, uint32_t heap)
{
	memory_kinds[memory_kind_count].flags = flags;
	memory_kinds[memory_kind_count++].heap = heap;
	if (heap >= heap_count)
		heap_count = heap + 1;
}

/* the kinds of memory played, each in the order its card lists them */
void kinds_set(void)
{
	uint32_t k, stale = 0;
	memory_kind_count = heap_count = 0;
	if (card_played == GREEN)
	{
		/* a kind with no property comes first; a window of 256 MB of the
		   card's memory that the processor writes */
		kind_add(0, 1);
		kind_add(OWN, 0);
		kind_add(SEEN | COHERENT, 1);
		kind_add(SEEN | COHERENT | CACHED, 1);
		kind_add(OWN | SEEN | COHERENT, 2);
		heap_mb[2] = 256;
	}
	else if (card_played == RED)
	{
		kind_add(OWN, 0);
		kind_add(SEEN | COHERENT, 1);
		kind_add(OWN | SEEN | COHERENT, 2);
		kind_add(SEEN | COHERENT | CACHED, 1);
		heap_mb[2] = 256;
	}
	else if (card_played == BLUE)
	{
		kind_add(OWN, 0);
		kind_add(OWN | SEEN | COHERENT, 0);
		kind_add(OWN | SEEN | COHERENT | CACHED, 0);
	}
	else if (card_played == POWER)
	{
		kind_add(OWN | NEVER_KEPT, 0);
		kind_add(OWN | SEEN | COHERENT, 0);
		kind_add(OWN | SEEN | COHERENT | CACHED, 0);
	}
	else if (card_played == ADRENO)
	{
		kind_add(OWN | PROTECTED, 0);
		kind_add(OWN, 0);
		kind_add(OWN | SEEN | COHERENT, 0);
		kind_add(OWN | SEEN | CACHED, 0);
		kind_add(OWN | NEVER_KEPT, 0);
	}
	else if (card_played == MALI)
	{
		kind_add(OWN | SEEN | COHERENT, 0);
		kind_add(OWN | SEEN | CACHED, 0);
		kind_add(OWN | NEVER_KEPT, 0);
	}
	else if (option_kinds || option_not_coherent)
	{
		kind_add(OWN, 0);
		kind_add(SEEN | COHERENT, 1);
		kind_add(SEEN | COHERENT | CACHED, 1);
		if (option_seen_mb)
		{
			kind_add(OWN | SEEN | COHERENT, 2);
			heap_mb[2] = option_seen_mb;
		}
	}
	if (option_not_coherent)
	{
		/* one more, before the first kind the processor sees */
		while (stale < memory_kind_count && !(memory_kinds[stale].flags & SEEN))
			stale++;
		memmove(&memory_kinds[stale + 1], &memory_kinds[stale], (memory_kind_count - stale) * sizeof(memory_kinds[0]));
		memory_kinds[stale].flags = SEEN | CACHED;
		memory_kinds[stale].heap = heap_count > 1 ? 1 : 0;
		memory_kind_count++;
	}
	image_kinds = buffer_kinds = 0;
	for (k = 0; k < memory_kind_count; k++)
	{
		int const own = memory_kinds[k].flags == OWN;
		if (memory_kinds[k].flags & NEVER_KEPT)
			continue;
		buffer_kinds |= 1u << k;
		/* an image lies in the card's own memory; on a phone in any but NEVER_KEPT; on the red
		   and the blue card in any that is coherent too; and with WATCH_IMAGES_ANY
		   and no made-up card in the processor's uncached memory too */
		if (own || PHONE || ((card_played == RED || card_played == BLUE ||
			(!card_played && getenv("WATCH_IMAGES_ANY") && memory_kinds[k].flags == (SEEN | COHERENT))) &&
			(memory_kinds[k].flags & COHERENT)))
			image_kinds |= 1u << k;
	}
}

/* the properties of a kind of memory; all but NEVER_KEPT and PROTECTED where the host's own kinds are played */
VkFlags kind_flags(uint32_t k)
{
	return memory_kind_count && k < memory_kind_count ? memory_kinds[k].flags : OWN | SEEN | COHERENT | CACHED;
}

/* ---- the instance ---- */

EXPORT VkResult vkEnumerateInstanceVersion(uint32_t *v)
{
	return real_version ? real_version(v) : NOT_STARTED;
}

/* the loader's layers: the host's own, or those named by WATCH_ADDED */
EXPORT VkResult vkEnumerateInstanceLayerProperties(uint32_t *n, VkLayerProperties *p)
{
	char const *name = getenv("WATCH_ADDED");
	uint32_t const room = *n;
	if (!name)
		return real_layers ? real_layers(n, p) : NOT_STARTED;
	for (*n = 0; *name; (*n)++)
	{
		size_t const length = strcspn(name, ",");
		if (p && *n == room)
			return VK_INCOMPLETE;
		if (p)
			snprintf(p[*n].layerName, sizeof(p[*n].layerName), "%.*s", (int)length, name);
		name += length + (name[length] == ',');
	}
	return VK_SUCCESS;
}

/* the instance made by the host's own loader, or refused as a setting asks */
static VkResult instance_make(const VkInstanceCreateInfo *i, const void *a, VkInstance *o)
{
	call_slow("vkCreateInstance");
	FAIL_IF_ASKED(vkCreateInstance);
	if (no_loader)
		return NO_DRIVER;
	asked_version = i->pApplicationInfo && i->pApplicationInfo->apiVersion ? i->pApplicationInfo->apiVersion :
		VK_API_VERSION_1_0;
	if (openings_to_refuse)
	{
		openings_to_refuse--;
		calls_failed++;
		return NO_DRIVER;
	}
	return real_vkCreateInstance(i, a, o);
}

EXPORT VkResult vkCreateInstance(const VkInstanceCreateInfo *i, const void *a, VkInstance *o)
{
	VkResult r;
	check_driver_data("vkCreateInstance");
	/* (counted first, then the end asked for: where the two meet, this call or watch_ended sees the other) */
	__atomic_add_fetch(&instances_making, 1, __ATOMIC_SEQ_CST);
	if (__atomic_load_n(&backend_ended, __ATOMIC_SEQ_CST))
		report("vkCreateInstance after the backend's end");
	r = instance_make(i, a, o);
	__atomic_sub_fetch(&instances_making, 1, __ATOMIC_SEQ_CST);
	return r;
}

/* ---- which cards there are ---- */

/* WATCH_CARDS: the devices an instance lists. The handle of each is its place here, and the host's first device is
   behind them all. Two instances may be there at once: the backend's, and the one that asks for a lost card */
enum { CARDS_MOST = 8, CARD_LISTS = 4 };
struct card { char name[24]; uint32_t type, device; struct cards *of; };
static struct cards
{
	VkInstance instance;
	VkPhysicalDevice behind;
	int count;
	struct card cards[CARDS_MOST];
} card_lists[CARD_LISTS];

/* the devices that the settings name now: at the start, once one was lost, or some time after that */
static void cards_read(struct cards *l)
{
	static struct { char const *name; uint32_t type, device; } const types[] = {
		{ "other", DEVICE_OTHER, 1 },
		{ "integrated", VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU, 2 },
		{ "discrete", VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU, 3 },
		{ "virtual", DEVICE_VIRTUAL, 4 },
		{ "software", VK_PHYSICAL_DEVICE_TYPE_CPU, 5 },
		{ "renamed", VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU, 3 },
		{ "second", VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU, 6 } };
	char const *v = getenv(first_loss_at && getenv("WATCH_CARDS_LOST") ? "WATCH_CARDS_LOST" : "WATCH_CARDS");
	char const *back = getenv("WATCH_CARDS_BACK");
	unsigned k;
	if (first_loss_at && back && milliseconds() - first_loss_at >= atof(back) && strchr(back, ':'))
		v = strchr(back, ':') + 1;
	l->count = 0;
	while (v && *v && l->count < CARDS_MOST)
	{
		size_t n = strcspn(v, ",");
		for (k = 0; k < sizeof(types) / sizeof(types[0]); k++)
			if (n == strlen(types[k].name) && !strncmp(v, types[k].name, n))
			{
				struct card *c = &l->cards[l->count++];
				c->type = types[k].type;
				c->device = types[k].device;
				c->of = l;
				snprintf(c->name, sizeof(c->name), "watch %s", types[k].name);
			}
		v += n + (v[n] == ',');
	}
}

/* the device of WATCH_CARDS with this handle; NULL for the host's own */
static struct card *card_of(VkPhysicalDevice d)
{
	return (char *)d >= (char *)card_lists && (char *)d < (char *)(card_lists + CARD_LISTS) ? (struct card *)d : NULL;
}

/* the host's own device behind a handle */
#define REAL_CARD(d) (card_of(d) ? card_of(d)->of->behind : (d))

static void cards_forget(VkInstance i)
{
	int k;
	pthread_mutex_lock(&watch_lock);
	for (k = 0; k < CARD_LISTS; k++)
		if (card_lists[k].instance == i)
			memset(&card_lists[k], 0, sizeof(card_lists[k]));
	pthread_mutex_unlock(&watch_lock);
}

EXPORT void vkDestroyInstance(VkInstance i, const void *a)
{
	check_driver_data("vkDestroyInstance");
	cards_forget(i);
	real_vkDestroyInstance(i, a);
	write_log();
}

/* what a device calls itself and says it is: as WATCH_CARDS or WATCH_CARD has it, else as the host's own does */
static void card_shown(VkPhysicalDevice d, port_vk_physical_device_properties *p)
{
	struct card *c = card_of(d);
	if (card_played && !c)
	{
		p->deviceType = made_cards[card_played].type;
		p->vendorID = made_cards[card_played].vendor;
		p->deviceID = made_cards[card_played].device;
		snprintf(p->deviceName, 64, "%s", made_cards[card_played].name);
	}
	if (!c)
		return;
	p->deviceType = c->type;
	p->vendorID = 0x4a4a;
	p->deviceID = c->device;
	snprintf(p->deviceName, sizeof(c->name), "%s", c->name);
}

EXPORT VkResult vkEnumeratePhysicalDevices(VkInstance i, uint32_t *n, VkPhysicalDevice *d)
{
	struct cards *l = NULL;
	VkResult r;
	uint32_t one = 1, k;
	FAIL_IF_ASKED(vkEnumeratePhysicalDevices);
	pthread_mutex_lock(&watch_lock);
	for (k = 0; k < CARD_LISTS && !l; k++)
		if (card_lists[k].instance == i)
			l = &card_lists[k];
	for (k = 0; k < CARD_LISTS && !l; k++)
		if (!card_lists[k].instance)
		{
			l = &card_lists[k];
			l->instance = i;
			l->count = -1;
		}
	/* Cards come and go: the list is read anew at the first call and whenever only the count is asked for. The call for
	   the devices themselves, which follows, finds the same list. */
	if (l && (l->count < 0 || !d))
		cards_read(l);
	pthread_mutex_unlock(&watch_lock);
	if (!l || !l->count)
		return real_vkEnumeratePhysicalDevices(i, n, d);
	r = real_vkEnumeratePhysicalDevices(i, &one, &l->behind);
	if (r < 0 || !one)
		return r;
	for (k = 0; d && k < *n && k < (uint32_t)l->count; k++)
		d[k] = (VkPhysicalDevice)&l->cards[k];
	*n = d ? k : (uint32_t)l->count;
	return VK_SUCCESS;
}

EXPORT void vkGetPhysicalDeviceProperties2(VkPhysicalDevice p, port_vk_physical_device_properties2 *q)
{
	VkPhysicalDeviceSubgroupProperties *subgroups = q->pNext;
	real_props2(REAL_CARD(p), q);
	card_shown(p, &q->properties);
	if (option_lanes && subgroups && subgroups->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_PROPERTIES)
		subgroups->subgroupSize = option_lanes;
}

EXPORT VkResult vkEnumerateInstanceExtensionProperties(const char *l, uint32_t *n, VkExtensionProperties *p)
{
	return real_vkEnumerateInstanceExtensionProperties(l, n, p);
}

/* the ordered read of the target under its older name, which alone the mali has */
#define ORDER_OLDER "VK_ARM_rasterization_order_attachment_access"

EXPORT VkResult vkEnumerateDeviceExtensionProperties(VkPhysicalDevice d, const char *l, uint32_t *n,
	VkExtensionProperties *p)
{
	VkResult r = real_vkEnumerateDeviceExtensionProperties(REAL_CARD(d), l, n, p);
	uint32_t i;
	for (i = 0; (option_no_order || option_least || card_played) && p && i < *n; i++)
		if (strstr(p[i].extensionName, "rasterization_order_attachment"))
			strcpy(p[i].extensionName, card_played == MALI && !option_no_order && !option_least ? ORDER_OLDER :
				"VK_hidden");
	return r;
}

/* ---- what a card has: its limits, queue families, memory, formats and features ---- */

port_vk_limits_start own_limits;

/* a limit L of the host's own device, brought down (or, for a least alignment, up) to the card's */
#define AT_MOST(name, n) if (l->name > (n)) l->name = (n)
#define AT_LEAST(name, n) if (l->name < (n)) l->name = (n)

/* WATCH_LEAST: the limits the specification's table promises, for those the
   backend could come near */
static void least_limits(port_vk_limits_start *l)
{
	int k;
	AT_MOST(maxImageDimension2D, 4096);
	AT_MOST(maxImageDimension3D, 256);
	AT_MOST(maxImageDimensionCube, 4096);
	AT_MOST(maxImageArrayLayers, 256);
	AT_MOST(maxUniformBufferRange, 16384);
	AT_MOST(maxStorageBufferRange, 1u << 27);
	AT_MOST(maxPushConstantsSize, 128);
	AT_MOST(maxMemoryAllocationCount, 4096);
	AT_MOST(maxSamplerAllocationCount, 4000);
	AT_LEAST(bufferImageGranularity, 131072);
	AT_MOST(maxBoundDescriptorSets, 4);
	AT_MOST(maxPerStageDescriptorSamplers, 16);
	AT_MOST(maxPerStageDescriptorUniformBuffers, 12);
	AT_MOST(maxPerStageDescriptorStorageBuffers, 4);
	AT_MOST(maxPerStageDescriptorSampledImages, 16);
	AT_MOST(maxPerStageDescriptorInputAttachments, 4);
	AT_MOST(maxPerStageResources, 128);
	AT_MOST(maxDescriptorSetInputAttachments, 4);
	AT_MOST(maxVertexInputAttributes, 16);
	AT_MOST(maxVertexInputBindings, 16);
	AT_MOST(maxVertexInputAttributeOffset, 2047);
	AT_MOST(maxVertexInputBindingStride, 2048);
	AT_MOST(maxVertexOutputComponents, 64);
	AT_MOST(maxFragmentInputComponents, 64);
	AT_MOST(maxFragmentCombinedOutputResources, 4);
	AT_MOST(maxComputeWorkGroupInvocations, 128);
	AT_MOST(maxComputeWorkGroupSize[0], 128);
	for (k = 0; k < 3; k++)
		AT_MOST(maxComputeWorkGroupCount[k], 65535);
	AT_MOST(subPixelPrecisionBits, 4);
	AT_MOST(maxSamplerLodBias, 2.0f);
	AT_MOST(maxSamplerAnisotropy, 1.0f);
	AT_MOST(maxViewportDimensions[0], 4096);
	AT_MOST(maxViewportDimensions[1], 4096);
	AT_LEAST(viewportBoundsRange[0], -8192.0f);
	AT_MOST(viewportBoundsRange[1], 8191.0f);
	AT_LEAST(minUniformBufferOffsetAlignment, 256);
	AT_LEAST(minStorageBufferOffsetAlignment, 256);
	AT_MOST(maxFramebufferWidth, 4096);
	AT_MOST(maxFramebufferHeight, 4096);
}

/* WATCH_CARD: the limits of the made-up card */
static void card_limits(port_vk_limits_start *l)
{
	/* what they have in common */
	AT_MOST(maxImageArrayLayers, 2048);
	AT_MOST(maxMemoryAllocationCount, 4096);
	AT_MOST(maxVertexOutputComponents, 128);
	AT_MOST(subPixelPrecisionBits, 8);
	AT_MOST(maxSamplerAnisotropy, 16.0f);
	AT_MOST(maxComputeWorkGroupInvocations, 1024);
	AT_MOST(maxComputeWorkGroupSize[0], 1024);
	if (card_played == GREEN)
	{
		AT_MOST(maxImageDimension2D, 32768);
		AT_MOST(maxUniformBufferRange, 65536);
		AT_MOST(maxPushConstantsSize, 256);
		AT_MOST(maxSamplerAllocationCount, 4000);
		AT_LEAST(bufferImageGranularity, 1024);
		AT_MOST(maxBoundDescriptorSets, 32);
		AT_MOST(maxFragmentInputComponents, 128);
		AT_MOST(maxViewportDimensions[0], 32768);
		AT_MOST(maxViewportDimensions[1], 32768);
		AT_LEAST(minUniformBufferOffsetAlignment, 64);
		AT_LEAST(minStorageBufferOffsetAlignment, 16);
		AT_MOST(maxFramebufferWidth, 32768);
		AT_MOST(maxFramebufferHeight, 32768);
	}
	else
	{
		AT_MOST(maxImageDimension2D, 16384);
		AT_MOST(maxViewportDimensions[0], 16384);
		AT_MOST(maxViewportDimensions[1], 16384);
		AT_MOST(maxFramebufferWidth, 16384);
		AT_MOST(maxFramebufferHeight, 16384);
	}
	if (card_played == RED)
	{
		AT_MOST(maxPushConstantsSize, 128);
		AT_MOST(maxBoundDescriptorSets, 32);
		AT_MOST(maxFragmentInputComponents, 128);
		AT_LEAST(minUniformBufferOffsetAlignment, 16);
		AT_LEAST(minStorageBufferOffsetAlignment, 4);
	}
	if (PHONE)
	{
		uint32_t const side = card_played == POWER ? 8192 : 16384;
		AT_MOST(maxImageDimension2D, side);
		AT_MOST(maxViewportDimensions[0], side);
		AT_MOST(maxViewportDimensions[1], side);
		AT_MOST(maxFramebufferWidth, side);
		AT_MOST(maxFramebufferHeight, side);
		AT_MOST(maxStorageBufferRange, 1u << 27);
		AT_MOST(maxUniformBufferRange, 65536);
		AT_MOST(maxPushConstantsSize, card_played == POWER ? 256 : 128);
		AT_MOST(maxBoundDescriptorSets, 4);
		AT_MOST(maxFragmentInputComponents, card_played == MALI ? 128 : 124);
		AT_MOST(maxComputeWorkGroupInvocations, card_played == MALI ? 384 : 512);
		AT_MOST(maxSamplerAllocationCount, 4000);
		AT_LEAST(minUniformBufferOffsetAlignment, 64);
		AT_LEAST(minStorageBufferOffsetAlignment, 64);
	}
	if (card_played == BLUE)
	{
		AT_MOST(maxPushConstantsSize, 256);
		AT_MOST(maxSamplerAllocationCount, 4000);
		AT_MOST(maxBoundDescriptorSets, 8);
		AT_MOST(maxFragmentInputComponents, 116);
		AT_LEAST(minUniformBufferOffsetAlignment, 64);
		AT_LEAST(minStorageBufferOffsetAlignment, 64);
	}
}
#undef AT_MOST
#undef AT_LEAST

EXPORT void vkGetPhysicalDeviceProperties(VkPhysicalDevice d, port_vk_physical_device_properties *p)
{
	real_vkGetPhysicalDeviceProperties(REAL_CARD(d), p);
	card_shown(d, p);
	if (card_played)
		card_limits(&p->rest.limits);
	if (option_least)
		least_limits(&p->rest.limits);
	own_limits = p->rest.limits;
	/* (vkCreateImage itself reports images over WATCH_LAYERS) */
	if (option_layers)
		p->rest.limits.maxImageArrayLayers = option_layers;
}

/* The queue families: the host's own, or those of WATCH_FAMILIES or the made-up card, each of them the host's first
   underneath. A word says what a family's queues run: both (draws and compute shaders), draws, computes, copies */
EXPORT void vkGetPhysicalDeviceQueueFamilyProperties(VkPhysicalDevice d, uint32_t *n, VkQueueFamilyProperties *p)
{
	char const *v = families_played;
	VkQueueFamilyProperties own[16];
	uint32_t room = *n, k = 0;
	if (!v)
	{
		real_vkGetPhysicalDeviceQueueFamilyProperties(REAL_CARD(d), n, p);
		return;
	}
	*n = 16;
	real_vkGetPhysicalDeviceQueueFamilyProperties(REAL_CARD(d), n, own);
	for (; v && k < 16; v = strchr(v, ',') ? strchr(v, ',') + 1 : NULL, k++)
	{
		int const computes = !strncmp(v, "computes", 8), copies = !strncmp(v, "copies", 6);
		family_computes[k] = computes || !strncmp(v, "both", 4);
		if (p && k < room)
		{
			p[k] = own[0];
			if (!family_computes[k])
				p[k].queueFlags &= ~(VkFlags)VK_QUEUE_COMPUTE_BIT;
			if (computes || copies)
				p[k].queueFlags &= ~(VkFlags)VK_QUEUE_GRAPHICS_BIT;
		}
	}
	*n = k;
}

EXPORT void vkGetPhysicalDeviceMemoryProperties(VkPhysicalDevice d, VkPhysicalDeviceMemoryProperties *p)
{
	real_vkGetPhysicalDeviceMemoryProperties(REAL_CARD(d), p);
	if (memory_kind_count)
	{
		VkMemoryHeap heap = p->memoryHeaps[0];
		uint32_t k;
		if (option_no_draw)
		{
			/* (the driver has none without its card: 8 GB of the card's own) */
			heap.size = (VkDeviceSize)8 << 30;
			heap.flags = 1;
		}
		p->memoryTypeCount = memory_kind_count;
		for (k = 0; k < memory_kind_count; k++)
		{
			p->memoryTypes[k].propertyFlags = memory_kinds[k].flags;
			p->memoryTypes[k].heapIndex = memory_kinds[k].heap;
		}
		p->memoryHeapCount = heap_count;
		for (k = 0; k < heap_count; k++)
		{
			p->memoryHeaps[k] = heap;
			if (heap_mb[k])
				p->memoryHeaps[k].size = (VkDeviceSize)(heap_mb[k] * 1048576.0);
		}
	}
}

EXPORT void vkGetPhysicalDeviceFormatProperties(VkPhysicalDevice d, uint32_t f, VkFormatProperties *p)
{
	real_vkGetPhysicalDeviceFormatProperties(REAL_CARD(d), f, p);
	if (option_float_depth && f == VK_FORMAT_D24_UNORM_S8_UINT)
		memset(p, 0, sizeof(*p));
	/* what the specification promises of a depth format with a stencil: that it can be drawn to, and no more */
	if (option_least && (f == VK_FORMAT_D24_UNORM_S8_UINT || f == VK_FORMAT_D32_SFLOAT_S8_UINT))
		p->optimalTilingFeatures &= VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT;
	/* and of floats and whole numbers of 32 bits: that they are read, not that they are filtered */
	if (option_least && (f == VK_FORMAT_R32G32B32A32_SFLOAT || f == VK_FORMAT_R32G32B32A32_SINT))
		p->optimalTilingFeatures &= ~(VkFlags)VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
	/* WATCH_CARD: no 24-bit depth on the red card and the power, with a stencil or without; no 16-bit depth with a
	   stencil on the green one */
	if (((card_played == RED || card_played == POWER) && (f == FORMAT_DEPTH_24_ALONE || f == VK_FORMAT_D24_UNORM_S8_UINT)) ||
		(card_played == GREEN && f == FORMAT_DEPTH_16_STENCIL))
		memset(p, 0, sizeof(*p));
}

/* what the open device's card can use a format for, in an image laid out in rows (linear) or in its own order; all of
   it before the first device */
VkFlags format_uses(uint32_t format, int linear)
{
	VkFormatProperties p;
	memset(&p, 0, sizeof(p));
	if (!open_card && !last_card)
		return ~(VkFlags)0;
	vkGetPhysicalDeviceFormatProperties(open_card ? open_card : last_card, format, &p);
	return linear ? p.linearTilingFeatures : p.optimalTilingFeatures;
}

EXPORT void vkGetPhysicalDeviceFeatures(VkPhysicalDevice d, port_vk_physical_device_features *f)
{
	real_vkGetPhysicalDeviceFeatures(REAL_CARD(d), f);
	if (option_least)
		memset((char *)f + sizeof(f->words[0]), 0, sizeof(*f) - sizeof(f->words[0]));   /* (the first is promised) */
	/* WATCH_CARD: the green and the red card read no textures in the phones' two compressed forms; the blue one and the
	   phones have no 64-bit floats in shaders; one phone counts no exact pixels, one has no 64-bit integers */
	if (card_played == GREEN || card_played == RED)
		f->words[F_ETC2_TEXTURES] = f->words[F_ASTC_TEXTURES] = 0;
	if (card_played == BLUE || PHONE)
		f->words[F_FLOAT64] = 0;
	if (card_played == POWER)
		f->words[F_PRECISE] = 0;
	if (card_played == ADRENO)
		f->words[F_INT64] = 0;
}

EXPORT void vkGetPhysicalDeviceFeatures2(VkPhysicalDevice d, port_vk_physical_device_features2 *f)
{
	if (real_features2)
		real_features2(REAL_CARD(d), f);
	vkGetPhysicalDeviceFeatures(d, &f->features);
}

/* what an image may be at most: the host's own device's answer, held to what
   the card played says of the format and of a side and the layers */
EXPORT VkResult vkGetPhysicalDeviceImageFormatProperties(VkPhysicalDevice d, uint32_t f, uint32_t type, uint32_t tiling,
	VkFlags usage, VkFlags flags, VkImageFormatProperties *most)
{
	VkResult const r = real_image_most(REAL_CARD(d), f, type, tiling, usage, flags, most);
	port_vk_physical_device_properties p;
	VkFormatProperties uses;
	if (r != VK_SUCCESS)
		return r;
	vkGetPhysicalDeviceFormatProperties(d, f, &uses);
	if (!uses.optimalTilingFeatures)
		return NO_FORMAT;
	vkGetPhysicalDeviceProperties(d, &p);
	if (most->maxExtent.width > p.rest.limits.maxImageDimension2D)
		most->maxExtent.width = p.rest.limits.maxImageDimension2D;
	if (most->maxExtent.height > p.rest.limits.maxImageDimension2D)
		most->maxExtent.height = p.rest.limits.maxImageDimension2D;
	if (most->maxArrayLayers > p.rest.limits.maxImageArrayLayers)
		most->maxArrayLayers = p.rest.limits.maxImageArrayLayers;
	return r;
}

/* ---- the device ---- */

EXPORT VkResult vkCreateDevice(VkPhysicalDevice p, const VkDeviceCreateInfo *i, const void *a, VkDevice *d)
{
	static char const *const order_name = "VK_EXT_rasterization_order_attachment_access";
	VkResult r;
	FAIL_IF_ASKED(vkCreateDevice);
	if (card_of(p) && getenv("WATCH_BROKEN") && strstr(card_of(p)->name, getenv("WATCH_BROKEN")))
		return NOT_STARTED;
	{
		/* (every family played is the host's first underneath) */
		VkDeviceCreateInfo info = *i;
		VkDeviceQueueCreateInfo queue = i->pQueueCreateInfos[0];
		if (families_played)
		{
			family_open = (int)queue.queueFamilyIndex;
			queue.queueFamilyIndex = 0;
			info.pQueueCreateInfos = &queue;
		}
		/* the least card has the first feature alone, which every card has, and no extension */
		if (option_least && i->pEnabledFeatures)
		{
			VkBool32 const *asked = i->pEnabledFeatures;
			uint32_t k;
			for (k = 1; k < PORT_VK_FEATURE_WORDS; k++)
				if (asked[k])
					report("a feature this card does not have");
		}
		if (option_least && i->enabledExtensionCount)
			report("an extension this card does not have");
		{
			/* what the device is opened with, for check_feature once it is the open one. A
			   made-up card says no to what it has not, as a card's driver does */
			port_vk_physical_device_features has;
			uint32_t k;
			memset(last_features_on, 0, sizeof(last_features_on));
			if (i->pEnabledFeatures)
				memcpy(last_features_on, i->pEnabledFeatures, sizeof(last_features_on));
			last_order_on = 0;
			for (k = 0; k < i->enabledExtensionCount; k++)
				last_order_on |= strstr(i->ppEnabledExtensionNames[k], "rasterization_order_attachment_access") != NULL;
			if (card_played)
			{
				vkGetPhysicalDeviceFeatures(p, &has);
				for (k = 0; k < PORT_VK_FEATURE_WORDS; k++)
					if (last_features_on[k] && !has.words[k])
						return NO_FEATURE;
				if (last_order_on && (card_played != MALI || strcmp(i->ppEnabledExtensionNames[0], ORDER_OLDER)))
					return NO_EXTENSION;
				/* (the host's own device has it under its newer name) */
				if (last_order_on)
					info.ppEnabledExtensionNames = &order_name;
			}
		}
		r = real_vkCreateDevice(REAL_CARD(p), &info, a, d);
	}
	last_card = p;
	return r;
}

/* Drop the tracked objects, reset live resource counts and mark earlier submissions as finished.
   The backend either destroys the device or leaves it behind. The next device can reuse its handles
   and has its full memory budget. */
static void objects_forget(void)
{
	struct object *o;
	int i;
	device_hangs = device_given_up = held_back_count = 0;
	allocations_live = samplers_live = 0;
	megabytes_live = 0;
	memset(heap_live, 0, sizeof(heap_live));
	for (i = 0; i < 65536; i++)
		while ((o = object_table[i]) != NULL)
		{
			o->used = 0;
			object_drop(o->kind, o->handle);
		}
	submission_finished = submission_recorded - 1;
	write_log();
}

EXPORT void vkDestroyDevice(VkDevice d, const void *a)
{
	int i, kind;
	struct object *o;
	unsigned long left[LAYOUT + 1] = { 0 };
	check_driver_data("vkDestroyDevice");
	/* (one that was opened only to see whether it opens) */
	if (d != open_device)
	{
		real_vkDestroyDevice(d, a);
		return;
	}
	if (device_hangs)
		report("a device that hangs is destroyed");
	if (__atomic_load_n(&threads_allocating, __ATOMIC_SEQ_CST))
		report("the device goes while a thread asks it for memory");
	open_device = NULL;
	for (i = 0; i < 65536; i++)
		for (o = object_table[i]; o; o = o->next)
			left[o->kind]++;
	/* (the sets go with their pool, the command buffers with theirs) */
	for (kind = 1; kind <= LAYOUT; kind++)
		if (left[kind] && kind != SET && kind != COMMANDS)
			report("left when the device goes: %s (%lu)", kind_names[kind], left[kind]);
	objects_forget();
	real_vkDestroyDevice(d, a);
}

/* the first queue asked of a device makes it the open one */
EXPORT void vkGetDeviceQueue(VkDevice d, uint32_t f, uint32_t i, VkQueue *q)
{
	real_vkGetDeviceQueue(d, families_played ? 0 : f, i, q);
	if (d != open_device)
	{
		/* The one before may still be there: the backend leaves a device that does not answer as it is. One that
		   hangs because a setting asks for it is meant to be left; else the host's own driver was late, or the
		   device was forgotten */
		if (open_device && !device_hangs)
			report("a device opened while the one before is still there");
		if (open_device)
			objects_forget();
		device_hangs = device_given_up = 0;
		open_device = d;
		open_card = last_card;
		memcpy(features_on, last_features_on, sizeof(features_on));
		order_on = last_order_on;
		devices_opened++;
		device_submits = 0;
		device_is_lost = 0;
	}
}
