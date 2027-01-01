/* port/graphics/host/vulkan_watch.h declares what the Vulkan loader stand-in shares across vulkan_watch*.c.
   These files build one library. Start with struct object for the objects it tracks and struct access for
   the reads and writes it checks. The declarations below the call macros are grouped by source file.
   README.md explains the WATCH_ settings named here. */
#ifndef PORT_VULKAN_WATCH_H
#define PORT_VULKAN_WATCH_H

#define _GNU_SOURCE
#include <dlfcn.h>
#include <pthread.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../vulkan_api.h"

/* EXPORT marks what is seen outside the library: the Vulkan calls, and watch_ask, watch_fail and watch_ended for the
   test programs. What this header declares without it is hidden. */
#define EXPORT __attribute__((visibility("default")))
#pragma GCC visibility push(hidden)

/* the host's own loader's calls */
#define X(name, result, arguments) extern result (*real_##name) arguments;
PORT_VULKAN_CALLS(X)
PORT_VULKAN_CALLS_ASKED(X)
#undef X

/* a buffer's barrier, as vkCmdPipelineBarrier takes it (sf and df: the queue families it goes from and to) */
typedef struct
{
	uint32_t sType;
	const void *pNext;
	VkFlags src, dst;
	uint32_t sf, df;
	VkBuffer buffer;
	VkDeviceSize offset, size;
} buffer_barrier;

/* ---- the card played ---- */

enum { FAMILY_LIMIT = 16 };   /* queue families simulated by WATCH_FAMILIES */
/* WATCH_CARD: the made-up cards, the phones' last */
enum { NO_CARD, GREEN, RED, BLUE, POWER, ADRENO, MALI, MALI_OLD, MALI_SMALL, CARD_COUNT };
#define PHONE (card_played >= POWER)
struct made_card
{
	char const *word, *name;             /* in WATCH_CARD, and as the card calls itself */
	uint32_t vendor, device, type;
	char const *families;                /* its queue families, as WATCH_FAMILIES has them */
	uint32_t lanes;                      /* subgroup size unless WATCH_LANES overrides it, 0 for the host's own */
};
struct memory_kind { VkFlags flags; uint32_t heap; };
/* features, by their place in the specification's list. What uses one that was not asked for when the device was opened
   (check_feature) is undefined on a card, whatever the host's own driver makes of it */
enum { F_CUBE_ARRAY = 2, F_GEOMETRY = 4, F_TESSELLATION = 5, F_SAMPLE_SHADING = 6, F_DUAL_BLEND = 7, F_LOGIC = 8,
	F_CLAMP = PORT_VK_FEATURE_DEPTH_CLAMP,
	F_BIAS_CLAMP = 12, F_NOT_SOLID = 13, F_BOUNDS = 14, F_WIDE = 15, F_ALPHA_ONE = 17, F_VIEWPORTS = 18,
	F_ANISOTROPY = PORT_VK_FEATURE_SAMPLER_ANISOTROPY, F_ETC2_TEXTURES = 20, F_ASTC_TEXTURES = 21,
	F_PRECISE = PORT_VK_FEATURE_OCCLUSION_QUERY_PRECISE, F_VERTEX_STORES = 25,
	F_FRAGMENT_STORES = 26, F_GATHER = 28, F_MORE_FORMATS = 29, F_CLIP = 37, F_CULL = 38,
	F_FLOAT64 = PORT_VK_FEATURE_SHADER_FLOAT64, F_INT64 = PORT_VK_FEATURE_SHADER_INT64, F_INT16 = 41 };

/* Vulkan guarantees these limits on every card. The watch checks portable commands against
   them directly and uses own_limits for checks that depend on the selected card. */
enum
{
	LEAST_IMAGE_SIDE = 4096, LEAST_IMAGE_LAYERS = 256,
	LEAST_ALLOCATIONS = 4096, LEAST_SAMPLERS = 4000, LEAST_BOUND_SETS = 4,
	LEAST_STAGE_COMPONENTS = 64, SET_BUFFER_ALIGNMENT = 256,
	LEAST_GROUPS_PER_DIMENSION = 65535, LEAST_PUSH_CONSTANT_BYTES = 128,
	LEAST_UNIFORM_BUFFER_BYTES = 16384, LEAST_STORAGE_BUFFER_BYTES = 1u << 27,
	LEAST_VERTEX_BINDINGS = 16, LEAST_VERTEX_ATTRIBUTES = 16,
	LEAST_VERTEX_STRIDE = 2048, LEAST_ATTRIBUTE_OFFSET = 2047
};

/* Vulkan values the watch needs in addition to those in vulkan_api.h. */
enum
{
	REFUSED = -3,   /* VK_ERROR_INITIALIZATION_FAILED when the watch stops a call */
	VK_ERROR_OUT_OF_POOL_MEMORY = -1000069000,
	LAYOUT_DEPTH_READ_ONLY = 4, LAYOUT_PREINITIALIZED = 8,
	BOTH_PARTS = VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT,
	FIRST_DUAL_SOURCE_BLEND_FACTOR = 15,
	STAGE_DRAW_INDIRECT = 0x2, STAGE_VERTEX_SHADER = 0x8, STAGE_TESSELLATION_CONTROL = 0x10,
	STAGE_TESSELLATION_EVALUATION = 0x20, STAGE_GEOMETRY_SHADER = 0x40, STAGE_ALL_GRAPHICS = 0x8000,
	STAGE_BOTTOM_OF_PIPE = 0x2000, STAGE_ALL_COMMANDS = 0x10000,
	STAGE_DEPTH_TESTS = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
	VK_DESCRIPTOR_TYPE_SAMPLER = 0, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE = 2,
	VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER = 4,
	VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC = 8, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC = 9
};

/* ---- objects ---- */

/* The kinds of object. kind_names has a word for each in the same order. SET, POOL and LAYOUT are a descriptor set,
   its pool and its layout. CODE is a pipeline cache. */
enum { IMAGE = 1, VIEW, BUFFER, MEMORY, FRAMEBUFFER, PASS, PIPELINE, SET, POOL, MODULE, FENCE, COMMANDS, QUERIES,
	SAMPLER, CODE, LAYOUT };
/* Limits on what the watch records. The bucket count must be a power of two for the mask in object_slot. */
enum { ATTACHMENTS = 3, TRACKED_QUERIES = 4096, OBJECT_BUCKETS = 65536, TRACKED_BINDINGS = 8 };
/* The set count follows the counts for the individual descriptor types. */
enum { SET_COUNT_INDEX = VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT + 1, POOL_COUNTS = SET_COUNT_INDEX + 1 };
/* "a" or "an" before a kind's name */
#define A_KIND(kind) ((kind) == IMAGE ? "an" : "a")
/* one read or write of an image or a buffer, and what the barriers after it did for it */
struct access
{
	uint32_t stage, access;
	uint32_t chain;                      /* the stages that wait for it, by one barrier or several in a row */
	uint32_t seen_stage, seen_access;    /* a write: where its bytes can be seen by now */
	int write;
	int avail;                           /* a write: a barrier made its bytes available */
	int pass;                            /* the pass it lies in, by number; 0: none */
	unsigned long submission;   /* the one it was recorded for */
	uint64_t start, end;
	char what[40];
};
/* A binding of a set, as it was last written. serial is the serial of its view or buffer, and sampler_serial that of
   its sampler. With them a later draw can tell a reused handle from the original object. */
struct slot
{
	uint32_t type;
	uint64_t view, buffer, offset, range;
	uint32_t layout;
	uint64_t sampler;
	unsigned long serial, sampler_serial;
};
struct object
{
	struct object *next;
	/* the images and buffers, whose reads and writes are followed: the one after it in their list, and the one before */
	struct object *next_followed, *previous_followed;
	int kind;
	uint64_t handle;
	unsigned long used;   /* the last submission that uses it */
	/* A handle can be reused. The serial distinguishes the original object
	   from a new one with the same handle. */
	unsigned long serial, memory_serial, image_serial, view_serials[ATTACHMENTS];
	int written;   /* an image: something was written to it, and no change of layout gave it up since */
	/* an image: a pass, by number, and the parts of the image that clears and draws wrote in it. A barrier inside the
	   pass takes out the parts whose writes it brings to the shaders (vulkan_watch_order.c) */
	int written_pass;
	VkFlags cleared, drawn;
	uint32_t flags, kinds_allowed;
	uint64_t alignment, needed, bound_at;   /* an image's or a buffer's requirements, and where it lies in its piece */
	/* all of them a piece of memory's but linear, which is an image's tiling or a sampler's filter */
	int mapped, card_wrote, linear, bound_images, bound_buffers;
	unsigned long flushed;   /* the submission being recorded when the piece was last flushed */
	int heap_counted;   /* a piece of memory: the heap its megabytes count in, plus one */
	/* images, buffers and pieces of memory */
	struct access *list;
	int count, room;
	uint32_t layout, format, width, height, slices, levels, layers, usage;
	int depth;   /* the format is D24_UNORM_S8_UINT or D32_SFLOAT_S8_UINT */
	uint64_t size, memory;
	void *mapping;       /* start of a mapping from byte zero, for checking corner numbers */
	uint64_t mapped_end;   /* a piece of memory: where its mapping ends */
	uint32_t memory_kind;
	void *own;   /* memory's bytes (WATCH_NODRAW) */
	VkFlags copied_into;   /* memory: the uses of a buffer in it that copies go into */
	int hollow;   /* memory with no addresses (WATCH_HOLLOW) */
	/* views, framebuffers, passes */
	uint64_t image_handle, views[ATTACHMENTS];
	int view_count;
	VkAttachmentDescription attachments[ATTACHMENTS];
	int attachment_count;
	uint32_t subpass_layouts[ATTACHMENTS];
	int color_attachment, depth_stencil_attachment;   /* attachment indices, or -1 when absent */
	VkFlags parts;                          /* a view: the parts of its image */
	uint32_t inputs;                        /* the attachments that shaders read, a bit each */
	VkFlags order_parts;                    /* a pass, a pipeline: the parts of its targets read in the order drawn */
	VkSubpassDependency in, out, self;      /* self: what a barrier inside the pass may be */
	int has_in, has_out, has_self;
	/* modules, pipelines, sets */
	uint32_t bindings;
	uint64_t shader_hash;   /* hash of the original module bytes, before WATCH_HALF */
	int depth_or_stencil_test, corner_numbers;
	uint32_t vertex_outputs;    /* floats, including position */
	VkFlags writes;                         /* a pipeline: the color and the depth, where it writes them; not the stencil */
	struct slot slots[TRACKED_BINDINGS];
	uint64_t pool;
	/* held gives the counts for a layout, a set or all sets in a pool.
	   held_most gives the pool's capacity. */
	uint32_t held[POOL_COUNTS], held_most[POOL_COUNTS];
	/* fences, command buffers */
	unsigned long submission;
	unsigned long framed;   /* an image: the last submission whose frame commands use it (into_buffer_ahead) */
	int pending;
	double mb;   /* a piece of memory: its megabytes, where WATCH_MB counts them */
	unsigned char *query;   /* State of each tracked query in a pool (vulkan_watch_draw.c). */
};

/* ---- the commands being recorded ---- */

/* A command buffer's recording state in object.flags. */
enum { COMMANDS_BEGUN = 1, COMMANDS_ENDED = 2 };

/* The missing-state report prints these bits, so keep their values stable. */
enum { S_VIEWPORT = 1, S_SCISSOR = 2, S_PIPELINE = 64, S_SET = 128 };
/* Keep the index binding and vertex binding zero separately. A channel clear draw replaces the latter. */
struct bound_state
{
	struct object *pipeline, *set;
	int state;
	struct object *numbers, *vertices;
	uint64_t numbers_at, vertices_at;
};
/* Include the aggregate stage bits as well as the stages they stand for. */
enum
{
	STAGES_GRAPHICS = STAGE_ALL_GRAPHICS | STAGE_DRAW_INDIRECT | VK_PIPELINE_STAGE_VERTEX_INPUT_BIT |
		STAGE_VERTEX_SHADER | STAGE_TESSELLATION_CONTROL | STAGE_TESSELLATION_EVALUATION | STAGE_GEOMETRY_SHADER |
		VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | STAGE_DEPTH_TESTS | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
	STAGES_ALL = STAGES_GRAPHICS | STAGE_ALL_COMMANDS | VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT |
		VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT | STAGE_BOTTOM_OF_PIPE |
		VK_PIPELINE_STAGE_HOST_BIT
};

/* ---- at the head and the end of a call ---- */

/* Both macros return from the function that uses them. FAIL_IF_ASKED returns the result that WATCH_FAIL or watch_fail
   asks for, if this call is one to fail. FAIL_IF_LOST returns VK_ERROR_DEVICE_LOST once the device is lost. */
#define FAIL_IF_ASKED(name) do { int result_; if (call_fails(#name, &result_)) return result_; } while (0)
#define FAIL_IF_LOST() do { if (device_is_lost) { calls_failed++; return VK_ERROR_DEVICE_LOST; } } while (0)
/* ENTER takes commands_lock and watch_lock for a call on the queue or on a command buffer. Only one thread at a time may
   make such a call, and a second one is reported. ENTER_BUFFER does the same for a command in the buffer c, a variable
   of the function that uses it. LEAVE releases both locks. */
#define ENTER(name) enter_commands(#name)
#define ENTER_BUFFER(name) enter_buffer(#name, c)
#define LEAVE leave_commands()

/* ---- vulkan_watch.c ---- */

/* the host's loader's calls that not every loader has, or that the backend asks for by name */
extern VkResult (*real_version)(uint32_t *);
extern VkResult (*real_layers)(uint32_t *, VkLayerProperties *);
extern void (*real_props2)(VkPhysicalDevice, port_vk_physical_device_properties2 *);
extern void (*real_features2)(VkPhysicalDevice, port_vk_physical_device_features2 *);
extern int no_loader;                    /* watch_start could not open the host loader */
/* watch_lock protects object reads and changes except during device teardown and replacement.
   Calls that use ENTER or ENTER_BUFFER take commands_lock first. Some bindings take only watch_lock. */
extern pthread_mutex_t watch_lock;
extern pthread_mutex_t commands_lock;

/* the settings */
extern int option_lazy, option_one_lock, option_fill;     /* WATCH_LAZY, WATCH_LOCK, WATCH_FILL */
extern int option_kinds, option_not_coherent, option_hollow;      /* WATCH_KINDS, WATCH_STALE, WATCH_HOLLOW */
extern int option_float_depth, option_no_order;    /* WATCH_FLOAT, WATCH_NOORDER */
extern int option_least, option_no_draw;           /* WATCH_LEAST, WATCH_NODRAW */
extern int option_joins;                           /* WATCH_JOINS */
extern double option_memory_mb, option_seen_mb;    /* WATCH_MB, WATCH_SEEN */
extern uint32_t option_layers, option_lanes;       /* WATCH_LAYERS, WATCH_LANES */
extern int card_played;                  /* WATCH_CARD */
extern char const *families_played;      /* WATCH_FAMILIES, or the card's own */
extern int family_computes[FAMILY_LIMIT], family_open;        /* compute support and last requested simulated family */

/* the kinds of memory played (WATCH_KINDS, WATCH_CARD, WATCH_STALE): each
   one's properties and heap, and which of them an image and a buffer may lie
   in. All of them use the host's first memory type unless WATCH_NODRAW supplies the memory itself. */
extern struct memory_kind memory_kinds[8];
extern uint32_t memory_kind_count, heap_count, image_kinds, buffer_kinds;
/* Heap limits and the memory charged against them in MiB. With no explicit limit, the watch advertises
   8 GiB with WATCH_NODRAW or the size of the host's first heap otherwise. */
extern double heap_mb[4], heap_live[4];

/* asked_version records the API version the application requests.
   features_on, order_on, order_parts and open_card describe the device whose queue the backend uses.
   last_features_on, last_order_on and last_order_parts record the latest request that reaches the feature checks.
   last_card records the card the backend names in the latest vkCreateDevice call that reaches the driver.
   The backend also opens a device just to see whether it opens. */
extern uint32_t asked_version;
extern VkBool32 features_on[PORT_VK_FEATURE_WORDS], last_features_on[PORT_VK_FEATURE_WORDS];
extern int order_on, last_order_on;
extern VkFlags order_parts, last_order_parts;   /* the parts of a target whose ordered read the device was opened with */
extern VkPhysicalDevice open_card, last_card;

/* the counts, most of them for the report */
extern unsigned long serials_given, samplers_live;
extern unsigned long calls_failed, allocations_most, allocations_live, allocations_made, submissions_made;
extern double megabytes_live, megabytes_most;
extern long seen_buffers;   /* simulated device-local, host-visible bindings counted before the driver call */
extern unsigned long driver_pipelines;   /* the calls to the driver's pipeline compiler, and the milliseconds they took */
extern double driver_time, driver_longest;
/* WATCH_CODE counts misses and hits in the simulated graphics pipeline cache.
   It also records the last initial data size on the first device and counts requests for bytes. */
extern unsigned long codes_compiled, codes_found, code_bytes_given, code_requests;

extern pthread_t drawing_thread;   /* last vkQueueSubmit thread past FAIL_IF_ASKED, even on loss or refusal */
extern int has_submitted;          /* such a call has occurred */
/* the devices opened so far, without those that no queue was asked of; the submissions of the one open now */
extern int devices_opened;
extern long device_submits;
/* WATCH_LOST: the device open now is lost; WATCH_GONE: the openings still to refuse */
extern int device_is_lost, openings_to_refuse;
extern double first_loss_at;   /* when the first was, in milliseconds */
/* WATCH_HANG sets device_hangs and records the start time in milliseconds.
   After WATCH_HANG_MS, fence waits succeed again. Without it, they keep timing out.
   The flag stays set in either case. The watch still withholds submissions and reports fences as not ready. */
extern int device_hangs;
extern double device_hangs_from;
/* a wait for it ended without an answer: the thread that draws is to make nothing more on it */
extern int device_given_up;
extern long waits_unanswered;            /* such waits in the whole run */
/* threads making pipelines or allocating memory now, and graphics pipeline creation calls so far */
extern int threads_in_driver, threads_allocating;
extern long pipelines_asked;
/* watch_ended sets the flag and checks the count of vkCreateInstance calls in progress.
   Calls that see the flag are reported. */
extern int backend_ended, instances_making;

void write_log(void);
void report(char const *format, ...);
double milliseconds(void);
void device_lose(void);
int call_fails(char const *name, int *result);
void sleep_milliseconds(long ms);
void call_slow(char const *name);
int device_silent(void);
void wait_that_hangs(char const *name, uint64_t t);
long submission_asked(char const *setting);
/* driver_data_make simulates driver data that the program destroys at exit.
   check_driver_data reports a call that comes after that data is gone. */
void driver_data_make(void);
void check_driver_data(char const *call);

/* ---- vulkan_watch_card.c ---- */

extern struct made_card const made_cards[CARD_COUNT];
extern port_vk_limits_start own_limits;   /* last limits before the WATCH_LAYERS override */
int card_named(char const *v);
void kinds_set(void);
VkFlags kind_flags(uint32_t k);
VkFlags format_uses(uint32_t format, int linear);
EXPORT void vkGetPhysicalDeviceProperties(VkPhysicalDevice d, port_vk_physical_device_properties *p);

/* ---- vulkan_watch_objects.c ---- */

extern char const *const kind_names[];
extern struct object *object_table[OBJECT_BUCKETS], *objects_followed;
/* the submissions, by number: the one being recorded, and the last that is finished */
extern unsigned long submission_recorded, submission_finished;
extern VkDevice open_device;   /* the one that a queue was asked of */
extern int pass_number, in_pass;
/* A submission may have two command buffers: the frame's, and one that runs
   before it. The one begun while the frame's is being recorded is the one that
   runs first. It may be recorded while the frame's pass is open.
   into_buffer_ahead is set while a command goes into it. Commands are followed
   in the order they are recorded, so what goes ahead may touch no image that
   the frame's commands used before */
extern VkCommandBuffer frame_commands;
extern int into_buffer_ahead;
extern struct object *pass_now, *framebuffer_now;
struct object *object_find(int kind, uint64_t handle);
struct object *object_make(int kind, uint64_t handle);
void object_use(struct object *o);
void object_drop(int kind, uint64_t handle);
/* a call names an object: 1 when it is there (or no object is named); else
   reported, and the caller does not pass the call on: the host's driver
   could read memory it has given back */
int check_there(int kind, uint64_t handle, char const *what);
/* the object that an older one named, or NULL without a report if its own
   number no longer matches the one kept when it was named */
struct object *object_still(int kind, uint64_t handle, unsigned long serial);
/* an image or a buffer is used by a command: it lies in a piece of memory,
   and that piece is the one it was put in */
void check_in_memory(struct object *o);
void check_feature(int feature, char const *what);
void check_accesses(uint32_t stages, uint32_t access, char const *what);
char const *resource_description(struct object const *o);
/* Check a read or write against earlier accesses and record it for later checks.
   A buffer range includes start and excludes end. For a whole image, pass 0 and ~0ull. */
void access_check(struct object *o, uint32_t stage, uint32_t access, int write, uint64_t start, uint64_t end,
	char const *what);
/* Record which later stages must wait for earlier accesses to this object.
   If memory is nonzero, also record which writes the barrier makes available
   and which later accesses can see them. */
void access_order(struct object *o, uint32_t src, uint32_t sa, uint32_t dst, uint32_t da, int memory);
/* Check that earlier accesses finish before the layout change and that earlier writes
   are available to it. Replace those accesses with one write for the layout change.
   The write falls between the barrier's source and destination stages.
   The destination masks say which stages and accesses can see it. */
void image_change_layout(struct object *o, uint32_t src, uint32_t sa, uint32_t dst, uint32_t da, uint32_t to,
	char const *what);
/* Retire accesses through this submission on a fence check, an idle wait or a discard. */
void submissions_end(unsigned long submission);

/* ---- vulkan_watch_submit.c ---- */

extern int held_back_count;   /* WATCH_LAZY's submissions held back */
void check_outside_pass(char const *what);
void enter_commands(char const *name);
/* Locks commands_lock and then watch_lock for a command in buffer c.
   If this buffer runs before the frame's buffer, the command is outside the frame's pass.
   Call leave_commands to restore the pass state and release both locks. */
void enter_buffer(char const *name, VkCommandBuffer c);
void leave_commands(void);
VkResult submissions_let_go(void);

/* ---- vulkan_watch_shaders.c and vulkan_watch_half.c ---- */

/* The SPIR-V header gives an exclusive upper bound on result IDs.
   At RESULT_ID_LIMIT the watch skips rounding and the per-ID NoContraction check. */
enum { WORDS_HEAD = 5, ID_BOUND_WORD = 3, RESULT_ID_LIMIT = 0x400000, OP_VARIABLE = 59, OP_DECORATE = 71 };

/* ---- vulkan_watch_half.c ---- */

extern unsigned long halves_rounded;
uint32_t *half_shader(uint32_t const *words, size_t *count);

/* ---- vulkan_watch_memory.c ---- */

void own_image_size(VkDevice d, VkImage i, VkMemoryRequirements *m);
VkResult own_bytes(VkDevice d, VkDeviceMemory m, VkDeviceSize at, VkDeviceSize n, VkFlags f, void **p);

/* ---- vulkan_watch_commands.c ---- */

extern struct bound_state bound;
extern struct object *compute_pipeline, *compute_set;
/* a pipeline, vertex or index buffer, pass or framebuffer goes: the command buffer's state
   forgets it (a draw after its pipeline goes finds it never set, and so does an
   indexed draw after its index buffer goes) */
void state_forget(struct object *o);
struct object *image_of_view(uint64_t view);

/* ---- vulkan_watch_order.c ---- */

VkFlags order_parts_asked(VkDeviceCreateInfo const *info);
void pass_reads_record(struct object *pass, VkRenderPassCreateInfo const *info);
void pipeline_reads_record(struct object *pipeline, VkGraphicsPipelineCreateInfo const *info);
void target_cleared(struct object *image, VkFlags parts);
void target_drawn(struct object *image, VkFlags parts);
void check_target_read(struct object *image, VkFlags parts);
void barrier_in_pass(VkFlags src, VkFlags dst, VkFlags flags, uint32_t count, VkMemoryBarrier const *barriers,
	uint32_t others);

/* ---- vulkan_watch_draw.c ---- */

/* Supplies zero query counts for WATCH_NODRAW and marks them available when asked. */
VkResult own_counts(VkDevice d, VkQueryPool q, uint32_t f, uint32_t n, size_t size, void *p, VkDeviceSize stride,
	VkFlags flags);

#pragma GCC visibility pop

#endif
