/* port/graphics/host/vulkan_watch.h: what the files of the stand-in for the Vulkan loader share
   (vulkan_watch*.c, one library): the settings, the objects it follows, and what each file has for the
   others. */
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

/* nothing but the calls themselves is seen outside the library */
#pragma GCC visibility push(hidden)
struct memory_kind { VkFlags flags; uint32_t heap; };
struct bound_state { struct object *pipeline, *set; int state; };
struct made_card
{
	char const *word, *name;
	uint32_t vendor, device, type;
	char const *families;
};
/* the host's own loader's calls */
#define X(name, result, arguments) extern result (*real_##name) arguments;
PORT_VULKAN_CALLS(X)
#undef X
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
/* the calls for memory that is not coherent, and those that ask a card before it is given something */
typedef struct { uint32_t sType; const void *pNext; VkDeviceMemory memory; VkDeviceSize offset, size; } mapped_range;
/* WATCH_CARD: the made-up card played, and WATCH_STALE */
enum { NO_CARD, GREEN, RED, BLUE, POWER, ADRENO, MALI };
#define PHONE (card_played >= POWER)
#define FAIL_IF_ASKED(name) do { int result_; if (call_fails(#name, &result_)) return result_; } while (0)
#define FAIL_IF_LOST() do { if (device_is_lost) { calls_failed++; return VK_ERROR_DEVICE_LOST; } } while (0)
/* ---- objects ---- */
enum { IMAGE = 1, VIEW, BUFFER, MEMORY, FRAMEBUFFER, PASS, PIPELINE, SET, POOL, MODULE, FENCE, COMMANDS, QUERIES,
	SAMPLER, CODE,
	LAYOUT };
/* "a" or "an" before a kind's name */
#define A_KIND(kind) ((kind) == IMAGE ? "an" : "a")
struct access
{
	uint32_t stage, access, chain, seen_stage, seen_access;
	int write, avail, pass;
	unsigned long submission;   /* the one it was recorded for */
	uint64_t start, end;
	char what[40];
};
struct slot { uint32_t type; uint64_t view, buffer, offset,
	range; uint32_t layout; uint64_t sampler; unsigned long serial, sampler_serial; };
struct object
{
	struct object *next;
	struct object *next_followed, *last_followed;   /* the images and buffers, whose reads and writes are followed */
	int kind;
	uint64_t handle;
	unsigned long used;   /* the last submission that uses it */
	/* its own number: a name (the handle) may be given to a newer object once
	   this one is destroyed, and what still means this one is then found out */
	unsigned long serial, memory_serial, of_serial, view_serials[3];
	int written;   /* an image: something was written to it, and no change of layout gave it up since */
	uint32_t flags, kinds_allowed;
	uint64_t alignment, needed, bound_at;   /* an image's or a buffer's requirements, and where it lies in its piece */
	int mapped, card_wrote, linear, bound_images, bound_buffers;
	unsigned long flushed;   /* the submission being recorded when the piece was last flushed */
	int heap_counted;   /* a piece of memory: the heap its megabytes count in, plus one */
	/* images and buffers */
	struct access *list;
	int count, room;
	uint32_t layout, format, width, height, levels, layers, usage;
	int depth;
	uint64_t size, memory;
	uint64_t mapped_end;   /* a piece of memory: where its mapping ends */
	uint32_t memory_kind;
	void *own;   /* memory's bytes (WATCH_NODRAW) */
	VkFlags copied_into;   /* memory: the uses of a buffer in it that copies go into */
	int hollow;   /* memory with no addresses (WATCH_HOLLOW) */
	/* views, framebuffers, passes */
	uint64_t of, views[3];
	int view_count;
	VkAttachmentDescription attachments[3];
	int attachment_count;
	uint32_t inside[3];
	int colour, deep, input_count;
	VkSubpassDependency in, out;
	int has_in, has_out;
	/* modules, pipelines, sets */
	uint32_t bindings;
	uint64_t words;   /* a module's, hashed */
	int depth_test;
	struct slot slots[8];
	uint64_t pool;
	/* a set layout: its descriptors by type (the specification's 11); a
	   set: those of its layout; a pool: the most it was made for and those
	   its sets have now, the sets themselves counted at 11 */
	uint32_t held[12], held_most[12];
	/* fences, command buffers */
	unsigned long submission;
	unsigned long framed;   /* an image: the last submission whose frame commands use it (aside) */
	int pending;
	double mb;
	unsigned char *query;   /* a query pool: 1 taken back, 2 begun, 3 ended */
};
/* a feature of the specification's list, by its place there, was asked for
   when the device was opened: what uses one that was not is undefined on a
   card, whatever the host's own driver makes of it */
enum { F_CUBE_ARRAY = 2, F_GEOMETRY = 4, F_TESSELLATION = 5, F_SAMPLE_SHADING = 6, F_DUAL_BLEND = 7, F_LOGIC = 8,
	F_CLAMP = 11, F_BIAS_CLAMP = 12, F_NOT_SOLID = 13, F_BOUNDS = 14, F_WIDE = 15, F_ALPHA_ONE = 17, F_VIEWPORTS = 18,
	F_ANISOTROPY = 19, F_PRECISE = 23, F_VERTEX_STORES = 25, F_FRAGMENT_STORES = 26, F_GATHER = 28, F_MORE_FORMATS = 29,
	F_CLIP = 37, F_CULL = 38, F_FLOAT64 = 39, F_INT64 = 40, F_INT16 = 41 };
/* ---- the order of reads and writes ---- */
#define STAGES_ALL 0x1ffffu
#define STAGES_GRAPHICS 0x87feu
#define ENTER(name) enter_commands(#name)
#define ENTER_BUFFER(name) enter_buffer(#name, c)
#define LEAVE leave_commands()
enum { S_VIEWPORT = 1, S_SCISSOR = 2, S_BLEND = 4, S_COMPARE = 8, S_WRITE = 16, S_REFERENCE = 32, S_PIPELINE = 64,
	S_SET = 128 };
#define EXPORT __attribute__((visibility("default")))

/* ---- vulkan_watch.c ---- */
extern VkResult (*real_version)(uint32_t *);
extern VkResult (*real_layers)(uint32_t *, VkLayerProperties *);
extern void (*real_props2)(VkPhysicalDevice, port_vk_physical_device_properties2 *);
extern void (*real_features2)(VkPhysicalDevice, port_vk_physical_device_features2 *);
extern VkResult (*real_image_most)(VkPhysicalDevice, uint32_t, uint32_t, uint32_t, VkFlags, VkFlags,
	VkImageFormatProperties *);
extern VkResult (*real_flush)(VkDevice, uint32_t, const mapped_range *),
	(*real_invalidate)(VkDevice, uint32_t, const mapped_range *);
extern pthread_mutex_t watch_lock;
extern pthread_mutex_t commands_lock;
extern int no_loader;
extern int option_lazy, option_one_lock, option_kinds, option_fill, option_float_depth, option_no_order, option_hollow;
extern int option_least;   /* WATCH_LEAST */
extern int option_no_draw;   /* WATCH_NODRAW */
extern unsigned long driver_pipelines;   /* its pipelines, and the milliseconds they took */
extern double driver_time, driver_longest;
extern int family_computes[16], family_open;   /* WATCH_FAMILIES */
extern int card_played, option_not_coherent;
extern char const *families_played;   /* WATCH_FAMILIES, or the card's own */
/* the kinds of memory played (WATCH_KINDS, WATCH_CARD, WATCH_STALE): each
   one's properties and heap, and which of them an image and a buffer may lie
   in. All of them are the host's own first kind underneath */
extern struct memory_kind memory_kinds[8];
extern uint32_t memory_kind_count, heap_count, image_kinds, buffer_kinds;
extern double heap_mb[4], heap_live[4];   /* a heap's room where it has its own (0: the host's), and what is live there */
/* the features and the extension the open device was asked for, and the
   last device's (the backend also opens one only to see whether it opens) */
extern VkBool32 features_on[PORT_VK_FEATURE_WORDS], last_features_on[PORT_VK_FEATURE_WORDS];
extern int order_on, last_order_on;   /* the ordered read of the target */
extern uint32_t asked_version;   /* of the instance */
extern unsigned long serials_given, samplers_live;
extern double option_memory_mb, option_seen_mb;
extern uint32_t option_layers, option_lanes;
extern unsigned long calls_failed, allocations_most, allocations_live, allocations_made, submissions_made;
extern double megabytes_live, megabytes_most;
extern long seen_buffers;   /* buffers put into the fourth kind of memory */
/* WATCH_CODE: the pipelines compiled and those whose code was there; the bytes
   the first device was given, and how often they were asked for */
extern unsigned long codes_compiled, codes_found, code_bytes_given, code_bytes_asked;
extern VkPhysicalDevice open_card, last_card;   /* the open device's, and the last one's */
extern pthread_t drawing_thread;   /* the thread of the last submission */
extern int has_drawn;
/* WATCH_LOST: the device open now is lost; the openings still to refuse */
extern int device_is_lost, openings_to_refuse;
extern double first_loss_at;   /* when the first was, in milliseconds */
/* WATCH_HANG: the device open now ends nothing any more; its pipelines so far */
extern int device_hangs;
extern double device_hangs_from;
/* the devices opened so far; the submissions of the one open now */
extern int devices_opened;
extern long device_submits;
/* the program's end, after its own exit handlers */
extern int threads_in_driver;   /* the threads that make a pipeline now */
extern long pipelines_asked;
/* the backend's end is over (watch_test.cpp's part of the program's end says
   so): from then on nothing is asked of the driver, and no thread is in it */
extern int backend_ended, instances_making;
void write_log(void);
void report(char const *format, ...);
double milliseconds(void);
void device_lose(void);
int call_fails(char const *name, int *result);
/* WATCH_SLOW's call, a rest before it */
void call_slow(char const *name);
int device_silent(void);
void wait_that_hangs(char const *name, uint64_t t);
long submission_asked(char const *setting);
void driver_data_make(void);
void check_driver_data(char const *call);

/* ---- vulkan_watch_card.c ---- */
/* WATCH_CARD: the made-up cards. What each says is what public lists of the
   makers' Windows drivers show for their usual cards (limits, features,
   formats, kinds of memory, queue families); nothing here was read off a
   card. Their vendor numbers are the makers' own, so that whatever tells
   cards apart by them does so here */
extern struct made_card const made_cards[MALI + 1];
extern port_vk_limits_start own_limits;   /* the device's, as it last said them */
int card_named(char const *v);
/* the kinds played. 1: the card's own; 2: the processor sees it; 4: what it
   writes is there for the card at once (coherent); 8: read quickly (cached) */
void kinds_set(void);
VkFlags kind_flags(uint32_t k);
VkFlags format_uses(uint32_t format, int linear);
EXPORT void vkGetPhysicalDeviceProperties(VkPhysicalDevice d, port_vk_physical_device_properties *p);

/* ---- vulkan_watch_objects.c ---- */
extern char const *const kind_names[];
extern struct object *object_table[65536], *objects_followed;
extern unsigned long submission_recorded, submission_finished;
extern int held_back_count;   /* WATCH_LAZY's submissions held back */
extern VkDevice open_device;   /* the one that a queue was asked of */
extern int pass_number, in_pass;
/* A submission may be two command buffers: the first runs before the frame's,
   and is recorded beside them, some of it while their pass is open. The one
   begun while another is being recorded is that one: ASIDE while a command goes
   into it. Commands are followed in the order they are recorded, so what goes
   ahead may touch no image that the frame's commands used before */
extern VkCommandBuffer frame_commands;
extern int into_buffer_ahead, pass_of_frame;
extern struct object *pass_now, *framebuffer_now;
struct object *object_find(int kind, uint64_t handle);
struct object *object_make(int kind, uint64_t handle);
void object_use(struct object *o);
void object_drop(int kind, uint64_t handle);
/* a call names an object: 1 when it is there (or no object is named); else
   reported, and the caller does not pass the call on: the host's driver
   would read memory it has given back */
int check_there(int kind, uint64_t handle, char const *what);
/* the same for one that an older object named: its own number must be the
   one kept when it was named */
struct object *object_still(int kind, uint64_t handle, unsigned long serial);
/* an image or a buffer is used by a command: it lies in a piece of memory,
   and that piece is the one it was put in */
void check_in_memory(struct object *o);
void check_feature(int feature, char const *what);
void check_accesses(uint32_t stages, uint32_t access, char const *what);
char const *image_name(struct object *o);
void access_check(struct object *o, uint32_t stage, uint32_t access, int write, uint64_t start, uint64_t end,
	char const *what);
/* a barrier's effect on what an object was used for; memory: its accesses made
   available and visible too */
void access_order(struct object *o, uint32_t src, uint32_t sa, uint32_t dst, uint32_t da, int memory);
/* a layout change: a write of its own between the two scopes */
void image_change_layout(struct object *o, uint32_t src, uint32_t sa, uint32_t dst, uint32_t da, uint32_t to,
	char const *what);
/* the submissions up to this one are finished (a fence says so): what they
   did can meet nothing given from now on */
void submissions_end(unsigned long submission);

/* ---- vulkan_watch_submit.c ---- */
void check_outside_pass(char const *what);
void enter_commands(char const *name);
/* a command of the buffer that goes ahead is outside the frame's pass */
void enter_buffer(char const *name, VkCommandBuffer c);
void leave_commands(void);
VkResult submissions_let_go(void);

/* ---- vulkan_watch_memory.c ---- */
void own_image_size(VkDevice d, VkImage i, VkMemoryRequirements *m);
VkResult own_bytes(VkDevice d, VkDeviceMemory m, VkDeviceSize at, VkDeviceSize n, VkFlags f, void **p);

/* ---- vulkan_watch_commands.c ---- */
extern struct bound_state bound;
extern struct object *compute_pipeline, *compute_set;
/* an object goes: the command buffer's state does not name it any more (a
   draw after it finds its pipeline never set) */
void state_forget(struct object *o);
struct object *image_of_view(uint64_t view);

/* ---- vulkan_watch_draw.c ---- */
VkResult own_counts(VkDevice d, VkQueryPool q, uint32_t f, uint32_t n, size_t size, void *p, VkDeviceSize stride,
	VkFlags flags);

#pragma GCC visibility pop

#endif
