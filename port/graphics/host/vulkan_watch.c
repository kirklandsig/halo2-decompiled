/* vulkan_watch.c: a stand-in for the host's Vulkan loader (libvulkan.so.1) for
   the backend's tests, by the public specification. Every call goes on to the
   host's own loader, and on the way

   - the order of reads and writes between commands is followed as the
     specification has it (stages, accesses, layouts, the passes' own
     dependencies, the processor's reads of what a copy brought), and what
     nothing orders is reported, once a kind;
   - an object destroyed, a set written or a command buffer begun while
     commands not finished use it is reported, and so are copies past an
     edge, layouts that are not the image's, and what is left when the device
     goes;
   - a submission may be two command buffers, one recorded beside the frame's
     and run before it: work of its on an image that the frame's commands used
     already is reported;
   - a shader's sum, product or quotient of floats that is not marked as a
     step of its own (NoContraction) is reported: the specification lets a
     driver join it with the next one or turn it round, and the pixels are
     then no longer the software path's;
   - a shader's signed remainder is reported: the specification leaves its
     answer open where either number is below 0, and phones' drivers give
     another one than PCs' do;
   - it can stand for host devices this machine has not, named by its
     environment:
       WATCH_LAZY=1          every submission is held back until something
                             waits for it (a slow device)
       WATCH_LOCK=1          the driver has one lock, which it holds while it
                             draws, as the software driver's: a view made while
                             it draws is reported, since the thread that makes
                             it stands in the driver until that is done
       WATCH_KINDS=1         three kinds of memory, as a card has: its own,
                             the processor's uncached, the processor's cached;
                             a copy the processor reads from the second is
                             reported
       WATCH_FILL=1          new memory holds a pattern
       WATCH_FLOAT=1         no 24-bit depth
       WATCH_NOORDER=1       no ordered read of the target
       WATCH_CARDS=a,b       devices of these kinds (software, integrated,
                             discrete, other), one after another, each the
                             host's own first behind it; "renamed" is the
                             discrete one under another name, "second" a
                             discrete one of another make
       WATCH_MB=n            device memory for n MB and no more
       WATCH_FAIL=call:first:count:result[,...]  those calls fail so
       WATCH_SLOW=call:ms    vkWaitForFences or vkCreateGraphicsPipelines
                             takes that much longer
                             (a driver that stops the program)
       WATCH_LOST=n[,n...]   the first device is lost at its n-th submission,
                             the next one opened at its own n-th, and so on
                             from then on every call that can say
                             so says it, until another device is opened
                             (a WATCH_FAIL with the result -4 loses it at that
                             call, where no submission says it first)
       WATCH_GONE=k          after each loss no device can be opened k times
       WATCH_CARDS_LOST=a,b  the devices there once one was lost (WATCH_CARDS)
       WATCH_CARDS_BACK=ms:a,b  and those there so long after the first loss

       WATCH_BROKEN=name     a card of WATCH_CARDS that cannot be opened
       WATCH_HANG=n[,n...]   as WATCH_LOST, but the device says nothing: what
                             it is given from its n-th submission on never
                             ends; a wait for it without a limit
                             is reported, and whatever of it is let go
       WATCH_HANG_MS=n       and answers again so long after: it was only slow
       WATCH_HOLLOW=1        with WATCH_MB: what is past the room is given
                             all the same, and has no addresses: mapped, it
                             is at the system's word for failure (all bits
                             set), as the software driver's is; one that is
                             used is reported
       WATCH_LAYERS=n        the most layers of an image; one of more is
                             reported
       WATCH_SEEN=n          with WATCH_KINDS: a fourth kind of memory, the
                             card's own that the processor writes too, room
                             for n MB
       WATCH_CODE=ms         the driver compiles: a pipeline takes that much
                             longer, unless its code is in the cache object it
                             is asked for with. The object's bytes are the
                             codes' marks; bytes given that are not this
                             device's or not whole, and bytes asked for on the
                             thread that draws, are reported. A line CODE has
                             the pipelines compiled and those found
       WATCH_SHADERS=folder  each shader given to the device is a file there,
                             named by its number, for a checker of shaders
       WATCH_NODRAW=1        the host's driver is open without its card, as some
                             can be for the sake of their compilers. What it
                             promises, its passes and its pipelines are the
                             driver's; the memory, the images and the fences
                             are this file's, no command is given to it, every
                             fence is over at once and every count is nothing.
                             A pipeline it refuses is reported, and a line
                             DRIVER has how many it made and how long it took
       WATCH_LEAST=1         a card with no more than every card must have by
                             the specification's tables: its limits at their
                             least, no feature and no extension, the formats'
                             uses the tables promise. What the backend asks
                             past that is reported, and every count of a
                             query's pixels, which is exact only by a feature
       WATCH_FAMILIES=a[,b]  its queue families: draws (no compute), both
       WATCH_IMAGES_ANY=1    with WATCH_KINDS: an image may lie in the
                             processor's memory too, as most cards allow
       WATCH_CARD=name       a made-up card that answers as the usual cards
                             of the three big makers do on Windows, by what
                             is publicly listed of their drivers' limits,
                             features, formats, kinds of memory and queue
                             families, as remembered (card_named, below).
                             They are called by their makers' colours:
                               green  a card of its own; a kind of memory
                                      with no property comes first, images
                                      lie in the card's own memory alone,
                                      three queue families, no 16-bit depth
                                      with a stencil
                               red    a card of its own; no 24-bit depth at
                                      all, 128 bytes of push constants,
                                      images in any kind of memory
                               blue   a card in the processor; every kind
                                      of memory is the card's own and seen
                                      by the processor, one queue family, 8
                                      sets bound, 116 parts into a pixel
                                      shader, no 64-bit floats
                             and three phones' chips, by the same kind of
                             lists, each with the least of what its makes
                             were seen with:
                               power  no 24-bit depth with a stencil, no
                                      exact count in queries, 8,192 pixels
                                      a side
                               adreno no 64-bit integers in shaders; the
                                      memory the processor reads quickly is
                                      not coherent
                               mali   that too; reads the target in the
                                      order pixels are drawn, under the
                                      extension's older name
                             All of a phone's memory is one heap, and one
                             kind of it is for targets that are never kept.
                             None of the others reads the target in the order
                             pixels are drawn (the extension is hidden); a
                             feature or extension asked of one that it has
                             not makes vkCreateDevice fail as a driver's
                             does. The host's own device draws behind them,
                             so a limit is never more than the host's own
       WATCH_STALE=1         one more kind of memory, before every other the
                             processor sees: written through the cache and
                             not coherent. What the processor writes there
                             reaches the card only by
                             vkFlushMappedMemoryRanges, and what the card
                             writes reaches the processor only by
                             vkInvalidateMappedMemoryRanges; a read without
                             the one or a piece let go without the other is
                             reported
   Whatever card is played, these rules of the specification are held too
   (each reported once a kind, as the rest):
   - an object named after it was destroyed, also where its name was given
     to a newer one (each object has a number of its own): a pipeline, a
     pass, a framebuffer, a view, an image, a buffer, a sampler, a set, a
     fence, a command buffer, a piece of memory under an image or a buffer.
     A call that names one is not passed on to the host's driver;
   - an image's content: read (copied out of, or by a shader) when nothing
     was written to it, or after a change of layout from none gave it up;
   - a barrier of a part of an image (layouts are kept for the whole), of
     one part alone of a depth and stencil image, to no layout, to a layout
     the image's uses do not allow, or with an access its stages never make;
     a copy of both parts of a depth and stencil image in one region;
   - a format's uses: an image, an attachment, a blend, a filtered read or a
     scaled copy of a format that the card says cannot do it;
   - features and extensions: a shader's capability, a pipeline's state, a
     sampler's anisotropy, an exact pixel count or a pass's ordered read
     that the device was not opened with;
   - memory: a piece mapped twice or past its end, a buffer or an image put
     where its requirements do not allow (the kind, the alignment, the
     size), twice, or an image and a buffer nearer to each other in one
     piece than the card's granularity; a buffer or image used with none;
   - counts: samplers and allocations past the card's own, sets and push
     constants past a pipeline layout's, a set layout's bindings past a
     stage's, a compute group past 128 invocations, a query past its pool,
     a set past the room its pool was made with (the software driver gives
     it; a card says the pool is out of memory, which is what is given back),
     a pipeline's corners past 16 buffers and 16 parts of them, a range of
     memory that is not coherent off a card's pieces of 256 bytes;
   - a command buffer given while its last commands are out, or never ended.
   And one rule that is not the specification's, which asks only for what the
   shaders read: every texture's place of a set bound for drawing holds one, as
   an older driver looks at them all.
   The program can ask of it while it runs (watch_ask) and have calls fail
   from then on (watch_fail); a thread still inside the driver when the
   program ends is reported.
   It ends as a layer, an overlay or a driver does: a part of its data is made
   at the first pipeline, and a function registered there destroys it, before
   every exit-time function registered earlier. A call after that is reported
   (a layer crashes in one now and then), and so is a device that is still
   open when the program ends.
   A device opened and let go with no queue asked of it (the backend's
   question whether a card can be opened) counts as none of these.
   WATCH_LOG names the report, rewritten as it goes: a line for each kind of
   fault, REPORT, how many times and what it is, and a line of totals.

   The test (watch_test.cpp by test.py) builds it as libvulkan.so.1 in a
   folder of its own and puts that folder first in the program's library
   path. It is no part of the port. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stddef.h>
#include <dlfcn.h>
#include <pthread.h>
#include <time.h>
#include "../vulkan_api.h"

/* a buffer's barrier, as vkCmdPipelineBarrier takes it */
typedef struct
{
	uint32_t sType;
	const void *pNext;
	VkFlags src, dst;
	uint32_t sf, df;
	VkBuffer buffer;
	VkDeviceSize offset, size;
} buffer_barrier;

#define X(name, result, arguments) static result (*r_##name) arguments;
PORT_VULKAN_CALLS(X)
#undef X
static VkResult (*r_version)(uint32_t *);
static void (*r_props2)(VkPhysicalDevice, port_vk_physical_device_properties2 *);
static void (*r_features2)(VkPhysicalDevice, port_vk_physical_device_features2 *);
static VkResult (*r_image_most)(VkPhysicalDevice, uint32_t, uint32_t, uint32_t, VkFlags, VkFlags, VkImageFormatProperties *);
/* the calls for memory that is not coherent, and those that ask a card before it is given something */
typedef struct { uint32_t sType; const void *pNext; VkDeviceMemory memory; VkDeviceSize offset, size; } mapped_range;
static VkResult (*r_flush)(VkDevice, uint32_t, const mapped_range *), (*r_invalidate)(VkDevice, uint32_t, const mapped_range *);

static pthread_mutex_t lock = PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP;
static pthread_mutex_t commands_lock = PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP;
static int no_loader;
static int o_lazy, o_lock, o_kinds, o_fill, o_float, o_noorder, o_hollow;
static int o_least;                    /* WATCH_LEAST */
static int o_nodraw;                   /* WATCH_NODRAW */
static unsigned long driver_made;      /* its pipelines, and the milliseconds they took */
static double driver_time, driver_longest;
static int family_computes[16], family_open;   /* WATCH_FAMILIES */
/* WATCH_CARD: the made-up card played, and WATCH_STALE */
enum { NO_CARD, GREEN, RED, BLUE, POWER, ADRENO, MALI };
#define PHONE (card >= POWER)
static int card, o_stale;
static char const *families_played;    /* WATCH_FAMILIES, or the card's own */
/* the kinds of memory played (WATCH_KINDS, WATCH_CARD, WATCH_STALE): each
   one's properties and heap, and which of them an image and a buffer may lie
   in. All of them are the host's own first kind underneath */
static struct { VkFlags flags; uint32_t heap; } kinds[8];
static uint32_t kind_count, heap_count, image_kinds, buffer_kinds;
static double heap_mb[4], heap_live[4];        /* a heap's room where it has its own (0: the host's), and what is live there */
/* the features and the extension the open device was asked for, and the
   last device's (the backend also opens one only to see whether it opens) */
static VkBool32 enabled[PORT_VK_FEATURE_WORDS], made_enabled[PORT_VK_FEATURE_WORDS];
static int ordered, made_ordered;      /* the ordered read of the target */
static uint32_t asked_version = VK_API_VERSION_1_0;    /* of the instance */
static unsigned long serials, samplers_live;
static double o_mb, o_seen;
static uint32_t o_layers;
static struct { char name[64]; long first, count; int result; long seen; } fails[8];
static int fail_count;
static unsigned long hits, max_live, live, total_allocs, submits_n;
static double live_mb, max_mb;
static long seen_buffers;            /* buffers put into the fourth kind of memory */

/* WATCH_CODE: the pipelines compiled and those whose code was there; the bytes
   the first device was given, and how often they were asked for */
static unsigned long compiled, found, code_given, code_asked;
static VkPhysicalDevice open_card, made_card;    /* the open device's, and the last one's */
static pthread_t drawing;            /* the thread of the last submission */
static int has_drawn;

static struct { char text[200]; unsigned long count; } reports[256];
static int report_count;

static void write_log(void)
{
	char const *path = getenv("WATCH_LOG");
	FILE *f = path ? fopen(path, "w") : NULL;
	int i;
	if (!f)
		return;
	for (i = 0; i < report_count; i++)
		fprintf(f, "REPORT %lu x %s\n", reports[i].count, reports[i].text);
	fprintf(f, "TOTAL reports %d, submissions %lu, allocations live at most %lu (%.0f MB), made %lu, failed calls %lu\n",
		report_count, submits_n, max_live, max_mb, total_allocs, hits);
	if (getenv("WATCH_CODE"))
		fprintf(f, "CODE compiled %lu, found %lu, bytes given %lu, asked for %lu times\n", compiled, found, code_given, code_asked);
	if (o_nodraw)
		fprintf(f, "DRIVER made %lu pipelines, %.1f ms each, %.1f the longest\n", driver_made,
			driver_made ? driver_time / (double)driver_made : 0.0, driver_longest);
	fclose(f);
}

static void report(char const *format, ...)
{
	char text[200];
	va_list args;
	int i;
	va_start(args, format);
	vsnprintf(text, sizeof(text), format, args);
	va_end(args);
	for (i = 0; i < report_count; i++)
		if (!strcmp(reports[i].text, text))
		{
			reports[i].count++;
			return;
		}
	if (report_count == 256)
		return;
	strcpy(reports[report_count].text, text);
	reports[report_count++].count = 1;
	write_log();
}

/* WATCH_LOST: the device open now is lost; the openings still to refuse */
static int is_lost, gone;
static double first_lost;            /* when the first was, in milliseconds */
static double milliseconds(void)
{
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return now.tv_sec * 1000.0 + now.tv_nsec / 1e6;
}
static void lose(void)
{
	if (!is_lost)
		gone = getenv("WATCH_GONE") ? atoi(getenv("WATCH_GONE")) : 0;
	if (!first_lost)
		first_lost = milliseconds();
	is_lost = 1;
}
static int failing(char const *name, int *result)
{
	int i, hit = 0;
	for (i = 0; i < fail_count; i++)
		if (!strcmp(fails[i].name, name))
		{
			long n = ++fails[i].seen;
			if (n >= fails[i].first && n < fails[i].first + fails[i].count)
			{
				*result = fails[i].result;
				hits++;
				hit = 1;
				if (*result == VK_ERROR_DEVICE_LOST)
					lose();
			}
		}
	return hit;
}
/* WATCH_SLOW's call, a rest before it */
static void slow(char const *name)
{
	char const *v = getenv("WATCH_SLOW");
	size_t n = strlen(name);
	struct timespec rest;
	long ms;
	if (!v || strncmp(v, name, n) || v[n] != ':')
		return;
	ms = atol(v + n + 1);
	rest.tv_sec = ms / 1000;
	rest.tv_nsec = ms % 1000 * 1000000;
	while (nanosleep(&rest, &rest))
		;
}
/* WATCH_HANG: the device open now ends nothing any more; its pipelines so far */
static int hangs;
static double hangs_from;
static int still_silent(void)
{
	char const *v = getenv("WATCH_HANG_MS");
	return hangs && !(v && milliseconds() - hangs_from >= atof(v));
}
static void hung_wait(char const *name, uint64_t t)
{
	struct timespec const rest = { t < 1000000000u ? 0 : 1, t < 1000000000u ? (long)t : 0 };
	if (t > 60000000000ull)
		report("%s without a limit on a device that hangs", name);
	else
		nanosleep(&rest, NULL);
}
#define FAIL(name) do { int result_; if (failing(#name, &result_)) return result_; } while (0)
/* the devices opened so far; the submissions of the one open now */
static int devices_n;
static long device_submits;
static long lost_at(char const *setting)
{
	char const *v = getenv(setting);
	int i;
	for (i = 1; v && i < devices_n; i++)
		if ((v = strchr(v, ',')) != NULL)
			v++;
	return v ? atol(v) : 0;
}
#define LOST() do { if (is_lost) { hits++; return VK_ERROR_DEVICE_LOST; } } while (0)

/* WATCH_NODRAW: what the driver is not asked. (A call with any arguments may
   end in one that reads none of them, or the first few) */
static VkResult not_asked(void)
{
	return 0;
}
static VkResult own_handle(VkDevice d, const void *i, const void *a, uint64_t *handle)
{
	static uint64_t last;
	*handle = __atomic_add_fetch(&last, 1, __ATOMIC_SEQ_CST);
	return 0;
}
static void own_image_size(VkDevice d, VkImage i, VkMemoryRequirements *m);
static VkResult own_bytes(VkDevice d, VkDeviceMemory m, VkDeviceSize at, VkDeviceSize n, VkFlags f, void **p);
static VkResult own_counts(VkDevice d, VkQueryPool q, uint32_t f, uint32_t n, size_t size, void *p, VkDeviceSize stride,
	VkFlags flags);
static void ask_less(void)
{
#define X(name, result, arguments) \
	if (!strncmp(#name, "vkCmd", 5)) \
		r_##name = (result (*) arguments)(void (*)(void))not_asked;
	PORT_VULKAN_CALLS(X)
#undef X
#define OWN(name, call) r_##name = (__typeof__(r_##name))(void (*)(void))call
	OWN(vkCreateFence, own_handle);
	OWN(vkDestroyFence, not_asked);
	OWN(vkResetFences, not_asked);
	OWN(vkWaitForFences, not_asked);
	OWN(vkGetFenceStatus, not_asked);
	OWN(vkQueueSubmit, not_asked);
	OWN(vkBeginCommandBuffer, not_asked);
	OWN(vkEndCommandBuffer, not_asked);
	OWN(vkCreateImage, own_handle);
	OWN(vkDestroyImage, not_asked);
	OWN(vkBindImageMemory, not_asked);
	OWN(vkCreateImageView, own_handle);
	OWN(vkDestroyImageView, not_asked);
	OWN(vkCreateFramebuffer, own_handle);
	OWN(vkDestroyFramebuffer, not_asked);
	OWN(vkUpdateDescriptorSets, not_asked);
	OWN(vkAllocateMemory, own_handle);
	OWN(vkFreeMemory, not_asked);
	OWN(vkUnmapMemory, not_asked);
	OWN(vkBindBufferMemory, not_asked);
	OWN(vkGetImageMemoryRequirements, own_image_size);
	OWN(vkMapMemory, own_bytes);
	OWN(vkGetQueryPoolResults, own_counts);
#undef OWN
}

/* WATCH_CARD: the made-up cards. What each says is what public lists of the
   makers' Windows drivers show for their usual cards (limits, features,
   formats, kinds of memory, queue families); nothing here was read off a
   card. Their vendor numbers are the makers' own, so that whatever tells
   cards apart by them does so here */
static struct
{
	char const *word, *name;
	uint32_t vendor, device, type;
	char const *families;
} const made_cards[] = {
	{ NULL, NULL, 0, 0, 0, NULL },
	{ "green", "watch green", 0x10de, 0x2484, 2, "both,copies,computes" },
	{ "red", "watch red", 0x1002, 0x73bf, 2, "both,computes,copies" },
	{ "blue", "watch blue", 0x8086, 0x9a49, 1, "both" },
	{ "power", "watch power", 0x1010, 0x71061212, 1, "both" },
	{ "adreno", "watch adreno", 0x5143, 0x43050a01, 1, "both" },
	{ "mali", "watch mali", 0x13b5, 0xa8670000u, 1, "both" },
};
static int card_named(char const *v)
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
	kinds[kind_count].flags = flags;
	kinds[kind_count++].heap = heap;
	if (heap >= heap_count)
		heap_count = heap + 1;
}
/* the kinds played. 1: the card's own; 2: the processor sees it; 4: what it
   writes is there for the card at once (coherent); 8: read quickly (cached) */
static void kinds_set(void)
{
	uint32_t k, stale = 0;
	kind_count = heap_count = 0;
	if (card == GREEN)
	{
		/* a kind with no property comes first; a window of 256 MB of the
		   card's memory that the processor writes */
		kind_add(0, 1), kind_add(1, 0), kind_add(6, 1), kind_add(0xe, 1), kind_add(7, 2);
		heap_mb[2] = 256;
	}
	else if (card == RED)
	{
		kind_add(1, 0), kind_add(6, 1), kind_add(7, 2), kind_add(0xe, 1);
		heap_mb[2] = 256;
	}
	else if (card == BLUE)
		kind_add(1, 0), kind_add(7, 0), kind_add(0xf, 0);
	/* (0x10: for targets that are never kept, which alone may lie there) */
	else if (card == POWER)
		kind_add(0x11, 0), kind_add(7, 0), kind_add(0xf, 0);
	else if (card == ADRENO)
		kind_add(1, 0), kind_add(7, 0), kind_add(0xb, 0), kind_add(0x11, 0);
	else if (card == MALI)
		kind_add(7, 0), kind_add(0xb, 0), kind_add(0x11, 0);
	else if (o_kinds || o_stale)
	{
		kind_add(1, 0), kind_add(6, 1), kind_add(0xe, 1);
		if (o_seen)
		{
			kind_add(7, 2);
			heap_mb[2] = o_seen;
		}
	}
	if (o_stale)
	{
		/* before the first kind the processor sees */
		while (stale < kind_count && !(kinds[stale].flags & 2))
			stale++;
		memmove(&kinds[stale + 1], &kinds[stale], (kind_count - stale) * sizeof(kinds[0]));
		kinds[stale].flags = 0xa;
		kinds[stale].heap = heap_count > 1 ? 1 : 0;
		kind_count++;
	}
	image_kinds = buffer_kinds = 0;
	for (k = 0; k < kind_count; k++)
	{
		int const own = kinds[k].flags == 1;
		if (kinds[k].flags & 0x10)
			continue;
		buffer_kinds |= 1u << k;
		/* an image: in the card's own memory; on the red and the blue card,
		   and with WATCH_IMAGES_ANY, in any that is coherent too */
		if (own || PHONE || ((card == RED || card == BLUE || (!card && getenv("WATCH_IMAGES_ANY") && kinds[k].flags == 6)) &&
			(kinds[k].flags & 4)))
			image_kinds |= 1u << k;
	}
}
static VkFlags kind_flags(uint32_t k) { return kind_count && k < kind_count ? kinds[k].flags : 0xf; }

__attribute__((constructor)) static void start(void)
{
	/* the host's own loader, where hosts keep a 32-bit program's (by its
	   whole name: the bare one is this file's) */
	static char const *const places[] = { "/usr/lib/i386-linux-gnu/", "/usr/lib32/", "/lib/i386-linux-gnu/", "/usr/lib/", "/lib/" };
	void *l = NULL;
	char *v;
	unsigned k;
	for (k = 0; !l && k < sizeof(places) / sizeof(places[0]); k++)
	{
		char path[80];
		snprintf(path, sizeof(path), "%slibvulkan.so.1", places[k]);
		l = dlopen(path, RTLD_NOW | RTLD_LOCAL);
	}
	if (!l)
	{
		/* every call then answers that there is no device */
		fprintf(stderr, "vulkan_watch: no loader of the host's own found\n");
		no_loader = 1;
		return;
	}
#define X(name, result, arguments) r_##name = (result (*) arguments)dlsym(l, #name);
	PORT_VULKAN_CALLS(X)
#undef X
	r_version = (VkResult (*)(uint32_t *))dlsym(l, "vkEnumerateInstanceVersion");
	r_props2 = (void (*)(VkPhysicalDevice, port_vk_physical_device_properties2 *))dlsym(l, "vkGetPhysicalDeviceProperties2");
	*(void **)&r_features2 = dlsym(l, "vkGetPhysicalDeviceFeatures2");
	*(void **)&r_image_most = dlsym(l, "vkGetPhysicalDeviceImageFormatProperties");
	*(void **)&r_flush = dlsym(l, "vkFlushMappedMemoryRanges");
	*(void **)&r_invalidate = dlsym(l, "vkInvalidateMappedMemoryRanges");
	o_lazy = getenv("WATCH_LAZY") != NULL;
	o_lock = getenv("WATCH_LOCK") != NULL;
	o_kinds = getenv("WATCH_KINDS") != NULL;
	o_fill = getenv("WATCH_FILL") != NULL;
	o_float = getenv("WATCH_FLOAT") != NULL;
	o_noorder = getenv("WATCH_NOORDER") != NULL;
	o_mb = getenv("WATCH_MB") ? atof(getenv("WATCH_MB")) : 0;
	o_hollow = getenv("WATCH_HOLLOW") != NULL;
	o_seen = getenv("WATCH_SEEN") ? atof(getenv("WATCH_SEEN")) : 0;
	o_least = getenv("WATCH_LEAST") != NULL;
	o_layers = getenv("WATCH_LAYERS") ? (uint32_t)atol(getenv("WATCH_LAYERS")) : 0;
	o_nodraw = getenv("WATCH_NODRAW") != NULL;
	if (o_nodraw)
	{
		o_kinds = 1;                       /* (the driver counts none without its card) */
		ask_less();
	}
	card = card_named(getenv("WATCH_CARD"));
	o_stale = getenv("WATCH_STALE") != NULL;
	kinds_set();
	families_played = getenv("WATCH_FAMILIES") ? getenv("WATCH_FAMILIES") : card ? made_cards[card].families : NULL;
	v = getenv("WATCH_FAIL");
	while (v && *v && fail_count < 8)
	{
		fails[fail_count].count = 1;
		fails[fail_count].result = -2;
		if (sscanf(v, "%63[^:]:%ld:%ld:%d", fails[fail_count].name, &fails[fail_count].first, &fails[fail_count].count,
			&fails[fail_count].result) >= 2)
			fail_count++;
		v = strchr(v, ',');
		if (v)
			v++;
	}
}
__attribute__((destructor)) static void finish(void);

/* ---- objects ---- */
enum { IMAGE = 1, VIEW, BUFFER, MEMORY, FRAMEBUFFER, PASS, PIPELINE, SET, POOL, MODULE, FENCE, COMMANDS, QUERIES, SAMPLER, CODE,
	LAYOUT };
static char const *const kind_names[] = { "", "image", "view", "buffer", "memory", "framebuffer", "pass", "pipeline", "set", "set pool",
	"module", "fence", "command buffer", "query pool", "sampler", "cache object", "set layout" };
/* "a" or "an" before a kind's name */
#define A_KIND(kind) ((kind) == IMAGE ? "an" : "a")

struct access
{
	uint32_t stage, access, chain, seen_stage, seen_access;
	int write, avail, pass;
	unsigned long submission;    /* the one it was recorded for */
	uint64_t start, end;
	char what[40];
};
struct slot { uint32_t type; uint64_t view, buffer, offset, range; uint32_t layout; uint64_t sampler; unsigned long serial, sampler_serial; };
struct object
{
	struct object *next;
	struct object *next_followed, *last_followed;   /* the images and buffers, whose reads and writes are followed */
	int kind;
	uint64_t handle;
	unsigned long used;          /* the last submission that uses it */
	/* its own number: a name (the handle) may be given to a newer object once
	   this one is destroyed, and what still means this one is then found out */
	unsigned long serial, memory_serial, of_serial, view_serials[3];
	int written;                 /* an image: something was written to it, and no change of layout gave it up since */
	uint32_t flags, kinds_allowed;
	uint64_t alignment, needed, bound_at;          /* an image's or a buffer's requirements, and where it lies in its piece */
	int mapped, card_wrote, linear, bound_images, bound_buffers;
	unsigned long flushed;       /* the submission being recorded when the piece was last flushed */
	int heap_counted;            /* a piece of memory: the heap its megabytes count in, plus one */
	/* images and buffers */
	struct access *list;
	int count, room;
	uint32_t layout, format, width, height, levels, layers, usage;
	int depth, pass_name;
	uint64_t size, memory;
	uint32_t memory_kind;
	void *own;                   /* memory's bytes (WATCH_NODRAW) */
	VkFlags copied_into;         /* memory: the uses of a buffer in it that copies go into */
	int hollow;                  /* memory with no addresses (WATCH_HOLLOW) */
	/* views, framebuffers, passes */
	uint64_t of, views[3];
	int view_count;
	VkAttachmentDescription attachments[3];
	int attachment_count;
	uint32_t inside[3];
	int colour, deep, input_count;
	uint32_t subpass_flags;
	VkSubpassDependency in, out;
	int has_in, has_out;
	/* modules, pipelines, sets */
	uint32_t bindings;
	uint64_t words;              /* a module's, hashed */
	int blends, depth_test;
	struct slot slots[8];
	uint64_t pool;
	/* a set layout: its descriptors by type (the specification's 11); a
	   set: those of its layout; a pool: the most it was made for and those
	   its sets have now, the sets themselves counted at 11 */
	uint32_t held[12], held_most[12];
	/* fences, command buffers */
	unsigned long submission;
	unsigned long framed;        /* an image: the last submission whose frame commands use it (aside) */
	int pending;
	double mb;
	unsigned char *query;        /* a query pool: 1 taken back, 2 begun, 3 ended */
};
static struct object *table[65536], *followed;
static unsigned slot_of(int kind, uint64_t handle) { return (unsigned)((handle ^ handle >> 16 ^ (uint64_t)kind << 11) * 2654435761u >> 16) & 65535; }

static struct object *find(int kind, uint64_t handle)
{
	struct object *o;
	for (o = table[slot_of(kind, handle)]; o; o = o->next)
		if (o->kind == kind && o->handle == handle)
			return o;
	return NULL;
}
static struct object *make(int kind, uint64_t handle)
{
	unsigned at = slot_of(kind, handle);
	struct object *o = calloc(1, sizeof(*o));
	o->kind = kind;
	o->handle = handle;
	o->serial = ++serials;
	o->next = table[at];
	table[at] = o;
	if (kind == IMAGE || kind == BUFFER)
	{
		if ((o->next_followed = followed))
			followed->last_followed = o;
		followed = o;
	}
	if (kind == QUERIES)
		o->query = calloc(1, 4096);
	return o;
}
static unsigned long recording = 1, finished;
static int held_count;               /* WATCH_LAZY's submissions held back */
static void use(struct object *o) { if (o) o->used = recording; }
static void unbind(struct object *o);
static void drop(int kind, uint64_t handle)
{
	struct object **at = &table[slot_of(kind, handle)], *o;
	if (!handle)
		return;
	if (hangs)
		report("%s of a device that hangs let go", kind_names[kind]);
	while (*at && !((*at)->kind == kind && (*at)->handle == handle))
		at = &(*at)->next;
	if (!(o = *at))
	{
		report("destroyed twice or never made: %s", kind_names[kind]);
		return;
	}
	if (o->used > finished)
		report("%s destroyed while %s use it", kind_names[kind], o->used == recording ? "commands being recorded" : "commands not finished");
	unbind(o);
	*at = o->next;
	if (kind == IMAGE || kind == BUFFER)
	{
		if (o->last_followed)
			o->last_followed->next_followed = o->next_followed;
		else
			followed = o->next_followed;
		if (o->next_followed)
			o->next_followed->last_followed = o->last_followed;
	}
	free(o->list);
	free(o->query);
	free(o);
}

/* ---- objects that are gone, features, formats ---- */

static VkDevice open_device;         /* the one that a queue was asked of */

/* a call names an object: 1 when it is there (or no object is named); else
   reported, and the caller does not pass the call on: the host's driver
   would read memory it has given back */
static int there(int kind, uint64_t handle, char const *what)
{
	if (!handle || find(kind, handle))
		return 1;
	report("%s: %s %s that is gone", what, A_KIND(kind), kind_names[kind]);
	return 0;
}
/* the same for one that an older object named: its own number must be the
   one kept when it was named */
static struct object *still(int kind, uint64_t handle, unsigned long serial)
{
	struct object *o = find(kind, handle);
	return o && o->serial == serial ? o : NULL;
}
/* an image or a buffer is used by a command: it lies in a piece of memory,
   and that piece is the one it was put in */
static void lies(struct object *o)
{
	if (!o || (o->kind != IMAGE && o->kind != BUFFER))
		return;
	if (!o->memory)
		report("%s %s used that lies in no memory", A_KIND(o->kind), kind_names[o->kind]);
	else if (!still(MEMORY, o->memory, o->memory_serial))
		report("%s %s used whose memory is gone", A_KIND(o->kind), kind_names[o->kind]);
}

/* a feature of the specification's list, by its place there, was asked for
   when the device was opened: what uses one that was not is undefined on a
   card, whatever the host's own driver makes of it */
enum { F_CUBE_ARRAY = 2, F_GEOMETRY = 4, F_TESSELLATION = 5, F_SAMPLE_SHADING = 6, F_DUAL_BLEND = 7, F_LOGIC = 8,
	F_CLAMP = 11, F_BIAS_CLAMP = 12, F_NOT_SOLID = 13, F_BOUNDS = 14, F_WIDE = 15, F_ALPHA_ONE = 17, F_VIEWPORTS = 18,
	F_ANISOTROPY = 19, F_PRECISE = 23, F_VERTEX_STORES = 25, F_FRAGMENT_STORES = 26, F_GATHER = 28, F_MORE_FORMATS = 29,
	F_CLIP = 37, F_CULL = 38, F_FLOAT64 = 39, F_INT64 = 40, F_INT16 = 41 };
static void needs(int feature, char const *what)
{
	if (open_device && !enabled[feature])
		report("%s, a feature the device was not opened with (%d of the list)", what, feature);
}

/* a format's uses, as the card played says them (vkGetPhysicalDeviceFormatProperties, below) */
static VkFlags format_uses(uint32_t format, int linear);

/* the accesses a barrier's or a dependency's stages can make (the
   specification's table of supported access types) */
static uint32_t accesses_of(uint32_t stages)
{
	uint32_t a = 0x18000;                            /* MEMORY_READ, MEMORY_WRITE: any stage */
	if (stages & 0x10000)
		return 0x1ffff;
	if (stages & 0x8000)
		stages |= 0x7fe;
	if (stages & 0x2)
		a |= 0x1;
	if (stages & 0x4)
		a |= 0x6;
	if (stages & (0x8 | 0x10 | 0x20 | 0x40 | 0x80 | 0x800))
		a |= 0x8 | 0x20 | 0x40;
	if (stages & 0x80)
		a |= 0x10;
	if (stages & 0x300)
		a |= 0x200 | 0x400;
	if (stages & 0x400)
		a |= 0x80 | 0x100;
	if (stages & 0x1000)
		a |= 0x800 | 0x1000;
	if (stages & 0x4000)
		a |= 0x2000 | 0x4000;
	return a;
}
static void accesses_fit(uint32_t stages, uint32_t access, char const *what)
{
	if (!stages)
		report("%s names no stage", what);
	else if (access & ~accesses_of(stages))
		report("%s names an access its stages never make (%x of stages %x)", what, access & ~accesses_of(stages), stages);
}

/* ---- the order of reads and writes ---- */
#define ALL 0x1ffffu
#define GRAPHICS 0x87feu
/* the graphics stages in their order */
static uint32_t const order[] = { 0x2, 0x4, 0x8, 0x10, 0x20, 0x40, 0x100, 0x80, 0x200, 0x400 };
static uint32_t earlier(uint32_t s)       /* a source mask and what comes before it */
{
	int i, seen = 0;
	uint32_t m = s & ~0x1u;
	if (s & (0x10000 | 0x2000))
		return ALL;
	if (s & 0x8000)
		m |= GRAPHICS;
	for (i = 9; i >= 0; i--)
	{
		seen |= (s & order[i]) != 0;
		if (seen)
			m |= order[i];
	}
	return m;
}
static uint32_t later(uint32_t s)
{
	int i, seen = 0;
	uint32_t m = s & ~0x2000u;
	if (s & (0x10000 | 0x1))
		return ALL;
	if (s & 0x8000)
		m |= GRAPHICS;
	for (i = 0; i < 10; i++)
	{
		seen |= (s & order[i]) != 0;
		if (seen)
			m |= order[i];
	}
	return m;
}
static uint32_t whole(uint32_t s) { return s & 0x10000 ? ALL : s & 0x8000 ? s | GRAPHICS : s; }

static int pass_number, in_pass;
/* A submission may be two command buffers: the first runs before the frame's,
   and is recorded beside them, some of it while their pass is open. The one
   begun while another is being recorded is that one: ASIDE while a command goes
   into it. Commands are followed in the order they are recorded, so what goes
   ahead may touch no image that the frame's commands used before */
static VkCommandBuffer frame_commands;
static int aside, pass_beside;
static void ahead_of_frame(struct object *o)
{
	if (o->kind != IMAGE)
		return;
	if (!aside)
		o->framed = recording;
	else if (o->framed == recording)
		report("commands that run before the frame's work on an image the frame's have used");
}
static struct object *pass_now, *frame_now;

static char const *stage_name(uint32_t s)
{
	return s & 0x1000 ? "copy" : s & 0x800 ? "compute" : s & 0x400 ? "colour output" : s & 0x300 ? "depth test" : s & 0x80 ? "fragment shader" :
		s & 0x8 ? "vertex shader" : s & 0x4000 ? "host" : "?";
}
static char const *image_name(struct object *o)
{
	return o->kind == BUFFER ? "buffer" : o->depth ? "depth image" : o->usage & 0x10 ? "colour image" : "texture image";
}

static void add(struct object *o, uint32_t stage, uint32_t access, int write, uint64_t start, uint64_t end, char const *what)
{
	struct access *a;
	int i;
	for (i = 0; i < o->count; i++)
	{
		a = &o->list[i];
		if (a->pass == (in_pass ? pass_number : 0) && a->stage == stage && a->access == access && a->write == write && a->start == start &&
			a->end == end && !a->chain && !strcmp(a->what, what))
		{
			a->submission = recording;
			return;
		}
	}
	if (o->count == o->room)
	{
		o->room = o->room ? 2 * o->room : 8;
		o->list = realloc(o->list, o->room * sizeof(*o->list));
	}
	a = &o->list[o->count++];
	memset(a, 0, sizeof(*a));
	a->stage = stage;
	a->access = access;
	a->write = write;
	a->pass = in_pass ? pass_number : 0;
	a->submission = recording;
	a->start = start;
	a->end = end;
	snprintf(a->what, sizeof(a->what), "%s", what);
}

static void touch(struct object *o, uint32_t stage, uint32_t access, int write, uint64_t start, uint64_t end, char const *what)
{
	int i;
	if (!o)
		return;
	use(o);
	lies(o);
	ahead_of_frame(o);
	if (o->memory)
		use(find(MEMORY, o->memory));
	if (write)
		o->written = 1;
	if (kind_count && o->kind == BUFFER && o->memory && stage != 0x4000)
	{
		struct object *k = find(MEMORY, o->memory);
		if (k && (kind_flags(k->memory_kind) & 6) == 2)
		{
			if (write)
				k->card_wrote = 1;
			else if (k->mapped && k->flushed != recording)
				report("the card reads memory that is not coherent, and what the processor wrote there was not flushed");
		}
	}
	for (i = 0; i < o->count; i++)
	{
		struct access *a = &o->list[i];
		int safe;
		if (a->start >= end || start >= a->end || (!a->write && !write))
			continue;
		if (in_pass && a->pass == pass_number)
			continue;       /* one pass's own attachments: in the order drawn */
		if (a->write)
			safe = write ? a->avail && (a->seen_stage & stage) != 0 : a->avail && (a->seen_stage & stage) && (a->seen_access & access) == access;
		else
			safe = (a->chain & stage) != 0;
		if (!safe)
			report("no order: %s, %s (%s) after %s", image_name(o), what, stage_name(stage), a->what);
	}
	/* a write everything before it is ordered with takes their place */
	if (write)
	{
		int kept = 0;
		for (i = 0; i < o->count; i++)
			if (!(o->list[i].start >= start && o->list[i].end <= end) || (in_pass && o->list[i].pass == pass_number))
				o->list[kept++] = o->list[i];
		o->count = kept;
	}
	add(o, stage, access, write, start, end, what);
}

/* a barrier's effect on what an object was used for; memory: its accesses made
   available and visible too */
static void order_after(struct object *o, uint32_t src, uint32_t sa, uint32_t dst, uint32_t da, int memory)
{
	int i;
	uint32_t s = earlier(src), d = later(dst);
	for (i = 0; i < o->count; i++)
	{
		struct access *a = &o->list[i];
		if (!((a->stage | a->chain) & s))
			continue;
		if (memory && a->write)
		{
			if (a->avail || ((a->stage & whole(src)) && (a->access & sa)))
			{
				a->avail = 1;
				a->seen_stage |= whole(dst);
				a->seen_access |= da;
			}
		}
		a->chain |= d;
	}
}

/* a layout change: a write of its own between the two scopes */
static void change_layout(struct object *o, uint32_t src, uint32_t sa, uint32_t dst, uint32_t da, uint32_t to, char const *what)
{
	int i;
	uint32_t s = earlier(src);
	ahead_of_frame(o);
	for (i = 0; i < o->count; i++)
	{
		struct access *a = &o->list[i];
		int ordered = ((a->stage | a->chain) & s) != 0;
		int safe = a->write ? ordered && (a->avail || ((a->stage & whole(src)) && (a->access & sa))) : ordered;
		if (!safe)
			report("no order: %s, %s after %s", image_name(o), what, a->what);
	}
	o->count = 0;
	add(o, 0, 0, 1, 0, ~0ull, what);
	o->list[0].chain = later(dst);
	o->list[0].avail = 1;
	o->list[0].seen_stage = whole(dst);
	o->list[0].seen_access = da;
	o->list[0].pass = 0;
	o->layout = to;
}

/* the submissions up to this one are finished (a fence says so): what they
   did can meet nothing given from now on */
static void all_finished(unsigned long submission)
{
	struct object *o;
	int i, kept;
	if (submission <= finished)
		return;
	finished = submission;
	for (o = followed; o; o = o->next_followed)
	{
		for (i = kept = 0; i < o->count; i++)
			if (o->list[i].submission > finished)
				o->list[kept++] = o->list[i];
		o->count = kept;
	}
}

/* the program's end, after its own exit handlers */
static int inside_driver;            /* the threads that make a pipeline now */
static long pipelines_asked;
static VkDevice open_device;         /* the one that a queue was asked of */
static int data_made, data_gone;
static void data_goes(void)
{
	__atomic_store_n(&data_gone, 1, __ATOMIC_SEQ_CST);
}
static void data_make(void)
{
	if (!__atomic_exchange_n(&data_made, 1, __ATOMIC_SEQ_CST))
		atexit(data_goes);
}
static void data_read(char const *call)
{
	if (__atomic_load_n(&data_gone, __ATOMIC_SEQ_CST))
		report("%s in an exit-time function, after the library's own data is gone", call);
}
static void finish(void)
{
	if (open_device && !hangs)
		report("the program ends with its device open");
	if (__atomic_load_n(&inside_driver, __ATOMIC_SEQ_CST))
		report("the program ends while a thread makes a pipeline");
	if (recording > finished + 1 && !hangs)
		report("the program ends while its commands are out");
	write_log();
}

static void outside(char const *what) { if (in_pass) report("%s inside a pass", what); }

static void enter_commands(char const *name)
{
	if (pthread_mutex_trylock(&commands_lock))
	{
		report("two threads at once: %s", name);
		pthread_mutex_lock(&commands_lock);
	}
	pthread_mutex_lock(&lock);
}
/* a command of the buffer that goes ahead is outside the frame's pass */
static void enter_buffer(char const *name, VkCommandBuffer c)
{
	enter_commands(name);
	aside = c != frame_commands;
	if (aside)
	{
		pass_beside = in_pass;
		in_pass = 0;
	}
}
static void leave_commands(void)
{
	if (aside)
		in_pass = pass_beside;
	aside = 0;
	pthread_mutex_unlock(&lock);
	pthread_mutex_unlock(&commands_lock);
}
#define IN(name) enter_commands(#name)
#define INTO(name) enter_buffer(#name, c)
#define OUT leave_commands()

/* ---- the state a command buffer keeps ---- */
static struct { struct object *pipeline, *set; int state, set_dead; } now;
enum { S_VIEWPORT = 1, S_SCISSOR = 2, S_BLEND = 4, S_COMPARE = 8, S_WRITE = 16, S_REFERENCE = 32, S_PIPELINE = 64, S_SET = 128 };
static struct object *compute_pipeline, *compute_set;
/* an object goes: the command buffer's state does not name it any more (a
   draw after it finds its pipeline never set) */
static void unbind(struct object *o)
{
	if (now.pipeline == o)
	{
		now.pipeline = NULL;
		now.state &= ~S_PIPELINE;
	}
	if (compute_pipeline == o)
		compute_pipeline = NULL;
	if (pass_now == o)
		pass_now = NULL;
	if (frame_now == o)
		frame_now = NULL;
}

#define EXPORT __attribute__((visibility("default")))
EXPORT VkResult vkEnumerateInstanceVersion(uint32_t *v)
{
	return r_version ? r_version(v) : -3;
}
/* the backend's end is over (watch_test.cpp's part of the program's end says
   so): from then on nothing is asked of the driver, and no thread is in it */
static int over, making;
EXPORT void watch_ended(void)
{
	__atomic_store_n(&over, 1, __ATOMIC_SEQ_CST);
	if (__atomic_load_n(&making, __ATOMIC_SEQ_CST))
		report("the backend's end was over with a thread in vkCreateInstance");
}
EXPORT VkResult vkCreateInstance(const VkInstanceCreateInfo *i, const void *a, VkInstance *o)
{
	data_read("vkCreateInstance");
	if (__atomic_load_n(&over, __ATOMIC_SEQ_CST))
		report("vkCreateInstance after the backend's end");
	__atomic_add_fetch(&making, 1, __ATOMIC_SEQ_CST);
	slow("vkCreateInstance");
	__atomic_sub_fetch(&making, 1, __ATOMIC_SEQ_CST);
	FAIL(vkCreateInstance);
	if (no_loader)
		return -9;
	asked_version = i->pApplicationInfo && i->pApplicationInfo->apiVersion ? i->pApplicationInfo->apiVersion : VK_API_VERSION_1_0;
	if (gone)
	{
		gone--;
		hits++;
		return -9;
	}
	return r_vkCreateInstance(i, a, o);
}
static void cards_go(VkInstance i);
EXPORT void vkDestroyInstance(VkInstance i, const void *a)
{
	data_read("vkDestroyInstance");
	cards_go(i);
	r_vkDestroyInstance(i, a);
	write_log();
}
/* WATCH_CARDS' devices: each a place of its own here, the host's first device
   behind them all; an instance's own (two may be there at once) */
struct card { char name[24]; uint32_t type, device; struct cards *of; };
static struct cards { VkInstance instance; VkPhysicalDevice behind; int count; struct card cards[8]; } lists[4];
static void read_cards(struct cards *l)
{
	static struct { char const *name; uint32_t type, device; } const types[] = { { "other", 0, 1 }, { "integrated", 1, 2 },
		{ "discrete", 2, 3 }, { "virtual", 3, 4 }, { "software", 4, 5 }, { "renamed", 2, 3 }, { "second", 2, 6 } };
	char const *v = getenv(first_lost && getenv("WATCH_CARDS_LOST") ? "WATCH_CARDS_LOST" : "WATCH_CARDS");
	char const *back = getenv("WATCH_CARDS_BACK");
	unsigned k;
	if (first_lost && back && milliseconds() - first_lost >= atof(back) && strchr(back, ':'))
		v = strchr(back, ':') + 1;
	l->count = 0;
	while (v && *v && l->count < 8)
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
static struct card *card_of(VkPhysicalDevice d)
{
	return (char *)d >= (char *)lists && (char *)d < (char *)(lists + 4) ? (struct card *)d : NULL;
}
static void cards_go(VkInstance i)
{
	int k;
	pthread_mutex_lock(&lock);
	for (k = 0; k < 4; k++)
		if (lists[k].instance == i)
			memset(&lists[k], 0, sizeof(lists[k]));
	pthread_mutex_unlock(&lock);
}
#define REAL(d) (card_of(d) ? card_of(d)->of->behind : (d))
static void as_card(VkPhysicalDevice d, port_vk_physical_device_properties *p)
{
	struct card *c = card_of(d);
	if (card && !c)
	{
		p->deviceType = made_cards[card].type;
		p->vendorID = made_cards[card].vendor;
		p->deviceID = made_cards[card].device;
		snprintf(p->deviceName, 64, "%s", made_cards[card].name);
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
	FAIL(vkEnumeratePhysicalDevices);
	pthread_mutex_lock(&lock);
	for (k = 0; k < 4 && !l; k++)
		if (lists[k].instance == i)
			l = &lists[k];
	for (k = 0; k < 4 && !l; k++)
		if (!lists[k].instance)
		{
			l = &lists[k];
			l->instance = i;
			l->count = -1;
		}
	if (l && (l->count < 0 || !d))
		read_cards(l);
	pthread_mutex_unlock(&lock);
	if (!l || !l->count)
		return r_vkEnumeratePhysicalDevices(i, n, d);
	r = r_vkEnumeratePhysicalDevices(i, &one, &l->behind);
	if (r < 0 || !one)
		return r;
	for (k = 0; d && k < *n && k < (uint32_t)l->count; k++)
		d[k] = (VkPhysicalDevice)&l->cards[k];
	*n = d ? k : (uint32_t)l->count;
	return 0;
}
EXPORT void vkGetPhysicalDeviceProperties2(VkPhysicalDevice p, port_vk_physical_device_properties2 *q)
{
	r_props2(REAL(p), q);
	as_card(p, &q->properties);
}
EXPORT VkResult vkEnumerateInstanceExtensionProperties(const char *l, uint32_t *n, VkExtensionProperties *p)
{
	return r_vkEnumerateInstanceExtensionProperties(l, n, p);
}
#define ORDER_OLDER "VK_ARM_rasterization_order_attachment_access"
EXPORT VkResult vkEnumerateDeviceExtensionProperties(VkPhysicalDevice d, const char *l, uint32_t *n,
	VkExtensionProperties *p)
{
	VkResult r = r_vkEnumerateDeviceExtensionProperties(REAL(d), l, n, p);
	uint32_t i;
	for (i = 0; (o_noorder || o_least || card) && p && i < *n; i++)
		if (strstr(p[i].extensionName, "rasterization_order_attachment"))
			strcpy(p[i].extensionName, card == MALI && !o_noorder && !o_least ? ORDER_OLDER : "VK_hidden");
	return r;
}
static port_vk_limits_start own_limits;      /* the device's, as it last said them */
/* WATCH_LEAST: the limits the specification's table promises, for those the
   backend could come near */
static void least_limits(port_vk_limits_start *l)
{
#define AT_MOST(name, n) if (l->name > (n)) l->name = (n)
#define AT_LEAST(name, n) if (l->name < (n)) l->name = (n)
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
#undef AT_MOST
#undef AT_LEAST
}
/* WATCH_CARD: the limits a made-up card says, where the host's own device
   says more (or, for an alignment, less) */
static void card_limits(port_vk_limits_start *l)
{
#define AT_MOST(name, n) if (l->name > (n)) l->name = (n)
#define AT_LEAST(name, n) if (l->name < (n)) l->name = (n)
	AT_MOST(maxImageArrayLayers, 2048);
	AT_MOST(maxMemoryAllocationCount, 4096);
	AT_MOST(maxVertexOutputComponents, 128);
	AT_MOST(subPixelPrecisionBits, 8);
	AT_MOST(maxSamplerAnisotropy, 16.0f);
	AT_MOST(maxComputeWorkGroupInvocations, 1024);
	AT_MOST(maxComputeWorkGroupSize[0], 1024);
	if (card == GREEN)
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
	if (card == RED)
	{
		AT_MOST(maxPushConstantsSize, 128);
		AT_MOST(maxBoundDescriptorSets, 32);
		AT_MOST(maxFragmentInputComponents, 128);
		AT_LEAST(minUniformBufferOffsetAlignment, 16);
		AT_LEAST(minStorageBufferOffsetAlignment, 4);
	}
	if (PHONE)
	{
		uint32_t const side = card == POWER ? 8192 : 16384;
		AT_MOST(maxImageDimension2D, side);
		AT_MOST(maxViewportDimensions[0], side);
		AT_MOST(maxViewportDimensions[1], side);
		AT_MOST(maxFramebufferWidth, side);
		AT_MOST(maxFramebufferHeight, side);
		AT_MOST(maxStorageBufferRange, 1u << 27);
		AT_MOST(maxUniformBufferRange, 65536);
		AT_MOST(maxPushConstantsSize, card == POWER ? 256 : 128);
		AT_MOST(maxBoundDescriptorSets, 4);
		AT_MOST(maxFragmentInputComponents, card == MALI ? 128 : 124);
		AT_MOST(maxComputeWorkGroupInvocations, card == MALI ? 384 : 512);
		AT_MOST(maxSamplerAllocationCount, 4000);
		AT_LEAST(minUniformBufferOffsetAlignment, 64);
		AT_LEAST(minStorageBufferOffsetAlignment, 64);
	}
	if (card == BLUE)
	{
		AT_MOST(maxPushConstantsSize, 256);
		AT_MOST(maxSamplerAllocationCount, 4000);
		AT_MOST(maxBoundDescriptorSets, 8);
		AT_MOST(maxFragmentInputComponents, 116);
		AT_LEAST(minUniformBufferOffsetAlignment, 64);
		AT_LEAST(minStorageBufferOffsetAlignment, 64);
	}
#undef AT_MOST
#undef AT_LEAST
}
EXPORT void vkGetPhysicalDeviceProperties(VkPhysicalDevice d, port_vk_physical_device_properties *p)
{
	r_vkGetPhysicalDeviceProperties(REAL(d), p);
	as_card(d, p);
	if (card)
		card_limits(&p->rest.limits);
	if (o_least)
		least_limits(&p->rest.limits);
	own_limits = p->rest.limits;
	if (o_layers)
		p->rest.limits.maxImageArrayLayers = o_layers;
}
EXPORT void vkGetPhysicalDeviceQueueFamilyProperties(VkPhysicalDevice d, uint32_t *n, VkQueueFamilyProperties *p)
{
	/* (WATCH_FAMILIES, or a made-up card's own: so many, each of them the
	   host's own first. A word says what a family's queues run: both (draws
	   and compute shaders), draws, computes, copies) */
	char const *v = families_played;
	VkQueueFamilyProperties own[16];
	uint32_t room = *n, k = 0;
	if (!v)
	{
		r_vkGetPhysicalDeviceQueueFamilyProperties(REAL(d), n, p);
		return;
	}
	*n = 16;
	r_vkGetPhysicalDeviceQueueFamilyProperties(REAL(d), n, own);
	for (; v && k < 16; v = strchr(v, ',') ? strchr(v, ',') + 1 : NULL, k++)
	{
		int const computes = !strncmp(v, "computes", 8), copies = !strncmp(v, "copies", 6);
		family_computes[k] = computes || !strncmp(v, "both", 4);
		if (p && k < room)
		{
			p[k] = own[0];
			if (!family_computes[k])
				p[k].queueFlags &= ~(VkFlags)2;                /* COMPUTE */
			if (computes || copies)
				p[k].queueFlags &= ~(VkFlags)1;                /* GRAPHICS */
		}
	}
	*n = k;
}
EXPORT void vkGetPhysicalDeviceMemoryProperties(VkPhysicalDevice d, VkPhysicalDeviceMemoryProperties *p)
{
	r_vkGetPhysicalDeviceMemoryProperties(REAL(d), p);
	if (kind_count)
	{
		VkMemoryHeap heap = p->memoryHeaps[0];
		uint32_t k;
		if (o_nodraw)
		{
			heap.size = (VkDeviceSize)8 << 30;
			heap.flags = 1;
		}
		p->memoryTypeCount = kind_count;
		for (k = 0; k < kind_count; k++)
		{
			p->memoryTypes[k].propertyFlags = kinds[k].flags;
			p->memoryTypes[k].heapIndex = kinds[k].heap;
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
	r_vkGetPhysicalDeviceFormatProperties(REAL(d), f, p);
	if (o_float && f == VK_FORMAT_D24_UNORM_S8_UINT)
		memset(p, 0, sizeof(*p));
	/* (a depth format's uses: that it can be drawn to, no more: sampled,
	   filtered and copied from are not promised with a stencil) */
	if (o_least && (f == VK_FORMAT_D24_UNORM_S8_UINT || f == VK_FORMAT_D32_SFLOAT_S8_UINT))
		p->optimalTilingFeatures &= VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT;
	/* (floats and whole numbers of 32 bits: read, never filtered) */
	if (o_least && (f == VK_FORMAT_R32G32B32A32_SFLOAT || f == VK_FORMAT_R32G32B32A32_SINT))
		p->optimalTilingFeatures &= ~(VkFlags)VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
	/* WATCH_CARD: no 24-bit depth on the red card, with a stencil (129) or
	   without (125); no 16-bit depth with a stencil (128) on the green one */
	if (((card == RED || card == POWER) && (f == 125 || f == VK_FORMAT_D24_UNORM_S8_UINT)) || (card == GREEN && f == 128))
		memset(p, 0, sizeof(*p));
}
static VkFlags format_uses(uint32_t format, int linear)
{
	VkFormatProperties p;
	memset(&p, 0, sizeof(p));
	if (!open_card && !made_card)
		return ~(VkFlags)0;
	vkGetPhysicalDeviceFormatProperties(open_card ? open_card : made_card, format, &p);
	return linear ? p.linearTilingFeatures : p.optimalTilingFeatures;
}
EXPORT void vkGetPhysicalDeviceFeatures(VkPhysicalDevice d, port_vk_physical_device_features *f)
{
	r_vkGetPhysicalDeviceFeatures(REAL(d), f);
	if (o_least)
		memset((char *)f + sizeof(f->words[0]), 0, sizeof(*f) - sizeof(f->words[0]));   /* (the first is promised) */
	/* WATCH_CARD: no textures in the phones' two compressed forms on the
	   green and the red card; no 64-bit floats in shaders on the blue one */
	if (card == GREEN || card == RED)
		f->words[20] = f->words[21] = 0;
	if (card == BLUE || PHONE)
		f->words[F_FLOAT64] = 0;
	if (card == POWER)
		f->words[PORT_VK_FEATURE_OCCLUSION_QUERY_PRECISE] = 0;
	if (card == ADRENO)
		f->words[F_INT64] = 0;
}
EXPORT void vkGetPhysicalDeviceFeatures2(VkPhysicalDevice d, port_vk_physical_device_features2 *f)
{
	if (r_features2)
		r_features2(REAL(d), f);
	vkGetPhysicalDeviceFeatures(d, &f->features);
}
/* what an image may be at most: the host's own device's answer, held to what
   the card played says of the format and of a side and the layers */
EXPORT VkResult vkGetPhysicalDeviceImageFormatProperties(VkPhysicalDevice d, uint32_t f, uint32_t type, uint32_t tiling,
	VkFlags usage, VkFlags flags, VkImageFormatProperties *most)
{
	VkResult const r = r_image_most(REAL(d), f, type, tiling, usage, flags, most);
	port_vk_physical_device_properties p;
	VkFormatProperties uses;
	if (r != VK_SUCCESS)
		return r;
	vkGetPhysicalDeviceFormatProperties(d, f, &uses);
	if (!uses.optimalTilingFeatures)
		return -11;                                  /* VK_ERROR_FORMAT_NOT_SUPPORTED */
	vkGetPhysicalDeviceProperties(d, &p);
	if (most->maxExtent.width > p.rest.limits.maxImageDimension2D)
		most->maxExtent.width = p.rest.limits.maxImageDimension2D;
	if (most->maxExtent.height > p.rest.limits.maxImageDimension2D)
		most->maxExtent.height = p.rest.limits.maxImageDimension2D;
	if (most->maxArrayLayers > p.rest.limits.maxImageArrayLayers)
		most->maxArrayLayers = p.rest.limits.maxImageArrayLayers;
	return r;
}
EXPORT VkResult vkCreateDevice(VkPhysicalDevice p, const VkDeviceCreateInfo *i, const void *a, VkDevice *d)
{
	static char const *const order_name = "VK_EXT_rasterization_order_attachment_access";
	VkResult r;
	FAIL(vkCreateDevice);
	if (card_of(p) && getenv("WATCH_BROKEN") && strstr(card_of(p)->name, getenv("WATCH_BROKEN")))
		return -3;
	{
		/* (the families given are the host's first) */
		VkDeviceCreateInfo info = *i;
		VkDeviceQueueCreateInfo queue = i->pQueueCreateInfos[0];
		if (families_played)
		{
			family_open = (int)queue.queueFamilyIndex;
			queue.queueFamilyIndex = 0;
			info.pQueueCreateInfos = &queue;
		}
		if (o_least && i->pEnabledFeatures)
		{
			VkBool32 const *asked = i->pEnabledFeatures;
			uint32_t k;
			for (k = 1; k < PORT_VK_FEATURE_WORDS; k++)
				if (asked[k])
					report("a feature this card does not have");
		}
		if (o_least && i->enabledExtensionCount)
			report("an extension this card does not have");
		{
			/* what the device is opened with (needs, above). A made-up card
			   says no to what it has not, as a card's driver does */
			port_vk_physical_device_features has;
			uint32_t k;
			memset(made_enabled, 0, sizeof(made_enabled));
			if (i->pEnabledFeatures)
				memcpy(made_enabled, i->pEnabledFeatures, sizeof(made_enabled));
			made_ordered = 0;
			for (k = 0; k < i->enabledExtensionCount; k++)
				made_ordered |= strstr(i->ppEnabledExtensionNames[k], "rasterization_order_attachment_access") != NULL;
			if (card)
			{
				vkGetPhysicalDeviceFeatures(p, &has);
				for (k = 0; k < PORT_VK_FEATURE_WORDS; k++)
					if (made_enabled[k] && !has.words[k])
						return -8;               /* VK_ERROR_FEATURE_NOT_PRESENT */
				if (made_ordered && (card != MALI || strcmp(i->ppEnabledExtensionNames[0], ORDER_OLDER)))
					return -7;                   /* VK_ERROR_EXTENSION_NOT_PRESENT */
				if (made_ordered)
					info.ppEnabledExtensionNames = &order_name;    /* (the host's own device has it under its newer name) */
			}
		}
		r = r_vkCreateDevice(REAL(p), &info, a, d);
	}
	made_card = p;
	return r;
}
static void forget_all(void)
{
	struct object *o;
	int i;
	hangs = held_count = 0;
	live = 0;
	live_mb = 0;
	for (i = 0; i < 65536; i++)
		while ((o = table[i]) != NULL)
		{
			o->used = 0;
			drop(o->kind, o->handle);
		}
	finished = recording - 1;
	write_log();
}
EXPORT void vkDestroyDevice(VkDevice d, const void *a)
{
	int i, kind;
	struct object *o;
	unsigned long left[LAYOUT + 1] = { 0 };
	data_read("vkDestroyDevice");
	if (d != open_device)
	{
		r_vkDestroyDevice(d, a);
		return;
	}
	if (hangs)
		report("a device that hangs is destroyed");
	open_device = NULL;
	for (i = 0; i < 65536; i++)
		for (o = table[i]; o; o = o->next)
			left[o->kind]++;
	/* (the sets go with their pool, the command buffers with theirs) */
	for (kind = 1; kind <= LAYOUT; kind++)
		if (left[kind] && kind != SET && kind != COMMANDS)
			report("left when the device goes: %lu %ss", left[kind], kind_names[kind]);
	/* another device's may have the same names */
	forget_all();
	r_vkDestroyDevice(d, a);
}
EXPORT void vkGetDeviceQueue(VkDevice d, uint32_t f, uint32_t i, VkQueue *q)
{
	r_vkGetDeviceQueue(d, families_played ? 0 : f, i, q);
	if (d != open_device)
	{
		if (hangs)
			forget_all();                    /* (left where it was: another device's may have the same names) */
		hangs = 0;
		open_device = d;
		open_card = made_card;
		memcpy(enabled, made_enabled, sizeof(enabled));
		ordered = made_ordered;
		devices_n++;
		device_submits = 0;
		is_lost = 0;
	}
}

/* ---- submissions ---- */
static struct { VkQueue queue; VkCommandBuffer commands[2]; uint32_t count; VkFence fence; } held[16];
static int status_asked;
static VkResult let_go(void)
{
	int i, n = held_count;
	VkResult r = 0;
	held_count = 0;
	status_asked = 0;
	for (i = 0; i < n; i++)
	{
		VkSubmitInfo s;
		VkResult one;
		memset(&s, 0, sizeof(s));
		s.sType = 4;
		s.commandBufferCount = held[i].count;
		s.pCommandBuffers = held[i].commands;
		one = r_vkQueueSubmit(held[i].queue, held[i].count != 0, &s, held[i].fence);
		if (one)
			r = one;
	}
	return r;
}
EXPORT VkResult vkDeviceWaitIdle(VkDevice d)
{
	VkResult r;
	FAIL(vkDeviceWaitIdle);
	if (hangs)
	{
		hung_wait("vkDeviceWaitIdle", UINT64_MAX);
		return 0;
	}
	IN(vkDeviceWaitIdle);
	if (is_lost)
	{
		/* what was held back is never drawn, what was given ends (the host's
		   own device is not lost), and what was being recorded is over */
		held_count = 0;
		r_vkDeviceWaitIdle(d);
		all_finished(recording);
		recording++;
		hits++;
		OUT;
		return VK_ERROR_DEVICE_LOST;
	}
	let_go();
	r = r_vkDeviceWaitIdle(d);
	all_finished(recording - 1);
	OUT;
	return r;
}
EXPORT VkResult vkQueueSubmit(VkQueue q, uint32_t n, const VkSubmitInfo *s, VkFence fence)
{
	VkResult r = 0;
	uint32_t const buffers = n ? s->commandBufferCount : 0;
	uint32_t k;
	struct object *f;
	int gone;
	data_read("vkQueueSubmit");
	FAIL(vkQueueSubmit);
	drawing = pthread_self();
	has_drawn = 1;
	if (n && ++device_submits == lost_at("WATCH_LOST"))
		lose();
	LOST();
	IN(vkQueueSubmit);
	if (n && device_submits == lost_at("WATCH_HANG"))
	{
		hangs = 1;
		hangs_from = milliseconds();
	}
	gone = !there(FENCE, fence, "a submission");
	if (n > 1 || buffers > 2 || (n && !buffers))
		report("a submission of more than two command buffers (not followed)");
	for (k = 0; k < buffers && k < 2; k++)
	{
		if (!there(COMMANDS, (uintptr_t)s->pCommandBuffers[k], "a submission"))
		{
			gone = 1;
			continue;
		}
		f = find(COMMANDS, (uintptr_t)s->pCommandBuffers[k]);
		if (f->flags != 2)
		{
			report("a command buffer given that was not ended");
			gone = 1;
		}
		if (f->pending && f->submission > finished)
			report("a command buffer given while its last commands are out");
		if ((s->pCommandBuffers[k] == frame_commands) != (k == buffers - 1))
		{
			report("the command buffers of a submission in another order than they were made for");
			gone = 1;
		}
	}
	if (gone)
	{
		/* (the host's driver is not given it) */
		OUT;
		return -3;
	}
	f = fence ? find(FENCE, fence) : NULL;
	if (f)
	{
		if (f->pending)
			report("a fence given twice");
		f->pending = 1;
		f->submission = n ? recording : recording - 1;       /* (none: all that was given) */
	}
	for (k = 0; k < buffers && k < 2; k++)
	{
		f = find(COMMANDS, (uintptr_t)s->pCommandBuffers[k]);
		f->pending = 1;
		f->submission = recording;
	}
	if (n)
	{
		recording++;
		submits_n++;
	}
	if (hangs)
		;                                    /* (never given to the host's own) */
	else if (o_lazy)
	{
		if (held_count == 16)
			let_go();
		held[held_count].queue = q;
		for (k = 0; k < buffers && k < 2; k++)
			held[held_count].commands[k] = s->pCommandBuffers[k];
		held[held_count].count = k;
		held[held_count++].fence = fence;
	}
	else
		r = r_vkQueueSubmit(q, n, s, fence);
	if (submits_n % 256 == 0)
		write_log();
	OUT;
	return r;
}
EXPORT VkResult vkQueueWaitIdle(VkQueue q)
{
	VkResult r;
	FAIL(vkQueueWaitIdle);
	LOST();
	if (hangs)
	{
		hung_wait("vkQueueWaitIdle", UINT64_MAX);
		return 0;
	}
	IN(vkQueueWaitIdle);
	r = let_go();
	if (!r)
		r = r_vkQueueWaitIdle(q);
	all_finished(recording - 1);
	OUT;
	return r;
}
EXPORT VkResult vkCreateFence(VkDevice d, const VkFenceCreateInfo *i, const void *a, VkFence *f)
{
	VkResult r;
	FAIL(vkCreateFence);
	r = r_vkCreateFence(d, i, a, f);
	if (!r)
		make(FENCE, *f);
	return r;
}
EXPORT void vkDestroyFence(VkDevice d, VkFence f, const void *a)
{
	drop(FENCE, f);
	r_vkDestroyFence(d, f, a);
}
EXPORT VkResult vkResetFences(VkDevice d, uint32_t n, const VkFence *f)
{
	uint32_t i;
	FAIL(vkResetFences);
	pthread_mutex_lock(&lock);
	for (i = 0; i < n; i++)
		if (!there(FENCE, f[i], "a fence taken back"))
		{
			pthread_mutex_unlock(&lock);
			return -3;
		}
	for (i = 0; i < n; i++)
	{
		struct object *o = find(FENCE, f[i]);
		if (o && o->pending && o->submission > finished)
			report("a fence taken back while its submission is out");
		if (o)
			o->pending = 0;
	}
	pthread_mutex_unlock(&lock);
	return r_vkResetFences(d, n, f);
}
EXPORT VkResult vkWaitForFences(VkDevice d, uint32_t n, const VkFence *f, VkBool32 all, uint64_t t)
{
	VkResult r;
	uint32_t i;
	data_read("vkWaitForFences");
	FAIL(vkWaitForFences);
	LOST();
	if (hangs)
	{
		if (!still_silent())
			return 0;
		hung_wait("vkWaitForFences", t);
		return VK_TIMEOUT;
	}
	pthread_mutex_lock(&lock);
	for (i = 0; i < n; i++)
		if (!there(FENCE, f[i], "a wait"))
		{
			pthread_mutex_unlock(&lock);
			return -3;
		}
	pthread_mutex_unlock(&lock);
	slow("vkWaitForFences");
	pthread_mutex_lock(&lock);
	let_go();
	pthread_mutex_unlock(&lock);
	r = r_vkWaitForFences(d, n, f, all, t);
	pthread_mutex_lock(&lock);
	for (i = 0; !r && i < n; i++)
	{
		struct object *o = find(FENCE, f[i]);
		if (o && o->pending)
			all_finished(o->submission);
	}
	pthread_mutex_unlock(&lock);
	return r;
}
EXPORT VkResult vkGetFenceStatus(VkDevice d, VkFence f)
{
	VkResult r;
	struct object *o;
	FAIL(vkGetFenceStatus);
	LOST();
	if (hangs)
		return 1;
	pthread_mutex_lock(&lock);
	if (!there(FENCE, f, "a fence asked"))
	{
		pthread_mutex_unlock(&lock);
		return -3;
	}
	if (held_count && ++status_asked > 40)
		let_go();
	r = r_vkGetFenceStatus(d, f);
	o = find(FENCE, f);
	if (!r && o && o->pending)
		all_finished(o->submission);
	pthread_mutex_unlock(&lock);
	return r;
}
EXPORT VkResult vkCreateCommandPool(VkDevice d, const VkCommandPoolCreateInfo *i, const void *a, VkCommandPool *p)
{
	VkCommandPoolCreateInfo info = *i;
	FAIL(vkCreateCommandPool);
	if (families_played)
	{
		if ((int)info.queueFamilyIndex != family_open)
			report("a command pool of another family than the device's queue");
		info.queueFamilyIndex = 0;
	}
	return r_vkCreateCommandPool(d, &info, a, p);
}
EXPORT void vkDestroyCommandPool(VkDevice d, VkCommandPool p, const void *a)
{
	if (recording > finished + 1)
		report("the command pool destroyed while commands are out");
	/* what was being recorded in it goes with it, and was never given */
	all_finished(recording);
	recording++;
	r_vkDestroyCommandPool(d, p, a);
}
EXPORT VkResult vkAllocateCommandBuffers(VkDevice d, const VkCommandBufferAllocateInfo *i, VkCommandBuffer *c)
{
	VkResult r;
	uint32_t k;
	FAIL(vkAllocateCommandBuffers);
	r = r_vkAllocateCommandBuffers(d, i, c);
	for (k = 0; !r && k < i->commandBufferCount; k++)
		make(COMMANDS, (uintptr_t)c[k]);
	return r;
}
EXPORT VkResult vkBeginCommandBuffer(VkCommandBuffer c, const VkCommandBufferBeginInfo *i)
{
	struct object *o;
	FAIL(vkBeginCommandBuffer);
	IN(vkBeginCommandBuffer);
	o = find(COMMANDS, (uintptr_t)c);
	if (!o)
	{
		report("a command buffer begun that is gone");
		OUT;
		return -3;
	}
	if (o->submission > finished)
		report("a command buffer begun while its commands are out");
	o->flags = 1;
	o = frame_commands ? find(COMMANDS, (uintptr_t)frame_commands) : NULL;
	if (!o || o->flags != 1 || frame_commands == c)
	{
		frame_commands = c;
		memset(&now, 0, sizeof(now));
		compute_pipeline = compute_set = NULL;
	}
	OUT;
	return r_vkBeginCommandBuffer(c, i);
}
EXPORT VkResult vkEndCommandBuffer(VkCommandBuffer c)
{
	struct object *o;
	int i;
	FAIL(vkEndCommandBuffer);
	IN(vkEndCommandBuffer);
	outside("the commands' end");
	/* a buffer copies went into is the processor's to read once these are
	   finished: only if a barrier gave the copy to it */
	for (o = followed; o; o = o->next_followed)
		for (i = 0; o->kind == BUFFER && i < o->count; i++)
			if (o->list[i].write && (o->list[i].stage & 0x1000) && !(o->list[i].avail && (o->list[i].seen_stage & 0x4000) &&
				(o->list[i].seen_access & 0x2000)))
				report("no order: buffer, the processor's read (host) after %s", o->list[i].what);
	if ((o = find(COMMANDS, (uintptr_t)c)))
	{
		if (o->flags != 1)
			report("a command buffer ended that was not begun");
		o->flags = 2;
	}
	OUT;
	return r_vkEndCommandBuffer(c);
}

/* ---- memory, images, buffers ---- */
EXPORT VkResult vkCreateImage(VkDevice d, const VkImageCreateInfo *i, const void *a, VkImage *h)
{
	VkResult r;
	struct object *o;
	uint32_t side = i->extent.width > i->extent.height ? i->extent.width : i->extent.height, chain = 1;
	FAIL(vkCreateImage);
	if ((o_least || card) && (side > own_limits.maxImageDimension2D || i->arrayLayers > own_limits.maxImageArrayLayers ||
		i->samples != 1))
		report("an image past this card's limits");
	{
		/* what the card says its format can be used for */
		VkFlags const uses = format_uses(i->format, i->tiling == 1);
		if (!uses)
		{
			report("an image of a format this card has not (%u)", i->format);
			if (card)
				return -11;                  /* VK_ERROR_FORMAT_NOT_SUPPORTED, as its driver may say */
		}
		else if (((i->usage & 0x4) && !(uses & 0x1)) || ((i->usage & 0x8) && !(uses & 0x2)) ||
			((i->usage & 0x10) && !(uses & 0x80)) || ((i->usage & 0x20) && !(uses & 0x200)) ||
			((i->usage & 0x80) && !(uses & 0x280)))
			report("an image for a use its format has not on this card (format %u, uses %x)", i->format, i->usage);
		if (!i->usage)
			report("an image for no use");
		if (i->initialLayout != 0 && i->initialLayout != 8)
			report("a new image in a layout of its own");
	}
	r = r_vkCreateImage(d, i, a, h);
	if (r)
		return r;
	pthread_mutex_lock(&lock);
	o = make(IMAGE, *h);
	o->layout = i->initialLayout;
	o->format = i->format;
	o->width = i->extent.width;
	o->height = i->extent.height;
	o->levels = i->mipLevels;
	o->layers = i->arrayLayers;
	o->usage = i->usage;
	o->flags = i->flags;
	o->linear = i->tiling == 1;
	o->depth = i->format == 129 || i->format == 130;
	while (side >> chain)
		chain++;
	if (i->mipLevels > chain)
		report("an image of more levels than its size has");
	if (side > 4096)
		report("an image over 4096 a side (the least a card promises)");
	if (o_layers && i->arrayLayers > o_layers)
		report("an image of more layers than the device takes");
	if (i->arrayLayers > 256)
		report("an image of over 256 layers (the least a card promises)");
	if ((i->flags & 0x10) && (i->extent.width != i->extent.height || i->arrayLayers < 6))
		report("a cube image that is not square or has fewer than six layers");
	pthread_mutex_unlock(&lock);
	return r;
}
EXPORT void vkDestroyImage(VkDevice d, VkImage i, const void *a)
{
	pthread_mutex_lock(&lock);
	drop(IMAGE, i);
	pthread_mutex_unlock(&lock);
	r_vkDestroyImage(d, i, a);
}
EXPORT void vkGetImageMemoryRequirements(VkDevice d, VkImage i, VkMemoryRequirements *m)
{
	struct object *o;
	r_vkGetImageMemoryRequirements(d, i, m);
	if (kind_count)
		m->memoryTypeBits = image_kinds;
	pthread_mutex_lock(&lock);
	if ((o = find(IMAGE, i)))
	{
		o->kinds_allowed = m->memoryTypeBits;
		o->alignment = m->alignment;
		o->needed = m->size;
	}
	pthread_mutex_unlock(&lock);
}
/* an image or a buffer is put into a piece of memory: 1 when the piece is
   there; the requirements asked for it must allow the place */
static int put(struct object *o, VkDeviceMemory m, VkDeviceSize at)
{
	struct object *k = find(MEMORY, m);
	char const *const what = kind_names[o->kind];
	if (!k)
	{
		report("%s %s put into memory that is gone", A_KIND(o->kind), what);
		return 0;
	}
	if (o->memory)
		report("%s %s put into memory twice", A_KIND(o->kind), what);
	o->memory = m;
	o->memory_serial = k->serial;
	o->bound_at = at;
	if (o->kinds_allowed && !(o->kinds_allowed & 1u << k->memory_kind))
		report("%s %s in a kind of memory its requirements do not allow", A_KIND(o->kind), what);
	if (o->alignment && at % o->alignment)
		report("%s %s at a place in its memory that its alignment does not allow", A_KIND(o->kind), what);
	if (o->needed && at + o->needed > k->size)
		report("%s %s that does not fit in its memory", A_KIND(o->kind), what);
	if (!o->needed)
		report("%s %s put into memory before its requirements were asked", A_KIND(o->kind), what);
	/* (two images in one piece keep clear of each other; no image and buffer
	   share one) */
	if (o->kind == IMAGE && k->bound_images)
	{
		struct object *other;
		for (other = followed; other; other = other->next_followed)
			if (other != o && other->kind == IMAGE && other->memory == m && other->memory_serial == k->serial &&
				at < other->bound_at + other->needed && other->bound_at < at + o->needed)
			{
				report("an image over another one in the same memory");
				break;
			}
	}
	if (o->kind == IMAGE ? k->bound_buffers : k->bound_images)
		if (own_limits.bufferImageGranularity > 1)
			report("an image and a buffer in one piece of memory, on a card that wants them %lu bytes apart",
				(unsigned long)own_limits.bufferImageGranularity);
	if (o->kind == IMAGE)
		k->bound_images++;
	else
		k->bound_buffers++;
	return 1;
}
EXPORT VkResult vkBindImageMemory(VkDevice d, VkImage i, VkDeviceMemory m, VkDeviceSize at)
{
	struct object *o;
	FAIL(vkBindImageMemory);
	pthread_mutex_lock(&lock);
	if (!(o = find(IMAGE, i)) || !put(o, m, at))
	{
		if (!o)
			report("an image put into memory that is gone itself");
		pthread_mutex_unlock(&lock);
		return -3;
	}
	if ((o = find(MEMORY, m)) && o->hollow)
		report("an image in memory that has no addresses");
	pthread_mutex_unlock(&lock);
	return r_vkBindImageMemory(d, i, m, at);
}
EXPORT VkResult vkCreateImageView(VkDevice d, const VkImageViewCreateInfo *i, const void *a, VkImageView *v)
{
	VkResult r;
	struct object *o, *image;
	FAIL(vkCreateImageView);
	pthread_mutex_lock(&lock);
	image = find(IMAGE, i->image);
	if (!image)
		report("a view made of an image that is gone");
	else
		lies(image);
	if (o_lock && finished < recording - 1)
		report("a view made while the driver draws: the thread stands until that is done, and nobody answers for the window");
	pthread_mutex_unlock(&lock);
	if (!image)
		return -3;
	r = r_vkCreateImageView(d, i, a, v);
	if (r)
		return r;
	pthread_mutex_lock(&lock);
	o = make(VIEW, *v);
	o->of = i->image;
	image = find(IMAGE, i->image);
	if (image)
	{
		o->of_serial = image->serial;
		if (i->viewType == 6)
			needs(F_CUBE_ARRAY, "a view of cube maps in rows");
		if ((i->viewType == 3 || i->viewType == 6) && !(image->flags & 0x10))
			report("a cube view of an image that was not made for one");
		if (i->subresourceRange.baseMipLevel + i->subresourceRange.levelCount > image->levels ||
			i->subresourceRange.baseArrayLayer + i->subresourceRange.layerCount > image->layers)
			report("a view past its image's levels or layers");
		if (i->format != image->format)
			report("a view of another format than its image's");
		if ((image->usage & 0x84) && image->depth && (i->subresourceRange.aspectMask & 6) == 6 && !(image->usage & 0x20))
			report("a view of both parts of a depth image to read");
	}
	pthread_mutex_unlock(&lock);
	return r;
}
EXPORT void vkDestroyImageView(VkDevice d, VkImageView v, const void *a)
{
	pthread_mutex_lock(&lock);
	drop(VIEW, v);
	pthread_mutex_unlock(&lock);
	r_vkDestroyImageView(d, v, a);
}
EXPORT VkResult vkCreateBuffer(VkDevice d, const VkBufferCreateInfo *i, const void *a, VkBuffer *b)
{
	VkResult r;
	struct object *o;
	FAIL(vkCreateBuffer);
	r = r_vkCreateBuffer(d, i, a, b);
	if (r)
		return r;
	pthread_mutex_lock(&lock);
	o = make(BUFFER, *b);
	o->size = i->size;
	o->usage = i->usage;
	pthread_mutex_unlock(&lock);
	return r;
}
EXPORT void vkDestroyBuffer(VkDevice d, VkBuffer b, const void *a)
{
	pthread_mutex_lock(&lock);
	drop(BUFFER, b);
	pthread_mutex_unlock(&lock);
	r_vkDestroyBuffer(d, b, a);
}
EXPORT void vkGetBufferMemoryRequirements(VkDevice d, VkBuffer b, VkMemoryRequirements *m)
{
	struct object *o;
	r_vkGetBufferMemoryRequirements(d, b, m);
	if (kind_count)
		m->memoryTypeBits = buffer_kinds;
	pthread_mutex_lock(&lock);
	if ((o = find(BUFFER, b)))
	{
		o->kinds_allowed = m->memoryTypeBits;
		o->alignment = m->alignment;
		o->needed = m->size;
	}
	pthread_mutex_unlock(&lock);
}
EXPORT VkResult vkBindBufferMemory(VkDevice d, VkBuffer b, VkDeviceMemory m, VkDeviceSize at)
{
	struct object *o, *k;
	FAIL(vkBindBufferMemory);
	pthread_mutex_lock(&lock);
	o = find(BUFFER, b);
	k = find(MEMORY, m);
	if (!o || !put(o, m, at))
	{
		if (!o)
			report("a buffer put into memory that is gone itself");
		pthread_mutex_unlock(&lock);
		return -3;
	}
	if (o && k)
	{
		VkFlags const kind = kind_flags(k->memory_kind);
		if (k->hollow)
			report("a buffer in memory that has no addresses");
		/* (the card's own memory that the processor writes) */
		if (kind_count && (kind & 3) == 3)
			seen_buffers++;
		if (o->usage & 2)
			k->copied_into = o->usage;
	}
	pthread_mutex_unlock(&lock);
	return r_vkBindBufferMemory(d, b, m, at);
}
EXPORT VkResult vkAllocateMemory(VkDevice d, const VkMemoryAllocateInfo *i, const void *a, VkDeviceMemory *m)
{
	VkMemoryAllocateInfo info = *i;
	VkResult r;
	struct object *o;
	double mb = (double)i->allocationSize / 1048576.0;
	int hollow = 0;
	/* the card's own memory that the processor does not see counts against
	   WATCH_MB; a heap with room of its own (the window of the card's memory
	   that the processor writes) against that */
	uint32_t const kind = i->memoryTypeIndex;
	uint32_t const heap = kind_count && kind < kind_count ? kinds[kind].heap : 0;
	int const own = !kind_count || (kind < kind_count && kinds[kind].flags == 1);
	FAIL(vkAllocateMemory);
	if (kind_count && kind >= kind_count)
	{
		report("memory asked of a kind the card has not");
		return -2;
	}
	if ((o_mb && own && live_mb + mb > o_mb) || (!own && heap_mb[heap] && heap_live[heap] + mb > heap_mb[heap]))
	{
		hits++;
		if (!o_hollow)
			return -2;
		hollow = 1;
	}
	if (kind_count)
		info.memoryTypeIndex = 0;
	r = r_vkAllocateMemory(d, &info, a, m);
	if (r)
		return r;
	if (o_fill)
	{
		void *bytes;
		if (!hollow && !r_vkMapMemory(d, *m, 0, info.allocationSize, 0, &bytes))
		{
			uint32_t *w = bytes;
			size_t n = info.allocationSize / 4, k;
			for (k = 0; k < n; k++)
				w[k] = (uint32_t)k * 2654435761u ^ 0x5a5a5a5au;
			r_vkUnmapMemory(d, *m);
		}
	}
	pthread_mutex_lock(&lock);
	o = make(MEMORY, *m);
	o->memory_kind = i->memoryTypeIndex;
	o->size = i->allocationSize;
	o->hollow = hollow;
	o->mb = !hollow && own ? mb : 0;
	if (!own && heap_mb[heap])
	{
		heap_live[heap] += mb;
		o->heap_counted = (int)heap + 1;
	}
	live_mb += o->mb;
	if (live_mb > max_mb)
		max_mb = live_mb;
	total_allocs++;
	if (++live > max_live)
	{
		max_live = live;
		if (live == 4097)
			report("over 4096 allocations at once (the least a card promises)");
	}
	pthread_mutex_unlock(&lock);
	return r;
}
EXPORT void vkFreeMemory(VkDevice d, VkDeviceMemory m, const void *a)
{
	struct object *o;
	pthread_mutex_lock(&lock);
	o = find(MEMORY, m);
	if (o)
	{
		live--;
		live_mb -= o->mb;
		if (o->heap_counted)
			heap_live[o->heap_counted - 1] -= (double)o->size / 1048576.0;
		if (o->card_wrote)
			report("memory that is not coherent let go after the card wrote it, and the processor never asked to see what "
				"was written");
		free(o->own);
		o->own = NULL;
	}
	drop(MEMORY, m);
	pthread_mutex_unlock(&lock);
	r_vkFreeMemory(d, m, a);
}
static int quick_kind(void)
{
	uint32_t k;
	for (k = 0; k < kind_count && (kinds[k].flags & 0xe) != 0xe; k++)
		;
	return k < kind_count;
}
EXPORT VkResult vkMapMemory(VkDevice d, VkDeviceMemory m, VkDeviceSize at, VkDeviceSize n, VkFlags f, void **p)
{
	struct object *o;
	FAIL(vkMapMemory);
	pthread_mutex_lock(&lock);
	o = find(MEMORY, m);
	if (!o)
		report("memory mapped that is gone");
	else if (kind_count && !(kind_flags(o->memory_kind) & 2))
		report("memory the processor cannot see is mapped");
	else
	{
		if (o->mapped)
			report("memory mapped that is mapped already");
		if (at >= o->size || (n != ~(VkDeviceSize)0 && at + n > o->size))
			report("memory mapped past its end");
		o->mapped = 1;
		/* (where the card has a kind both sides may use that the processor
		   reads quickly) */
		if (kind_count && o->copied_into && !(kind_flags(o->memory_kind) & 8) && quick_kind())
			report("a buffer copies go into (usage %x) in memory the processor reads uncached", o->copied_into);
	}
	pthread_mutex_unlock(&lock);
	if (!o || (kind_count && !(kind_flags(o->memory_kind) & 2)))
		return -5;
	if (o->hollow)
	{
		*p = (void *)(uintptr_t)-1;
		return 0;
	}
	return r_vkMapMemory(d, m, at, n, f, p);
}
EXPORT void vkUnmapMemory(VkDevice d, VkDeviceMemory m)
{
	struct object *o;
	pthread_mutex_lock(&lock);
	o = find(MEMORY, m);
	if (!o)
		report("memory unmapped that is gone");
	else if (!o->mapped)
		report("memory unmapped that is not mapped");
	if (o)
		o->mapped = 0;
	pthread_mutex_unlock(&lock);
	if (o && !o->hollow)
		r_vkUnmapMemory(d, m);
}
/* what the processor wrote into memory that is not coherent is the card's to
   read from here on, and what the card wrote the processor's (WATCH_STALE) */
static VkResult ranges(VkDevice d, uint32_t n, const mapped_range *r, int flush)
{
	uint32_t k;
	pthread_mutex_lock(&lock);
	for (k = 0; k < n; k++)
	{
		struct object *o = find(MEMORY, r[k].memory);
		if (!o || !o->mapped)
		{
			report("memory %s that is %s", flush ? "flushed" : "asked to be seen", o ? "not mapped" : "gone");
			pthread_mutex_unlock(&lock);
			return -3;
		}
		/* a card takes such memory in pieces of its own size, 256 bytes at
		   the most: a range begins at a multiple of it and is one long, or
		   ends where the piece of memory does */
		if (r[k].offset % 256 || (r[k].size != ~0ull && r[k].size % 256 && r[k].offset + r[k].size != o->size))
			report("memory %s from a place or for a size that is no multiple of 256 bytes (what a card may ask)",
				flush ? "flushed" : "asked to be seen");
		if (flush)
			o->flushed = recording;
		else
			o->card_wrote = 0;
	}
	pthread_mutex_unlock(&lock);
	return flush ? (r_flush ? r_flush(d, n, r) : 0) : (r_invalidate ? r_invalidate(d, n, r) : 0);
}
EXPORT VkResult vkFlushMappedMemoryRanges(VkDevice d, uint32_t n, const mapped_range *r) { return ranges(d, n, r, 1); }
EXPORT VkResult vkInvalidateMappedMemoryRanges(VkDevice d, uint32_t n, const mapped_range *r) { return ranges(d, n, r, 0); }

/* ---- passes ---- */
EXPORT VkResult vkCreateRenderPass(VkDevice d, const VkRenderPassCreateInfo *i, const void *a, VkRenderPass *p)
{
	VkResult r;
	struct object *o;
	uint32_t k;
	VkSubpassDependency const *deps = i->pDependencies;
	VkSubpassDescription const *s = i->pSubpasses;
	FAIL(vkCreateRenderPass);
	r = r_vkCreateRenderPass(d, i, a, p);
	if (r)
		return r;
	pthread_mutex_lock(&lock);
	for (k = 0; k < i->attachmentCount; k++)
	{
		VkAttachmentDescription const *at = &i->pAttachments[k];
		int const colour = s->colorAttachmentCount && s->pColorAttachments[0].attachment == k;
		int const deep = s->pDepthStencilAttachment && s->pDepthStencilAttachment->attachment == k;
		VkFlags const uses = format_uses(at->format, 0);
		if (at->loadOp == 0 && at->initialLayout == 0)
			report("a pass keeps what an image in no layout holds");
		if ((colour && !(uses & 0x80)) || (deep && !(uses & 0x200)))
			report("a pass draws into a format this card does not draw into (%u)", at->format);
		if (at->finalLayout == 0 || at->finalLayout == 8)
			report("a pass leaves an image in no layout");
	}
	if ((s->flags & 0x70) && !ordered)
		report("a pass reads its target in the order drawn, an extension the device was not opened with");
	for (k = 0; k < i->dependencyCount; k++)
	{
		accesses_fit(deps[k].srcStageMask, deps[k].srcAccessMask, "a pass's order with what is before");
		accesses_fit(deps[k].dstStageMask, deps[k].dstAccessMask, "a pass's order with what is after");
	}
	o = make(PASS, *p);
	o->attachment_count = (int)i->attachmentCount;
	for (k = 0; k < i->attachmentCount && k < 3; k++)
		o->attachments[k] = i->pAttachments[k];
	o->colour = s->colorAttachmentCount ? (int)s->pColorAttachments[0].attachment : -1;
	o->deep = s->pDepthStencilAttachment ? (int)s->pDepthStencilAttachment->attachment : -1;
	if (o->colour >= 0)
		o->inside[o->colour] = s->pColorAttachments[0].layout;
	if (o->deep >= 0)
		o->inside[o->deep] = s->pDepthStencilAttachment->layout;
	o->input_count = (int)s->inputAttachmentCount;
	o->subpass_flags = s->flags;
	for (k = 0; k < i->dependencyCount; k++)
	{
		if (deps[k].srcSubpass == ~0u)
			o->in = deps[k], o->has_in = 1;
		else if (deps[k].dstSubpass == ~0u)
			o->out = deps[k], o->has_out = 1;
	}
	pthread_mutex_unlock(&lock);
	return r;
}
EXPORT void vkDestroyRenderPass(VkDevice d, VkRenderPass p, const void *a)
{
	drop(PASS, p);
	r_vkDestroyRenderPass(d, p, a);
}
EXPORT VkResult vkCreateFramebuffer(VkDevice d, const VkFramebufferCreateInfo *i, const void *a, VkFramebuffer *f)
{
	VkResult r;
	struct object *o;
	uint32_t k;
	struct object *pass;
	int gone = 0;
	FAIL(vkCreateFramebuffer);
	pthread_mutex_lock(&lock);
	gone = !there(PASS, i->renderPass, "a framebuffer made");
	for (k = 0; k < i->attachmentCount; k++)
	{
		struct object *v = find(VIEW, i->pAttachments[k]);
		if (!v || !still(IMAGE, v->of, v->of_serial))
		{
			report("a framebuffer made: %s that is gone", v ? "a view of an image" : "a view");
			gone = 1;
		}
	}
	pthread_mutex_unlock(&lock);
	if (gone)
		return -3;
	r = r_vkCreateFramebuffer(d, i, a, f);
	if (r)
		return r;
	pthread_mutex_lock(&lock);
	o = make(FRAMEBUFFER, *f);
	o->width = i->width;
	o->height = i->height;
	o->view_count = (int)i->attachmentCount;
	pass = find(PASS, i->renderPass);
	if (pass && pass->attachment_count != (int)i->attachmentCount)
		report("a framebuffer of another count of images than its pass has");
	for (k = 0; k < i->attachmentCount && k < 3; k++)
	{
		struct object *v = find(VIEW, i->pAttachments[k]), *image = v ? find(IMAGE, v->of) : NULL;
		o->views[k] = i->pAttachments[k];
		o->view_serials[k] = v ? v->serial : 0;
		if (image && pass && (int)k < pass->attachment_count)
		{
			if (image->format != pass->attachments[k].format)
				report("a framebuffer's image is not of its pass's format");
			if (((int)k == pass->colour && !(image->usage & 0x10)) || ((int)k == pass->deep && !(image->usage & 0x20)) ||
				(pass->input_count && (int)k == pass->colour && !(image->usage & 0x80)))
				report("a framebuffer's image was not made for what its pass does with it (uses %x)", image->usage);
		}
		if (image && (image->width < i->width || image->height < i->height))
			report("a framebuffer larger than its image");
	}
	pthread_mutex_unlock(&lock);
	return r;
}
EXPORT void vkDestroyFramebuffer(VkDevice d, VkFramebuffer f, const void *a)
{
	pthread_mutex_lock(&lock);
	drop(FRAMEBUFFER, f);
	pthread_mutex_unlock(&lock);
	r_vkDestroyFramebuffer(d, f, a);
}

static struct object *image_of_view(uint64_t view)
{
	struct object *v = find(VIEW, view);
	use(v);
	return v ? still(IMAGE, v->of, v->of_serial) : NULL;
}

EXPORT void vkCmdPipelineBarrier(VkCommandBuffer c, VkFlags src, VkFlags dst, VkFlags flags, uint32_t mn,
	const void *mp, uint32_t bn,
	const void *bp, uint32_t in, const VkImageMemoryBarrier *ip)
{
	VkMemoryBarrier const *m = mp;
	buffer_barrier const *b = bp;
	uint32_t k;
	struct object *o;
	int gone = 0;
	INTO(vkCmdPipelineBarrier);
	outside("a barrier");
	for (k = 0; k < mn; k++)
	{
		accesses_fit(src, m[k].srcAccessMask, "a barrier's source");
		accesses_fit(dst, m[k].dstAccessMask, "a barrier's destination");
	}
	for (k = 0; k < bn; k++)
	{
		accesses_fit(src, b[k].src, "a barrier's source");
		accesses_fit(dst, b[k].dst, "a barrier's destination");
		gone |= !there(BUFFER, b[k].buffer, "a barrier");
	}
	for (k = 0; k < in; k++)
	{
		VkImageSubresourceRange const *range = &ip[k].subresourceRange;
		accesses_fit(src, ip[k].srcAccessMask, "a barrier's source");
		accesses_fit(dst, ip[k].dstAccessMask, "a barrier's destination");
		if (!(o = find(IMAGE, ip[k].image)))
		{
			report("a barrier: an image that is gone");
			gone = 1;
			continue;
		}
		lies(o);
		if (range->baseMipLevel || range->baseArrayLayer || (range->levelCount != ~0u && range->levelCount < o->levels) ||
			(range->layerCount != ~0u && range->layerCount < o->layers))
			report("a barrier of a part of an image (its layouts are followed whole)");
		if (o->depth ? (range->aspectMask & 6) != 6 : range->aspectMask != 1)
			report(o->depth ? "a barrier of one part alone of a depth and stencil image" : "a barrier of a part its image has not");
		if (ip[k].newLayout == 0 || ip[k].newLayout == 8)
			report("a barrier to no layout");
		if ((ip[k].newLayout == 2 && !(o->usage & 0x10)) || ((ip[k].newLayout == 3 || ip[k].newLayout == 4) && !(o->usage & 0x20)) ||
			(ip[k].newLayout == 5 && !(o->usage & 0x84)) || (ip[k].newLayout == 6 && !(o->usage & 0x1)) ||
			(ip[k].newLayout == 7 && !(o->usage & 0x2)))
			report("a barrier to layout %u of an image that was not made for it (uses %x)", ip[k].newLayout, o->usage);
		/* a change from no layout gives up what the image held */
		if (ip[k].oldLayout == 0 && ip[k].newLayout != 0)
			o->written = 0;
	}
	if (gone)
	{
		OUT;
		return;
	}
	for (o = followed; o; o = o->next_followed)
	{
		int named = 0;
		if (!o->count)
			continue;
		for (k = 0; o->kind == IMAGE && k < in; k++)
			named |= ip[k].image == o->handle;
		if (named)
			continue;       /* below, with its accesses */
		order_after(o, src, 0, dst, 0, 0);
		for (k = 0; k < mn; k++)
			order_after(o, src, m[k].srcAccessMask, dst, m[k].dstAccessMask, 1);
		for (k = 0; k < bn; k++)
			if (o->kind == BUFFER && b[k].buffer == o->handle)
				order_after(o, src, b[k].src, dst, b[k].dst, 1);
	}
	for (k = 0; k < in; k++)
	{
		o = find(IMAGE, ip[k].image);
		if (!o)
			continue;
		use(o);
		if (ip[k].oldLayout != 0 && ip[k].oldLayout != o->layout)
			report("a barrier from layout %u where the %s is in %u", ip[k].oldLayout, image_name(o), o->layout);
		if (ip[k].oldLayout != ip[k].newLayout)
			change_layout(o, src, ip[k].srcAccessMask, dst, ip[k].dstAccessMask, ip[k].newLayout, "a layout change");
		else
			order_after(o, src, ip[k].srcAccessMask, dst, ip[k].dstAccessMask, 1);
	}
	r_vkCmdPipelineBarrier(c, src, dst, flags, mn, mp, bn, bp, in, ip);
	OUT;
}
EXPORT void vkCmdBeginRenderPass(VkCommandBuffer c, const VkRenderPassBeginInfo *b, uint32_t contents)
{
	int k;
	INTO(vkCmdBeginRenderPass);
	outside("a pass");
	pass_now = find(PASS, b->renderPass);
	frame_now = find(FRAMEBUFFER, b->framebuffer);
	{
		/* (not passed on with something gone: the host's driver would draw
		   into memory it has given back) */
		int gone = !pass_now || !frame_now;
		if (gone)
			report("a pass begun: a %s that is gone", pass_now ? "framebuffer" : "pass");
		for (k = 0; frame_now && k < frame_now->view_count && k < 3; k++)
		{
			struct object *v = still(VIEW, frame_now->views[k], frame_now->view_serials[k]);
			if (!v || !still(IMAGE, v->of, v->of_serial))
			{
				report("a pass begun: its framebuffer's %s is gone", v ? "image" : "view");
				gone = 1;
			}
		}
		if (gone)
		{
			pass_now = frame_now = NULL;
			OUT;
			return;
		}
	}
	pass_number++;
	use(pass_now);
	use(frame_now);
	if (frame_now && (b->renderArea.offset.x < 0 || b->renderArea.offset.y < 0 ||
		(uint32_t)b->renderArea.offset.x + b->renderArea.extent.width > frame_now->width ||
		(uint32_t)b->renderArea.offset.y + b->renderArea.extent.height > frame_now->height))
		report("a pass's area outside its framebuffer");
	for (k = 0; pass_now && frame_now && k < pass_now->attachment_count; k++)
	{
		struct object *o = image_of_view(frame_now->views[k]);
		VkAttachmentDescription const *at = &pass_now->attachments[k];
		VkSubpassDependency d = { ~0u, 0, 0x1, 0x10000, 0, 0x10 | 0x80 | 0x100 | 0x200 | 0x400, 0 };
		if (!o)
			continue;
		use(o);
		if (o->layout != at->initialLayout && at->initialLayout)
			report("a pass that starts from layout %u where the %s is in %u", at->initialLayout, image_name(o), o->layout);
		if (!at->initialLayout)
			o->written = 0;                  /* (given up) */
		if (pass_now->has_in)
			d = pass_now->in;
		if (at->initialLayout != pass_now->inside[k])
			change_layout(o, d.srcStageMask, d.srcAccessMask, d.dstStageMask, d.dstAccessMask, pass_now->inside[k], "the pass's own layout change at its start");
		else if (pass_now->has_in)
			order_after(o, d.srcStageMask, d.srcAccessMask, d.dstStageMask, d.dstAccessMask, 1);
		in_pass = 1;
		if (k == pass_now->colour)
			touch(o, 0x400, at->loadOp ? 0x100 : 0x80, at->loadOp != 0, 0, ~0ull, "a pass's load");
		else
			touch(o, 0x100, at->loadOp ? 0x400 : 0x200, at->loadOp != 0, 0, ~0ull, "a pass's load");
		in_pass = 0;
	}
	in_pass = 1;
	r_vkCmdBeginRenderPass(c, b, contents);
	OUT;
}
EXPORT void vkCmdEndRenderPass(VkCommandBuffer c)
{
	int k;
	INTO(vkCmdEndRenderPass);
	if (!in_pass)
		report("a pass ended outside one");
	for (k = 0; pass_now && frame_now && k < pass_now->attachment_count; k++)
	{
		struct object *o = image_of_view(frame_now->views[k]);
		VkAttachmentDescription const *at = &pass_now->attachments[k];
		VkSubpassDependency d = { 0, ~0u, 0x10000, 0x2000, 0x10 | 0x80 | 0x100 | 0x200 | 0x400, 0, 0 };
		if (!o)
			continue;
		touch(o, k == pass_now->colour ? 0x400 : 0x200, k == pass_now->colour ? 0x100 : 0x400, 1, 0, ~0ull, "a pass's store");
		if (pass_now->has_out)
			d = pass_now->out;
		if (at->finalLayout != pass_now->inside[k])
			change_layout(o, d.srcStageMask, d.srcAccessMask, d.dstStageMask, d.dstAccessMask, at->finalLayout, "the pass's own layout change at its end");
		else if (pass_now->has_out)
			order_after(o, d.srcStageMask, d.srcAccessMask, d.dstStageMask, d.dstAccessMask, 1);
	}
	in_pass = 0;
	r_vkCmdEndRenderPass(c);
	OUT;
}
EXPORT void vkCmdClearAttachments(VkCommandBuffer c, uint32_t n, const VkClearAttachment *a, uint32_t rn,
	const VkClearRect *r)
{
	uint32_t k;
	INTO(vkCmdClearAttachments);
	if (!in_pass)
		report("a clear outside a pass");
	for (k = 0; frame_now && k < rn; k++)
		if (r[k].rect.offset.x < 0 || r[k].rect.offset.y < 0 || !r[k].rect.extent.width || !r[k].rect.extent.height ||
			(uint32_t)r[k].rect.offset.x + r[k].rect.extent.width > frame_now->width ||
			(uint32_t)r[k].rect.offset.y + r[k].rect.extent.height > frame_now->height)
			report("a clear outside the pass's area or of no size");
	for (k = 0; pass_now && frame_now && k < n; k++)
	{
		if ((a[k].aspectMask & 1) && pass_now->colour >= 0)
			touch(image_of_view(frame_now->views[pass_now->colour]), 0x400, 0x100, 1, 0, ~0ull, "a clear");
		if ((a[k].aspectMask & 6) && pass_now->deep >= 0)
			touch(image_of_view(frame_now->views[pass_now->deep]), 0x300, 0x400, 1, 0, ~0ull, "a clear");
		if (((a[k].aspectMask & 6) && pass_now->deep < 0) || ((a[k].aspectMask & 1) && pass_now->colour < 0))
			report("a clear of a part the pass does not have");
	}
	r_vkCmdClearAttachments(c, n, a, rn, r);
	OUT;
}

/* ---- copies ---- */
static void copy_region(struct object *b, struct object *i, VkBufferImageCopy const *r, uint64_t *start, uint64_t *end)
{
	uint32_t texel = !i ? 4 : i->format == 109 || i->format == 108 ? 16 : r->imageSubresource.aspectMask == 4 ? 1 : 4;
	uint32_t row = r->bufferRowLength ? r->bufferRowLength : r->imageExtent.width;
	uint32_t rows = r->bufferImageHeight ? r->bufferImageHeight : r->imageExtent.height;
	uint32_t layers = r->imageSubresource.layerCount;
	uint32_t w, h;
	if (i && (i->depth ? r->imageSubresource.aspectMask != 2 && r->imageSubresource.aspectMask != 4 :
		r->imageSubresource.aspectMask != 1))
		report(i->depth ? "a copy of both parts of a depth and stencil image at once, or of neither" :
			"a copy of a part its image has not");
	*start = r->bufferOffset;
	*end = r->bufferOffset + ((uint64_t)row * rows * (layers - 1) + (uint64_t)row * (r->imageExtent.height - 1) + r->imageExtent.width) * texel;
	if (r->bufferOffset % (texel < 4 ? 4 : texel))
		report("a copy at a place in its buffer that is no multiple of the pixel's %u bytes", texel < 4 ? 4 : texel);
	if (b && *end > b->size)
		report("a copy past its buffer's end");
	if (!i)
		return;
	w = i->width >> r->imageSubresource.mipLevel;
	h = i->height >> r->imageSubresource.mipLevel;
	w = w ? w : 1;
	h = h ? h : 1;
	if (r->imageSubresource.mipLevel >= i->levels || r->imageSubresource.baseArrayLayer + layers > i->layers ||
		(uint32_t)r->imageOffset.x + r->imageExtent.width > w || (uint32_t)r->imageOffset.y + r->imageExtent.height > h ||
		r->imageOffset.x < 0 || r->imageOffset.y < 0)
		report("a copy past its image's edge (%s)", image_name(i));
}
EXPORT void vkCmdCopyBufferToImage(VkCommandBuffer c, VkBuffer b, VkImage i, uint32_t layout, uint32_t n,
	const VkBufferImageCopy *r)
{
	struct object *bo = find(BUFFER, b), *io = find(IMAGE, i);
	uint32_t k;
	uint64_t s, e;
	INTO(vkCmdCopyBufferToImage);
	outside("a copy");
	if (!bo || !io)
	{
		report("a copy: a%s that is gone", bo ? "n image" : " buffer");
		OUT;
		return;
	}
	if (!(bo->usage & 0x1) || !(io->usage & 0x2))
		report("a copy from a buffer or into an image that was not made for it");
	if (layout != 7 && layout != 1)
		report("a copy into an image in a layout that is not for it (%u)", layout);
	for (k = 0; k < n; k++)
	{
		copy_region(bo, io, &r[k], &s, &e);
		touch(bo, 0x1000, 0x800, 0, s, e, "a fill reads it");
	}
	if (io && io->layout != layout)
		report("a copy into an image in another layout");
	touch(io, 0x1000, 0x1000, 1, 0, ~0ull, "a fill");
	r_vkCmdCopyBufferToImage(c, b, i, layout, n, r);
	OUT;
}
EXPORT void vkCmdCopyImageToBuffer(VkCommandBuffer c, VkImage i, uint32_t layout, VkBuffer b, uint32_t n,
	const VkBufferImageCopy *r)
{
	struct object *bo = find(BUFFER, b), *io = find(IMAGE, i);
	uint32_t k;
	uint64_t s, e;
	INTO(vkCmdCopyImageToBuffer);
	outside("a copy");
	if (!bo || !io)
	{
		report("a copy: a%s that is gone", bo ? "n image" : " buffer");
		OUT;
		return;
	}
	if (!(bo->usage & 0x2) || !(io->usage & 0x1))
		report("a copy into a buffer or out of an image that was not made for it");
	if (layout != 6 && layout != 1)
		report("a copy out of an image in a layout that is not for it (%u)", layout);
	if (!io->written)
		report("a copy out of an image that nothing was written to, or whose content a change of layout gave up");
	if (io && io->layout != layout)
		report("a copy out of an image in another layout");
	touch(io, 0x1000, 0x800, 0, 0, ~0ull, "a copy out of it");
	for (k = 0; k < n; k++)
	{
		copy_region(bo, io, &r[k], &s, &e);
		touch(bo, 0x1000, 0x1000, 1, s, e, "a copy into it");
	}
	r_vkCmdCopyImageToBuffer(c, i, layout, b, n, r);
	OUT;
}
EXPORT void vkCmdCopyImage(VkCommandBuffer c, VkImage a, uint32_t la, VkImage b, uint32_t lb, uint32_t n,
	const VkImageCopy *r)
{
	struct object *ao = find(IMAGE, a), *bo = find(IMAGE, b);
	INTO(vkCmdCopyImage);
	outside("a copy");
	if (!ao || !bo)
	{
		report("a copy: an image that is gone");
		OUT;
		return;
	}
	if (!(ao->usage & 0x1) || !(bo->usage & 0x2))
		report("a copy between images that were not made for it");
	if (!ao->written)
		report("a copy out of an image that nothing was written to, or whose content a change of layout gave up");
	if (ao->format != bo->format && (ao->depth || bo->depth))
		report("a copy between a depth image and one of another format");
	if ((ao && ao->layout != la) || (bo && bo->layout != lb))
		report("a copy between images in other layouts");
	touch(ao, 0x1000, 0x800, 0, 0, ~0ull, "a copy out of it");
	touch(bo, 0x1000, 0x1000, 1, 0, ~0ull, "a copy into it");
	r_vkCmdCopyImage(c, a, la, b, lb, n, r);
	OUT;
}
EXPORT void vkCmdCopyBuffer(VkCommandBuffer c, VkBuffer a, VkBuffer b, uint32_t n, const VkBufferCopy *r)
{
	struct object *ao = find(BUFFER, a), *bo = find(BUFFER, b);
	uint32_t k;
	INTO(vkCmdCopyBuffer);
	outside("a copy");
	if (!ao || !bo)
	{
		report("a copy: a buffer that is gone");
		OUT;
		return;
	}
	if (!(ao->usage & 0x1) || !(bo->usage & 0x2))
		report("a copy between buffers that were not made for it");
	for (k = 0; k < n; k++)
	{
		touch(ao, 0x1000, 0x800, 0, r[k].srcOffset, r[k].srcOffset + r[k].size, "a copy out of it");
		touch(bo, 0x1000, 0x1000, 1, r[k].dstOffset, r[k].dstOffset + r[k].size, "a copy into it");
		if ((ao && r[k].srcOffset + r[k].size > ao->size) || (bo && r[k].dstOffset + r[k].size > bo->size))
			report("a buffer copy past an end");
	}
	r_vkCmdCopyBuffer(c, a, b, n, r);
	OUT;
}

/* ---- shaders and pipelines ---- */
static uint64_t marked(uint64_t mark, void const *bytes, size_t count)
{
	unsigned char const *at = bytes;
	for (; count; count--, at++)
		mark = (mark ^ *at) * 0x100000001b3ull;
	return mark;
}

/* WATCH_CODE: the cache objects of a driver that compiles. An object's bytes:
   the head the interface asks for, then for each pipeline its mark, the mark
   once more with every bit turned, and as many bytes made from it as make 256 */
enum { CODE_HEAD = 32, CODE_BYTES = 256, CODES = 4096 };
struct codes { int count; uint64_t marks[CODES]; };
static void code_head(unsigned char out[CODE_HEAD])
{
	static port_vk_physical_device_properties p;
	uint32_t const words[4] = { CODE_HEAD, 1, 0, 0 };
	vkGetPhysicalDeviceProperties(open_card, &p);
	memcpy(out, words, 8);
	memcpy(out + 8, &p.vendorID, 4);
	memcpy(out + 12, &p.deviceID, 4);
	memcpy(out + 16, p.pipelineCacheUUID, 16);
}
static void code_of(uint64_t mark, unsigned char out[CODE_BYTES])
{
	uint64_t const turned = ~mark;
	int k;
	memcpy(out, &mark, 8);
	memcpy(out + 8, &turned, 8);
	for (k = 16; k < CODE_BYTES; k++)
		out[k] = (unsigned char)(mark >> k % 8 * 8) ^ (unsigned char)(k * 7);
}
static int code_in(struct codes const *c, uint64_t mark)
{
	int k;
	for (k = 0; k < c->count; k++)
		if (c->marks[k] == mark)
			return 1;
	return 0;
}
EXPORT VkResult vkCreatePipelineCache(VkDevice d, const VkPipelineCacheCreateInfo *i, const void *a, VkPipelineCache *c)
{
	unsigned char const *bytes = i->pInitialData;
	unsigned char want[CODE_BYTES];
	struct codes *codes;
	size_t at;
	VkResult r;
	FAIL(vkCreatePipelineCache);
	if (!getenv("WATCH_CODE"))
	{
		r = r_vkCreatePipelineCache(d, i, a, c);
		if (!r)
		{
			pthread_mutex_lock(&lock);
			make(CODE, *c);
			pthread_mutex_unlock(&lock);
		}
		return r;
	}
	pthread_mutex_lock(&lock);
	codes = calloc(1, sizeof(*codes));
	if (devices_n == 1)
		code_given = (unsigned long)i->initialDataSize;
	if (i->initialDataSize)
	{
		code_head(want);
		if (i->initialDataSize < CODE_HEAD || memcmp(bytes, want, CODE_HEAD) || (i->initialDataSize - CODE_HEAD) % CODE_BYTES)
			report("a driver given code that is not its own, or not whole");
		else
			for (at = CODE_HEAD; at < i->initialDataSize && codes->count < CODES; at += CODE_BYTES)
			{
				uint64_t mark;
				memcpy(&mark, bytes + at, 8);
				code_of(mark, want);
				if (memcmp(want, bytes + at, CODE_BYTES))
					report("a driver given damaged code");
				codes->marks[codes->count++] = mark;
			}
	}
	*c = (uint64_t)(uintptr_t)codes;
	make(CODE, *c);
	pthread_mutex_unlock(&lock);
	return 0;
}
EXPORT void vkDestroyPipelineCache(VkDevice d, VkPipelineCache c, const void *a)
{
	if (!c)
		return;
	if (!getenv("WATCH_CODE"))
	{
		drop(CODE, c);
		r_vkDestroyPipelineCache(d, c, a);
		return;
	}
	if (__atomic_load_n(&inside_driver, __ATOMIC_SEQ_CST))
		report("a cache object let go while a pipeline is made");
	pthread_mutex_lock(&lock);
	drop(CODE, c);
	free((void *)(uintptr_t)c);
	pthread_mutex_unlock(&lock);
}
EXPORT VkResult vkGetPipelineCacheData(VkDevice d, VkPipelineCache c, size_t *size, void *out)
{
	struct codes const *codes = (struct codes const *)(uintptr_t)c;
	unsigned char *bytes = out;
	size_t whole, at = CODE_HEAD;
	int k;
	FAIL(vkGetPipelineCacheData);
	if (is_lost && out)
		report("the finished code asked of a lost device");
	if (out && has_drawn && pthread_equal(pthread_self(), drawing))
		report("the finished code asked for on the thread that draws");
	if (!getenv("WATCH_CODE"))
		return r_vkGetPipelineCacheData(d, c, size, out);
	if (out)
		slow("vkGetPipelineCacheData");
	pthread_mutex_lock(&lock);
	code_asked += out != NULL;
	whole = CODE_HEAD + (size_t)codes->count * CODE_BYTES;
	if (!out)
	{
		*size = whole;
		pthread_mutex_unlock(&lock);
		return 0;
	}
	if (*size < CODE_HEAD)
		*size = 0;
	else
	{
		code_head(bytes);
		for (k = 0; k < codes->count && at + CODE_BYTES <= *size; k++, at += CODE_BYTES)
			code_of(codes->marks[k], bytes + at);
		*size = at;
	}
	pthread_mutex_unlock(&lock);
	return *size < whole ? VK_INCOMPLETE : 0;
}
/* a pipeline of a driver that compiles: its rest, or its code in the object */
static void compile(VkPipelineCache c, const VkGraphicsPipelineCreateInfo *i)
{
	struct codes *codes = (struct codes *)(uintptr_t)c;
	char const *ms = getenv("WATCH_CODE");
	uint64_t mark = 0xcbf29ce484222325ull;
	struct object *m;
	uint32_t k;
	int there;
	if (!ms)
		return;
	pthread_mutex_lock(&lock);
	for (k = 0; k < i->stageCount; k++)
		if ((m = find(MODULE, i->pStages[k].module)))
			mark = marked(mark, &m->words, sizeof(m->words));
	if (i->pColorBlendState && i->pColorBlendState->attachmentCount)
		mark = marked(mark, i->pColorBlendState->pAttachments, sizeof(*i->pColorBlendState->pAttachments));
	if (i->pDepthStencilState)
		mark = marked(mark, (char const *)i->pDepthStencilState + offsetof(VkPipelineDepthStencilStateCreateInfo, flags),
			sizeof(VkPipelineDepthStencilStateCreateInfo) - offsetof(VkPipelineDepthStencilStateCreateInfo, flags));
	there = codes && code_in(codes, mark);
	if (there)
		found++;
	else
		compiled++;
	pthread_mutex_unlock(&lock);
	if (!there)
	{
		struct timespec rest = { atol(ms) / 1000, atol(ms) % 1000 * 1000000 };
		while (nanosleep(&rest, &rest))
			;
		pthread_mutex_lock(&lock);
		if (codes && !code_in(codes, mark) && codes->count < CODES)
			codes->marks[codes->count++] = mark;
		pthread_mutex_unlock(&lock);
	}
}
EXPORT VkResult vkCreateShaderModule(VkDevice d, const VkShaderModuleCreateInfo *i, const void *a, VkShaderModule *m)
{
	VkResult r;
	struct object *o;
	uint32_t k, stage = 99, parts = 0;
	/* the blocks a shader may write (a buffer's block and its members marked
	   read-only), for the two stages that need a feature to write one */
	uint32_t blocks[8], block_count = 0, read_only[32][2], read_only_count = 0;
	/* the results marked as steps of their own, a bit each */
	uint32_t const names = i->codeSize >= 20 && i->pCode[3] < 0x400000 ? i->pCode[3] : 0;
	uint32_t *own;
	FAIL(vkCreateShaderModule);
	own = calloc(names / 32 + 1, sizeof(*own));
	if (getenv("WATCH_SHADERS"))
	{
		static int number;
		char name[512];
		FILE *out;
		snprintf(name, sizeof(name), "%s/%d.spv", getenv("WATCH_SHADERS"), __sync_add_and_fetch(&number, 1));
		out = fopen(name, "wb");
		if (out)
		{
			fwrite(i->pCode, 1, i->codeSize, out);
			fclose(out);
		}
	}
	r = r_vkCreateShaderModule(d, i, a, m);
	if (r)
	{
		free(own);
		return r;
	}
	pthread_mutex_lock(&lock);
	o = make(MODULE, *m);
	o->words = marked(0xcbf29ce484222325ull, i->pCode, i->codeSize);
	for (k = 5; k < i->codeSize / 4;)
	{
		uint32_t n = i->pCode[k] >> 16, op = i->pCode[k] & 0xffff;
		if (op == 71 && i->pCode[k + 2] == 33 && i->pCode[k + 3] < 32)
			o->bindings |= 1u << i->pCode[k + 3];
		/* (the decorations come before the first step) */
		if (own && op == 71 && i->pCode[k + 2] == 42 && i->pCode[k + 1] < names)
			own[i->pCode[k + 1] / 32] |= 1u << i->pCode[k + 1] % 32;
		if (own && (op == 129 || op == 131 || op == 133 || op == 136 || op == 142 || op == 148) && i->pCode[k + 2] < names &&
			!(own[i->pCode[k + 2] / 32] >> i->pCode[k + 2] % 32 & 1))
			report("a shader's sum, product or quotient that a card may join with another (instruction %u, stage %u)", op, stage);
		if (op == 138 || op == 139)
			report("a shader's signed remainder, which a card may answer as it likes below 0 (instruction %u, stage %u)", op, stage);
		/* what every card must have: a shader and its input attachments */
		if (o_least && op == 17 && i->pCode[k + 1] != 1 && i->pCode[k + 1] != 40)
			report("a shader that asks for what this card does not have");
		/* the parts passed on: a variable that has a location counts as four */
		if (op == 15)
			stage = i->pCode[k + 1];
		if (op == 59 && ((stage == 0 && i->pCode[k + 3] == 3) || (stage == 4 && i->pCode[k + 3] == 1)))
			parts += 4;
		if (o_least && op == 71 && i->pCode[k + 2] == 30 && i->pCode[k + 3] >= 16)
			report("a location past those this card has");
		/* a capability that is a feature: the device must be opened with it */
		if (op == 17)
		{
			static struct { uint32_t capability; int feature; } const table[] = { { 2, F_GEOMETRY }, { 3, F_TESSELLATION },
				{ 10, F_FLOAT64 }, { 11, F_INT64 }, { 22, F_INT16 }, { 25, F_GATHER }, { 32, F_CLIP }, { 33, F_CULL },
				{ 34, F_CUBE_ARRAY }, { 35, F_SAMPLE_SHADING }, { 45, F_CUBE_ARRAY }, { 49, F_MORE_FORMATS },
				{ 52, F_SAMPLE_SHADING }, { 57, F_VIEWPORTS } };
			uint32_t t;
			for (t = 0; t < sizeof(table) / sizeof(table[0]); t++)
				if (table[t].capability == i->pCode[k + 1])
					needs(table[t].feature, "a shader's capability");
			/* (the subgroups' are Vulkan 1.1's) */
			if (i->pCode[k + 1] >= 61 && i->pCode[k + 1] <= 68 && asked_version < VK_API_VERSION_1_1)
				report("a shader reads its subgroup on an instance of Vulkan 1.0");
		}
		/* a compute shader's group: 128 invocations at least on every card */
		if (op == 16 && i->pCode[k + 2] == 17 && n >= 6 &&
			(uint64_t)i->pCode[k + 3] * i->pCode[k + 4] * i->pCode[k + 5] > own_limits.maxComputeWorkGroupInvocations &&
			own_limits.maxComputeWorkGroupInvocations)
			report("a compute shader's group of more invocations than this card runs (%u)",
				i->pCode[k + 3] * i->pCode[k + 4] * i->pCode[k + 5]);
		if (op == 71 && i->pCode[k + 2] == 3 && block_count < 8)
			blocks[block_count++] = i->pCode[k + 1];
		if (op == 72 && i->pCode[k + 3] == 24 && read_only_count < 32)
		{
			read_only[read_only_count][0] = i->pCode[k + 1];
			read_only[read_only_count++][1] = i->pCode[k + 2];
		}
		if (op == 30 && (stage == 0 || stage == 4))
		{
			uint32_t t, member, marked;
			for (t = 0; t < block_count; t++)
				if (blocks[t] == i->pCode[k + 1])
					for (member = 0; member + 2 < n; member++)
					{
						for (marked = 0; marked < read_only_count &&
							!(read_only[marked][0] == blocks[t] && read_only[marked][1] == member);)
							marked++;
						if (marked == read_only_count)
							needs(stage ? F_FRAGMENT_STORES : F_VERTEX_STORES, "a shader that may write a buffer in this stage");
					}
		}
		k += n ? n : 1;
	}
	if (i->codeSize >= 8 && i->pCode[1] > 0x00010000u && asked_version < VK_API_VERSION_1_1)
		report("a shader of a later SPIR-V than an instance of Vulkan 1.0 takes");
	if (o_least && parts > 64)
		report("more parts from one shader to the next than this card passes");
	pthread_mutex_unlock(&lock);
	free(own);
	return r;
}
EXPORT void vkDestroyShaderModule(VkDevice d, VkShaderModule m, const void *a)
{
	drop(MODULE, m);
	r_vkDestroyShaderModule(d, m, a);
}
EXPORT VkResult vkCreatePipelineLayout(VkDevice d, const VkPipelineLayoutCreateInfo *i, const void *a,
	VkPipelineLayout *l)
{
	VkPushConstantRange const *pushed = i->pPushConstantRanges;
	uint32_t k;
	FAIL(vkCreatePipelineLayout);
	if (i->setLayoutCount > (own_limits.maxBoundDescriptorSets ? own_limits.maxBoundDescriptorSets : 4))
		report("a pipeline layout of more sets than this card binds (%u)", i->setLayoutCount);
	for (k = 0; k < i->pushConstantRangeCount; k++)
		if (pushed[k].offset + pushed[k].size > (own_limits.maxPushConstantsSize ? own_limits.maxPushConstantsSize : 128))
			report("a pipeline layout of more bytes of push constants than this card takes (%u)",
				pushed[k].offset + pushed[k].size);
	return r_vkCreatePipelineLayout(d, i, a, l);
}
EXPORT void vkDestroyPipelineLayout(VkDevice d, VkPipelineLayout l, const void *a)
{
	r_vkDestroyPipelineLayout(d, l, a);
}
EXPORT VkResult vkCreateDescriptorSetLayout(VkDevice d, const VkDescriptorSetLayoutCreateInfo *i, const void *a,
	VkDescriptorSetLayout *l)
{
	/* what one stage reads of a set, by kind, against what the card allows a
	   stage (the port's pipelines bind one set) */
	static VkFlags const stages[3] = { 0x1, 0x10, 0x20 };
	uint32_t k, stage;
	FAIL(vkCreateDescriptorSetLayout);
	for (stage = 0; stage < 3 && own_limits.maxPerStageDescriptorSamplers; stage++)
	{
		uint32_t samplers = 0, uniforms = 0, storages = 0, sampled = 0, inputs = 0;
		for (k = 0; k < i->bindingCount; k++)
		{
			VkDescriptorSetLayoutBinding const *b = &i->pBindings[k];
			if (!(b->stageFlags & stages[stage]))
				continue;
			samplers += b->descriptorType <= 1 ? b->descriptorCount : 0;
			sampled += b->descriptorType == 1 || b->descriptorType == 2 || b->descriptorType == 4 ? b->descriptorCount : 0;
			uniforms += b->descriptorType == 6 || b->descriptorType == 8 ? b->descriptorCount : 0;
			storages += b->descriptorType == 7 || b->descriptorType == 9 ? b->descriptorCount : 0;
			inputs += b->descriptorType == 10 ? b->descriptorCount : 0;
		}
		if (samplers > own_limits.maxPerStageDescriptorSamplers || sampled > own_limits.maxPerStageDescriptorSampledImages ||
			uniforms > own_limits.maxPerStageDescriptorUniformBuffers ||
			storages > own_limits.maxPerStageDescriptorStorageBuffers ||
			inputs > own_limits.maxPerStageDescriptorInputAttachments)
			report("a set layout of more than this card gives one stage (%u samplers, %u images, %u uniform and %u storage "
				"buffers, %u targets read)", samplers, sampled, uniforms, storages, inputs);
	}
	{
		VkResult const r = r_vkCreateDescriptorSetLayout(d, i, a, l);
		if (!r)
		{
			/* what a set of this layout takes of its pool */
			struct object *o;
			pthread_mutex_lock(&lock);
			o = make(LAYOUT, *l);
			for (k = 0; k < i->bindingCount; k++)
				if (i->pBindings[k].descriptorType <= 10)
					o->held[i->pBindings[k].descriptorType] += i->pBindings[k].descriptorCount;
			pthread_mutex_unlock(&lock);
		}
		return r;
	}
}
EXPORT void vkDestroyDescriptorSetLayout(VkDevice d, VkDescriptorSetLayout l, const void *a)
{
	pthread_mutex_lock(&lock);
	drop(LAYOUT, l);
	pthread_mutex_unlock(&lock);
	r_vkDestroyDescriptorSetLayout(d, l, a);
}
/* WATCH_NODRAW: the driver's compiler at work, and what stands in for the rest
   of it */
static void compiled_by(VkResult r, double took)
{
	pthread_mutex_lock(&lock);
	if (o_nodraw && r)
		report("a pipeline the driver refuses (%d)", (int)r);
	driver_made++;
	driver_time += took;
	if (took > driver_longest)
		driver_longest = took;
	pthread_mutex_unlock(&lock);
}
static void own_image_size(VkDevice d, VkImage i, VkMemoryRequirements *m)
{
	struct object *o;
	pthread_mutex_lock(&lock);
	o = find(IMAGE, i);
	m->alignment = 256;
	m->size = o ? ((VkDeviceSize)o->width * o->height * o->layers * 16 * (o->levels > 1 ? 2 : 1) + 255) & ~(VkDeviceSize)255 : 256;
	pthread_mutex_unlock(&lock);
}
static VkResult own_bytes(VkDevice d, VkDeviceMemory m, VkDeviceSize at, VkDeviceSize n, VkFlags f, void **p)
{
	struct object *o;
	pthread_mutex_lock(&lock);
	o = find(MEMORY, m);
	if (o && !o->own)
		o->own = calloc(1, (size_t)o->size);
	*p = o && o->own ? (char *)o->own + at : NULL;
	pthread_mutex_unlock(&lock);
	return *p ? 0 : VK_ERROR_OUT_OF_HOST_MEMORY;
}
static VkResult own_counts(VkDevice d, VkQueryPool q, uint32_t f, uint32_t n, size_t size, void *p, VkDeviceSize stride,
	VkFlags flags)
{
	/* (nothing passed; the word after a count says that it is there) */
	uint32_t k, wide = flags & 1 ? 8 : 4;
	memset(p, 0, size);
	for (k = 0; k < n && flags & 4; k++)
		*((unsigned char *)p + (size_t)(k * stride) + wide) = 1;
	return 0;
}
EXPORT VkResult vkCreateGraphicsPipelines(VkDevice d, VkPipelineCache c, uint32_t n,
	const VkGraphicsPipelineCreateInfo *i, const void *a, VkPipeline *p)
{
	VkResult r;
	double began;
	struct object *o, *m;
	uint32_t k;
	data_read("vkCreateGraphicsPipelines");
	data_make();
	__atomic_add_fetch(&pipelines_asked, 1, __ATOMIC_SEQ_CST);
	FAIL(vkCreateGraphicsPipelines);
	{
		/* what it is made from is there, and its state is state the device
		   was opened for */
		int gone;
		pthread_mutex_lock(&lock);
		gone = !there(PASS, i->renderPass, "a pipeline made");
		for (k = 0; k < i->stageCount; k++)
			gone |= !there(MODULE, i->pStages[k].module, "a pipeline made");
		if (i->pVertexInputState)
		{
			/* the corners' buffers and what is read of them: 16 of each, a
			   stride of 2048 and a place of 2047 on every card */
			VkPipelineVertexInputStateCreateInfo const *v = i->pVertexInputState;
			uint32_t const most[4] = { own_limits.maxVertexInputBindings ? own_limits.maxVertexInputBindings : 16,
				own_limits.maxVertexInputAttributes ? own_limits.maxVertexInputAttributes : 16,
				own_limits.maxVertexInputBindingStride ? own_limits.maxVertexInputBindingStride : 2048,
				own_limits.maxVertexInputAttributeOffset ? own_limits.maxVertexInputAttributeOffset : 2047 };
			int past = v->vertexBindingDescriptionCount > most[0] || v->vertexAttributeDescriptionCount > most[1];
			for (k = 0; k < v->vertexBindingDescriptionCount && !past; k++)
				past = v->pVertexBindingDescriptions[k].binding >= most[0] || v->pVertexBindingDescriptions[k].stride > most[2];
			for (k = 0; k < v->vertexAttributeDescriptionCount && !past; k++)
				past = v->pVertexAttributeDescriptions[k].location >= most[1] ||
					v->pVertexAttributeDescriptions[k].binding >= most[0] || v->pVertexAttributeDescriptions[k].offset > most[3];
			if (past)
				report("a pipeline reads its corners past what this card takes (%u buffers of %u, %u parts of %u)",
					v->vertexBindingDescriptionCount, most[0], v->vertexAttributeDescriptionCount, most[1]);
		}
		if (i->pRasterizationState)
		{
			VkPipelineRasterizationStateCreateInfo const *z = i->pRasterizationState;
			if (z->depthClampEnable)
				needs(F_CLAMP, "a pipeline that holds depths at the range's ends");
			if (z->polygonMode)
				needs(F_NOT_SOLID, "a pipeline that draws edges or corners alone");
			if (z->depthBiasEnable && z->depthBiasClamp != 0.0f)
				needs(F_BIAS_CLAMP, "a pipeline with a limit to its depth bias");
			if (z->lineWidth != 1.0f)
				needs(F_WIDE, "a pipeline with wide lines");
		}
		if (i->pDepthStencilState && ((VkPipelineDepthStencilStateCreateInfo const *)i->pDepthStencilState)->depthBoundsTestEnable)
			needs(F_BOUNDS, "a pipeline with a test of depth bounds");
		if (i->pMultisampleState && i->pMultisampleState->sampleShadingEnable)
			needs(F_SAMPLE_SHADING, "a pipeline that shades each sample");
		if (i->pMultisampleState && i->pMultisampleState->alphaToOneEnable)
			needs(F_ALPHA_ONE, "a pipeline that sets alpha to one");
		if (i->pViewportState && i->pViewportState->viewportCount > 1)
			needs(F_VIEWPORTS, "a pipeline of several viewports");
		if (i->pColorBlendState)
		{
			VkPipelineColorBlendStateCreateInfo const *z = i->pColorBlendState;
			struct object *pass = find(PASS, i->renderPass);
			if (z->logicOpEnable)
				needs(F_LOGIC, "a pipeline with a logic operation");
			if ((z->flags & 1) && !ordered)
				report("a pipeline reads its target in the order drawn, an extension the device was not opened with");
			if (z->attachmentCount && z->pAttachments->blendEnable)
			{
				VkPipelineColorBlendAttachmentState const *b = z->pAttachments;
				if (b->srcColorBlendFactor >= 15 || b->dstColorBlendFactor >= 15 || b->srcAlphaBlendFactor >= 15 ||
					b->dstAlphaBlendFactor >= 15)
					needs(F_DUAL_BLEND, "a pipeline that blends with a second colour");
				if (pass && pass->colour >= 0 && !(format_uses(pass->attachments[pass->colour].format, 0) & 0x100))
					report("a pipeline blends into a format this card does not blend (%u)", pass->attachments[pass->colour].format);
			}
			if (pass && (int)z->attachmentCount != (pass->colour >= 0))
				report("a pipeline's blend states are not as many as its pass's colour images");
		}
		pthread_mutex_unlock(&lock);
		if (gone)
			return -3;
	}
	__atomic_add_fetch(&inside_driver, 1, __ATOMIC_SEQ_CST);
	slow("vkCreateGraphicsPipelines");
	compile(c, i);
	began = milliseconds();
	r = r_vkCreateGraphicsPipelines(d, getenv("WATCH_CODE") ? VK_NULL_HANDLE : c, n, i, a, p);
	compiled_by(r, milliseconds() - began);
	__atomic_sub_fetch(&inside_driver, 1, __ATOMIC_SEQ_CST);
	if (r)
		return r;
	if (o_least && i->pRasterizationState && (i->pRasterizationState->depthClampEnable ||
		i->pRasterizationState->polygonMode || i->pRasterizationState->depthBiasClamp != 0.0f ||
		i->pRasterizationState->lineWidth != 1.0f))
		report("a pipeline that needs a feature this card does not have");
	pthread_mutex_lock(&lock);
	o = make(PIPELINE, *p);
	for (k = 0; k < i->stageCount; k++)
		if ((m = find(MODULE, i->pStages[k].module)))
			o->bindings |= m->bindings;
	if (i->pDepthStencilState)
	{
		VkPipelineDepthStencilStateCreateInfo const *z = i->pDepthStencilState;
		o->depth_test = z->depthTestEnable || z->stencilTestEnable;
	}
	o->pass_name = (int)i->renderPass;
	pthread_mutex_unlock(&lock);
	return r;
}
EXPORT VkResult vkCreateComputePipelines(VkDevice d, VkPipelineCache c, uint32_t n,
	const VkComputePipelineCreateInfo *i, const void *a, VkPipeline *p)
{
	VkResult r;
	double began;
	struct object *m;
	FAIL(vkCreateComputePipelines);
	pthread_mutex_lock(&lock);
	m = find(MODULE, i->stage.module);
	if (!m)
		report("a pipeline made: a module that is gone");
	pthread_mutex_unlock(&lock);
	if (!m)
		return -3;
	began = milliseconds();
	r = r_vkCreateComputePipelines(d, getenv("WATCH_CODE") ? VK_NULL_HANDLE : c, n, i, a, p);
	compiled_by(r, milliseconds() - began);
	if (r)
		return r;
	pthread_mutex_lock(&lock);
	m = find(MODULE, i->stage.module);
	make(PIPELINE, *p)->bindings = m ? m->bindings : 0;
	pthread_mutex_unlock(&lock);
	return r;
}
EXPORT void vkDestroyPipeline(VkDevice d, VkPipeline p, const void *a)
{
	pthread_mutex_lock(&lock);
	drop(PIPELINE, p);
	pthread_mutex_unlock(&lock);
	r_vkDestroyPipeline(d, p, a);
}
EXPORT void vkCmdBindPipeline(VkCommandBuffer c, uint32_t point, VkPipeline p)
{
	struct object *o = find(PIPELINE, p);
	INTO(vkCmdBindPipeline);
	if (!o)
	{
		report("a pipeline bound that is gone");
		OUT;
		return;
	}
	use(o);
	if (point)
		compute_pipeline = o;
	else
	{
		now.pipeline = o;
		now.state |= S_PIPELINE;
	}
	r_vkCmdBindPipeline(c, point, p);
	OUT;
}
EXPORT void vkCmdBindVertexBuffers(VkCommandBuffer c, uint32_t f, uint32_t n, const VkBuffer *b,
	const VkDeviceSize *at)
{
	struct object *o;
	pthread_mutex_lock(&lock);
	o = find(BUFFER, b[0]);
	if (!o)
		report("a buffer of corners bound that is gone");
	else if (!(o->usage & 0x80))
		report("a buffer of corners bound that was not made for it");
	use(o);
	lies(o);
	pthread_mutex_unlock(&lock);
	if (!o)
		return;
	r_vkCmdBindVertexBuffers(c, f, n, b, at);
}
EXPORT void vkCmdSetViewport(VkCommandBuffer c, uint32_t f, uint32_t n, const VkViewport *v)
{
	float const most = 4096.0f;                /* (what every card takes) */
	if (v->width <= 0 || v->width > most || v->height == 0 || v->height > most || v->x < -2 * most ||
		v->y < -2 * most || v->x + v->width > 2 * most - 1 || v->y + v->height > 2 * most - 1 || v->minDepth < 0 ||
		v->maxDepth > 1)
		report("a viewport past what every card takes");
	now.state |= S_VIEWPORT;
	r_vkCmdSetViewport(c, f, n, v);
}
EXPORT void vkCmdSetScissor(VkCommandBuffer c, uint32_t f, uint32_t n, const VkRect2D *s)
{
	if (s->offset.x < 0 || s->offset.y < 0)
		report("a scissor below 0");
	now.state |= S_SCISSOR;
	r_vkCmdSetScissor(c, f, n, s);
}
EXPORT void vkCmdSetBlendConstants(VkCommandBuffer c, const float *b)
{
	now.state |= S_BLEND;
	r_vkCmdSetBlendConstants(c, b);
}
EXPORT void vkCmdSetStencilCompareMask(VkCommandBuffer c, VkFlags f, uint32_t m)
{
	now.state |= S_COMPARE;
	r_vkCmdSetStencilCompareMask(c, f, m);
}
EXPORT void vkCmdSetStencilWriteMask(VkCommandBuffer c, VkFlags f, uint32_t m)
{
	now.state |= S_WRITE;
	r_vkCmdSetStencilWriteMask(c, f, m);
}
EXPORT void vkCmdSetStencilReference(VkCommandBuffer c, VkFlags f, uint32_t m)
{
	now.state |= S_REFERENCE;
	r_vkCmdSetStencilReference(c, f, m);
}

static void set_reads(struct object *set, uint32_t bindings, uint32_t stage)
{
	int k;
	if (!set)
		return;
	use(set);
	for (k = 0; k < 8; k++)
	{
		struct slot *s = &set->slots[k];
		struct object *o;
		if (!(bindings & (1u << k)))
			continue;
		if (!s->type && !s->view && !s->buffer)
		{
			report("a draw reads binding %d of a set, which nothing was written to", k);
			continue;
		}
		if (s->type == 1 || s->type == 10)
		{
			struct object *v = still(VIEW, s->view, s->serial), *sampler = still(SAMPLER, s->sampler, s->sampler_serial);
			if (!v)
			{
				report("a draw reads a view that is gone (binding %d)", k);
				continue;
			}
			o = image_of_view(s->view);
			if (!o)
			{
				report("a draw reads an image that is gone (binding %d)", k);
				continue;
			}
			if (s->type == 1 && s->sampler && !sampler)
				report("a draw reads through a sampler that is gone (binding %d)", k);
			if (sampler && sampler->linear && !(format_uses(o->format, o->linear) & 0x1000))
				report("a draw reads a format through a filter that this card does not filter (%u)", o->format);
			if (!o->written)
				report("a draw reads an image that nothing was written to, or whose content a change of layout gave up");
			use(sampler);
			if (o->layout != s->layout)
				report("a draw reads a %s in layout %u as %u", image_name(o), o->layout, s->layout);
			touch(o, 0x80, s->type == 10 ? 0x10 : 0x20, 0, 0, ~0ull, s->type == 10 ? "a shader reads the target" : "a shader reads it");
			if (s->type == 1 && in_pass && pass_now && frame_now)
			{
				int at;
				for (at = 0; at < frame_now->view_count; at++)
					if (image_of_view(frame_now->views[at]) == o)
						report("a draw reads the image it draws into as a texture");
			}
		}
		else
		{
			o = still(BUFFER, s->buffer, s->serial);
			if (!o)
			{
				report("a draw reads a buffer that is gone (binding %d)", k);
				continue;
			}
			use(o);
			if (stage == 0x800)
				continue;
			touch(o, stage, 0x20, 0, s->offset, s->range == ~0ull ? o->size : s->offset + s->range, "a shader reads it");
		}
	}
}
EXPORT void vkCmdDraw(VkCommandBuffer c, uint32_t n, uint32_t in, uint32_t f, uint32_t fi)
{
	int lacking;
	INTO(vkCmdDraw);
	if (!in_pass)
		report("a draw outside a pass");
	/* (a set only where the pipeline's shaders read one) */
	lacking = ~now.state & (S_VIEWPORT | S_SCISSOR | S_PIPELINE |
		(now.pipeline && now.pipeline->bindings ? S_SET : 0));
	if (lacking)
		report("a draw with state never set in its command buffer (%x)", lacking);
	if (now.pipeline)
		set_reads(now.set, now.pipeline->bindings, 0x88);
	if (pass_now && frame_now)
	{
		if (pass_now->colour >= 0)
			touch(image_of_view(frame_now->views[pass_now->colour]), 0x400, 0x100, 1, 0, ~0ull, "a draw");
		if (pass_now->deep >= 0 && now.pipeline && now.pipeline->depth_test)
			touch(image_of_view(frame_now->views[pass_now->deep]), 0x300, 0x400, 1, 0, ~0ull, "a draw's depth");
	}
	r_vkCmdDraw(c, n, in, f, fi);
	OUT;
}
EXPORT void vkCmdDispatch(VkCommandBuffer c, uint32_t x, uint32_t y, uint32_t z)
{
	int k;
	INTO(vkCmdDispatch);
	outside("a dispatch");
	if (families_played && !family_computes[family_open])
		report("a dispatch on a queue that runs no compute shaders");
	if (x > 65535 || y > 65535 || z > 65535)
		report("a dispatch of over 65535 groups");
	if (!compute_pipeline)
	{
		report("a dispatch with no pipeline bound, or one that is gone");
		OUT;
		return;
	}
	use(compute_pipeline);
	if (compute_set && compute_pipeline)
	{
		use(compute_set);
		for (k = 0; k < 8; k++)
			if ((compute_pipeline->bindings & (1u << k)) && compute_set->slots[k].type == 7)
			{
				struct slot *s = &compute_set->slots[k];
				struct object *o = find(BUFFER, s->buffer);
				if (o)
					touch(o, 0x800, 0x60, 1, s->offset, s->range == ~0ull ? o->size : s->offset + s->range, "a compute shader's reads and writes");
			}
	}
	r_vkCmdDispatch(c, x, y, z);
	OUT;
}
EXPORT void vkCmdPushConstants(VkCommandBuffer c, VkPipelineLayout l, VkFlags s, uint32_t o, uint32_t n,
	const void *p)
{
	if (o + n > 128)
		report("over 128 bytes of push constants");
	r_vkCmdPushConstants(c, l, s, o, n, p);
}

/* ---- descriptor sets ---- */
EXPORT VkResult vkCreateSampler(VkDevice d, const VkSamplerCreateInfo *i, const void *a, VkSampler *s)
{
	VkResult r;
	FAIL(vkCreateSampler);
	if (i->anisotropyEnable)
	{
		needs(F_ANISOTROPY, "a sampler that reads along a slant");
		if (i->maxAnisotropy > own_limits.maxSamplerAnisotropy && own_limits.maxSamplerAnisotropy != 0.0f)
			report("a sampler of more reads along a slant than this card makes");
	}
	r = r_vkCreateSampler(d, i, a, s);
	if (!r)
	{
		pthread_mutex_lock(&lock);
		make(SAMPLER, *s)->linear = i->magFilter == 1 || i->minFilter == 1;
		if (++samplers_live == (own_limits.maxSamplerAllocationCount ? own_limits.maxSamplerAllocationCount : 4000) + 1ul)
			report("more samplers at once than this card makes (%lu)", samplers_live - 1);
		pthread_mutex_unlock(&lock);
	}
	return r;
}
EXPORT void vkDestroySampler(VkDevice d, VkSampler s, const void *a)
{
	if (s && find(SAMPLER, s))
		samplers_live--;
	drop(SAMPLER, s);
	r_vkDestroySampler(d, s, a);
}
EXPORT VkResult vkCreateDescriptorPool(VkDevice d, const VkDescriptorPoolCreateInfo *i, const void *a,
	VkDescriptorPool *p)
{
	VkResult r;
	FAIL(vkCreateDescriptorPool);
	r = r_vkCreateDescriptorPool(d, i, a, p);
	if (!r)
	{
		/* the room it was made with: so many sets, so many descriptors of
		   each type. The software driver gives sets past it; a card says no,
		   and by Vulkan 1.0 alone what happens then is not defined at all */
		struct object *o;
		uint32_t k;
		pthread_mutex_lock(&lock);
		o = make(POOL, *p);
		o->held_most[11] = i->maxSets;
		for (k = 0; k < i->poolSizeCount; k++)
			if (i->pPoolSizes[k].type <= 10)
				o->held_most[i->pPoolSizes[k].type] += i->pPoolSizes[k].descriptorCount;
		pthread_mutex_unlock(&lock);
	}
	return r;
}
static void pool_empty(VkDescriptorPool p, char const *what)
{
	int i;
	for (i = 0; i < 65536; i++)
	{
		struct object **at = &table[i];
		while (*at)
		{
			struct object *o = *at;
			if (o->kind == SET && o->pool == p)
			{
				struct object *const of = find(POOL, p);
				uint32_t type;
				for (type = 0; of && type < 12; type++)
					of->held[type] -= of->held[type] < o->held[type] ? of->held[type] : o->held[type];
				if (o->used > finished)
					report("%s while commands use its sets", what);
				if (now.set == o)
					now.set = NULL;
				*at = o->next;
				free(o);
			}
			else
				at = &o->next;
		}
	}
}
EXPORT void vkDestroyDescriptorPool(VkDevice d, VkDescriptorPool p, const void *a)
{
	pthread_mutex_lock(&lock);
	pool_empty(p, "a set pool destroyed");
	drop(POOL, p);
	pthread_mutex_unlock(&lock);
	r_vkDestroyDescriptorPool(d, p, a);
}
EXPORT VkResult vkResetDescriptorPool(VkDevice d, VkDescriptorPool p, VkFlags f)
{
	FAIL(vkResetDescriptorPool);
	pthread_mutex_lock(&lock);
	pool_empty(p, "a set pool emptied");
	pthread_mutex_unlock(&lock);
	return r_vkResetDescriptorPool(d, p, f);
}
EXPORT VkResult vkAllocateDescriptorSets(VkDevice d, const VkDescriptorSetAllocateInfo *i, VkDescriptorSet *s)
{
	VkResult r;
	uint32_t k;
	FAIL(vkAllocateDescriptorSets);
	{
		/* the pool has room for them: sets, and descriptors of each type */
		struct object *pool, *layout;
		uint32_t wanted[12] = { 0 }, type;
		int full = 0;
		pthread_mutex_lock(&lock);
		pool = find(POOL, i->descriptorPool);
		if (!pool)
			report("sets asked of a pool that is gone");
		for (k = 0; k < i->descriptorSetCount; k++)
		{
			wanted[11]++;
			if (!(layout = find(LAYOUT, i->pSetLayouts[k])))
				report("a set asked for with a layout that is gone");
			for (type = 0; layout && type < 11; type++)
				wanted[type] += layout->held[type];
		}
		for (type = 0; pool && type < 12; type++)
			if (wanted[type] && pool->held[type] + wanted[type] > pool->held_most[type])
			{
				if (!full)
					report(type == 11 ? "a set asked of a pool that has no room for one more (made for %u)" :
						"a set asked of a pool that has no room for its descriptors (made for %u of that type)",
						pool->held_most[type]);
				full = 1;
			}
		pthread_mutex_unlock(&lock);
		if (!pool)
			return -3;
		if (full)
			return -1000069000;          /* the pool is out of memory, as a card says */
	}
	r = r_vkAllocateDescriptorSets(d, i, s);
	pthread_mutex_lock(&lock);
	for (k = 0; !r && k < i->descriptorSetCount; k++)
	{
		struct object *const o = make(SET, s[k]), *const pool = find(POOL, i->descriptorPool);
		struct object *const layout = find(LAYOUT, i->pSetLayouts[k]);
		uint32_t type;
		o->pool = i->descriptorPool;
		o->held[11] = 1;
		for (type = 0; layout && type < 11; type++)
			o->held[type] = layout->held[type];
		for (type = 0; pool && type < 12; type++)
			pool->held[type] += o->held[type];
	}
	pthread_mutex_unlock(&lock);
	return r;
}
EXPORT void vkUpdateDescriptorSets(VkDevice d, uint32_t n, const VkWriteDescriptorSet *w, uint32_t cn, const void *cp)
{
	uint32_t k;
	int gone = 0;
	pthread_mutex_lock(&lock);
	for (k = 0; k < n; k++)
	{
		/* (what is written into a set is there, and made for it) */
		struct object *o = find(SET, w[k].dstSet), *named;
		if (!o)
		{
			report("a set written that is gone");
			gone = 1;
		}
		if (w[k].pImageInfo && (w[k].descriptorType <= 2 || w[k].descriptorType == 10))
		{
			named = find(VIEW, w[k].pImageInfo->imageView);
			if (w[k].descriptorType != 0 && (!named || !still(IMAGE, named->of, named->of_serial)))
			{
				report("a set written with %s that is gone", named ? "a view of an image" : "a view");
				gone = 1;
			}
			else if (w[k].descriptorType != 0)
			{
				struct object *image = find(IMAGE, named->of);
				uint32_t const layout = w[k].pImageInfo->imageLayout;
				if (!(image->usage & (w[k].descriptorType == 10 ? 0x80 : 0x4)))
					report("a set written with an image that was not made to be read so (uses %x)", image->usage);
				if (layout != 1 && layout != 4 && layout != 5)
					report("a set written with an image to be read in a layout that is not for reading (%u)", layout);
			}
			if (w[k].descriptorType <= 1 && !there(SAMPLER, w[k].pImageInfo->sampler, "a set written"))
				gone = 1;
		}
		else if (w[k].pBufferInfo && w[k].descriptorType >= 6 && w[k].descriptorType <= 9)
		{
			named = find(BUFFER, w[k].pBufferInfo->buffer);
			if (!named)
			{
				report("a set written with a buffer that is gone");
				gone = 1;
			}
			else
			{
				if (!(named->usage & (w[k].descriptorType == 6 || w[k].descriptorType == 8 ? 0x10 : 0x20)))
					report("a set written with a buffer that was not made to be read so (uses %x)", named->usage);
				if (w[k].pBufferInfo->offset >= named->size || (w[k].pBufferInfo->range != ~(VkDeviceSize)0 &&
					w[k].pBufferInfo->offset + w[k].pBufferInfo->range > named->size))
					report("a set written with a part of a buffer past its end");
			}
		}
	}
	if (gone)
	{
		pthread_mutex_unlock(&lock);
		return;
	}
	for (k = 0; k < n; k++)
	{
		struct object *o = find(SET, w[k].dstSet);
		struct slot *s;
		if (!o || w[k].dstBinding >= 8)
			continue;
		if (o->used > finished)
			report("a set written while commands use it");
		s = &o->slots[w[k].dstBinding];
		s->type = w[k].descriptorType;
		if (w[k].pImageInfo && (s->type == 1 || s->type == 10))
		{
			struct object *named = find(VIEW, w[k].pImageInfo->imageView);
			s->view = w[k].pImageInfo->imageView;
			s->layout = w[k].pImageInfo->imageLayout;
			s->serial = named ? named->serial : 0;
			s->sampler = s->type == 1 ? w[k].pImageInfo->sampler : 0;
			named = s->sampler ? find(SAMPLER, s->sampler) : NULL;
			s->sampler_serial = named ? named->serial : 0;
		}
		else if (w[k].pBufferInfo)
		{
			struct object *named = find(BUFFER, w[k].pBufferInfo->buffer);
			s->buffer = w[k].pBufferInfo->buffer;
			s->serial = named ? named->serial : 0;
			s->offset = w[k].pBufferInfo->offset;
			s->range = w[k].pBufferInfo->range;
			if (s->offset % 256)
				report("a %s buffer's place in a set is no multiple of 256 (what a card may ask)", s->type == 6 ? "uniform" : "storage");
			if (s->type == 6 && s->range > 16384)
				report("a uniform buffer over 16384 bytes");
			if (s->type == 7 && s->range != ~0ull && s->range > 134217728)
				report("a storage buffer over 128 MB");
		}
	}
	pthread_mutex_unlock(&lock);
	r_vkUpdateDescriptorSets(d, n, w, cn, cp);
}
EXPORT void vkCmdBindDescriptorSets(VkCommandBuffer c, uint32_t point, VkPipelineLayout l, uint32_t f, uint32_t n,
	const VkDescriptorSet *s, uint32_t dn, const uint32_t *dp)
{
	struct object *o = find(SET, s[0]);
	INTO(vkCmdBindDescriptorSets);
	if (!o)
		report("a set bound that is gone");
	use(o);
	if (point)
		compute_set = o;
	else
	{
		uint32_t k, filled = 0;
		now.set = o;
		now.state |= S_SET;
		for (k = 0; o && k < 8; k++)
			filled += o->slots[k].type == 1 && still(VIEW, o->slots[k].view, o->slots[k].serial);
		if (o && filled < o->held[1])
			report("a set bound with a texture's place empty (Mesa 22's software driver ends the program at one)");
	}
	if (dn)
	{
		uint32_t k;
		for (k = 0; k < dn; k++)
			if (dp[k] % 256)
				report("a buffer's place given with a set is no multiple of 256 (what a card may ask)");
	}
	r_vkCmdBindDescriptorSets(c, point, l, f, n, s, dn, dp);
	OUT;
}

/* ---- queries ---- */
EXPORT VkResult vkCreateQueryPool(VkDevice d, const VkQueryPoolCreateInfo *i, const void *a, VkQueryPool *q)
{
	VkResult r;
	FAIL(vkCreateQueryPool);
	r = r_vkCreateQueryPool(d, i, a, q);
	if (!r)
		make(QUERIES, *q)->size = i->queryCount;
	return r;
}
EXPORT void vkDestroyQueryPool(VkDevice d, VkQueryPool q, const void *a)
{
	drop(QUERIES, q);
	r_vkDestroyQueryPool(d, q, a);
}
EXPORT void vkCmdResetQueryPool(VkCommandBuffer c, VkQueryPool q, uint32_t f, uint32_t n)
{
	struct object *o = find(QUERIES, q);
	uint32_t k;
	INTO(vkCmdResetQueryPool);
	outside("a query's reset");
	if (!o || (uint64_t)f + n > o->size)
	{
		report(o ? "a query past its pool's count" : "a query of a pool that is gone");
		OUT;
		return;
	}
	use(o);
	for (k = 0; o && k < n && f + k < 4096; k++)
		o->query[f + k] = 1;
	r_vkCmdResetQueryPool(c, q, f, n);
	OUT;
}
EXPORT void vkCmdBeginQuery(VkCommandBuffer c, VkQueryPool q, uint32_t k, VkFlags f)
{
	struct object *o = find(QUERIES, q);
	INTO(vkCmdBeginQuery);
	if (!o || k >= o->size)
	{
		report(o ? "a query past its pool's count" : "a query of a pool that is gone");
		OUT;
		return;
	}
	if (f & 1)
		needs(F_PRECISE, "an exact count of pixels");
	use(o);
	/* (its count would say only whether any pixel passed) */
	if (o_least)
		report("a count of pixels asked of a card that has no exact one");
	if (!in_pass)
		report("a query begun outside a pass");
	if (o && k < 4096)
	{
		if (o->query[k] != 1)
			report("a query begun that was not taken back first");
		o->query[k] = 2;
	}
	r_vkCmdBeginQuery(c, q, k, f);
	OUT;
}
EXPORT void vkCmdEndQuery(VkCommandBuffer c, VkQueryPool q, uint32_t k)
{
	struct object *o = find(QUERIES, q);
	INTO(vkCmdEndQuery);
	if (!o || k >= o->size)
	{
		report(o ? "a query past its pool's count" : "a query of a pool that is gone");
		OUT;
		return;
	}
	use(o);
	if (!in_pass)
		report("a query ended outside a pass");
	if (o && k < 4096)
	{
		if (o->query[k] != 2)
			report("a query ended that was not begun");
		o->query[k] = 3;
	}
	r_vkCmdEndQuery(c, q, k);
	OUT;
}
EXPORT VkResult vkGetQueryPoolResults(VkDevice d, VkQueryPool q, uint32_t f, uint32_t n, size_t size, void *p,
	VkDeviceSize stride, VkFlags flags)
{
	FAIL(vkGetQueryPoolResults);
	LOST();
	if (flags & 2)
	{
		pthread_mutex_lock(&lock);
		let_go();
		pthread_mutex_unlock(&lock);
	}
	return r_vkGetQueryPoolResults(d, q, f, n, size, p, stride, flags);
}
EXPORT void vkCmdCopyQueryPoolResults(VkCommandBuffer c, VkQueryPool q, uint32_t f, uint32_t n, VkBuffer b,
	VkDeviceSize at, VkDeviceSize stride, VkFlags flags)
{
	struct object *o = find(QUERIES, q), *into = find(BUFFER, b);
	INTO(vkCmdCopyQueryPoolResults);
	outside("a query's copy");
	if (!o || !into || (uint64_t)f + n > o->size)
	{
		report(!o ? "a query of a pool that is gone" : !into ? "a copy: a buffer that is gone" : "a query past its pool's count");
		OUT;
		return;
	}
	if (!(into->usage & 0x2))
		report("a query's copy into a buffer that was not made for it");
	use(o);
	touch(find(BUFFER, b), 0x1000, 0x1000, 1, at, at + stride * n, "a query's copy into it");
	r_vkCmdCopyQueryPoolResults(c, q, f, n, b, at, stride, flags);
	OUT;
}
/* what the program asks while it runs: the allocations live, the pipelines asked for so far,
   the buffers in the fourth kind of memory (WATCH_SEEN), the device's memory live in MB; and
   calls that fail from now on, COUNT of them */
/* "inside": the threads that make a pipeline now; "silent": whether the device
   still hangs; "rest": the host's own driver comes to the end of what it was
   given before the pretended hang (its compiler would crash as the program
   ends) */
EXPORT long watch_ask(char const *what)
{
	if (!strcmp(what, "inside"))
		return __atomic_load_n(&inside_driver, __ATOMIC_SEQ_CST);
	if (!strcmp(what, "silent"))
		return still_silent();
	if (!strcmp(what, "rest"))
		return open_device ? r_vkDeviceWaitIdle(open_device) : 0;
	return !strcmp(what, "live") ? (long)live : !strcmp(what, "asked") ? __atomic_load_n(&pipelines_asked, __ATOMIC_SEQ_CST) :
		!strcmp(what, "seen") ? seen_buffers : !strcmp(what, "mb") ? (long)live_mb : -1;
}
EXPORT void watch_fail(char const *name, long count, int result)
{
	int i;
	pthread_mutex_lock(&lock);
	for (i = 0; i < fail_count && strcmp(fails[i].name, name);)
		i++;
	if (i < 8)
	{
		if (i == fail_count)
		{
			snprintf(fails[i].name, sizeof(fails[i].name), "%s", name);
			fails[i].seen = 0;
		}
		fails[i].first = fails[i].seen + 1;
		fails[i].count = count;
		fails[i].result = result;
		fail_count += i == fail_count;
	}
	pthread_mutex_unlock(&lock);
}
