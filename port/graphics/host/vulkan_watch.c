/* vulkan_watch.c: a stand-in for the host's Vulkan loader (libvulkan.so.1) for
   the backend's tests (round 374; from the one lane 1 wrote for its review of
   its round 275, by the public specification). Every call goes on to the
   host's own loader, and on the way

   - the order of reads and writes between commands is followed as the
     specification has it (stages, accesses, layouts, the passes' own
     dependencies, the processor's reads of what a copy brought), and what
     nothing orders is reported, once a kind;
   - an object destroyed, a set written or a command buffer begun while
     commands not finished use it is reported, and so are copies past an
     edge, layouts that are not the image's, and what is left when the device
     goes;
   - it can stand for host devices this machine has not, named by its
     environment:
       WATCH_LAZY=1          every submission is held back until something
                             waits for it (a slow device)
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
                             discrete one of another make (round 379)
       WATCH_MB=n            device memory for n MB and no more
       WATCH_FAIL=call:first:count:result[,...]  those calls fail so
       WATCH_SLOW=call:ms    vkWaitForFences or vkCreateGraphicsPipelines
                             takes that much longer
                             (round 375: a driver that stops the program)
       WATCH_LOST=n[,n...]   the first device is lost at its n-th submission,
                             the next one opened at its own n-th, and so on
                             (round 376): from then on every call that can say
                             so says it, until another device is opened
                             (a WATCH_FAIL with the result -4 loses it at that
                             call, where no submission says it first)
       WATCH_GONE=k          after each loss no device can be opened k times
       WATCH_CARDS_LOST=a,b  the devices there once one was lost (WATCH_CARDS)
       WATCH_CARDS_BACK=ms:a,b  and those there so long after the first loss
                             (round 379)
       WATCH_BROKEN=name     a card of WATCH_CARDS that cannot be opened
       WATCH_HANG=n[,n...]   as WATCH_LOST, but the device says nothing: what
                             it is given from its n-th submission on never
                             ends (round 380); a wait for it without a limit
                             is reported, and whatever of it is let go
       WATCH_HOLLOW=1        with WATCH_MB: what is past the room is given
                             all the same, and has no addresses: mapped, it
                             is at the system's word for failure (all bits
                             set), as the software driver's is; one that is
                             used is reported (round 380)
       WATCH_LAYERS=n        the most layers of an image; one of more is
                             reported (round 380)
       WATCH_SEEN=n          with WATCH_KINDS: a fourth kind of memory, the
                             card's own that the processor writes too, room
                             for n MB (round 380)
       WATCH_CODE=ms         the driver compiles: a pipeline takes that much
                             longer, unless its code is in the cache object it
                             is asked for with. The object's bytes are the
                             codes' marks; bytes given that are not this
                             device's or not whole, and bytes asked for on the
                             thread that draws, are reported. A line CODE has
                             the pipelines compiled and those found
       WATCH_IMAGES_ANY=1    with WATCH_KINDS: an image may lie in the
                             processor's memory too, as most cards allow
   The program can ask of it while it runs (watch_ask) and have calls fail
   from then on (watch_fail); a thread still inside the driver when the
   program ends is reported (these four from lane 15's reading, its round
   254).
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

static pthread_mutex_t lock = PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP;
static pthread_mutex_t commands_lock = PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP;
static int no_loader;
static int o_lazy, o_kinds, o_fill, o_float, o_noorder, o_hollow;
static double o_mb, o_seen;
static uint32_t o_layers;
static struct { char name[64]; long first, count; int result; long seen; } fails[8];
static int fail_count;
static unsigned long hits, max_live, live, total_allocs, submits_n;
static double live_mb, max_mb, live_seen;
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
/* WATCH_SLOW's call, a rest before it (round 375) */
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
	o_lazy = getenv("WATCH_LAZY") != NULL;
	o_kinds = getenv("WATCH_KINDS") != NULL;
	o_fill = getenv("WATCH_FILL") != NULL;
	o_float = getenv("WATCH_FLOAT") != NULL;
	o_noorder = getenv("WATCH_NOORDER") != NULL;
	o_mb = getenv("WATCH_MB") ? atof(getenv("WATCH_MB")) : 0;
	o_hollow = getenv("WATCH_HOLLOW") != NULL;
	o_seen = getenv("WATCH_SEEN") ? atof(getenv("WATCH_SEEN")) : 0;
	o_layers = getenv("WATCH_LAYERS") ? (uint32_t)atol(getenv("WATCH_LAYERS")) : 0;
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
enum { IMAGE = 1, VIEW, BUFFER, MEMORY, FRAMEBUFFER, PASS, PIPELINE, SET, POOL, MODULE, FENCE, COMMANDS, QUERIES, SAMPLER, CODE };
static char const *const kind_names[] = { "", "image", "view", "buffer", "memory", "framebuffer", "pass", "pipeline", "set", "set pool",
	"module", "fence", "command buffer", "query pool", "sampler", "cache object" };

struct access
{
	uint32_t stage, access, chain, seen_stage, seen_access;
	int write, avail, pass;
	unsigned long submission;    /* the one it was recorded for */
	uint64_t start, end;
	char what[40];
};
struct slot { uint32_t type; uint64_t view, buffer, offset, range; uint32_t layout; };
struct object
{
	struct object *next;
	struct object *next_followed, *last_followed;   /* the images and buffers, whose reads and writes are followed */
	int kind;
	uint64_t handle;
	unsigned long used;          /* the last submission that uses it */
	/* images and buffers */
	struct access *list;
	int count, room;
	uint32_t layout, format, width, height, levels, layers, usage;
	int depth, pass_name;
	uint64_t size, memory;
	uint32_t memory_kind;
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
	/* fences, command buffers */
	unsigned long submission;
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
	if (o->memory)
		use(find(MEMORY, o->memory));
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
static void finish(void)
{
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
static void leave_commands(void) { pthread_mutex_unlock(&lock); pthread_mutex_unlock(&commands_lock); }
#define IN(name) enter_commands(#name)
#define OUT leave_commands()

/* ---- the state a command buffer keeps ---- */
static struct { struct object *pipeline, *set; int state, set_dead; } now;
enum { S_VIEWPORT = 1, S_SCISSOR = 2, S_BLEND = 4, S_COMPARE = 8, S_WRITE = 16, S_REFERENCE = 32, S_PIPELINE = 64, S_SET = 128 };
static struct object *compute_pipeline, *compute_set;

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
	if (__atomic_load_n(&over, __ATOMIC_SEQ_CST))
		report("vkCreateInstance after the backend's end");
	__atomic_add_fetch(&making, 1, __ATOMIC_SEQ_CST);
	slow("vkCreateInstance");
	__atomic_sub_fetch(&making, 1, __ATOMIC_SEQ_CST);
	FAIL(vkCreateInstance);
	if (no_loader)
		return -9;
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
	cards_go(i);
	r_vkDestroyInstance(i, a);
	write_log();
}
/* WATCH_CARDS' devices: each a place of its own here, the host's first device
   behind them all; an instance's own (two may be there at once: round 379) */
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
EXPORT VkResult vkEnumerateDeviceExtensionProperties(VkPhysicalDevice d, const char *l, uint32_t *n,
	VkExtensionProperties *p)
{
	VkResult r = r_vkEnumerateDeviceExtensionProperties(REAL(d), l, n, p);
	uint32_t i;
	for (i = 0; o_noorder && p && i < *n; i++)
		if (strstr(p[i].extensionName, "rasterization_order_attachment"))
			strcpy(p[i].extensionName, "VK_hidden");
	return r;
}
EXPORT void vkGetPhysicalDeviceProperties(VkPhysicalDevice d, port_vk_physical_device_properties *p)
{
	r_vkGetPhysicalDeviceProperties(REAL(d), p);
	as_card(d, p);
	if (o_layers)
		p->rest.limits.maxImageArrayLayers = o_layers;
}
EXPORT void vkGetPhysicalDeviceQueueFamilyProperties(VkPhysicalDevice d, uint32_t *n, VkQueueFamilyProperties *p)
{
	r_vkGetPhysicalDeviceQueueFamilyProperties(REAL(d), n, p);
}
EXPORT void vkGetPhysicalDeviceMemoryProperties(VkPhysicalDevice d, VkPhysicalDeviceMemoryProperties *p)
{
	r_vkGetPhysicalDeviceMemoryProperties(REAL(d), p);
	if (o_kinds)
	{
		VkMemoryHeap heap = p->memoryHeaps[0];
		p->memoryTypeCount = 3;
		p->memoryTypes[0].propertyFlags = 0x1;
		p->memoryTypes[0].heapIndex = 0;
		p->memoryTypes[1].propertyFlags = 0x6;
		p->memoryTypes[1].heapIndex = 1;
		p->memoryTypes[2].propertyFlags = 0xe;
		p->memoryTypes[2].heapIndex = 1;
		p->memoryHeapCount = 2;
		p->memoryHeaps[1] = heap;
		if (o_seen)
		{
			p->memoryTypeCount = 4;
			p->memoryTypes[3].propertyFlags = 0x7;
			p->memoryTypes[3].heapIndex = 2;
			p->memoryHeapCount = 3;
			p->memoryHeaps[2] = heap;
			p->memoryHeaps[2].size = (VkDeviceSize)(o_seen * 1048576.0);
		}
	}
}
EXPORT void vkGetPhysicalDeviceFormatProperties(VkPhysicalDevice d, uint32_t f, VkFormatProperties *p)
{
	r_vkGetPhysicalDeviceFormatProperties(REAL(d), f, p);
	if (o_float && f == VK_FORMAT_D24_UNORM_S8_UINT)
		memset(p, 0, sizeof(*p));
}
EXPORT void vkGetPhysicalDeviceFeatures(VkPhysicalDevice d, port_vk_physical_device_features *f)
{
	r_vkGetPhysicalDeviceFeatures(REAL(d), f);
}
EXPORT VkResult vkCreateDevice(VkPhysicalDevice p, const VkDeviceCreateInfo *i, const void *a, VkDevice *d)
{
	VkResult r;
	FAIL(vkCreateDevice);
	if (card_of(p) && getenv("WATCH_BROKEN") && strstr(card_of(p)->name, getenv("WATCH_BROKEN")))
		return -3;
	r = r_vkCreateDevice(REAL(p), i, a, d);
	made_card = p;
	return r;
}
static VkDevice open_device;         /* the one that a queue was asked of */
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
	unsigned long left[16] = { 0 };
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
	for (kind = 1; kind <= CODE; kind++)
		if (left[kind] && kind != SET && kind != COMMANDS)
			report("left when the device goes: %lu %ss", left[kind], kind_names[kind]);
	/* another device's may have the same names */
	forget_all();
	r_vkDestroyDevice(d, a);
}
EXPORT void vkGetDeviceQueue(VkDevice d, uint32_t f, uint32_t i, VkQueue *q)
{
	r_vkGetDeviceQueue(d, f, i, q);
	if (d != open_device)
	{
		if (hangs)
			forget_all();                    /* (left where it was: another device's may have the same names) */
		hangs = 0;
		open_device = d;
		open_card = made_card;
		devices_n++;
		device_submits = 0;
		is_lost = 0;
	}
}

/* ---- submissions ---- */
static struct { VkQueue queue; VkCommandBuffer commands; VkFence fence; } held[16];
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
		s.commandBufferCount = 1;
		s.pCommandBuffers = &held[i].commands;
		one = r_vkQueueSubmit(held[i].queue, held[i].commands != NULL, &s, held[i].fence);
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
	struct object *f;
	FAIL(vkQueueSubmit);
	drawing = pthread_self();
	has_drawn = 1;
	if (n && ++device_submits == lost_at("WATCH_LOST"))
		lose();
	LOST();
	IN(vkQueueSubmit);
	if (n && device_submits == lost_at("WATCH_HANG"))
		hangs = 1;
	if (n > 1 || (n && s->commandBufferCount != 1))
		report("a submission of more than one command buffer (not followed)");
	f = fence ? find(FENCE, fence) : NULL;
	if (f)
	{
		if (f->pending)
			report("a fence given twice");
		f->pending = 1;
		f->submission = n ? recording : recording - 1;       /* (none: all that was given) */
	}
	f = n ? find(COMMANDS, (uintptr_t)s->pCommandBuffers[0]) : NULL;
	if (f)
	{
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
		held[held_count].commands = n ? s->pCommandBuffers[0] : NULL;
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
	FAIL(vkWaitForFences);
	LOST();
	if (hangs)
	{
		hung_wait("vkWaitForFences", t);
		return VK_TIMEOUT;
	}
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
	FAIL(vkCreateCommandPool);
	return r_vkCreateCommandPool(d, i, a, p);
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
	if (o && o->submission > finished)
		report("a command buffer begun while its commands are out");
	memset(&now, 0, sizeof(now));
	compute_pipeline = compute_set = NULL;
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
	r_vkGetImageMemoryRequirements(d, i, m);
	if (o_kinds)
		m->memoryTypeBits = getenv("WATCH_IMAGES_ANY") ? 3 : 1;
}
EXPORT VkResult vkBindImageMemory(VkDevice d, VkImage i, VkDeviceMemory m, VkDeviceSize at)
{
	struct object *o;
	FAIL(vkBindImageMemory);
	pthread_mutex_lock(&lock);
	if ((o = find(IMAGE, i)))
		o->memory = m;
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
	r = r_vkCreateImageView(d, i, a, v);
	if (r)
		return r;
	pthread_mutex_lock(&lock);
	o = make(VIEW, *v);
	o->of = i->image;
	image = find(IMAGE, i->image);
	if (image)
	{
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
	r_vkGetBufferMemoryRequirements(d, b, m);
	if (o_kinds)
		m->memoryTypeBits = o_seen ? 15 : 7;
}
EXPORT VkResult vkBindBufferMemory(VkDevice d, VkBuffer b, VkDeviceMemory m, VkDeviceSize at)
{
	struct object *o, *k;
	FAIL(vkBindBufferMemory);
	pthread_mutex_lock(&lock);
	o = find(BUFFER, b);
	k = find(MEMORY, m);
	if (o && k)
	{
		o->memory = m;
		if (k->hollow)
			report("a buffer in memory that has no addresses");
		if (k->memory_kind == 3)
			seen_buffers++;
		if (o_kinds && (o->usage & 2) && (k->memory_kind == 1 || k->memory_kind == 3))
			report("a buffer copies go into (usage %x, %s) in memory the processor reads uncached", o->usage, o->size > 32u << 20 ? "over 32 MB" : "under 32 MB");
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
	FAIL(vkAllocateMemory);
	if ((o_mb && (!o_kinds || i->memoryTypeIndex == 0) && live_mb + mb > o_mb) ||
		(o_kinds && i->memoryTypeIndex == 3 && live_seen + mb > o_seen))
	{
		hits++;
		if (!o_hollow)
			return -2;
		hollow = 1;
	}
	if (o_kinds)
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
	o->mb = !hollow && (!o_kinds || i->memoryTypeIndex == 0) ? mb : 0;
	live_seen += o_kinds && i->memoryTypeIndex == 3 ? mb : 0;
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
		live_seen -= o_kinds && o->memory_kind == 3 ? (double)o->size / 1048576.0 : 0;
	}
	drop(MEMORY, m);
	pthread_mutex_unlock(&lock);
	r_vkFreeMemory(d, m, a);
}
EXPORT VkResult vkMapMemory(VkDevice d, VkDeviceMemory m, VkDeviceSize at, VkDeviceSize n, VkFlags f, void **p)
{
	struct object *o;
	FAIL(vkMapMemory);
	o = find(MEMORY, m);
	if (o_kinds && o && o->memory_kind == 0)
	{
		report("memory the processor cannot see is mapped");
		return -5;
	}
	if (o && o->hollow)
	{
		*p = (void *)(uintptr_t)-1;
		return 0;
	}
	return r_vkMapMemory(d, m, at, n, f, p);
}
EXPORT void vkUnmapMemory(VkDevice d, VkDeviceMemory m)
{
	r_vkUnmapMemory(d, m);
}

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
	FAIL(vkCreateFramebuffer);
	r = r_vkCreateFramebuffer(d, i, a, f);
	if (r)
		return r;
	pthread_mutex_lock(&lock);
	o = make(FRAMEBUFFER, *f);
	o->width = i->width;
	o->height = i->height;
	o->view_count = (int)i->attachmentCount;
	for (k = 0; k < i->attachmentCount && k < 3; k++)
	{
		struct object *v = find(VIEW, i->pAttachments[k]), *image = v ? find(IMAGE, v->of) : NULL;
		o->views[k] = i->pAttachments[k];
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
	return v ? find(IMAGE, v->of) : NULL;
}

EXPORT void vkCmdPipelineBarrier(VkCommandBuffer c, VkFlags src, VkFlags dst, VkFlags flags, uint32_t mn,
	const void *mp, uint32_t bn,
	const void *bp, uint32_t in, const VkImageMemoryBarrier *ip)
{
	VkMemoryBarrier const *m = mp;
	buffer_barrier const *b = bp;
	uint32_t k;
	struct object *o;
	IN(vkCmdPipelineBarrier);
	outside("a barrier");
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
	IN(vkCmdBeginRenderPass);
	outside("a pass");
	pass_number++;
	pass_now = find(PASS, b->renderPass);
	frame_now = find(FRAMEBUFFER, b->framebuffer);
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
	IN(vkCmdEndRenderPass);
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
	IN(vkCmdClearAttachments);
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
	IN(vkCmdCopyBufferToImage);
	outside("a copy");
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
	IN(vkCmdCopyImageToBuffer);
	outside("a copy");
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
	IN(vkCmdCopyImage);
	outside("a copy");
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
	IN(vkCmdCopyBuffer);
	outside("a copy");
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
	uint32_t k;
	FAIL(vkCreateShaderModule);
	r = r_vkCreateShaderModule(d, i, a, m);
	if (r)
		return r;
	pthread_mutex_lock(&lock);
	o = make(MODULE, *m);
	o->words = marked(0xcbf29ce484222325ull, i->pCode, i->codeSize);
	for (k = 5; k < i->codeSize / 4;)
	{
		uint32_t n = i->pCode[k] >> 16, op = i->pCode[k] & 0xffff;
		if (op == 71 && i->pCode[k + 2] == 33 && i->pCode[k + 3] < 32)
			o->bindings |= 1u << i->pCode[k + 3];
		k += n ? n : 1;
	}
	pthread_mutex_unlock(&lock);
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
	FAIL(vkCreatePipelineLayout);
	return r_vkCreatePipelineLayout(d, i, a, l);
}
EXPORT void vkDestroyPipelineLayout(VkDevice d, VkPipelineLayout l, const void *a)
{
	r_vkDestroyPipelineLayout(d, l, a);
}
EXPORT VkResult vkCreateDescriptorSetLayout(VkDevice d, const VkDescriptorSetLayoutCreateInfo *i, const void *a,
	VkDescriptorSetLayout *l)
{
	FAIL(vkCreateDescriptorSetLayout);
	return r_vkCreateDescriptorSetLayout(d, i, a, l);
}
EXPORT void vkDestroyDescriptorSetLayout(VkDevice d, VkDescriptorSetLayout l, const void *a)
{
	r_vkDestroyDescriptorSetLayout(d, l, a);
}
EXPORT VkResult vkCreateGraphicsPipelines(VkDevice d, VkPipelineCache c, uint32_t n,
	const VkGraphicsPipelineCreateInfo *i, const void *a, VkPipeline *p)
{
	VkResult r;
	struct object *o, *m;
	uint32_t k;
	__atomic_add_fetch(&pipelines_asked, 1, __ATOMIC_SEQ_CST);
	FAIL(vkCreateGraphicsPipelines);
	__atomic_add_fetch(&inside_driver, 1, __ATOMIC_SEQ_CST);
	slow("vkCreateGraphicsPipelines");
	compile(c, i);
	r = r_vkCreateGraphicsPipelines(d, getenv("WATCH_CODE") ? VK_NULL_HANDLE : c, n, i, a, p);
	__atomic_sub_fetch(&inside_driver, 1, __ATOMIC_SEQ_CST);
	if (r)
		return r;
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
	struct object *m;
	FAIL(vkCreateComputePipelines);
	r = r_vkCreateComputePipelines(d, getenv("WATCH_CODE") ? VK_NULL_HANDLE : c, n, i, a, p);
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
	IN(vkCmdBindPipeline);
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
	use(find(BUFFER, b[0]));
	r_vkCmdBindVertexBuffers(c, f, n, b, at);
}
EXPORT void vkCmdSetViewport(VkCommandBuffer c, uint32_t f, uint32_t n, const VkViewport *v)
{
	if (v->width <= 0 || v->width > 4096 || v->height == 0 || v->height > 4096 || v->x < -8192 || v->y < -8192 || v->x + v->width > 8191 || v->y + v->height > 8191 ||
		v->minDepth < 0 || v->maxDepth > 1)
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
			struct object *v = find(VIEW, s->view);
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
			o = find(BUFFER, s->buffer);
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
	IN(vkCmdDraw);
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
	IN(vkCmdDispatch);
	outside("a dispatch");
	if (x > 65535 || y > 65535 || z > 65535)
		report("a dispatch of over 65535 groups");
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
	r = r_vkCreateSampler(d, i, a, s);
	if (!r)
		make(SAMPLER, *s);
	return r;
}
EXPORT void vkDestroySampler(VkDevice d, VkSampler s, const void *a)
{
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
		make(POOL, *p);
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
	r = r_vkAllocateDescriptorSets(d, i, s);
	pthread_mutex_lock(&lock);
	for (k = 0; !r && k < i->descriptorSetCount; k++)
		make(SET, s[k])->pool = i->descriptorPool;
	pthread_mutex_unlock(&lock);
	return r;
}
EXPORT void vkUpdateDescriptorSets(VkDevice d, uint32_t n, const VkWriteDescriptorSet *w, uint32_t cn, const void *cp)
{
	uint32_t k;
	pthread_mutex_lock(&lock);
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
			s->view = w[k].pImageInfo->imageView;
			s->layout = w[k].pImageInfo->imageLayout;
		}
		else if (w[k].pBufferInfo)
		{
			s->buffer = w[k].pBufferInfo->buffer;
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
	IN(vkCmdBindDescriptorSets);
	if (!o)
		report("a set bound that is gone");
	use(o);
	if (point)
		compute_set = o;
	else
	{
		now.set = o;
		now.state |= S_SET;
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
		make(QUERIES, *q);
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
	IN(vkCmdResetQueryPool);
	outside("a query's reset");
	use(o);
	for (k = 0; o && k < n && f + k < 4096; k++)
		o->query[f + k] = 1;
	r_vkCmdResetQueryPool(c, q, f, n);
	OUT;
}
EXPORT void vkCmdBeginQuery(VkCommandBuffer c, VkQueryPool q, uint32_t k, VkFlags f)
{
	struct object *o = find(QUERIES, q);
	IN(vkCmdBeginQuery);
	use(o);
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
	IN(vkCmdEndQuery);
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
	struct object *o = find(QUERIES, q);
	IN(vkCmdCopyQueryPoolResults);
	outside("a query's copy");
	use(o);
	touch(find(BUFFER, b), 0x1000, 0x1000, 1, at, at + stride * n, "a query's copy into it");
	r_vkCmdCopyQueryPoolResults(c, q, f, n, b, at, stride, flags);
	OUT;
}
/* round 379: what the program asks while it runs: the allocations live, the
   pipelines asked for so far, the buffers in the fourth kind of memory (round
   380: WATCH_SEEN), the device's memory live in MB; and calls that fail from now on, COUNT of them */
EXPORT long watch_ask(char const *what)
{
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
