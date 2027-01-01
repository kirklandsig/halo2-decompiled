/* port/graphics/host/vulkan_watch_objects.c tracks live Vulkan objects and reports conflicting
   reads and writes that lack the required order or visibility.
   Start at object_find for lookup by kind and handle. For each image and buffer, access_check
   checks and records reads and writes. access_order records which later accesses must wait
   at a barrier and which can see earlier writes. submissions_end removes the records of
   finished work. */

#include "vulkan_watch.h"

/* These masks help the watch check which accesses a pipeline stage supports.
   ACCESS_MEMORY covers general memory reads and writes. ACCESS_ALL covers every
   access the watch recognizes. */
enum
{
	ACCESS_INDIRECT_READ = 0x1, ACCESS_MEMORY = 0x18000, ACCESS_ALL = 0x1ffff
};

char const *const kind_names[] = { "", "image", "view", "buffer", "memory", "framebuffer", "pass", "pipeline", "set",
	"set pool", "module", "fence", "command buffer", "query pool", "sampler", "cache object", "set layout" };
struct object *object_table[OBJECT_BUCKETS], *objects_followed;

static unsigned object_slot(int kind, uint64_t handle)
{
	return (unsigned)((handle ^ handle >> 16 ^ (uint64_t)kind << 11) * 2654435761u >> 16) & (OBJECT_BUCKETS - 1);
}

/* With watch_lock held, find the link to this object or the null link at the end of its bucket. */
static inline __attribute__((always_inline)) struct object **object_link(int kind, uint64_t handle)
{
	struct object **link = &object_table[object_slot(kind, handle)];
	while (*link && ((*link)->kind != kind || (*link)->handle != handle))
		link = &(*link)->next;
	return link;
}

/* Return the live object with this kind and handle, or NULL if there is none.
   object_find releases its own lock before it returns. Callers hold watch_lock across
   a sequence of operations on an object. The lock is recursive because object_find,
   object_make and object_drop also take it themselves. Pipeline threads create and
   destroy shader modules while the drawing thread records commands. */
struct object *object_find(int kind, uint64_t handle)
{
	struct object *o;
	pthread_mutex_lock(&watch_lock);
	o = *object_link(kind, handle);
	pthread_mutex_unlock(&watch_lock);
	return o;
}

struct object *object_make(int kind, uint64_t handle)
{
	unsigned at = object_slot(kind, handle);
	struct object *o = calloc(1, sizeof(*o));
	pthread_mutex_lock(&watch_lock);
	o->kind = kind;
	o->handle = handle;
	o->serial = ++serials_given;
	o->next = object_table[at];
	object_table[at] = o;
	if (kind == IMAGE || kind == BUFFER)
	{
		if ((o->next_followed = objects_followed))
			objects_followed->previous_followed = o;
		objects_followed = o;
	}
	if (kind == QUERIES)
		o->query = calloc(TRACKED_QUERIES, sizeof(*o->query));
	pthread_mutex_unlock(&watch_lock);
	return o;
}

unsigned long submission_recorded = 1, submission_finished;

void object_use(struct object *o) { if (o) o->used = submission_recorded; }

void object_drop(int kind, uint64_t handle)
{
	struct object **at, *o;
	if (!handle)
		return;
	pthread_mutex_lock(&watch_lock);
	if (device_hangs)
		report("%s of a device that hangs let go", kind_names[kind]);
	at = object_link(kind, handle);
	if (!(o = *at))
	{
		report("destroyed twice or never made: %s", kind_names[kind]);
		pthread_mutex_unlock(&watch_lock);
		return;
	}
	if (o->used > submission_finished)
		report("%s destroyed while %s use it", kind_names[kind],
			o->used == submission_recorded ? "commands being recorded" : "commands not finished");
	state_forget(o);
	*at = o->next;
	if (kind == IMAGE || kind == BUFFER)
	{
		if (o->previous_followed)
			o->previous_followed->next_followed = o->next_followed;
		else
			objects_followed = o->next_followed;
		if (o->next_followed)
			o->next_followed->previous_followed = o->previous_followed;
	}
	pthread_mutex_unlock(&watch_lock);
	free(o->list);
	free(o->query);
	free(o);
}

VkDevice open_device;

/* Return 1 if the object that a call names is there, or if the call names none (handle 0).
   Otherwise report it and return 0. The caller must then not pass the call on, because the
   host's driver could read memory it has freed. */
int check_there(int kind, uint64_t handle, char const *what)
{
	if (!handle || object_find(kind, handle))
		return 1;
	report("%s: %s %s that is gone", what, A_KIND(kind), kind_names[kind]);
	return 0;
}

/* Return the original object, or NULL if it is gone. The serial distinguishes a reused handle. */
struct object *object_still(int kind, uint64_t handle, unsigned long serial)
{
	struct object *o = object_find(kind, handle);
	return o && o->serial == serial ? o : NULL;
}

/* Return the allocation currently using the handle, or NULL if there is none.
   A reused handle still counts as a use, but its serial shows that the original allocation is gone. */
static inline __attribute__((always_inline)) struct object *find_checked_memory(struct object *o)
{
	struct object *memory;
	if (!o || (o->kind != IMAGE && o->kind != BUFFER))
		return NULL;
	memory = o->memory ? object_find(MEMORY, o->memory) : NULL;
	if (!o->memory)
		report("%s %s used that lies in no memory", A_KIND(o->kind), kind_names[o->kind]);
	else if (!memory || memory->serial != o->memory_serial)
		report("%s %s used whose memory is gone", A_KIND(o->kind), kind_names[o->kind]);
	return memory;
}

/* Report an image or a buffer that is used without memory, or after the memory it was bound to is gone.
   NULL and objects of other kinds pass without a report. */
void check_in_memory(struct object *o)
{
	find_checked_memory(o);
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
	uint32_t a = ACCESS_MEMORY;                      /* (any stage) */
	if (stages & STAGE_ALL_COMMANDS)
		return ACCESS_ALL;
	if (stages & STAGE_ALL_GRAPHICS)
		stages |= STAGES_GRAPHICS & ~STAGE_ALL_GRAPHICS;
	if (stages & STAGE_DRAW_INDIRECT)
		a |= ACCESS_INDIRECT_READ;
	if (stages & VK_PIPELINE_STAGE_VERTEX_INPUT_BIT)
		a |= VK_ACCESS_INDEX_READ_BIT | VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT;
	if (stages & (STAGE_VERTEX_SHADER | STAGE_TESSELLATION_CONTROL | STAGE_TESSELLATION_EVALUATION |
		STAGE_GEOMETRY_SHADER | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT))
		a |= VK_ACCESS_UNIFORM_READ_BIT | VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
	if (stages & VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT)
		a |= VK_ACCESS_INPUT_ATTACHMENT_READ_BIT;
	if (stages & STAGE_DEPTH_TESTS)
		a |= VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
	if (stages & VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT)
		a |= VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
	if (stages & VK_PIPELINE_STAGE_TRANSFER_BIT)
		a |= VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
	if (stages & VK_PIPELINE_STAGE_HOST_BIT)
		a |= VK_ACCESS_HOST_READ_BIT | VK_ACCESS_HOST_WRITE_BIT;
	return a;
}

/* Check the stages and accesses that one side of a barrier or of a pass's dependency names. */
void check_accesses(uint32_t stages, uint32_t access, char const *what)
{
	if (!stages)
		report("%s names no stage", what);
	else
	{
		uint32_t const unsupported = access & ~stage_accesses(stages);
		if (unsupported)
			report("%s names an access its stages never make (%x of stages %x)", what, unsupported, stages);
	}
	if ((stages & VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT) && families_played && !family_computes[family_open])
		report("%s names the compute shaders' stage on a queue that runs none", what);
}

/* the graphics stages in their order */
static uint32_t const graphics_stages[] = { STAGE_DRAW_INDIRECT, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT,
	STAGE_VERTEX_SHADER, STAGE_TESSELLATION_CONTROL, STAGE_TESSELLATION_EVALUATION, STAGE_GEOMETRY_SHADER,
	VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
	VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT };
enum { GRAPHICS_STAGES = sizeof(graphics_stages) / sizeof(graphics_stages[0]) };

/* Return a barrier's source stages and all that come before them. TOP_OF_PIPE adds no stage,
   so a source of TOP_OF_PIPE alone gives 0 and waits for no access. */
static uint32_t stages_before(uint32_t s)
{
	int i, seen = 0;
	uint32_t m = s & ~(uint32_t)VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
	if (s & (STAGE_ALL_COMMANDS | STAGE_BOTTOM_OF_PIPE))
		return STAGES_ALL;
	if (s & STAGE_ALL_GRAPHICS)
		m |= STAGES_GRAPHICS;
	for (i = GRAPHICS_STAGES - 1; i >= 0; i--)
	{
		seen |= (s & graphics_stages[i]) != 0;
		if (seen)
			m |= graphics_stages[i];
	}
	return m;
}

/* Return a barrier's destination stages and all that come after them. BOTTOM_OF_PIPE adds no stage,
   so a destination of BOTTOM_OF_PIPE alone gives 0 and no later access waits. */
static uint32_t stages_after(uint32_t s)
{
	int i, seen = 0;
	uint32_t m = s & ~(uint32_t)STAGE_BOTTOM_OF_PIPE;
	if (s & (STAGE_ALL_COMMANDS | VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT))
		return STAGES_ALL;
	if (s & STAGE_ALL_GRAPHICS)
		m |= STAGES_GRAPHICS;
	for (i = 0; i < GRAPHICS_STAGES; i++)
	{
		seen |= (s & graphics_stages[i]) != 0;
		if (seen)
			m |= graphics_stages[i];
	}
	return m;
}

/* Expand ALL_COMMANDS and ALL_GRAPHICS without adding earlier or later stages. */
static uint32_t stages_whole(uint32_t s)
{
	return s & STAGE_ALL_COMMANDS ? STAGES_ALL : s & STAGE_ALL_GRAPHICS ? s | STAGES_GRAPHICS : s;
}

int pass_number, in_pass;
VkCommandBuffer frame_commands;
int into_buffer_ahead;

/* Record which images the frame's command buffer uses in this submission.
   Report an image if the second command buffer touches it after the watch records
   its use by the frame. The watch sees commands in recording order, but the second
   command buffer runs first. */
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
	return s & VK_PIPELINE_STAGE_TRANSFER_BIT ? "copy" : s & VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT ? "compute" :
		s & VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT ? "color output" : s & STAGE_DEPTH_TESTS ? "depth test" :
		s & VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT ? "fragment shader" : s & STAGE_VERTEX_SHADER ? "vertex shader" :
		s & VK_PIPELINE_STAGE_HOST_BIT ? "host" : "?";
}

/* Give the resource kind for a diagnostic, distinguishing images by their use. */
char const *resource_description(struct object const *o)
{
	return o->kind == BUFFER ? "buffer" : o->depth ? "depth image" :
		o->usage & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT ? "color image" : "texture image";
}

/* Record an access. Reuse an identical entry if no barrier has yet extended its chain. */
static void access_add(struct object *o, uint32_t stage, uint32_t access, int write, uint64_t start, uint64_t end,
	char const *what)
{
	struct access *a;
	int i;
	for (i = 0; i < o->count; i++)
	{
		a = &o->list[i];
		if (a->pass == (in_pass ? pass_number : 0) && a->stage == stage && a->access == access && a->write == write &&
			a->start == start && a->end == end && !a->chain && !strcmp(a->what, what))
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

/* Check for a flush of the allocation in the current submission before the card reads a mapped
   buffer in simulated noncoherent memory.
   Record card writes so vkFreeMemory can check for invalidation. check_ranges in
   vulkan_watch_memory.c records both flushes and invalidations. */
static inline __attribute__((always_inline)) void check_buffer_coherence(struct object *memory, int write)
{
	VkFlags const flags = kind_flags(memory->memory_kind);
	if (!(flags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) || (flags & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT))
		return;
	if (write)
		memory->card_wrote = 1;
	else if (memory->mapped && memory->flushed != submission_recorded)
		report("the card reads memory that is not coherent, and what the processor wrote there was not flushed");
}

/* Check a command's read or write against earlier accesses and record it for later checks.
   A buffer range includes START and excludes END. For a whole image, use START 0 and END ~0. */
void access_check(struct object *o, uint32_t stage, uint32_t access, int write, uint64_t start, uint64_t end,
	char const *what)
{
	struct object *memory;
	int i;
	if (!o)
		return;
	object_use(o);
	memory = find_checked_memory(o);
	check_ahead_of_frame(o);
	object_use(memory);
	if (write)
		o->written = 1;
	if (memory_kind_count && o->kind == BUFFER && memory && stage != VK_PIPELINE_STAGE_HOST_BIT)
		check_buffer_coherence(memory, write);
	/* Check overlapping ranges where either access writes. An earlier write must be available
	   to the later stage. Only a later read also needs its access mask covered. An earlier read
	   need only finish before a write. */
	for (i = 0; i < o->count; i++)
	{
		struct access *a = &o->list[i];
		int safe;
		if (a->start >= end || start >= a->end || (!a->write && !write))
			continue;
		if (in_pass && a->pass == pass_number)
			continue;       /* The watch skips all accesses in the same pass here. See check_target_read. */
		if (a->write)
			safe = a->avail && (a->seen_stage & stage) && (write || (a->seen_access & access) == access);
		else
			safe = (a->chain & stage) != 0;
		if (!safe)
			report("no order: %s, %s (%s) after %s", resource_description(o), what, stage_name(stage), a->what);
	}
	/* A write replaces earlier accesses whose entire range it covers. Keep those in the current pass. */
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

/* A write is available if an earlier barrier made it so or this source covers both its stage and access. */
static inline __attribute__((always_inline)) int write_available(struct access const *a, uint32_t src, uint32_t sa)
{
	return a->avail || ((a->stage & stages_whole(src)) && (a->access & sa));
}

/* Extend the execution order from source stages SRC to destination stages DST.
   For a memory barrier, use access masks SA and DA to track which writes become available and visible. */
void access_order(struct object *o, uint32_t src, uint32_t sa, uint32_t dst, uint32_t da, int memory)
{
	int i;
	uint32_t s = stages_before(src), d = stages_after(dst);
	for (i = 0; i < o->count; i++)
	{
		struct access *a = &o->list[i];
		if (!((a->stage | a->chain) & s))
			continue;
		if (memory && a->write && write_available(a, src, sa))
		{
			a->avail = 1;
			a->seen_stage |= stages_whole(dst);
			a->seen_access |= da;
		}
		a->chain |= d;
	}
}

/* Check that earlier accesses finish before the layout change and that earlier writes
   are available to it. Replace those accesses with one write for the layout change.
   This write falls between the barrier's source and destination stages. The destination
   masks say which stages and accesses can see it. */
void image_change_layout(struct object *o, uint32_t src, uint32_t sa, uint32_t dst, uint32_t da, uint32_t to,
	char const *what)
{
	int i;
	uint32_t s = stages_before(src);
	check_ahead_of_frame(o);
	for (i = 0; i < o->count; i++)
	{
		struct access *a = &o->list[i];
		int const ordered = ((a->stage | a->chain) & s) != 0;
		int const safe = ordered && (!a->write || write_available(a, src, sa));
		if (!safe)
			report("no order: %s, %s after %s", resource_description(o), what, a->what);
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

/* Retire all submissions through this number and discard their outstanding accesses. */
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
