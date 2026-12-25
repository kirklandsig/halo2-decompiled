/* port/graphics/host/vulkan_watch_objects.c: the objects the program made, by kind and handle, and the order
   of the reads and writes of each image and buffer. */

#include "vulkan_watch.h"

char const *const kind_names[] = { "", "image", "view", "buffer", "memory", "framebuffer", "pass", "pipeline", "set",
	"set pool", "module", "fence", "command buffer", "query pool", "sampler", "cache object", "set layout" };
struct object *object_table[65536], *objects_followed;

static unsigned object_slot(int kind, uint64_t handle)
{
	return (unsigned)((handle ^ handle >> 16 ^ (uint64_t)kind << 11) * 2654435761u >> 16) & 65535;
}

struct object *object_find(int kind, uint64_t handle)
{
	struct object *o;
	for (o = object_table[object_slot(kind, handle)]; o; o = o->next)
		if (o->kind == kind && o->handle == handle)
			return o;
	return NULL;
}

struct object *object_make(int kind, uint64_t handle)
{
	unsigned at = object_slot(kind, handle);
	struct object *o = calloc(1, sizeof(*o));
	o->kind = kind;
	o->handle = handle;
	o->serial = ++serials_given;
	o->next = object_table[at];
	object_table[at] = o;
	if (kind == IMAGE || kind == BUFFER)
	{
		if ((o->next_followed = objects_followed))
			objects_followed->last_followed = o;
		objects_followed = o;
	}
	if (kind == QUERIES)
		o->query = calloc(1, 4096);
	return o;
}

unsigned long submission_recorded = 1, submission_finished;
int held_back_count;

void object_use(struct object *o) { if (o) o->used = submission_recorded; }

void object_drop(int kind, uint64_t handle)
{
	struct object **at = &object_table[object_slot(kind, handle)], *o;
	if (!handle)
		return;
	if (device_hangs)
		report("%s of a device that hangs let go", kind_names[kind]);
	while (*at && !((*at)->kind == kind && (*at)->handle == handle))
		at = &(*at)->next;
	if (!(o = *at))
	{
		report("destroyed twice or never made: %s", kind_names[kind]);
		return;
	}
	if (o->used > submission_finished)
		report("%s destroyed while %s use it", kind_names[kind],
			o->used == submission_recorded ? "commands being recorded" : "commands not finished");
	state_forget(o);
	*at = o->next;
	if (kind == IMAGE || kind == BUFFER)
	{
		if (o->last_followed)
			o->last_followed->next_followed = o->next_followed;
		else
			objects_followed = o->next_followed;
		if (o->next_followed)
			o->next_followed->last_followed = o->last_followed;
	}
	free(o->list);
	free(o->query);
	free(o);
}

VkDevice open_device;

/* a call names an object: 1 when it is there (or no object is named); else
   reported, and the caller does not pass the call on: the host's driver
   would read memory it has given back */
int check_there(int kind, uint64_t handle, char const *what)
{
	if (!handle || object_find(kind, handle))
		return 1;
	report("%s: %s %s that is gone", what, A_KIND(kind), kind_names[kind]);
	return 0;
}

/* the same for one that an older object named: its own number must be the
   one kept when it was named */
struct object *object_still(int kind, uint64_t handle, unsigned long serial)
{
	struct object *o = object_find(kind, handle);
	return o && o->serial == serial ? o : NULL;
}

/* an image or a buffer is used by a command: it lies in a piece of memory,
   and that piece is the one it was put in */
void check_in_memory(struct object *o)
{
	if (!o || (o->kind != IMAGE && o->kind != BUFFER))
		return;
	if (!o->memory)
		report("%s %s used that lies in no memory", A_KIND(o->kind), kind_names[o->kind]);
	else if (!object_still(MEMORY, o->memory, o->memory_serial))
		report("%s %s used whose memory is gone", A_KIND(o->kind), kind_names[o->kind]);
}

void check_feature(int feature, char const *what)
{
	if (open_device && !features_on[feature])
		report("%s, a feature the device was not opened with (%d of the list)", what, feature);
}

/* the accesses a barrier's or a dependency's stages can make (the
   specification's table of supported access types) */
static uint32_t stage_accesses(uint32_t stages)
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

void check_accesses(uint32_t stages, uint32_t access, char const *what)
{
	if (!stages)
		report("%s names no stage", what);
	else if (access & ~stage_accesses(stages))
		report("%s names an access its stages never make (%x of stages %x)", what, access & ~stage_accesses(stages),
			stages);
}

/* the graphics stages in their order */
static uint32_t const graphics_stages[] = { 0x2, 0x4, 0x8, 0x10, 0x20, 0x40, 0x100, 0x80, 0x200, 0x400 };

static uint32_t stages_before(uint32_t s)       /* a source mask and what comes before it */
{
	int i, seen = 0;
	uint32_t m = s & ~0x1u;
	if (s & (0x10000 | 0x2000))
		return STAGES_ALL;
	if (s & 0x8000)
		m |= STAGES_GRAPHICS;
	for (i = 9; i >= 0; i--)
	{
		seen |= (s & graphics_stages[i]) != 0;
		if (seen)
			m |= graphics_stages[i];
	}
	return m;
}

static uint32_t stages_after(uint32_t s)
{
	int i, seen = 0;
	uint32_t m = s & ~0x2000u;
	if (s & (0x10000 | 0x1))
		return STAGES_ALL;
	if (s & 0x8000)
		m |= STAGES_GRAPHICS;
	for (i = 0; i < 10; i++)
	{
		seen |= (s & graphics_stages[i]) != 0;
		if (seen)
			m |= graphics_stages[i];
	}
	return m;
}

static uint32_t stages_whole(uint32_t s) { return s & 0x10000 ? STAGES_ALL : s & 0x8000 ? s | STAGES_GRAPHICS : s; }

int pass_number, in_pass;
VkCommandBuffer frame_commands;
int into_buffer_ahead, pass_of_frame;

static void check_ahead_of_frame(struct object *o)
{
	if (o->kind != IMAGE)
		return;
	if (!into_buffer_ahead)
		o->framed = submission_recorded;
	else if (o->framed == submission_recorded)
		report("commands that run before the frame's work on an image the frame's have used");
}

struct object *pass_now, *framebuffer_now;

static char const *stage_name(uint32_t s)
{
	return s & 0x1000 ? "copy" : s & 0x800 ? "compute" : s & 0x400 ? "colour output" :
		s & 0x300 ? "depth test" : s & 0x80 ? "fragment shader" :
		s & 0x8 ? "vertex shader" : s & 0x4000 ? "host" : "?";
}

char const *image_name(struct object *o)
{
	return o->kind == BUFFER ? "buffer" : o->depth ? "depth image" : o->usage & 0x10 ? "colour image" : "texture image";
}

static void access_add(struct object *o, uint32_t stage, uint32_t access, int write, uint64_t start, uint64_t end,
	char const *what)
{
	struct access *a;
	int i;
	for (i = 0; i < o->count; i++)
	{
		a = &o->list[i];
		if (a->pass == (in_pass ? pass_number : 0) && a->stage == stage && a->access == access && a->write == write &&
			a->start == start &&
			a->end == end && !a->chain && !strcmp(a->what, what))
		{
			a->submission = submission_recorded;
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
	a->submission = submission_recorded;
	a->start = start;
	a->end = end;
	snprintf(a->what, sizeof(a->what), "%s", what);
}

void access_check(struct object *o, uint32_t stage, uint32_t access, int write, uint64_t start, uint64_t end,
	char const *what)
{
	int i;
	if (!o)
		return;
	object_use(o);
	check_in_memory(o);
	check_ahead_of_frame(o);
	if (o->memory)
		object_use(object_find(MEMORY, o->memory));
	if (write)
		o->written = 1;
	if (memory_kind_count && o->kind == BUFFER && o->memory && stage != 0x4000)
	{
		struct object *k = object_find(MEMORY, o->memory);
		if (k && (kind_flags(k->memory_kind) & 6) == 2)
		{
			if (write)
				k->card_wrote = 1;
			else if (k->mapped && k->flushed != submission_recorded)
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
			safe = a->avail && (a->seen_stage & stage) && (write || (a->seen_access & access) == access);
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
	access_add(o, stage, access, write, start, end, what);
}

/* a barrier's effect on what an object was used for; memory: its accesses made
   available and visible too */
void access_order(struct object *o, uint32_t src, uint32_t sa, uint32_t dst, uint32_t da, int memory)
{
	int i;
	uint32_t s = stages_before(src), d = stages_after(dst);
	for (i = 0; i < o->count; i++)
	{
		struct access *a = &o->list[i];
		if (!((a->stage | a->chain) & s))
			continue;
		if (memory && a->write)
		{
			if (a->avail || ((a->stage & stages_whole(src)) && (a->access & sa)))
			{
				a->avail = 1;
				a->seen_stage |= stages_whole(dst);
				a->seen_access |= da;
			}
		}
		a->chain |= d;
	}
}

/* a layout change: a write of its own between the two scopes */
void image_change_layout(struct object *o, uint32_t src, uint32_t sa, uint32_t dst, uint32_t da, uint32_t to,
	char const *what)
{
	int i;
	uint32_t s = stages_before(src);
	check_ahead_of_frame(o);
	for (i = 0; i < o->count; i++)
	{
		struct access *a = &o->list[i];
		int order_on = ((a->stage | a->chain) & s) != 0;
		int safe = a->write ? order_on && (a->avail || ((a->stage & stages_whole(src)) && (a->access & sa))) : order_on;
		if (!safe)
			report("no order: %s, %s after %s", image_name(o), what, a->what);
	}
	o->count = 0;
	access_add(o, 0, 0, 1, 0, ~0ull, what);
	o->list[0].chain = stages_after(dst);
	o->list[0].avail = 1;
	o->list[0].seen_stage = stages_whole(dst);
	o->list[0].seen_access = da;
	o->list[0].pass = 0;
	o->layout = to;
}

/* the submissions up to this one are finished (a fence says so): what they
   did can meet nothing given from now on */
void submissions_end(unsigned long submission)
{
	struct object *o;
	int i, kept;
	if (submission <= submission_finished)
		return;
	submission_finished = submission;
	for (o = objects_followed; o; o = o->next_followed)
	{
		for (i = kept = 0; i < o->count; i++)
			if (o->list[i].submission > submission_finished)
				o->list[kept++] = o->list[i];
		o->count = kept;
	}
}
