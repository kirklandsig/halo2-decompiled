/* port/graphics/vulkan/state.h: Declares the state shared by the Vulkan backend.
   Start at PORT_VULKAN_SUBMITS to see when the backend can reuse a command buffer and its part of each ring.
   The device and visibility queries come before it. Render passes, target images and drawing buffers follow.
   Part of graphics_vulkan.c. */

static pthread_mutex_t port_vulkan_lock = PTHREAD_MUTEX_INITIALIZER;
/* held while the window reads a frame's pixels (port_vulkan_window_frame), so that the program's end does not free them;
   taken before the other */
static pthread_mutex_t port_vk_window_lock = PTHREAD_MUTEX_INITIALIZER;
/* The window can call port_vulkan_room without the backend's lock. Registering the
   callback can also request a reservation with that lock held. The program
   may end on another thread meanwhile. So the driver is asked, a hung device's
   calls are taken from it (port_vk_leave_all) and the device goes
   (port_vk_release_device) with this lock held, and a device that is gone is
   not asked. It is taken with the backend's lock held or without, and that one
   never while this is held */
static pthread_mutex_t port_vk_room_lock = PTHREAD_MUTEX_INITIALIZER;
static __thread int port_vk_window_held; /* set on the thread that holds it for the window */
extern __thread int port_second_showing; /* showing the reader's picture in port_second_take_window */
/* The game can read a completed visibility test while the drawing thread loses the card. */
static _Atomic int port_vulkan_state;    /* 0 not tried yet, 1 on, -1 off */
static int port_vulkan_check;            /* HALO2_PORT_GRAPHICS_CHECK: the memory kept alongside and compared */
/* Keep small helpers in the loops that record draws and write corners. */
#define PORT_VK_INLINE static inline __attribute__((always_inline))
/* a copy of a size fixed when compiled, made in line where the compiler can
   promise it (the triangle loop copies the planes of each stage that
   needs them), the same bytes as memcpy's */
#if defined(__has_builtin)
#if __has_builtin(__builtin_memcpy_inline)
#define PORT_VK_COPY_INLINE(to, from, size) __builtin_memcpy_inline((to), (from), (size))
#endif
#endif
#ifndef PORT_VK_COPY_INLINE
#define PORT_VK_COPY_INLINE(to, from, size) memcpy((to), (from), (size))
#endif
/* four floats in one vector, for the triangle loop's
   four divisions in one (each lane's quotient is its own division's) */
typedef float port_vk_four __attribute__((vector_size(16)));

static void *port_vulkan_library;
static char port_vulkan_name[256];

/* Pass a handle that can be read again and set to VK_NULL_HANDLE. */
#define PORT_VK_DESTROY_AND_CLEAR(destroy, handle) \
	do \
	{ \
		if (handle) \
			destroy(port_vk_device, handle, NULL); \
		handle = VK_NULL_HANDLE; \
	} while (0)

static VkInstance port_vk_instance;
/* port_vk_first_lane: enables a first-lane broadcast of input 8 in the exact pixel shaders.
   A subgroup is the pixels that a shader works on together, and a lane is one of them. A flat number is the same at
   every pixel of the triangle, such as the triangle's place in the corners' buffer. The shaders take the vector
   containing that number from the subgroup's first lane (port_shader_key's first_lane).
   That is right only where a subgroup holds pixels of one
   triangle alone. llvmpipe does so: it calls its fragment shader for one triangle's block of pixels at a time. On
   another device a subgroup may hold pixels of several triangles, so it is never set there.

   The full corner record must fit both the vertex output and the fragment input limits. Each must allow at least
   96 components (port_vk_few_parts). The instance and device must both support Vulkan 1.1 for SPIR-V 1.3 subgroup
   reads. The instance requests Vulkan 1.1 when the loader supports it (port_vk_instance_11). The device must support
   basic subgroup operations and ballot operations in the fragment stage.
   HALO2_PORT_VULKAN_FIRST_LANE=0 disables these reads without changing the instance version.
   With the setting unset or 1, the backend enables them when all these conditions hold.
   port_vk_subgroup_size: the subgroup's lanes the device gives then (for the notes) */
static int port_vk_first_lane, port_vk_instance_11;
static uint32_t port_vk_subgroup_size;
static VkPhysicalDevice port_vk_physical;
/* the visibility tests' queries: the pool (made when a test first counts),
   the queries recorded so far, and the test (by serial) each counts for.
   The pool is a ring, so that a game that is always a frame ahead of the host
   device does not use it up. A query is reset before it is used again, outside
   a pass: the next ones are as a command buffer begins (port_vk_queries_reset) */
#define PORT_VULKAN_QUERIES 256
#define PORT_VULKAN_QUERIES_AHEAD 64      /* how many to reset ahead at a time */
/* the most vectors of four floats the vertex shader passes on for a pixel
   stage corner (graphics_shader_internal.h's PORT_CORNER_VECTORS: the place,
   and 23 the fragment shader takes). The shader reads the corner data from
   storage. Only chip mode takes a vertex input, one 32-bit corner number
   at location 0. */
#define PORT_VULKAN_CORNER_VECTORS 24
static int port_vk_query_precise;         /* the host device counts exactly */
static int port_vk_query_state;           /* 0 no pool yet, 1 made, -1 refused */
static VkQueryPool port_vk_query_pool;
static uint64_t port_vk_query_used;        /* the queries made: number n (0, 1, ...) is the pool's n % PORT_VULKAN_QUERIES */
static uint64_t port_vk_query_reset;       /* those before this number are reset, or used since */
static unsigned long port_vk_query_serial[PORT_VULKAN_QUERIES];
/* each query's submission (port_vk_submitted's number of the
   commands that hold it), and how many of the queries are read already
   (port_vulkan_queries_look reads them as their commands finish) */
static uint64_t port_vk_query_number[PORT_VULKAN_QUERIES];
static uint64_t port_vk_query_done;
/* The device copies query counts into memory the processor can read at the
   end of the commands that contain the queries (port_vk_queries_copy).
   If port_vk_query_bytes is NULL, the processor asks the driver instead.
   Even a finished query can make that call wait. llvmpipe returns only
   after it draws everything it has received.
   port_vk_query_copied is the next query number to consider for copying.
   It advances even when there is no buffer. */
static VkBuffer port_vk_query_buffer;
static VkDeviceMemory port_vk_query_memory;
static unsigned char *port_vk_query_bytes;
static uint64_t port_vk_query_copied;
static VkDevice port_vk_device;
static VkQueue port_vk_queue;
static uint32_t port_vk_queue_family;
/* set when the drawing queue runs compute shaders too (the
   depth buffer made color bytes on the host device, port_vk_depth_color) */
static int port_vk_queue_computes;
static VkPhysicalDeviceMemoryProperties port_vk_memory;
static uint32_t port_vk_kinds_usable;     /* of its kinds, a bit each (device.h) */
static int port_vk_processor;             /* the host device is a CPU (for example, llvmpipe) */
static int port_vk_divides;               /* and its driver's quotients are the processor's (port_shader_divider) */
static VkCommandPool port_vk_pool;
static VkCommandBuffer port_vk_commands;  /* the buffer being recorded: one of the two below */
static int port_vk_recording;            /* commands recorded and not yet given to the host device */
/* Present normally gives the frame's commands to the card without waiting for them (port_vk_give), and
   the next frame is recorded into the other of two command buffers while the card works on the
   first. In check mode, present calls port_vk_flush and waits instead.
   A buffer given without a wait is waited for before it is recorded into again, or earlier when a
   frame, a query's result or a texture needs it (port_vk_wait_number). What needs the card to
   finish everything (a copy back to the memory, a read of the image, a shared ring full) goes
   through port_vk_flush, which waits for every buffer given. A buffer still running never has
   its room written over. */
#define PORT_VULKAN_SUBMITS 2
static VkCommandBuffer port_vk_command_buffers[PORT_VULKAN_SUBMITS];
/* Beside each, one whose commands the card runs before those (port_vk_ahead).
   A texture upload there leaves the pass open. An upload that must follow earlier reads closes it. */
static VkCommandBuffer port_vk_ahead_buffers[PORT_VULKAN_SUBMITS];
static int port_vk_ahead_recording;
static VkFence port_vk_fences[PORT_VULKAN_SUBMITS];
#ifdef PORT_ANDROID_APP
/* What the window waits for before it closes its surface on this device,
   read under port_vulkan_lock: the fence of each slot's last submission.
   Zero without one, also if the queue refused the slot's new work. */
static uint64_t port_vk_window_fences[PORT_VULKAN_SUBMITS];
#endif
static VkFence port_vk_idle_fence;       /* of the submission that is waited for at once (port_vk_wait_idle) */
static int port_vk_pending[PORT_VULKAN_SUBMITS];  /* submitted with its own fence and not yet known to be finished */
static int port_vk_idle_out;             /* the same of port_vk_idle_fence (port_vk_wait_idle) */
static uint64_t port_vk_numbers[PORT_VULKAN_SUBMITS];      /* the number of each buffer's last submission with its own fence */
/* the pixel stage's draws counted as they begin, the count when
   each buffer's last submission with its own fence was given, and when the last of all was:
   the commands of every draw before that one lie in that submission or an
   earlier one (port_vk_texture_settle) */
/* At 42,000 draws a second a 32-bit count lasts some 28 hours. A count
   that starts again takes a texture in use for the oldest. The 64-bit
   count starts at 0. A build of watch_test.cpp starts it just below 2^32
   with PORT_VK_DRAWS_FROM, to go past that within its run. */
#ifndef PORT_VK_DRAWS_FROM
#define PORT_VK_DRAWS_FROM 0
#endif
static uint64_t port_vk_draw_now = PORT_VK_DRAWS_FROM;
static uint64_t port_vk_draws_given[PORT_VULKAN_SUBMITS];
static uint64_t port_vk_draws_given_last;
/* The clock for aging textures and pipelines, updated by port_vk_present_counted. */
static uint64_t port_vk_shown;           /* presents so far */
static uint64_t port_vk_second;          /* monotonic seconds at pixel setup or last counted present */
/* Submission numbers and the numbers stored with queries both use 64 bits.
   At 90 submissions a second a 32-bit count wraps in about 550 days.
   A new query can then look finished before its commands run. The tests
   start the count just below 2^32 with PORT_VK_GIVEN_FROM. */
#ifndef PORT_VK_GIVEN_FROM
#define PORT_VK_GIVEN_FROM 0
#endif
static uint64_t port_vk_submitted = PORT_VK_GIVEN_FROM;    /* submissions numbered so far (1, 2, ...) */
static uint64_t port_vk_finished = PORT_VK_GIVEN_FROM;     /* every submission up to this number is finished
                                                     (a queue's fence is signaled after everything
                                                     given before it) */
static int port_vk_current;                       /* the index of port_vk_commands */
static int port_vk_given_since_flush;             /* commands given without a wait since the last flush */
/* The rings in parts, one for each command buffer. The corners' buffer, the
   uniform slots with their descriptor sets and the textures' staging each
   have PORT_VULKAN_SUBMITS parts, and what a command buffer's commands read
   lies in that buffer's part alone. A part is taken from its start again
   when its buffer comes round (port_vk_give): what was last recorded there
   the host device has finished by the time the buffer is recorded into
   again (port_vk_begin waits for its fence). Its descriptor sets are kept, and
   each is written again when its slot is used (draw_sets.h). So a part that
   is used up in the middle of a frame while recording does not need the
   host device to finish everything. The commands go on without a wait
   and the other buffer takes the next ones (port_vk_ring_turn,
   corner_pieces.h says where a frame is cut).

   With one part for both, each time the shared part fills, the
   game stands until the card has drawn all it was given (port_vk_flush),
   the frame at hand included: the longer the busier the picture, so most of
   all in a fight. By default a card has separate parts. Where the processor
   draws, the default is one shared part to save address space.
   HALO2_PORT_VULKAN_RING_PARTS=1 selects separate parts, 0 one for both.
   The choice is made at startup and kept if the device changes. */
static int port_vk_parts;
#define PORT_VK_PART ((size_t)(port_vk_parts ? port_vk_current : 0))
#define PORT_VK_PARTS (port_vk_parts ? PORT_VULKAN_SUBMITS : 1)      /* those the buffers are made with */
/* The byte limit for a part of the corners' buffer, from HALO2_PORT_VULKAN_RING_ROOM.
   An unset or empty setting allows the whole part. A smaller request, including zero,
   gets at least 8,192 bytes for several triangles. A larger request cannot enlarge the part.
   The test uses a small limit to fill a part every few triangles. */
static size_t port_vk_vertex_room;
static unsigned long port_vk_submits_unwaited;    /* presents given without a wait */
static unsigned long port_vk_fence_waits;         /* buffers waited for before recording into them again
                                                     or by submission number (port_vk_wait_number) */
static unsigned long port_vk_window_frames;       /* copies handed on and frames shown directly */
/* The render pass the last draw or clear left open, by the images it draws on
   (both NULL: none), for the next one on the same images. A driver that draws
   on the processor, or tile by tile as a phone's does, loads and stores the
   whole target at a pass's start and end, so a frame has as few as can be. A
   pass is closed (port_vk_close_pass) before any command that cannot be inside
   one: a barrier (but for the one after a clear, port_vk_clears_before_reads),
   a copy, a query's reset, another pass, and the end of the
   commands. The shaders that blend themselves read the target as an input
   attachment in rasterization order, which holds from draw to draw within the
   pass. */
static struct port_vulkan_image *port_vk_open_color, *port_vk_open_depth;
/* the parts of the open pass's images (VK_IMAGE_ASPECT_) that a clear wrote, with no barrier since
   (port_vk_clears_before_reads) */
static VkFlags port_vk_open_cleared;
/* the passes, by what each does with the color image and with the depth
   buffer's when it starts. Those that differ in that alone share their
   framebuffers and pipelines, which are made with the pass that keeps what the
   images hold */
enum { PORT_VK_ABSENT, PORT_VK_KEPT, PORT_VK_CLEARED, PORT_VK_STARTS };
static VkRenderPass port_vk_passes[PORT_VK_STARTS][PORT_VK_STARTS];
/* the pass on a depth buffer's stencil bytes as the color image, with that depth buffer (stencil_bytes.h). It keeps
   what both hold */
static VkRenderPass port_vk_stencil_pass;
/* the depth and stencil buffer: the host format that holds it (0 when the
   host device has none: the depth stays in the device's memory), and
   whether its depth is a float */
static uint32_t port_vk_depth_format;
static int port_vk_depth_float;

/* The game's linear color formats and clear flags. The flags differ from Vulkan's image aspect bits. */
enum { PORT_VK_LINEAR_ARGB8888 = 0x12, PORT_VK_LINEAR_XRGB8888 = 0x1e };
enum { PORT_VK_CLEAR_DEPTH = 1, PORT_VK_CLEAR_STENCIL = 2 };

/* an image over a target's memory (a color target, or the depth and
   stencil buffer), with the buffer its pixels pass through on their way
   to and from the memory */
struct port_vulkan_image
{
	int used;
	int depth;                           /* the depth and stencil buffer */
	int over_w;                          /* Reciprocal depth on the lighter path (port_vk_depth_kind).
	                                        Zero maps to 1 and maximum depth to 0. */
	DWORD clear_depth;                   /* the depth word of the clear that waits */
	int swizzled;                        /* a swizzled color target: the memory holds the pixels in
	                                        bitmap_get_swizzled_offsets's order, the image, the buffer and the kept copy in
	                                        rows of pitch (width * 4) */
	DWORD physical, width, height, pitch;
	VkImage image;
	VkDeviceMemory image_memory;
	VkImageView view;
	/* a depth buffer's image, its depth part alone (the early
	   depth test's input attachment, with port_vk_depth_reads) */
	VkImageView depth_view;
	VkFramebuffer framebuffer;
	VkBuffer staging;
	VkDeviceMemory staging_memory;
	unsigned char *staging_bytes;        /* mapped: a color target's rows as the memory has them (pitch *
	                                        height bytes); a depth buffer's depths (4 bytes each), then its
	                                        stencils (1 byte each), width a row */
	uint32_t layout;
	int parked;                          /* kept for its shape while another target is over its
	                                        memory: it holds nothing, and is filled again when its target
	                                        comes back */
	int image_newer;                     /* the backend drew since the memory last had the pixels */
	int memory_newer;                    /* the game may have written since the image last had them */
	int staging_busy;                    /* an upload used the buffer since the last flush */
	int clear_waits;                     /* it has a clear that the next pass on it starts with
	                                        (clears.h); in the layout of an attachment until then */
	VkClearAttachment clear;
	VkClearRect cleared;
	unsigned char *shadow;               /* the check: the memory as it was when the two were last in step */
	uint64_t used_at;
	/* a color image's framebuffer with the depth buffer's image beside it
	   (the pixel stage's draws with the depth or stencil test), and that
	   image's view when it was made */
	VkFramebuffer both_framebuffer;
	VkImageView both_depth_view;
	/* A stamp from port_vk_change_clock at creation, on a barrier into a writable
	   layout (port_vk_layout) and on a draw into the separate stencil bytes.
	   A copy made on the host device (a shadow map's raw depths, port_vk_depth_color)
	   holds while the stamp it was made at is the image's. */
	unsigned long changes;
	/* a depth buffer's: the image of its stencil bytes (NULL: none made yet), and whether the stencils are there and
	   not in this one (stencil_bytes.h) */
	struct port_vulkan_image *stencils;
	int stencils_apart;
	int stencil_bytes;                   /* it is such an image: a byte a pixel, in no table */
};
static unsigned long port_vk_change_clock;
/* the images of targets: a level has some 8 at a time, and those of targets that
   share memory are kept besides, one a shape (the second level has six shapes
   over one block) */
#define PORT_VULKAN_IMAGES 24
static struct port_vulkan_image port_vulkan_images[PORT_VULKAN_IMAGES];
static uint64_t port_vulkan_clock;

/* the pixel stage's draws, for the notes (pixel_counts.h) */
static unsigned long port_vk_pixel_count[PORT_VULKAN_PIXEL_COUNTS];

/* The fill with one color that clears some channels of a target (channel_clear.h): its two shaders, their layout and a
   pipeline per color write mask, made when first needed. The pixel stage has its own shaders and pipelines (shaders.h,
   draw_rings.h). Then the buffer that the corners of every draw go through (mapped, filled from the start of a part
   when it comes round or after port_vk_flush) */
static VkShaderModule port_vk_vertex_shader, port_vk_fragment_shader;
static VkPipelineLayout port_vk_pipeline_layout;
static VkPipeline port_vk_pipelines[16];
static VkBuffer port_vk_vertex_buffer;
static VkDeviceMemory port_vk_vertex_memory;
static float *port_vk_vertex_floats;
static size_t port_vk_vertex_used;      /* bytes */
static uint32_t port_vk_number_count;  /* corner numbers in use in the current part */
static int port_vk_drawing;             /* 0 not tried yet, 1 ready, -1 failed */
/* an exact triangle is 640 bytes there (in the lighter way 48 to 384 with three corners of its own, less where it
   shares them), so 32 MB hold 52,000 exact triangles:
   most frames, but not the second level's opening
   film, which has 88,000 (corner_pieces.h). The descriptor range is capped at maxStorageBufferRange
   (every card takes 128 MB). 32 MB is 8 million floats, each index exact in a float's
   24 bits. */
#ifdef __APPLE__
/* With 32 MB the first level filled the buffer every few frames, and each time the drawing thread waited for all of the
   host device's work (HALO2_PORT_VULKAN_RING_PARTS=1 drew wrong there). Past the 2^24 floats named above, the shaders'
   one index held in a float stays exact: a triangle's first float is a multiple of 4, turned into an integer before
   anything is added. Each part has this size, even when both buffers share one */
#define PORT_VULKAN_VERTEX_BYTES (256u << 20)
#elif defined(__ANDROID__)
/* Each part is permanently mapped. Turn the ring more often on phones
   instead of asking a shared heap for a single 64 MB buffer. */
#define PORT_VULKAN_VERTEX_BYTES (8u << 20)
#else
#define PORT_VULKAN_VERTEX_BYTES (32u << 20)
#endif
#define PORT_VULKAN_CORNER_FLOATS 8     /* a place (x, y, z, w) and a color */
/* Shared and chip draws write 32-bit numbers after the corner data.
   With short corners a draw can fill the number ring first.
   port_vk_draw_find_room checks both limits. */
#define PORT_VULKAN_NUMBER_BYTES (PORT_VULKAN_VERTEX_BYTES / 4)
