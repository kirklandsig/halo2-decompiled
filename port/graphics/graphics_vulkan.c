/* port/graphics/graphics_vulkan.c: the port's drawing backend on Vulkan,
   its first step. It is off unless HALO2_PORT_GRAPHICS is "vulkan"; the
   headless device stays the default. The host's Vulkan loader is loaded
   when the program runs (as port/sound loads the sound server's library),
   so the port builds on a host with no Vulkan development package: the
   interface the backend uses is declared in vulkan_api.h, written from
   the public Vulkan specification.

   What it does now, with no shaders: for each colour target the device
   works on (graphics_target.c: a linear 32-bit surface, known by where
   its pixels are) it keeps an image of the same size off screen. A clear
   is done on the image, within the viewport rectangle the target layer
   gives. The pixels the game writes into the target's memory itself
   (screen_overlay_draw writes into the back buffer every frame) are copied
   into the image before the backend works on it again and when the frame
   is presented; the image's pixels are copied back into the memory before
   the game reads or writes it (a lock, the pixel finder). The image can
   be read back as it is, for the frame file and the tests.

   The image's format keeps a pixel's four bytes in the frame buffer's
   order (blue, green, red, alpha from the lowest address: the game's
   colour word, see graphics_target.c), so a copy either way is byte for
   byte. HALO2_PORT_VULKAN_DEVICE picks the host device whose name
   contains it (for example llvmpipe, the software one); without it the
   first device that is not a software one is taken, else the first.

   The check: with HALO2_PORT_GRAPHICS_CHECK set (to anything but 0) the
   headless device's memory is kept alongside. A clear is done both ways,
   on the image and in the memory; the image's pixels never come back to
   the memory; what the game writes into the memory is found by comparing
   the memory with a copy kept when the two were last in step, and only
   the rectangle that changed goes to the image. At every presented frame
   the image is read back and compared with the memory byte for byte, and
   the frames that differ are counted and noted. It holds as long as
   everything the backend draws has a twin in memory, which is true of
   this step (the clear).

   Drawing: the triangles the target layer gives (graphics_raster.c makes
   them from an immediate primitive's vertices, after the vertex stage)
   are drawn by one pipeline, whose two shaders are SPIR-V the port writes
   itself (port_spirv_vertex and port_spirv_fragment below): the vertex
   shader passes a corner's place and colour on, the fragment shader the
   colour, unweighted by depth. A corner's window place reaches the device
   unchanged: the viewport is twice a power of two wide and high, centred
   on the window's corner, so the device's scale is that power of two and
   the place is given as a fraction of it (both exact). The colour write
   mask picks one of 16 pipelines, each made when first needed. With the
   check the software rasteriser draws the same triangles into the memory
   and its kept copy, so the frame compares what the two drew.

   When the loader, a device or any call fails, a note says so once and
   the backend turns itself off: the headless device's own paths go on.
   A device that is lost while the program runs is opened again (round 376;
   the section "a lost device" at the end). */

#define _GNU_SOURCE
#include <dlfcn.h>
#include <emmintrin.h>   /* round 368: a triangle's record from the SSE registers */
#include <math.h>
#include <pthread.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "graphics.h"
#include "vulkan_api.h"
#include "../runtime/host_memory.h"
#include "../window/window.h"
/* (round 380: a tree without lane 8's round 354 has no watch over the
   addresses, and the three words here: port_vulkan_room) */
#if __has_include("../window/window_room.c")
#define PORT_VK_ROOM_WATCH 1
#else
enum { PORT_WINDOW_ROOM_FITS, PORT_WINDOW_ROOM_HOLD, PORT_WINDOW_ROOM_LET_GO };
#endif

/* The loader was built for the host's own 32-bit rules: on Linux a 64-bit
   member sits on a 4-byte boundary, on Windows on an 8-byte one (so a
   structure with one there may be padded within and at its end). A build
   of this file that lays structures out another way (the alignment switch
   the game's own code is compiled with, say) would hand the loader
   structures it reads wrongly, so such a build stops here. The sizes are
   counted from the specification's member lists, each for its host's
   rule: PORT_VULKAN_SIZE(type, Linux, Windows, 64-bit ARM). (The 64-bit test program
   under the loader's checking layer has the 64-bit loader's own rule,
   every member at its natural place, which its compiler follows: the
   layer reads each structure there.) */
#if defined(__x86_64__)
#define PORT_VULKAN_SIZE(type, bytes, windows_bytes, arm64_bytes)
#elif defined(__aarch64__)
#define PORT_VULKAN_SIZE(type, bytes, windows_bytes, arm64_bytes) \
	typedef char port_vulkan_size_of_##type[sizeof(type) == (arm64_bytes) ? 1 : -1];
#elif defined(_WIN32) || defined(__arm__)
/* (32-bit ARM puts a 64-bit number on 8 bytes, as Windows does) */
#define PORT_VULKAN_SIZE(type, bytes, windows_bytes, arm64_bytes) \
	typedef char port_vulkan_size_of_##type[sizeof(type) == (windows_bytes) ? 1 : -1];
#else
#define PORT_VULKAN_SIZE(type, bytes, windows_bytes, arm64_bytes) \
	typedef char port_vulkan_size_of_##type[sizeof(type) == (bytes) ? 1 : -1];
#endif
PORT_VULKAN_SIZE(VkMemoryHeap, 12, 16, 16)
PORT_VULKAN_SIZE(VkPhysicalDeviceMemoryProperties, 456, 520, 520)
PORT_VULKAN_SIZE(VkMemoryRequirements, 20, 24, 24)
PORT_VULKAN_SIZE(VkMemoryAllocateInfo, 20, 24, 32)
PORT_VULKAN_SIZE(VkImageCreateInfo, 68, 68, 88)
PORT_VULKAN_SIZE(VkImageViewCreateInfo, 64, 72, 80)
PORT_VULKAN_SIZE(VkBufferCreateInfo, 36, 40, 56)
PORT_VULKAN_SIZE(VkBufferImageCopy, 56, 56, 56)
PORT_VULKAN_SIZE(VkBufferCopy, 24, 24, 24)
PORT_VULKAN_SIZE(VkImageCopy, 68, 68, 68)
PORT_VULKAN_SIZE(VkImageMemoryBarrier, 60, 64, 72)
PORT_VULKAN_SIZE(VkFramebufferCreateInfo, 40, 48, 64)
PORT_VULKAN_SIZE(VkRenderPassBeginInfo, 48, 48, 64)
PORT_VULKAN_SIZE(VkSubmitInfo, 36, 36, 72)
PORT_VULKAN_SIZE(VkShaderModuleCreateInfo, 20, 20, 40)
PORT_VULKAN_SIZE(VkPipelineCacheCreateInfo, 20, 20, 40)
PORT_VULKAN_SIZE(VkPipelineShaderStageCreateInfo, 32, 32, 48)
PORT_VULKAN_SIZE(VkPipelineVertexInputStateCreateInfo, 28, 28, 48)
PORT_VULKAN_SIZE(VkPipelineRasterizationStateCreateInfo, 52, 52, 64)
PORT_VULKAN_SIZE(VkPipelineMultisampleStateCreateInfo, 36, 36, 48)
PORT_VULKAN_SIZE(VkPipelineColorBlendAttachmentState, 32, 32, 32)
PORT_VULKAN_SIZE(VkPipelineColorBlendStateCreateInfo, 44, 44, 56)
PORT_VULKAN_SIZE(VkGraphicsPipelineCreateInfo, 88, 96, 144)
PORT_VULKAN_SIZE(VkPipelineInputAssemblyStateCreateInfo, 20, 20, 32)
PORT_VULKAN_SIZE(VkPipelineViewportStateCreateInfo, 28, 28, 48)
PORT_VULKAN_SIZE(VkPipelineDynamicStateCreateInfo, 20, 20, 32)
PORT_VULKAN_SIZE(VkPipelineLayoutCreateInfo, 28, 28, 48)
PORT_VULKAN_SIZE(VkDescriptorSetLayoutBinding, 20, 20, 24)
PORT_VULKAN_SIZE(VkDescriptorSetLayoutCreateInfo, 20, 20, 32)
PORT_VULKAN_SIZE(VkViewport, 24, 24, 24)
PORT_VULKAN_SIZE(VkSamplerCreateInfo, 72, 72, 80)
PORT_VULKAN_SIZE(VkDescriptorPoolCreateInfo, 24, 24, 40)
PORT_VULKAN_SIZE(VkDescriptorSetAllocateInfo, 24, 24, 40)
PORT_VULKAN_SIZE(VkDescriptorImageInfo, 20, 24, 24)
PORT_VULKAN_SIZE(VkDescriptorBufferInfo, 24, 24, 24)
PORT_VULKAN_SIZE(VkWriteDescriptorSet, 44, 48, 64)
PORT_VULKAN_SIZE(VkPipelineDepthStencilStateCreateInfo, 96, 96, 104)
PORT_VULKAN_SIZE(VkQueryPoolCreateInfo, 24, 24, 32)
PORT_VULKAN_SIZE(port_vk_physical_device_features, 220, 220, 220)
/* round 352: the depth buffer's words made by a compute shader */
PORT_VULKAN_SIZE(VkComputePipelineCreateInfo, 64, 72, 96)
PORT_VULKAN_SIZE(VkPushConstantRange, 12, 12, 12)
PORT_VULKAN_SIZE(VkMemoryBarrier, 16, 16, 24)
#undef PORT_VULKAN_SIZE

/* one pointer per call, filled from the loader by name */
#define PORT_VULKAN_POINTER(name, result, arguments) static result (PORT_VKAPI *name) arguments;
PORT_VULKAN_CALLS(PORT_VULKAN_POINTER)
#undef PORT_VULKAN_POINTER

static pthread_mutex_t port_vulkan_lock = PTHREAD_MUTEX_INITIALIZER;
static int port_vulkan_state;            /* 0 not tried yet, 1 on, -1 off */
static int port_vulkan_check;            /* HALO2_PORT_GRAPHICS_CHECK: the memory kept alongside and compared */
/* round 361: a copy of a size fixed when compiled, made in line where
   the compiler can promise it (a copy the triangle loop makes for every
   triangle, which the compiler would otherwise leave to the C library's
   call above 128 bytes); the same bytes as memcpy's */
#if defined(__has_builtin)
#if __has_builtin(__builtin_memcpy_inline)
#define PORT_VK_COPY_INLINE(to, from, size) __builtin_memcpy_inline((to), (from), (size))
#endif
#endif
#ifndef PORT_VK_COPY_INLINE
#define PORT_VK_COPY_INLINE(to, from, size) memcpy((to), (from), (size))
#endif
/* round 366: zeros the same way (the record's levels' planes where the
   triangle has none) */
#if defined(__has_builtin)
#if __has_builtin(__builtin_memset_inline)
#define PORT_VK_ZERO_INLINE(to, size) __builtin_memset_inline((to), 0, (size))
#endif
#endif
#ifndef PORT_VK_ZERO_INLINE
#define PORT_VK_ZERO_INLINE(to, size) memset((to), 0, (size))
#endif
/* round 366: four floats in one SSE register, for the triangle loop's
   four divisions in one (each lane's quotient is its own division's) */
typedef float port_vk_four __attribute__((vector_size(16)));

static void *port_vulkan_library;
static char port_vulkan_name[256];

static VkInstance port_vk_instance;
/* round 360: HALO2_PORT_VULKAN_FIRST_LANE: unset or 1, the pixel stage's
   shaders read the triangle's flat numbers (its place in the corners'
   buffer among them) from their subgroup's first lane (port_shader_key's
   first_lane), on a host device that shades one triangle's pixels alone
   in a subgroup: llvmpipe, which calls its fragment shader for one
   triangle's block of pixels at a time (on another device a subgroup may
   hold pixels of several triangles, so none there); the instance asks for
   Vulkan 1.1 where the loader has it, and the device must give 1.1 too
   (SPIR-V 1.3's subgroup reads). 0: never, and the instance at 1.0 as
   before. port_vk_first_lane: set when the shaders do (round 361: and
   where the device's subgroup properties have the reads in the fragment
   stage); port_vk_subgroup_size: the subgroup's lanes the device gives
   then (for the notes) */
static int port_vk_first_lane, port_vk_instance_11;
static uint32_t port_vk_subgroup_size;
static VkPhysicalDevice port_vk_physical;
/* the visibility tests' queries: the pool (made when a test first counts),
   the queries recorded so far, and the test (by serial) each counts for.
   Round 372: the pool is a ring. Before, it was only taken from its start
   again once every query in it was read, which a game that is always a
   frame ahead of the host device never comes to: the pool was used up,
   and everything waited for */
#define PORT_VULKAN_QUERIES 256
/* a pixel stage corner's vectors of four floats the vertex shader passes
   on (graphics_shader.c's PORT_CORNER_VECTORS: the place and 23 the
   fragment shader takes; round 354: read from the corners' buffer, no
   vertex inputs) */
#define PORT_VULKAN_CORNER_VECTORS 24
static int port_vk_query_precise;         /* the host device counts exactly */
static int port_vk_query_state;           /* 0 no pool yet, 1 made, -1 refused */
static VkQueryPool port_vk_query_pool;
static uint64_t port_vk_query_used;        /* the queries made: number n (0, 1, ...) is the pool's n % PORT_VULKAN_QUERIES */
static unsigned long port_vk_query_serial[PORT_VULKAN_QUERIES];
/* round 371: each query's submission (port_vk_submitted's number of the
   commands that hold it), and how many of the queries are read already
   (port_vulkan_queries_look reads them as their commands finish) */
static uint64_t port_vk_query_number[PORT_VULKAN_QUERIES];
static uint64_t port_vk_query_done;
/* round 372: the counts themselves, copied by the host device into memory
   the processor reads, at the end of the commands that hold the queries
   (port_vk_queries_copy); the queries whose copy is recorded. Asking the
   host's driver for a finished query's result can wait all the same:
   llvmpipe's call returned only once everything it had been given was
   drawn. NULL: no such buffer, the call is made as before */
static VkBuffer port_vk_query_buffer;
static VkDeviceMemory port_vk_query_memory;
static unsigned char *port_vk_query_bytes;
static uint64_t port_vk_query_copied;
static VkDevice port_vk_device;
static VkQueue port_vk_queue;
static uint32_t port_vk_queue_family;
/* round 352: set when the drawing queue runs compute shaders too (the
   depth buffer made colour bytes on the host device, port_vk_depth_colour) */
static int port_vk_queue_computes;
static VkPhysicalDeviceMemoryProperties port_vk_memory;
static int port_vk_processor;             /* the host device is the processor itself (llvmpipe) */
static int port_vk_divides;               /* and its driver's quotients are the processor's (port_shader_divider) */
static VkCommandPool port_vk_pool;
static VkCommandBuffer port_vk_commands;  /* the buffer being recorded: one of the two below */
static int port_vk_recording;            /* commands recorded and not yet given to the host device */
/* round 350: the present gives the frame's commands to the host device
   without waiting for them (port_vk_submit), and the next frame is
   recorded into the other of two command buffers while the host device
   works on the first. A buffer given so is waited for (its fence) only
   when it is to be recorded into again; everything else that needs the
   host device finished (a copy back to the memory, a read of the image,
   a ring full, a query's result, a resource destroyed) goes through
   port_vk_flush, which waits for every buffer given. So the rings (the
   corners, the uniform slots and descriptor sets, the textures' staging,
   the images' staging) are only taken again from their start after such
   a wait, as before: a buffer still running never has its room written
   over. HALO2_PORT_VULKAN_PRESENT_WAIT=1 has the present wait as before
   round 350. */
#define PORT_VULKAN_SUBMITS 2
static VkCommandBuffer port_vk_command_buffers[PORT_VULKAN_SUBMITS];
static VkFence port_vk_fences[PORT_VULKAN_SUBMITS];
static VkFence port_vk_idle_fence;       /* round 380: of the submission that is waited for at once (port_vk_wait_idle) */
static int port_vk_pending[PORT_VULKAN_SUBMITS];  /* given with its fence and not waited for */
static int port_vk_idle_out;             /* the same of port_vk_idle_fence (port_vk_wait_idle) */
static uint64_t port_vk_numbers[PORT_VULKAN_SUBMITS];      /* the number of each buffer's last submission */
/* round 372: the pixel stage's draws counted as they begin, the count when
   each buffer's last submission was given, and when the last of all was:
   the commands of every draw before that one lie in that submission or an
   earlier one (port_vk_texture_settle) */
/* (in 64 bits: a long is 32 on both hosts, some 28 hours of play, and a
   count that starts again takes a texture in use for the oldest) */
static uint64_t port_vk_draw_now;
static uint64_t port_vk_draws_given[PORT_VULKAN_SUBMITS];
static uint64_t port_vk_draws_given_last;
/* round 377 (lane 8's round 352): in 64 bits too, with the queries' numbers
   above: 32 bits of submissions come round after some 550 days, and a test
   was then read before its commands were done. The tests start the count
   just below 2^32 (PORT_VK_GIVEN_FROM) */
#ifndef PORT_VK_GIVEN_FROM
#define PORT_VK_GIVEN_FROM 0
#endif
static uint64_t port_vk_submitted = PORT_VK_GIVEN_FROM;    /* submissions numbered so far (1, 2, ...) */
static uint64_t port_vk_finished = PORT_VK_GIVEN_FROM;     /* every submission up to this number is finished
                                                     (a queue's fence is signalled after everything
                                                     given before it) */
static int port_vk_current;                       /* the index of port_vk_commands */
static int port_vk_in_flight;                     /* commands given and not waited for */
static int port_vk_present_waits;                 /* HALO2_PORT_VULKAN_PRESENT_WAIT */
/* The rings in parts, one for each command buffer. The corners' buffer, the
   uniform slots with their descriptor sets and the textures' staging each
   have PORT_VULKAN_SUBMITS parts, and what a command buffer's commands read
   lies in that buffer's part alone. A part is taken from its start again
   when its buffer comes round (port_vk_give): what was last recorded there
   the host device has finished by the time the buffer is recorded into
   again (port_vk_begin waits for its fence, and lets the part's descriptor
   sets go then). So a part that is used up in the middle of a frame does
   not need the host device to finish everything: the commands recorded go
   on without a wait and the other buffer, with its own part, takes the next
   ones (port_vk_ring_turn).

   With one part for both, every 52,000 triangles, a frame or two, the game
   stood until the card had drawn all it was given (port_vk_flush), the
   frame at hand included: the longer the busier the picture, so most of
   all in a fight. So a card has the parts. Where the processor draws, both
   share its time, the wait only comes earlier, and side by side the parts
   showed no gain: there one part stays, which touches half the memory.
   HALO2_PORT_VULKAN_RING_PARTS: 1 parts, 0 one for both, on any device */
static int port_vk_parts;
static int port_vk_part_due[PORT_VULKAN_SUBMITS]; /* the part's descriptor sets go before its buffer is
                                                     recorded into again */
#define PORT_VK_PART ((size_t)(port_vk_parts ? port_vk_current : 0))
/* the room of a part of the corners' buffer in bytes: all of it, or less
   with HALO2_PORT_VULKAN_RING_ROOM (the test's way of having a part used
   up every few triangles; never less than a few triangles' room) */
static size_t port_vk_vertex_room;
static int port_vk_carries;                       /* round 351: targets that share memory keep their images
                                                     (the section of that name below): set unless
                                                     HALO2_PORT_VULKAN_IMAGE_COPIES is 0 */
static unsigned long port_vk_submits_unwaited;    /* presents given without a wait */
static unsigned long port_vk_fence_waits;         /* buffers waited for before recording into them again
                                                     (or, for the window, the frame before) */
static unsigned long port_vk_window_frames;       /* frames handed to the window from its copies */
/* round 349: the render pass the last draw left open, for the next draw
   into the same framebuffer through the same pass. The software Vulkan
   device loads and stores a pass's whole target at its start and end,
   and the second level's frames drew one pass a draw (about 630 a frame,
   graphics_time.c's counts); a pass is closed (port_vk_close_pass) before
   any command that cannot be inside one: a barrier, a copy, a query's
   reset, another pass (a clear's), and the end of the commands. The
   shaders that blend themselves read the target as an input attachment in
   rasterization order, which holds from draw to draw within the pass. */
static VkRenderPass port_vk_open_pass;
static VkFramebuffer port_vk_open_framebuffer;
static VkRenderPass port_vk_render_pass;
/* the depth and stencil buffer: the host format that holds it (0 when the
   host device has none: the depth stays in the device's memory), whether
   its depth is a float, and a pass with that one attachment */
static uint32_t port_vk_depth_format;
static int port_vk_depth_float;
static VkRenderPass port_vk_depth_pass;
static VkRenderPass port_vk_both_pass;   /* a colour image and the depth buffer's (the pixel stage's) */

/* an image over a target's memory (a colour target, or the depth and
   stencil buffer), with the buffer its pixels pass through on their way
   to and from the memory */
struct port_vulkan_image
{
	int used;
	int depth;                           /* the depth and stencil buffer */
	int swizzled;                        /* round 348: a swizzled colour target: the memory holds the pixels in
	                                        bitmap_get_swizzled_offsets's order, the image, the buffer and the kept copy in
	                                        rows of pitch (width * 4) */
	DWORD physical, width, height, pitch;
	VkImage image;
	VkDeviceMemory image_memory;
	VkImageView view;
	/* round 355: a depth buffer's image, its depth part alone (the early
	   depth test's input attachment, with port_vk_depth_reads) */
	VkImageView depth_view;
	VkFramebuffer framebuffer;
	VkBuffer staging;
	VkDeviceMemory staging_memory;
	unsigned char *staging_bytes;        /* mapped: a colour target's rows as the memory has them (pitch *
	                                        height bytes); a depth buffer's depths (4 bytes each), then its
	                                        stencils (1 byte each), width a row */
	uint32_t layout;
	int parked;                          /* round 351: kept for its shape while another target is over its
	                                        memory: it holds nothing, and is filled anew when its target
	                                        comes back */
	int image_newer;                     /* the backend drew since the memory last had the pixels */
	int memory_newer;                    /* the game may have written since the image last had them */
	int staging_busy;                    /* a recorded command still reads the buffer */
	unsigned char *shadow;               /* the check: the memory as it was when the two were last in step */
	uint64_t used_at;
	/* a colour image's framebuffer with the depth buffer's image beside it
	   (the pixel stage's draws with the depth or stencil test), and that
	   image's view when it was made */
	VkFramebuffer both_framebuffer;
	VkImageView both_depth_view;
	/* round 353: a stamp taken anew (from port_vk_change_clock) whenever
	   the image may be written: it is moved to any layout but the two that
	   are only read (port_vk_layout), and so at its making. A copy made
	   from the image on the host device (a shadow map's raw depths,
	   port_vk_depth_colour) holds while the stamp it was made at is the
	   image's */
	unsigned long changes;
};
static unsigned long port_vk_change_clock;
/* round 349: 8 are enough: two runs side by side with 8 and 32 found no
   image retired for room on the levels (every one retired for another
   target over its memory), and the same frames a second. Round 351: 24,
   as the images of targets that share memory are now kept, one per
   shape (the second level has six shapes over one block) */
#define PORT_VULKAN_IMAGES 24
static struct port_vulkan_image port_vulkan_images[PORT_VULKAN_IMAGES];
static uint64_t port_vulkan_clock;

/* the pixel stage's draws, for the notes (port_vulkan_pixel_counts, in
   this order) */
enum
{
	PORT_VKP_DRAWN, PORT_VKP_SHADER, PORT_VKP_TEXTURE, PORT_VKP_BORDER, PORT_VKP_DEPTH, PORT_VKP_OTHER,
	PORT_VKP_TEXTURES_MADE, PORT_VKP_UPLOADS, PORT_VKP_SAMPLERS, PORT_VKP_PIPELINES, PORT_VKP_PIPELINES_REFUSED,
	PORT_VKP_NEAR, PORT_VKP_SMALL, PORT_VKP_FAR, PORT_VKP_FRAMES_ONE_STEP, PORT_VKP_DEPTH_ONE_STEP,
	PORT_VKP_TARGET_READS,
	/* with the check: the depths more than a step from the memory's, by
	   what the software path's close-call map holds for the pixel
	   (graphics.h): the alpha test within a step of its reference; else
	   the depth within a step of the near plane's test; else of the far
	   plane; else a depth test between depths a step apart; else the
	   alpha test within four steps; else none of them */
	PORT_VKP_FAR_ALPHA, PORT_VKP_FAR_CLIP, PORT_VKP_FAR_CLIP_FAR, PORT_VKP_FAR_TEST, PORT_VKP_FAR_ALPHA_FOUR,
	PORT_VKP_FAR_OTHER,
	/* and, over the depth buffers checked, how many pixels carried each
	   mark (in the marks' order above) */
	PORT_VKP_MARK_ALPHA, PORT_VKP_MARK_CLIP, PORT_VKP_MARK_CLIP_FAR, PORT_VKP_MARK_TEST, PORT_VKP_MARK_ALPHA_FOUR,
	/* the colour image's pixels one step apart and two to four (of
	   PORT_VKP_NEAR and PORT_VKP_SMALL) where the software path blended
	   the pixel with the target's in the frame (PORT_CLOSE_BLEND) */
	PORT_VKP_NEAR_BLENDED, PORT_VKP_SMALL_BLENDED,
	/* round 346: of the drawn, those drawn in the pass with the depth
	   buffer alone (no colour written: the light passes' casters among
	   them) */
	PORT_VKP_DEPTH_ONLY
};
static unsigned long port_vk_pixel_count[PORT_VULKAN_PIXEL_COUNTS];

/* drawing: the two shaders, the layout, a pipeline per colour write mask
   (made when first needed), and the buffer the corners go through
   (mapped; filled from its start after each time the host device is
   waited for) */
static VkShaderModule port_vk_vertex_shader, port_vk_fragment_shader;
static VkPipelineLayout port_vk_pipeline_layout;
static VkPipeline port_vk_pipelines[16];
static VkBuffer port_vk_vertex_buffer;
static VkDeviceMemory port_vk_vertex_memory;
static float *port_vk_vertex_floats;
static size_t port_vk_vertex_used;      /* bytes */
static int port_vk_drawing;             /* 0 not tried yet, 1 ready, -1 failed */
/* round 349: 32 MB (was 4): a pixel stage corner is 384 bytes, so 4 MB
   held about 3,600 triangles, and the second level's frames (tens of
   thousands of triangles) waited for the host device three or more times
   a frame for the room alone (graphics_time.c's waits asked by the
   recording). The shaders read the corners back as a storage buffer of
   this range (every Vulkan device takes 128 MB), at a float's index (32
   MB is 8 million floats, each index exact in a float's 24 bits) */
#ifdef __APPLE__
/* With 32 MB the first level filled the buffer every few frames, and each time the drawing thread waited for all of the
   host device's work (HALO2_PORT_VULKAN_RING_PARTS=1 drew wrong there). Past the 2^24 floats named above, the shaders'
   one index held in a float stays exact: a triangle's first float is a multiple of 4, turned into an integer before
   anything is added. Each of the PORT_VULKAN_SUBMITS parts has this size */
#define PORT_VULKAN_VERTEX_BYTES (256u << 20)
#elif defined(__ANDROID__)
/* Each part is permanently mapped. Turn the ring more often on phones
   instead of asking a shared heap for a single 64 MB buffer. */
#define PORT_VULKAN_VERTEX_BYTES (8u << 20)
#else
#define PORT_VULKAN_VERTEX_BYTES (32u << 20)
#endif
/* the bytes of a part that draws may use (port_vk_vertex_room) */
static size_t port_vk_vertex_limit(void)
{
	return port_vk_vertex_room && port_vk_vertex_room < PORT_VULKAN_VERTEX_BYTES ? port_vk_vertex_room :
		PORT_VULKAN_VERTEX_BYTES;
}
#define PORT_VULKAN_CORNER_FLOATS 8     /* a place (x, y, z, w) and a colour */

/* ---- failing ---- */

/* round 376: the device was lost and is to be opened again
   (port_vulkan_again); what failed last */
static int port_vk_lost;
static char const *port_vk_why;

/* a call failed: say so once and go back to the headless paths (the
   images stay as they are; nothing reads them again). While the device is
   lost, which was said, only what failed is kept, for port_vulkan_again */
static void port_vk_shapes_no_more(void);
/* (a test's build has a clock of its own that it can move on) */
#if defined(PORT_VK_CLOCK)
int PORT_VK_CLOCK(clockid_t which, struct timespec *out);
#else
#define PORT_VK_CLOCK clock_gettime
#endif
static int port_vk_trying;               /* a start on one card of several: not said yet (round 379) */
static int port_vulkan_fail(char const *what)
{
	port_vk_shapes_no_more();
	if (!port_vk_lost && !port_vk_trying)
#ifdef __ANDROID__
		fprintf(stderr, "graphics: drawing in software: %s\n", what);
#else
		fprintf(stderr, "graphics: Vulkan backend off, the processor draws from here on, which is slow: %s. %s\n", what,
			strstr(what, "HALO2_PORT_VULKAN_DEVICE") ? "Take that setting out, and the game chooses a card" :
			"Install the graphics card's current driver (on Linux its 32-bit part too); check-pc, beside the program, says "
			"what is missing");
#endif
	port_vk_why = what;
	port_vulkan_state = -1;
	return 0;
}

/* round 376: the same for a call that says why it failed: a lost device is
   opened again ("a lost device", below) */
static int port_vk_broke(VkResult result, char const *what);

/* round 374 (lane 1's review): the same where the host device still works
   and only something could not be made (no room for an image, for the
   corners' buffer, for a pipeline): what the images have and the memory
   lacks goes to the memory first, for the software path to go on from.
   Before, a card that filled up lost what was drawn since the last read */
static int port_vk_go_off(char const *what);
static int port_vk_carry_access(DWORD physical, DWORD bytes);

/* ---- starting ---- */

/* the loader's file: the name the Vulkan loader has on each host (on
   Windows the loader's own library, found where the system looks for one) */
#if defined(_WIN32)
#define PORT_VULKAN_LOADER "vulkan-1.dll"
#elif defined(__ANDROID__)
#define PORT_VULKAN_LOADER "libvulkan.so"
#else
#define PORT_VULKAN_LOADER "libvulkan.so.1"
#endif

static int port_vulkan_load(void)
{
	/* (once: a card is asked for on a thread of its own, port_vk_ask_main) */
	static int loaded;
	if (loaded)
		return 1;
	/* (its drivers read their settings when it loads them) */
	if (!port_vulkan_library)
		port_code_folder();
	if (!port_vulkan_library)
		port_vulkan_library = dlopen(PORT_VULKAN_LOADER, RTLD_NOW | RTLD_LOCAL);
	if (!port_vulkan_library)
		return port_vulkan_fail("the host has no Vulkan loader (" PORT_VULKAN_LOADER ")");
#define PORT_VULKAN_LOOKUP(name, result, arguments) \
	name = (result (PORT_VKAPI *) arguments)dlsym(port_vulkan_library, #name); \
	if (!name) \
		return port_vulkan_fail("the Vulkan loader lacks " #name);
	PORT_VULKAN_CALLS(PORT_VULKAN_LOOKUP)
#undef PORT_VULKAN_LOOKUP
	loaded = 1;
	return 1;
}

/* why the backend did not start, where the loader or the driver said so by
   a number: what that number means to a player, and the number. A line "no
   Vulkan instance" alone sent a player with a card to look for a fault of
   the game: the usual reason is the first one, a card whose driver the
   loader cannot use (none installed, one from before Vulkan, or on Linux
   the 64-bit part alone, which a 32-bit program cannot load) */
static char const *port_vk_refused(char const *what, VkResult result)
{
	static char line[320];
	char const *means =
		result == -9 ? "the loader found no driver it can use: the graphics card's driver is missing, too old for "
			"Vulkan, or has no part for 32-bit programs" :
		result == -3 ? "the driver could not start; if it comes again after a restart of the PC, install it anew" :
		result == VK_ERROR_OUT_OF_HOST_MEMORY || result == VK_ERROR_OUT_OF_DEVICE_MEMORY ? "no memory for it; end other programs" :
		result == VK_ERROR_DEVICE_LOST ? "the graphics card was lost" :
		result == -6 ? "a layer that another program adds to every Vulkan program is not there; install that program "
			"again or take it out" :
		result == -7 ? "the driver lacks an extension it named itself" :
		result == -8 ? "the driver lacks a feature it named itself" :
		result == -10 ? "the driver has too many devices open; end other programs that draw" : "the driver refused";
	snprintf(line, sizeof(line), "%s: %s (the loader's result %d)", what, means, (int)result);
	return line;
}

/* a host device, as far as the backend tells one from another (round 379) */
struct port_vk_card
{
	uint32_t vendor, device, type;
	char name[sizeof(port_vulkan_name)];
};
static struct port_vk_card port_vk_card_open;    /* the one that draws, or drew last */
static struct port_vk_card port_vk_card_first;   /* the one the game began with, once it was lost */

/* the same card: its maker's and its own numbers, or its name (a driver
   that was replaced may call its card something else) */
static int port_vk_card_same(struct port_vk_card const *a, struct port_vk_card const *b)
{
	return a->type == b->type && ((a->vendor && a->vendor == b->vendor && a->device == b->device) || !strcmp(a->name, b->name));
}

/* what the log calls it: a software driver is no graphics card */
static char const *port_vk_card_called(struct port_vk_card const *card)
{
	return card->type == VK_PHYSICAL_DEVICE_TYPE_CPU ? "the processor's own graphics driver" : "the graphics card";
}

/* the host device to open, of those an instance has. HALO2_PORT_VULKAN_DEVICE
   names it by a part of its name; without that, at the start (ANY), the first
   card of its own, else the first that shares the processor's memory, else
   the first that is not a software device, else the first (round 374, lane
   1's review: before, the first that is no software device). After a loss
   (round 379, lane 1's finding) FIRST is the card the game began with and no
   other, and OTHER the best of the other cards, never a software device: the
   software path draws meanwhile, and is no slower. PASSED are those that
   could not be used, a bit each (lane 15's reading of round 379: a second
   card was never tried). The place of the one taken, -1 with none and why;
   LEFT, how many graphics cards are to be tried after it */
enum { PORT_VK_TAKE_ANY, PORT_VK_TAKE_OTHER, PORT_VK_TAKE_FIRST };
static int port_vk_choose(VkInstance instance, int take, struct port_vk_card const *first, unsigned passed,
	VkPhysicalDevice *out, struct port_vk_card *card, int *left, char const **why)
{
	VkPhysicalDevice devices[16];
	static struct port_vk_card all[16];      /* (the start's alone: one thread) */
	static int told;
	uint32_t count = 0, i;
	int best = -1, place = -1, others = 0, software = 0;
	char const *wanted = getenv("HALO2_PORT_VULKAN_DEVICE");
	if (wanted && !*wanted)
		wanted = NULL;
	*left = 0;
	*why = "the host has no Vulkan device";
	if (vkEnumeratePhysicalDevices(instance, &count, NULL) != VK_SUCCESS || count == 0)
		return -1;
	if (count > 16)
		count = 16;
	/* a short list is not an error: the first 16 are enough to choose from */
	*why = "the host's Vulkan devices could not be listed";
	if (vkEnumeratePhysicalDevices(instance, &count, devices) < 0 || count == 0)
		return -1;
	for (i = 0; i < count; i++)
	{
		port_vk_physical_device_properties properties;
		struct port_vk_card one;
		int rank;
		memset(&properties, 0, sizeof(properties));
		vkGetPhysicalDeviceProperties(devices[i], &properties);
		properties.deviceName[sizeof(properties.deviceName) - 1] = 0;
		memset(&one, 0, sizeof(one));
		one.vendor = properties.vendorID;
		one.device = properties.deviceID;
		one.type = properties.deviceType;
		snprintf(one.name, sizeof(one.name), "%s", properties.deviceName);
		if (take == PORT_VK_TAKE_ANY)
			all[i] = one;
		if (wanted && !strstr(one.name, wanted))
			continue;
		/* a card of its own before one that shares the processor's memory,
		   before any other; of two alike the first */
		rank = one.type == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 3 : one.type == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 2 :
			one.type == VK_PHYSICAL_DEVICE_TYPE_CPU ? 0 : 1;
		if (take != PORT_VK_TAKE_ANY)
		{
			int const same = port_vk_card_same(&one, first);
			others += !same && rank;
			software += !same && !rank;
			if (take == PORT_VK_TAKE_FIRST ? !same : same || !rank)
				continue;
		}
		if (passed & 1u << i)
			continue;
		*left += rank > 0 && !wanted;
		if (wanted)
			rank = 4;    /* (the first with that name) */
		if (rank > best)
		{
			best = rank;
			place = (int)i;
			*out = devices[i];
			*card = one;
		}
	}
	*why = others ? "only another graphics device is there" : software ? "only the processor's own graphics driver is there" :
		wanted ? "no Vulkan device has the name HALO2_PORT_VULKAN_DEVICE asks for" : "the host has no Vulkan device";
	*left -= best > 0 && *left > 0;
	/* a PC with two cards (a laptop's own and the one in its processor), or
	   a name asked for that no device has: the log says once, at the start,
	   which devices there are, which is taken and what chooses another.
	   Without it the log named the one taken alone, and a name that fitted
	   none left the player to guess the names */
	if (take == PORT_VK_TAKE_ANY && !told && (count > 1 || (wanted && place < 0)))
	{
		char list[1024];
		size_t used = 0;
		told = 1;
		list[0] = 0;
		for (i = 0; i < count && used < sizeof(list) - 1; i++)
			used += (size_t)snprintf(list + used, sizeof(list) - used, "%s%s (%s)", i ? ", " : "", all[i].name,
				all[i].type == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? "a card of its own" :
				all[i].type == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? "a card in the processor" :
				all[i].type == VK_PHYSICAL_DEVICE_TYPE_CPU ? "the processor's own driver, no card" : "of another kind");
		if (place < 0)
			fprintf(stderr, "graphics: %u Vulkan device%s: %s; none has the name HALO2_PORT_VULKAN_DEVICE asks for (%s): "
				"write a part of one of these names there, or take the setting out\n",
				(unsigned)count, count == 1 ? "" : "s", list, wanted);
		else
			fprintf(stderr, "graphics: %u Vulkan devices: %s; taken: %s%s\n", (unsigned)count, list, all[place].name,
				wanted ? ", the first that HALO2_PORT_VULKAN_DEVICE names" :
				" (HALO2_PORT_VULKAN_DEVICE with a part of a name takes another)");
	}
	return place;
}

/* the choice made for the backend, and the device's first queue family that
   draws */
static int port_vk_take;                         /* which: PORT_VK_TAKE_ANY until a card is lost */
static unsigned port_vk_passed;                  /* those that could not be used */
static int port_vk_place, port_vk_left;          /* the one chosen last, and how many graphics cards after it */
static uint32_t port_vk_layers_most, port_vk_side_most;   /* the device's limits (port_vk_texture_create) */
static int port_vk_few_parts;                    /* it passes no more parts between shaders than every device does */
static int port_vulkan_pick(void)
{
	VkQueueFamilyProperties families[16];
	uint32_t i, family_count;
	char const *why;
	port_vk_place = port_vk_choose(port_vk_instance, port_vk_take, &port_vk_card_first, port_vk_passed, &port_vk_physical,
		&port_vk_card_open, &port_vk_left, &why);
	if (port_vk_place < 0)
		return port_vulkan_fail(why);
	memcpy(port_vulkan_name, port_vk_card_open.name, sizeof(port_vulkan_name));
	port_vk_processor = port_vk_card_open.type == VK_PHYSICAL_DEVICE_TYPE_CPU;
	{
		/* round 354: a pixel stage corner is no vertex input (the vertex
		   shader reads its corner from the corners' buffer; before, 24
		   inputs, where the specification promises 16) */
		static port_vk_physical_device_properties properties;
		memset(&properties, 0, sizeof(properties));
		vkGetPhysicalDeviceProperties(port_vk_physical, &properties);
		port_vk_layers_most = properties.rest.limits.maxImageArrayLayers;
		port_vk_side_most = properties.rest.limits.maxImageDimension2D;
		/* the vertex shader passes all but the place on to the
		   fragment shader: 23 vectors of four parts. The specification
		   promises 64 parts (the place counts too): with fewer than the
		   shaders' 96 they pass the triangle's number in the place of its
		   flat rows (graphics_shader.c) */
		port_vk_few_parts = properties.rest.limits.maxVertexOutputComponents < 4 * PORT_VULKAN_CORNER_VECTORS ||
			properties.rest.limits.maxFragmentInputComponents < 4 * PORT_VULKAN_CORNER_VECTORS;
		port_shader_few_parts(port_vk_few_parts);
		/* round 360: the subgroup reads on llvmpipe at Vulkan 1.1 */
		properties.deviceName[sizeof(properties.deviceName) - 1] = 0;
		/* (llvmpipe divides by the processor's own instruction) */
		port_vk_divides = port_vk_processor && strstr(properties.deviceName, "llvmpipe") != NULL;
		port_vk_first_lane = !port_vk_few_parts && port_vk_instance_11 && properties.apiVersion >= VK_API_VERSION_1_1 &&
			strstr(properties.deviceName, "llvmpipe") != NULL;
		/* round 361: and only where the device's subgroups have the reads
		   the shaders use in the fragment stage (the basic operations, and
		   the ballot operations, the first lane's broadcast among them), as
		   Vulkan 1.1 asks before a shader uses them: the subgroups'
		   properties, through the properties' second call, looked up by
		   name (a loader without it: no first lane) */
		if (port_vk_first_lane)
		{
			void (PORT_VKAPI *properties2_of)(VkPhysicalDevice, port_vk_physical_device_properties2 *) =
				(void (PORT_VKAPI *)(VkPhysicalDevice, port_vk_physical_device_properties2 *))dlsym(port_vulkan_library,
					"vkGetPhysicalDeviceProperties2");
			static port_vk_physical_device_properties2 properties2;
			VkPhysicalDeviceSubgroupProperties subgroups;
			VkFlags wanted_operations = VK_SUBGROUP_FEATURE_BASIC_BIT | VK_SUBGROUP_FEATURE_BALLOT_BIT;
			memset(&properties2, 0, sizeof(properties2));
			memset(&subgroups, 0, sizeof(subgroups));
			properties2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
			properties2.pNext = &subgroups;
			subgroups.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_PROPERTIES;
			if (properties2_of)
				properties2_of(port_vk_physical, &properties2);
			port_vk_first_lane = properties2_of && (subgroups.supportedStages & VK_SHADER_STAGE_FRAGMENT_BIT) &&
				(subgroups.supportedOperations & wanted_operations) == wanted_operations;
			port_vk_subgroup_size = subgroups.subgroupSize;
		}
	}
	family_count = 0;
	vkGetPhysicalDeviceQueueFamilyProperties(port_vk_physical, &family_count, NULL);
	if (family_count > 16)
		family_count = 16;
	vkGetPhysicalDeviceQueueFamilyProperties(port_vk_physical, &family_count, families);
	/* one whose queue runs compute shaders too, where there is one (the
	   specification promises one on one device of the host, not on each):
	   without it the depth buffer's words are made through the memory */
	for (port_vk_queue_computes = 1; port_vk_queue_computes >= 0; port_vk_queue_computes--)
		for (i = 0; i < family_count; i++)
			if ((families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && families[i].queueCount &&
				(!port_vk_queue_computes || (families[i].queueFlags & VK_QUEUE_COMPUTE_BIT)))
			{
				port_vk_queue_family = i;
				return 1;
			}
	port_vk_queue_computes = 0;
	return port_vulkan_fail("the Vulkan device has no queue that draws");
}

/* a pass's order with the commands before and after it. Without it the
   host device may start a pass, with the change of layout the pass itself
   makes, while an earlier pass still draws into the same images or the
   barrier before the pass is still at work: a tile of the last draws may be
   missing, or an earlier depth be tested. Everything before that writes the
   attachments comes first (a barrier's change of layout ends at these stages
   too, port_vk_layout), and the pass's writes before whatever follows */
static void port_vk_pass_order(VkRenderPassCreateInfo *info, VkSubpassDependency order[2])
{
	VkFlags stages = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
		VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
	VkFlags writes = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
	VkFlags reads = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
	memset(order, 0, 2 * sizeof(order[0]));
	order[0].srcSubpass = VK_SUBPASS_EXTERNAL;
	order[0].srcStageMask = stages;
	order[0].srcAccessMask = writes;
	order[0].dstStageMask = stages | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
	order[0].dstAccessMask = reads | writes | VK_ACCESS_INPUT_ATTACHMENT_READ_BIT;
	order[1].dstSubpass = VK_SUBPASS_EXTERNAL;
	order[1].srcStageMask = stages;
	order[1].srcAccessMask = writes;
	order[1].dstStageMask = stages;
	order[1].dstAccessMask = reads | writes;
	info->dependencyCount = 2;
	info->pDependencies = order;
}

static void port_vulkan_stop(void);

/* the backend's end. The program calls it before any exit-time function runs:
   the game's exit does (port/link/time_limit.c, port/runtime/windows/start.c),
   and a test's main before it returns (test.h's test_end). No exit-time
   function does it: a driver, a checking layer or an overlay makes a part of
   its data when that is first used, and registers then what destroys it. That
   is later than anything registered here could be, and what is registered
   later runs earlier: the backend would give its device back to a library
   whose data is gone (a crash there now and then, or no end at all). So where
   this was not called the device is left as it is, and the system takes it
   back with the process. It is done once: a driver that hangs is not waited
   for a second time */
void port_vulkan_end(void)
{
	static int begun;
	if (!__atomic_exchange_n(&begun, 1, __ATOMIC_ACQ_REL))
		port_vulkan_stop();
}

static void port_vk_code_open(void);
static void PORT_HOST_CALL port_vk_memory_handed_on(void *address, size_t length, unsigned long protection);

/* set unless HALO2_PORT_VULKAN_HOST_WEIGHING asks for the host device's
   own weighing: the pixel stage's shaders weigh each pixel's colours and
   texture coordinates themselves, as the software rasteriser does, from
   the corners' buffer (also a storage buffer). Since round 343 with core
   SPIR-V alone (the edges in pairs of 32-bit integers, graphics_shader.c),
   so every host device can; round 342's shaders needed the host's 64-bit
   floats */
static int port_vk_weigh;
/* round 352: set when the host device was opened with 64-bit integers in
   shaders (port_shader_key's wide_integers) */
static int port_vk_wide_integers;
/* set when the host device was opened with its rasterization order
   attachment access extension: the colour passes have their colour
   attachment as an input attachment too, read in the order the pixels
   are drawn, and the pixel stage's shaders that blend do the blend
   themselves in the software path's steps (graphics_shader.c); else the
   host device's blend unit does it (HALO2_PORT_VULKAN_HOST_BLEND set asks
   for that) */
static int port_vk_blend_reads;
/* round 355: set when the host device was opened with the same
   extension's depth read in order as well (and port_vk_blend_reads): the
   pass with the colour image has the depth buffer's image as its second
   input attachment, and the pixel stage's shaders that work out their own
   depth test it early (graphics_shader.c's port_depth_test_ids, struct
   port_shader_key's depth_read). HALO2_PORT_VULKAN_DEPTH_READ=0 leaves it
   off */
static int port_vk_depth_reads;

/* whether the host names an extension: the instance's (physical NULL) or
   a device's */
static int port_vk_extension_named(VkPhysicalDevice physical, char const *name)
{
	VkExtensionProperties *list;
	uint32_t count = 0, i;
	int named = 0;
	if ((physical ? vkEnumerateDeviceExtensionProperties(physical, NULL, &count, NULL) :
		vkEnumerateInstanceExtensionProperties(NULL, &count, NULL)) != VK_SUCCESS || !count)
		return 0;
	list = (VkExtensionProperties *)calloc(count, sizeof(*list));
	if (!list)
		return 0;
	if ((physical ? vkEnumerateDeviceExtensionProperties(physical, NULL, &count, list) :
		vkEnumerateInstanceExtensionProperties(NULL, &count, list)) == VK_SUCCESS)
		for (i = 0; i < count && !named; i++)
			named = strcmp(list[i].extensionName, name) == 0;
	free(list);
	return named;
}


static int port_vulkan_start_one(void);
static void port_vk_release(void);
int PORT_WINDOW_CALL port_vulkan_room(int what, unsigned megabytes);

/* the backend on the best card that can be used: one that cannot be opened,
   that passes too few parts to a pixel or has no queue that draws gives its
   place to the next (round 379) */
static int port_vulkan_start(void)
{
	port_vk_passed = 0;
	for (;;)
	{
		int opened;
		port_vk_place = -1;
		port_vk_left = 0;
		port_vk_trying = 1;
		opened = port_vulkan_start_one();
		port_vk_trying = 0;
		if (opened)
			return 1;
		if (port_vk_place < 0 || !port_vk_left)
			return port_vulkan_fail(port_vk_why);
		fprintf(stderr, "graphics: %s cannot be used (%s): the next graphics card is tried\n", port_vulkan_name, port_vk_why);
		port_vk_passed |= 1u << port_vk_place;
		port_vk_release();
	}
}

#ifdef __ANDROID__
#include "../android/host/drawing.h"
#else
#define port_vk_create_image vkCreateImage
#endif

static int port_vulkan_start_one(void)
{
	static float const priority = 1.0f;
	static char const *const instance_extension = "VK_KHR_get_physical_device_properties2";
	static char const *const device_extension = "VK_EXT_rasterization_order_attachment_access";
	VkPhysicalDeviceRasterizationOrderAttachmentAccessFeaturesEXT order_features;
	int properties2;
	port_vk_physical_device_features features;
	VkApplicationInfo application;
	VkInstanceCreateInfo instance_info;
	VkDeviceQueueCreateInfo queue_info;
	VkDeviceCreateInfo device_info;
	VkCommandPoolCreateInfo pool_info;
	VkCommandBufferAllocateInfo allocate_info;
	VkAttachmentDescription attachment;
	VkAttachmentReference reference;
	VkSubpassDescription subpass;
	VkRenderPassCreateInfo pass_info;
	VkSubpassDependency order[2];
	if (!port_vulkan_load())
		return 0;
	memset(&application, 0, sizeof(application));
	application.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
	application.pApplicationName = "halo2-port";
	application.apiVersion = VK_API_VERSION_1_0;
	/* round 360: Vulkan 1.1 where the loader has it, for the subgroup reads
	   (port_vk_first_lane) */
	{
		char const *asked = getenv("HALO2_PORT_VULKAN_FIRST_LANE");
		VkResult (PORT_VKAPI *enumerate)(uint32_t *) =
			(VkResult (PORT_VKAPI *)(uint32_t *))dlsym(port_vulkan_library, "vkEnumerateInstanceVersion");
		uint32_t version = 0;
		port_vk_first_lane = 0;
		port_vk_instance_11 = !(asked && !strcmp(asked, "0")) && enumerate && enumerate(&version) == VK_SUCCESS &&
			version >= VK_API_VERSION_1_1;
		if (port_vk_instance_11)
			application.apiVersion = VK_API_VERSION_1_1;
	}
	memset(&instance_info, 0, sizeof(instance_info));
	instance_info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
	instance_info.pApplicationInfo = &application;
	/* the instance extension the order of the attachment reads needs,
	   where the host names it */
	properties2 = port_vk_extension_named(NULL, instance_extension);
	if (properties2)
	{
		instance_info.enabledExtensionCount = 1;
		instance_info.ppEnabledExtensionNames = &instance_extension;
	}
	{
		VkResult const made = vkCreateInstance(&instance_info, NULL, &port_vk_instance);
		if (made != VK_SUCCESS)
			return port_vulkan_fail(port_vk_refused("no Vulkan instance", made));
	}
	if (!port_vulkan_pick())
		return 0;
#ifdef __ANDROID__
	if (!android_drawing())
		return 0;
#endif
	memset(&queue_info, 0, sizeof(queue_info));
	queue_info.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
	queue_info.queueFamilyIndex = port_vk_queue_family;
	queue_info.queueCount = 1;
	queue_info.pQueuePriorities = &priority;
	memset(&device_info, 0, sizeof(device_info));
	device_info.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
	device_info.queueCreateInfoCount = 1;
	device_info.pQueueCreateInfos = &queue_info;
	/* the occlusion queries' exact count where the host device has it
	   (the visibility tests' pixel count, graphics_visibility.c) */
	memset(&features, 0, sizeof(features));
	vkGetPhysicalDeviceFeatures(port_vk_physical, &features);
#ifdef __ANDROID__
	VkBool32 robust = features.words[PORT_VK_FEATURE_ROBUST_BUFFER_ACCESS];
#endif
	port_vk_query_precise = features.words[PORT_VK_FEATURE_OCCLUSION_QUERY_PRECISE] != 0;
	/* the pixel stage's shaders weigh a pixel's colours and coordinates
	   themselves (graphics_shader.c), with no feature asked of the host */
	port_vk_weigh = !getenv("HALO2_PORT_VULKAN_HOST_WEIGHING");
	/* round 352 (lane 2's request): 64-bit integers in shaders where the
	   host device has them, for the shaders to use (struct
	   port_shader_key's wide_integers); HALO2_PORT_VULKAN_WIDE_INTEGERS=0
	   leaves them off */
	port_vk_wide_integers = features.words[PORT_VK_FEATURE_SHADER_INT64] != 0;
	{
		char const *wide = getenv("HALO2_PORT_VULKAN_WIDE_INTEGERS");
		if (wide && !strcmp(wide, "0"))
			port_vk_wide_integers = 0;
	}
	memset(&features, 0, sizeof(features));
	if (port_vk_query_precise)
		features.words[PORT_VK_FEATURE_OCCLUSION_QUERY_PRECISE] = 1;
	if (port_vk_wide_integers)
		features.words[PORT_VK_FEATURE_SHADER_INT64] = 1;
#ifdef __ANDROID__
	features.words[PORT_VK_FEATURE_ROBUST_BUFFER_ACCESS] = robust;
	device_info.pEnabledFeatures = &features;
#else
	/* no robust buffer access is asked for: every place that hands the
	   host device a buffer's range bounds it first (the ring's, the
	   uniforms', the copies'), so no read can pass a buffer's end */
	if (port_vk_query_precise || port_vk_wide_integers)
		device_info.pEnabledFeatures = &features;
#endif
	/* with the colour attachment read in the order the pixels are drawn
	   where the host device names it (the pixel stage's blend in its
	   shaders); without it when the host refuses */
	port_vk_blend_reads = 0;
	port_vk_depth_reads = 0;
	if (properties2 && !getenv("HALO2_PORT_VULKAN_HOST_BLEND") &&
		port_vk_extension_named(port_vk_physical, device_extension))
	{
		/* round 355: the depth read in order too where the host has it
		   (the early depth test), asked first; without it where the host
		   refuses it or HALO2_PORT_VULKAN_DEPTH_READ is 0 */
		char const *depth_read = getenv("HALO2_PORT_VULKAN_DEPTH_READ");
		int depth = !(depth_read && !strcmp(depth_read, "0"));
#ifdef __ANDROID__
		depth = ordered_attachments(depth);
#endif
		for (; depth >= 0 && !port_vk_blend_reads; depth--)
		{
			memset(&order_features, 0, sizeof(order_features));
			order_features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RASTERIZATION_ORDER_ATTACHMENT_ACCESS_FEATURES_EXT;
			order_features.rasterizationOrderColorAttachmentAccess = 1;
			order_features.rasterizationOrderDepthAttachmentAccess = (VkBool32)depth;
			device_info.pNext = &order_features;
			device_info.enabledExtensionCount = 1;
			device_info.ppEnabledExtensionNames = &device_extension;
			if (vkCreateDevice(port_vk_physical, &device_info, NULL, &port_vk_device) == VK_SUCCESS)
			{
				port_vk_blend_reads = 1;
				port_vk_depth_reads = depth;
			}
		}
		device_info.pNext = NULL;
		device_info.enabledExtensionCount = 0;
		device_info.ppEnabledExtensionNames = NULL;
	}
	if (!port_vk_blend_reads)
	{
		VkResult const opened = vkCreateDevice(port_vk_physical, &device_info, NULL, &port_vk_device);
		if (opened != VK_SUCCESS)
			return port_vulkan_fail(port_vk_refused("the Vulkan device could not be opened", opened));
	}
	vkGetDeviceQueue(port_vk_device, port_vk_queue_family, 0, &port_vk_queue);
	port_vk_code_open();
	vkGetPhysicalDeviceMemoryProperties(port_vk_physical, &port_vk_memory);
	memset(&pool_info, 0, sizeof(pool_info));
	pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
	pool_info.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
	pool_info.queueFamilyIndex = port_vk_queue_family;
	if (vkCreateCommandPool(port_vk_device, &pool_info, NULL, &port_vk_pool) != VK_SUCCESS)
		return port_vulkan_fail("no command pool");
	memset(&allocate_info, 0, sizeof(allocate_info));
	allocate_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
	allocate_info.commandPool = port_vk_pool;
	allocate_info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
	allocate_info.commandBufferCount = PORT_VULKAN_SUBMITS;
	if (vkAllocateCommandBuffers(port_vk_device, &allocate_info, port_vk_command_buffers) != VK_SUCCESS)
		return port_vulkan_fail("no command buffer");
	port_vk_current = 0;
	port_vk_commands = port_vk_command_buffers[0];
	/* round 350: a fence for each, for the present's submission */
	{
		VkFenceCreateInfo fence_info;
		int k;
		char const *wait = getenv("HALO2_PORT_VULKAN_PRESENT_WAIT");
		port_vk_present_waits = wait && *wait && strcmp(wait, "0") != 0;
		memset(&fence_info, 0, sizeof(fence_info));
		fence_info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
		for (k = 0; k < PORT_VULKAN_SUBMITS; k++)
			if (vkCreateFence(port_vk_device, &fence_info, NULL, &port_vk_fences[k]) != VK_SUCCESS)
				return port_vulkan_fail("no fence");
		if (vkCreateFence(port_vk_device, &fence_info, NULL, &port_vk_idle_fence) != VK_SUCCESS)
			return port_vulkan_fail("no fence");
	}
	/* one colour attachment that keeps what the image holds: the clear is
	   a command inside the pass, over the rectangle asked for */
	memset(&attachment, 0, sizeof(attachment));
	attachment.format = VK_FORMAT_B8G8R8A8_UNORM;
	attachment.samples = VK_SAMPLE_COUNT_1_BIT;
	attachment.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
	attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
	attachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
	attachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
	attachment.initialLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
	attachment.finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
	reference.attachment = 0;
	reference.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
	memset(&subpass, 0, sizeof(subpass));
	subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
	subpass.colorAttachmentCount = 1;
	subpass.pColorAttachments = &reference;
	/* with port_vk_blend_reads the colour attachment is the input
	   attachment too (the general layout, which both uses need), read in
	   the order the pixels are drawn */
	if (port_vk_blend_reads)
	{
		reference.layout = VK_IMAGE_LAYOUT_GENERAL;
		subpass.flags = VK_SUBPASS_DESCRIPTION_RASTERIZATION_ORDER_ATTACHMENT_COLOR_ACCESS_BIT_EXT;
		subpass.inputAttachmentCount = 1;
		subpass.pInputAttachments = &reference;
	}
	memset(&pass_info, 0, sizeof(pass_info));
	pass_info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
	pass_info.attachmentCount = 1;
	pass_info.pAttachments = &attachment;
	pass_info.subpassCount = 1;
	pass_info.pSubpasses = &subpass;
	port_vk_pass_order(&pass_info, order);
	if (vkCreateRenderPass(port_vk_device, &pass_info, NULL, &port_vk_render_pass) != VK_SUCCESS)
		return port_vulkan_fail("no render pass");
	/* the depth and stencil buffer: a 24-bit depth and an 8-bit stencil
	   as the device's word has them, or else a floating-point depth (the
	   word's 24-bit depth as a fraction), in a pass of its own that keeps
	   both parts; with neither the depth buffer stays in memory */
	{
		VkFormatProperties properties;
		/* HALO2_PORT_VULKAN_DEPTH_FLOAT=1: the floating-point depth where
		   the card has both, so that a card with the 24-bit one (and the
		   tests on the software driver) can draw as a card without it
		   does */
		char const *asked = getenv("HALO2_PORT_VULKAN_DEPTH_FLOAT");
		int turn;
		for (turn = asked && asked[0] == '1' && !asked[1] ? 1 : 0; !port_vk_depth_format && turn < 3; turn++)
		{
			uint32_t const format = turn == 1 ? VK_FORMAT_D32_SFLOAT_S8_UINT : VK_FORMAT_D24_UNORM_S8_UINT;
			memset(&properties, 0, sizeof(properties));
			vkGetPhysicalDeviceFormatProperties(port_vk_physical, format, &properties);
#ifdef __ANDROID__
			if (!image_fits(format, PORT_DEPTH_USAGE, 2048, 2048, 1, 1))
				continue;
			if (!image_fits(format, PORT_DEPTH_USAGE | VK_IMAGE_USAGE_INPUT_ATTACHMENT_BIT, 2048, 2048, 1, 1))
				port_vk_depth_reads = 0;
#endif
			if (properties.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT)
			{
				port_vk_depth_format = format;
				port_vk_depth_float = turn == 1;
			}
		}
		port_shader_depth_float(port_vk_depth_float);
		port_shader_divider(port_vk_divides);
	}
	if (port_vk_depth_format)
	{
		attachment.format = port_vk_depth_format;
		attachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
		attachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_STORE;
		attachment.initialLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
		attachment.finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
		reference.layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
		subpass.flags = 0;
		subpass.inputAttachmentCount = 0;
		subpass.pInputAttachments = NULL;
		subpass.colorAttachmentCount = 0;
		subpass.pColorAttachments = NULL;
		subpass.pDepthStencilAttachment = &reference;
		if (vkCreateRenderPass(port_vk_device, &pass_info, NULL, &port_vk_depth_pass) != VK_SUCCESS)
			return port_vulkan_fail("no render pass for the depth buffer");
	}
#ifdef PORT_VK_ROOM_WATCH
	/* round 380: the window's watch asks the driver (port_vulkan_room), and
	   has it hold a piece back at once where it already watches */
	port_window_room_driver(port_vk_processor ? port_vulkan_room : NULL);
#endif
	return 1;
}

int port_vulkan_on(void)
{
	int state = port_vulkan_state;
	if (state)
		return state > 0;
	pthread_mutex_lock(&port_vulkan_lock);
	if (!port_vulkan_state)
	{
		char const *wanted = getenv("HALO2_PORT_GRAPHICS");
#ifdef __ANDROID__
		if (!wanted)
			wanted = "vulkan";
#endif
		char const *check = getenv("HALO2_PORT_GRAPHICS_CHECK");
		/* lane 2's round 250: the device hears when the game hands memory
		   on whether the backend is on or not: the software path's queued
		   draws on that memory are drawn first (port_vk_memory_handed_on) */
		port_host_physical_protect_call(port_vk_memory_handed_on);
		if (!wanted || strcmp(wanted, "vulkan") != 0)
			port_vulkan_state = -1;
		else if (port_vulkan_start())
		{
			char const *copies = getenv("HALO2_PORT_VULKAN_IMAGE_COPIES");
			port_vulkan_check = check && *check && strcmp(check, "0") != 0;
			/* round 351: targets that share memory keep their images */
			port_vk_carries = !(copies && strcmp(copies, "0") == 0);
			{
				char const *parts = getenv("HALO2_PORT_VULKAN_RING_PARTS");
				port_vk_parts = parts && *parts ? strcmp(parts, "0") != 0 : !port_vk_processor;
				parts = getenv("HALO2_PORT_VULKAN_RING_ROOM");
				if (parts && *parts)
				{
					unsigned long room = strtoul(parts, NULL, 0);
					port_vk_vertex_room = room < 8192 ? 8192 : room;
				}
			}
			/* the check keeps the software path's close calls (graphics.h) */
			if (port_vulkan_check && !port_close_map)
				port_close_map = calloc(PORT_CLOSE_SIDE, PORT_CLOSE_SIDE);
			port_vulkan_state = 1;
			/* the backend keeps images of the game's memory: it hears
			   when the game hands memory on (port_vulkan_handed_on) */
			port_host_physical_protect_call(port_vk_memory_handed_on);
			fprintf(stderr, "graphics: Vulkan backend on (%s), depth buffer: %s%s\n", port_vulkan_name,
				port_vulkan_depth_format_name(),
				port_vulkan_check ? ", every frame checked against the device's memory" : "");
		}
		else
			port_vulkan_state = -1;
	}
	state = port_vulkan_state;
	pthread_mutex_unlock(&port_vulkan_lock);
	return state > 0;
}

int port_vulkan_weighs(void)
{
	return port_vulkan_on() && port_vk_weigh;
}

/* round 360: 1 where the pixel stage's shaders read the triangle's flat
   numbers from their subgroup's first lane (port_vk_first_lane) */
int port_vulkan_first_lane(void)
{
	return port_vulkan_on() && port_vk_first_lane;
}

/* round 361: the lanes of the device's subgroup where the shaders read
   the first lane (port_vk_subgroup_size), else 0 */
unsigned long port_vulkan_subgroup_lanes(void)
{
	return port_vulkan_on() && port_vk_first_lane ? (unsigned long)port_vk_subgroup_size : 0;
}

int port_vulkan_checking(void)
{
	return port_vulkan_on() && port_vulkan_check;
}

char const *port_vulkan_device_name(void)
{
	return port_vulkan_name;
}

/* ---- targets that share memory (round 351) ----

   The game draws on several targets that lie over the same memory, one
   after another: on the second level two 160 x 120 targets and two 128 x
   128 targets of one block the texture cache lent, each pair drawn on
   every frame, and a light's 512 x 512 depth target over the same block.
   Before round 351 an image left the table when another target came over
   its memory: its pixels were copied back to the memory (a wait for the
   host device), it was destroyed (another wait), and the next target's
   image was made and filled from the memory; four times a frame there.

   Now an image stays, one per shape: it is parked (it holds nothing)
   while another target is over its memory, and is filled anew when its
   own target comes back. What it drew goes on to the next target on the
   host device, without a wait, through the carry buffer: a buffer of the
   backend's that stands for the console's 64 MB of memory, byte for byte
   at the same offsets. A parked image's pixels are copied into it where
   the memory has them (port_vk_image_park), and those bytes are noted as
   carried: the buffer has them, the memory does not yet. An image filled
   over carried bytes takes them from the buffer, and the rest of its
   bytes from the memory through the buffer (port_vk_upload_carried), so
   it holds what the memory would hold, whatever the two shapes are. Only
   32-bit colour targets in rows with no bytes between them are carried;
   any other image (the depth buffers, a swizzled target) is copied back
   to the memory as before, and when one is filled over carried bytes
   those come to the memory first (a wait).

   The carried bytes come to the memory (port_vk_carry_settle, a wait)
   before the game reads or writes them there: a lock, the surface found
   within a texture, a draw or clear the software path takes, a texture
   read from that memory. They are dropped when the memory is handed on
   (port_vulkan_handed_on) or an image over them is copied back (its
   pixels are newer). A target whose first use is a clear of all of it
   is not filled at all. HALO2_PORT_VULKAN_IMAGE_COPIES=0 keeps the way
   before round 351. The check (HALO2_PORT_GRAPHICS_CHECK) carries
   nothing: its images are never ahead of the memory. */
#define PORT_VULKAN_CARRY_BYTES 0x4000000u
#define PORT_VULKAN_CARRY_REACH 0x400000u   /* how far from an address a surface of unknown size is taken to reach */
struct port_vk_range
{
	DWORD start, end;
};
#define PORT_VULKAN_RANGES 64
struct port_vk_ranges
{
	int count;
	struct port_vk_range at[PORT_VULKAN_RANGES];
};
static int port_vk_carry_state;           /* 0 not tried yet, 1 made, -1 none */
static VkBuffer port_vk_carry;
static VkDeviceMemory port_vk_carry_memory;
static unsigned char *port_vk_carry_bytes;
static struct port_vk_ranges port_vk_carried;     /* the bytes the buffer has and the memory lacks */
static struct port_vk_ranges port_vk_carry_busy;  /* the buffer's bytes that commands recorded and not yet
                                                     finished read or write */
static int port_vk_carry_all_busy;                /* more of them than the table holds */
/* for the notes (port_vulkan_carry_counts, in this order): images parked
   with their pixels carried, images filled over carried bytes, times
   carried bytes came to the memory (each a wait), parked images taken up
   again, targets not filled because their first use cleared all of them,
   copies of a target made for a draw into it that reads it as a texture
   (port_vk_target_snapshot), times a ring's part was used up and the
   commands went on without a wait (port_vk_ring_turn) */
enum
{
	PORT_CARRY_PARKED, PORT_CARRY_FILLED, PORT_CARRY_SETTLED, PORT_CARRY_REUSED, PORT_CARRY_CLEARED,
	PORT_CARRY_SNAPSHOTS, PORT_CARRY_TURNS, PORT_CARRY_COUNTS
};
static unsigned long port_vk_carry_count[PORT_CARRY_COUNTS];

/* whether any byte of start to end is in the set */
static int port_vk_ranges_touch(struct port_vk_ranges const *set, DWORD start, DWORD end)
{
	int i;
	for (i = 0; i < set->count; i++)
		if (set->at[i].start < end && start < set->at[i].end)
			return 1;
	return 0;
}

/* start to end joins the set, merged with the ranges it overlaps or
   touches; 0 (the set unchanged) when the table is full */
static int port_vk_ranges_add(struct port_vk_ranges *set, DWORD start, DWORD end)
{
	int i, merges = 0;
	if (start >= end)
		return 1;
	for (i = 0; i < set->count; i++)
		if (set->at[i].start <= end && start <= set->at[i].end)
			merges++;
	if (!merges && set->count >= PORT_VULKAN_RANGES)
		return 0;
	for (i = 0; i < set->count;)
	{
		if (set->at[i].start <= end && start <= set->at[i].end)
		{
			if (set->at[i].start < start)
				start = set->at[i].start;
			if (set->at[i].end > end)
				end = set->at[i].end;
			set->at[i] = set->at[--set->count];
		}
		else
			i++;
	}
	set->at[set->count].start = start;
	set->at[set->count].end = end;
	set->count++;
	return 1;
}

/* start to end leaves the set; a range it cuts in two needs room for one
   more (the callers keep the count below the table's size) */
static void port_vk_ranges_remove(struct port_vk_ranges *set, DWORD start, DWORD end)
{
	int i;
	for (i = 0; i < set->count;)
	{
		struct port_vk_range r = set->at[i];
		if (r.end <= start || end <= r.start)
			i++;
		else if (r.start >= start && r.end <= end)
			set->at[i] = set->at[--set->count];
		else if (r.start < start && end < r.end)
		{
			set->at[i].end = start;
			if (set->count < PORT_VULKAN_RANGES)
			{
				set->at[set->count].start = end;
				set->at[set->count].end = r.end;
				set->count++;
			}
			i++;
		}
		else
		{
			if (r.start < start)
				set->at[i].end = start;
			else
				set->at[i].start = end;
			i++;
		}
	}
}

/* the buffer's bytes start to end are read or written by a command just
   recorded */
static void port_vk_carry_busy_add(DWORD start, DWORD end)
{
	if (!port_vk_ranges_add(&port_vk_carry_busy, start, end))
		port_vk_carry_all_busy = 1;
}

/* ---- commands ---- */

static void port_vk_pixel_part_free(int part);
static void port_vk_pixel_part_turned(void);

/* round 365: the pixel stage's state last recorded into the command buffer
   being recorded: its pipeline, its viewport and scissor, its blend colour
   and its stencil's masks and reference. The host device (llvmpipe) keeps
   each recorded command as an entry of memory of its own (taken from the
   C library's allocator on the recording thread, given back when the
   buffer is begun again), about a dozen at every draw; a draw now records
   only the commands that change what the buffer already holds. State set
   in a command buffer stays until it is set again (render passes
   included), and every pipeline here takes the viewport and the scissor
   as set per draw, so those two stay across pipelines; the blend colour
   and the stencil's are set again after every pipeline bound (some of the
   pipelines take them as fixed, which leaves them unset for the next).
   Forgotten when a command buffer is begun and wherever another command
   binds a pipeline or sets the viewport (port_vk_state_forget).
   HALO2_PORT_VULKAN_STATE_KEPT: unset or 1 so; 0 every command at every
   draw, as before. -1 not read yet */
static int port_vk_state_kept = -1;
static struct
{
	int pipeline_set, view_set, blend_set;
	VkPipeline pipeline;
	VkRect2D scissor;
	float blend[4];
	uint32_t stencil[3];
} port_vk_kept_state;
/* for the notes: state commands recorded, left out as already recorded */
static unsigned long long port_vk_state_counts[2];

static void port_vk_state_forget(void)
{
	port_vk_kept_state.pipeline_set = 0;
	port_vk_kept_state.view_set = 0;
	port_vk_kept_state.blend_set = 0;
}

static int port_vk_state_kept_asked(void)
{
	if (port_vk_state_kept < 0)
	{
		char const *v = getenv("HALO2_PORT_VULKAN_STATE_KEPT");
		port_vk_state_kept = !(v && v[0] == '0' && !v[1]);
	}
	return port_vk_state_kept;
}

void port_vulkan_state_counts(unsigned long long counts[2])
{
	counts[0] = port_vk_state_counts[0];
	counts[1] = port_vk_state_counts[1];
}

/* round 375: the waits for the host device, which hold the game's vertical
   blanks back when they are long (port_stop_begin, graphics_device.c).

   Round 380 (lane 15's reading): none of them is without an end. A driver
   that finds its card stuck says that the device is lost, and the backend
   opens it again; one that finds nothing let the game stand for good, the
   window with it. So every wait is one for fences, in pieces of a tenth of
   a second, and one that has gone on for HALO2_PORT_VULKAN_WAIT seconds (20
   on a card, 120 where the processor draws; 0: no limit) ends with
   VK_TIMEOUT: the device hangs (port_vk_broke). A piece that took longer
   counts as two at most: a PC that slept or a program that was stopped is no
   device that does not answer. (A call that itself never comes back out of
   the driver cannot be ended from here) */
#define PORT_VK_WAIT_PIECE 100000000u    /* nanoseconds */
static int port_vk_hung;                 /* 1: the device hangs; 2: a thread of the port hangs in its driver too */
static uint64_t port_vk_nanoseconds(void);
static long port_vk_patience(void)
{
	char const *v = getenv("HALO2_PORT_VULKAN_WAIT");
	return v && *v >= '0' && *v <= '9' ? (long)atoi(v) : port_vk_processor ? 120 : 20;
}

static VkResult port_vk_wait_fences(uint32_t count, VkFence const *fences)
{
	VkResult result;
	uint64_t at, limit = 0, waited = 0;
	if (port_vk_hung)
		return VK_TIMEOUT;
	port_stop_begin();
	at = port_vk_nanoseconds();
	while ((result = vkWaitForFences(port_vk_device, count, fences, 1, PORT_VK_WAIT_PIECE)) == VK_TIMEOUT)
	{
		uint64_t const now = port_vk_nanoseconds(), piece = now - at;
		waited += piece < 2 * PORT_VK_WAIT_PIECE ? piece : 2 * PORT_VK_WAIT_PIECE;
		at = now;
		if (!limit)
			limit = (uint64_t)port_vk_patience() * 1000000000u;
		if (limit && waited >= limit)
			break;
		/* the window takes its waiting events meanwhile: a host device
		   that compiles its programs or draws with the processor can keep
		   one wait for many seconds (port/window/window.h) */
		port_target_window_answer();
	}
	port_stop_end();
	return result;
}

static VkResult port_vk_wait_fence(int at)
{
	return port_vk_wait_fences(1, &port_vk_fences[at]);
}

/* everything the host device was given, and with it these commands (NULL:
   none more); *what is what failed */
static VkResult port_vk_wait_idle(VkCommandBuffer const *commands, char const **what)
{
	VkFence fences[PORT_VULKAN_SUBMITS + 1];
	VkSubmitInfo submit;
	VkResult result;
	uint32_t count = 0;
	int k;
	if (port_vk_hung || !port_vk_idle_fence)
		return port_vk_hung ? VK_TIMEOUT : VK_SUCCESS;
	*what = "a fence could not be reset";
	result = vkResetFences(port_vk_device, 1, &port_vk_idle_fence);
	if (result != VK_SUCCESS)
		return result;
	memset(&submit, 0, sizeof(submit));
	submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
	submit.commandBufferCount = 1;
	submit.pCommandBuffers = commands;
	*what = "the host device did not take the commands";
	result = vkQueueSubmit(port_vk_queue, commands ? 1 : 0, commands ? &submit : NULL, port_vk_idle_fence);
	if (result != VK_SUCCESS)
		return result;
	if (commands)
		port_vk_submitted++;
	*what = "the host device did not finish the commands";
	port_vk_idle_out = 1;
	fences[count++] = port_vk_idle_fence;
	for (k = 0; k < PORT_VULKAN_SUBMITS; k++)
		if (port_vk_pending[k])
			fences[count++] = port_vk_fences[k];
	result = port_vk_wait_fences(count, fences);
	port_vk_idle_out = result != VK_SUCCESS;
	return result;
}

/* A device that hangs is not touched again. Its driver may still work on
   what it was given, and a call that lets go of something waits for that, or
   takes it from under it: so from the moment it is known the calls that let
   go do nothing, and port_vk_release only forgets. What the device had is
   lost to the program, once in its run at most */
static void PORT_VKAPI port_vk_leave_one(VkDevice device, uint64_t handle, void const *with)
{
	(void)device;
	(void)handle;
	(void)with;
}
#define PORT_VK_LET_GO_CALLS(X) \
	X(vkDestroyCommandPool) X(vkDestroyImageView) X(vkDestroyImage) X(vkFreeMemory) X(vkDestroyFramebuffer) X(vkDestroyBuffer) \
	X(vkDestroyPipeline) X(vkDestroyPipelineLayout) X(vkDestroyShaderModule) X(vkDestroySampler) X(vkDestroyDescriptorPool) \
	X(vkDestroyDescriptorSetLayout) X(vkDestroyQueryPool) X(vkDestroyRenderPass) X(vkDestroyFence) \
	X(vkDestroyPipelineCache)
static void port_vk_leave_all(int leave)
{
#define X(name) \
	{ \
		static void *kept; \
		if (leave && !kept) \
		{ \
			memcpy(&kept, &name, sizeof(kept)); \
			name = port_vk_leave_one; \
		} \
		else if (!leave && kept) \
		{ \
			memcpy(&name, &kept, sizeof(kept)); \
			kept = NULL; \
		} \
	}
	PORT_VK_LET_GO_CALLS(X)
#undef X
}

/* the device open now hangs. What it still had to do is remembered where its
   driver draws on this PC's processor: such a one is only slow, and comes to
   the end of it (port_vulkan_stop) */
static struct
{
	VkDevice device;
	VkFence fences[PORT_VULKAN_SUBMITS + 1];
	uint32_t count;
} port_vk_left_at_work;
static void port_vk_leave_hung(void)
{
	int k;
	port_vk_hung = 1;
	port_vk_leave_all(1);
	port_vk_left_at_work.device = port_vk_device;
	port_vk_left_at_work.count = 0;
	for (k = 0; port_vk_processor && k < PORT_VULKAN_SUBMITS; k++)
		if (port_vk_pending[k])
			port_vk_left_at_work.fences[port_vk_left_at_work.count++] = port_vk_fences[k];
	if (port_vk_processor && port_vk_idle_out)
		port_vk_left_at_work.fences[port_vk_left_at_work.count++] = port_vk_idle_fence;
	port_vk_idle_out = 0;
}

static int port_vk_begin(void)
{
	VkCommandBufferBeginInfo info;
	VkResult begun;
	if (port_vk_recording)
		return 1;
	/* round 350: the buffer may still be running from a present two
	   submissions back: it is waited for before it is recorded again */
	if (port_vk_pending[port_vk_current])
	{
		VkResult waited;
		port_slow_waits_for("it was still drawing the pictures before");
		port_time_enter(PORT_TIME_WAIT);
		waited = port_vk_wait_fence(port_vk_current);
		port_time_leave();
		if (waited != VK_SUCCESS)
			return port_vk_broke(waited, "the host device did not finish a frame's commands");
		port_vk_pending[port_vk_current] = 0;
		if (port_vk_finished < port_vk_numbers[port_vk_current])
			port_vk_finished = port_vk_numbers[port_vk_current];
		port_vk_fence_waits++;
	}
	/* round 351: the buffer's part of the rings is free now: its
	   descriptor sets go */
	if (port_vk_part_due[port_vk_current])
	{
		port_vk_part_due[port_vk_current] = 0;
		port_vk_pixel_part_free(port_vk_current);
	}
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
	info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
	begun = vkBeginCommandBuffer(port_vk_commands, &info);
	if (begun != VK_SUCCESS)
		return port_vk_broke(begun, "a command buffer could not be begun");
	port_vk_state_forget();
	port_vk_recording = 1;
	return 1;
}

/* round 371: draws next to each other with the same state, made as one

   The host device does the same work at the start of every draw command
   (its state taken in, its constants and textures looked up, the draw
   handed to its drawing threads), however few triangles the draw has, and
   the game gives many small ones in a row that differ in their vertices
   alone. The vertices went through the vertex stage here already, so on
   the host two such draws are one longer list of triangles: a draw
   command of the pixel stage is held back until the next command, and
   where that is a draw in the same pass with the same pipeline, scissor,
   blend colour, stencil numbers, constants and textures, whose corners
   lie in the buffer right after the last one's, its triangles are added
   to the held command. The triangles are drawn in the same order, and a
   blend that reads the pixel under it reads in that order within a draw
   as between two, so no pixel changes. A draw a visibility test counts
   keeps its own command (its query is around it).

   The held command is given (port_vk_held_give) before every other
   command: each that is not a draw closes the open pass first
   (port_vk_close_pass), and the two places that draw give it themselves.
   HALO2_PORT_VULKAN_MERGE: unset or 1, so; 0, every draw its own, as
   before. It needs HALO2_PORT_VULKAN_STATE_KEPT on (the state last
   recorded is what a draw is compared with). -1 not read yet */
static int port_vk_merge_mode = -1;
static struct
{
	uint32_t first, count;                    /* the held command's corners; count 0: none held */
	VkImageView views[PORT_TEXTURE_STAGES];   /* its textures (VK_NULL_HANDLE: none on the stage) */
	VkSampler samplers[PORT_TEXTURE_STAGES];
} port_vk_held;
/* draw commands of the pixel stage given, draws added to the one before,
   and their triangles */
static unsigned long long port_vk_merge_counts[3];

static int port_vk_merge_on(void)
{
	if (port_vk_merge_mode < 0)
	{
		char const *v = getenv("HALO2_PORT_VULKAN_MERGE");
		port_vk_merge_mode = !(v && v[0] == '0' && !v[1]);
	}
	return port_vk_merge_mode;
}

/* for the test (merge_test.cpp) */
int port_vulkan_merge_choose(int mode)
{
	int const before = port_vk_merge_on();
	port_vk_merge_mode = mode != 0;
	return before;
}

void port_vulkan_merge_counts(unsigned long long counts[3])
{
	int i;
	for (i = 0; i < 3; i++)
		counts[i] = port_vk_merge_counts[i];
}

/* round 354: no vertex buffer; the vertex shader reads the corners'
   buffer at its vertex's number */
static void port_vk_held_give(void)
{
	if (!port_vk_held.count)
		return;
	vkCmdDraw(port_vk_commands, port_vk_held.count, 1, port_vk_held.first, 0);
	port_vk_held.count = 0;
	port_vk_merge_counts[0]++;
}

/* ends the render pass a draw left open, if any */
static void port_vk_close_pass(void)
{
	if (port_vk_open_framebuffer == VK_NULL_HANDLE)
		return;
	port_vk_held_give();
	vkCmdEndRenderPass(port_vk_commands);
	port_vk_open_framebuffer = VK_NULL_HANDLE;
	port_vk_open_pass = VK_NULL_HANDLE;
}

/* a draw's pass: the one left open when it is the same pass on the same
   framebuffer, else that one closed and this one begun */
static void port_vk_draw_pass(VkRenderPassBeginInfo const *pass)
{
	if (port_vk_open_framebuffer == pass->framebuffer && port_vk_open_pass == pass->renderPass)
		return;
	port_vk_close_pass();
	port_time_pass((uint64_t)pass->framebuffer);
	vkCmdBeginRenderPass(port_vk_commands, pass, VK_SUBPASS_CONTENTS_INLINE);
	port_vk_open_pass = pass->renderPass;
	port_vk_open_framebuffer = pass->framebuffer;
}

/* after the host device finished every command given: the pixel stage's
   per-draw room (uniform slots, descriptor sets, the textures' staging
   ring) is free again */
static void port_vk_pixel_flushed(void);

/* ---- the visibility tests' queries ----

   While a visibility test counts (graphics_visibility.c), each pass a
   draw records holds one occlusion query around its draw command, reset
   just before the pass; the query's result is the pixels of that part of
   the draw that passed the depth and stencil tests (and were not
   discarded by the shader's alpha test). The results are read when the
   host device has finished the commands (port_vk_flush), and go to the
   test the query counted for. */

/* round 372: a wait for everything the host device was given
   (port_vk_flush) keeps the game from making its next frame while the host
   device draws the last ones, so the notes count these waits by what
   asked, with their time: the present (HALO2_PORT_VULKAN_PRESENT_WAIT, or
   the check), a ring used up, the visibility tests' queries, an image
   copied back to the memory, an image's own staging still being copied,
   the bytes carried between images that share memory, an image or its
   framebuffer let go, a texture let go, a buffer made larger, a frame
   read back (port_vulkan_sync), the end */
enum
{
	PORT_DRAIN_PRESENT, PORT_DRAIN_RING, PORT_DRAIN_QUERIES, PORT_DRAIN_COPY_BACK, PORT_DRAIN_STAGING, PORT_DRAIN_CARRIED,
	PORT_DRAIN_IMAGE, PORT_DRAIN_TEXTURE, PORT_DRAIN_BUFFER, PORT_DRAIN_SYNC, PORT_DRAIN_END, PORT_DRAINS
};
static char const *const port_vk_drain_names[PORT_DRAINS] = {
	"the present", "a ring used up", "visibility tests", "an image copied back", "an image's staging", "carried bytes",
	"an image let go", "a texture let go", "a buffer made larger", "a frame read back", "the end"
};
/* the same for the log's lines about slow frames (graphics_slow.c), for a
   player who knows nothing of the device */
static char const *const port_vk_drain_words[PORT_DRAINS] = {
	"the finished picture was asked for", "its room for triangles and textures was used up", "a count of seen pixels",
	"a picture the game reads", "a picture still on its way to it", "a picture's bytes used in another shape",
	"a picture given up", "a texture given up", "a larger buffer", "the picture for the check", "the end"
};
static unsigned long port_vk_drain_count[PORT_DRAINS];
static uint64_t port_vk_drain_ns[PORT_DRAINS];
static int port_vk_flush(int why);

static int port_vk_host_buffer_of(VkDeviceSize size, VkFlags usage, VkFlags first, VkBuffer *buffer,
	VkDeviceMemory *memory, unsigned char **bytes);

/* the pool, made when a test first counts; 0 when the host device refuses
   it (the draws of a test are then the software path's) */
static int port_vk_queries_ready(void)
{
	VkQueryPoolCreateInfo info;
	/* (a card that does not count exactly says only whether any pixel
	   passed: the game reads how many) */
	if (port_vk_query_state == 0 && !port_vk_query_precise)
	{
		port_vk_query_state = -1;
		port_graphics_note("graphics: the host device does not count a visibility test's pixels exactly: its draws are the "
			"software path's");
	}
	if (port_vk_query_state == 0)
	{
		memset(&info, 0, sizeof(info));
		info.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
		info.queryType = VK_QUERY_TYPE_OCCLUSION;
		info.queryCount = PORT_VULKAN_QUERIES;
		port_vk_query_state = vkCreateQueryPool(port_vk_device, &info, NULL, &port_vk_query_pool) == VK_SUCCESS ? 1 : -1;
		if (port_vk_query_state < 0)
			port_graphics_note("graphics: the host device made no occlusion queries: a visibility test's draws are the "
				"software path's");
		else if (!port_vk_host_buffer_of(PORT_VULKAN_QUERIES * sizeof(uint64_t), VK_BUFFER_USAGE_TRANSFER_DST_BIT,
				VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT |
				VK_MEMORY_PROPERTY_HOST_CACHED_BIT,
			&port_vk_query_buffer, &port_vk_query_memory, &port_vk_query_bytes))
			port_vk_query_bytes = NULL;
	}
	return port_vk_query_state > 0;
}

static void port_vk_queries_finished(void);
/* whether every query of the pool holds a count not read yet, the
   finished ones read first (round 372) */
static int port_vk_queries_full(void)
{
	if (port_vk_query_used - port_vk_query_done >= PORT_VULKAN_QUERIES)
		port_vk_queries_finished();
	return port_vk_query_used - port_vk_query_done >= PORT_VULKAN_QUERIES;
}

/* the next query, reset in the commands being recorded (outside a pass),
   for the test with this serial; -1 when none counts or the pool is used
   up (the caller has the host device finish first) */
static int port_vk_query_reserve(unsigned long serial)
{
	int query;
	if (!serial || port_vk_query_state <= 0 || port_vk_queries_full())
		return -1;
	query = (int)(port_vk_query_used++ % PORT_VULKAN_QUERIES);
	port_vk_query_serial[query] = serial;
	port_vk_query_number[query] = port_vk_submitted + 1;
	port_vk_close_pass();
	vkCmdResetQueryPool(port_vk_commands, port_vk_query_pool, (uint32_t)query, 1);
	port_visibility_query_made(serial);
	return query;
}

/* round 372: before the recorded commands are ended: the results of the
   queries in them copied into the counts' memory, by the host device after
   it has drawn them (outside a pass) */
static void port_vk_queries_copy(void)
{
	VkMemoryBarrier barrier;
	if (port_vk_query_copied == port_vk_query_used)
		return;
	while (port_vk_query_bytes && port_vk_query_copied != port_vk_query_used)
	{
		unsigned first = (unsigned)(port_vk_query_copied % PORT_VULKAN_QUERIES), some;
		some = port_vk_query_used - port_vk_query_copied < PORT_VULKAN_QUERIES - first ?
			(unsigned)(port_vk_query_used - port_vk_query_copied) : PORT_VULKAN_QUERIES - first;
		vkCmdCopyQueryPoolResults(port_vk_commands, port_vk_query_pool, first, some, port_vk_query_buffer,
			first * sizeof(uint64_t), sizeof(uint64_t), VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT);
		port_vk_query_copied += some;
	}
	port_vk_query_copied = port_vk_query_used;
	if (!port_vk_query_bytes)
		return;
	memset(&barrier, 0, sizeof(barrier));
	barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
	barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
	barrier.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
	port_time_count(PORT_COUNT_BARRIERS);
	vkCmdPipelineBarrier(port_vk_commands, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &barrier, 0,
		NULL, 0, NULL);
}

/* the queries not read yet up to END (a number, not a place in the pool),
   once the host device has finished them: each one's pixels to its test */
static void port_vk_queries_read_to(uint64_t end)
{
	uint64_t results[PORT_VULKAN_QUERIES];
	while (port_vk_query_done != end && port_vk_query_state > 0)
	{
		/* as far as the pool goes on in one piece */
		unsigned first = (unsigned)(port_vk_query_done % PORT_VULKAN_QUERIES), i, some;
		some = end - port_vk_query_done < PORT_VULKAN_QUERIES - first ? (unsigned)(end - port_vk_query_done) :
			PORT_VULKAN_QUERIES - first;
		port_vk_query_done += some;
		if (port_vk_query_bytes)
			memcpy(results, port_vk_query_bytes + first * sizeof(uint64_t), some * sizeof(uint64_t));
		else if (vkGetQueryPoolResults(port_vk_device, port_vk_query_pool, first, some, sizeof(results), results,
			sizeof(results[0]), VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT) != VK_SUCCESS)
		{
			port_graphics_note("graphics: the host device gave no occlusion query results: those visibility tests keep the "
				"software path's count");
			continue;
		}
		for (i = 0; i < some; i++)
			port_visibility_query_read(port_vk_query_serial[first + i], (unsigned long)results[i]);
	}
}

/* every query recorded, once the host device has finished everything */
static void port_vk_queries_read(void)
{
	port_vk_queries_read_to(port_vk_query_used);
}

/* round 371: the submissions the host device has finished by now, asked
   of their fences with no wait */
static void port_vk_finished_look(void)
{
	int k;
	for (k = 0; k < PORT_VULKAN_SUBMITS; k++)
		if (port_vk_pending[k] && vkGetFenceStatus(port_vk_device, port_vk_fences[k]) == VK_SUCCESS)
		{
			port_vk_pending[k] = 0;
			if (port_vk_finished < port_vk_numbers[k])
				port_vk_finished = port_vk_numbers[k];
		}
}

/* the queries of the submissions finished by now, read */
static void port_vk_queries_finished(void)
{
	uint64_t end = port_vk_query_done;
	if (end == port_vk_query_used)
		return;
	port_vk_finished_look();
	while (end != port_vk_query_used && port_vk_query_number[end % PORT_VULKAN_QUERIES] <= port_vk_finished)
		end++;
	port_vk_queries_read_to(end);
}

void port_vulkan_queries_look(void)
{
	pthread_mutex_lock(&port_vulkan_lock);
	if (port_vulkan_state > 0)
		port_vk_queries_finished();
	pthread_mutex_unlock(&port_vulkan_lock);
}

/* round 372: the counts of one test, with no longer a wait than they need.
   Before, a count not read yet had the host device finish everything it
   was given, the frame being recorded with it (port_vk_flush), though the
   game reads a count two frames after its test (visibility_slots_read_results) and the
   device's own frames are never more than two submissions apart: by then
   the test's commands are finished, and only their results had not been
   taken. So first what is finished is read; then, if one of the test's
   queries is still out, the submission that holds it is waited for alone;
   and only a query still being recorded (a count asked for in the frame
   of its test) needs everything given. Every answer is the test's own
   count, as before. */
static int port_vk_wait_number(uint64_t number);
static unsigned long port_vk_query_settles[PORT_VULKAN_SETTLES];
static unsigned long port_vk_texture_lets[PORT_VULKAN_SETTLES + 1];   /* for the notes: textures let go (port_vk_texture_settle) */

void port_vulkan_queries_settle(unsigned long serial)
{
	pthread_mutex_lock(&port_vulkan_lock);
	if (port_vulkan_state > 0 && port_vk_query_done != port_vk_query_used)
	{
		uint64_t last;
		int how = 0;
		port_vk_queries_finished();
		/* the test's last query still out */
		for (last = port_vk_query_used; last != port_vk_query_done; last--)
			if (port_vk_query_serial[(last - 1) % PORT_VULKAN_QUERIES] == serial)
				break;
		if (last != port_vk_query_done)
		{
			how = 1;
			if (port_vk_wait_number(port_vk_query_number[(last - 1) % PORT_VULKAN_QUERIES]))
				port_vk_queries_finished();
			else
			{
				how = 2;
				port_vk_flush(PORT_DRAIN_QUERIES);
			}
		}
		port_vk_query_settles[how]++;
	}
	pthread_mutex_unlock(&port_vulkan_lock);
}

void port_vulkan_waits_of(struct port_vulkan_waits *out)
{
	int i;
	pthread_mutex_lock(&port_vulkan_lock);
	memcpy(out->settles, port_vk_query_settles, sizeof(out->settles));
	memcpy(out->lets, port_vk_texture_lets, sizeof(out->lets));
	for (i = 0; i < PORT_DRAINS && i < PORT_VULKAN_DRAINS; i++)
	{
		out->names[i] = port_vk_drain_names[i];
		out->drains[i] = port_vk_drain_count[i];
		out->milliseconds[i] = (unsigned long)(port_vk_drain_ns[i] / 1000000u);
	}
	pthread_mutex_unlock(&port_vulkan_lock);
}

int port_vulkan_queries_precise(void)
{
	return port_vulkan_state > 0 && port_vk_query_precise;
}

/* the last command of every submission: what its copies wrote is there for
   the processor to read once the fence or the wait is over (a wait alone
   does not promise it: the copies back, the window's frames, the carried
   bytes) */
static void port_vk_host_reads(void)
{
	VkMemoryBarrier barrier;
	memset(&barrier, 0, sizeof(barrier));
	barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
	barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
	barrier.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
	port_time_count(PORT_COUNT_BARRIERS);
	vkCmdPipelineBarrier(port_vk_commands, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &barrier, 0,
		NULL, 0, NULL);
}

/* gives the recorded commands to the host device and waits for them, and
   (round 350) for any the present gave without a wait; then every ring is
   free again */
static int port_vk_flush(int why)
{
	char const *what;
	VkResult result;
	uint64_t from;
	int i, given = port_vk_recording;
	if (port_vk_hung)
		return 0;
	if (!port_vk_recording && !port_vk_in_flight)
	{
		port_vk_pixel_flushed();
		port_vk_queries_read();
		return 1;
	}
	/* round 349: the wait's time, by the part that asked (graphics_time.c) */
	from = port_time_clock();
	port_vk_drain_count[why]++;
	port_slow_waits_for(port_vk_drain_words[why]);
	port_time_enter(PORT_TIME_WAIT);
	if (port_vk_recording)
	{
		port_vk_close_pass();
		port_vk_queries_copy();
		port_vk_host_reads();
		port_vk_recording = 0;
		result = vkEndCommandBuffer(port_vk_commands);
		if (result != VK_SUCCESS)
		{
			port_time_leave();
			return port_vk_broke(result, "a command buffer could not be ended");
		}
	}
	result = port_vk_wait_idle(given ? &port_vk_commands : NULL, &what);
	if (result != VK_SUCCESS)
	{
		port_time_leave();
		return port_vk_broke(result, what);
	}
	port_time_leave();
	port_vk_drain_ns[why] += port_time_clock() - from;
	port_vk_finished = port_vk_submitted;
	port_vk_draws_given_last = port_vk_draw_now;
	port_vk_in_flight = 0;
	for (i = 0; i < PORT_VULKAN_SUBMITS; i++)
		port_vk_pending[i] = 0;
	for (i = 0; i < PORT_VULKAN_IMAGES; i++)
		port_vulkan_images[i].staging_busy = 0;
	port_vk_carry_busy.count = 0;
	port_vk_carry_all_busy = 0;
	port_vk_vertex_used = 0;
	for (i = 0; i < PORT_VULKAN_SUBMITS; i++)
		port_vk_part_due[i] = 0;
	port_vk_pixel_flushed();
	port_vk_queries_read();
	return 1;
}

/* round 350: the present's submission: the recorded commands given to the
   host device with their buffer's fence, without a wait; the next
   commands go into the other buffer. Nothing is taken again from the
   rings' starts (port_vk_flush does that, after its wait), so the host
   device reads what it was given while the next frame is recorded. With
   HALO2_PORT_VULKAN_PRESENT_WAIT it is port_vk_flush, as before. */
static int port_vk_give(int present);

static int port_vk_submit(void)
{
	if (port_vk_present_waits)
		return port_vk_flush(PORT_DRAIN_PRESENT);
	return port_vk_give(1);
}

/* a ring's part is used up (the corners, the uniform slots, the textures'
   staging): the recorded commands go to the host device with their buffer's
   fence, without a wait, and the other buffer takes the next ones with its
   own part of every ring. With one part for both, or while the present
   waits, the host device finishes everything given first (port_vk_flush) */
static int port_vk_ring_turn(void)
{
	if (!port_vk_parts || port_vk_present_waits || !port_vk_recording)
		return port_vk_flush(PORT_DRAIN_RING);
	port_vk_carry_count[PORT_CARRY_TURNS]++;
	return port_vk_give(0);
}

/* the recorded commands to the host device with their buffer's fence; the
   next commands go into the other buffer (present: a present's, counted
   for the notes) */
static int port_vk_give(int present)
{
	VkSubmitInfo submit;
	VkResult result;
	if (!port_vk_recording)
		return 1;
	port_vk_close_pass();
	port_vk_queries_copy();
	port_vk_host_reads();
	port_vk_recording = 0;
	result = vkEndCommandBuffer(port_vk_commands);
	if (result != VK_SUCCESS)
		return port_vk_broke(result, "a command buffer could not be ended");
	result = vkResetFences(port_vk_device, 1, &port_vk_fences[port_vk_current]);
	if (result != VK_SUCCESS)
		return port_vk_broke(result, "a fence could not be reset");
	memset(&submit, 0, sizeof(submit));
	submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
	submit.commandBufferCount = 1;
	submit.pCommandBuffers = &port_vk_commands;
	result = vkQueueSubmit(port_vk_queue, 1, &submit, port_vk_fences[port_vk_current]);
	if (result != VK_SUCCESS)
		return port_vk_broke(result, "the host device did not take the commands");
	port_vk_pending[port_vk_current] = 1;
	port_vk_numbers[port_vk_current] = ++port_vk_submitted;
	port_vk_draws_given[port_vk_current] = port_vk_draws_given_last = port_vk_draw_now;
	port_vk_in_flight = 1;
	if (present)
		port_vk_submits_unwaited++;
	port_vk_current = (port_vk_current + 1) % PORT_VULKAN_SUBMITS;
	port_vk_commands = port_vk_command_buffers[port_vk_current];
	if (port_vk_parts)
	{
		/* round 351: this buffer's part of every ring, from its start; its
		   descriptor sets go once the host device has finished what the
		   buffer last held (port_vk_begin) */
		port_vk_vertex_used = 0;
		port_vk_pixel_part_turned();
		port_vk_part_due[port_vk_current] = 1;
	}
	return 1;
}

/* moves the image to the layout the next command needs, keeping its
   pixels (a new image has none to keep) */
static void port_vk_layout(struct port_vulkan_image *image, uint32_t layout)
{
	VkImageMemoryBarrier barrier;
	VkFlags stages[2], access[2];
	uint32_t which[2];
	int i;
	/* (two copies into an image one after another need their order too) */
	if (image->layout == layout && layout != VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL)
		return;
	/* round 353: every layout but these two may be written in */
	if (layout != VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL && layout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)
		image->changes = ++port_vk_change_clock;
	which[0] = image->layout;
	which[1] = layout;
	for (i = 0; i < 2; i++)
	{
		switch (which[i])
		{
		case VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL:
			access[i] = VK_ACCESS_TRANSFER_WRITE_BIT;
			stages[i] = VK_PIPELINE_STAGE_TRANSFER_BIT;
			break;
		case VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL:
			access[i] = VK_ACCESS_TRANSFER_READ_BIT;
			stages[i] = VK_PIPELINE_STAGE_TRANSFER_BIT;
			break;
		case VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL:
			access[i] = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
			stages[i] = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
			break;
		case VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL:
			access[i] = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
			stages[i] = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
			break;
		case VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:
			/* a render target the pixel stage reads as a texture */
			access[i] = VK_ACCESS_SHADER_READ_BIT;
			stages[i] = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
			break;
		default:
			access[i] = 0;
			stages[i] = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
			break;
		}
	}
	memset(&barrier, 0, sizeof(barrier));
	barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
	barrier.srcAccessMask = access[0];
	barrier.dstAccessMask = access[1];
	barrier.oldLayout = image->layout;
	barrier.newLayout = layout;
	barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	barrier.image = image->image;
	barrier.subresourceRange.aspectMask = image->depth ? VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT :
		VK_IMAGE_ASPECT_COLOR_BIT;
	barrier.subresourceRange.levelCount = 1;
	barrier.subresourceRange.layerCount = 1;
	port_vk_close_pass();
	port_time_count(PORT_COUNT_BARRIERS);
	vkCmdPipelineBarrier(port_vk_commands, stages[0], stages[1], 0, 0, NULL, 0, NULL, 1, &barrier);
	image->layout = layout;
}

/* ---- images ---- */

static int port_vk_textures_release(int all);
static int port_vk_short;                /* the last memory asked for was not to be had (round 379) */

/* Round 380 (lane 8's round 354): where the host device is the processor its
   memory is the program's own addresses, 4 GB for everything. The software
   driver counts a piece's bytes when it is allocated and looks for its
   addresses only when it is first mapped, by the port or, for an image, by
   the driver itself. With none left both calls say success and the bytes are
   at the system's own word for failure, all bits set: the next write there
   ended the game with no word. So a piece is asked for its addresses at
   once; one without them is given back and counts as not to be had */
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
#ifdef __ANDROID__
	/* Both ordinary and pooled textures have to accept copies. */
	VkFlags excluded = VK_MEMORY_PROPERTY_LAZILY_ALLOCATED_BIT | VK_MEMORY_PROPERTY_PROTECTED_BIT;
	if (port_vk_memory.memoryTypes[info->memoryTypeIndex].propertyFlags & excluded)
	{
		*memory = VK_NULL_HANDLE;
		return 0;
	}
#endif
	if (vkAllocateMemory(port_vk_device, info, NULL, memory) == VK_SUCCESS)
	{
		if (port_vk_reached(*memory, info->allocationSize, port_vk_memory.memoryTypes[info->memoryTypeIndex].propertyFlags))
			return 1;
		vkFreeMemory(port_vk_device, *memory, NULL);
	}
	*memory = VK_NULL_HANDLE;
	return 0;
}

/* The window's watch over the addresses (port/window/window_room.c, lane 8's
   round 354) asks once a second whether a piece would still fit, and ends
   the game with a word to the player where nothing is lost. Under Wine a
   Windows program cannot tell by itself: the driver's memory does not come
   out of the part Windows programs are given. So where the host device is
   the processor the driver is asked here, on the presenting thread between
   two presents. WHAT: whether a piece of so many megabytes fits, one held
   back for the end, that one let go. Before a no, what no draw has read
   lately goes, and the driver is asked once more: a level left behind is no
   reason to end the game */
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
	/* the kinds wanted; those again once the textures that no draw of this
	   frame or of the last one read are let go (they are made anew when read
	   next); then, for the host device's own memory, any kind allowed
	   (slower, the same pixels); and only then every texture but this
	   draw's goes, and both are tried once more. (Before round 379, lane
	   15's reading, those went first of all: a view that wants a little
	   more than the card has made all of its textures again in every
	   frame) */
	port_vk_short = 0;
	for (pass = 0; pass < 5; pass++)
	{
		int const any = pass == 2 || pass == 4;
		if (any && (wanted & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT))
			continue;
		if ((pass == 1 || pass == 3) && (!found || !port_vk_textures_release(pass == 3)))
			continue;
		for (i = 0; i < port_vk_memory.memoryTypeCount && i < 32; i++)
			if ((requirements->memoryTypeBits & (1u << i)) &&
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

/* Round 380 (lane 15's reading): for what the processor writes once, in
   order, and the card reads several times in the same frame: the card's own
   memory where the processor sees it, all of it on new PCs and a window of
   256 MB on others. In the PC's memory each read of a corner (the vertex
   shader's, and the fragment shader's at every pixel its cache has lost)
   crossed to the card. One try, that lets nothing go for it; 0 where the
   card has no such kind or no room there, or HALO2_PORT_VULKAN_CARD_WRITES
   is 0 */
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
		if ((requirements->memoryTypeBits & (1u << i)) && (port_vk_memory.memoryTypes[i].propertyFlags & wanted) == wanted)
		{
			info.memoryTypeIndex = i;
			return port_vk_piece(&info, memory);
		}
	return 0;
}

/* the same for memory the processor reads: a kind it reads quickly (cached)
   where the host device has one */
static int port_vk_allocate_read(VkMemoryRequirements const *requirements, VkDeviceMemory *memory)
{
	VkFlags wanted = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
	return port_vk_allocate(requirements, wanted | VK_MEMORY_PROPERTY_HOST_CACHED_BIT, memory) ||
		port_vk_allocate(requirements, wanted, memory);
}

static void port_vk_textures_forget(struct port_vulkan_image const *image);

static void port_vk_image_destroy(struct port_vulkan_image *image)
{
	int i;
	if (!image->used)
		return;
	/* nothing recorded may still name it */
	port_vk_flush(PORT_DRAIN_IMAGE);
	/* nor a texture read from it (its views) */
	port_vk_textures_forget(image);
	if (image->framebuffer)
		vkDestroyFramebuffer(port_vk_device, image->framebuffer, NULL);
	if (image->both_framebuffer)
		vkDestroyFramebuffer(port_vk_device, image->both_framebuffer, NULL);
	/* the depth buffer's image goes: so do the framebuffers made with it */
	for (i = 0; image->depth && image->view && i < PORT_VULKAN_IMAGES; i++)
		if (port_vulkan_images[i].used && port_vulkan_images[i].both_framebuffer &&
			port_vulkan_images[i].both_depth_view == image->view)
		{
			vkDestroyFramebuffer(port_vk_device, port_vulkan_images[i].both_framebuffer, NULL);
			port_vulkan_images[i].both_framebuffer = VK_NULL_HANDLE;
			port_vulkan_images[i].both_depth_view = VK_NULL_HANDLE;
		}
	if (image->view)
		vkDestroyImageView(port_vk_device, image->view, NULL);
	if (image->depth_view)
		vkDestroyImageView(port_vk_device, image->depth_view, NULL);
	if (image->image)
		vkDestroyImage(port_vk_device, image->image, NULL);
	if (image->image_memory)
		vkFreeMemory(port_vk_device, image->image_memory, NULL);
	if (image->staging)
		vkDestroyBuffer(port_vk_device, image->staging, NULL);
	if (image->staging_memory)
		vkFreeMemory(port_vk_device, image->staging_memory, NULL);   /* unmaps it too */
	free(image->shadow);
	memset(image, 0, sizeof(*image));
}

static int port_vk_image_create(struct port_vulkan_image *image, struct port_target const *target)
{
	VkImageCreateInfo image_info;
	VkImageViewCreateInfo view_info;
	VkFramebufferCreateInfo framebuffer_info;
	VkBufferCreateInfo buffer_info;
	VkMemoryRequirements requirements;
	void *mapped = NULL;
	uint32_t format = target->depth ? port_vk_depth_format : VK_FORMAT_B8G8R8A8_UNORM;
	memset(image, 0, sizeof(*image));
	image->used = 1;
	image->depth = target->depth;
	image->swizzled = target->swizzled;
	if (!format)
		return 0;
	image->physical = target->physical;
	image->width = target->width;
	image->height = target->height;
	image->pitch = target->pitch;
	image->layout = VK_IMAGE_LAYOUT_UNDEFINED;
	image->changes = ++port_vk_change_clock;   /* round 353: a new image */
	/* the memory has the pixels: they go to the image before its first use */
	image->memory_newer = 1;

	memset(&image_info, 0, sizeof(image_info));
	image_info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
	image_info.imageType = VK_IMAGE_TYPE_2D;
	image_info.format = format;
	image_info.extent.width = target->width;
	image_info.extent.height = target->height;
	image_info.extent.depth = 1;
	image_info.mipLevels = 1;
	image_info.arrayLayers = 1;
	image_info.samples = VK_SAMPLE_COUNT_1_BIT;
	image_info.tiling = VK_IMAGE_TILING_OPTIMAL;
	/* a colour image is read by the shaders that blend themselves too, as
	   an input attachment (port_vk_blend_reads) */
	image_info.usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
		(target->depth ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT |
			(port_vk_depth_reads ? VK_IMAGE_USAGE_INPUT_ATTACHMENT_BIT : 0) :
			VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
			(port_vk_blend_reads ? VK_IMAGE_USAGE_INPUT_ATTACHMENT_BIT : 0));
	image_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
	image_info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
	if (port_vk_create_image(port_vk_device, &image_info, NULL, &image->image) != VK_SUCCESS)
		return 0;
	vkGetImageMemoryRequirements(port_vk_device, image->image, &requirements);
	if (!port_vk_allocate(&requirements, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, &image->image_memory) ||
		vkBindImageMemory(port_vk_device, image->image, image->image_memory, 0) != VK_SUCCESS)
		return 0;

	memset(&view_info, 0, sizeof(view_info));
	view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
	view_info.image = image->image;
	view_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
	view_info.format = format;
	view_info.subresourceRange.aspectMask = target->depth ? VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT :
		VK_IMAGE_ASPECT_COLOR_BIT;
	view_info.subresourceRange.levelCount = 1;
	view_info.subresourceRange.layerCount = 1;
	if (vkCreateImageView(port_vk_device, &view_info, NULL, &image->view) != VK_SUCCESS)
		return 0;
	/* round 355: a depth buffer's depth part alone, as the early depth
	   test's input attachment reads it (a view of one part) */
	if (target->depth && port_vk_depth_reads)
	{
		view_info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
		if (vkCreateImageView(port_vk_device, &view_info, NULL, &image->depth_view) != VK_SUCCESS)
			return 0;
	}

	memset(&framebuffer_info, 0, sizeof(framebuffer_info));
	framebuffer_info.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
	framebuffer_info.renderPass = target->depth ? port_vk_depth_pass : port_vk_render_pass;
	framebuffer_info.attachmentCount = 1;
	framebuffer_info.pAttachments = &image->view;
	framebuffer_info.width = target->width;
	framebuffer_info.height = target->height;
	framebuffer_info.layers = 1;
	if (vkCreateFramebuffer(port_vk_device, &framebuffer_info, NULL, &image->framebuffer) != VK_SUCCESS)
		return 0;

	/* the buffer the pixels pass through: a colour target's rows as the
	   memory has them, pitch bytes each; a depth buffer's two parts */
	memset(&buffer_info, 0, sizeof(buffer_info));
	buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
	buffer_info.size = target->depth ? (VkDeviceSize)target->width * target->height * 5 :
		(VkDeviceSize)target->pitch * target->height;
	buffer_info.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
	buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
	if (vkCreateBuffer(port_vk_device, &buffer_info, NULL, &image->staging) != VK_SUCCESS)
		return 0;
	vkGetBufferMemoryRequirements(port_vk_device, image->staging, &requirements);
	if (!port_vk_allocate_read(&requirements, &image->staging_memory) ||
		vkBindBufferMemory(port_vk_device, image->staging, image->staging_memory, 0) != VK_SUCCESS ||
		vkMapMemory(port_vk_device, image->staging_memory, 0, buffer_info.size, 0, &mapped) != VK_SUCCESS || !mapped)
		return 0;
	image->staging_bytes = mapped;
	if (port_vulkan_check)
	{
		image->shadow = malloc((size_t)target->pitch * target->height);
		if (!image->shadow)
			return 0;
	}
	return 1;
}

static void port_vk_copy_region(struct port_vulkan_image const *image, VkBufferImageCopy *region)
{
	memset(region, 0, sizeof(*region));
	region->bufferRowLength = image->pitch / 4;
	region->bufferImageHeight = image->height;
	region->imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	region->imageSubresource.layerCount = 1;
	region->imageExtent.width = image->width;
	region->imageExtent.height = image->height;
	region->imageExtent.depth = 1;
}

/* the regions of a whole copy: one for a colour image; two for the depth
   buffer, its depths (4 bytes each: the 24-bit depth in the low bits, or
   the float) and then its stencils (a byte each), width texels a row */
static uint32_t port_vk_copy_regions(struct port_vulkan_image const *image, VkBufferImageCopy region[2])
{
	port_vk_copy_region(image, &region[0]);
	if (!image->depth)
		return 1;
	region[0].bufferRowLength = image->width;
	region[0].imageSubresource.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
	region[1] = region[0];
	region[1].bufferOffset = (VkDeviceSize)image->width * image->height * 4;
	region[1].imageSubresource.aspectMask = VK_IMAGE_ASPECT_STENCIL_BIT;
	return 2;
}

/* (graphics.h) the clear's value divides on the processor, exactly; the
   floating-point buffer's fraction is a product with a power of two */
float port_vulkan_depth_fraction(DWORD depth, int float_depth)
{
	depth &= PORT_DEPTH_MAX;
	return float_depth ? (float)depth * PORT_DEPTH_STEP : (float)((double)depth / PORT_DEPTH_MAX);
}

DWORD port_vulkan_depth_word(float fraction)
{
	double steps;
	if (!(fraction > 0.0f))
		return 0;
	if (fraction >= 1.0f)
		return PORT_DEPTH_MAX;
	steps = (double)fraction * 16777216.0 + 0.5;
	return steps >= (double)PORT_DEPTH_MAX ? PORT_DEPTH_MAX : (DWORD)steps;
}

/* the depth buffer's words (rows of line_stride bytes) to its two parts
   in the buffer, and back */
static void port_vk_depth_to_staging(struct port_vulkan_image *image, unsigned char const *rows, size_t line_stride)
{
	uint32_t *depths = (uint32_t *)image->staging_bytes;
	unsigned char *stencils = image->staging_bytes + (size_t)image->width * image->height * 4;
	DWORD row, column;
	for (row = 0; row < image->height; row++)
	{
		DWORD const *words = (DWORD const *)(rows + (size_t)row * line_stride);
		for (column = 0; column < image->width; column++)
		{
			size_t at = (size_t)row * image->width + column;
			if (port_vk_depth_float)
			{
				float f = port_vulkan_depth_fraction(words[column] >> 8, 1);
				memcpy(&depths[at], &f, 4);
			}
			else
				depths[at] = words[column] >> 8;
			stencils[at] = (unsigned char)words[column];
		}
	}
}

static void port_vk_depth_from_staging(struct port_vulkan_image const *image, unsigned char *rows, size_t line_stride)
{
	uint32_t const *depths = (uint32_t const *)image->staging_bytes;
	unsigned char const *stencils = image->staging_bytes + (size_t)image->width * image->height * 4;
	DWORD row, column;
	for (row = 0; row < image->height; row++)
	{
		DWORD *words = (DWORD *)(rows + (size_t)row * line_stride);
		for (column = 0; column < image->width; column++)
		{
			size_t at = (size_t)row * image->width + column;
			DWORD depth;
			if (port_vk_depth_float)
			{
				float f;
				memcpy(&f, &depths[at], 4);
				depth = port_vulkan_depth_word(f);
			}
			else
				depth = depths[at] & PORT_DEPTH_MAX;
			words[column] = PORT_DEPTH_WORD(depth, stencils[at]);
		}
	}
}

/* round 348: the memory's pixels in rows, as the image holds them: the
   memory itself, or a swizzled target's pixels unswizzled into a buffer
   of the backend's (the image's width * 4 bytes a row; valid until the
   next call); NULL when there is no room */
static unsigned char *port_vk_rows;
static size_t port_vk_rows_room;

static unsigned char const *port_vk_memory_rows(struct port_vulkan_image const *image)
{
	DWORD const *memory = (DWORD const *)port_video_pointer(image->physical);
	size_t bytes = (size_t)image->width * image->height * 4;
	DWORD *rows, x, y;
	if (!image->swizzled)
		return (unsigned char const *)memory;
	if (port_vk_rows_room < bytes)
	{
		unsigned char *more = realloc(port_vk_rows, bytes);
		if (!more)
			return NULL;
		port_vk_rows = more;
		port_vk_rows_room = bytes;
	}
	rows = (DWORD *)port_vk_rows;
	for (y = 0; y < image->height; y++)
		for (x = 0; x < image->width; x++)
			rows[(size_t)y * image->width + x] = memory[port_swizzle(x, y, image->width, image->height)];
	return port_vk_rows;
}

/* round 348: rows of a swizzled target (width * 4 bytes each) to its
   memory, in bitmap_get_swizzled_offsets's order */
static void port_vk_rows_to_memory(struct port_vulkan_image const *image, unsigned char const *rows)
{
	DWORD *memory = (DWORD *)port_video_pointer(image->physical);
	DWORD const *words = (DWORD const *)rows;
	DWORD x, y;
	port_raster_wait(PORT_STEP_BACKEND);
	for (y = 0; y < image->height; y++)
		for (x = 0; x < image->width; x++)
			memory[port_swizzle(x, y, image->width, image->height)] = words[(size_t)y * image->width + x];
	/* round 357: the memory changed (graphics.h's port_memory_changes) */
	port_memory_changes();
}

static int port_vk_carriable(struct port_vulkan_image const *image);
static int port_vk_upload_carried(struct port_vulkan_image *image);
static int port_vk_swizzled_carriable(struct port_vulkan_image const *image);
static int port_vk_order_ready(struct port_vulkan_image const *image);
static int port_vk_swizzled_fill(struct port_vulkan_image *image);
static int port_vk_carry_settle(DWORD start, DWORD end, int outside);

/* the memory's pixels to the image */
static int port_vk_upload(struct port_vulkan_image *image)
{
	VkBufferImageCopy region[2];
	uint32_t regions;
	unsigned char const *memory;
	port_raster_wait(PORT_STEP_BACKEND);
	/* round 351: over carried bytes: through the carry buffer when the
	   image's rows lie as the memory's; else the carried bytes come to
	   the memory first */
	if (port_vk_carried.count &&
		port_vk_ranges_touch(&port_vk_carried, image->physical, image->physical + image->pitch * image->height))
	{
		if (port_vk_carriable(image) && port_vk_carry_state > 0)
			return port_vk_upload_carried(image);
		if (port_vk_swizzled_carriable(image) && port_vk_carry_state > 0 && port_vk_order_ready(image))
			return port_vk_swizzled_fill(image);
		if (!port_vk_carry_settle(image->physical, image->physical + image->pitch * image->height, 0))
			return 0;
	}
	memory = port_vk_memory_rows(image);
	if (!memory || (image->staging_busy && !port_vk_flush(PORT_DRAIN_STAGING)))
		return 0;
	if (image->depth)
		port_vk_depth_to_staging(image, memory, image->pitch);
	else
		memcpy(image->staging_bytes, memory, (size_t)image->pitch * image->height);
	if (image->shadow)
		memcpy(image->shadow, memory, (size_t)image->pitch * image->height);
	if (!port_vk_begin())
		return 0;
	port_vk_layout(image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	regions = port_vk_copy_regions(image, region);
	port_time_count(PORT_COUNT_COPIES);
	port_vk_close_pass();
	vkCmdCopyBufferToImage(port_vk_commands, image->staging, image->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
		regions, region);
	image->staging_busy = 1;
	image->memory_newer = 0;
	port_target_counts.uploads++;
	return 1;
}

/* round 357: port_vulkan_memory_compare_counts' counts: texture compares
   and their bytes, target compares, of them the depth buffer's, of them
   with a change, and their bytes (counted on the drawing thread, read
   under the lock) */
static unsigned long long port_vk_memory_compares[6];

/* the check: the pixels the game wrote since the image and the memory
   were last in step (the memory against the copy kept then) go to the
   image, their bounding rectangle alone, so the rest of the image stays
   what the backend drew */
static int port_vk_upload_changes(struct port_vulkan_image *image)
{
	/* a swizzled target's memory compared in rows (the kept copy's order) */
	unsigned char const *memory;
	DWORD row, top = image->height, bottom = 0, left = image->width, right = 0;
	VkBufferImageCopy region;
	port_raster_wait(PORT_STEP_BACKEND);
	memory = port_vk_memory_rows(image);
	if (!memory)
		return 0;
	/* round 357: counted (port_vulkan_memory_compare_counts) */
	port_vk_memory_compares[2]++;
	/* the depth buffer goes whole when anything in it changed */
	if (image->depth)
	{
		port_vk_memory_compares[3]++;
		port_vk_memory_compares[5] += (size_t)image->pitch * image->height;
		if (!memcmp(memory, image->shadow, (size_t)image->pitch * image->height))
			return 1;
		port_vk_memory_compares[4]++;
		return port_vk_upload(image);
	}
	port_vk_memory_compares[5] += (size_t)image->width * 4 * image->height;
	for (row = 0; row < image->height; row++)
	{
		DWORD const *now = (DWORD const *)(memory + (size_t)row * image->pitch);
		DWORD const *then = (DWORD const *)(image->shadow + (size_t)row * image->pitch);
		DWORD first, last;
		if (memcmp(now, then, (size_t)image->width * 4) == 0)
			continue;
		for (first = 0; now[first] == then[first]; first++)
		{
		}
		for (last = image->width - 1; now[last] == then[last]; last--)
		{
		}
		if (top > row)
			top = row;
		bottom = row;
		if (first < left)
			left = first;
		if (last > right)
			right = last;
	}
	if (top == image->height)
		return 1;
	port_vk_memory_compares[4]++;
	if (image->staging_busy && !port_vk_flush(PORT_DRAIN_STAGING))
		return 0;
	for (row = top; row <= bottom; row++)
	{
		size_t at = (size_t)row * image->pitch + (size_t)left * 4, bytes = (size_t)(right - left + 1) * 4;
		memcpy(image->staging_bytes + at, memory + at, bytes);
		memcpy(image->shadow + at, memory + at, bytes);
	}
	if (!port_vk_begin())
		return 0;
	port_vk_layout(image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	port_vk_copy_region(image, &region);
	region.bufferOffset = (VkDeviceSize)top * image->pitch + (VkDeviceSize)left * 4;
	region.bufferImageHeight = 0;
	region.imageOffset.x = (int32_t)left;
	region.imageOffset.y = (int32_t)top;
	region.imageExtent.width = right - left + 1;
	region.imageExtent.height = bottom - top + 1;
	port_time_count(PORT_COUNT_COPIES);
	port_vk_close_pass();
	vkCmdCopyBufferToImage(port_vk_commands, image->staging, image->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
		&region);
	image->staging_busy = 1;
	port_target_counts.uploads++;
	return 1;
}

/* what the memory has and the image lacks goes to the image, before the
   backend works on the image and when the frame is presented */
static int port_vk_bring_memory(struct port_vulkan_image *image)
{
	int done;
	/* (nothing to bring, as at nearly every draw: no look at the clock) */
	if (!image->memory_newer && !image->shadow)
		return 1;
	port_time_enter(PORT_TIME_MEMORY);
	done = image->memory_newer ? port_vk_upload(image) : image->shadow ? port_vk_upload_changes(image) : 1;
	port_time_leave();
	return done;
}

/* the image's pixels to its buffer, the host device waited for */
static int port_vk_to_staging(struct port_vulkan_image *image)
{
	VkBufferImageCopy region[2];
	uint32_t regions;
	if (!port_vk_begin())
		return 0;
	port_vk_layout(image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
	regions = port_vk_copy_regions(image, region);
	port_time_count(PORT_COUNT_COPIES);
	port_vk_close_pass();
	vkCmdCopyImageToBuffer(port_vk_commands, image->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, image->staging,
		regions, region);
	return port_vk_flush(PORT_DRAIN_COPY_BACK);
}

/* the image's pixels to rows of line_stride each (the image's width * 4
   bytes of every row are written, the rest of a row is left alone) */
static int port_vk_download(struct port_vulkan_image *image, unsigned char *rows, size_t line_stride)
{
	DWORD row;
	port_raster_wait(PORT_STEP_BACKEND);
	/* round 349: the memory's time (graphics_time.c) */
	port_time_enter(PORT_TIME_MEMORY);
	if (!port_vk_to_staging(image))
	{
		port_time_leave();
		return 0;
	}
	if (image->depth)
		port_vk_depth_from_staging(image, rows, line_stride);
	else
		for (row = 0; row < image->height; row++)
			memcpy(rows + row * line_stride, image->staging_bytes + (size_t)row * image->pitch, (size_t)image->width * 4);
	/* round 357: the rows may be the memory (port_vk_download_memory):
	   it changed (graphics.h's port_memory_changes) */
	port_memory_changes();
	port_time_leave();
	return 1;
}

/* the image's pixels to the memory: in its rows, or (round 348) a
   swizzled target's in bitmap_get_swizzled_offsets's order */
static int port_vk_download_memory(struct port_vulkan_image *image)
{
	int done = 0;
	if (!image->swizzled)
		return port_vk_download(image, port_video_pointer(image->physical), image->pitch);
	/* round 349: the memory's time (graphics_time.c) */
	port_time_enter(PORT_TIME_MEMORY);
	if (port_vk_to_staging(image))
	{
		port_vk_rows_to_memory(image, image->staging_bytes);
		done = 1;
	}
	port_time_leave();
	return done;
}

/* the check at a presented frame: the image, read back, against the
   memory, byte for byte; counted, and the first few differences noted */
static void port_vk_check_frame(struct port_vulkan_image *image)
{
	unsigned char const *memory = port_video_pointer(image->physical);
	unsigned char *composed = NULL;
	unsigned char const *base = image->staging_bytes;
	size_t line = image->pitch;
	VkBufferImageCopy region[2];
	uint32_t regions;
	unsigned long *checked = image->depth ? &port_target_counts.depth_checked : &port_target_counts.frames_checked;
	unsigned long *different = image->depth ? &port_target_counts.depth_different : &port_target_counts.frames_different;
	DWORD row, column;
	if (!port_vk_begin())
		return;
	port_vk_layout(image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
	regions = port_vk_copy_regions(image, region);
	port_time_count(PORT_COUNT_COPIES);
	port_vk_close_pass();
	vkCmdCopyImageToBuffer(port_vk_commands, image->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, image->staging,
		regions, region);
	if (!port_vk_flush(PORT_DRAIN_PRESENT))
		return;
	if (image->depth)
	{
		/* the depth buffer's two parts as the device's words */
		line = (size_t)image->width * 4;
		composed = malloc(line * image->height);
		if (!composed)
			return;
		port_vk_depth_from_staging(image, composed, line);
		base = composed;
	}
	(*checked)++;
	{
		/* every pixel: how many differ, and whether only by one step in a
		   byte (a colour image's blended colours, PORT_RASTER_NUDGE) */
		unsigned long pixels = 0, first_column = 0, first_row = 0;
		DWORD first_drawn = 0, first_kept = 0;
		unsigned long most_column = 0, most_row = 0;
		DWORD most_drawn = 0, most_kept = 0;
		int far = 0, most = 0;
		long depth_most = 0;
		unsigned long stencils_apart = 0, depths_far = 0, far_by[6] = { 0, 0, 0, 0, 0, 0 };
		for (row = 0; row < image->height; row++)
		{
			DWORD const *drawn = (DWORD const *)(base + (size_t)row * line);
			DWORD const *kept = (DWORD const *)(memory + (size_t)row * image->pitch);
			if (memcmp(drawn, kept, (size_t)image->width * 4) == 0)
				continue;
			for (column = 0; column < image->width; column++)
			{
				int shift;
				if (drawn[column] == kept[column])
					continue;
				if (!pixels++)
				{
					first_column = column;
					first_row = row;
					first_drawn = drawn[column];
					first_kept = kept[column];
				}
				if (image->depth)
				{
					/* the depth word: the 24-bit depth above the stencil
					   byte; the depth one step apart at most and the same
					   stencil is the depth from 1/w each device rounds in
					   its own way (the depth test on w) */
					long a = (long)(drawn[column] >> 8), b = (long)(kept[column] >> 8);
					long apart = a > b ? a - b : b - a;
					if (apart > 1)
					{
						/* what the software path's close calls say of the pixel */
						unsigned bits = port_close_map && row < PORT_CLOSE_SIDE && column < PORT_CLOSE_SIDE ?
							port_close_map[(size_t)row * PORT_CLOSE_SIDE + column] : 0;
						int kind = (bits & PORT_CLOSE_ALPHA) ? 0 : (bits & PORT_CLOSE_CLIP) ? 1 : (bits & PORT_CLOSE_FAR) ? 2 :
							(bits & PORT_CLOSE_DEPTH) ? 3 : (bits & PORT_CLOSE_ALPHA_FOUR) ? 4 : 5;
						depths_far++;
						far_by[kind]++;
						port_vk_pixel_count[PORT_VKP_FAR_ALPHA + kind]++;
					}
					if ((drawn[column] & 0xff) != (kept[column] & 0xff))
						stencils_apart++;
					if (apart > 1 || (drawn[column] & 0xff) != (kept[column] & 0xff))
						far = 1;
					if (apart > depth_most)
					{
						depth_most = apart;
						most_column = column;
						most_row = row;
						most_drawn = drawn[column];
						most_kept = kept[column];
					}
				}
				else
				{
					int apart = 0;
					for (shift = 0; shift < 32; shift += 8)
					{
						int a = (int)((drawn[column] >> shift) & 0xff), b = (int)((kept[column] >> shift) & 0xff);
						if (a - b > apart)
							apart = a - b;
						if (b - a > apart)
							apart = b - a;
					}
					if (apart > 1)
						far = 1;
					if (apart > most)
					{
						most = apart;
						most_column = column;
						most_row = row;
						most_drawn = drawn[column];
						most_kept = kept[column];
					}
					/* the colour image's pixels by how far apart */
					port_vk_pixel_count[apart <= 1 ? PORT_VKP_NEAR : apart <= 4 ? PORT_VKP_SMALL : PORT_VKP_FAR]++;
					if (apart <= 4 && port_close_map && row < PORT_CLOSE_SIDE && column < PORT_CLOSE_SIDE &&
						(port_close_map[(size_t)row * PORT_CLOSE_SIDE + column] & PORT_CLOSE_BLEND))
						port_vk_pixel_count[apart <= 1 ? PORT_VKP_NEAR_BLENDED : PORT_VKP_SMALL_BLENDED]++;
				}
			}
		}
		/* a few pixels a step apart: about one in ten thousand at most */
		if (pixels && !image->depth && !far && pixels <= (unsigned long)image->width * image->height / 10000 + 1)
		{
			if (port_target_counts.frames_near++ < 8)
				fprintf(stderr, "graphics: check: frame %lu: %lu pixels of the colour image are one step from the "
					"device's memory in a byte (blended colours), first at %lu, %lu\n", port_graphics.swaps + 1, pixels,
					first_column, first_row);
		}
		/* more pixels, each a step apart at most: the pixel stage's
		   filtered texels and weighed coordinates, which the two
		   rasterisers work out each in its own single-precision way */
		else if (pixels && !image->depth && !far)
		{
			if (port_vk_pixel_count[PORT_VKP_FRAMES_ONE_STEP]++ < 8)
				fprintf(stderr, "graphics: check: frame %lu: %lu pixels of the colour image are one step from the "
					"device's memory in a byte at most (the pixel stage's filtered and weighed colours), first at "
					"%lu, %lu\n", port_graphics.swaps + 1, pixels, first_column, first_row);
		}
		/* depths one step apart at most, the stencils the same */
		else if (pixels && image->depth && !far)
		{
			if (port_vk_pixel_count[PORT_VKP_DEPTH_ONE_STEP]++ < 8)
				fprintf(stderr, "graphics: check: frame %lu: %lu depths of the depth and stencil image are one step "
					"from the device's memory at most, the stencils the same (the depth from 1/w), first at %lu, %lu\n",
					port_graphics.swaps + 1, pixels, first_column, first_row);
		}
		else if (pixels && ((*different)++ < 8 || *different % 25 == 0))   /* the first few, then now and then */
		{
			fprintf(stderr, "graphics: check: frame %lu: the %s image differs from the device's memory in %lu pixels, "
				"first at %lu, %lu: %08lx against %08lx", port_graphics.swaps + 1,
				image->depth ? "depth and stencil" : "colour", pixels, first_column, first_row,
				(unsigned long)first_drawn, (unsigned long)first_kept);
			if (!image->depth)
				fprintf(stderr, "; most apart (%d steps in a byte) at %lu, %lu: %08lx against %08lx", most,
					most_column, most_row, (unsigned long)most_drawn, (unsigned long)most_kept);
			else
				fprintf(stderr, "; %lu depths more than a step apart (%lu where the alpha test was within a step of its "
					"reference, %lu at the near plane's test, %lu at the far plane, %lu at a depth test a step apart, "
					"%lu where the alpha test was within four steps, %lu none of these), %lu stencils apart; most "
					"apart (%ld depth steps) at %lu, %lu: %08lx against %08lx", depths_far, far_by[0], far_by[1],
					far_by[2], far_by[3], far_by[4], far_by[5], stencils_apart, depth_most, most_column, most_row,
					(unsigned long)most_drawn, (unsigned long)most_kept);
			fprintf(stderr, "\n");
		}
	}
	free(composed);
	/* the blend marks are read by the colour image's check (before the
	   depth buffer's, graphics_target.c): cleared after it */
	if (!image->depth && port_close_map)
		for (row = 0; row < image->height && row < PORT_CLOSE_SIDE; row++)
			for (column = 0; column < image->width && column < PORT_CLOSE_SIDE; column++)
				port_close_map[(size_t)row * PORT_CLOSE_SIDE + column] &= (unsigned char)~PORT_CLOSE_BLEND;
	/* the close calls are a frame's: the depth buffer's check has read
	   them. How many of the buffer's pixels carried each mark is counted
	   first: a mark that many pixels carry says little of one pixel */
	if (image->depth && port_close_map)
	{
		static const unsigned char mark[5] = { PORT_CLOSE_ALPHA, PORT_CLOSE_CLIP, PORT_CLOSE_FAR, PORT_CLOSE_DEPTH,
			PORT_CLOSE_ALPHA_FOUR };
		for (row = 0; row < image->height && row < PORT_CLOSE_SIDE; row++)
			for (column = 0; column < image->width && column < PORT_CLOSE_SIDE; column++)
			{
				unsigned bits = port_close_map[(size_t)row * PORT_CLOSE_SIDE + column];
				int m;
				for (m = 0; bits && m < 5; m++)
					if (bits & mark[m])
						port_vk_pixel_count[PORT_VKP_MARK_ALPHA + m]++;
			}
		memset(port_close_map, 0, (size_t)PORT_CLOSE_SIDE * PORT_CLOSE_SIDE);
	}
	/* a line now and then, for a run that is stopped from outside */
	if (!image->depth && (port_target_counts.frames_checked == 1 || port_target_counts.frames_checked % 600 == 0))
		fprintf(stderr, "graphics: check: %lu frames compared with the device's memory byte for byte, %lu different, "
			"%lu one step apart in a few blended pixels, %lu one step apart at most in more\n",
			port_target_counts.frames_checked, port_target_counts.frames_different, port_target_counts.frames_near,
			port_vk_pixel_count[PORT_VKP_FRAMES_ONE_STEP]);
}

/* the image whose memory holds this physical address (round 351: the one
   over the memory now, not a parked one) */
static struct port_vulkan_image *port_vk_image_at(DWORD physical)
{
	int i;
	for (i = 0; i < PORT_VULKAN_IMAGES; i++)
	{
		struct port_vulkan_image *image = &port_vulkan_images[i];
		if (image->used && !image->parked && physical >= image->physical &&
			physical - image->physical < image->pitch * image->height)
			return image;
	}
	return NULL;
}

/* the images over any of the memory from physical on, BYTES of it (a
   texture's whole span, a container's): each that is newer than the memory
   comes to the memory, and with written the memory counts as newer from here
   on. A texture's first byte alone does not tell: a cube map's later faces,
   its levels and a larger texture may each lie over a target of their own.
   0 when a copy failed */
static int port_vk_copy_back(struct port_vulkan_image *image, int why);
static void port_vk_back_kind_count(int what, struct port_vulkan_image const *held, struct port_sampler const *s,
	DWORD mask);
static int port_vk_images_to_memory(DWORD physical, DWORD bytes, int why, int written, struct port_sampler const *s)
{
	int i;
	for (i = 0; i < PORT_VULKAN_IMAGES; i++)
	{
		struct port_vulkan_image *image = &port_vulkan_images[i];
		if (!image->used || image->parked || image->shadow ||
			(physical >= image->physical ? physical - image->physical >= image->pitch * image->height :
			image->physical - physical >= bytes))
			continue;
		if (image->image_newer)
		{
			if (s)
				port_vk_back_kind_count(why, image, s, 0);
			if (!port_vk_copy_back(image, why))
				return 0;
			image->image_newer = 0;
		}
		if (written)
			image->memory_newer = 1;
	}
	return 1;
}

static int port_vk_go_off(char const *what)
{
	if (port_vulkan_state > 0)
	{
		/* round 376: a device that is lost may first be seen by something
		   it does not make: asked, with a wait the copies need anyway */
		char const *waited;
		VkResult result = port_vk_wait_idle(NULL, &waited);
		if (result == VK_ERROR_DEVICE_LOST || result == VK_TIMEOUT)
			return port_vk_broke(result, what);
		port_vk_images_to_memory(0, 0xffffffffu, PORT_DOWNLOAD_RETIRED, 0, NULL);
		port_vk_carry_access(0, 0xffffffffu);
		/* round 379 (lane 15's reading): for want of memory it is not for
		   good. (The copies may have found the device lost themselves) */
		if (port_vk_short && port_vulkan_state > 0)
			return port_vk_broke(VK_ERROR_OUT_OF_DEVICE_MEMORY, what);
	}
	return port_vulkan_fail(what);
}

/* ---- the carry buffer (round 351; the section "targets that share
   memory" above) ---- */

/* the buffer, made when an image is first parked with pixels to carry */
static int port_vk_carry_ready(void)
{
	if (!port_vk_carries)
		return 0;
	if (port_vk_carry_state == 0)
	{
		port_vk_carry_state = port_vk_host_buffer_of(PORT_VULKAN_CARRY_BYTES,
			VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
			VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT |
			VK_MEMORY_PROPERTY_HOST_CACHED_BIT, &port_vk_carry, &port_vk_carry_memory, &port_vk_carry_bytes) ? 1 : -1;
		if (port_vk_carry_state < 0)
			port_graphics_note("graphics: no buffer for the pixels of targets that share memory: they go through the "
				"memory, with a wait");
	}
	return port_vk_carry_state > 0;
}

/* whether an image's pixels can be carried: a colour image whose rows lie
   in the memory with no bytes between them, within the buffer */
static int port_vk_carriable(struct port_vulkan_image const *image)
{
	return !image->depth && !image->swizzled && !image->shadow && image->pitch == image->width * 4 &&
		image->physical < PORT_VULKAN_CARRY_BYTES &&
		(uint64_t)image->pitch * image->height <= PORT_VULKAN_CARRY_BYTES - image->physical;
}

/* the carried bytes come to the memory and are carried no longer, once
   the host device has finished (a wait): those of every range that
   touches start to end, or (OUTSIDE set) of every range that does not;
   1 when done */
static int port_vk_carry_settle(DWORD start, DWORD end, int outside)
{
	int i, any = 0;
	/* round 354: the carried bytes go to the memory after every queued
	   software draw (graphics.h's port_raster_wait), as do the image's
	   rows below, and the memory is read for an image or a texture only
	   then */
	port_raster_wait(PORT_STEP_BACKEND);
	for (i = 0; i < port_vk_carried.count; i++)
		if ((port_vk_carried.at[i].start < end && start < port_vk_carried.at[i].end) != (outside != 0))
			any = 1;
	if (!any)
		return 1;
	port_time_enter(PORT_TIME_MEMORY);
	if (!port_vk_flush(PORT_DRAIN_CARRIED))
	{
		port_time_leave();
		return 0;
	}
	for (i = 0; i < port_vk_carried.count;)
	{
		struct port_vk_range r = port_vk_carried.at[i];
		if ((r.start < end && start < r.end) != (outside != 0))
		{
			memcpy(port_video_pointer(r.start), port_vk_carry_bytes + r.start, r.end - r.start);
			port_vk_carried.at[i] = port_vk_carried.at[--port_vk_carried.count];
		}
		else
			i++;
	}
	/* round 357: the memory changed (graphics.h's port_memory_changes) */
	port_memory_changes();
	port_time_leave();
	port_vk_carry_count[PORT_CARRY_SETTLED]++;
	return 1;
}

/* the game is about to read or write its memory from physical on, BYTES
   of it: the carried bytes there come to the memory first */
static int port_vk_carry_access(DWORD physical, DWORD bytes)
{
	DWORD end = bytes > 0xffffffffu - physical ? 0xffffffffu : physical + bytes;
	return !port_vk_carried.count || port_vk_carry_settle(physical, end, 0);
}

/* an image's pixels come to the memory (a wait), counted by what asked;
   whatever was carried within its memory is older and is dropped */
static int port_vk_copy_back(struct port_vulkan_image *image, int why)
{
	DWORD end = image->physical + image->pitch * image->height;
	/* room for a range cut in two: the other ranges go to the memory first */
	if (port_vk_carried.count >= PORT_VULKAN_RANGES - 1 && !port_vk_carry_settle(image->physical, end, 1))
		return 0;
	if (!port_vk_download_memory(image))
		return 0;
	port_vk_ranges_remove(&port_vk_carried, image->physical, end);
	port_target_counts.downloads++;
	if (why >= 0 && why < PORT_DOWNLOAD_REASONS)
		port_target_counts.downloads_by[why]++;
	return 1;
}

/* an image is parked: another target comes over its memory. What it drew
   goes into the carry buffer where the memory has it (recorded: no wait),
   or, for an image that cannot be carried, back to the memory */
/* round 353: the copies back by kind (below, with the texture reads) */
static void port_vk_back_kind_retired(struct port_vulkan_image const *image, struct port_target const *target);
static int port_vk_depth_carry(struct port_vulkan_image *image);
static int port_vk_swizzled_carry(struct port_vulkan_image *image);
static void port_vk_dc_barrier(VkFlags source_stage, VkFlags source_access, VkFlags target_stage,
	VkFlags target_access);

static void port_vk_image_park(struct port_vulkan_image *image, struct port_target const *target)
{
	DWORD end = image->physical + image->pitch * image->height;
	if (image->image_newer && port_vulkan_state > 0)
	{
		VkBufferImageCopy region;
		if (port_vk_carriable(image) && port_vk_carry_ready() && port_vk_begin() &&
			port_vk_ranges_add(&port_vk_carried, image->physical, end))
		{
			port_vk_layout(image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
			port_vk_copy_region(image, &region);
			region.bufferOffset = image->physical;
			port_time_count(PORT_COUNT_COPIES);
			port_vk_close_pass();
			/* after what earlier commands did with the buffer's bytes */
			port_vk_dc_barrier(VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
				VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
			vkCmdCopyImageToBuffer(port_vk_commands, image->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, port_vk_carry, 1,
				&region);
			port_vk_carry_busy_add(image->physical, end);
			port_vk_carry_count[PORT_CARRY_PARKED]++;
		}
		/* (a depth image's words, and a swizzled target's in its order) */
		else if (!port_vk_depth_carry(image) && !port_vk_swizzled_carry(image))
		{
			port_vk_back_kind_retired(image, target);
			port_vk_copy_back(image, PORT_DOWNLOAD_RETIRED);
		}
		image->image_newer = 0;
	}
	image->parked = 1;
	image->memory_newer = 1;
}

/* an image filled over carried bytes: its bytes that are not carried go
   from the memory into the buffer (once no command recorded still reads
   or writes them there), then the buffer's bytes go to the image, in the
   image's own rows */
static int port_vk_carry_gaps(DWORD start, DWORD end)
{
	DWORD at = start;
	while (at < end)
	{
		DWORD gap_end = end;
		int i, carried = 0;
		for (i = 0; i < port_vk_carried.count && !carried; i++)
		{
			struct port_vk_range r = port_vk_carried.at[i];
			if (r.start <= at && at < r.end)
			{
				at = r.end;
				carried = 1;
			}
			else if (r.start > at && r.start < gap_end)
				gap_end = r.start;
		}
		if (carried)
			continue;
		if ((port_vk_carry_all_busy || port_vk_ranges_touch(&port_vk_carry_busy, at, gap_end)) && !port_vk_flush(PORT_DRAIN_CARRIED))
			return 0;
		memcpy(port_vk_carry_bytes + at, port_video_pointer(at), gap_end - at);
		at = gap_end;
	}
	return 1;
}

static int port_vk_upload_carried(struct port_vulkan_image *image)
{
	DWORD start = image->physical, end = start + image->pitch * image->height;
	VkBufferImageCopy region;
	if (!port_vk_carry_gaps(start, end))
		return 0;
	if (!port_vk_begin())
		return 0;
	port_vk_layout(image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	port_vk_copy_region(image, &region);
	region.bufferOffset = start;
	port_time_count(PORT_COUNT_COPIES);
	port_vk_close_pass();
	/* after the copies into the buffer that carried them there */
	port_vk_dc_barrier(VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
		VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT);
	vkCmdCopyBufferToImage(port_vk_commands, port_vk_carry, image->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
		&region);
	port_vk_carry_busy_add(start, end);
	image->memory_newer = 0;
	port_target_counts.uploads++;
	port_vk_carry_count[PORT_CARRY_FILLED]++;
	return 1;
}

/* an image leaves the table while its memory stays: the memory gets the
   pixels first when the image's are newer (why: another target over its
   memory, or room in the table) */
static void port_vk_image_retire(struct port_vulkan_image *image, int why)
{
	if (image->image_newer && !image->parked && port_vulkan_state > 0)
		port_vk_copy_back(image, why);
	port_vk_image_destroy(image);
}

/* the image of a target: the one over its memory when it has the target's
   shape; one of another shape or overlapping it is retired first, and
   when the table is full the one unused for longest is */
static struct port_vulkan_image *port_vk_image_of(struct port_target const *target, int create)
{
	struct port_vulkan_image *slot = NULL, *oldest = NULL, *parked = NULL, *oldest_parked = NULL;
	DWORD end = target->physical + target->pitch * target->height;
	int i;
	for (i = 0; i < PORT_VULKAN_IMAGES; i++)
	{
		struct port_vulkan_image *image = &port_vulkan_images[i];
		if (!image->used)
		{
			if (!slot)
				slot = image;
			continue;
		}
		if (image->physical == target->physical && image->width == target->width &&
			image->height == target->height && image->pitch == target->pitch && image->depth == target->depth &&
			image->swizzled == target->swizzled)
		{
			if (!image->parked)
			{
				image->used_at = ++port_vulkan_clock;
				return image;
			}
			/* round 351: this target's own image, parked while another
			   target was over its memory */
			parked = image;
			continue;
		}
		if (image->parked)
		{
			if (!oldest_parked || image->used_at < oldest_parked->used_at)
				oldest_parked = image;
			continue;
		}
		if (create && image->physical < end && target->physical < image->physical + image->pitch * image->height)
		{
			if (port_vk_carries && port_vulkan_state > 0)
			{
				/* round 351: it stays, parked; what it drew is carried
				   on (port_vk_image_park) */
				port_vk_image_park(image, target);
				if (!oldest_parked || image->used_at < oldest_parked->used_at)
					oldest_parked = image;
				continue;
			}
			if (image->image_newer && !image->parked && port_vulkan_state > 0)
				port_vk_back_kind_retired(image, target);
			port_vk_image_retire(image, PORT_DOWNLOAD_RETIRED);
			if (!slot)
				slot = image;
			continue;
		}
		if (!oldest || image->used_at < oldest->used_at)
			oldest = image;
	}
	if (!create || port_vulkan_state <= 0)
		return NULL;
	if (parked)
	{
		/* taken up again: it is filled anew before its first use, from
		   the memory and what is carried there */
		parked->parked = 0;
		parked->image_newer = 0;
		parked->memory_newer = 1;
		parked->used_at = ++port_vulkan_clock;
		port_vk_carry_count[PORT_CARRY_REUSED]++;
		return parked;
	}
	if (!slot)
	{
		/* a parked image holds nothing: the one unused for longest goes
		   first; with none, the image unused for longest */
		if (oldest_parked)
			oldest = oldest_parked;
		port_vk_image_retire(oldest, PORT_DOWNLOAD_ROOM);
		slot = oldest;
	}
	if (!port_vk_image_create(slot, target))
	{
		port_vk_image_destroy(slot);
		port_vk_go_off(target->depth ? "an image for the depth buffer could not be made" :
			"an image for a colour target could not be made");
		return NULL;
	}
	slot->used_at = ++port_vulkan_clock;
	return slot;
}

/* ---- what the target layer asks for ---- */

int port_vulkan_clear(struct port_target const *target, DWORD x, DWORD y, DWORD width, DWORD height, D3DCOLOR color)
{
	struct port_vulkan_image *image;
	int done = 0;
	pthread_mutex_lock(&port_vulkan_lock);
	image = port_vulkan_state > 0 ? port_vk_image_of(target, 1) : NULL;
	/* round 351: a clear of all of an image not filled yet: nothing of
	   what the memory or the carry buffer holds for it would be left, so
	   it is not filled */
	if (image && image->memory_newer && !image->shadow && port_vk_carries && x == 0 && y == 0 &&
		width == image->width && height == image->height)
	{
		image->memory_newer = 0;
		port_vk_carry_count[PORT_CARRY_CLEARED]++;
	}
	if (image && port_vk_bring_memory(image) && port_vk_begin())
	{
		if (width && height)
		{
			VkRenderPassBeginInfo pass;
			VkClearAttachment attachment;
			VkClearRect rectangle;
			port_vk_layout(image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
			memset(&pass, 0, sizeof(pass));
			pass.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
			pass.renderPass = port_vk_render_pass;
			pass.framebuffer = image->framebuffer;
			pass.renderArea.extent.width = image->width;
			pass.renderArea.extent.height = image->height;
			/* the colour word's bytes as the image's channels: each byte
			   over 255 comes back as that byte */
			memset(&attachment, 0, sizeof(attachment));
			attachment.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
			attachment.clearValue.color.float32[0] = (float)((color >> 16) & 0xff) / 255.0f;
			attachment.clearValue.color.float32[1] = (float)((color >> 8) & 0xff) / 255.0f;
			attachment.clearValue.color.float32[2] = (float)(color & 0xff) / 255.0f;
			attachment.clearValue.color.float32[3] = (float)(color >> 24) / 255.0f;
			memset(&rectangle, 0, sizeof(rectangle));
			rectangle.rect.offset.x = (int32_t)x;
			rectangle.rect.offset.y = (int32_t)y;
			rectangle.rect.extent.width = width;
			rectangle.rect.extent.height = height;
			rectangle.layerCount = 1;
			port_vk_close_pass();
			port_time_pass((uint64_t)pass.framebuffer);
			vkCmdBeginRenderPass(port_vk_commands, &pass, VK_SUBPASS_CONTENTS_INLINE);
			vkCmdClearAttachments(port_vk_commands, 1, &attachment, 1, &rectangle);
			vkCmdEndRenderPass(port_vk_commands);
			if (image->shadow)
			{
				/* the check: the caller does the same clear in the memory,
				   so the copy of the memory gets it too and the two stay
				   in step */
				DWORD row, column;
				for (row = y; row < y + height; row++)
				{
					DWORD *pixels = (DWORD *)(image->shadow + (size_t)row * image->pitch) + x;
					for (column = 0; column < width; column++)
						pixels[column] = color;
				}
			}
			else
				image->image_newer = 1;
		}
		done = image->shadow ? 2 : 1;
	}
	pthread_mutex_unlock(&port_vulkan_lock);
	return done;
}

int port_vulkan_clear_depth(struct port_target const *target, DWORD x, DWORD y, DWORD width, DWORD height,
	DWORD aspects, DWORD word)
{
	struct port_vulkan_image *image;
	int done = 0;
	pthread_mutex_lock(&port_vulkan_lock);
	image = port_vulkan_state > 0 && port_vk_depth_format && target->depth ? port_vk_image_of(target, 1) : NULL;
	/* round 351: as for a colour image, when the clear writes all of the
	   depths and the stencils */
	if (image && image->memory_newer && !image->shadow && port_vk_carries && x == 0 && y == 0 &&
		width == image->width && height == image->height && (aspects & 3) == 3)
	{
		image->memory_newer = 0;
		port_vk_carry_count[PORT_CARRY_CLEARED]++;
	}
	if (image && port_vk_bring_memory(image) && port_vk_begin())
	{
		if (width && height && (aspects & 3))
		{
			VkRenderPassBeginInfo pass;
			VkClearAttachment attachment;
			VkClearRect rectangle;
			port_vk_layout(image, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);
			memset(&pass, 0, sizeof(pass));
			pass.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
			pass.renderPass = port_vk_depth_pass;
			pass.framebuffer = image->framebuffer;
			pass.renderArea.extent.width = image->width;
			pass.renderArea.extent.height = image->height;
			/* the word's 24-bit depth as the fraction the depth buffer
			   holds for it (port_vulkan_depth_fraction: the shaders' own
			   for the word), and its stencil byte; each part alone keeps
			   the other */
			memset(&attachment, 0, sizeof(attachment));
			attachment.aspectMask = ((aspects & 1) ? VK_IMAGE_ASPECT_DEPTH_BIT : 0) |
				((aspects & 2) ? VK_IMAGE_ASPECT_STENCIL_BIT : 0);
			attachment.clearValue.depthStencil.depth = port_vulkan_depth_fraction(word >> 8, port_vk_depth_float);
			attachment.clearValue.depthStencil.stencil = word & 0xffu;
			memset(&rectangle, 0, sizeof(rectangle));
			rectangle.rect.offset.x = (int32_t)x;
			rectangle.rect.offset.y = (int32_t)y;
			rectangle.rect.extent.width = width;
			rectangle.rect.extent.height = height;
			rectangle.layerCount = 1;
			port_vk_close_pass();
			port_time_pass((uint64_t)pass.framebuffer);
			vkCmdBeginRenderPass(port_vk_commands, &pass, VK_SUBPASS_CONTENTS_INLINE);
			vkCmdClearAttachments(port_vk_commands, 1, &attachment, 1, &rectangle);
			vkCmdEndRenderPass(port_vk_commands);
			if (image->shadow)
			{
				/* the check: the caller clears the memory too; the copy of
				   the memory gets the same */
				DWORD mask = ((aspects & 1) ? 0xffffff00u : 0) | ((aspects & 2) ? 0xffu : 0), row, column;
				for (row = y; row < y + height; row++)
				{
					DWORD *words = (DWORD *)(image->shadow + (size_t)row * image->pitch) + x;
					for (column = 0; column < width; column++)
						words[column] = (words[column] & ~mask) | (word & mask);
				}
			}
			else
				image->image_newer = 1;
		}
		done = image->shadow ? 2 : 1;
	}
	pthread_mutex_unlock(&port_vulkan_lock);
	return done;
}

/* ---- drawing ---- */

/* The shaders, SPIR-V words written here from the public SPIR-V
   specification (version 1.0, the Shader capability, the logical
   addressing and GLSL450 memory model every Vulkan device takes). Each
   instruction is its word count and operation code in one word, then its
   operands; the ids are numbered by hand:
   1 the void type, 2 a function type returning it, 3 the 32-bit float,
   4 a vector of four of them, 5 and 6 pointers to such a vector as an
   input and an output, 7 the entry function, 8 its first block,
   9 and 10 the inputs, 11 and 12 the outputs, 13 and 14 loaded values
   (the fragment shader adds 15 and 16, constants, and 17, a result). */
#define PORT_SPIRV_OP(words, code) (((uint32_t)(words) << 16) | (code))
#define PORT_SPIRV_MAIN 0x6e69616du     /* "main", then a zero word ends it */

/* the header and the declarations both shaders share, after their
   entry point and decorations */
#define PORT_SPIRV_HEADER(bound) 0x07230203u, 0x00010000u, 0u, (bound), 0u, \
	PORT_SPIRV_OP(2, 17), 1,              /* the Shader capability */ \
	PORT_SPIRV_OP(3, 14), 0, 1           /* logical addressing, GLSL450 memory */
#define PORT_SPIRV_TYPES \
	PORT_SPIRV_OP(2, 19), 1,              /* 1: void */ \
	PORT_SPIRV_OP(3, 33), 2, 1,           /* 2: a function returning 1 */ \
	PORT_SPIRV_OP(3, 22), 3, 32,          /* 3: a 32-bit float */ \
	PORT_SPIRV_OP(4, 23), 4, 3, 4,        /* 4: four of them */ \
	PORT_SPIRV_OP(4, 32), 5, 1, 4,        /* 5: an input pointer to 4 */ \
	PORT_SPIRV_OP(4, 32), 6, 3, 4         /* 6: an output pointer to 4 */

/* the vertex shader: input 0 (the place, already where the device puts the
   window: see port_vulkan_draw) to the position, input 1 (the colour) to
   output 0, unweighted by depth */
static uint32_t const port_spirv_vertex[] = {
	PORT_SPIRV_HEADER(15),
	PORT_SPIRV_OP(9, 15), 0, 7, PORT_SPIRV_MAIN, 0, 9, 10, 11, 12,   /* entry point: vertex, 7, its variables */
	PORT_SPIRV_OP(4, 71), 9, 30, 0,       /* 9 at location 0 */
	PORT_SPIRV_OP(4, 71), 10, 30, 1,      /* 10 at location 1 */
	PORT_SPIRV_OP(4, 71), 11, 11, 0,      /* 11 is the built-in position */
	PORT_SPIRV_OP(4, 71), 12, 30, 0,      /* 12 at location 0 */
	PORT_SPIRV_OP(3, 71), 12, 13,         /* 12 not weighted by depth */
	PORT_SPIRV_TYPES,
	PORT_SPIRV_OP(4, 59), 5, 9, 1,        /* the variables: 9 and 10 inputs */
	PORT_SPIRV_OP(4, 59), 5, 10, 1,
	PORT_SPIRV_OP(4, 59), 6, 11, 3,       /* 11 and 12 outputs */
	PORT_SPIRV_OP(4, 59), 6, 12, 3,
	PORT_SPIRV_OP(5, 54), 1, 7, 0, 2,     /* function 7 */
	PORT_SPIRV_OP(2, 248), 8,             /* block 8 */
	PORT_SPIRV_OP(4, 61), 4, 13, 9,       /* 13 = load 9 */
	PORT_SPIRV_OP(3, 62), 11, 13,         /* store 13 in 11 */
	PORT_SPIRV_OP(4, 61), 4, 14, 10,      /* 14 = load 10 */
	PORT_SPIRV_OP(3, 62), 12, 14,         /* store 14 in 12 */
	PORT_SPIRV_OP(1, 253),                /* return */
	PORT_SPIRV_OP(1, 56)                  /* the function ends */
};

/* the fragment shader: input 0 (the colour, unweighted by depth) less
   PORT_RASTER_NUDGE in each part (15, made a vector 16) to output 0, the
   image */
static uint32_t const port_spirv_fragment[] = {
	PORT_SPIRV_HEADER(18),
	PORT_SPIRV_OP(7, 15), 4, 7, PORT_SPIRV_MAIN, 0, 9, 10,   /* entry point: fragment, 7, its variables */
	PORT_SPIRV_OP(3, 16), 7, 7,           /* the window's origin at its upper left */
	PORT_SPIRV_OP(4, 71), 9, 30, 0,       /* 9 at location 0 */
	PORT_SPIRV_OP(3, 71), 9, 13,          /* 9 not weighted by depth */
	PORT_SPIRV_OP(4, 71), 10, 30, 0,      /* 10 at location 0 */
	PORT_SPIRV_OP(3, 71), 17, 42,         /* 17 a step of its own */
	PORT_SPIRV_TYPES,
	PORT_SPIRV_OP(4, 43), 3, 15, PORT_RASTER_NUDGE_BITS,   /* 15: the nudge, a float */
	PORT_SPIRV_OP(7, 44), 4, 16, 15, 15, 15, 15,           /* 16: four of it */
	PORT_SPIRV_OP(4, 59), 5, 9, 1,        /* 9 an input */
	PORT_SPIRV_OP(4, 59), 6, 10, 3,       /* 10 an output */
	PORT_SPIRV_OP(5, 54), 1, 7, 0, 2,     /* function 7 */
	PORT_SPIRV_OP(2, 248), 8,             /* block 8 */
	PORT_SPIRV_OP(4, 61), 4, 13, 9,       /* 13 = load 9 */
	PORT_SPIRV_OP(5, 131), 4, 17, 13, 16, /* 17 = 13 less 16 */
	PORT_SPIRV_OP(3, 62), 10, 17,         /* store 17 in 10 */
	PORT_SPIRV_OP(1, 253),
	PORT_SPIRV_OP(1, 56)
};

static int port_vk_shader(uint32_t const *words, size_t bytes, VkShaderModule *out)
{
	VkShaderModuleCreateInfo info;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
	info.codeSize = bytes;
	info.pCode = words;
	{
		int made;
		/* round 349: the pipelines' time (graphics_time.c) */
		port_time_enter(PORT_TIME_PIPELINE);
		made = vkCreateShaderModule(port_vk_device, &info, NULL, out) == VK_SUCCESS;
		port_time_leave();
		return made;
	}
}

/* the shaders, the layout and the corners' buffer, the first time a draw
   needs them */
static int port_vk_drawing_ready(void)
{
	VkPipelineLayoutCreateInfo layout_info;
	VkBufferCreateInfo buffer_info;
	VkMemoryRequirements requirements;
	void *mapped = NULL;
	if (port_vk_drawing)
		return port_vk_drawing > 0;
	port_vk_drawing = -1;
	if (!port_vk_shader(port_spirv_vertex, sizeof(port_spirv_vertex), &port_vk_vertex_shader) ||
		!port_vk_shader(port_spirv_fragment, sizeof(port_spirv_fragment), &port_vk_fragment_shader))
		return port_vk_go_off("the host device did not take the port's shaders");
	memset(&layout_info, 0, sizeof(layout_info));
	layout_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
	if (vkCreatePipelineLayout(port_vk_device, &layout_info, NULL, &port_vk_pipeline_layout) != VK_SUCCESS)
		return port_vk_go_off("no pipeline layout");
	memset(&buffer_info, 0, sizeof(buffer_info));
	buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
	buffer_info.size = (VkDeviceSize)PORT_VULKAN_VERTEX_BYTES * PORT_VULKAN_SUBMITS;   /* round 351: a part a buffer */
	/* the pixel stage's fragment shaders read a triangle's corners back
	   from it as a storage buffer */
	buffer_info.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
	buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
	if (vkCreateBuffer(port_vk_device, &buffer_info, NULL, &port_vk_vertex_buffer) != VK_SUCCESS)
		return port_vk_go_off("no buffer for the corners");
	vkGetBufferMemoryRequirements(port_vk_device, port_vk_vertex_buffer, &requirements);
	if ((!port_vk_allocate_written(&requirements, &port_vk_vertex_memory) &&
			!port_vk_allocate(&requirements, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
				&port_vk_vertex_memory)) ||
		vkBindBufferMemory(port_vk_device, port_vk_vertex_buffer, port_vk_vertex_memory, 0) != VK_SUCCESS ||
		vkMapMemory(port_vk_device, port_vk_vertex_memory, 0, (VkDeviceSize)PORT_VULKAN_VERTEX_BYTES * PORT_VULKAN_SUBMITS,
			0, &mapped) != VK_SUCCESS ||
		!mapped)
		return port_vk_go_off("no memory for the corners");
	port_vk_vertex_floats = mapped;
	port_vk_vertex_used = 0;
	port_vk_drawing = 1;
	return 1;
}

/* ---- the driver's finished code, kept for the next start ----

   Every pipeline is asked for with the interface's cache object. The driver
   looks there first and puts what it had to compile there, and the bytes it
   gives for the object at the end of this run are what the next one's
   object begins with (graphics_code.c has the file, and which bytes are
   given back at all). So a second start waits for no compiler, whichever
   shapes are made ahead and whichever are not.

   The bytes are asked for and written on a thread of their own, some
   seconds after a pipeline was made and once more when the device goes:
   asking for them may take the driver a while, and they are megabytes. The
   thread is begun by the first pipeline after which the object holds more
   than its head. The driver that draws on the processor keeps its code in a
   folder of its own and gives the object nothing (port_code_folder), so
   there no thread is begun and no file written.

   The interface lets the object be used by several threads at once. */
#ifndef PORT_VK_CODE_REST                /* (a test's build has shorter ones) */
#define PORT_VK_CODE_REST 20000          /* milliseconds from a pipeline to the writing of its code */
#endif
#define PORT_VK_CODE_TRIES 16            /* the pipelines after which an object without a word is looked at again */
static VkPipelineCache port_vk_code;
static struct port_code_card port_vk_code_card;
static pthread_mutex_t port_vk_code_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t port_vk_code_signal = PTHREAD_COND_INITIALIZER;
static pthread_t port_vk_code_thread;
static int port_vk_code_runs;            /* the thread: 0 none, 1 begun, 2 there is none to be had; */
static int port_vk_code_ends;            /* it is to end: 1 with what is not written yet, 2 without */
static int port_vk_code_alive;
static unsigned long port_vk_code_made, port_vk_code_kept;   /* pipelines made, and of them those whose code is written */
static size_t port_vk_code_size;         /* the object's bytes when they were last asked for (the thread's) */
/* for the notes: the bytes this run began with, those written last, how often */
static unsigned long port_vk_code_counts[3];

void port_vulkan_code_counts(unsigned long counts[3])
{
	pthread_mutex_lock(&port_vk_code_lock);
	memcpy(counts, port_vk_code_counts, sizeof(port_vk_code_counts));
	pthread_mutex_unlock(&port_vk_code_lock);
}

static void port_vk_code_open(void)
{
	static port_vk_physical_device_properties properties;
	VkPipelineCacheCreateInfo info;
	void *bytes;
	size_t size;
	port_vk_code = VK_NULL_HANDLE;
	if (!port_code_wanted())
		return;
	memset(&properties, 0, sizeof(properties));
	vkGetPhysicalDeviceProperties(port_vk_physical, &properties);
	port_vk_code_card.vendor = properties.vendorID;
	port_vk_code_card.device = properties.deviceID;
	port_vk_code_card.driver = properties.driverVersion;
	memcpy(port_vk_code_card.mark, properties.pipelineCacheUUID, sizeof(port_vk_code_card.mark));
	bytes = port_code_read(&port_vk_code_card, &size);
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO;
	info.initialDataSize = size;
	info.pInitialData = bytes;
	if (vkCreatePipelineCache(port_vk_device, &info, NULL, &port_vk_code) != VK_SUCCESS)
	{
		/* (the driver has no use for them, or no memory: from nothing) */
		info.initialDataSize = size = 0;
		info.pInitialData = NULL;
		if (vkCreatePipelineCache(port_vk_device, &info, NULL, &port_vk_code) != VK_SUCCESS)
			port_vk_code = VK_NULL_HANDLE;
	}
	free(bytes);
	port_vk_code_counts[0] = (unsigned long)size;
	port_vk_code_made = port_vk_code_kept = 0;
	port_vk_code_size = size;
	port_vk_code_runs = port_vk_code_ends = 0;
}

/* the object's bytes to the file. An object only grows, by what earlier
   versions of the port and other settings asked for too: when it has come past
   the file's most the file goes, and the next start begins from nothing with
   what it needs itself. Should that alone be too much, as much is kept as
   there is room for: the interface says that this is whole for the driver
   too */
static void port_vk_code_write(void)
{
	size_t size = 0;
	void *bytes;
	VkResult got;
	if (vkGetPipelineCacheData(port_vk_device, port_vk_code, &size, NULL) != VK_SUCCESS || !size)
		return;
	/* (as many as before: every pipeline since was found there) */
	if (size == port_vk_code_size)
		return;
	port_vk_code_size = size;
	if (size > PORT_CODE_BYTES && port_vk_code_counts[0])
	{
		port_code_forget();
		return;
	}
	/* (some room more: another thread may be adding to it) */
	size = size + size / 16 < PORT_CODE_BYTES ? size + size / 16 : PORT_CODE_BYTES;
	bytes = malloc(size);
	if (!bytes)
		return;
	got = vkGetPipelineCacheData(port_vk_device, port_vk_code, &size, bytes);
	if ((got == VK_SUCCESS || got == VK_INCOMPLETE) && port_code_write(&port_vk_code_card, bytes, size))
	{
		pthread_mutex_lock(&port_vk_code_lock);
		port_vk_code_counts[1] = (unsigned long)size;
		port_vk_code_counts[2]++;
		pthread_mutex_unlock(&port_vk_code_lock);
	}
	free(bytes);
}

static void *port_vk_code_main(void *unused)
{
	(void)unused;
	pthread_mutex_lock(&port_vk_code_lock);
	for (;;)
	{
		struct timespec until;
		while (!port_vk_code_ends && port_vk_code_made == port_vk_code_kept)
			pthread_cond_wait(&port_vk_code_signal, &port_vk_code_lock);
		/* (the others that a level brings come right behind the first) */
		clock_gettime(CLOCK_MONOTONIC, &until);
		until.tv_sec += PORT_VK_CODE_REST / 1000;
		until.tv_nsec += PORT_VK_CODE_REST % 1000 * 1000000;
		if (until.tv_nsec >= 1000000000)
		{
			until.tv_nsec -= 1000000000;
			until.tv_sec++;
		}
		while (!port_vk_code_ends &&
			pthread_cond_clockwait(&port_vk_code_signal, &port_vk_code_lock, CLOCK_MONOTONIC, &until) == 0)
		{
		}
		if (port_vk_code_ends == 2 || port_vk_code_made == port_vk_code_kept)
			break;
		port_vk_code_kept = port_vk_code_made;
		pthread_mutex_unlock(&port_vk_code_lock);
		port_vk_code_write();
		pthread_mutex_lock(&port_vk_code_lock);
	}
	pthread_mutex_unlock(&port_vk_code_lock);
	__atomic_store_n(&port_vk_code_alive, 0, __ATOMIC_RELEASE);
	return NULL;
}

/* a pipeline was made with the object (any thread) */
static void port_vk_code_more(void)
{
	size_t size = 0;
	if (!port_vk_code)
		return;
	pthread_mutex_lock(&port_vk_code_lock);
	if (!port_vk_code_ends)
	{
		port_vk_code_made++;
		if (!port_vk_code_runs && port_vk_code_made <= PORT_VK_CODE_TRIES &&
			vkGetPipelineCacheData(port_vk_device, port_vk_code, &size, NULL) == VK_SUCCESS &&
			size > PORT_CODE_DRIVER_HEAD)
		{
			port_vk_code_alive = 1;
			port_vk_code_runs = pthread_create(&port_vk_code_thread, NULL, port_vk_code_main, NULL) == 0 ? 1 : 2;
		}
		if (port_vk_code_runs == 1 && port_vk_code_made == port_vk_code_kept + 1)
			pthread_cond_signal(&port_vk_code_signal);
	}
	pthread_mutex_unlock(&port_vk_code_lock);
}

/* the device goes: what is not written yet is written, but not what a device
   that was lost or hangs has to say; one that hangs may keep the thread, which
   is then left where it is, as those that make shapes (port_vk_shapes_stop) */
static void port_vk_code_close(void)
{
	pthread_mutex_lock(&port_vk_code_lock);
	port_vk_code_ends = port_vk_lost || port_vk_hung ? 2 : 1;
	pthread_cond_signal(&port_vk_code_signal);
	pthread_mutex_unlock(&port_vk_code_lock);
	if (port_vk_code_runs == 1)
	{
		struct timespec const rest = { 0, 5000000 };
		int i;
		for (i = 0; port_vk_hung && __atomic_load_n(&port_vk_code_alive, __ATOMIC_ACQUIRE) && i < 400; i++)
			nanosleep(&rest, NULL);
		if (port_vk_hung && __atomic_load_n(&port_vk_code_alive, __ATOMIC_ACQUIRE))
		{
			port_vk_hung = 2;
			pthread_detach(port_vk_code_thread);
		}
		else
			pthread_join(port_vk_code_thread, NULL);
	}
	port_vk_code_runs = 0;
	if (port_vk_code)
		vkDestroyPipelineCache(port_vk_device, port_vk_code, NULL);
	port_vk_code = VK_NULL_HANDLE;
}

#ifdef __APPLE__
/* MoltenVK holds one lock of the cache object over a shader's whole compile, so the threads that make shapes ahead
   took turns, and a draw waited behind all of them. Such a thread first makes its pipeline with no object, which
   runs beside the others and leaves the compiled code in Metal's own cache; the second making, with the object (for
   the file), then finds it there and holds the lock for a moment only. HALO2_PORT_MAC_WARM=0: without */
static __thread int port_vk_code_none;
static int port_vk_mac_warm(void)
{
	static int wanted = -1;
	if (wanted < 0)
	{
		char const *v = getenv("HALO2_PORT_MAC_WARM");
		wanted = !(v && v[0] == '0' && !v[1]);
	}
	return wanted;
}
#endif

/* a pipeline: the two shaders, the layout, the number of four-float
   vectors each corner has (each an input at its own location, in order),
   the blend and the colour parts written (the device's bits: red 1, green
   2, blue 4, alpha 8), the depth and stencil tests (NULL on the colour
   pass), the pass, and whether the blend colour and the stencil's masks
   and reference are set per draw; 1 when the host device made it */
static int port_vk_make_lost;            /* round 379: one said that the device is lost */
static int port_vk_make_pipeline_with(VkShaderModule vertex, VkShaderModule fragment, VkPipelineLayout layout,
	uint32_t vectors, VkPipelineColorBlendAttachmentState const *blend_state,
	VkPipelineDepthStencilStateCreateInfo const *depth_state, VkRenderPass pass, int per_draw, VkPipeline *out)
{
	VkResult made;
	VkPipelineShaderStageCreateInfo stages[2];
	VkVertexInputBindingDescription binding;
	VkVertexInputAttributeDescription attributes[PORT_VULKAN_CORNER_VECTORS];
	VkPipelineVertexInputStateCreateInfo input;
	VkPipelineInputAssemblyStateCreateInfo assembly;
	VkPipelineViewportStateCreateInfo viewport;
	VkPipelineRasterizationStateCreateInfo raster;
	VkPipelineMultisampleStateCreateInfo multisample;
	VkPipelineColorBlendAttachmentState blend_attachment;
	VkPipelineColorBlendStateCreateInfo blend;
	VkPipelineDynamicStateCreateInfo dynamic;
	VkGraphicsPipelineCreateInfo info;
	static uint32_t const dynamic_states[6] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR,
		VK_DYNAMIC_STATE_BLEND_CONSTANTS, VK_DYNAMIC_STATE_STENCIL_COMPARE_MASK, VK_DYNAMIC_STATE_STENCIL_WRITE_MASK,
		VK_DYNAMIC_STATE_STENCIL_REFERENCE };
	uint32_t i;
	memset(stages, 0, sizeof(stages));
	for (i = 0; i < 2; i++)
	{
		stages[i].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
		stages[i].pName = "main";
	}
	stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
	stages[0].module = vertex;
	stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
	stages[1].module = fragment;
	if (vectors > PORT_VULKAN_CORNER_VECTORS)
		vectors = PORT_VULKAN_CORNER_VECTORS;
	binding.binding = 0;
	binding.stride = vectors * 4 * sizeof(float);
	binding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
	for (i = 0; i < vectors; i++)
	{
		attributes[i].location = i;
		attributes[i].binding = 0;
		attributes[i].format = VK_FORMAT_R32G32B32A32_SFLOAT;
		attributes[i].offset = i * 4 * sizeof(float);
	}
	memset(&input, 0, sizeof(input));
	input.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
	/* round 354: none for the pixel stage's pipelines (0 vectors: the
	   vertex shader reads the corners' buffer) */
	input.vertexBindingDescriptionCount = vectors ? 1 : 0;
	input.pVertexBindingDescriptions = vectors ? &binding : NULL;
	input.vertexAttributeDescriptionCount = vectors;
	input.pVertexAttributeDescriptions = vectors ? attributes : NULL;
	memset(&assembly, 0, sizeof(assembly));
	assembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
	assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
	memset(&viewport, 0, sizeof(viewport));
	viewport.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
	viewport.viewportCount = 1;
	viewport.scissorCount = 1;
	memset(&raster, 0, sizeof(raster));
	raster.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
	raster.polygonMode = VK_POLYGON_MODE_FILL;
	raster.cullMode = VK_CULL_MODE_NONE;
	raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
	raster.lineWidth = 1.0f;
	memset(&multisample, 0, sizeof(multisample));
	multisample.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
	multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
	blend_attachment = *blend_state;
	memset(&blend, 0, sizeof(blend));
	blend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
	blend.logicOp = VK_LOGIC_OP_COPY;
	if (port_vk_blend_reads && pass != port_vk_depth_pass)
		blend.flags = VK_PIPELINE_COLOR_BLEND_STATE_CREATE_RASTERIZATION_ORDER_ATTACHMENT_ACCESS_BIT_EXT;
	/* the depth buffer's pass has no colour attachment (round 346: the
	   draws that write no colour) */
	blend.attachmentCount = pass == port_vk_depth_pass ? 0 : 1;
	blend.pAttachments = &blend_attachment;
	memset(&dynamic, 0, sizeof(dynamic));
	dynamic.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
	dynamic.dynamicStateCount = per_draw ? 6 : 2;
	dynamic.pDynamicStates = dynamic_states;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
	info.stageCount = 2;
	info.pStages = stages;
	info.pVertexInputState = &input;
	info.pInputAssemblyState = &assembly;
	info.pViewportState = &viewport;
	info.pRasterizationState = &raster;
	info.pMultisampleState = &multisample;
	info.pDepthStencilState = depth_state;
	info.pColorBlendState = &blend;
	info.pDynamicState = &dynamic;
	info.layout = layout;
	info.renderPass = pass;
	info.basePipelineIndex = -1;
#ifdef __APPLE__
	made = vkCreateGraphicsPipelines(port_vk_device, port_vk_code_none ? VK_NULL_HANDLE : port_vk_code, 1, &info, NULL,
		out);
#else
	made = vkCreateGraphicsPipelines(port_vk_device, port_vk_code, 1, &info, NULL, out);
#endif
	if (made != VK_SUCCESS)
	{
		*out = VK_NULL_HANDLE;
		/* (round 379: for the threads that make them ahead) */
		if (made == VK_ERROR_DEVICE_LOST)
			__atomic_store_n(&port_vk_make_lost, 1, __ATOMIC_RELAXED);
		return 0;
	}
#ifdef __APPLE__
	if (port_vk_code_none)
		return 1;
#endif
	port_vk_code_more();
	return 1;
}

/* a pipeline on the colour pass with no blend, writing the colour parts
   the mask names */
static int port_vk_make_pipeline(VkShaderModule vertex, VkShaderModule fragment, VkPipelineLayout layout,
	uint32_t vectors, VkFlags write, VkPipeline *out)
{
	VkPipelineColorBlendAttachmentState blend_state;
	int made;
	memset(&blend_state, 0, sizeof(blend_state));
	blend_state.colorWriteMask = write & 15;
	/* round 349: the pipelines' time (graphics_time.c) */
	port_time_enter(PORT_TIME_PIPELINE);
	made = port_vk_make_pipeline_with(vertex, fragment, layout, vectors, &blend_state, NULL, port_vk_render_pass, 0,
		out);
	port_time_leave();
	return made;
}

/* the pipeline that writes the colour parts the mask names (the device's
   bits: red 1, green 2, blue 4, alpha 8) */
static VkPipeline port_vk_pipeline(VkFlags write)
{
	write &= 15;
	if (port_vk_pipelines[write])
		return port_vk_pipelines[write];
	if (!port_vk_make_pipeline(port_vk_vertex_shader, port_vk_fragment_shader, port_vk_pipeline_layout, 2, write,
			&port_vk_pipelines[write]))
		port_vk_go_off("the host device did not make the drawing pipeline");
	return port_vk_pipelines[write];
}

/* ---- the pixel stage's shaders (graphics_shader.c) ----

   Each shape of pixel stage the game draws with (struct port_shader_key)
   is made into a fragment shader and a pipeline once, with the vertex
   shader that passes a corner's eleven vectors on and a layout of the
   textures (bindings 0 to 3) and the uniform buffer (binding 4): a
   draw of the pixel stage is made with these (port_vulkan_pixel_draw). */

/* round 372: room for 2048, before 512: with the texel reads' state in the
   key (port_vk_fixed_of) a map makes about 200 shapes where it made about
   130, none is let go, and a shape past the room is left to the software
   path for the rest of the run. As many as pipelines are kept at most, each
   of which may have one of its own */
#define PORT_VULKAN_SHADERS 4096
struct port_vulkan_shader
{
	struct port_shader_key key;
	VkShaderModule module;
	int made;
	int pipelines;                       /* round 377: those made of it; given back with the last */
	int gone;                            /* given back: the entry is free, its number kept */
};
static struct port_vulkan_shader *port_vk_shaders;
static int port_vk_shader_count;
static int port_vk_shaders_gone;         /* the free entries among them */
/* round 357 (lane 2's request 7 of its round 242): the shapes' and the
   pipelines' tables are searched at every draw. Each entry's key is
   compared whole (memcmp) only with a key of the same hash, which is
   kept beside the table in an array of its own (port_vk_key_hash): the
   entry found is the same, since no two entries hold the same key. The
   counts: lookups, entries passed by their hash, keys compared whole
   (port_vulkan_lookup_counts) */
static uint32_t port_vk_shader_hashes[PORT_VULKAN_SHADERS];
static unsigned long long port_vk_lookups[3];

/* a key's hash: its 32-bit words one after another (the keys are words) */
static uint32_t port_vk_key_hash(void const *key, size_t size)
{
	unsigned char const *bytes = (unsigned char const *)key;
	uint32_t hash = 2166136261u, word;
	size_t i;
	for (i = 0; i + 4 <= size; i += 4)
	{
		memcpy(&word, bytes + i, 4);
		hash = (hash ^ word) * 16777619u;
		hash ^= hash >> 13;
	}
	for (; i < size; i++)
		hash = (hash ^ bytes[i]) * 16777619u;
	return hash;
}
static unsigned long port_vk_shaders_made, port_vk_shaders_refused, port_vk_shaders_over;
/* of the shapes made, those that weigh a pixel's parts themselves, and
   those that blend the pixel with the target's themselves */
static unsigned long port_vk_shaders_weighing, port_vk_shaders_blending;
static unsigned long port_vk_shaders_depth_reading;   /* round 355: those with the early depth test */
static VkShaderModule port_vk_pixel_vertex;
static VkDescriptorSetLayout port_vk_pixel_set_layout;
static VkPipelineLayout port_vk_pixel_layout;
static int port_vk_pixel_ready;          /* 0 not tried yet, 1 ready, -1 failed */

static int port_vk_pixel_start(void)
{
	VkDescriptorSetLayoutBinding bindings[PORT_TEXTURE_STAGES + 4];
	VkDescriptorSetLayoutCreateInfo set_info;
	VkPipelineLayoutCreateInfo layout_info;
	uint32_t *words, i;
	size_t count = 0;
	int taken;
	if (port_vk_pixel_ready)
		return port_vk_pixel_ready > 0;
	port_vk_pixel_ready = -1;
	port_vk_shaders = calloc(PORT_VULKAN_SHADERS, sizeof(*port_vk_shaders));
	words = port_shader_vertex(&count);
	if (!port_vk_shaders || !words)
	{
		free(words);
		return 0;
	}
	taken = port_vk_shader(words, count * sizeof(uint32_t), &port_vk_pixel_vertex);
	free(words);
	if (!taken)
		return 0;
	memset(bindings, 0, sizeof(bindings));
	/* the four textures, the uniform buffer, the corners' buffer, the
	   target's colour image as an input attachment (binding 6, read by the
	   shaders that blend themselves). Round 352 (lane 2's request): the
	   uniform buffer and the corners' buffer are the vertex shader's too,
	   so it can read a triangle's corners and work out what is the
	   triangle's once a vertex rather than at every pixel (a vertex
	   shader reading a storage buffer asks no feature of the host).
	   Round 355: the depth buffer's depth part as an input attachment too
	   (binding 7, read by the shaders with the early depth test) */
	for (i = 0; i <= PORT_TEXTURE_STAGES + 3; i++)
	{
		bindings[i].binding = i;
		bindings[i].descriptorType = i < PORT_TEXTURE_STAGES ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER :
			i == PORT_TEXTURE_STAGES ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER :
			i == PORT_TEXTURE_STAGES + 1 ? VK_DESCRIPTOR_TYPE_STORAGE_BUFFER : VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT;
		bindings[i].descriptorCount = 1;
		bindings[i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
		if (i == PORT_TEXTURE_STAGES || i == PORT_TEXTURE_STAGES + 1)
			bindings[i].stageFlags |= VK_SHADER_STAGE_VERTEX_BIT;
	}
	memset(&set_info, 0, sizeof(set_info));
	set_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
	set_info.bindingCount = PORT_TEXTURE_STAGES + 4;
	set_info.pBindings = bindings;
	if (vkCreateDescriptorSetLayout(port_vk_device, &set_info, NULL, &port_vk_pixel_set_layout) != VK_SUCCESS)
		return 0;
	memset(&layout_info, 0, sizeof(layout_info));
	layout_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
	layout_info.setLayoutCount = 1;
	layout_info.pSetLayouts = &port_vk_pixel_set_layout;
	if (vkCreatePipelineLayout(port_vk_device, &layout_info, NULL, &port_vk_pixel_layout) != VK_SUCCESS)
		return 0;
	port_vk_pixel_ready = 1;
	return 1;
}

static uint32_t port_vk_stencil_operation(DWORD operation);

/* round 355: the draw's depth compare function where its shader may test
   the depth early (struct port_shader_key's depth_read), else 0. The
   shader works out its own depth (on z or on w); the draw is in the pass
   with the colour image (depth_pass: a draw that writes no colour is in
   the depth buffer's pass alone, which has no input attachment); the
   host device reads the depth attachment in order; the function is one
   the test can fail a pixel under (less, equal, less or equal, greater,
   greater or equal: never, not equal and always have none); and a pixel
   that fails the depth test leaves the stencil as it was (the stencil
   test off, or keep when it fails and when the depth test fails, as
   port_vk_stencil_operation maps them), since a pixel the shader leaves
   out changes no stencil */
static DWORD port_vk_depth_read_of(struct port_pixel_state const *state, int depth_pass)
{
	DWORD function = state->depth_function;
	if (!port_vk_depth_reads || !depth_pass || !(state->depth == 1 || state->depth == 2) ||
		!(function >= 0x201 && function <= 0x206 && function != 0x205))
		return 0;
	if (state->stencil && (port_vk_stencil_operation(state->stencil_fail) != VK_STENCIL_OP_KEEP ||
		port_vk_stencil_operation(state->stencil_depth_fail) != VK_STENCIL_OP_KEEP))
		return 0;
	return function;
}

/* the shape's key but for what its textures settle (port_vk_fixed_of).
   depth_pass: the draw is in the pass with the colour image and the depth
   buffer's (round 355, port_vk_depth_read_of) */
static void port_vk_key_of(struct port_pixel_state const *state, int depth_pass, struct port_shader_key *key)
{
	port_shader_key_of(state, key);
	key->weigh = port_vk_weigh;
	key->wide_integers = port_vk_wide_integers;
	key->first_lane = (DWORD)port_vk_first_lane;
	key->depth_read = port_vk_depth_read_of(state, depth_pass);
	if (port_vk_blend_reads && state->blend)
	{
		key->blend = 1;
		key->blend_source = state->source_factor;
		key->blend_destination = state->destination_factor;
		key->blend_operation = state->operation;
	}
}

/* round 372: what a draw settles of a stage's texel reads, for the shape's
   key (graphics.h's PORT_FIXED_ bits): the numbers port_vk_pixel_uniforms
   writes for the stage that are flags or modes and not sizes. bytes: the
   stage reads an image of bytes; fours: the divisors of the image of fours
   it reads, or NULL. What the read never looks at is left out
   (one level: the mip filter, the bias and the rest; no volume: the third
   address mode; a volume: whether its sizes are powers of two; a cube
   map's faces always clamp), so that two draws whose shaders would be the
   same have the same key. A read under mode 2 is a volume's, all three of
   its address modes its own, also where the texture is a flat one (one
   slice).
   HALO2_PORT_VULKAN_FIXED_STATE: unset or 1, so; 0, the shaders read all
   of it from the uniform buffer, as before. -1 not read yet */
static int port_vk_fixed_state = -1;

/* round 380: open shapes alone (port_vk_open_shape): a draw's own shape
   leaves the levels' numbers to the uniform buffer, and no pipeline is made
   for each state its bitmaps were in. So where the processor draws, whose
   driver keeps several megabytes of the program's addresses for a pipeline
   and does not give all of them back; a card has the shorter shaders.
   Nor does a settled one take over there once the bitmaps have kept one
   state for a while: three quarters of the draws had one then, and a frame
   took 2% less of the processor's time, for a fifth more pipelines. The open
   one could not go for it, as most were soon needed again.
   HALO2_PORT_VULKAN_OPEN_SHAPES: 1 and 0, so on either */
static int port_vk_open_only;
static void port_vk_fixed_state_read(void)
{
	char const *v = getenv("HALO2_PORT_VULKAN_FIXED_STATE"), *open = getenv("HALO2_PORT_VULKAN_OPEN_SHAPES");
	port_vk_fixed_state = !(v && v[0] == '0' && !v[1]);
	port_vk_open_only = open && (*open == '0' || *open == '1') ? *open == '1' : port_vk_processor;
}

static DWORD port_vk_fixed_address(DWORD mode)
{
	return mode == 1 || mode == 2 || mode == 4 ? mode : 3;
}

static int port_vk_fixed_power(DWORD size)
{
	return !(size & (size - 1)) && size < 65536;
}

/* a flat texture read at the stage's own coordinates: the most reads a
   pixel takes along its slant (graphics_pixel.c's port_pixel_spreads) */
static DWORD port_vk_spread_of(struct port_sampler const *s, DWORD mode)
{
	return mode == 1 && s->on && !s->cube && !s->volume && s->format != PORT_SHADOW_FORMAT ? port_sampler_spread(s) : 1;
}

static DWORD port_vk_fixed_of(struct port_sampler const *s, DWORD mode, int shadow, int bytes, float const *fours)
{
	int cube = mode == 3 || mode == 11 || mode == 12, volume = mode == 2 && !shadow;
	float numbers[8];
	DWORD fixed = (port_vk_spread_of(s, mode) - 1u) << PORT_FIXED_SPREAD;
	if (!port_vk_fixed_state)
		return fixed;
	fixed |= PORT_FIXED_SET;
	port_stage_lod_numbers(s, numbers);
	if (s->mag_filter == D3DTEXF_LINEAR)
		fixed |= PORT_FIXED_MAG_LINEAR;
	if (s->min_filter == D3DTEXF_LINEAR)
		fixed |= PORT_FIXED_MIN_LINEAR;
	if (bytes)
		fixed |= PORT_FIXED_BYTES;
	if (fours)
	{
		DWORD kind = 0, k;
		for (k = 0; k < 4; k++)
			if (fours[0] == port_four_divisors[k][0] && fours[1] == port_four_divisors[k][1] &&
				fours[2] == port_four_divisors[k][2] && fours[3] == port_four_divisors[k][3])
				kind = k;
		fixed |= PORT_FIXED_FOURS | kind << PORT_FIXED_DIVISORS;
	}
	if (!cube)
	{
		if (s->linear)
			fixed |= PORT_FIXED_TEXELS;
		if (!volume && port_vk_fixed_power(s->width) && port_vk_fixed_power(s->height))
			fixed |= PORT_FIXED_POWERS;
		fixed |= port_vk_fixed_address(s->address_u) << PORT_FIXED_ADDRESS_U;
		fixed |= port_vk_fixed_address(s->address_v) << PORT_FIXED_ADDRESS_V;
	}
	if (volume)
		fixed |= port_vk_fixed_address(s->address_w) << PORT_FIXED_ADDRESS_W;
	if (numbers[3] == 0.0f && numbers[4] == 0.0f)
		fixed |= PORT_FIXED_ONE_LEVEL;
	if (numbers[2] == 0.0f)
		fixed |= PORT_FIXED_NO_BIAS;
	if (numbers[5] > 0.5f)
		fixed |= PORT_FIXED_MIP_READS;
	if (numbers[6] > 0.5f)
		fixed |= PORT_FIXED_HELD;
	if (numbers[7] > 0.5f)
		fixed |= PORT_FIXED_MIP_LINEAR;
	/* one level and one filter: the level of detail is not looked at
	   (port_read_ids), nor is anything it is made of */
	if ((fixed & PORT_FIXED_ONE_LEVEL) &&
		!(fixed & PORT_FIXED_MAG_LINEAR) == !(fixed & PORT_FIXED_MIN_LINEAR))
		fixed = (fixed & ~(PORT_FIXED_MIP_READS | PORT_FIXED_HELD | PORT_FIXED_MIP_LINEAR)) | PORT_FIXED_NO_BIAS;
	return port_vk_open_only ? (fixed & ~PORT_FIXED_LEVELS) | PORT_FIXED_LEVELS_OPEN : fixed;
}

/* round 373: the stipple pattern the game has set (D3DDevice_SetStipple:
   32 rows of 32 pixels), as the shaders of a shape with key->stipple read
   it: each row's bits turned round, so that a column's bit is its number.
   1 where the draw goes through it: the stipple on (D3DRS_STIPPLEENABLE)
   and a hole in the pattern. The game keeps it on for the whole of its
   objects' draws, nearly all of them under the pattern with no hole
   (opacity_mask_for_value of an opacity of 1), which are drawn as without it. The
   pattern is read when the draw is made, as the software path reads it
   (graphics_raster.c, lane 2's round 259, whose rule it is) */
static int port_vk_stipple_of(DWORD rows[32])
{
	DWORD const *pattern = port_graphics.stipple;
	DWORD all = ~(DWORD)0;
	int k;
	if (!pattern || !D3D__RenderState[D3DRS_STIPPLEENABLE])
		return 0;
	for (k = 0; k < 32; k++)
		all &= pattern[k];
	if (all == ~(DWORD)0)
		return 0;
	for (k = 0; k < 32; k++)
	{
		DWORD word = pattern[k];
		word = (word >> 1 & 0x55555555u) | (word & 0x55555555u) << 1;
		word = (word >> 2 & 0x33333333u) | (word & 0x33333333u) << 2;
		word = (word >> 4 & 0x0f0f0f0fu) | (word & 0x0f0f0f0fu) << 4;
		rows[k] = __builtin_bswap32(word);
	}
	return 1;
}

/* the draws made through a pattern with a hole */
static unsigned long port_vk_stipple_draws;

unsigned long port_vulkan_stipple_draws(void)
{
	return port_vk_stipple_draws;
}

/* the shape's entry in the table, made the first time (the lock held);
   -1 when the shapes cannot be made or the table is full. Until round 373
   a pipeline was made here too, to see that the host device takes the
   shader, and the draw's own after it (port_vk_pixel_pipeline): nearly
   every shape has one pipeline, so each new shape was made twice. The
   draw's own shows it as well: refused, the draw is the software path's */
static int port_vk_shader_of(struct port_shader_key const *wanted)
{
	struct port_shader_key key = *wanted;
	struct port_vulkan_shader *shader;
	size_t count = 0;
	uint32_t *words, hash;
	int i;
	if (!port_vk_pixel_start())
		return -1;
	hash = port_vk_key_hash(&key, sizeof(key));
	port_vk_lookups[0]++;
	for (i = 0; i < port_vk_shader_count; i++)
	{
		if (port_vk_shader_hashes[i] != hash)
		{
			port_vk_lookups[1]++;
			continue;
		}
		port_vk_lookups[2]++;
		if (!port_vk_shaders[i].gone && !memcmp(&port_vk_shaders[i].key, &key, sizeof(key)))
			return i;
	}
	/* (an entry given back first: the pipelines' keys hold the numbers of
	   the others, so none moves) */
	i = port_vk_shader_count;
	if (port_vk_shaders_gone)
		for (i = 0; !port_vk_shaders[i].gone; i++)
		{
		}
	if (i >= PORT_VULKAN_SHADERS)
	{
		port_vk_shaders_over++;
		return -1;
	}
	/* round 349: the shader's words written: the pipelines' time */
	port_time_enter(PORT_TIME_PIPELINE);
	words = port_shader_fragment(&key, &count);
	port_time_leave();
	shader = &port_vk_shaders[i];
	port_vk_shaders_gone -= shader->gone;
	memset(shader, 0, sizeof(*shader));
	shader->key = key;
	port_vk_shader_hashes[i] = hash;
	shader->made = words && port_vk_shader(words, count * sizeof(uint32_t), &shader->module);
	free(words);
	if (shader->made)
		port_vk_shaders_made++;
	else
		port_vk_shaders_refused++;
	if (shader->made && key.weigh)
		port_vk_shaders_weighing++;
	if (shader->made && key.blend)
		port_vk_shaders_blending++;
	if (shader->made && key.depth_read)
		port_vk_shaders_depth_reading++;
	if (i == port_vk_shader_count)
		port_vk_shader_count++;
	return i;
}

int port_vulkan_pixel_shader(struct port_pixel_state const *state)
{
	int made = 0, i;
	pthread_mutex_lock(&port_vulkan_lock);
	if (port_vulkan_state > 0)
	{
		struct port_shader_key key;
		port_vk_key_of(state, state->depth != 0, &key);
		i = port_vk_shader_of(&key);
		made = i >= 0 && port_vk_shaders[i].made;
	}
	pthread_mutex_unlock(&port_vulkan_lock);
	return made;
}

unsigned long port_vulkan_weighing_shapes(void)
{
	return port_vk_shaders_weighing;
}

unsigned long port_vulkan_blending_shapes(void)
{
	return port_vk_shaders_blending;
}

unsigned long port_vulkan_depth_reading_shapes(void)
{
	return port_vk_shaders_depth_reading;
}

void port_vulkan_shader_counts(unsigned long counts[3])
{
	counts[0] = port_vk_shaders_made;
	counts[1] = port_vk_shaders_refused;
	counts[2] = port_vk_shaders_over;
}

/* the smallest power of two the target fits in: the viewport's half size */
static DWORD port_vk_half_viewport(struct port_target const *target)
{
	DWORD half = 1;
	while (half < target->width || half < target->height)
		half <<= 1;
	return half;
}

static int port_vulkan_draw_timed(struct port_target const *target, struct port_triangle const *triangles, unsigned count,
	DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask);
/* round 353: set while a clear of some channels draws its rectangle
   (port_vulkan_clear_some): no visibility test counts it (the drawing
   thread's alone, as every draw and clear is) */
static int port_vk_clearing;
static unsigned long port_vk_clear_some_count;   /* clears of some channels done so */

/* where the count of draws starts (round 374): 0; watch_test.cpp's own build
   starts it just short of 32 bits, to go past them within its run */
#ifndef PORT_VK_DRAWS_FROM
#define PORT_VK_DRAWS_FROM 0
#endif

/* round 349: the backend's recording of a draw: its time (its textures',
   pipelines', memory's and waits' are parts of their own: graphics_time.c) */
int port_vulkan_draw(struct port_target const *target, struct port_triangle const *triangles, unsigned count,
	DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask)
{
	int done;
	port_time_enter(PORT_TIME_RECORD);
	done = port_vulkan_draw_timed(target, triangles, count, x0, y0, x1, y1, mask);
	port_time_leave();
	return done;
}

static int port_vulkan_draw_timed(struct port_target const *target, struct port_triangle const *triangles, unsigned count,
	DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask)
{
	struct port_vulkan_image *image;
	int done = 0;
	VkFlags write = ((mask & 0x00ff0000u) ? 1u : 0) | ((mask & 0x0000ff00u) ? 2u : 0) | ((mask & 0x000000ffu) ? 4u : 0) |
		((mask & 0xff000000u) ? 8u : 0);
	/* the visibility test the draw counts for (0: none; round 353: none
	   for a clear's rectangle, port_vulkan_clear_some) */
	unsigned long serial = port_vk_clearing ? 0 : port_visibility_serial();
	pthread_mutex_lock(&port_vulkan_lock);
	/* the viewport is at most 4096 wide, which every device takes */
	image = port_vulkan_state > 0 && port_vk_half_viewport(target) <= 2048 ? port_vk_image_of(target, 1) : NULL;
	if (image && (!serial || port_vk_queries_ready()) && port_vk_drawing_ready() && port_vk_pipeline(write) &&
		port_vk_bring_memory(image) && port_vk_begin())
	{
		/* the viewport the guard lines are a pixel inside of (graphics.h):
		   no triangle reaches its edge, so the host device cuts none */
		DWORD half = PORT_HOST_VIEWPORT_HALF;
		float scale = 1.0f / (float)half;
		unsigned first = 0;
		if (x1 > image->width)
			x1 = image->width;
		if (y1 > image->height)
			y1 = image->height;
		while (first < count && x0 < x1 && y0 < y1 && port_vulkan_state > 0)
		{
			size_t room = (port_vk_vertex_limit() - port_vk_vertex_used) / (3 * PORT_VULKAN_CORNER_FLOATS * sizeof(float));
			unsigned some = count - first, t;
			VkRenderPassBeginInfo pass;
			VkViewport view;
			VkRect2D scissor;
			VkDeviceSize offset = PORT_VK_PART * PORT_VULKAN_VERTEX_BYTES + port_vk_vertex_used;
			float *corner;
			int query;
			if (room == 0 || (serial && port_vk_queries_full()))
			{
				/* the queries are used up: the host device finishes what
				   it has; the buffer's part is: the other part (round
				   351, port_vk_ring_turn) */
				if (!(room == 0 ? port_vk_ring_turn() : port_vk_flush(PORT_DRAIN_QUERIES)) || !port_vk_begin())
					break;
				continue;
			}
			if (some > room)
				some = (unsigned)room;
			corner = port_vk_vertex_floats + (PORT_VK_PART * PORT_VULKAN_VERTEX_BYTES + port_vk_vertex_used) / sizeof(float);
			for (t = 0; t < some; t++)
			{
				struct port_triangle const *triangle = &triangles[first + t];
				int i;
				for (i = 0; i < 3; i++, corner += PORT_VULKAN_CORNER_FLOATS)
				{
					/* the window place over the viewport's half size: the
					   device multiplies it back exactly */
					corner[0] = triangle->x[i] * scale;
					corner[1] = triangle->y[i] * scale;
					corner[2] = 0.5f;
					corner[3] = 1.0f;
					memcpy(corner + 4, triangle->color[i], 4 * sizeof(float));
				}
			}
			port_vk_vertex_used += (size_t)some * 3 * PORT_VULKAN_CORNER_FLOATS * sizeof(float);
			port_vk_layout(image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
			query = port_vk_query_reserve(serial);
			memset(&pass, 0, sizeof(pass));
			pass.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
			pass.renderPass = port_vk_render_pass;
			pass.framebuffer = image->framebuffer;
			pass.renderArea.extent.width = image->width;
			pass.renderArea.extent.height = image->height;
			port_vk_draw_pass(&pass);
			port_vk_held_give();   /* round 371 */
			vkCmdBindPipeline(port_vk_commands, VK_PIPELINE_BIND_POINT_GRAPHICS, port_vk_pipeline(write));
			port_vk_state_forget();
			/* centred on the window's corner, twice the half size each way:
			   the device's scale is the half size, its offset 0 */
			view.x = -(float)half;
			view.y = -(float)half;
			view.width = 2.0f * (float)half;
			view.height = 2.0f * (float)half;
			view.minDepth = 0.0f;
			view.maxDepth = 1.0f;
			vkCmdSetViewport(port_vk_commands, 0, 1, &view);
			scissor.offset.x = (int32_t)x0;
			scissor.offset.y = (int32_t)y0;
			scissor.extent.width = x1 - x0;
			scissor.extent.height = y1 - y0;
			vkCmdSetScissor(port_vk_commands, 0, 1, &scissor);
			vkCmdBindVertexBuffers(port_vk_commands, 0, 1, &port_vk_vertex_buffer, &offset);
			if (query >= 0)
				vkCmdBeginQuery(port_vk_commands, port_vk_query_pool, (uint32_t)query,
					port_vk_query_precise ? VK_QUERY_CONTROL_PRECISE_BIT : 0);
			vkCmdDraw(port_vk_commands, some * 3, 1, 0, 0);
			if (query >= 0)
				vkCmdEndQuery(port_vk_commands, port_vk_query_pool, (uint32_t)query);
			first += some;
		}
		if (port_vulkan_state > 0)
		{
			if (image->shadow)
			{
				/* the check: the caller draws the same in the memory, and
				   the kept copy of the memory gets it too */
				struct port_target kept = *target;
				kept.bits = image->shadow;
				port_raster(&kept, triangles, count, x0, y0, x1, y1, mask, NULL);
			}
			else
				image->image_newer = 1;
			done = image->shadow ? 2 : 1;
		}
	}
	pthread_mutex_unlock(&port_vulkan_lock);
	return done;
}

/* round 353: a clear of some channels (mask: the colour word's bytes it
   writes, not all four; graphics_target.c's port_target_clear) on the
   target's image, so its pixels need not come to the memory and go back
   (before, a copy back with a wait each: 138 in round 352's final run).
   The host device's clear writes all four channels, so the rectangle is
   drawn instead: two triangles with the clear's colour through the
   drawing pipeline of that colour write mask (no blend), which keeps the
   other channels. The rectangle's corners are whole pixels and the draw's
   scissor is the rectangle, so it covers the pixels the software clear
   writes and no others; each colour byte goes as the byte over 255, which
   comes back as that byte (as port_vulkan_clear's colour). With the check
   the kept copy of the memory gets the rectangle from the software
   rasteriser (port_vulkan_draw), the same bytes, and the caller clears the
   memory too. Returns as port_vulkan_clear: 0 not done (the backend off,
   or no image), 1 done, 2 done with the check. */
int port_vulkan_clear_some(struct port_target const *target, DWORD x, DWORD y, DWORD width, DWORD height, DWORD mask,
	D3DCOLOR color)
{
	static int on = -1;
	struct port_triangle rectangle[2];
	float colour[4], left = (float)x, top = (float)y, right = (float)(x + width), bottom = (float)(y + height);
	int i, done;
	/* HALO2_PORT_VULKAN_CLEAR_SOME=0: through the memory, as before */
	if (on < 0)
	{
		char const *v = getenv("HALO2_PORT_VULKAN_CLEAR_SOME");
		on = !(v && v[0] == '0' && !v[1]);
	}
	if (!on || port_vulkan_state <= 0)
		return 0;
	if (!width || !height)
		return 1;
	colour[0] = (float)((color >> 16) & 0xff) / 255.0f;
	colour[1] = (float)((color >> 8) & 0xff) / 255.0f;
	colour[2] = (float)(color & 0xff) / 255.0f;
	colour[3] = (float)(color >> 24) / 255.0f;
	memset(rectangle, 0, sizeof(rectangle));
	rectangle[0].x[0] = left, rectangle[0].y[0] = top;
	rectangle[0].x[1] = right, rectangle[0].y[1] = top;
	rectangle[0].x[2] = right, rectangle[0].y[2] = bottom;
	rectangle[1].x[0] = left, rectangle[1].y[0] = top;
	rectangle[1].x[1] = right, rectangle[1].y[1] = bottom;
	rectangle[1].x[2] = left, rectangle[1].y[2] = bottom;
	for (i = 0; i < 3; i++)
	{
		rectangle[0].z[i] = rectangle[1].z[i] = 0.5f;
		rectangle[0].w[i] = rectangle[1].w[i] = 1.0f;
		memcpy(rectangle[0].color[i], colour, sizeof(colour));
		memcpy(rectangle[1].color[i], colour, sizeof(colour));
	}
	port_vk_clearing = 1;
	done = port_vulkan_draw(target, rectangle, 2, x, y, x + width, y + height, mask);
	port_vk_clearing = 0;
	if (done)
	{
		pthread_mutex_lock(&port_vulkan_lock);
		port_vk_clear_some_count++;
		pthread_mutex_unlock(&port_vulkan_lock);
	}
	return done;
}

/* ---- the pixel stage's draws ----

   A draw through the pixel stage (graphics_target.c gives every such draw
   here first while the backend is on) is drawn on the target's image by
   its shape's shader (above), with:
   - its textures as host images: every level of each texture (a cube
     map as six layers, which the shader reads as flat ones: it chooses
     the face and the place itself, as the software path does) as four
     floats a texel, the values the
     software path's texel reader gives (port_sampler_decode), so a point
     read gives the same texel; an image is kept while the bytes it was
     made from stay the same (a hash of them, and of the palette, on every
     draw: the game writes textures through its locks, and draws into
     those that are its render targets);
   - one sampler for every stage (the nearest texel, the edges clamped):
     the fragment shader fetches each texel whole and filters, addresses
     and gives the border colour itself, as the software path's texel
     reader does (graphics_shader.c's texel reads), from each stage's
     size, filters, address modes and border colour in the uniforms.
     Each corner carries its triangle's level of detail on the four stages
     (port_pixel_lods, the number the software path reads the triangle
     at) and its planes of each coordinate over w (the level at a pixel,
     for a triangle that goes into the depth and for the reads whose
     place is worked out at the pixel), and the fragment shader reads
     every texture at that level of
     detail and not at one of the host device's own working out: 0 is the
     magnifying filter on level 0, above 0 the minifying filter on the
     level it names, or on two levels weighed with the linear mip filter;
   - its constants (the program's, the final combiner's, the fog colour,
     the coordinate scales, the alpha reference, the depth clip planes) in
     a uniform buffer slot of its own;
   - the blend, the depth test and the stencil test as the pipeline's
     state, the blend colour and the stencil's reference and masks set for
     the draw; one pipeline per shape and state, made when first needed.
     Since round 342, where the host device reads its colour attachment in
     the order the pixels are drawn (port_vk_blend_reads), the blend is the
     shader's own instead: the colour passes have the colour image as
     their input attachment too, and a shape that blends reads the
     target's pixel and blends it in the software path's steps (the
     host's blend unit rounds in its own);
   - with the depth or the stencil test on, the depth buffer's image
     beside the colour image in one pass; with the depth on w each corner
     carries its triangle's depth plane (port_triangle_depth_plane), from
     which the fragment shader works the pixel's depth as the software
     path does.
   Every draw through the pixel stage comes here, so the depths a later
   equal-depth test compares were all written by one rasteriser. A draw
   the backend cannot take (a shader the host device refused, a texture
   larger than the staging ring, a border colour Vulkan has no fixed one
   for on a host device without the extension or on a view that reads
   its alpha as 1, a target larger than the depth buffer or overlapping
   it) goes to
   the software path as before, counted by its reason. */

#define PORT_VULKAN_TEXTURES 1024                /* round 374: before 256 (port_vk_texture_rooms) */
#define PORT_VULKAN_TEXTURE_BYTES (768u << 20)   /* the texture images together, at most */
/* round 380 (lane 8's round 354): and where the host device is the processor,
   whose memory is the program's own addresses: a level's textures stood at
   the bound above (a texel of an image of fours is 16 bytes), and the
   pipelines beside them took the rest of the 4 GB. Past this one those go
   that no draw has read for ten seconds; what a view does read stays, and
   what a player who turns round reads, up to the bound above (the fourth
   level's textures were 722 MB in round 374: with 384 for all they would be
   made again in every frame) */
#define PORT_VULKAN_TEXTURE_BYTES_PROCESSOR (384u << 20)
#define PORT_VULKAN_STAGING_BYTES (32u << 20)    /* the ring the textures' texels pass through */
#define PORT_VULKAN_SAMPLERS 64
#define PORT_VULKAN_UNIFORM_SLOTS 4096           /* draws between two waits for the host device (round 349:
                                                    4096, was 1024, with the corners' room) */
#define PORT_VULKAN_UNIFORM_SLOT 1024            /* 54 vectors of four floats (graphics_shader.c) and since round
                                                    373 8 of the stipple pattern's rows, rounded up to
                                                    256 bytes, the largest alignment a host may ask of a slot */
#define PORT_VULKAN_PIPELINES 4096       /* round 372: before 2048, as the shapes */
/* round 354: a pixel stage triangle in the corners' buffer: its three
   corners (the place, the two colours, four coordinates, the fog factor,
   one over w, the place as the software path takes it) and its record
   (its four levels of detail, its depth plane or its plane of 1/w, its
   first float, its flag and one over its area, its planes of each
   coordinate over w on the four stages, and (round 346) the window z's
   plane): graphics.h's PORT_PIXEL_TRIANGLE_FLOATS; before, three corners
   of 96 floats, each with the triangle's numbers */
#define PORT_VULKAN_TRIANGLE_FLOATS PORT_PIXEL_TRIANGLE_FLOATS
#if PORT_PIXEL_CORNER_FLOATS % 4 || PORT_PIXEL_RECORD_FLOATS % 4 || \
	PORT_PIXEL_RECORD_Z_PLANE + 4 > PORT_PIXEL_RECORD_FLOATS
#error "a pixel stage triangle's floats are not graphics.h's"
#endif

struct port_vulkan_texture
{
	int used, filled;
	BYTE const *bits;
	DWORD const *palette;
	DWORD format, width, height, pitch, size, face_bytes;
	DWORD levels;                        /* the image's mip levels */
	int kind;                            /* how its texels are read (round 376: one format has kinds of its own,
	                                        some of a pair's parts signed) */
	int cube, swizzled;
	int volume;                          /* a volume (round 343): its slices as layers, depth of them at level 0 */
	DWORD depth;
	uint32_t layers;                     /* the image's layers: 6 a cube map, depth a volume, else 1 */
	uint64_t hash;
	unsigned char *kept;                 /* round 352: a copy of the bytes its image was filled from, which the
	                                        next draw compares with the memory (port_vk_texture_spans) in place
	                                        of the hash, */
	size_t kept_size;                    /* and their count */
	unsigned long compared_epoch;        /* round 357: the memory's epoch at which the kept copy was last found the
	                                        memory's bytes (compared, or filled); 0 none */
	BYTE const *kept_low, *kept_high;    /* round 362: the memory the kept copy was taken from, from the first byte
	                                        of level 0 to past the last level of the last face (palette apart):
	                                        port_vulkan_memory_marked */
	VkImage image;
	VkDeviceMemory memory;
	VkImageView view;
	size_t bytes;
	uint32_t layout;
	uint64_t used_at;                    /* the last draw that read it */
	struct port_vulkan_image *target;    /* a render target's own image, read as it is: the view alone is this
	                                        entry's (image and layout are the target's) */
	int depth_colour;                    /* round 352: an image that holds the depth buffer's words as colour
	                                        bytes, made on the host device (port_vk_depth_colour) */
	int snapshot;                        /* round 351: an image of a render target's format that holds a copy of
	                                        a target, made on the host device for a draw into that target */
	struct port_vulkan_image const *snapshot_of;  /* the target it was last copied from, */
	uint64_t snapshot_at;                /* and the draw it was copied for */
	unsigned long snapshot_changes;      /* round 353: and the target's change stamp then */
	int raw_depths;                      /* round 353: a shadow map's raw depths (a float a texel, read in all
	                                        four parts: port_vk_depth_colour) */
	DWORD texel_bytes;                   /* round 360: a texture's image: 4 bytes a texel (each channel a whole
	                                        number the shaders divide by its divisor), 16 four floats; round
	                                        372: PORT_VK_FOURS four texels' bytes (16 bytes a texel too:
	                                        port_vk_texel_size) */
	float divisors[4];                   /* round 360: each channel's divisor, red first (an image of bytes or
	                                        of fours) */
	unsigned block, block_at, block_units;       /* its image's place where that lies in a block (the block's
	                                        number and one: port_vk_block_take); memory is none then */
};
static struct port_vulkan_texture port_vk_textures[PORT_VULKAN_TEXTURES];
static size_t port_vk_texture_total;
/* round 374: the textures kept. The fourth level reads more than 512
   textures, and with room for 256 some 65 were let go and made anew at
   every frame. HALO2_PORT_VULKAN_TEXTURE_ROOM: how many the backend keeps
   (8 to 1,024; unset, 1,024) and, after a comma, the megabytes of images
   past which those go that no draw has read lately (port_vk_texture_over).
   On a software host device their images lie in the game's own address
   space (about 1 MB each: a texel of an image of fours is 16 bytes); where
   that runs out the textures no draw needs are let go and the memory asked
   for again (port_vk_allocate). The table's
   loops go to port_vk_texture_top, past the last entry used so far. The
   counts for the notes: the most bytes of their images, those let go to
   make room for another */
static int port_vk_texture_top;
static unsigned long long port_vk_room_counts[2];

static size_t port_vk_texture_megabytes;         /* HALO2_PORT_VULKAN_TEXTURE_ROOM's, after its comma */
static int port_vk_texture_rooms(void)
{
	static int rooms = 0;
	if (!rooms)
	{
		char const *v = getenv("HALO2_PORT_VULKAN_TEXTURE_ROOM");
		char const *bytes = v ? strchr(v, ',') : NULL;
		rooms = v && *v ? atoi(v) : PORT_VULKAN_TEXTURES;
		port_vk_texture_megabytes = bytes ? strtoul(bytes + 1, NULL, 10) & 4095 : 0;
		rooms = rooms < 8 ? 8 : rooms > PORT_VULKAN_TEXTURES ? PORT_VULKAN_TEXTURES : rooms;
	}
	return rooms;
}
/* round 352: a texture's bytes compared at each draw with a copy kept from
   its last filling, in place of their hash: unless
   HALO2_PORT_VULKAN_TEXTURE_COMPARE is 0 (the hash, as before round 352).
   The counts: compares, of them that found the bytes changed (the image
   filled again), and textures whose copy could not be made (the hash for
   them) */
static int port_vk_texture_compares = -1;
/* round 357 (lane 2's request 7 of its round 242): HALO2_PORT_VULKAN_TEXTURE_EPOCH: unset or 1, a texture's
   bytes compared with its kept copy once in each of the memory's epochs (graphics.h's port_memory_epoch): a
   draw in the epoch of the last compare or filling takes the image as it is; 0, compared at every draw, as
   before; check, compared at every draw, and the compares the epoch would have left out counted, with those
   that found a change (each a texture the rule would have drawn from old bytes). -1 not read yet */
static int port_vk_texture_epochs = -1;
static unsigned long long port_vk_epoch_counts[3];   /* left out; with the check: would be left out, of them changed */
/* round 360: HALO2_PORT_VULKAN_TEXTURE_BYTES (port_vk_texture_bytes_on, below): 1 textures as images of bytes
   where they are whole numbers, 0 not; -1 not read yet */
static int port_vk_texture_bytes_mode = -1;
/* round 372: HALO2_PORT_VULKAN_TEXTURE_FOURS (port_vk_texture_fours_on, below): unset or 1 textures as images of
   fours where they are whole numbers, 0 not; -1 not read yet */
static int port_vk_texture_fours_mode = -1;
#define PORT_VK_FOURS 0x110u             /* texel_bytes of an image of fours: its low byte the bytes a texel */

static DWORD port_vk_texel_size(DWORD texel_bytes)
{
	return texel_bytes & 0xff;
}
static unsigned long port_vk_compare_count[3];

struct port_vulkan_sampler
{
	VkSampler sampler;
};
static struct port_vulkan_sampler port_vk_sampler_table[PORT_VULKAN_SAMPLERS];
static int port_vk_sampler_count;

/* a pipeline's shape and state */
struct port_vulkan_pipeline_key
{
	int shader;                          /* its entry in port_vk_shaders */
	int pass;                            /* 0 the colour pass, 1 the pass with the depth buffer, 2 the depth
	                                        buffer's pass alone (round 346: no colour written) */
	uint32_t write, blend, source, destination, operation;
	uint32_t depth_test, depth_write, depth_compare;
	uint32_t stencil, stencil_compare, stencil_fail, stencil_depth_fail, stencil_pass;
};
struct port_vulkan_pipeline
{
	struct port_vulkan_pipeline_key key;
	VkPipeline pipeline;
	int made;
	/* round 377: the submission its last draw goes in, and that draw's
	   second and present (port_vk_pipelines_give_back) */
	uint64_t number, second, shown;
	int stands;                          /* round 377: not made yet, its draws use its open shape's (port_vk_pipeline_open) */
	int refused;                         /* round 379: how often the host device did not make it (PORT_VK_REFUSED_MOST) */
	int drawn;                           /* its place in port_vk_drawn and one more; 0 none */
};
static struct port_vulkan_pipeline *port_vk_pipeline_table;
static int port_vk_pipeline_last;        /* the entry the last lookup gave */
static int port_vk_pipeline_count;
/* round 357: the pipelines' keys' hashes (as the shapes', above) */
static uint32_t port_vk_pipeline_hashes[PORT_VULKAN_PIPELINES];

static int port_vk_pixel_drawing;        /* 0 not tried yet, 1 ready, -1 failed */
static VkBuffer port_vk_uniform_buffer;
static VkDeviceMemory port_vk_uniform_memory;
static unsigned char *port_vk_uniform_bytes;
static unsigned port_vk_uniform_used;
static VkDescriptorPool port_vk_descriptor_pools[PORT_VULKAN_SUBMITS];   /* round 351: one for each part */
static VkBuffer port_vk_texture_staging;
static VkDeviceMemory port_vk_texture_staging_memory;
static unsigned char *port_vk_texture_staging_bytes;
static size_t port_vk_texture_staging_used;

/* round 365: each part's descriptor sets kept, one for each uniform slot.
   The host device makes a descriptor set out of memory of its own, mapped
   for that set alone: on the software host device (llvmpipe) a set's
   making mapped a page and the pool's reset unmapped it again, two system
   calls for every draw (map C, round 365's count of the main thread's
   system calls: the maps and unmaps the largest share of its time in the
   kernel). A uniform slot's set is made the first time the slot is used
   and kept: it is written again whenever the slot is (port_vk_pixel_set),
   which is only once the host device has finished the commands that read
   the slot's bytes before, the same point at which the pool was reset
   (a part's slots are taken from the start again only after its command
   buffer's fence, or after the wait for everything). The two buffers'
   descriptors never change for a slot (the slot's own place in the
   uniform buffer, the part's corners), so they are written when the set
   is made alone; the textures and the attachments a draw reads are
   written at every draw. A binding a draw does not write keeps what an
   earlier draw wrote: no shader reads one (graphics_shader.c declares a
   sampler for the stages a shape reads alone, and the attachments are
   written for every shape that reads them), as a newly made set's
   bindings it does not write were never read before.
   HALO2_PORT_VULKAN_SETS_KEPT: unset or 1 so; 0 a set made at every draw
   and the pool reset, as before round 365. -1 not read yet */
static int port_vk_sets_kept = -1;
static VkDescriptorSet port_vk_slot_sets[PORT_VULKAN_SUBMITS][PORT_VULKAN_UNIFORM_SLOTS];
/* for the notes: sets made, sets taken again, pool resets */
static unsigned long long port_vk_set_counts[3];

static int port_vk_sets_kept_asked(void)
{
	if (port_vk_sets_kept < 0)
	{
		char const *v = getenv("HALO2_PORT_VULKAN_SETS_KEPT");
		port_vk_sets_kept = !(v && v[0] == '0' && !v[1]);
	}
	return port_vk_sets_kept;
}

void port_vulkan_set_counts(unsigned long long counts[3])
{
	counts[0] = port_vk_set_counts[0];
	counts[1] = port_vk_set_counts[1];
	counts[2] = port_vk_set_counts[2];
}

static void port_vk_pixel_flushed(void)
{
	int i;
	port_vk_uniform_used = 0;
	port_vk_texture_staging_used = 0;
	/* round 365: kept sets stay (the slots are taken from the start
	   again) */
	if (port_vk_sets_kept_asked())
		return;
	for (i = 0; i < PORT_VULKAN_SUBMITS; i++)
		if (port_vk_descriptor_pools[i])
		{
			vkResetDescriptorPool(port_vk_device, port_vk_descriptor_pools[i], 0);
			port_vk_set_counts[2]++;
		}
}

/* round 351: the other command buffer takes the next commands: its part
   of the uniform slots and of the textures' staging, from the start */
static void port_vk_pixel_part_turned(void)
{
	port_vk_uniform_used = 0;
	port_vk_texture_staging_used = 0;
}

/* and the host device has finished what that buffer last held: the
   part's descriptor sets go */
static void port_vk_pixel_part_free(int part)
{
	/* round 365: kept sets stay */
	if (port_vk_sets_kept_asked())
		return;
	if (port_vk_descriptor_pools[part])
	{
		vkResetDescriptorPool(port_vk_device, port_vk_descriptor_pools[part], 0);
		port_vk_set_counts[2]++;
	}
}

/* a buffer in host memory the host device reads, mapped: host-visible and
   coherent memory; round 363 (lane 8's request of its round 341): with
   first not 0, memory of those kinds is tried first (the window's copy
   buffers ask for cached memory too, port_vk_window_record), and the
   host-visible and coherent kind is taken when there is none */
static int port_vk_host_buffer_of(VkDeviceSize size, VkFlags usage, VkFlags first, VkBuffer *buffer,
	VkDeviceMemory *memory, unsigned char **bytes)
{
	VkBufferCreateInfo info;
	VkMemoryRequirements requirements;
	void *mapped = NULL;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
	info.size = size;
	info.usage = usage;
	info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
	if (vkCreateBuffer(port_vk_device, &info, NULL, buffer) != VK_SUCCESS)
		return 0;
	vkGetBufferMemoryRequirements(port_vk_device, *buffer, &requirements);
	if ((!first || !port_vk_allocate(&requirements, first, memory)) &&
		!port_vk_allocate(&requirements, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
			memory))
		return 0;
	if (vkBindBufferMemory(port_vk_device, *buffer, *memory, 0) != VK_SUCCESS ||
		vkMapMemory(port_vk_device, *memory, 0, size, 0, &mapped) != VK_SUCCESS || !mapped)
		return 0;
	*bytes = mapped;
	return 1;
}

/* a buffer in host-visible and coherent memory (port_vk_host_buffer_of with
   nothing tried first): the carry state, the uniforms and the staging ring */
static int port_vk_host_buffer(VkDeviceSize size, VkFlags usage, VkBuffer *buffer, VkDeviceMemory *memory,
	unsigned char **bytes)
{
	return port_vk_host_buffer_of(size, usage, 0, buffer, memory, bytes);
}

/* what the pixel stage's draws need besides the shapes: the pipelines'
   table, the uniform buffer, the descriptor pool, the textures' staging
   ring and the pass with the depth buffer; the first time a draw needs
   them (the lock held). The textures are images of four floats a texel,
   each texel fetched whole (the shaders filter): a host device that
   cannot read that format leaves the pixel stage to the software path. */
static void port_vk_shapes_begin(void);

static int port_vk_pixel_draw_ready(void)
{
	VkFormatProperties properties;
	VkDescriptorPoolSize sizes[4];
	VkDescriptorPoolCreateInfo pool_info;
	VkFlags wanted = VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
	if (port_vk_pixel_drawing)
		return port_vk_pixel_drawing > 0;
	port_vk_pixel_drawing = -1;
	if (!port_vk_pixel_start() || !port_vk_drawing_ready())
		return 0;
	memset(&properties, 0, sizeof(properties));
	vkGetPhysicalDeviceFormatProperties(port_vk_physical, VK_FORMAT_R32G32B32A32_SFLOAT, &properties);
	if ((properties.optimalTilingFeatures & wanted) != wanted)
	{
		port_graphics_note("graphics: the host device cannot read textures of four floats a texel: the pixel stage "
			"stays in the software path");
		return 0;
	}
	/* round 360: the images of bytes (port_vk_texture_divisors), where
	   the host device reads them; else four floats for every texture */
	memset(&properties, 0, sizeof(properties));
	vkGetPhysicalDeviceFormatProperties(port_vk_physical, VK_FORMAT_R8G8B8A8_UNORM, &properties);
	if ((properties.optimalTilingFeatures & wanted) != wanted)
		port_vk_texture_bytes_mode = 0;
	memset(&properties, 0, sizeof(properties));
	vkGetPhysicalDeviceFormatProperties(port_vk_physical, VK_FORMAT_R32G32B32A32_SINT, &properties);
	if ((properties.optimalTilingFeatures & wanted) != wanted)
		port_vk_texture_fours_mode = 0;
	port_vk_pipeline_table = calloc(PORT_VULKAN_PIPELINES, sizeof(*port_vk_pipeline_table));
	if (!port_vk_pipeline_table ||
		!port_vk_host_buffer((VkDeviceSize)PORT_VULKAN_UNIFORM_SLOTS * PORT_VULKAN_UNIFORM_SLOT * PORT_VULKAN_SUBMITS,
			VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, &port_vk_uniform_buffer, &port_vk_uniform_memory,
			&port_vk_uniform_bytes) ||
		!port_vk_host_buffer((VkDeviceSize)PORT_VULKAN_STAGING_BYTES * PORT_VULKAN_SUBMITS,
			VK_BUFFER_USAGE_TRANSFER_SRC_BIT, &port_vk_texture_staging,
			&port_vk_texture_staging_memory, &port_vk_texture_staging_bytes))
	{
		port_graphics_note("graphics: no room for the pixel stage's buffers: it stays in the software path");
		return 0;
	}
	sizes[0].type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
	sizes[0].descriptorCount = PORT_VULKAN_UNIFORM_SLOTS * PORT_TEXTURE_STAGES;
	sizes[1].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
	sizes[1].descriptorCount = PORT_VULKAN_UNIFORM_SLOTS;
	sizes[2].type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
	sizes[2].descriptorCount = PORT_VULKAN_UNIFORM_SLOTS;
	sizes[3].type = VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT;
	sizes[3].descriptorCount = 2 * PORT_VULKAN_UNIFORM_SLOTS;   /* the colour image's and (round 355) the depth's */
	memset(&pool_info, 0, sizeof(pool_info));
	pool_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
	pool_info.maxSets = PORT_VULKAN_UNIFORM_SLOTS;
	pool_info.poolSizeCount = 4;
	pool_info.pPoolSizes = sizes;
	{
		int part;
		for (part = 0; part < PORT_VULKAN_SUBMITS; part++)
			if (vkCreateDescriptorPool(port_vk_device, &pool_info, NULL, &port_vk_descriptor_pools[part]) != VK_SUCCESS)
			{
				port_graphics_note("graphics: no descriptor pool: the pixel stage stays in the software path");
				return 0;
			}
	}
	if (port_vk_depth_format)
	{
		/* the colour attachment as the colour pass has it, the depth
		   buffer's as the depth pass has it, both kept */
		VkAttachmentDescription attachments[2];
		VkAttachmentReference references[2], inputs[2];
		VkSubpassDescription subpass;
		VkRenderPassCreateInfo pass_info;
		VkSubpassDependency order[2];
		memset(attachments, 0, sizeof(attachments));
		attachments[0].format = VK_FORMAT_B8G8R8A8_UNORM;
		attachments[0].samples = VK_SAMPLE_COUNT_1_BIT;
		attachments[0].loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
		attachments[0].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
		attachments[0].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
		attachments[0].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
		attachments[0].initialLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
		attachments[0].finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
		attachments[1] = attachments[0];
		attachments[1].format = port_vk_depth_format;
		attachments[1].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
		attachments[1].stencilStoreOp = VK_ATTACHMENT_STORE_OP_STORE;
		attachments[1].initialLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
		attachments[1].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
		references[0].attachment = 0;
		references[0].layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
		references[1].attachment = 1;
		references[1].layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
		memset(&subpass, 0, sizeof(subpass));
		subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
		subpass.colorAttachmentCount = 1;
		subpass.pColorAttachments = &references[0];
		subpass.pDepthStencilAttachment = &references[1];
		if (port_vk_blend_reads)
		{
			references[0].layout = VK_IMAGE_LAYOUT_GENERAL;
			subpass.flags = VK_SUBPASS_DESCRIPTION_RASTERIZATION_ORDER_ATTACHMENT_COLOR_ACCESS_BIT_EXT;
			subpass.inputAttachmentCount = 1;
			subpass.pInputAttachments = &references[0];
		}
		/* round 355: with port_vk_depth_reads the depth buffer's image is
		   the second input attachment (the early depth test reads its
		   depth part), read in the order the pixels are drawn; an image
		   both an attachment and an input attachment of a subpass is in
		   the general layout there (the pass moves it there from the
		   depth pass's layout and back, as it does the colour image) */
		if (port_vk_depth_reads)
		{
			references[1].layout = VK_IMAGE_LAYOUT_GENERAL;
			inputs[0] = references[0];
			inputs[1] = references[1];
			subpass.flags |= VK_SUBPASS_DESCRIPTION_RASTERIZATION_ORDER_ATTACHMENT_DEPTH_ACCESS_BIT_EXT;
			subpass.inputAttachmentCount = 2;
			subpass.pInputAttachments = inputs;
		}
		memset(&pass_info, 0, sizeof(pass_info));
		pass_info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
		pass_info.attachmentCount = 2;
		pass_info.pAttachments = attachments;
		pass_info.subpassCount = 1;
		pass_info.pSubpasses = &subpass;
		port_vk_pass_order(&pass_info, order);
		if (vkCreateRenderPass(port_vk_device, &pass_info, NULL, &port_vk_both_pass) != VK_SUCCESS)
			port_vk_both_pass = VK_NULL_HANDLE;
	}
	port_vk_pixel_drawing = 1;
	port_vk_shapes_begin();
	return 1;
}

/* ---- the pixel stage's textures ---- */

/* a hash of bytes, eight at a time. Round 349: in four lanes, each the
   step it was (the bytes' eight-byte words dealt round in turn), folded
   into one at the end, so the host's processor works the lanes side by
   side: a whole-game run spent 4.6% of the drawing thread's time here
   (every texture a draw reads is hashed at each draw), and four lanes
   hash about four times as fast at -O3. Any one word changed still
   changes the hash (each step, and the fold, is one to one in it). */
static uint64_t port_vk_hash(uint64_t hash, unsigned char const *bytes, size_t count)
{
	uint64_t lane[4];
	size_t i;
	int k;
	for (k = 0; k < 4; k++)
		lane[k] = hash ^ (0x9e3779b97f4a7c15ull * (uint64_t)(k + 1));
	for (i = 0; i + 32 <= count; i += 32)
	{
		uint64_t word[4];
		memcpy(word, bytes + i, 32);
		for (k = 0; k < 4; k++)
		{
			lane[k] = (lane[k] ^ word[k]) * 0x100000001b3ull;
			lane[k] ^= lane[k] >> 29;
		}
	}
	for (k = 0; k < 4; k++)
		hash = (hash ^ lane[k]) * 0x100000001b3ull;
	for (; i < count; i++)
		hash = (hash ^ bytes[i]) * 0x100000001b3ull;
	return hash;
}

/* round 372: a texture is let go once the draws that read it are finished,
   where before the host device finished everything given (port_vk_flush).
   The one let go is the one unread for longest, most often for many
   frames: then there is nothing to wait for. used_at is the last draw
   that read it. A draw's commands may go into two submissions (a ring's
   turn between them), so the submission's count of draws begun is
   compared, not its number when the texture was looked up: a draw before
   that count was over when the submission was given. A draw that is not
   (the current one, or one of the commands being recorded) still needs
   everything given and finished. */
static void port_vk_texture_settle(struct port_vulkan_texture const *texture)
{
	int k, last = -1;
	if (texture->used_at < port_vk_draws_given_last)
	{
		port_vk_finished_look();
		for (k = 0; k < PORT_VULKAN_SUBMITS; k++)
			if (port_vk_pending[k] && port_vk_draws_given[k] > texture->used_at &&
				(last < 0 || port_vk_numbers[k] < port_vk_numbers[last]))
				last = k;
		if (last < 0 || port_vk_wait_number(port_vk_numbers[last]))
		{
			port_vk_texture_lets[last < 0 ? 0 : 1]++;
			return;
		}
	}
	port_vk_texture_lets[2]++;
	port_vk_flush(PORT_DRAIN_TEXTURE);
}

/* whether a draw not finished yet may still read the texture, asked of the
   fences anew: a software host device reads an image it let go without a
   complaint, so a wait left out shows in no picture (the last of the
   notes' counts, never above 0) */
static int port_vk_texture_read_yet(struct port_vulkan_texture const *texture)
{
	int k;
	if (port_vk_recording && texture->used_at >= port_vk_draws_given_last)
		return 1;
	for (k = 0; k < PORT_VULKAN_SUBMITS; k++)
		if (port_vk_pending[k] && port_vk_draws_given[k] >= texture->used_at &&
			vkGetFenceStatus(port_vk_device, port_vk_fences[k]) != VK_SUCCESS)
		{
			/* given with the draw in it, or a later one: the first that
			   holds all of it has to be finished */
			int j, whole = 0;
			for (j = 0; j < PORT_VULKAN_SUBMITS; j++)
				whole |= j != k && port_vk_numbers[j] < port_vk_numbers[k] && port_vk_draws_given[j] > texture->used_at;
			if (!whole)
				return 1;
		}
	return 0;
}

/* ---- the textures' memory ----

   A card's driver takes its time over a piece of memory, whatever the size
   (the system has a part in it), and a view with ninety new textures asked
   for ninety of them in a frame. So on a card the textures' images lie in
   blocks, each asked of the driver once, and a texture takes the first run
   of free units that is long enough. A block with nothing left in it goes
   back, but for one, so that a texture made and let go by turns asks for
   nothing. An image of more than a quarter of a block has a piece of its
   own, as everything has where the driver gives no block (the card's memory
   nearly full), and where the processor draws: there a piece costs little,
   and what is let go has to give the program its addresses back at once.
   HALO2_PORT_VULKAN_TEXTURE_BLOCKS: a block's megabytes, 1 to 64; 0, no
   blocks; unset, 32 on a card and 0 where the processor draws */
#define PORT_VK_BLOCKS 64
#define PORT_VK_BLOCK_UNIT 16384u
static struct port_vk_block
{
	VkDeviceMemory memory;               /* 0: none here */
	uint32_t kind;                       /* its kind of memory */
	unsigned units, taken;
	unsigned char *busy;                 /* a byte a unit */
} port_vk_blocks[PORT_VK_BLOCKS];
static int port_vk_block_megabytes = -1;         /* not read yet */
static uint64_t port_vk_block_refused;           /* the second the driver gave none (none is asked for in the next) */
static unsigned long port_vk_block_counts[3];    /* blocks asked for, given back, images put into them */
static uint64_t port_vk_second;

static int port_vk_block_size(void)
{
	if (port_vk_block_megabytes < 0)
	{
		char const *v = getenv("HALO2_PORT_VULKAN_TEXTURE_BLOCKS");
		port_vk_block_megabytes = v && *v >= '0' && *v <= '9' ? atoi(v) : port_vk_processor ? 0 : 32;
		if (port_vk_block_megabytes > 64)
			port_vk_block_megabytes = 64;
	}
	return port_vk_block_megabytes;
}

static void port_vk_block_free(struct port_vk_block *block)
{
	vkFreeMemory(port_vk_device, block->memory, NULL);
	free(block->busy);
	memset(block, 0, sizeof(*block));
	port_vk_block_counts[1]++;
}

/* the blocks with nothing in them go, but for so many */
static void port_vk_blocks_empty(int but)
{
	int i;
	for (i = 0; i < PORT_VK_BLOCKS; i++)
		if (port_vk_blocks[i].memory && !port_vk_blocks[i].taken && --but < 0)
			port_vk_block_free(&port_vk_blocks[i]);
}

static struct port_vk_block *port_vk_block_more(uint32_t kinds)
{
	struct port_vk_block *block = NULL;
	VkMemoryAllocateInfo info;
	uint32_t i;
	if (port_vk_block_refused == port_vk_second + 1)
		return NULL;
	for (i = 0; i < PORT_VK_BLOCKS && !block; i++)
		if (!port_vk_blocks[i].memory)
			block = &port_vk_blocks[i];
	if (!block)
		return NULL;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
	info.allocationSize = (VkDeviceSize)port_vk_block_size() << 20;
	block->units = (unsigned)(info.allocationSize / PORT_VK_BLOCK_UNIT);
	block->busy = calloc(block->units, 1);
	for (i = 0; block->busy && i < port_vk_memory.memoryTypeCount && i < 32; i++)
		if ((kinds & (1u << i)) && (port_vk_memory.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT))
		{
			info.memoryTypeIndex = block->kind = i;
			if (port_vk_piece(&info, &block->memory))
			{
				port_vk_block_counts[0]++;
				return block;
			}
		}
	free(block->busy);
	memset(block, 0, sizeof(*block));
	port_vk_block_refused = port_vk_second + 1;
	return NULL;
}

/* a place for a texture's image in a block: its units taken, the image put
   there; 0 where it has to have a piece of its own */
static int port_vk_block_take(struct port_vulkan_texture *texture, VkMemoryRequirements const *wanted)
{
	VkDeviceSize const most = (VkDeviceSize)port_vk_block_size() << 18;
	unsigned const units = (unsigned)((wanted->size + PORT_VK_BLOCK_UNIT - 1) / PORT_VK_BLOCK_UNIT);
	unsigned const step = wanted->alignment > PORT_VK_BLOCK_UNIT ? (unsigned)(wanted->alignment / PORT_VK_BLOCK_UNIT) : 1;
	struct port_vk_block *block;
	int i;
	if (!wanted->size || wanted->size > most)
		return 0;
	for (i = 0; i <= PORT_VK_BLOCKS; i++)
	{
		unsigned at = 0;
		block = i < PORT_VK_BLOCKS ? &port_vk_blocks[i] : port_vk_block_more(wanted->memoryTypeBits);
		if (!block)
			return 0;
		if (!block->memory || !(wanted->memoryTypeBits & (1u << block->kind)))
			continue;
		while (at + units <= block->units && block->units - block->taken >= units)
		{
			unsigned char const *in_way = memchr(block->busy + at, 1, units);
			if (!in_way)
			{
				memset(block->busy + at, 1, units);
				block->taken += units;
				texture->block = (unsigned)(block - port_vk_blocks) + 1;
				texture->block_at = at;
				texture->block_units = units;
				port_vk_block_counts[2]++;
				return vkBindImageMemory(port_vk_device, texture->image, block->memory, (VkDeviceSize)at * PORT_VK_BLOCK_UNIT) ==
					VK_SUCCESS;
			}
			at = ((unsigned)(in_way - block->busy) + step) / step * step;
		}
	}
	return 0;
}

/* its image is gone: its units are free again */
static void port_vk_block_leave(struct port_vulkan_texture *texture)
{
	struct port_vk_block *block = &port_vk_blocks[texture->block - 1];
	memset(block->busy + texture->block_at, 0, texture->block_units);
	block->taken -= texture->block_units;
	texture->block = 0;
	if (!block->taken)
		port_vk_blocks_empty(1);
}

void port_vulkan_block_counts(unsigned long counts[4])
{
	int i;
	pthread_mutex_lock(&port_vulkan_lock);
	memcpy(counts, port_vk_block_counts, sizeof(port_vk_block_counts));
	counts[3] = 0;
	for (i = 0; i < PORT_VK_BLOCKS; i++)
		counts[3] += port_vk_blocks[i].memory != 0;
	pthread_mutex_unlock(&port_vulkan_lock);
}

/* an image's memory counted with the textures' */
static void port_vk_texture_held(struct port_vulkan_texture const *texture)
{
	port_vk_texture_total += texture->bytes;
	if (port_vk_texture_total > port_vk_room_counts[0])
		port_vk_room_counts[0] = port_vk_texture_total;
}

static void port_vk_texture_destroy(struct port_vulkan_texture *texture)
{
	if (!texture->used)
		return;
	/* nothing recorded or not finished may still read it */
	port_vk_texture_settle(texture);
	port_vk_texture_lets[PORT_VULKAN_SETTLES] += (unsigned long)port_vk_texture_read_yet(texture);
	if (texture->view)
		vkDestroyImageView(port_vk_device, texture->view, NULL);
	if (texture->image && !texture->target)
		vkDestroyImage(port_vk_device, texture->image, NULL);
	if (texture->memory)
		vkFreeMemory(port_vk_device, texture->memory, NULL);
	if (texture->block)
		port_vk_block_leave(texture);
	port_vk_texture_total -= texture->bytes;
	free(texture->kept);
	memset(texture, 0, sizeof(*texture));
}

/* a render target's image goes: the textures read from it go first */
static void port_vk_textures_forget(struct port_vulkan_image const *image)
{
	int i;
	for (i = 0; i < port_vk_texture_top; i++)
		if (port_vk_textures[i].used && port_vk_textures[i].target == image)
			port_vk_texture_destroy(&port_vk_textures[i]);
}

/* the draws up to the last present, and up to the one before it (round 380:
   of the presents that had any: in a run that leaves frames out,
   HALO2_PORT_DRAW_FRAMES, most have none, and every texture of the view
   counted as unread at the start of each drawn frame) */
static uint64_t port_vk_draws_shown[2];
/* round 380: and up to each of the last seconds with a present, the newest
   first (port_vk_texture_over) */
#define PORT_VK_TEXTURE_SECONDS 10
static uint64_t port_vk_draws_second[PORT_VK_TEXTURE_SECONDS + 1];

/* every texture the draw at hand does not read (ALL), or that no draw has
   read since the present before the last, let go: 0 when there was none
   (port_vk_allocate; one that is being made has no memory yet) */
static int port_vk_textures_release(int all)
{
	int i, any = 0;
	for (i = 0; i < port_vk_texture_top; i++)
		if (port_vk_textures[i].used && (port_vk_textures[i].memory || port_vk_textures[i].block) &&
			port_vk_textures[i].used_at != port_vk_draw_now && (all || port_vk_textures[i].used_at <= port_vk_draws_shown[0]))
		{
			port_vk_texture_destroy(&port_vk_textures[i]);
			any = 1;
		}
	port_vk_blocks_empty(0);
	return any;
}

/* round 380: whether so many bytes of images are too many, with this one read
   longest ago */
static int port_vk_texture_over(size_t bytes, struct port_vulkan_texture const *oldest)
{
	size_t const unread = port_vk_texture_megabytes ? port_vk_texture_megabytes << 20 :
		port_vk_processor ? PORT_VULKAN_TEXTURE_BYTES_PROCESSOR : PORT_VULKAN_TEXTURE_BYTES;
	return bytes > PORT_VULKAN_TEXTURE_BYTES || (bytes > unread && oldest && oldest->used_at <= port_vk_draws_shown[0] &&
		oldest->used_at <= port_vk_draws_second[PORT_VK_TEXTURE_SECONDS]);
}

/* a room in the texture table for a texture of need bytes: the textures
   unread for longest go first (not one this draw reads) */
static struct port_vulkan_texture *port_vk_texture_room(size_t need, uint64_t draw)
{
	struct port_vulkan_texture *slot = NULL;
	int const rooms = port_vk_texture_rooms();
	int i;
	for (i = 0; i < rooms && !slot; i++)
		if (!port_vk_textures[i].used)
			slot = &port_vk_textures[i];
	if (slot && slot - port_vk_textures >= port_vk_texture_top)
		port_vk_texture_top = (int)(slot - port_vk_textures) + 1;
	for (;;)
	{
		struct port_vulkan_texture *oldest = NULL;
		for (i = 0; i < rooms; i++)
		{
			struct port_vulkan_texture *entry = &port_vk_textures[i];
			if (entry->used && entry->used_at != draw && (!oldest || entry->used_at < oldest->used_at))
				oldest = entry;
		}
		if (slot && !port_vk_texture_over(port_vk_texture_total + need, oldest))
			break;
		if (!oldest)
			return NULL;
		port_vk_room_counts[1]++;
		port_vk_texture_destroy(oldest);
		if (!slot)
			slot = oldest;
	}
	return slot;
}

/* round 351: a render target read as a texture by a draw into that same
   target (the game draws over the back buffer with the back buffer's own
   pixels on a stage, once a frame on the title menus).
   The draw cannot read the image it writes, and before round 351 the
   image's pixels came to the memory for it (a wait for the host device)
   and went back up as a texture of their own (1.2 MB hashed, decoded and
   copied). Now the host device copies the target's image into an image
   of the same format kept for it (one for each size and format), as it
   is before the draw, and the draw reads that: the same pixels, and no
   wait. NULL when it could not be made (the caller then takes the way
   through the memory). */
static void port_vk_texture_layout(struct port_vulkan_texture *texture, uint32_t layout);

static struct port_vulkan_texture *port_vk_target_snapshot(struct port_sampler const *s,
	struct port_vulkan_image *held, uint64_t draw, DWORD format)
{
	struct port_vulkan_texture *texture = NULL;
	VkImageCreateInfo image_info;
	VkImageViewCreateInfo view_info;
	VkMemoryRequirements requirements;
	VkImageCopy region;
	int i;
	for (i = 0; i < port_vk_texture_top && !texture; i++)
		if (port_vk_textures[i].used && port_vk_textures[i].snapshot && port_vk_textures[i].format == s->format &&
			port_vk_textures[i].width == held->width && port_vk_textures[i].height == held->height)
			texture = &port_vk_textures[i];
	if (!texture)
	{
		texture = port_vk_texture_room((size_t)held->width * held->height * 4, draw);
		if (!texture)
			return NULL;
		memset(texture, 0, sizeof(*texture));
		memset(&image_info, 0, sizeof(image_info));
		image_info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
		image_info.imageType = VK_IMAGE_TYPE_2D;
		image_info.format = VK_FORMAT_B8G8R8A8_UNORM;
		image_info.extent.width = held->width;
		image_info.extent.height = held->height;
		image_info.extent.depth = 1;
		image_info.mipLevels = 1;
		image_info.arrayLayers = 1;
		image_info.samples = VK_SAMPLE_COUNT_1_BIT;
		image_info.tiling = VK_IMAGE_TILING_OPTIMAL;
		image_info.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
		image_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
		image_info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
		memset(&view_info, 0, sizeof(view_info));
		view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
		view_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
		view_info.format = VK_FORMAT_B8G8R8A8_UNORM;
		if (format == 0x1e)
			view_info.components.a = VK_COMPONENT_SWIZZLE_ONE;
		view_info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
		view_info.subresourceRange.levelCount = 1;
		view_info.subresourceRange.layerCount = 1;
		if (port_vk_create_image(port_vk_device, &image_info, NULL, &texture->image) != VK_SUCCESS)
		{
			memset(texture, 0, sizeof(*texture));
			return NULL;
		}
		vkGetImageMemoryRequirements(port_vk_device, texture->image, &requirements);
		view_info.image = texture->image;
		if (!port_vk_allocate(&requirements, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, &texture->memory) ||
			vkBindImageMemory(port_vk_device, texture->image, texture->memory, 0) != VK_SUCCESS ||
			vkCreateImageView(port_vk_device, &view_info, NULL, &texture->view) != VK_SUCCESS)
		{
			vkDestroyImage(port_vk_device, texture->image, NULL);
			if (texture->memory)
				vkFreeMemory(port_vk_device, texture->memory, NULL);
			memset(texture, 0, sizeof(*texture));
			return NULL;
		}
		texture->used = 1;
		texture->filled = 1;
		texture->snapshot = 1;
		texture->format = s->format;
		texture->width = held->width;
		texture->height = held->height;
		texture->levels = 1;
		texture->layers = 1;
		texture->layout = VK_IMAGE_LAYOUT_UNDEFINED;
		texture->bytes = (size_t)requirements.size;
		port_vk_texture_held(texture);
	}
	/* another stage of this draw already has the copy */
	if (texture->snapshot_of == held && texture->snapshot_at == draw && texture->used_at == draw)
		return texture;
	/* what the game wrote into the target's memory goes to its image
	   first; then the image as it is goes to the copy */
	if (!port_vk_bring_memory(held) || !port_vk_begin())
		return NULL;
	port_vk_layout(held, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
	port_vk_texture_layout(texture, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	memset(&region, 0, sizeof(region));
	region.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	region.srcSubresource.layerCount = 1;
	region.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	region.dstSubresource.layerCount = 1;
	region.extent.width = held->width;
	region.extent.height = held->height;
	region.extent.depth = 1;
	port_time_count(PORT_COUNT_COPIES);
	port_vk_close_pass();
	vkCmdCopyImage(port_vk_commands, held->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, texture->image,
		VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
	port_vk_texture_layout(texture, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
	texture->snapshot_of = held;
	texture->snapshot_at = draw;
	texture->used_at = draw;
	port_vk_pixel_count[PORT_VKP_TARGET_READS]++;
	port_vk_carry_count[PORT_CARRY_SNAPSHOTS]++;
	return texture;
}

/* round 352: the depth buffer read as a 32-bit colour texture. The title
   menus' draw that reads the back buffer on one stage reads the depth
   buffer's memory as a linear 32-bit colour texture on another, once a
   frame: each texel is the depth buffer's word there, the 24-bit depth
   above the 8-bit stencil (PORT_DEPTH_WORD), read as blue (the stencil),
   green, red and alpha (the depth's high byte). Before round 352 the depth
   image came back to the memory for it, with a wait for the host device,
   and the texture was hashed and uploaded from there. Now the host device
   makes the words itself: the depth image's two parts are copied into a
   buffer of the backend's (as for a copy back to the memory,
   port_vk_copy_regions), a compute shader puts each pixel's word
   together (port_spirv_depth_words, below) as port_vk_depth_from_staging
   does on the host (a float depth to 24 bits as port_vulkan_depth_word,
   in whole numbers: host/fraction_test.c holds the two against each
   other), and the words
   are copied into a colour image kept for it (one for each size and
   format), which the draw reads: the same bytes the memory would hand
   it, and no wait. HALO2_PORT_VULKAN_DEPTH_COLOUR=0 keeps the way through
   the memory; so does a host device whose drawing queue runs no compute
   shaders. */

/* the compute shader, in the SPIR-V words the public specification
   describes (as the drawing shaders above): 64 pixels a group, one
   storage buffer (binding 0) of 32-bit words holding the depths (one a
   pixel), then the stencils (a byte a pixel, four to a word), and the
   words written from push constant 0's word on; push constant 1 is 1 for
   a floating-point depth, push constant 2 the pixels' count (where the
   stencils start). A pixel i writes word out + i = (depth << 8) | stencil,
   the depth the low 24 bits of a whole-number depth, or a float's as
   port_vulkan_depth_word has it (the float is the word times 2 to the
   power -24, graphics.h's PORT_DEPTH_STEP): 0 for no more than zero (and
   not a number), the largest for 1 and above, else (m + c) >> s, with m
   the float's 24-bit mantissa, s = 126 - its exponent (no more than 24,
   else 0) and c the rounding's half, 2^(s - 1) (nothing where s is 0: a
   word's own float has no bit below its step, so it comes back whole).
   The group's last pixels past the count read and write the buffer's
   padding. */
enum
{
	PORT_DC_VOID = 1, PORT_DC_FN, PORT_DC_UINT, PORT_DC_BOOL, PORT_DC_V3, PORT_DC_PTR_IN_V3, PORT_DC_ARRAY,
	PORT_DC_BLOCK, PORT_DC_PTR_BLOCK, PORT_DC_PTR_UINT, PORT_DC_PUSH, PORT_DC_PTR_PUSH, PORT_DC_PTR_PUSH_UINT,
	PORT_DC_C0, PORT_DC_C1, PORT_DC_C2, PORT_DC_C3, PORT_DC_C8, PORT_DC_C23, PORT_DC_C24, PORT_DC_C31, PORT_DC_C126,
	PORT_DC_C127, PORT_DC_C255, PORT_DC_C7FFFFF, PORT_DC_C800000, PORT_DC_CFFFFFF, PORT_DC_C7F800000,
	PORT_DC_GID, PORT_DC_BUFFER, PORT_DC_PC, PORT_DC_MAIN, PORT_DC_ENTRY,
	PORT_DC_G, PORT_DC_I, PORT_DC_POUT, PORT_DC_OUT, PORT_DC_PFLOAT, PORT_DC_FLOAT, PORT_DC_PCOUNT, PORT_DC_COUNT,
	PORT_DC_PD, PORT_DC_BITS, PORT_DC_IQ, PORT_DC_SI, PORT_DC_PS, PORT_DC_SW, PORT_DC_ILO, PORT_DC_SH, PORT_DC_SWS,
	PORT_DC_ST, PORT_DC_DI, PORT_DC_E0, PORT_DC_E, PORT_DC_MAN, PORT_DC_M, PORT_DC_S2, PORT_DC_LE24, PORT_DC_S2C,
	PORT_DC_PW0, PORT_DC_PW, PORT_DC_SUM,
	PORT_DC_DF0, PORT_DC_DF1, PORT_DC_GE1, PORT_DC_DF2, PORT_DC_ZERO, PORT_DC_NAN, PORT_DC_BAD, PORT_DC_DF,
	PORT_DC_ISF, PORT_DC_DEPTH, PORT_DC_DSH, PORT_DC_WORD, PORT_DC_OI, PORT_DC_PO,
	/* round 353: the raw depths (a float word a pixel) for a shadow map */
	PORT_DC_FLT, PORT_DC_FB, PORT_DC_RAWB, PORT_DC_ISRAW, PORT_DC_DFLT, PORT_DC_DRAW, PORT_DC_OUTW,
	PORT_DC_BOUND
};
#define PORT_DC_CONSTANT(id, value) PORT_SPIRV_OP(4, 43), PORT_DC_UINT, (id), (value)
#define PORT_DC_BINARY(code, type, id, a, b) PORT_SPIRV_OP(5, (code)), (type), (id), (a), (b)
#define PORT_DC_SELECT(id, condition, a, b) PORT_SPIRV_OP(6, 169), PORT_DC_UINT, (id), (condition), (a), (b)
static uint32_t const port_spirv_depth_words[] = {
	0x07230203u, 0x00010000u, 0u, PORT_DC_BOUND, 0u,
	PORT_SPIRV_OP(2, 17), 1,                              /* the Shader capability */
	PORT_SPIRV_OP(3, 14), 0, 1,                           /* logical addressing, GLSL450 memory */
	PORT_SPIRV_OP(6, 15), 5, PORT_DC_MAIN, PORT_SPIRV_MAIN, 0, PORT_DC_GID,   /* entry point: compute */
	PORT_SPIRV_OP(6, 16), PORT_DC_MAIN, 17, 64, 1, 1,     /* 64 pixels a group */
	PORT_SPIRV_OP(4, 71), PORT_DC_GID, 11, 28,            /* the built-in global invocation number */
	PORT_SPIRV_OP(4, 71), PORT_DC_ARRAY, 6, 4,            /* words 4 bytes apart */
	PORT_SPIRV_OP(3, 71), PORT_DC_BLOCK, 3,               /* a buffer block */
	PORT_SPIRV_OP(5, 72), PORT_DC_BLOCK, 0, 35, 0,        /* its words from byte 0 */
	PORT_SPIRV_OP(4, 71), PORT_DC_BUFFER, 34, 0,          /* set 0 */
	PORT_SPIRV_OP(4, 71), PORT_DC_BUFFER, 33, 0,          /* binding 0 */
	PORT_SPIRV_OP(3, 71), PORT_DC_PUSH, 2,                /* the push constants: a block */
	PORT_SPIRV_OP(5, 72), PORT_DC_PUSH, 0, 35, 0,         /* of three words */
	PORT_SPIRV_OP(5, 72), PORT_DC_PUSH, 1, 35, 4,
	PORT_SPIRV_OP(5, 72), PORT_DC_PUSH, 2, 35, 8,
	PORT_SPIRV_OP(2, 19), PORT_DC_VOID,
	PORT_SPIRV_OP(3, 33), PORT_DC_FN, PORT_DC_VOID,
	PORT_SPIRV_OP(4, 21), PORT_DC_UINT, 32, 0,            /* a 32-bit whole number, unsigned */
	PORT_SPIRV_OP(2, 20), PORT_DC_BOOL,
	PORT_SPIRV_OP(3, 22), PORT_DC_FLT, 32,                /* round 353: a 32-bit float */
	PORT_SPIRV_OP(4, 23), PORT_DC_V3, PORT_DC_UINT, 3,
	PORT_SPIRV_OP(4, 32), PORT_DC_PTR_IN_V3, 1, PORT_DC_V3,
	PORT_SPIRV_OP(3, 29), PORT_DC_ARRAY, PORT_DC_UINT,
	PORT_SPIRV_OP(3, 30), PORT_DC_BLOCK, PORT_DC_ARRAY,
	PORT_SPIRV_OP(4, 32), PORT_DC_PTR_BLOCK, 2, PORT_DC_BLOCK,
	PORT_SPIRV_OP(4, 32), PORT_DC_PTR_UINT, 2, PORT_DC_UINT,
	PORT_SPIRV_OP(5, 30), PORT_DC_PUSH, PORT_DC_UINT, PORT_DC_UINT, PORT_DC_UINT,
	PORT_SPIRV_OP(4, 32), PORT_DC_PTR_PUSH, 9, PORT_DC_PUSH,
	PORT_SPIRV_OP(4, 32), PORT_DC_PTR_PUSH_UINT, 9, PORT_DC_UINT,
	PORT_DC_CONSTANT(PORT_DC_C0, 0), PORT_DC_CONSTANT(PORT_DC_C1, 1), PORT_DC_CONSTANT(PORT_DC_C2, 2),
	PORT_DC_CONSTANT(PORT_DC_C3, 3), PORT_DC_CONSTANT(PORT_DC_C8, 8), PORT_DC_CONSTANT(PORT_DC_C23, 23),
	PORT_DC_CONSTANT(PORT_DC_C24, 24), PORT_DC_CONSTANT(PORT_DC_C31, 31), PORT_DC_CONSTANT(PORT_DC_C126, 126),
	PORT_DC_CONSTANT(PORT_DC_C127, 127), PORT_DC_CONSTANT(PORT_DC_C255, 255),
	PORT_DC_CONSTANT(PORT_DC_C7FFFFF, 0x7fffffu), PORT_DC_CONSTANT(PORT_DC_C800000, 0x800000u),
	PORT_DC_CONSTANT(PORT_DC_CFFFFFF, 0xffffffu), PORT_DC_CONSTANT(PORT_DC_C7F800000, 0x7f800000u),
	PORT_SPIRV_OP(4, 59), PORT_DC_PTR_IN_V3, PORT_DC_GID, 1,       /* the variables: the invocation's number, */
	PORT_SPIRV_OP(4, 59), PORT_DC_PTR_BLOCK, PORT_DC_BUFFER, 2,    /* the buffer, */
	PORT_SPIRV_OP(4, 59), PORT_DC_PTR_PUSH, PORT_DC_PC, 9,         /* the push constants */
	PORT_SPIRV_OP(5, 54), PORT_DC_VOID, PORT_DC_MAIN, 0, PORT_DC_FN,
	PORT_SPIRV_OP(2, 248), PORT_DC_ENTRY,
	PORT_SPIRV_OP(4, 61), PORT_DC_V3, PORT_DC_G, PORT_DC_GID,
	PORT_SPIRV_OP(5, 81), PORT_DC_UINT, PORT_DC_I, PORT_DC_G, 0,   /* i: the pixel */
	PORT_SPIRV_OP(5, 65), PORT_DC_PTR_PUSH_UINT, PORT_DC_POUT, PORT_DC_PC, PORT_DC_C0,
	PORT_SPIRV_OP(4, 61), PORT_DC_UINT, PORT_DC_OUT, PORT_DC_POUT,
	PORT_SPIRV_OP(5, 65), PORT_DC_PTR_PUSH_UINT, PORT_DC_PFLOAT, PORT_DC_PC, PORT_DC_C1,
	PORT_SPIRV_OP(4, 61), PORT_DC_UINT, PORT_DC_FLOAT, PORT_DC_PFLOAT,
	PORT_SPIRV_OP(5, 65), PORT_DC_PTR_PUSH_UINT, PORT_DC_PCOUNT, PORT_DC_PC, PORT_DC_C2,
	PORT_SPIRV_OP(4, 61), PORT_DC_UINT, PORT_DC_COUNT, PORT_DC_PCOUNT,
	PORT_SPIRV_OP(6, 65), PORT_DC_PTR_UINT, PORT_DC_PD, PORT_DC_BUFFER, PORT_DC_C0, PORT_DC_I,
	PORT_SPIRV_OP(4, 61), PORT_DC_UINT, PORT_DC_BITS, PORT_DC_PD,  /* the depth's 32 bits */
	/* the stencil: byte i & 3 of word count + i / 4 */
	PORT_DC_BINARY(194, PORT_DC_UINT, PORT_DC_IQ, PORT_DC_I, PORT_DC_C2),
	PORT_DC_BINARY(128, PORT_DC_UINT, PORT_DC_SI, PORT_DC_COUNT, PORT_DC_IQ),
	PORT_SPIRV_OP(6, 65), PORT_DC_PTR_UINT, PORT_DC_PS, PORT_DC_BUFFER, PORT_DC_C0, PORT_DC_SI,
	PORT_SPIRV_OP(4, 61), PORT_DC_UINT, PORT_DC_SW, PORT_DC_PS,
	PORT_DC_BINARY(199, PORT_DC_UINT, PORT_DC_ILO, PORT_DC_I, PORT_DC_C3),
	PORT_DC_BINARY(196, PORT_DC_UINT, PORT_DC_SH, PORT_DC_ILO, PORT_DC_C3),
	PORT_DC_BINARY(194, PORT_DC_UINT, PORT_DC_SWS, PORT_DC_SW, PORT_DC_SH),
	PORT_DC_BINARY(199, PORT_DC_UINT, PORT_DC_ST, PORT_DC_SWS, PORT_DC_C255),
	/* a whole-number depth: its low 24 bits */
	PORT_DC_BINARY(199, PORT_DC_UINT, PORT_DC_DI, PORT_DC_BITS, PORT_DC_CFFFFFF),
	/* a float's: exponent e, mantissa m, s = 126 - e (24 at most, else 31
	   and the result 0), the half 2^(s - 1), (m + the half) >> s */
	PORT_DC_BINARY(194, PORT_DC_UINT, PORT_DC_E0, PORT_DC_BITS, PORT_DC_C23),
	PORT_DC_BINARY(199, PORT_DC_UINT, PORT_DC_E, PORT_DC_E0, PORT_DC_C255),
	PORT_DC_BINARY(199, PORT_DC_UINT, PORT_DC_MAN, PORT_DC_BITS, PORT_DC_C7FFFFF),
	PORT_DC_BINARY(197, PORT_DC_UINT, PORT_DC_M, PORT_DC_MAN, PORT_DC_C800000),
	PORT_DC_BINARY(130, PORT_DC_UINT, PORT_DC_S2, PORT_DC_C126, PORT_DC_E),
	PORT_DC_BINARY(178, PORT_DC_BOOL, PORT_DC_LE24, PORT_DC_S2, PORT_DC_C24),
	PORT_DC_SELECT(PORT_DC_S2C, PORT_DC_LE24, PORT_DC_S2, PORT_DC_C31),
	PORT_DC_BINARY(196, PORT_DC_UINT, PORT_DC_PW0, PORT_DC_C1, PORT_DC_S2C),
	PORT_DC_BINARY(194, PORT_DC_UINT, PORT_DC_PW, PORT_DC_PW0, PORT_DC_C1),
	PORT_DC_BINARY(128, PORT_DC_UINT, PORT_DC_SUM, PORT_DC_M, PORT_DC_PW),
	PORT_DC_BINARY(194, PORT_DC_UINT, PORT_DC_DF0, PORT_DC_SUM, PORT_DC_S2C),
	PORT_DC_SELECT(PORT_DC_DF1, PORT_DC_LE24, PORT_DC_DF0, PORT_DC_C0),
	PORT_DC_BINARY(174, PORT_DC_BOOL, PORT_DC_GE1, PORT_DC_E, PORT_DC_C127),
	PORT_DC_SELECT(PORT_DC_DF2, PORT_DC_GE1, PORT_DC_CFFFFFF, PORT_DC_DF1),
	PORT_DC_BINARY(170, PORT_DC_BOOL, PORT_DC_ZERO, PORT_DC_BITS, PORT_DC_C0),
	PORT_DC_BINARY(172, PORT_DC_BOOL, PORT_DC_NAN, PORT_DC_BITS, PORT_DC_C7F800000),
	PORT_DC_BINARY(166, PORT_DC_BOOL, PORT_DC_BAD, PORT_DC_ZERO, PORT_DC_NAN),
	PORT_DC_SELECT(PORT_DC_DF, PORT_DC_BAD, PORT_DC_C0, PORT_DC_DF2),
	PORT_DC_BINARY(199, PORT_DC_UINT, PORT_DC_FB, PORT_DC_FLOAT, PORT_DC_C1),
	PORT_DC_BINARY(171, PORT_DC_BOOL, PORT_DC_ISF, PORT_DC_FB, PORT_DC_C0),
	PORT_DC_SELECT(PORT_DC_DEPTH, PORT_DC_ISF, PORT_DC_DF, PORT_DC_DI),
	/* the word, to out + i */
	PORT_DC_BINARY(196, PORT_DC_UINT, PORT_DC_DSH, PORT_DC_DEPTH, PORT_DC_C8),
	PORT_DC_BINARY(197, PORT_DC_UINT, PORT_DC_WORD, PORT_DC_DSH, PORT_DC_ST),
	/* round 353: with push constant 1's value 2 set, the depth as a float's
	   bits in its place (a shadow map's raw depths) */
	PORT_DC_BINARY(199, PORT_DC_UINT, PORT_DC_RAWB, PORT_DC_FLOAT, PORT_DC_C2),
	PORT_DC_BINARY(171, PORT_DC_BOOL, PORT_DC_ISRAW, PORT_DC_RAWB, PORT_DC_C0),
	PORT_SPIRV_OP(4, 112), PORT_DC_FLT, PORT_DC_DFLT, PORT_DC_DEPTH,
	PORT_SPIRV_OP(4, 124), PORT_DC_UINT, PORT_DC_DRAW, PORT_DC_DFLT,
	PORT_DC_SELECT(PORT_DC_OUTW, PORT_DC_ISRAW, PORT_DC_DRAW, PORT_DC_WORD),
	PORT_DC_BINARY(128, PORT_DC_UINT, PORT_DC_OI, PORT_DC_OUT, PORT_DC_I),
	PORT_SPIRV_OP(6, 65), PORT_DC_PTR_UINT, PORT_DC_PO, PORT_DC_BUFFER, PORT_DC_C0, PORT_DC_OI,
	PORT_SPIRV_OP(3, 62), PORT_DC_PO, PORT_DC_OUTW,
	PORT_SPIRV_OP(1, 253),
	PORT_SPIRV_OP(1, 56)
};

/* the pipeline, its layout and set, and the buffer, made the first time
   (1 ready, -1 none: the way through the memory is kept) */
static int port_vk_dc_state;
static VkShaderModule port_vk_dc_module;
static VkDescriptorSetLayout port_vk_dc_set_layout;
static VkPipelineLayout port_vk_dc_layout;
static VkPipeline port_vk_dc_pipeline;
static VkDescriptorPool port_vk_dc_pool;
static VkDescriptorSet port_vk_dc_set;
static VkBuffer port_vk_dc_buffer;
static VkDeviceMemory port_vk_dc_memory;
static VkDeviceSize port_vk_dc_size;
/* for the notes (port_vulkan_depth_colour_counts, in this order): depth
   buffers made colour bytes on the host device, reads of the depth
   buffer's memory as a texture left to the way through the memory (a
   texture of another shape, or no compute shaders) */
static unsigned long port_vk_dc_count[6];
/* round 353: [2] shadow maps' raw depths made on the host device, [3] such
   reads left to the way through the memory, [4] reads of raw depths made
   at an earlier draw, [5] the same of a depth buffer's words */

static int port_vk_dc_ready(void)
{
	VkDescriptorSetLayoutBinding binding;
	VkDescriptorSetLayoutCreateInfo set_info;
	VkPushConstantRange range;
	VkPipelineLayoutCreateInfo layout_info;
	VkComputePipelineCreateInfo pipeline_info;
	VkDescriptorPoolSize pool_size;
	VkDescriptorPoolCreateInfo pool_info;
	VkDescriptorSetAllocateInfo allocate_info;
	char const *asked;
	if (port_vk_dc_state)
		return port_vk_dc_state > 0;
	port_vk_dc_state = -1;
	asked = getenv("HALO2_PORT_VULKAN_DEPTH_COLOUR");
	if ((asked && !strcmp(asked, "0")) || !port_vk_queue_computes)
		return 0;
	if (!port_vk_shader(port_spirv_depth_words, sizeof(port_spirv_depth_words), &port_vk_dc_module))
		return 0;
	memset(&binding, 0, sizeof(binding));
	binding.binding = 0;
	binding.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
	binding.descriptorCount = 1;
	binding.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
	memset(&set_info, 0, sizeof(set_info));
	set_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
	set_info.bindingCount = 1;
	set_info.pBindings = &binding;
	if (vkCreateDescriptorSetLayout(port_vk_device, &set_info, NULL, &port_vk_dc_set_layout) != VK_SUCCESS)
		return 0;
	memset(&range, 0, sizeof(range));
	range.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
	range.size = 3 * sizeof(uint32_t);
	memset(&layout_info, 0, sizeof(layout_info));
	layout_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
	layout_info.setLayoutCount = 1;
	layout_info.pSetLayouts = &port_vk_dc_set_layout;
	layout_info.pushConstantRangeCount = 1;
	layout_info.pPushConstantRanges = &range;
	if (vkCreatePipelineLayout(port_vk_device, &layout_info, NULL, &port_vk_dc_layout) != VK_SUCCESS)
		return 0;
	memset(&pipeline_info, 0, sizeof(pipeline_info));
	pipeline_info.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
	pipeline_info.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
	pipeline_info.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
	pipeline_info.stage.module = port_vk_dc_module;
	pipeline_info.stage.pName = "main";
	pipeline_info.layout = port_vk_dc_layout;
	pipeline_info.basePipelineIndex = -1;
	if (vkCreateComputePipelines(port_vk_device, port_vk_code, 1, &pipeline_info, NULL, &port_vk_dc_pipeline) !=
		VK_SUCCESS)
		return 0;
	memset(&pool_size, 0, sizeof(pool_size));
	pool_size.type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
	pool_size.descriptorCount = 1;
	memset(&pool_info, 0, sizeof(pool_info));
	pool_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
	pool_info.maxSets = 1;
	pool_info.poolSizeCount = 1;
	pool_info.pPoolSizes = &pool_size;
	if (vkCreateDescriptorPool(port_vk_device, &pool_info, NULL, &port_vk_dc_pool) != VK_SUCCESS)
		return 0;
	memset(&allocate_info, 0, sizeof(allocate_info));
	allocate_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
	allocate_info.descriptorPool = port_vk_dc_pool;
	allocate_info.descriptorSetCount = 1;
	allocate_info.pSetLayouts = &port_vk_dc_set_layout;
	if (vkAllocateDescriptorSets(port_vk_device, &allocate_info, &port_vk_dc_set) != VK_SUCCESS)
		return 0;
	port_vk_dc_state = 1;
	return 1;
}

/* the buffer, at least bytes long (made anew, after a wait for the host
   device, when it is smaller), and the set naming it */
static int port_vk_dc_room(VkDeviceSize bytes)
{
	VkBufferCreateInfo buffer_info;
	VkMemoryRequirements requirements;
	VkDescriptorBufferInfo described;
	VkWriteDescriptorSet write;
#ifdef __ANDROID__
	/* The two compute paths use at least 64 pairs of words per group. */
	if (bytes > draw_limits.maxStorageBufferRange || bytes / (64 * 8) > draw_limits.maxComputeWorkGroupCount[0])
		return 0;
#endif
	if (port_vk_dc_buffer && port_vk_dc_size >= bytes)
		return 1;
	if (port_vk_dc_buffer)
	{
		if (!port_vk_flush(PORT_DRAIN_BUFFER))
			return 0;
		vkDestroyBuffer(port_vk_device, port_vk_dc_buffer, NULL);
		vkFreeMemory(port_vk_device, port_vk_dc_memory, NULL);
		port_vk_dc_buffer = VK_NULL_HANDLE;
		port_vk_dc_memory = VK_NULL_HANDLE;
		port_vk_dc_size = 0;
	}
	memset(&buffer_info, 0, sizeof(buffer_info));
	buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
	buffer_info.size = bytes;
	buffer_info.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT |
		VK_BUFFER_USAGE_TRANSFER_DST_BIT;
	buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
	if (vkCreateBuffer(port_vk_device, &buffer_info, NULL, &port_vk_dc_buffer) != VK_SUCCESS)
	{
		port_vk_dc_buffer = VK_NULL_HANDLE;
		return 0;
	}
	vkGetBufferMemoryRequirements(port_vk_device, port_vk_dc_buffer, &requirements);
	if (!port_vk_allocate(&requirements, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, &port_vk_dc_memory) ||
		vkBindBufferMemory(port_vk_device, port_vk_dc_buffer, port_vk_dc_memory, 0) != VK_SUCCESS)
	{
		vkDestroyBuffer(port_vk_device, port_vk_dc_buffer, NULL);
		if (port_vk_dc_memory)
			vkFreeMemory(port_vk_device, port_vk_dc_memory, NULL);
		port_vk_dc_buffer = VK_NULL_HANDLE;
		port_vk_dc_memory = VK_NULL_HANDLE;
		return 0;
	}
	port_vk_dc_size = bytes;
	memset(&described, 0, sizeof(described));
	described.buffer = port_vk_dc_buffer;
	described.range = bytes;
	memset(&write, 0, sizeof(write));
	write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
	write.dstSet = port_vk_dc_set;
	write.descriptorCount = 1;
	write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
	write.pBufferInfo = &described;
	vkUpdateDescriptorSets(port_vk_device, 1, &write, 0, NULL);
	return 1;
}

/* a barrier for the buffer between two kinds of command */
static void port_vk_dc_barrier(VkFlags source_stage, VkFlags source_access, VkFlags target_stage,
	VkFlags target_access)
{
	VkMemoryBarrier barrier;
	memset(&barrier, 0, sizeof(barrier));
	barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
	barrier.srcAccessMask = source_access;
	barrier.dstAccessMask = target_access;
	port_time_count(PORT_COUNT_BARRIERS);
	vkCmdPipelineBarrier(port_vk_commands, source_stage, target_stage, 0, 1, &barrier, 0, NULL, 0, NULL);
}

/* the depth buffer's image as the texture the sampler reads (its whole
   surface, linear, 32 bits a texel at the depth buffer's pitch): NULL
   when it cannot be made here (the caller then takes the way through
   the memory) */
static struct port_vulkan_texture *port_vk_depth_colour(struct port_sampler const *s,
	struct port_vulkan_image *held, uint64_t draw, DWORD format)
{
	struct port_vulkan_texture *texture = NULL;
	VkImageCreateInfo image_info;
	VkImageViewCreateInfo view_info;
	VkMemoryRequirements requirements;
	VkBufferImageCopy regions[2], region;
	uint32_t pixels = held->width * held->height, groups = (pixels + 63) / 64, pushed[3];
	int i, raw = format == PORT_SHADOW_FORMAT;
	if (!port_vk_dc_ready() || !port_vk_dc_room((VkDeviceSize)groups * 144 * 4))
	{
		port_vk_dc_count[raw ? 3 : 1]++;
		return NULL;
	}
	for (i = 0; i < port_vk_texture_top && !texture; i++)
		/* its own for each depth buffer: a draw may read two of one size on
		   two stages, and the second's words would lie over the first's */
		if (port_vk_textures[i].used && port_vk_textures[i].depth_colour && port_vk_textures[i].format == s->format &&
			port_vk_textures[i].snapshot_of == held &&
			port_vk_textures[i].width == held->width && port_vk_textures[i].height == held->height)
			texture = &port_vk_textures[i];
	if (!texture)
	{
		texture = port_vk_texture_room((size_t)pixels * 4, draw);
		if (!texture)
			return NULL;
		memset(texture, 0, sizeof(*texture));
		memset(&image_info, 0, sizeof(image_info));
		image_info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
		image_info.imageType = VK_IMAGE_TYPE_2D;
		/* round 353: a shadow map's raw depths: a float a texel, the view
		   reading it in all four parts, as the software path's texel read
		   gives a depth texture's (PORT_SHADOW_RAW) */
		image_info.format = raw ? VK_FORMAT_R32_SFLOAT : VK_FORMAT_B8G8R8A8_UNORM;
		image_info.extent.width = held->width;
		image_info.extent.height = held->height;
		image_info.extent.depth = 1;
		image_info.mipLevels = 1;
		image_info.arrayLayers = 1;
		image_info.samples = VK_SAMPLE_COUNT_1_BIT;
		image_info.tiling = VK_IMAGE_TILING_OPTIMAL;
		image_info.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
		image_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
		image_info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
		memset(&view_info, 0, sizeof(view_info));
		view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
		view_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
		view_info.format = image_info.format;
		if (raw)
			view_info.components.r = view_info.components.g = view_info.components.b = view_info.components.a =
				VK_COMPONENT_SWIZZLE_R;
		else if (format == 0x1e)
			view_info.components.a = VK_COMPONENT_SWIZZLE_ONE;
		view_info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
		view_info.subresourceRange.levelCount = 1;
		view_info.subresourceRange.layerCount = 1;
		if (port_vk_create_image(port_vk_device, &image_info, NULL, &texture->image) != VK_SUCCESS)
		{
			memset(texture, 0, sizeof(*texture));
			return NULL;
		}
		vkGetImageMemoryRequirements(port_vk_device, texture->image, &requirements);
		view_info.image = texture->image;
		if (!port_vk_allocate(&requirements, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, &texture->memory) ||
			vkBindImageMemory(port_vk_device, texture->image, texture->memory, 0) != VK_SUCCESS ||
			vkCreateImageView(port_vk_device, &view_info, NULL, &texture->view) != VK_SUCCESS)
		{
			vkDestroyImage(port_vk_device, texture->image, NULL);
			if (texture->memory)
				vkFreeMemory(port_vk_device, texture->memory, NULL);
			memset(texture, 0, sizeof(*texture));
			return NULL;
		}
		texture->used = 1;
		texture->filled = 1;
		texture->depth_colour = 1;
		texture->raw_depths = raw;
		texture->format = s->format;
		texture->width = held->width;
		texture->height = held->height;
		texture->levels = 1;
		texture->layers = 1;
		texture->layout = VK_IMAGE_LAYOUT_UNDEFINED;
		texture->bytes = (size_t)requirements.size;
		port_vk_texture_held(texture);
	}
	/* another stage of this draw already has it */
	if (texture->snapshot_of == held && texture->snapshot_at == draw && texture->used_at == draw)
		return texture;
	/* what the game wrote into the depth buffer's memory goes to its
	   image first */
	if (!port_vk_bring_memory(held) || !port_vk_begin())
		return NULL;
	/* round 353: made from the image as it is now, at an earlier draw (a
	   shadow map is read by every draw of a light pass) */
	if (texture->snapshot_of == held && texture->snapshot_changes == held->changes)
	{
		texture->snapshot_at = draw;
		texture->used_at = draw;
		port_vk_dc_count[raw ? 4 : 5]++;
		return texture;
	}
	port_vk_close_pass();
	/* the buffer's words are free to write (what an earlier conversion
	   recorded read or wrote them first, in the order given) */
	port_vk_dc_barrier(VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
		VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
		VK_ACCESS_TRANSFER_WRITE_BIT);
	/* the depths and the stencils into the buffer, as for a copy back to
	   the memory */
	port_vk_layout(held, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
	port_vk_copy_regions(held, regions);
	port_time_count(PORT_COUNT_COPIES);
	port_vk_close_pass();
	vkCmdCopyImageToBuffer(port_vk_commands, held->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, port_vk_dc_buffer, 2,
		regions);
	port_vk_dc_barrier(VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
		VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT);
	/* the words: after the depths (64 a group) and the stencils (16 words
	   a group) */
	pushed[0] = groups * 80;
	pushed[1] = (port_vk_depth_float ? 1u : 0u) | (raw ? 2u : 0u);   /* round 353: 2, the raw depths */
	pushed[2] = pixels;
	vkCmdBindPipeline(port_vk_commands, VK_PIPELINE_BIND_POINT_COMPUTE, port_vk_dc_pipeline);
	port_vk_state_forget();
	vkCmdBindDescriptorSets(port_vk_commands, VK_PIPELINE_BIND_POINT_COMPUTE, port_vk_dc_layout, 0, 1, &port_vk_dc_set,
		0, NULL);
	vkCmdPushConstants(port_vk_commands, port_vk_dc_layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pushed), pushed);
	vkCmdDispatch(port_vk_commands, groups, 1, 1);
	port_vk_dc_barrier(VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
		VK_ACCESS_TRANSFER_READ_BIT);
	/* the words into the colour image, rows of width texels */
	port_vk_texture_layout(texture, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	memset(&region, 0, sizeof(region));
	region.bufferOffset = (VkDeviceSize)pushed[0] * 4;
	region.bufferRowLength = held->width;
	region.bufferImageHeight = held->height;
	region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	region.imageSubresource.layerCount = 1;
	region.imageExtent.width = held->width;
	region.imageExtent.height = held->height;
	region.imageExtent.depth = 1;
	port_time_count(PORT_COUNT_COPIES);
	vkCmdCopyBufferToImage(port_vk_commands, port_vk_dc_buffer, texture->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
		&region);
	port_vk_texture_layout(texture, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
	texture->snapshot_of = held;
	texture->snapshot_at = draw;
	texture->snapshot_changes = held->changes;
	texture->used_at = draw;
	port_vk_pixel_count[PORT_VKP_TARGET_READS]++;
	port_vk_dc_count[raw ? 2 : 0]++;
	return texture;
}

/* round 353: a parked depth image's words carried. What it drew goes
   into the carry buffer where the memory has it, as the words a copy
   back gives: the depth buffer's words, made from the depth image on the
   host device by the compute shader (as port_vk_depth_colour makes them),
   then copied into the carry buffer, all recorded with no wait. Before, a
   depth image could not be carried and came back to the memory with a
   wait whenever another target came over its memory (the title menus
   put a 160 x 120 colour target over the first light pass's 512 x 512
   shadow map in every frame). Not with the check (the memory keeps its
   own copy) or for an image whose rows do not lie as the memory's. 1 when
   carried; HALO2_PORT_VULKAN_DEPTH_CARRY=0 keeps the copy back. */
static unsigned long port_vk_depth_carried;

static int port_vk_depth_carry(struct port_vulkan_image *image)
{
	static int on = -1;
	DWORD end = image->physical + image->pitch * image->height;
	uint32_t pixels = image->width * image->height, groups = (pixels + 63) / 64, pushed[3];
	VkBufferImageCopy regions[2];
	VkBufferCopy copy;
	if (on < 0)
	{
		char const *v = getenv("HALO2_PORT_VULKAN_DEPTH_CARRY");
		on = !(v && v[0] == '0' && !v[1]);
	}
	if (!on || !image->depth || image->swizzled || image->shadow || image->pitch != image->width * 4 ||
		image->physical >= PORT_VULKAN_CARRY_BYTES ||
		(uint64_t)image->pitch * image->height > PORT_VULKAN_CARRY_BYTES - image->physical)
		return 0;
	if (!port_vk_carry_ready() || !port_vk_dc_ready() || !port_vk_dc_room((VkDeviceSize)groups * 144 * 4) ||
		!port_vk_begin() || !port_vk_ranges_add(&port_vk_carried, image->physical, end))
		return 0;
	port_vk_close_pass();
	/* the buffer's words are free to write (as port_vk_depth_colour) */
	port_vk_dc_barrier(VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
		VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
		VK_ACCESS_TRANSFER_WRITE_BIT);
	port_vk_layout(image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
	port_vk_copy_regions(image, regions);
	port_time_count(PORT_COUNT_COPIES);
	port_vk_close_pass();
	vkCmdCopyImageToBuffer(port_vk_commands, image->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, port_vk_dc_buffer, 2,
		regions);
	port_vk_dc_barrier(VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
		VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT);
	/* the words, as the memory holds them (no raw depths) */
	pushed[0] = groups * 80;
	pushed[1] = port_vk_depth_float ? 1u : 0u;
	pushed[2] = pixels;
	vkCmdBindPipeline(port_vk_commands, VK_PIPELINE_BIND_POINT_COMPUTE, port_vk_dc_pipeline);
	port_vk_state_forget();
	vkCmdBindDescriptorSets(port_vk_commands, VK_PIPELINE_BIND_POINT_COMPUTE, port_vk_dc_layout, 0, 1, &port_vk_dc_set,
		0, NULL);
	vkCmdPushConstants(port_vk_commands, port_vk_dc_layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pushed), pushed);
	vkCmdDispatch(port_vk_commands, groups, 1, 1);
	/* the words written, and what earlier commands did with the carry
	   buffer done, before the words go there */
	port_vk_dc_barrier(VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT,
		VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
		VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT);
	memset(&copy, 0, sizeof(copy));
	copy.srcOffset = (VkDeviceSize)pushed[0] * 4;
	copy.dstOffset = image->physical;
	copy.size = (VkDeviceSize)pixels * 4;
	port_time_count(PORT_COUNT_COPIES);
	vkCmdCopyBuffer(port_vk_commands, port_vk_dc_buffer, port_vk_carry, 1, &copy);
	/* for the commands after (an image filled over the carried bytes) and
	   the host's read when they come to the memory */
	port_vk_dc_barrier(VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
		VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_HOST_BIT,
		VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_HOST_READ_BIT);
	port_vk_carry_busy_add(image->physical, end);
	port_vk_depth_carried++;
	return 1;
}

/* A swizzled target's pixels carried: its image holds them in rows, the
   memory in the order in which a column's bits and a row's take turns
   (port_swizzle). Such a target used to come back to the memory whenever
   another one came over it, and to go up again when its own turn came: the
   sky as water mirrors it (render_sky_reflection's target 21, 512 by 256) lies
   over the memory of the shadow map and of several small pictures, so on a
   level that mirrors it the game's thread stood still for everything the card
   had to do, once in every frame. Now a compute shader changes the order in the buffer
   the depth words use: the image's rows are copied there, each word goes to
   its place in the other order, and the result into the carry buffer; and the
   same backwards for the image when it is taken up again.
   HALO2_PORT_VULKAN_SWIZZLED_CARRY=0 keeps the way through the memory; so does
   a card whose drawing queue runs no compute shaders.

   The shader: 64 words a group, the storage buffer of port_spirv_depth_words
   and its three push constants: the word the result starts at, the word the
   input starts at, and the width's bits, the shorter side's bits (from bit 8)
   and the way (bit 16: 1 from the memory's order to rows). Bit b of a column
   goes to bit 2 b of the place while both sides have such a bit, and a row's
   to the one above it; the longer side's further bits follow in turn. */
#define PORT_VK_ORDER_BITS 12u           /* of a side: 4,096 at most */
static VkShaderModule port_vk_order_module;
static VkPipeline port_vk_order_pipeline;
static int port_vk_order_state;          /* 0 not made yet, 1 ready, -1 none */

struct port_vk_order_words
{
	uint32_t words[1600], id;
	size_t count;
	int kept;                            /* 0: more than there is room for */
};

static void port_vk_order_put(struct port_vk_order_words *w, unsigned code, unsigned count, uint32_t const *words)
{
	if (w->count + count + 1 > sizeof(w->words) / sizeof(w->words[0]))
	{
		w->kept = 0;
		return;
	}
	w->words[w->count++] = PORT_SPIRV_OP(count + 1, code);
	memcpy(w->words + w->count, words, count * sizeof(*words));
	w->count += count;
}
#define PORT_VK_ORDER_OP(w, code, ...) \
	do \
	{ \
		uint32_t const port_words[] = {__VA_ARGS__}; \
		port_vk_order_put(w, code, sizeof(port_words) / sizeof(port_words[0]), port_words); \
	} \
	while (0)

/* a result of two values, and of three */
static uint32_t port_vk_order_two(struct port_vk_order_words *w, unsigned code, uint32_t type, uint32_t a, uint32_t b)
{
	uint32_t const id = w->id++;
	PORT_VK_ORDER_OP(w, code, type, id, a, b);
	return id;
}

static int port_vk_order_make(struct port_vk_order_words *w)
{
	enum
	{
		VOID = 1, FN, UINT, BOOL, V3, PTR_IN_V3, ARRAY, BLOCK, PTR_BLOCK, PTR_UINT, PUSH, PTR_PUSH, PTR_PUSH_UINT, GID, BUFFER,
		PC, MAIN, ENTRY, NUMBER, FIRST = NUMBER + 32       /* the whole numbers 0 to 31 */
	};
	uint32_t g, i, pushed[3], place, wide, common, back, column, row, mask, from, to, in, out, value;
	unsigned b;
	memset(w, 0, sizeof(*w));
	w->kept = 1;
	w->id = FIRST;
	w->words[0] = 0x07230203u;
	w->words[1] = 0x00010000u;
	w->count = 5;
	PORT_VK_ORDER_OP(w, 17, 1);                            /* the Shader capability */
	PORT_VK_ORDER_OP(w, 14, 0, 1);
	PORT_VK_ORDER_OP(w, 15, 5, MAIN, PORT_SPIRV_MAIN, 0, GID);   /* entry point: compute, 64 words a group */
	PORT_VK_ORDER_OP(w, 16, MAIN, 17, 64, 1, 1);
	PORT_VK_ORDER_OP(w, 71, GID, 11, 28);
	PORT_VK_ORDER_OP(w, 71, ARRAY, 6, 4);
	PORT_VK_ORDER_OP(w, 71, BLOCK, 3);
	PORT_VK_ORDER_OP(w, 72, BLOCK, 0, 35, 0);
	PORT_VK_ORDER_OP(w, 71, BUFFER, 34, 0);
	PORT_VK_ORDER_OP(w, 71, BUFFER, 33, 0);
	PORT_VK_ORDER_OP(w, 71, PUSH, 2);
	for (b = 0; b < 3; b++)
		PORT_VK_ORDER_OP(w, 72, PUSH, b, 35, 4 * b);
	PORT_VK_ORDER_OP(w, 19, VOID);
	PORT_VK_ORDER_OP(w, 33, FN, VOID);
	PORT_VK_ORDER_OP(w, 21, UINT, 32, 0);
	PORT_VK_ORDER_OP(w, 20, BOOL);
	PORT_VK_ORDER_OP(w, 23, V3, UINT, 3);
	PORT_VK_ORDER_OP(w, 32, PTR_IN_V3, 1, V3);
	PORT_VK_ORDER_OP(w, 29, ARRAY, UINT);
	PORT_VK_ORDER_OP(w, 30, BLOCK, ARRAY);
	PORT_VK_ORDER_OP(w, 32, PTR_BLOCK, 2, BLOCK);
	PORT_VK_ORDER_OP(w, 32, PTR_UINT, 2, UINT);
	PORT_VK_ORDER_OP(w, 30, PUSH, UINT, UINT, UINT);
	PORT_VK_ORDER_OP(w, 32, PTR_PUSH, 9, PUSH);
	PORT_VK_ORDER_OP(w, 32, PTR_PUSH_UINT, 9, UINT);
	for (b = 0; b < 32; b++)
		PORT_VK_ORDER_OP(w, 43, UINT, NUMBER + b, b);
	PORT_VK_ORDER_OP(w, 59, PTR_IN_V3, GID, 1);
	PORT_VK_ORDER_OP(w, 59, PTR_BLOCK, BUFFER, 2);
	PORT_VK_ORDER_OP(w, 59, PTR_PUSH, PC, 9);
	PORT_VK_ORDER_OP(w, 54, VOID, MAIN, 0, FN);
	PORT_VK_ORDER_OP(w, 248, ENTRY);
	g = w->id++;
	PORT_VK_ORDER_OP(w, 61, V3, g, GID);
	i = w->id++;
	PORT_VK_ORDER_OP(w, 81, UINT, i, g, 0);
	for (b = 0; b < 3; b++)
	{
		uint32_t const at = port_vk_order_two(w, 65, PTR_PUSH_UINT, PC, NUMBER + b);
		pushed[b] = w->id++;
		PORT_VK_ORDER_OP(w, 61, UINT, pushed[b], at);
	}
	wide = port_vk_order_two(w, 199, UINT, pushed[2], NUMBER + 31);
	common = port_vk_order_two(w, 199, UINT, port_vk_order_two(w, 194, UINT, pushed[2], NUMBER + 8), NUMBER + 31);
	back = port_vk_order_two(w, 171, BOOL, port_vk_order_two(w, 194, UINT, pushed[2], NUMBER + 16), NUMBER);
	mask = port_vk_order_two(w, 130, UINT, port_vk_order_two(w, 196, UINT, NUMBER + 1, wide), NUMBER + 1);
	column = port_vk_order_two(w, 199, UINT, i, mask);
	row = port_vk_order_two(w, 194, UINT, i, wide);
	place = NUMBER;
	for (b = 0; b < PORT_VK_ORDER_BITS; b++)
	{
		uint32_t const both = port_vk_order_two(w, 176, BOOL, NUMBER + b, common);
		uint32_t const past = port_vk_order_two(w, 128, UINT, common, NUMBER + b);
		uint32_t const columns = w->id++, rows = w->id++;
		PORT_VK_ORDER_OP(w, 169, UINT, columns, both, NUMBER + 2 * b, past);
		PORT_VK_ORDER_OP(w, 169, UINT, rows, both, NUMBER + 2 * b + 1, past);
		from = port_vk_order_two(w, 199, UINT, port_vk_order_two(w, 194, UINT, column, NUMBER + b), NUMBER + 1);
		place = port_vk_order_two(w, 197, UINT, place, port_vk_order_two(w, 196, UINT, from, columns));
		from = port_vk_order_two(w, 199, UINT, port_vk_order_two(w, 194, UINT, row, NUMBER + b), NUMBER + 1);
		place = port_vk_order_two(w, 197, UINT, place, port_vk_order_two(w, 196, UINT, from, rows));
	}
	from = w->id++;
	PORT_VK_ORDER_OP(w, 169, UINT, from, back, place, i);
	to = w->id++;
	PORT_VK_ORDER_OP(w, 169, UINT, to, back, i, place);
	in = w->id++;
	from = port_vk_order_two(w, 128, UINT, pushed[1], from);
	PORT_VK_ORDER_OP(w, 65, PTR_UINT, in, BUFFER, NUMBER, from);
	value = w->id++;
	PORT_VK_ORDER_OP(w, 61, UINT, value, in);
	out = w->id++;
	to = port_vk_order_two(w, 128, UINT, pushed[0], to);
	PORT_VK_ORDER_OP(w, 65, PTR_UINT, out, BUFFER, NUMBER, to);
	PORT_VK_ORDER_OP(w, 62, out, value);
	port_vk_order_put(w, 253, 0, NULL);
	port_vk_order_put(w, 56, 0, NULL);
	w->words[3] = w->id;
	return w->kept;
}

static int port_vk_swizzled_carriable(struct port_vulkan_image const *image)
{
	DWORD const pixels = image->width * image->height;
	return image->swizzled && !image->depth && !image->shadow && image->pitch == image->width * 4 &&
		!(image->width & (image->width - 1)) && !(image->height & (image->height - 1)) &&
		image->width <= 1u << PORT_VK_ORDER_BITS && image->height <= 1u << PORT_VK_ORDER_BITS && !(pixels % 64) &&
		image->physical < PORT_VULKAN_CARRY_BYTES &&
		(uint64_t)image->pitch * image->height <= PORT_VULKAN_CARRY_BYTES - image->physical;
}

/* the shader's pipeline, made the first time, and room for an image's words
   twice */
static int port_vk_order_ready(struct port_vulkan_image const *image)
{
	if (!port_vk_order_state)
	{
		char const *v = getenv("HALO2_PORT_VULKAN_SWIZZLED_CARRY");
		struct port_vk_order_words *w = malloc(sizeof(*w));
		VkComputePipelineCreateInfo info;
		port_vk_order_state = -1;
		memset(&info, 0, sizeof(info));
		info.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
		info.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
		info.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
		info.stage.pName = "main";
		info.basePipelineIndex = -1;
		if (w && !(v && v[0] == '0' && !v[1]) && port_vk_dc_ready() && port_vk_order_make(w) &&
			port_vk_shader(w->words, w->count * sizeof(w->words[0]), &port_vk_order_module))
		{
			info.stage.module = port_vk_order_module;
			info.layout = port_vk_dc_layout;
			if (vkCreateComputePipelines(port_vk_device, port_vk_code, 1, &info, NULL, &port_vk_order_pipeline) == VK_SUCCESS)
				port_vk_order_state = 1;
		}
		free(w);
	}
	return port_vk_order_state > 0 && port_vk_dc_room((VkDeviceSize)image->width * image->height * 8);
}

/* the words at the buffer's start into the other order, behind them */
static void port_vk_order_run(struct port_vulkan_image const *image, int back)
{
	uint32_t const pixels = image->width * image->height;
	uint32_t const wide = (uint32_t)__builtin_ctz(image->width), high = (uint32_t)__builtin_ctz(image->height);
	uint32_t const pushed[3] = {pixels, 0, wide | (wide < high ? wide : high) << 8 | (back ? 0x10000u : 0)};
	port_vk_dc_barrier(VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
		VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT);
	vkCmdBindPipeline(port_vk_commands, VK_PIPELINE_BIND_POINT_COMPUTE, port_vk_order_pipeline);
	port_vk_state_forget();
	vkCmdBindDescriptorSets(port_vk_commands, VK_PIPELINE_BIND_POINT_COMPUTE, port_vk_dc_layout, 0, 1, &port_vk_dc_set,
		0, NULL);
	vkCmdPushConstants(port_vk_commands, port_vk_dc_layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pushed), pushed);
	vkCmdDispatch(port_vk_commands, pixels / 64, 1, 1);
}

/* a swizzled target's image into the carry buffer, recorded: no wait */
static int port_vk_swizzled_carry(struct port_vulkan_image *image)
{
	DWORD const end = image->physical + image->pitch * image->height;
	VkDeviceSize const bytes = (VkDeviceSize)image->pitch * image->height;
	VkBufferImageCopy region;
	VkBufferCopy copy;
	if (!port_vk_swizzled_carriable(image) || !port_vk_carry_ready() || !port_vk_order_ready(image) || !port_vk_begin() ||
		!port_vk_ranges_add(&port_vk_carried, image->physical, end))
		return 0;
	port_vk_close_pass();
	/* the buffer's words are free to write (as port_vk_depth_colour) */
	port_vk_dc_barrier(VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
		VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
		VK_ACCESS_TRANSFER_WRITE_BIT);
	port_vk_layout(image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
	port_vk_copy_region(image, &region);
	port_time_count(PORT_COUNT_COPIES);
	port_vk_close_pass();
	vkCmdCopyImageToBuffer(port_vk_commands, image->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, port_vk_dc_buffer, 1,
		&region);
	port_vk_order_run(image, 0);
	/* the words written, and what earlier commands did with the carry
	   buffer done, before they go there */
	port_vk_dc_barrier(VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT,
		VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
		VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT);
	memset(&copy, 0, sizeof(copy));
	copy.srcOffset = bytes;
	copy.dstOffset = image->physical;
	copy.size = bytes;
	port_time_count(PORT_COUNT_COPIES);
	vkCmdCopyBuffer(port_vk_commands, port_vk_dc_buffer, port_vk_carry, 1, &copy);
	/* for the commands after, and the host's read when they come to the
	   memory */
	port_vk_dc_barrier(VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
		VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_HOST_BIT,
		VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_HOST_READ_BIT);
	port_vk_carry_busy_add(image->physical, end);
	port_vk_carry_count[PORT_CARRY_PARKED]++;
	return 1;
}

/* a swizzled target's image filled over carried bytes (port_vk_upload; what
   is not carried goes from the memory into the buffer first) */
static int port_vk_swizzled_fill(struct port_vulkan_image *image)
{
	DWORD const start = image->physical, end = start + image->pitch * image->height;
	VkDeviceSize const bytes = (VkDeviceSize)image->pitch * image->height;
	VkBufferImageCopy region;
	VkBufferCopy copy;
	if (!port_vk_carry_gaps(start, end) || !port_vk_begin())
		return 0;
	port_vk_close_pass();
	port_vk_dc_barrier(VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
		VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
		VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT);
	memset(&copy, 0, sizeof(copy));
	copy.srcOffset = start;
	copy.size = bytes;
	port_time_count(PORT_COUNT_COPIES);
	vkCmdCopyBuffer(port_vk_commands, port_vk_carry, port_vk_dc_buffer, 1, &copy);
	port_vk_order_run(image, 1);
	port_vk_dc_barrier(VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
		VK_ACCESS_TRANSFER_READ_BIT);
	port_vk_layout(image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
	port_vk_copy_region(image, &region);
	region.bufferOffset = bytes;
	port_time_count(PORT_COUNT_COPIES);
	vkCmdCopyBufferToImage(port_vk_commands, port_vk_dc_buffer, image->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
		&region);
	port_vk_carry_busy_add(start, end);
	image->memory_newer = 0;
	port_target_counts.uploads++;
	port_vk_carry_count[PORT_CARRY_FILLED]++;
	return 1;
}

/* a render target the game reads as a texture, where the texture is the
   target's whole surface in the format the target is drawn in (32 bits,
   linear; 0x1e reads its alpha as 1): read from the target's own image,
   which holds what the backend drew, through a view of the texture's
   format, so its pixels need not come to the memory. Round 348: so is a
   swizzled target read as its swizzled texture (0x06 or 0x07, the twins
   of 0x12 and 0x1e) with no level past level 0 read: the image holds the
   level in rows, as the texture's coordinates address it. NULL when it
   is not such a texture. */
static struct port_vulkan_texture *port_vk_target_texture(struct port_sampler const *s, uint64_t draw,
	DWORD drawing)
{
	struct port_vulkan_image *held = port_vk_image_at(s->physical);
	struct port_vulkan_texture *texture = NULL;
	VkImageViewCreateInfo view_info;
	DWORD format = port_format_linear_of(s->format);
	int i;
	/* round 353: a shadow map: a depth target read as a depth texture of
	   its own size and pitch through the shadow compare, whose depths
	   port_vk_texture_of asks for raw (PORT_SHADOW_RAW): the raw depths are
	   made from the depth image on the host device, as the depth buffer's
	   words are (port_vk_depth_colour), so the image need not come to the
	   memory (before, a copy back with a wait for each map a light pass
	   drew: 104 in a run of 1,200 s, all on the title menus and the first
	   level's start).
	   HALO2_PORT_VULKAN_SHADOW_RAW=0 keeps the way through the memory. */
	if (held && held->depth && s->format == PORT_SHADOW_FORMAT && s->shadow_function == PORT_SHADOW_RAW &&
		!s->cube && !s->volume && held->physical == s->physical && held->width == s->width &&
		held->height == s->height)
	{
		static int on = -1;
		if (on < 0)
		{
			char const *v = getenv("HALO2_PORT_VULKAN_SHADOW_RAW");
			on = !(v && v[0] == '0' && !v[1]);
		}
		if (!on || !s->linear || s->swizzled || s->mip_reads || held->pitch != s->pitch)
		{
			port_vk_dc_count[3]++;
			return NULL;
		}
		return port_vk_depth_colour(s, held, draw, PORT_SHADOW_FORMAT);
	}
	if (!held || s->cube || s->volume || s->palette || (format != 0x12 && format != 0x1e) ||
		held->physical != s->physical || held->width != s->width || held->height != s->height)
		return NULL;
	/* round 352: the depth buffer read as a linear 32-bit colour texture
	   of its own size and pitch: its words made on the host device */
	if (held->depth)
	{
		if (!s->linear || s->swizzled || format != s->format || held->pitch != s->pitch)
		{
			port_vk_dc_count[1]++;
			return NULL;
		}
		return port_vk_depth_colour(s, held, draw, format);
	}
	if (held->swizzled ? !s->swizzled || format == s->format || s->mip_reads :
		!s->linear || format != s->format || held->pitch != s->pitch)
		return NULL;
	/* the target this draw draws into: a copy of it (round 351) */
	if (held->physical == drawing)
		return port_vk_carries ? port_vk_target_snapshot(s, held, draw, format) : NULL;
	for (i = 0; i < port_vk_texture_top && !texture; i++)
		if (port_vk_textures[i].used && port_vk_textures[i].target == held && port_vk_textures[i].format == s->format)
			texture = &port_vk_textures[i];
	if (!texture)
	{
		texture = port_vk_texture_room(0, draw);
		if (!texture)
			return NULL;
		memset(texture, 0, sizeof(*texture));
		memset(&view_info, 0, sizeof(view_info));
		view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
		view_info.image = held->image;
		view_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
		view_info.format = VK_FORMAT_B8G8R8A8_UNORM;
		if (format == 0x1e)
			view_info.components.a = VK_COMPONENT_SWIZZLE_ONE;
		view_info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
		view_info.subresourceRange.levelCount = 1;
		view_info.subresourceRange.layerCount = 1;
		if (vkCreateImageView(port_vk_device, &view_info, NULL, &texture->view) != VK_SUCCESS)
		{
			texture->view = VK_NULL_HANDLE;
			return NULL;
		}
		texture->used = 1;
		texture->filled = 1;
		texture->target = held;
		texture->image = held->image;
		texture->bits = s->bits;
		texture->format = s->format;
		texture->width = s->width;
		texture->height = s->height;
		texture->pitch = s->pitch;
		texture->size = s->size;
		texture->levels = 1;
	}
	/* what the game wrote into its memory goes to the image first; then
	   the image is read by the fragment shaders */
	if (!port_vk_bring_memory(held) || !port_vk_begin())
		return NULL;
	port_vk_layout(held, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
	texture->used_at = draw;
	port_vk_pixel_count[PORT_VKP_TARGET_READS]++;
	return texture;
}

/* round 360: textures as images of bytes. The software path's texel reads
   (graphics_pixel.c's port_texel_bytes and port_block_texel, which
   port_sampler_decode runs over a level) give each channel of the formats
   below as a whole number k over that channel's divisor d, k from 0 to d:
   its tables port_over_255, port_over_63, port_over_31 and port_over_15
   hold the single-precision divisions (1.0 is 255 over 255, 0.0 is 0 over
   255). Such a texture's image is one of bytes (VK_FORMAT_R8G8B8A8_UNORM,
   red first) holding each k; the fragment shaders take each k back from
   the byte read and divide it by its channel's divisor (graphics_shader.c's
   port_tap_bytes_ids, as for a render target's own image, with each
   stage's divisors in the uniforms: port_vk_pixel_uniforms), the same
   single-precision division, so the same value as the software path's. A
   texel is a quarter of the bytes. llvmpipe reads a byte texel for eight
   pixels with one gather instruction and a four-float texel a pixel at a
   time with plain loads; on the host measured the
   gather is the slower, and with the division the byte images cost 2 to
   7% more of the host device's time on map C, so they are off by default
   there.

   A graphics card has them by default. It keeps the texels it has just read
   close by, so four reads side by side cost it little, and an image of
   fours is four times the bytes to write, to send to the card and to keep
   in its memory: where a view turns or something new comes in sight, up to
   108 MB of them in one frame, which used the ring up three times over with
   a wait for the card each time. And a shape is then the same whatever the
   bitmap's format is (the divisors come with the draw), so a level has fewer
   shapes to make ahead, and a particle whose bitmap is of another format
   than its material's draws with one that is there.

   The byte readers give k directly. Where both decline, every channel is
   checked (k over d must be the decoded value, bit for bit). If one fails,
   the texture is made again of four floats, and its format is not made of
   bytes again. Four floats stay for a volume (port_level3_ids reads its own
   texels), a depth texture's raw depths and any other format.
   HALO2_PORT_VULKAN_TEXTURE_BYTES: 1, images of bytes; 0, of fours, or four
   floats where those are off too; unset, 1 on a card and 0 where the
   processor draws (port_vk_texture_bytes_mode, above) */
static unsigned char port_vk_bytes_refused[256];     /* formats found not whole numbers (made of floats since) */
/* the counts (port_vulkan_texture_byte_counts): images made of bytes, of
   four floats (not a render target's own), fillings of bytes, textures
   made again of floats (a channel not a whole number over its divisor) */
static unsigned long long port_vk_byte_counts[4];
static float port_vk_over[4][256];                   /* k / 255, 63, 31 and 15: port_over_255 and the rest */
static int port_vk_over_made;
static float *port_vk_decoded;                       /* a level's decoded texels, before their bytes */
static size_t port_vk_decoded_room;

static int port_vk_texture_bytes_on(void)
{
	if (port_vk_texture_bytes_mode < 0)
	{
		char const *v = getenv("HALO2_PORT_VULKAN_TEXTURE_BYTES");
		port_vk_texture_bytes_mode = v && (*v == '0' || *v == '1') && !v[1] ? *v == '1' : !port_vk_processor;
	}
	return port_vk_texture_bytes_mode;
}

/* round 372 (speed): textures as images of fours. A filtered read weighs
   four texels, and a fetch is what a read costs on the software host device
   (map C: the texel reads were 77% of the drawing
   threads' time, and as much for a texel of four bytes as for one of four
   floats). So each texel of such an image holds the bytes of the four
   texels a read there weighs: its own, the one after it, the one below and
   the one below and after, the texture taken to repeat (graphics_shader.c's
   port_four_fetch_ids says how a read that does not repeat uses it): one
   fetch where there were four, in the memory of the four floats. The bytes
   are the images of bytes' (port_vulkan_texture_level),
   and the same formats have them. The shaders must know of it, so it goes
   with the constants in the shader's key (HALO2_PORT_VULKAN_FIXED_STATE);
   HALO2_PORT_VULKAN_TEXTURE_BYTES=1 comes before it */
static unsigned long long port_vk_four_counts[2];    /* images made, fillings */

static int port_vk_texture_fours_on(void)
{
	if (port_vk_texture_fours_mode < 0)
	{
		char const *v = getenv("HALO2_PORT_VULKAN_TEXTURE_FOURS");
		port_vk_texture_fours_mode = !(v && v[0] == '0' && !v[1]);
	}
	return port_vk_texture_fours_mode && port_vk_fixed_state;
}

/* the divisors of a sampler's texture's four channels (red, green, blue,
   alpha) when its image is one of bytes, 4 (the bytes a texel), or of
   fours, PORT_VK_FOURS; else 16 (four floats; divisors untouched). The formats as graphics_pixel.c's
   port_texel_kind lists them */
static DWORD port_vk_texture_divisors(struct port_sampler const *s, float divisors[4])
{
	float d[4] = {255.0f, 255.0f, 255.0f, 255.0f};
	/* (signed parts are no whole number over a divisor) */
	if (!(port_vk_texture_bytes_on() || port_vk_texture_fours_on()) || s->volume || s->signs || s->format >= 256 ||
		port_vk_bytes_refused[s->format])
		return 16;
	switch (s->format)
	{
	case 0x04: case 0x1d:                         /* 4-4-4-4: port_over_15 */
		d[0] = d[1] = d[2] = d[3] = 15.0f;
		break;
	case 0x02: case 0x10: case 0x03: case 0x1c:   /* 1-5-5-5: port_over_31, the alpha 1 or 0 */
		d[0] = d[1] = d[2] = 31.0f;
		break;
	case 0x05: case 0x11:                         /* 5-6-5: port_over_31 and port_over_63, the alpha 1 */
		d[0] = d[2] = 31.0f;
		d[1] = 63.0f;
		break;
	case 0x06: case 0x12: case 0x07: case 0x1e:   /* 8-8-8-8 words, the greys, alpha alone, the palette and */
	case 0x00: case 0x13: case 0x01: case 0x1b:   /* the blocks: port_over_255 */
	case 0x19: case 0x1f: case 0x1a: case 0x20:
	case 0x0b: case 0x0c: case 0x0e: case 0x0f:
		break;
	default:                                      /* the shadow compare's raw depths, a format not read */
		return 16;
	}
	memcpy(divisors, d, sizeof(d));
	return port_vk_texture_bytes_on() ? 4 : PORT_VK_FOURS;
}

/* Keep the previous byte reader and packing loop together for comparison.
   HALO2_PORT_PIXEL_DECODE=0 goes further, through the float values. */
static int port_vk_texture_pack_on(void)
{
	static int on = -1;
	if (on < 0)
	{
		char const *v = getenv("HALO2_PORT_VULKAN_TEXTURE_PACK");
		on = !(v && !strcmp(v, "0"));
	}
	return on;
}

/* one level's face (a volume's slice) of a texture, as the software path
   reads it, written as bytes at out: each channel's k with its value k over
   the channel's divisor. The column table in port_sampler_decode_bytes
   also takes a swizzled volume read as flat. What neither reader takes
   is decoded to values (port_sampler_decode), and 0 is the
   answer where one is not such a k over its divisor, bit for bit (nothing
   else to be trusted then) */
static int port_vk_texels_to_bytes(struct port_sampler const *s, DWORD level, DWORD face, size_t texels,
	float const divisors[4], unsigned char *out)
{
	size_t i, values = texels * 4;
	int c, table[4];
	if (port_sampler_decode_bytes(s, level, face, (uint32_t *)(void *)out))
		return 1;
	if (!port_vk_over_made)
	{
		static float const by[4] = {255.0f, 63.0f, 31.0f, 15.0f};
		int t, k;
		for (t = 0; t < 4; t++)
			for (k = 0; k < 256; k++)
				port_vk_over[t][k] = k <= (int)by[t] ? (float)k / by[t] : -1.0f;
		port_vk_over_made = 1;
	}
	for (c = 0; c < 4; c++)
	{
		table[c] = divisors[c] == 255.0f ? 0 : divisors[c] == 63.0f ? 1 : divisors[c] == 31.0f ? 2 :
			divisors[c] == 15.0f ? 3 : -1;
		if (table[c] < 0)
			return 0;
	}
	if (values > port_vk_decoded_room)
	{
		float *more = realloc(port_vk_decoded, values * sizeof(float));
		if (!more)
			return 0;
		port_vk_decoded = more;
		port_vk_decoded_room = values;
	}
	port_sampler_decode(s, level, face, port_vk_decoded);
	for (i = 0; i < values; i++)
	{
		float value = port_vk_decoded[i], d = divisors[i & 3], scaled = value * d + 0.5f;
		uint32_t got, wanted;
		int k;
		/* the k nearest value * d (a value that is k over d is within far
		   less than a half of it), then its division compared bit for bit */
		if (!(scaled >= 0.0f && scaled < d + 1.0f))
			return 0;
		k = (int)scaled;
		memcpy(&got, &value, 4);
		memcpy(&wanted, &port_vk_over[table[i & 3]][k], 4);
		if (got != wanted)
			return 0;
		out[i] = (unsigned char)k;
	}
	return 1;
}

/* The earlier packing loop, one pair from each row at a time. */
static void port_vk_texels_to_fours(uint32_t const *bytes, DWORD width, DWORD height, BYTE *out)
{
	DWORD x, y;
	for (y = 0; y < height; y++)
	{
		uint32_t const *row = bytes + (size_t)y * width, *below = y + 1 < height ? row + width : bytes;
		uint32_t four[4];
		for (x = 0; x + 1 < width; x++, out += 16)
			_mm_storeu_si128((__m128i *)(void *)out, _mm_unpacklo_epi64(
				_mm_loadl_epi64((__m128i const *)(void const *)(row + x)),
				_mm_loadl_epi64((__m128i const *)(void const *)(below + x))));
		four[0] = row[x];
		four[1] = row[0];
		four[2] = below[x];
		four[3] = below[0];
		memcpy(out, four, sizeof(four));
		out += 16;
	}
}

/* One face in the staging buffer. Only fours need an intermediate row
   of texels for each row of the image. Refill it even for a texture at
   the same address, since the game can rewrite it or its palette. */
int port_vulkan_texture_level(struct port_sampler const *s, DWORD level, DWORD face, float const divisors[4],
	int fours, int pack, BYTE *out)
{
	static uint32_t *bytes;
	static size_t room;
	DWORD width = level ? s->mips[level].width : s->width, height = level ? s->mips[level].height : s->height;
	size_t texels = (size_t)width * height;
	BYTE *to = out;
	if (fours)
	{
		if (texels > room)
		{
			uint32_t *more = realloc(bytes, texels * sizeof(*bytes));
			if (!more)
				return 0;
			bytes = more;
			room = texels;
		}
		to = (BYTE *)bytes;
	}
	if (pack && port_sampler_bytes(s, level, face, divisors, to))
	{
		if (fours)
			port_texels_fours(bytes, width, height, out);
		return 1;
	}
	if (!port_vk_texels_to_bytes(s, level, face, texels, divisors, to))
		return 0;
	if (fours)
		port_vk_texels_to_fours(bytes, width, height, out);
	return 1;
}

/* the image of a sampler's texture: four floats a texel, six layers for a
   cube map (the faces in the order the software path reads them, +x, -x,
   +y, -y, +z, -z; the view is of six flat layers, and the fragment shader
   chooses the layer and the place on it as the software path chooses the
   face: graphics_lod.h), with every level the sampler found (each half
   the one before, down to one texel at most: Vulkan's rule for an
   image's levels too). A volume (round 343) has its level 0's slices as
   layers, and each later level fills as many of them as it is deep (the
   shader reads no layer past the level's depth): a layered flat image,
   whose eight texels a read weighs the shader fetches and weighs itself,
   as the software path does */
static uint32_t port_vk_texture_layers(struct port_sampler const *s)
{
	return s->volume ? (s->depth ? s->depth : 1) : s->cube ? 6 : 1;
}

/* round 360: texel_bytes 4 an image of bytes, with its channels'
   divisors (port_vk_texture_divisors), 16 one of four floats; round 372:
   PORT_VK_FOURS one of fours, with the divisors */
static int port_vk_texture_create(struct port_vulkan_texture *texture, struct port_sampler const *s,
	DWORD texel_bytes, float const divisors[4])
{
	VkImageCreateInfo image_info;
	VkImageViewCreateInfo view_info;
	VkMemoryRequirements requirements;
	uint32_t faces = port_vk_texture_layers(s);
	uint32_t format = texel_bytes == 4 ? VK_FORMAT_R8G8B8A8_UNORM : texel_bytes == PORT_VK_FOURS ?
		VK_FORMAT_R32G32B32A32_SINT : VK_FORMAT_R32G32B32A32_SFLOAT;
	memset(texture, 0, sizeof(*texture));
	texture->used = 1;
	texture->texel_bytes = texel_bytes == 4 || texel_bytes == PORT_VK_FOURS ? texel_bytes : 16;
	if (texture->texel_bytes != 16)
		memcpy(texture->divisors, divisors, sizeof(texture->divisors));
	texture->bits = s->bits;
	texture->palette = s->palette;
	texture->format = s->format;
	texture->kind = s->kind | (int)(s->signs << 8);
	texture->width = s->width;
	texture->height = s->height;
	texture->pitch = s->pitch;
	texture->size = s->size;
	texture->face_bytes = s->face_bytes;
	texture->levels = s->mip_levels ? s->mip_levels : 1;
	texture->cube = s->cube;
	texture->volume = s->volume;
	texture->depth = s->depth;
	texture->layers = faces;
	texture->swizzled = s->swizzled;
	texture->layout = VK_IMAGE_LAYOUT_UNDEFINED;
	memset(&image_info, 0, sizeof(image_info));
	image_info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
	image_info.imageType = VK_IMAGE_TYPE_2D;
	image_info.format = format;
	image_info.extent.width = s->width;
	image_info.extent.height = s->height;
	image_info.extent.depth = 1;
	image_info.mipLevels = texture->levels;
	image_info.arrayLayers = faces;
	image_info.samples = VK_SAMPLE_COUNT_1_BIT;
	image_info.tiling = VK_IMAGE_TILING_OPTIMAL;
	image_info.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
	image_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
	image_info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
	/* round 380: no more than the device takes (the specification promises
	   256 layers, and a volume may be 512 deep; a driver need not say no):
	   the software path draws with it, which reads the game's memory */
	if (faces > port_vk_layers_most || s->width > port_vk_side_most || s->height > port_vk_side_most)
	{
		port_graphics_note("graphics: a texture has more layers, or is larger, than the host device takes: its draws are the "
			"software path's");
		return 0;
	}
	if (port_vk_create_image(port_vk_device, &image_info, NULL, &texture->image) != VK_SUCCESS)
		return 0;
	vkGetImageMemoryRequirements(port_vk_device, texture->image, &requirements);
	if (!port_vk_block_take(texture, &requirements) &&
		(texture->block || !port_vk_allocate(&requirements, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, &texture->memory) ||
		vkBindImageMemory(port_vk_device, texture->image, texture->memory, 0) != VK_SUCCESS))
		return 0;
	texture->bytes = (size_t)requirements.size;
	port_vk_texture_held(texture);
	memset(&view_info, 0, sizeof(view_info));
	view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
	view_info.image = texture->image;
	view_info.viewType = s->cube || s->volume ? VK_IMAGE_VIEW_TYPE_2D_ARRAY : VK_IMAGE_VIEW_TYPE_2D;
	view_info.format = format;
	view_info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	view_info.subresourceRange.levelCount = texture->levels;
	view_info.subresourceRange.layerCount = faces;
	return vkCreateImageView(port_vk_device, &view_info, NULL, &texture->view) == VK_SUCCESS;
}

/* a texture image to the layout the next command needs: written by a
   copy, or read by the fragment shaders */
static void port_vk_texture_layout(struct port_vulkan_texture *texture, uint32_t layout)
{
	VkImageMemoryBarrier barrier;
	VkFlags source_stage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, source_access = 0, target_stage, target_access;
	if (texture->layout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)
	{
		source_stage = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
		source_access = VK_ACCESS_SHADER_READ_BIT;
	}
	else if (texture->layout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL)
	{
		source_stage = VK_PIPELINE_STAGE_TRANSFER_BIT;
		source_access = VK_ACCESS_TRANSFER_WRITE_BIT;
	}
	if (layout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL)
	{
		target_stage = VK_PIPELINE_STAGE_TRANSFER_BIT;
		target_access = VK_ACCESS_TRANSFER_WRITE_BIT;
	}
	else
	{
		target_stage = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
		target_access = VK_ACCESS_SHADER_READ_BIT;
	}
	memset(&barrier, 0, sizeof(barrier));
	barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
	barrier.srcAccessMask = source_access;
	barrier.dstAccessMask = target_access;
	barrier.oldLayout = texture->layout;
	barrier.newLayout = layout;
	barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	barrier.image = texture->image;
	barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	barrier.subresourceRange.levelCount = texture->levels ? texture->levels : 1;
	barrier.subresourceRange.layerCount = texture->layers ? texture->layers : 1;
	port_vk_close_pass();
	port_time_count(PORT_COUNT_BARRIERS);
	vkCmdPipelineBarrier(port_vk_commands, source_stage, target_stage, 0, 0, NULL, 0, NULL, 1, &barrier);
	texture->layout = layout;
}

/* round 352: the bytes a texture's image is made from, in the order the
   hash takes them: level 0 of each face (hashed: the faces, or 1 for a
   volume, whose slices are its bytes in one run), then each later level of
   each face, then the palette. op 0 counts them; 1 compares them with
   kept (1 at the first difference, else 0); 2 copies them into kept */
static size_t port_vk_texture_spans(struct port_sampler const *s, DWORD levels, DWORD hashed, unsigned char *kept,
	int op)
{
	size_t at = 0;
	DWORD level, face;
	for (level = 0; level < levels; level++)
		for (face = 0; face < hashed; face++)
		{
			unsigned char const *from = s->bits + (size_t)face * s->face_bytes + (level ? s->mips[level].offset : 0);
			size_t size = level ? s->mips[level].size : s->size;
			if (op == 1)
				port_vk_memory_compares[1] += size;
			if (op == 1 && memcmp(kept + at, from, size))
				return 1;
			if (op == 2)
				memcpy(kept + at, from, size);
			at += size;
		}
	if (s->palette)
	{
		if (op == 1)
			port_vk_memory_compares[1] += 256 * sizeof(DWORD);
		if (op == 1 && memcmp(kept + at, s->palette, 256 * sizeof(DWORD)))
			return 1;
		if (op == 2)
			memcpy(kept + at, s->palette, 256 * sizeof(DWORD));
		at += 256 * sizeof(DWORD);
	}
	return op == 1 ? 0 : at;
}

/* the hash of those bytes (before round 352 at every draw; now for a
   texture whose copy could not be made, or with the compare off) */
static uint64_t port_vk_texture_hash(struct port_sampler const *s, DWORD levels, DWORD hashed)
{
	uint64_t hash = 0xcbf29ce484222325ull;
	DWORD face, level;
	for (face = 0; face < hashed; face++)
		hash = port_vk_hash(hash, s->bits + (size_t)face * s->face_bytes, s->size);
	for (level = 1; level < levels; level++)
		for (face = 0; face < hashed; face++)
			hash = port_vk_hash(hash, s->bits + (size_t)face * s->face_bytes + s->mips[level].offset, s->mips[level].size);
	if (s->palette)
		hash = port_vk_hash(hash, (unsigned char const *)s->palette, 256 * sizeof(DWORD));
	return hash;
}

static int port_vk_texture_compare_on(void)
{
	if (port_vk_texture_compares < 0)
	{
		char const *v = getenv("HALO2_PORT_VULKAN_TEXTURE_COMPARE");
		port_vk_texture_compares = !(v && v[0] == '0' && !v[1]);
	}
	return port_vk_texture_compares;
}

/* round 357: HALO2_PORT_VULKAN_TEXTURE_EPOCH, read once (above) */
static int port_vk_texture_epoch_mode(void)
{
	if (port_vk_texture_epochs < 0)
	{
		char const *v = getenv("HALO2_PORT_VULKAN_TEXTURE_EPOCH");
		port_vk_texture_epochs = v && v[0] == '0' && !v[1] ? 0 : v && !strcmp(v, "check") ? 2 : 1;
	}
	return port_vk_texture_epochs;
}

/* a texture just filled keeps a copy of its bytes for the next draw's
   compare; with no room for it, their hash */
static void port_vk_texture_keep(struct port_vulkan_texture *texture, struct port_sampler const *s, DWORD levels,
	DWORD hashed)
{
	size_t total = port_vk_texture_spans(s, levels, hashed, NULL, 0);
	/* round 362: the memory port_vk_texture_spans takes them from (level 0
	   of each face, then each later level of each face) */
	size_t end = s->size + (size_t)(hashed ? hashed - 1 : 0) * s->face_bytes;
	DWORD level;
	for (level = 1; level < levels; level++)
	{
		size_t last = (size_t)(hashed ? hashed - 1 : 0) * s->face_bytes + s->mips[level].offset + s->mips[level].size;
		if (last > end)
			end = last;
	}
	texture->kept_low = s->bits;
	texture->kept_high = s->bits + end;
	if (!texture->kept || texture->kept_size != total)
	{
		free(texture->kept);
		texture->kept = malloc(total ? total : 1);
		texture->kept_size = texture->kept ? total : 0;
	}
	if (texture->kept)
	{
		port_vk_texture_spans(s, levels, hashed, texture->kept, 2);
		/* round 357: the copy is the memory's bytes in this epoch */
		texture->compared_epoch = port_memory_epoch;
	}
	else
	{
		texture->hash = port_vk_texture_hash(s, levels, hashed);
		port_vk_compare_count[2]++;
	}
}

/* round 353: the copies back to the memory that a texture read of a render
   target's memory and a clear of some channels asked for, by kind, for
   the notes (port_vulkan_back_kinds_text): the first eight kinds seen,
   each with its count, and the copies of any later kind together. What
   the title menus still copied back after round 352's depth buffer read
   as colour bytes on the host device. */
struct port_vk_back_kind
{
	int what;                            /* PORT_DOWNLOAD_TEXTURE or PORT_DOWNLOAD_CLEAR */
	DWORD target_width, target_height, target_pitch;
	int target_depth, target_swizzled;
	/* a texture read: the texture's place within the target's memory and
	   its shape; a clear: the channels' mask in format */
	DWORD offset, format, width, height, pitch, levels;
	int linear, swizzled, cube, volume, palette;
	/* an image parked or retired with its pixels newer for another target
	   over its memory: that target's place (offset, from the image's
	   start), shape (width, height, pitch) and kind */
	int other_depth, other_swizzled;
	unsigned long count;
};
#define PORT_VK_BACK_KINDS 8
static struct port_vk_back_kind port_vk_back_kinds[PORT_VK_BACK_KINDS];
static unsigned long port_vk_back_kinds_other;

static void port_vk_back_kind_add(struct port_vk_back_kind *added);

static void port_vk_back_kind_count(int what, struct port_vulkan_image const *held, struct port_sampler const *s,
	DWORD mask)
{
	struct port_vk_back_kind kind;
	memset(&kind, 0, sizeof(kind));
	kind.what = what;
	kind.target_width = held->width;
	kind.target_height = held->height;
	kind.target_pitch = held->pitch;
	kind.target_depth = held->depth;
	kind.target_swizzled = held->swizzled;
	if (s)
	{
		kind.offset = s->physical - held->physical;
		kind.format = s->format;
		kind.width = s->width;
		kind.height = s->height;
		kind.pitch = s->pitch;
		kind.levels = s->mip_reads ? (s->mip_levels ? s->mip_levels : 1) : 1;
		kind.linear = s->linear;
		kind.swizzled = s->swizzled;
		kind.cube = s->cube;
		kind.volume = s->volume;
		kind.palette = s->palette != NULL;
	}
	else
		kind.format = mask;
	port_vk_back_kind_add(&kind);
}

/* an image parked or retired with its pixels newer, for another target
   over its memory: its pixels come to the memory (a copy back) */
static void port_vk_back_kind_retired(struct port_vulkan_image const *image, struct port_target const *target)
{
	struct port_vk_back_kind kind;
	memset(&kind, 0, sizeof(kind));
	kind.what = PORT_DOWNLOAD_RETIRED;
	kind.target_width = image->width;
	kind.target_height = image->height;
	kind.target_pitch = image->pitch;
	kind.target_depth = image->depth;
	kind.target_swizzled = image->swizzled;
	kind.offset = target->physical - image->physical;
	kind.width = target->width;
	kind.height = target->height;
	kind.pitch = target->pitch;
	kind.other_depth = target->depth;
	kind.other_swizzled = target->swizzled;
	port_vk_back_kind_add(&kind);
}

static void port_vk_back_kind_add(struct port_vk_back_kind *added)
{
	struct port_vk_back_kind kind = *added;
	int i;
	for (i = 0; i < PORT_VK_BACK_KINDS; i++)
	{
		struct port_vk_back_kind *entry = &port_vk_back_kinds[i];
		if (!entry->count)
		{
			kind.count = 1;
			*entry = kind;
			return;
		}
		kind.count = entry->count;
		if (!memcmp(entry, &kind, sizeof(kind)))
		{
			entry->count++;
			return;
		}
	}
	port_vk_back_kinds_other++;
}

/* the texture a stage reads, its image holding what the memory holds now;
   NULL when the backend cannot take it. draw: this draw's number (a
   texture it reads is not let go for another of its stages). Round 352:
   compare: the bytes were compared with the entry's copy (same: no
   change), else hash is their hash */
static struct port_vulkan_texture *port_vk_texture_filled(struct port_sampler const *s,
	struct port_vulkan_texture *texture, size_t need, uint64_t draw, uint64_t hash, int compare, int same,
	DWORD hashed, DWORD faces, DWORD levels, size_t face_texels, DWORD texel_bytes, float const divisors[4]);

/* round 364: the texture table's entry for a sampler's texture, found
   first through a hint where the table was searched before. The search
   (port_vk_texture_of) went through the table entry by entry from the
   start at every stage of every draw, each entry on cache lines of its
   own: on map C about a tenth of the backend's own time on the main
   thread. A texture the game reads (not a render target's image, not a
   snapshot) has one entry at most for its key: an entry is made only
   after the search found none for the key (port_vk_texture_filled), its
   key is written once when it is made and stays until the entry is
   destroyed (a texture's image made again of four floats in its place
   takes the new key with it, its format's bytes refused from then on),
   and a depth texture's image of colours (port_vk_depth_colour) keeps no
   memory, where every texture searched for has some. So the entry the
   hint names, where it is used and has the key, is the one the search
   finds, and the search alone is made where it has none or another key
   (the entry gone, or its slot given to another texture): the hint is
   taken from the search's answer. The hint for a texture's memory is one
   of PORT_VK_TEXTURE_HINTS slots, by its address.
   HALO2_PORT_VULKAN_TEXTURE_HINT: unset or 1, so; 0, the search alone at
   every stage, as before round 364; check, the search made too where the
   hint names an entry, and the two answers compared (a difference
   counted and told). The counts (port_vulkan_texture_hint_counts): the
   entries found through the hint, the searches, and with the check those
   compared and different */
#define PORT_VK_TEXTURE_HINTS 2048    /* round 374: before 512, for 256 textures */
static unsigned short port_vk_texture_hints[PORT_VK_TEXTURE_HINTS];   /* an entry's index plus 1; 0 none */
static int port_vk_texture_hint_mode_value = -1;
static unsigned long long port_vk_texture_hint_counts_of[4];

static int port_vk_texture_hint_mode(void)
{
	if (port_vk_texture_hint_mode_value < 0)
	{
		char const *v = getenv("HALO2_PORT_VULKAN_TEXTURE_HINT");
		port_vk_texture_hint_mode_value = v && !strcmp(v, "0") ? 0 : v && !strcmp(v, "check") ? 2 : 1;
	}
	return port_vk_texture_hint_mode_value;
}

static inline unsigned port_vk_texture_hint_slot(BYTE const *bits)
{
	uintptr_t address = (uintptr_t)bits;
	return (unsigned)((address >> 6) ^ (address >> 15) ^ (address >> 24)) & (PORT_VK_TEXTURE_HINTS - 1);
}

/* the search's test of an entry: a used texture the game reads, of the
   sampler's key */
static inline int port_vk_texture_has_key(struct port_vulkan_texture const *entry, struct port_sampler const *s,
	DWORD levels, DWORD texel_bytes)
{
	return entry->used && !entry->target && !entry->snapshot && entry->bits == s->bits && entry->palette == s->palette &&
		entry->format == s->format && entry->kind == (s->kind | (int)(s->signs << 8)) &&
		entry->width == s->width && entry->height == s->height && entry->pitch == s->pitch &&
		entry->size == s->size && entry->cube == s->cube && entry->face_bytes == s->face_bytes &&
		entry->swizzled == s->swizzled && entry->levels == levels && entry->volume == s->volume &&
		entry->depth == s->depth && entry->texel_bytes == texel_bytes;
}

/* the entry the search finds: the first of the key (NULL for none) */
static struct port_vulkan_texture *port_vk_texture_search(struct port_sampler const *s, DWORD levels,
	DWORD texel_bytes)
{
	int i;
	port_vk_texture_hint_counts_of[1]++;
	for (i = 0; i < port_vk_texture_top; i++)
		if (port_vk_texture_has_key(&port_vk_textures[i], s, levels, texel_bytes))
			return &port_vk_textures[i];
	return NULL;
}

void port_vulkan_texture_hint_counts(unsigned long long counts[4])
{
	int i;
	pthread_mutex_lock(&port_vulkan_lock);
	for (i = 0; i < 4; i++)
		counts[i] = port_vk_texture_hint_counts_of[i];
	pthread_mutex_unlock(&port_vulkan_lock);
}

static struct port_vulkan_texture *port_vk_texture_of(struct port_sampler const *s, uint64_t draw,
	DWORD drawing)
{
	/* a volume's layers: its slices, as many at each level as it is deep;
	   its bytes are hashed whole (one face of every slice) */
	DWORD faces = port_vk_texture_layers(s), levels = s->mip_levels ? s->mip_levels : 1, level;
	DWORD hashed = s->volume ? 1 : faces, texel_bytes;
	size_t face_texels, need;
	float divisors[4] = {255.0f, 255.0f, 255.0f, 255.0f};
	uint64_t hash = 0;
	struct port_vulkan_texture *texture = NULL;
	struct port_sampler raw;
	int compare = port_vk_texture_compare_on(), same = 0;
	if (!s->on || !s->bits || !s->width || !s->height)
		return NULL;
	/* round 354: the texture's bytes with every queued software draw in
	   them (a render target read as a texture) */
	port_raster_wait(PORT_STEP_BACKEND);
	/* a depth texture read through the shadow compare (round 344): its
	   image holds each texel's depth itself (PORT_SHADOW_RAW), which the
	   shaders compare before the filter weighs the texels
	   (graphics_shader.c's port_sample_shadow_ids) */
	if (s->format == PORT_SHADOW_FORMAT)
	{
		memcpy(&raw, s, sizeof(raw));
		raw.shadow_function = PORT_SHADOW_RAW;
		s = &raw;
	}
	/* a render target read from its own image, also under a colour sign (the
	   shader has it: the key's signs) */
	texture = port_vk_target_texture(s, draw, drawing);
	if (texture)
		return texture;
	/* round 360: the bytes of a texel: 4 an image of bytes, else 16 */
	texel_bytes = port_vk_texture_divisors(s, divisors);
	face_texels = (size_t)s->width * s->height * port_vk_texel_size(texel_bytes);
	need = face_texels * faces;
	/* the levels after level 0 (of each face) */
	for (level = 1; level < levels; level++)
		need += (size_t)s->mips[level].width * s->mips[level].height * port_vk_texel_size(texel_bytes) *
			(s->volume ? (s->mips[level].depth ? s->mips[level].depth : 1) : faces);
	if (need > PORT_VULKAN_STAGING_BYTES)
		return NULL;
	/* any other texture within a render target's memory: what the image
	   holds comes to the memory first (a read: the image stays as new) */
	{
		size_t span = s->size;
		for (level = 1; level < levels; level++)
			if (s->mips[level].offset + s->mips[level].size > span)
				span = s->mips[level].offset + s->mips[level].size;
		span += (size_t)(hashed - 1) * s->face_bytes;
		if (!port_vk_images_to_memory(s->physical, (DWORD)span, PORT_DOWNLOAD_TEXTURE, 0, s))
			return NULL;
		/* round 351: and what is still carried within the texture's bytes */
		if (!port_vk_carry_access(s->physical, (DWORD)span))
			return NULL;
	}
	/* round 364: through the hint where it names an entry of the key, else
	   the search (above port_vk_texture_of) */
	{
		int mode = port_vk_texture_hint_mode();
		unsigned slot = port_vk_texture_hint_slot(s->bits), hinted = port_vk_texture_hints[slot];
		if (mode && hinted && port_vk_texture_has_key(&port_vk_textures[hinted - 1], s, levels, texel_bytes))
		{
			texture = &port_vk_textures[hinted - 1];
			port_vk_texture_hint_counts_of[0]++;
			if (mode == 2)
			{
				struct port_vulkan_texture *searched = port_vk_texture_search(s, levels, texel_bytes);
				port_vk_texture_hint_counts_of[2]++;
				if (searched != texture)
				{
					port_vk_texture_hint_counts_of[3]++;
					fprintf(stderr, "graphics: the texture table's hint names entry %u, the search finds %d\n",
						hinted - 1, searched ? (int)(searched - port_vk_textures) : -1);
				}
			}
		}
		else
		{
			texture = port_vk_texture_search(s, levels, texel_bytes);
			if (texture)
				port_vk_texture_hints[slot] = (unsigned short)(texture - port_vk_textures + 1);
		}
	}
	/* round 349: the hash's time (graphics_time.c). Round 352: the bytes
	   compared with the copy the entry kept when it was last filled (a
	   texture of no entry yet is filled whatever its bytes); the hash for
	   an entry with no copy, and with the compare off */
	port_time_enter(PORT_TIME_HASH);
	if (compare && texture && texture->filled && !texture->kept)
		compare = 0;
	if (compare && texture && texture->filled && port_vk_texture_epoch_mode() == 1 &&
		texture->compared_epoch == port_memory_epoch)
	{
		/* round 357: compared or filled in this epoch: the memory is the
		   same as then */
		same = 1;
		port_vk_epoch_counts[0]++;
	}
	else if (compare && texture && texture->filled)
	{
		same = texture->kept_size == port_vk_texture_spans(s, levels, hashed, NULL, 0) &&
			!port_vk_texture_spans(s, levels, hashed, texture->kept, 1);
		port_vk_compare_count[0]++;
		port_vk_memory_compares[0]++;
		if (!same)
			port_vk_compare_count[1]++;
		if (port_vk_texture_epochs == 2 && texture->compared_epoch == port_memory_epoch)
		{
			port_vk_epoch_counts[1]++;
			if (!same)
				port_vk_epoch_counts[2]++;
		}
		if (same)
			texture->compared_epoch = port_memory_epoch;
	}
	else if (!compare)
		hash = port_vk_texture_hash(s, levels, hashed);
	port_time_leave();
	if (texture && texture->filled && (compare ? same : texture->hash == hash))
	{
		texture->used_at = draw;
		return texture;
	}
	/* a texture's making and filling: the textures' time
	   (graphics_time.c; a wait for room is the wait's) */
	port_slow_count(texture ? PORT_SLOW_TEXTURES_AGAIN : PORT_SLOW_TEXTURES, 1);
	port_slow_count(PORT_SLOW_TEXTURE_BYTES, (unsigned long)need);
	port_time_enter(PORT_TIME_TEXTURE);
	texture = port_vk_texture_filled(s, texture, need, draw, hash, compare, same, hashed, faces, levels, face_texels,
		texel_bytes, divisors);
	port_time_leave();
	return texture;
}

static struct port_vulkan_texture *port_vk_texture_filled(struct port_sampler const *s,
	struct port_vulkan_texture *texture, size_t need, uint64_t draw, uint64_t hash, int compare, int same,
	DWORD hashed, DWORD faces, DWORD levels, size_t face_texels, DWORD texel_bytes, float const divisors[4])
{
	struct port_vulkan_texture *slot;
	DWORD face, level;
	(void)face_texels;
	if (!texture)
	{
		/* room: the textures unread for longest go first */
		slot = port_vk_texture_room(need, draw);
		if (!slot)
			return NULL;
		if (!port_vk_texture_create(slot, s, texel_bytes, divisors))
		{
			port_vk_texture_destroy(slot);
			return NULL;
		}
		texture = slot;
		port_vk_pixel_count[PORT_VKP_TEXTURES_MADE]++;
		if (texel_bytes == PORT_VK_FOURS)
			port_vk_four_counts[0]++;
		else
			port_vk_byte_counts[texel_bytes == 4 ? 0 : 1]++;
	}
	texture->used_at = draw;
	if (!texture->filled || (compare ? !same : texture->hash != hash))
	{
		VkBufferImageCopy regions[PORT_SAMPLER_LEVELS];
		size_t offset, at;
		int whole;
	again:
		whole = 1;
		/* round 351: the staging's part is used up: the other part */
		if (port_vk_texture_staging_used + need + 16 > PORT_VULKAN_STAGING_BYTES && !port_vk_ring_turn())
			return NULL;
		if (!port_vk_begin())
			return NULL;
		offset = PORT_VK_PART * PORT_VULKAN_STAGING_BYTES + ((port_vk_texture_staging_used + 15) & ~(size_t)15);
		memset(regions, 0, sizeof(regions));
		/* each level after the one before, in the ring and in the image,
		   its faces one after the other (level 0's: a volume's slices);
		   as bytes, as fours of those same bytes, or as four floats */
		at = offset;
		for (level = 0; level < levels && level < PORT_SAMPLER_LEVELS && whole; level++)
		{
			DWORD width = level ? s->mips[level].width : s->width, height = level ? s->mips[level].height : s->height;
			size_t level_texels = (size_t)width * height;
			DWORD layers = level && s->volume ? (s->mips[level].depth ? s->mips[level].depth : 1) : faces;
			for (face = 0; face < layers && whole; face++)
			{
				unsigned char *out = port_vk_texture_staging_bytes + at + face * level_texels *
					port_vk_texel_size(texture->texel_bytes);
				if (texture->texel_bytes == PORT_VK_FOURS || texture->texel_bytes == 4)
					whole = port_vulkan_texture_level(s, level, face, texture->divisors,
						texture->texel_bytes == PORT_VK_FOURS, port_vk_texture_pack_on(), out);
				else
					port_sampler_decode(s, level, face, (float *)out);
			}
			regions[level].bufferOffset = at;
			regions[level].imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
			regions[level].imageSubresource.mipLevel = level;
			regions[level].imageSubresource.layerCount = layers;
			regions[level].imageExtent.width = width;
			regions[level].imageExtent.height = height;
			regions[level].imageExtent.depth = 1;
			at += level_texels * port_vk_texel_size(texture->texel_bytes) * layers;
		}
		if (!whole)
		{
			/* round 360: a channel that is not a whole number over its
			   divisor: the texture made again of four floats in its
			   place, and its format never of bytes again (nothing was
			   recorded for it yet; the ring's bytes written are unused) */
			port_vk_byte_counts[3]++;
			if (s->format < 256)
				port_vk_bytes_refused[s->format] = 1;
			port_graphics_note("graphics: a texture's channel is not a whole number over its divisor: its image made "
				"of four floats, and its format's since (counted)");
			need = need / port_vk_texel_size(texture->texel_bytes) * 16;
			port_vk_texture_destroy(texture);
			if (need > PORT_VULKAN_STAGING_BYTES || !port_vk_texture_create(texture, s, 16, NULL))
			{
				port_vk_texture_destroy(texture);
				return NULL;
			}
			texture->used_at = draw;
			port_vk_byte_counts[1]++;
			goto again;
		}
		port_vk_texture_layout(texture, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
		if (texture->texel_bytes == 4)
			port_vk_byte_counts[2]++;
		else if (texture->texel_bytes == PORT_VK_FOURS)
			port_vk_four_counts[1]++;
		port_time_count(PORT_COUNT_COPIES);
	port_vk_close_pass();
	vkCmdCopyBufferToImage(port_vk_commands, port_vk_texture_staging, texture->image,
			VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, levels, regions);
		port_vk_texture_layout(texture, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
		port_vk_texture_staging_used = offset - PORT_VK_PART * PORT_VULKAN_STAGING_BYTES + need;
		/* round 352: the copy for the next draw's compare (its time the
		   hash's), or the hash */
		if (compare)
		{
			port_time_enter(PORT_TIME_HASH);
			port_vk_texture_keep(texture, s, levels, hashed);
			port_time_leave();
		}
		else
		{
			free(texture->kept);
			texture->kept = NULL;
			texture->kept_size = 0;
			texture->hash = hash;
		}
		texture->filled = 1;
		port_vk_pixel_count[PORT_VKP_UPLOADS]++;
	}
	return texture;
}

/* the sampler of a stage: since round 342 one for every stage (the
   nearest texel, the edges clamped, no border colour), since the fragment
   shaders fetch each texel whole and filter, address and give the border
   colour themselves (graphics_shader.c's texel reads): the host device's
   filters, address modes and border colours read nothing. The arguments
   are kept for the callers; *no_border is never set. VK_NULL_HANDLE when
   the host device made none. */
static VkSampler port_vk_sampler_of(struct port_sampler const *s, uint32_t format, int *no_border)
{
	VkSamplerCreateInfo info;
	struct port_vulkan_sampler *entry = &port_vk_sampler_table[0];
	(void)s;
	(void)format;
	(void)no_border;
	if (port_vk_sampler_count)
		return entry->sampler;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
	info.magFilter = VK_FILTER_NEAREST;
	info.minFilter = VK_FILTER_NEAREST;
	info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
	info.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	info.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	info.maxAnisotropy = 1.0f;
	info.minLod = 0.0f;
	info.maxLod = (float)PORT_SAMPLER_LEVELS;
	info.borderColor = VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK;
	if (vkCreateSampler(port_vk_device, &info, NULL, &entry->sampler) != VK_SUCCESS)
		return VK_NULL_HANDLE;
	port_vk_sampler_count = 1;
	port_vk_pixel_count[PORT_VKP_SAMPLERS]++;
	return entry->sampler;
}

/* ---- the blend, the depth and the stencil state ---- */

/* a blend factor (the public OpenGL numbers render_state_set_blend_mode's tables hold,
   as graphics_pixel.c's port_factor reads them; any other is one) */
static uint32_t port_vk_blend_factor(DWORD factor)
{
	switch (factor)
	{
	case 0: return VK_BLEND_FACTOR_ZERO;
	case 0x300: return VK_BLEND_FACTOR_SRC_COLOR;
	case 0x301: return VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
	case 0x302: return VK_BLEND_FACTOR_SRC_ALPHA;
	case 0x303: return VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
	case 0x304: return VK_BLEND_FACTOR_DST_ALPHA;
	case 0x305: return VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;
	case 0x306: return VK_BLEND_FACTOR_DST_COLOR;
	case 0x307: return VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR;
	case 0x308: return VK_BLEND_FACTOR_SRC_ALPHA_SATURATE;
	case 0x8001: return VK_BLEND_FACTOR_CONSTANT_COLOR;
	case 0x8002: return VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_COLOR;
	case 0x8003: return VK_BLEND_FACTOR_CONSTANT_ALPHA;
	case 0x8004: return VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_ALPHA;
	default: return VK_BLEND_FACTOR_ONE;
	}
}

/* a blend operation (min, max, the two subtractions; any other adds) */
static uint32_t port_vk_blend_operation(DWORD operation)
{
	switch (operation)
	{
	case 0x8007: return VK_BLEND_OP_MIN;
	case 0x8008: return VK_BLEND_OP_MAX;
	case 0x800a: return VK_BLEND_OP_SUBTRACT;
	case 0x800b: return VK_BLEND_OP_REVERSE_SUBTRACT;
	default: return VK_BLEND_OP_ADD;
	}
}

/* a compare function: the game's 0x200 to 0x207 are Vulkan's 0 to 7 in
   the same order; any other passes always, as port_compare has it */
static uint32_t port_vk_compare(DWORD function)
{
	return function >= 0x200 && function <= 0x207 ? function - 0x200 : VK_COMPARE_OP_ALWAYS;
}

/* a stencil operation (port_pixel_stencil_word's: keep, replace, zero,
   one more or less stopping at the ends or going round, every bit
   turned; any other keeps) */
static uint32_t port_vk_stencil_operation(DWORD operation)
{
	switch (operation)
	{
	case D3DSTENCILOP_REPLACE: return VK_STENCIL_OP_REPLACE;
	case 0: return VK_STENCIL_OP_ZERO;
	case 0x1e02: return VK_STENCIL_OP_INCREMENT_AND_CLAMP;
	case 0x1e03: return VK_STENCIL_OP_DECREMENT_AND_CLAMP;
	case 0x150a: return VK_STENCIL_OP_INVERT;
	case 0x8507: return VK_STENCIL_OP_INCREMENT_AND_WRAP;
	case 0x8508: return VK_STENCIL_OP_DECREMENT_AND_WRAP;
	default: return VK_STENCIL_OP_KEEP;
	}
}

/* a pipeline of a shape's shader and a state (the key's; its shader's entry
   is not looked at), on any thread: it reads only what the backend's start
   made (the vertex shader, the layout, the passes). depth_read: the shape
   has the early depth test */
static int port_vk_make_key_pipeline(VkShaderModule module, int depth_read, struct port_vulkan_pipeline_key const *key,
	VkPipeline *out)
{
	VkPipelineColorBlendAttachmentState blend_state;
	VkPipelineDepthStencilStateCreateInfo depth_state;
	memset(&blend_state, 0, sizeof(blend_state));
	blend_state.blendEnable = key->blend;
	blend_state.srcColorBlendFactor = blend_state.srcAlphaBlendFactor = key->source;
	blend_state.dstColorBlendFactor = blend_state.dstAlphaBlendFactor = key->destination;
	blend_state.colorBlendOp = blend_state.alphaBlendOp = key->operation;
	blend_state.colorWriteMask = key->write;
	memset(&depth_state, 0, sizeof(depth_state));
	depth_state.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
	depth_state.depthTestEnable = key->depth_test;
	depth_state.depthWriteEnable = key->depth_write;
	depth_state.depthCompareOp = key->depth_compare;
	depth_state.stencilTestEnable = key->stencil;
	depth_state.front.failOp = key->stencil_fail;
	depth_state.front.passOp = key->stencil_pass;
	depth_state.front.depthFailOp = key->stencil_depth_fail;
	depth_state.front.compareOp = key->stencil_compare;
	depth_state.back = depth_state.front;
	depth_state.maxDepthBounds = 1.0f;
	/* round 355: a shader with the early depth test reads the depth
	   buffer's input attachment in the order the pixels are drawn */
	if (key->pass == 1 && depth_read)
		depth_state.flags = VK_PIPELINE_DEPTH_STENCIL_STATE_CREATE_RASTERIZATION_ORDER_ATTACHMENT_DEPTH_ACCESS_BIT_EXT;
	return port_vk_make_pipeline_with(port_vk_pixel_vertex, module, port_vk_pixel_layout, 0, &blend_state,
		key->pass ? &depth_state : NULL,
		key->pass == 2 ? port_vk_depth_pass : key->pass ? port_vk_both_pass : port_vk_render_pass, 1, out);
}

/* ---- the shapes of the run before (round 373; graphics_shapes.c has the
   file) ----

   A pipeline a run's draw makes is written to the list with its shape's
   key, and the next run's thread (port_vk_shapes_main) makes the list's,
   from when the backend first draws: the last run's first, in the order it
   used them. A draw that needs a pipeline the first time asks the list
   (port_vk_shapes_take): made already, it takes it; being made at that
   moment, it waits for that one; not begun, the draw makes it itself, and
   the thread passes it by. The tables of shapes and pipelines stay the
   drawing thread's alone: the thread only fills its own list, under a lock
   of its own, never the backend's.

   HALO2_PORT_SHAPES_WAIT=1 (tests and timing): the first draw waits until
   the whole list is made.

   Round 377: the shapes worked out from a level's own materials go on the
   same list, after the file's (port_vulkan_level, below). They are made
   first, by more threads than one, while the game waits for them behind
   its loading screen; what the time was too short for is made after it by
   the one thread, beside the game. A later level's take their places.
   Those are open shapes (port_vk_open_shape): a draw takes one at once,
   and its own shape goes on the list too, after the level's, for the
   thread to make beside the game.

   Round 378: what the game draws with no material comes from its own code,
   known before it has loaded anything (graphics_own.c). Those shapes go on
   the list between the file's and the level's, at the first clear
   (port_vk_own_begin), so that a computer's very first start, with no file
   yet, has them made while the game still reads its own files. They are
   made before the file's and have their places kept free of it: every map
   draws them, and a file with more shapes than the room would leave them
   none. */
#define PORT_VK_SHAPES_ROOM 512          /* the most made ahead of their draws (each keeps the host device's memory) */
#ifndef PORT_VK_LEVEL_ROOM               /* (a test has fewer places) */
#define PORT_VK_LEVEL_ROOM 1536          /* and of a level's (HALO2_PORT_LEVEL_SHAPES_MOST: as many as asked, up to it):
                                            the game's have 800 to 1,110 */
#define PORT_VK_ASKED_ROOM 512           /* and of those draws have asked for since the level came */
#endif
#define PORT_VK_OWN_ROOM 192             /* and of the game's own passes */
#define PORT_VK_SHAPES_THREADS 8         /* the most threads that make them */
#define PORT_VK_SHAPES_LATER 0x40000000u /* a turn after every one of a level's */
#define PORT_VK_LEVEL_LATER 0x10000000u  /* and one after those of a level that are sure to be drawn (round 378) */

struct port_vk_shape_record
{
	struct port_shader_key shape;
	struct port_vulkan_pipeline_key pipeline;   /* its shader's entry 0 */
};

/* (round 379: from GONE on there is no pipeline and none is coming: gone is
   one that a draw took, that was given back or whose level went; refused is
   one that the host device did not make for the thread) */
enum { PORT_VK_SHAPE_WAITS, PORT_VK_SHAPE_IN_HAND, PORT_VK_SHAPE_MADE, PORT_VK_SHAPE_GONE, PORT_VK_SHAPE_REFUSED };

static pthread_mutex_t port_vk_shapes_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t port_vk_shapes_signal = PTHREAD_COND_INITIALIZER;
static pthread_t port_vk_shapes_threads[PORT_VK_SHAPES_THREADS];
static int port_vk_shapes_started, port_vk_shapes_end, port_vk_shapes_count;
static int port_vk_shapes_filed;         /* of them the file's, the first */
static int port_vk_shapes_first;         /* and of those the ones made at the start (round 379) */
static int port_vk_own_turn;             /* of the game's own passes, those given a turn before the file's */
static int port_vk_shapes_listed;        /* those and the game's own passes'; the rest are the level's */
static int port_vk_own_done;             /* the game's own are on the list, */
static int port_vk_own_rank = -1;        /* those of at most this rank (-1 none) */
static struct port_vk_shape_record port_vk_own_records[PORT_VK_OWN_ROOM];
static unsigned long port_vk_own_counts[3];
static int port_vk_shapes_hurry;         /* the game waits: every thread works, else the first alone */
static struct
{
	uint32_t hash;                       /* the whole record's */
	unsigned turn;                       /* the lowest is made first */
	int state;
	int level;                           /* one of the level's (a file's that the level's materials have too, as well) */
	VkPipeline pipeline;
	uint64_t second, shown;              /* when it came on the list (port_vk_pipelines_give_back) */
	int asked;                           /* a draw asked for it and has not had it: its time counts from when it is made */
	uint32_t open;                       /* the file's: its open shape's hash (port_vk_level_known) */
	struct port_vk_shape_record const *record;
} port_vk_shapes[PORT_VK_SHAPES_ROOM + PORT_VK_OWN_ROOM + PORT_VK_LEVEL_ROOM + PORT_VK_ASKED_ROOM];
static struct port_vk_shape_record *port_vk_level_records;
static void port_vk_pipeline_room_read(void);
static int port_vk_pipeline_room = -1;   /* not read yet */
static uint64_t port_vk_nanoseconds(void);
static uint64_t port_vk_shown, port_vk_second;
/* read from the list, made by the thread, of them taken by a draw, waited
   for by one, and pipelines a draw made itself */
static unsigned long port_vk_shapes_counts[5];
/* the level's (port_vulkan_level_counts) */
static struct port_vulkan_level_counts port_vk_level_now;

/* whether this run's shapes are made as the record's was: a run with
   another host device or other switches has keys of its own */
static int port_vk_shapes_fits(struct port_shader_key const *shape)
{
	int stage;
	/* (the file of a run that made each state its own: no draw comes to them) */
	for (stage = 0; port_vk_open_only && stage < PORT_TEXTURE_STAGES; stage++)
		if ((shape->fixed[stage] & PORT_FIXED_SET) && !(shape->fixed[stage] & PORT_FIXED_LEVELS_OPEN))
			return 0;
	return shape->weigh == port_vk_weigh && shape->wide_integers == port_vk_wide_integers &&
		shape->first_lane == (DWORD)port_vk_first_lane && (!shape->blend || port_vk_blend_reads) &&
		(!shape->depth_read || port_vk_depth_reads);
}

/* the threads that go on with a level's list when the game no longer waits
   for it. A level has some 700 shapes, and on a computer's first visit a
   card's driver may take 50 ms for each: with one thread the last were made
   half a minute into the level, and a draw that came before its turn stood
   still. So with a card half the processors but one go on, the game's own
   threads have the rest, and with four or fewer it is one. Where the
   processor draws it is one too: the driver needs them all */
static int port_vk_shapes_stay = 1;
static void port_vk_shapes_stay_set(void)
{
	int const some = (int)port_raster_processors() / 2 - 1;
	port_vk_shapes_stay = port_vk_processor || some < 1 ? 1 : some < PORT_VK_SHAPES_THREADS ? some : PORT_VK_SHAPES_THREADS;
}

/* the next to be made for a thread, or -1 (the list's lock held) */
static int port_vk_shapes_next(int thread)
{
	int i, next = -1;
	if (thread >= port_vk_shapes_stay && !port_vk_shapes_hurry)
		return -1;
	for (i = 0; i < port_vk_shapes_count; i++)
		if (port_vk_shapes[i].state == PORT_VK_SHAPE_WAITS && (next < 0 || port_vk_shapes[i].turn < port_vk_shapes[next].turn))
			next = i;
	return next;
}

/* Whether the program has addresses to spare. It is a 32-bit one, a card's
   driver lives in it too, and what that keeps of a pipeline is not known: a
   tenth of a megabyte with some, and 2.5 on the software one. With none left
   a driver may write to where nothing is, and the game is gone. So on a card
   a thread asks, now and then, whether so many megabytes would still fit
   before it makes what no draw has asked for; where they do not, that is
   left to its first draw.
   HALO2_PORT_VULKAN_ADDRESSES: the megabytes, 0 not asked; unset 512 */
#define PORT_VK_ADDRESSES 512
static unsigned long port_vk_addresses_left_out;         /* shapes not made ahead for it */
static int port_vk_addresses_few(void)
{
	static int wanted = -1;
	if (wanted < 0)
	{
		char const *v = getenv("HALO2_PORT_VULKAN_ADDRESSES");
		wanted = v && *v >= '0' && *v <= '9' ? atoi(v) : PORT_VK_ADDRESSES;
	}
	return !port_vk_processor && wanted > 0 && !port_addresses_left((unsigned)wanted);
}

static int port_vk_shapes_alive;         /* threads begun that have not ended */
static void *port_vk_shapes_main(void *number)
{
	static unsigned looks;
	static int few;
	int thread = (int)(intptr_t)number;
	pthread_mutex_lock(&port_vk_shapes_lock);
	for (;;)
	{
		struct port_vk_shape_record record;
		VkShaderModuleCreateInfo info;
		VkShaderModule module = VK_NULL_HANDLE;
		VkPipeline pipeline = VK_NULL_HANDLE;
		uint32_t *words;
		size_t count = 0;
		int i = -1;
		/* (round 379: the threads beside the first end with the game's wait
		   for a level: eight stacks are much in a program of 32 bits) */
		while (!port_vk_shapes_end && (i = port_vk_shapes_next(thread)) < 0 &&
			!(thread >= port_vk_shapes_stay && !port_vk_shapes_hurry))
			pthread_cond_wait(&port_vk_shapes_signal, &port_vk_shapes_lock);
		if (port_vk_shapes_end || i < 0)
			break;
		record = *port_vk_shapes[i].record;
		if (!port_vk_shapes_fits(&record.shape) || (record.pipeline.pass == 1 && !port_vk_both_pass) ||
			(record.pipeline.pass == 2 && !port_vk_depth_pass))
		{
			port_vk_shapes[i].state = PORT_VK_SHAPE_REFUSED;
			pthread_cond_broadcast(&port_vk_shapes_signal);
			continue;
		}
		if (!port_vk_shapes[i].asked)
		{
			if (looks++ % 16 == 0)
				few = port_vk_addresses_few();
			if (few)
			{
				if (!port_vk_addresses_left_out++)
					port_graphics_note("graphics: this program is short of addresses: shaders that nothing has drawn with yet are "
						"left to their first draw");
				port_vk_shapes[i].state = PORT_VK_SHAPE_GONE;
				pthread_cond_broadcast(&port_vk_shapes_signal);
				continue;
			}
		}
		/* (an entry in a thread's hand stays where it is) */
		port_vk_shapes[i].state = PORT_VK_SHAPE_IN_HAND;
		pthread_mutex_unlock(&port_vk_shapes_lock);
		/* (not port_vk_shader: its time is the drawing thread's) */
		words = port_shader_fragment(&record.shape, &count);
		memset(&info, 0, sizeof(info));
		info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
		info.codeSize = count * sizeof(uint32_t);
		info.pCode = words;
#ifdef __APPLE__
		/* (a module of its own: one keeps what it compiled without the object) */
		if (words && port_vk_mac_warm() && port_vk_code &&
			vkCreateShaderModule(port_vk_device, &info, NULL, &module) == VK_SUCCESS)
		{
			VkPipeline warm = VK_NULL_HANDLE;
			port_vk_code_none = 1;
			if (port_vk_make_key_pipeline(module, record.shape.depth_read != 0, &record.pipeline, &warm))
				vkDestroyPipeline(port_vk_device, warm, NULL);
			port_vk_code_none = 0;
			vkDestroyShaderModule(port_vk_device, module, NULL);
			module = VK_NULL_HANDLE;
		}
#endif
		if (words && vkCreateShaderModule(port_vk_device, &info, NULL, &module) == VK_SUCCESS)
		{
			if (!port_vk_make_key_pipeline(module, record.shape.depth_read != 0, &record.pipeline, &pipeline))
				pipeline = VK_NULL_HANDLE;
			vkDestroyShaderModule(port_vk_device, module, NULL);
		}
		free(words);
		pthread_mutex_lock(&port_vk_shapes_lock);
		port_vk_shapes[i].pipeline = pipeline;
		port_vk_shapes[i].state = pipeline ? PORT_VK_SHAPE_MADE : PORT_VK_SHAPE_REFUSED;
		/* round 379: the device is lost, not this one refused: the rest is
		   not tried. (The game's thread hears of it at its own next call) */
		if (!pipeline && __atomic_load_n(&port_vk_make_lost, __ATOMIC_RELAXED))
			port_vk_shapes_end = 1;
		if (pipeline && i < port_vk_shapes_filed)
			port_vk_shapes_counts[1]++;
		else if (pipeline && i < port_vk_shapes_listed)
			port_vk_own_counts[1]++;
		if (pipeline && port_vk_shapes[i].level)
			port_vk_level_now.made++;
		pthread_cond_broadcast(&port_vk_shapes_signal);
	}
	pthread_mutex_unlock(&port_vk_shapes_lock);
	__atomic_sub_fetch(&port_vk_shapes_alive, 1, __ATOMIC_RELEASE);
	return NULL;
}

/* threads for the list: one, or as many as the level's hurry is for
   (port_vk_level_hurry); 0 when there is none at all */
static int port_vk_shapes_start(int wanted)
{
	/* (round 379: those of the last level have ended, or end after the one
	   in hand) */
	while (wanted > 1 && port_vk_shapes_started > port_vk_shapes_stay)
		pthread_join(port_vk_shapes_threads[--port_vk_shapes_started], NULL);
	if (wanted > 1)
	{
		pthread_mutex_lock(&port_vk_shapes_lock);
		port_vk_shapes_hurry = 1;
		pthread_mutex_unlock(&port_vk_shapes_lock);
	}
	while (port_vk_shapes_started < wanted && port_vk_shapes_started < PORT_VK_SHAPES_THREADS)
	{
		__atomic_add_fetch(&port_vk_shapes_alive, 1, __ATOMIC_RELAXED);
		if (pthread_create(&port_vk_shapes_threads[port_vk_shapes_started], NULL, port_vk_shapes_main,
			(void *)(intptr_t)port_vk_shapes_started) != 0)
		{
			__atomic_sub_fetch(&port_vk_shapes_alive, 1, __ATOMIC_RELAXED);
			break;
		}
		port_vk_shapes_started++;
	}
	return port_vk_shapes_started;
}

/* how many are waiting or in a thread's hand (the list's lock held); the
   level's alone, or all */
static int port_vk_shapes_open(int level)
{
	int i, open = 0;
	for (i = 0; i < port_vk_shapes_count; i++)
		open += (port_vk_shapes[i].level || !level) &&
			(port_vk_shapes[i].state == PORT_VK_SHAPE_WAITS || port_vk_shapes[i].state == PORT_VK_SHAPE_IN_HAND);
	return open;
}

/* the most pipelines kept that no draw has asked for */
static int port_vk_pipelines_most(void);

/* which of the game's own passes are made ahead: HALO2_PORT_OWN_SHAPES, 0
   none of them, 1 those of nearly every run, 2 all; unset: all on a graphics
   card, and where the host device is the processor those of nearly every run.
   Their rank at most, -1 none */
static int port_vk_own_rank_read(void)
{
	char const *some = getenv("HALO2_PORT_OWN_SHAPES");
	if (!port_shapes_wanted())
		return -1;
	if (some && *some >= '0' && *some <= '2')
		return *some - '1';
	return port_vk_processor ? 0 : 1;
}

/* the list read and its thread begun, once, when the backend is ready to
   draw (the lock held) */
static void port_vk_shapes_begin(void)
{
	char const *wait = getenv("HALO2_PORT_SHAPES_WAIT");
	int i, most;
	port_vk_pipeline_room_read();
	if (port_vk_fixed_state < 0)
		port_vk_fixed_state_read();
	port_vk_second = port_vk_nanoseconds() / 1000000000u;
	port_vk_shapes_listed = port_shapes_open(sizeof(struct port_vk_shape_record), PORT_VK_SHAPES_ROOM);
	/* no more are made at the start than are kept, with the game's own
	   passes, whose places are left free. (Round 379: those behind
	   them stay on the list as shapes that are gone: a level that may draw
	   with them has them made with its own, port_vk_level_known, and a draw
	   finds them where they stand) */
	most = port_vk_pipelines_most() - port_own_count(port_vk_own_rank_read());
	port_vk_shapes_first = most < 0 ? 0 : most < port_vk_shapes_listed ? most : port_vk_shapes_listed;
	port_vk_shapes_counts[0] = (unsigned long)port_vk_shapes_listed;
	for (i = 0; i < port_vk_shapes_listed; i++)
	{
		port_vk_shapes[i].record = port_shapes_at(i);
		port_vk_shapes[i].hash = port_vk_key_hash(port_vk_shapes[i].record, sizeof(struct port_vk_shape_record));
		port_vk_shapes[i].turn = PORT_VK_SHAPES_LATER + (unsigned)i;
		port_vk_shapes[i].state = i < port_vk_shapes_first ? PORT_VK_SHAPE_WAITS : PORT_VK_SHAPE_GONE;
		port_vk_shapes[i].level = 0;
		port_vk_shapes[i].pipeline = VK_NULL_HANDLE;
		port_vk_shapes[i].second = port_vk_second;
		port_vk_shapes[i].shown = port_vk_shown;
	}
	port_vk_shapes_count = port_vk_shapes_filed = port_vk_shapes_listed;
	port_vk_own_done = 0;
	port_vk_own_rank = -1;
	port_vk_own_turn = 0;
	port_vk_shapes_end = 0;
	port_vk_shapes_hurry = 0;
	port_vk_shapes_stay_set();
	port_vk_make_lost = 0;
	if (port_vk_shapes_count && port_vk_shapes_start(1) && wait && *wait == '1')
	{
		pthread_mutex_lock(&port_vk_shapes_lock);
		while (port_vk_shapes_open(0))
			pthread_cond_wait(&port_vk_shapes_signal, &port_vk_shapes_lock);
		pthread_mutex_unlock(&port_vk_shapes_lock);
	}
}

/* a shape's place on the list, -1 with none (the drawing thread alone puts
   entries on the list and takes them off) */
static int port_vk_shapes_find(struct port_vk_shape_record const *record)
{
	uint32_t hash;
	int i;
	if (!port_vk_shapes_count)
		return -1;
	hash = port_vk_key_hash(record, sizeof(*record));
	for (i = 0; i < port_vk_shapes_count; i++)
		if (port_vk_shapes[i].hash == hash && !memcmp(port_vk_shapes[i].record, record, sizeof(*record)))
			return i;
	return -1;
}

static int port_vk_shapes_state(int index)
{
	int state;
	if (index < 0)
		return PORT_VK_SHAPE_GONE;
	pthread_mutex_lock(&port_vk_shapes_lock);
	state = port_vk_shapes[index].state;
	pthread_mutex_unlock(&port_vk_shapes_lock);
	return state;
}

/* an entry whose pipeline was given back, or taken and given back, to be
   made once more: where it stands, as a second entry of the same shape
   would never be found (port_vk_shapes_find has the first; round 378). The
   list's lock is held */
static void port_vk_shapes_once_more(int i)
{
	port_vk_shapes[i].state = PORT_VK_SHAPE_WAITS;
	port_vk_shapes[i].pipeline = VK_NULL_HANDLE;
	port_vk_shapes[i].second = port_vk_second;
	port_vk_shapes[i].shown = port_vk_shown;
	port_vk_shapes[i].asked = 0;
}

/* a shape a draw wants, for the thread to make beside the game, the next
   it makes: put on the list, or its turn there. 0 where it cannot be */
static int port_vk_shapes_ask(struct port_vk_shape_record const *record, int index)
{
	if (!port_vk_shapes_started || !port_vk_level_records)
		return 0;
	pthread_mutex_lock(&port_vk_shapes_lock);
	if (index >= 0)
	{
		if (port_vk_shapes[index].state >= PORT_VK_SHAPE_GONE)
		{
			port_vk_shapes_once_more(index);
			port_vk_shapes[index].level = 0;
		}
		port_vk_shapes[index].turn = 0;
	}
	else
	{
		/* a new place; with none left, that of a shape which is gone (a draw
		   took it, mostly: what is gone is as if it was never on the list) */
		index = port_vk_shapes_count;
		if (index - port_vk_shapes_listed >= PORT_VK_LEVEL_ROOM + PORT_VK_ASKED_ROOM)
			for (index = port_vk_shapes_listed; index < port_vk_shapes_count && port_vk_shapes[index].state != PORT_VK_SHAPE_GONE;
				index++)
			{
			}
		if (index - port_vk_shapes_listed >= PORT_VK_LEVEL_ROOM + PORT_VK_ASKED_ROOM)
		{
			pthread_mutex_unlock(&port_vk_shapes_lock);
			return 0;
		}
		port_vk_level_records[index - port_vk_shapes_listed] = *record;
		memset(&port_vk_shapes[index], 0, sizeof(port_vk_shapes[index]));
		port_vk_shapes[index].record = &port_vk_level_records[index - port_vk_shapes_listed];
		port_vk_shapes[index].hash = port_vk_key_hash(record, sizeof(*record));
		port_vk_shapes[index].state = PORT_VK_SHAPE_WAITS;
		port_vk_shapes[index].pipeline = VK_NULL_HANDLE;
		port_vk_shapes[index].second = port_vk_second;
		port_vk_shapes[index].shown = port_vk_shown;
		port_vk_shapes_count += index == port_vk_shapes_count;
	}
	port_vk_shapes[index].asked = 1;
	pthread_cond_broadcast(&port_vk_shapes_signal);
	pthread_mutex_unlock(&port_vk_shapes_lock);
	return 1;
}

/* a draw's first use of a pipeline: 1 with the one the thread made for it */
static int port_vk_shapes_take(struct port_vk_shape_record const *record, VkPipeline *out)
{
	int i = port_vk_shapes_find(record), taken = 0;
	if (i < 0)
		return 0;
	pthread_mutex_lock(&port_vk_shapes_lock);
	if (port_vk_shapes[i].state == PORT_VK_SHAPE_IN_HAND)
		port_vk_shapes_counts[3]++;
	while (port_vk_shapes[i].state == PORT_VK_SHAPE_IN_HAND)
		pthread_cond_wait(&port_vk_shapes_signal, &port_vk_shapes_lock);
	if (port_vk_shapes[i].state == PORT_VK_SHAPE_MADE)
	{
		*out = port_vk_shapes[i].pipeline;
		port_vk_shapes[i].pipeline = VK_NULL_HANDLE;
		if (i < port_vk_shapes_filed)
			port_vk_shapes_counts[2]++;
		else if (i < port_vk_shapes_listed)
			port_vk_own_counts[2]++;
		taken = 1;
	}
	if (port_vk_shapes[i].level && port_vk_shapes[i].state < PORT_VK_SHAPE_GONE)
	{
		port_vk_level_now.met++;
		port_vk_level_now.taken += (unsigned long)taken;
	}
	port_vk_shapes[i].state = PORT_VK_SHAPE_GONE;   /* the draw's from here on, made or not */
	port_vk_shapes[i].asked = 0;
	pthread_mutex_unlock(&port_vk_shapes_lock);
	return taken;
}

/* round 380: from level to level. What was made ahead of a level and not
   drawn yet was destroyed when the next one came, also what that one has on
   its own list, and what the level after it has: a player goes back to the
   menus after every game, and in 25 minutes of short games 3,600 pipelines
   were made ahead of 30 levels, 3,357 of them for the second time or more.
   So they are put aside while the new list is made: a shape on it
   takes the pipeline that is there (port_vk_aside_take), and of the rest as
   many stay on the list, behind the level's, as the room has place for with
   everything of the new level made, the newest first
   (port_vk_aside_settle): never more memory than before */
#define PORT_VK_ASIDE_ROOM 512
static struct port_vk_aside
{
	struct port_vk_shape_record record;
	uint32_t hash;
	unsigned turn;
	VkPipeline pipeline;                 /* 0: taken */
	uint64_t second, shown;
} *port_vk_aside;
static int port_vk_aside_count;
static unsigned long port_vk_aside_counts[2];    /* for the notes: taken by the next level, kept for a later one */

void port_vulkan_level_handed(unsigned long counts[2])
{
	pthread_mutex_lock(&port_vk_shapes_lock);
	memcpy(counts, port_vk_aside_counts, sizeof(port_vk_aside_counts));
	pthread_mutex_unlock(&port_vk_shapes_lock);
}

/* the level's part of the list taken off it: those no draw took are put
   aside, or destroyed where nothing comes after (nothing on the host device
   names them) */
static void port_vk_shapes_level_off(int aside)
{
	int i;
	if (aside && !port_vk_aside)
		port_vk_aside = malloc(PORT_VK_ASIDE_ROOM * sizeof(*port_vk_aside));
	pthread_mutex_lock(&port_vk_shapes_lock);
	/* (all that wait first: the thread that ends one takes the next before
	   the wait below has the lock again, and so made the whole rest) */
	for (i = port_vk_shapes_listed; i < port_vk_shapes_count; i++)
		if (port_vk_shapes[i].state == PORT_VK_SHAPE_WAITS)
			port_vk_shapes[i].state = PORT_VK_SHAPE_GONE;
	for (i = port_vk_shapes_listed; i < port_vk_shapes_count; i++)
	{
		while (port_vk_shapes[i].state == PORT_VK_SHAPE_IN_HAND)
			pthread_cond_wait(&port_vk_shapes_signal, &port_vk_shapes_lock);
		if (!port_vk_shapes[i].pipeline)
			continue;
		if (aside && port_vk_aside && port_vk_aside_count < PORT_VK_ASIDE_ROOM)
		{
			struct port_vk_aside *kept = &port_vk_aside[port_vk_aside_count++];
			kept->record = *port_vk_shapes[i].record;
			kept->hash = port_vk_shapes[i].hash;
			kept->turn = port_vk_shapes[i].turn;
			kept->pipeline = port_vk_shapes[i].pipeline;
			kept->second = port_vk_shapes[i].second;
			kept->shown = port_vk_shapes[i].shown;
		}
		else
		{
			vkDestroyPipeline(port_vk_device, port_vk_shapes[i].pipeline, NULL);
			port_vk_level_now.unused++;
		}
		port_vk_shapes[i].pipeline = VK_NULL_HANDLE;
	}
	for (i = 0; i < port_vk_shapes_listed; i++)
		port_vk_shapes[i].level = 0;
	port_vk_shapes_count = port_vk_shapes_listed;
	pthread_mutex_unlock(&port_vk_shapes_lock);
}

/* a pipeline put aside for this shape, the caller's from here on; or none */
static VkPipeline port_vk_aside_take(struct port_vk_shape_record const *record, uint32_t hash)
{
	VkPipeline pipeline = VK_NULL_HANDLE;
	int i;
	for (i = 0; i < port_vk_aside_count && !pipeline; i++)
		if (port_vk_aside[i].pipeline && port_vk_aside[i].hash == hash && !memcmp(&port_vk_aside[i].record, record, sizeof(*record)))
		{
			pipeline = port_vk_aside[i].pipeline;
			port_vk_aside[i].pipeline = VK_NULL_HANDLE;
			port_vk_aside_counts[0]++;
		}
	return pipeline;
}

/* the new level's list is whole: what is still aside goes behind it, or
   goes */
static void port_vk_aside_settle(void)
{
	int i, held = 0;
	for (i = 0; i < port_vk_pipeline_count; i++)
		held += port_vk_pipeline_table[i].made || port_vk_pipeline_table[i].stands;
	pthread_mutex_lock(&port_vk_shapes_lock);
	for (i = 0; i < port_vk_shapes_count; i++)
		held += port_vk_shapes[i].state < PORT_VK_SHAPE_GONE;
	for (;;)
	{
		struct port_vk_aside *newest = NULL;
		int const at = port_vk_shapes_count - port_vk_shapes_listed;
		for (i = 0; i < port_vk_aside_count; i++)
			if (port_vk_aside[i].pipeline && (!newest || port_vk_aside[i].second > newest->second ||
				(port_vk_aside[i].second == newest->second && port_vk_aside[i].turn < newest->turn)))
				newest = &port_vk_aside[i];
		if (!newest)
			break;
		if (held < port_vk_pipeline_room && port_vk_level_records && at < PORT_VK_LEVEL_ROOM + PORT_VK_ASKED_ROOM / 2)
		{
			i = port_vk_shapes_count;
			port_vk_level_records[at] = newest->record;
			memset(&port_vk_shapes[i], 0, sizeof(port_vk_shapes[i]));
			port_vk_shapes[i].record = &port_vk_level_records[at];
			port_vk_shapes[i].hash = newest->hash;
			port_vk_shapes[i].turn = PORT_VK_SHAPES_LATER + newest->turn % PORT_VK_SHAPES_LATER;
			port_vk_shapes[i].state = PORT_VK_SHAPE_MADE;
			port_vk_shapes[i].pipeline = newest->pipeline;
			port_vk_shapes[i].second = newest->second;
			port_vk_shapes[i].shown = newest->shown;
			port_vk_shapes_count++;
			port_vk_aside_counts[1]++;
			held++;
		}
		else
		{
			vkDestroyPipeline(port_vk_device, newest->pipeline, NULL);
			port_vk_level_now.unused++;
		}
		newest->pipeline = VK_NULL_HANDLE;
	}
	pthread_mutex_unlock(&port_vk_shapes_lock);
	port_vk_aside_count = 0;
}

/* the backend is off, for good or until the card is open again: the threads
   end after the shape in each one's hand, and are not waited for here */
static void port_vk_shapes_no_more(void)
{
	pthread_mutex_lock(&port_vk_shapes_lock);
	port_vk_shapes_end = 1;
	pthread_cond_broadcast(&port_vk_shapes_signal);
	pthread_mutex_unlock(&port_vk_shapes_lock);
}

/* the threads ended (after the shape in each one's hand) and what no draw
   took destroyed: the backend's end, before its shaders and passes go */
static void port_vk_shapes_stop(void)
{
	int i;
	pthread_mutex_lock(&port_vk_shapes_lock);
	port_vk_shapes_end = 1;
	pthread_cond_broadcast(&port_vk_shapes_signal);
	pthread_mutex_unlock(&port_vk_shapes_lock);
	/* round 380: the driver of a device that hangs may keep a thread too:
	   two seconds for them to end, then they are left where they are, and
	   the device is not opened again (port_vk_release) */
	if (port_vk_hung)
	{
		struct timespec const rest = { 0, 5000000 };
		for (i = 0; __atomic_load_n(&port_vk_shapes_alive, __ATOMIC_ACQUIRE) > 0 && i < 400; i++)
			nanosleep(&rest, NULL);
		if (__atomic_load_n(&port_vk_shapes_alive, __ATOMIC_ACQUIRE) > 0)
			port_vk_hung = 2;
	}
	for (i = 0; i < port_vk_shapes_started; i++)
		if (port_vk_hung == 2)
			pthread_detach(port_vk_shapes_threads[i]);
		else
			pthread_join(port_vk_shapes_threads[i], NULL);
	port_vk_shapes_started = 0;
	if (port_vk_hung != 2)
		port_vk_shapes_level_off(0);
	for (i = 0; i < port_vk_shapes_count; i++)
		if (port_vk_shapes[i].pipeline)
		{
			vkDestroyPipeline(port_vk_device, port_vk_shapes[i].pipeline, NULL);
			port_vk_shapes[i].pipeline = VK_NULL_HANDLE;
		}
	port_vk_shapes_count = port_vk_shapes_listed = port_vk_shapes_filed = 0;
	port_shapes_close();
}

void port_vulkan_shapes_counts(unsigned long counts[5])
{
	int i;
	pthread_mutex_lock(&port_vk_shapes_lock);
	for (i = 0; i < 5; i++)
		counts[i] = port_vk_shapes_counts[i];
	pthread_mutex_unlock(&port_vk_shapes_lock);
}

void port_vulkan_own_counts(unsigned long counts[3])
{
	pthread_mutex_lock(&port_vk_shapes_lock);
	memcpy(counts, port_vk_own_counts, sizeof(port_vk_own_counts));
	pthread_mutex_unlock(&port_vk_shapes_lock);
}

void port_vulkan_level_counts(struct port_vulkan_level_counts *out)
{
	int i;
	pthread_mutex_lock(&port_vulkan_lock);
	pthread_mutex_lock(&port_vk_shapes_lock);
	*out = port_vk_level_now;
	pthread_mutex_unlock(&port_vk_shapes_lock);
	out->standing = 0;
	for (i = 0; i < port_vk_pipeline_count; i++)
		out->standing += port_vk_pipeline_table[i].stands != 0;
	pthread_mutex_unlock(&port_vulkan_lock);
}

/* ---- pipelines given back (round 377) ----

   A pipeline keeps the host device's memory: 2.5 MB each on llvmpipe as
   made, about twice that once it has drawn, in a program of 32
   bits; a graphics card's driver keeps far less. Until round 377 none was
   given back before the backend's end, so a run through several levels grew
   with every shape it met. Now those no draw has used for long go:

   - one unused for ten minutes, always;
   - with more than a room full of them (drawn with, and made ahead for a
     draw), the ones longest unused, but none used within the last twenty
     seconds: a view that needs more than the room keeps them all, and
     none is given back only to be made again at the next frame.

   Both only after thirty presents without it too, so a run that shows a
   frame a minute keeps its own. One the host device may still be drawing
   with stays until its submission is finished. What is given back is made
   again if a draw comes for it.

   HALO2_PORT_VULKAN_PIPELINES: the room, and after a comma the seconds a
   pipeline is unused at least before it goes for the room's sake (unset:
   240 on a host device that is the processor itself, else 2048; 20
   seconds); 0 none given back.

   2048: a level's list, the game's own passes and what the draws of a long
   game settle have to be there together. With less room what the level has
   not drawn yet went after twenty seconds, and was made at its first draw
   in the middle of a fight, which is what the list is there to spare.

   Round 380: 240, before 160: the menus and a level want 120 each to be
   made ahead, and in games of a few minutes they took each other's place
   all evening. The textures' lower bound and the open shapes give the
   addresses back for it (PORT_VULKAN_TEXTURE_BYTES_PROCESSOR) */
#define PORT_VK_PIPELINES_PROCESSOR 240
#define PORT_VK_PIPELINES_CARD 2048
#define PORT_VK_PIPELINES_SECONDS 20
#define PORT_VK_PIPELINES_OLD 600
#define PORT_VK_PIPELINES_SHOWN 30
static unsigned port_vk_pipeline_seconds = PORT_VK_PIPELINES_SECONDS;
static uint64_t port_vk_shown;           /* presents so far */
static uint64_t port_vk_second;          /* the last present's second */
/* pipelines given back after a draw, given back undrawn (made ahead), and
   shapes made again after they went */
static unsigned long port_vk_given_back[3];

static uint64_t port_vk_nanoseconds(void)
{
	struct timespec now;
	PORT_VK_CLOCK(CLOCK_MONOTONIC, &now);
	return (uint64_t)now.tv_sec * 1000000000u + (uint64_t)now.tv_nsec;
}

static void port_vk_pipeline_room_read(void)
{
	char const *v = getenv("HALO2_PORT_VULKAN_PIPELINES");
	port_vk_pipeline_room = port_vk_processor ? PORT_VK_PIPELINES_PROCESSOR : PORT_VK_PIPELINES_CARD;
	port_vk_pipeline_seconds = PORT_VK_PIPELINES_SECONDS;
	if (v && *v >= '0' && *v <= '9')
	{
		char *end;
		long room = strtol(v, &end, 10);
		port_vk_pipeline_room = room > PORT_VULKAN_PIPELINES ? PORT_VULKAN_PIPELINES : (int)room;
		if (*end == ',')
			port_vk_pipeline_seconds = (unsigned)strtoul(end + 1, NULL, 10);
	}
}

static int port_vk_pipelines_most(void)
{
	return port_vk_pipeline_room > 0 ? port_vk_pipeline_room : PORT_VULKAN_PIPELINES;
}

/* What this run has drawn with: each shape, and the levels that drew it.
   When a level comes again those are the surest to be drawn again, and a
   shape that some other level drew is a likelier one than most
   (port_vulkan_level). The file has them for the next start alone */
static int port_vk_open_shape(struct port_shader_key *shape);
static struct port_vk_drawn
{
	struct port_vk_shape_record record;
	uint32_t hash, open;                 /* its own, and with its levels' numbers open, as a level's passes are told of */
	uint64_t levels;                     /* a bit for each place of port_vk_levels_seen */
} *port_vk_drawn;
static int port_vk_drawn_count, port_vk_drawn_room;
static int port_vk_level_seen = -1;      /* the level that is there: its place in port_vk_levels_seen */

/* a shape's place there, a new one's too; -1 without the memory for it */
static int port_vk_drawn_of(struct port_vk_shape_record const *record)
{
	uint32_t const hash = port_vk_key_hash(record, sizeof(*record));
	struct port_vk_shape_record open;
	int i;
	for (i = 0; i < port_vk_drawn_count; i++)
		if (port_vk_drawn[i].hash == hash && !memcmp(&port_vk_drawn[i].record, record, sizeof(*record)))
			return i;
	if (i == port_vk_drawn_room)
	{
		int const room = i ? 2 * i : 256;
		void *more = room > PORT_VULKAN_PIPELINES ? NULL : realloc(port_vk_drawn, (size_t)room * sizeof(*port_vk_drawn));
		if (!more)
			return -1;
		port_vk_drawn = more;
		port_vk_drawn_room = room;
	}
	open = *record;
	port_vk_open_shape(&open.shape);
	port_vk_drawn[i].record = *record;
	port_vk_drawn[i].hash = hash;
	port_vk_drawn[i].open = port_vk_key_hash(&open, sizeof(open));
	port_vk_drawn[i].levels = 0;
	port_vk_drawn_count++;
	return i;
}

/* whether any level drew a pass (its hash as told of: open) */
static int port_vk_drawn_before(uint32_t open)
{
	int i;
	for (i = 0; i < port_vk_drawn_count; i++)
		if (port_vk_drawn[i].open == open)
			return 1;
	return 0;
}

/* a draw's end: its pipeline is used by the submission now recorded (a
   long draw may lie in several: the last) */
static void port_vk_pipeline_used(int index)
{
	struct port_vulkan_pipeline *entry = &port_vk_pipeline_table[index];
	entry->number = port_vk_submitted + 1;
	entry->second = port_vk_second;
	entry->shown = port_vk_shown;
	if (entry->drawn && port_vk_level_seen >= 0)
		port_vk_drawn[entry->drawn - 1].levels |= (uint64_t)1 << port_vk_level_seen;
}

/* a shader loses a pipeline; the last one takes it along */
static void port_vk_shader_leave(int index)
{
	struct port_vulkan_shader *shader = &port_vk_shaders[index];
	if (--shader->pipelines > 0)
		return;
	vkDestroyShaderModule(port_vk_device, shader->module, NULL);
	memset(shader, 0, sizeof(*shader));
	shader->gone = 1;
	port_vk_shader_hashes[index] = 0;
	port_vk_shaders_gone++;
}

/* the refusals forgotten: what the host device had no room for may have
   some now (pipelines were given back, or a level has gone), and a refusal
   names its shader by a place that another shader may have taken */
static void port_vk_refusals_forget(void)
{
	int i;
	for (i = port_vk_pipeline_count; i-- > 0;)
	{
		struct port_vulkan_pipeline const *entry = &port_vk_pipeline_table[i];
		int const shader = entry->key.shader;
		if (entry->made || entry->stands)
			continue;
		port_vk_pipeline_count--;
		port_vk_pipeline_table[i] = port_vk_pipeline_table[port_vk_pipeline_count];
		port_vk_pipeline_hashes[i] = port_vk_pipeline_hashes[port_vk_pipeline_count];
		/* (a shader of this one alone goes too) */
		if (!port_vk_shaders[shader].gone && !port_vk_shaders[shader].pipelines)
		{
			port_vk_shaders[shader].pipelines = 1;
			port_vk_shader_leave(shader);
		}
	}
}

/* one of those made ahead: the list's lock is taken here */
static int port_vk_shapes_give(int index)
{
	VkPipeline pipeline = VK_NULL_HANDLE;
	pthread_mutex_lock(&port_vk_shapes_lock);
	if (port_vk_shapes[index].state == PORT_VK_SHAPE_MADE)
	{
		pipeline = port_vk_shapes[index].pipeline;
		port_vk_shapes[index].pipeline = VK_NULL_HANDLE;
		port_vk_shapes[index].state = PORT_VK_SHAPE_GONE;
	}
	pthread_mutex_unlock(&port_vk_shapes_lock);
	if (pipeline)
		vkDestroyPipeline(port_vk_device, pipeline, NULL);
	return pipeline != VK_NULL_HANDLE;
}

/* the memory of what was destroyed back to the system: the C library of
   Linux keeps it for the threads that allocated it (a driver on the
   processor does so in every thread that makes pipelines) */
static void port_vk_memory_back(void)
{
#if !defined(_WIN32) && !defined(PORT_APP)
	extern int malloc_trim(size_t);
	if (port_vk_processor)
		malloc_trim(0);
#endif
}

/* at a present, the backend's lock held */
static void port_vk_pipelines_give_back(void)
{
	uint64_t const second = port_vk_nanoseconds() / 1000000000u;
	int i, held = 0, given = 0;
	if (second != port_vk_second)
	{
		memmove(port_vk_draws_second + 1, port_vk_draws_second, PORT_VK_TEXTURE_SECONDS * sizeof(port_vk_draws_second[0]));
		port_vk_draws_second[0] = port_vk_draw_now;
	}
	port_vk_second = second;
	port_vk_shown++;
	if (port_vk_draw_now != port_vk_draws_shown[1])
	{
		port_vk_draws_shown[0] = port_vk_draws_shown[1];
		port_vk_draws_shown[1] = port_vk_draw_now;
	}
	if (port_vk_shown % 16 || !port_vk_pipeline_table || port_vk_pipeline_room <= 0)
		return;
	port_vk_finished_look();
	for (i = 0; i < port_vk_pipeline_count; i++)
		held += port_vk_pipeline_table[i].made || port_vk_pipeline_table[i].stands;
	pthread_mutex_lock(&port_vk_shapes_lock);
	for (i = 0; i < port_vk_shapes_count; i++)
	{
		if (port_vk_shapes[i].state != PORT_VK_SHAPE_MADE)
			continue;
		held++;
		/* Round 379: one that a draw asked for is as new as its pipeline,
		   not as the asking. On a busy computer the thread comes to it
		   more than PORT_VK_PIPELINES_SHOWN presents later: it was given
		   back here before the draw's next frame could take it, and that
		   draw, whose shape was gone, made it itself, in the frame. (Not
		   a level's own: those go by their turn) */
		if (port_vk_shapes[i].asked)
		{
			port_vk_shapes[i].asked = 0;
			port_vk_shapes[i].second = second;
			port_vk_shapes[i].shown = port_vk_shown;
		}
	}
	pthread_mutex_unlock(&port_vk_shapes_lock);
	for (;;)
	{
		/* the one longest unused: of those drawn with, and of those made
		   ahead that no draw took (from when they came on the list; a
		   level's came at once, and the least likely of them goes first:
		   round 378). Of equally old ones none that has drawn goes before
		   those: when a level comes, what it may draw with counts as used
		   in the second its list is made, and what drew once is the surest
		   to be drawn again */
		uint64_t oldest = ~(uint64_t)0;
		int drawn = -1, ahead = -1;
		/* round 379 (lane 15's reading): with room for them all, age alone
		   is a reason only on the processor, whose driver keeps much of
		   each, and there not for what was made ahead of the level that is
		   played: ten minutes into a level its next room's shapes, and the
		   open ones that would have stood in for them, were all gone */
		int const roomy = held <= port_vk_pipeline_room;
		for (i = 0; !(roomy && !port_vk_processor) && i < port_vk_pipeline_count; i++)
		{
			struct port_vulkan_pipeline const *entry = &port_vk_pipeline_table[i];
			if ((entry->made || entry->stands) && entry->number <= port_vk_finished && entry->shown + PORT_VK_PIPELINES_SHOWN <= port_vk_shown &&
				entry->second < oldest)
			{
				oldest = entry->second;
				drawn = i;
			}
		}
		pthread_mutex_lock(&port_vk_shapes_lock);
		for (i = 0; i < port_vk_shapes_count; i++)
			/* (one asked for and made since the look above is as new) */
			if (port_vk_shapes[i].state == PORT_VK_SHAPE_MADE && !port_vk_shapes[i].asked &&
				!(roomy && (port_vk_shapes[i].level || !port_vk_processor)) &&
				port_vk_shapes[i].shown + PORT_VK_PIPELINES_SHOWN <= port_vk_shown &&
				(port_vk_shapes[i].second < oldest || (port_vk_shapes[i].second == oldest &&
				(ahead < 0 || port_vk_shapes[i].turn > port_vk_shapes[ahead].turn))) &&
				/* (round 378: the game's own passes are drawn on most maps,
				   some only after minutes: not for the room's sake) */
				!(i >= port_vk_shapes_filed && i < port_vk_shapes_listed && port_vk_shapes[i].second + PORT_VK_PIPELINES_OLD > second))
			{
				oldest = port_vk_shapes[i].second;
				ahead = i;
			}
		pthread_mutex_unlock(&port_vk_shapes_lock);
		if (drawn < 0 && ahead < 0)
			break;
		if (!(oldest + PORT_VK_PIPELINES_OLD <= second ||
			(held > port_vk_pipeline_room && oldest + port_vk_pipeline_seconds <= second)))
			break;
		if (ahead >= 0)
		{
			if (port_vk_shapes_give(ahead))
			{
				port_vk_given_back[1]++;
				given++;
				held--;
			}
			continue;
		}
		/* the last entry takes its place */
		vkDestroyPipeline(port_vk_device, port_vk_pipeline_table[drawn].pipeline, NULL);
		port_vk_shader_leave(port_vk_pipeline_table[drawn].key.shader);
		port_vk_pipeline_count--;
		port_vk_pipeline_table[drawn] = port_vk_pipeline_table[port_vk_pipeline_count];
		port_vk_pipeline_hashes[drawn] = port_vk_pipeline_hashes[port_vk_pipeline_count];
		port_vk_given_back[0]++;
		given++;
		held--;
	}
	if (given)
	{
		/* (a new pipeline may get the handle of one that went:
		   port_vulkan_state_stale) */
		port_vk_kept_state.pipeline_set = 0;
		port_vk_refusals_forget();
		port_vk_memory_back();
	}
}

/* the driver has no room for a piece that the window's watch asks for
   (port_vulkan_room): what can be made again goes. 1 where something went */
static int port_vk_room_make(void)
{
	int any = 0;
	pthread_mutex_lock(&port_vulkan_lock);
	if (port_vulkan_state > 0)
	{
		any = port_vk_textures_release(0);
		port_vk_memory_back();
	}
	pthread_mutex_unlock(&port_vulkan_lock);
	return any;
}

/* whether the state kept as sent last (port_vk_kept_state) names a pipeline
   that is gone, whose handle a new one may get: never, for the tests
   (round 378). A draw would not show it alone: a command buffer that is
   begun forgets the state too, and one still open uses no pipeline given
   back */
int port_vulkan_state_stale(void)
{
	int i, stale;
	pthread_mutex_lock(&port_vulkan_lock);
	stale = port_vk_kept_state.pipeline_set;
	for (i = 0; stale && i < port_vk_pipeline_count; i++)
		if (port_vk_pipeline_table[i].made && port_vk_pipeline_table[i].pipeline == port_vk_kept_state.pipeline)
			stale = 0;
	pthread_mutex_unlock(&port_vulkan_lock);
	return stale;
}

/* how many shapes made for the level, none of them drawn yet, are there
   though a likelier one was given back: 0, for the tests (round 378) */
int port_vulkan_out_of_turn(void)
{
	int i, there = 0;
	unsigned gone = ~0u;
	pthread_mutex_lock(&port_vk_shapes_lock);
	for (i = port_vk_shapes_listed; i < port_vk_shapes_count; i++)
		if (port_vk_shapes[i].state == PORT_VK_SHAPE_GONE && port_vk_shapes[i].turn < gone)
			gone = port_vk_shapes[i].turn;
	for (i = port_vk_shapes_listed; i < port_vk_shapes_count; i++)
		there += port_vk_shapes[i].state == PORT_VK_SHAPE_MADE && port_vk_shapes[i].turn > gone;
	pthread_mutex_unlock(&port_vk_shapes_lock);
	return there;
}

void port_vulkan_pipeline_counts(unsigned long counts[5])
{
	int i;
	pthread_mutex_lock(&port_vulkan_lock);
	for (i = 0; i < 3; i++)
		counts[i] = port_vk_given_back[i];
	counts[3] = counts[4] = 0;
	for (i = 0; i < port_vk_pipeline_count; i++)
		counts[3] += port_vk_pipeline_table[i].made != 0;
	pthread_mutex_lock(&port_vk_shapes_lock);
	for (i = 0; i < port_vk_shapes_count; i++)
		counts[4] += port_vk_shapes[i].state == PORT_VK_SHAPE_MADE;
	pthread_mutex_unlock(&port_vk_shapes_lock);
	pthread_mutex_unlock(&port_vulkan_lock);
}

/* a shape a draw made or took, to the file, once a run (a pipeline given
   back and wanted again is made again: port_vk_pipelines_give_back) */
static void port_vk_shapes_add(struct port_vk_shape_record const *record)
{
	static uint32_t added[PORT_VULKAN_PIPELINES];
	static int count;
	uint32_t hash = port_vk_key_hash(record, sizeof(*record));
	int i;
	for (i = 0; i < count && added[i] != hash; i++)
	{
	}
	if (i < count)
	{
		port_vk_given_back[2]++;
		return;
	}
	if (count < PORT_VULKAN_PIPELINES)
		added[count++] = hash;
	port_shapes_add(record);
}

/* An open shape (round 377). A shape's key settles how each stage's levels
   of detail are read, for a shorter shader (round 372): whether there is
   one level alone, a bias, a filter between two. What the game has of a
   bitmap says it, and that changes while a level is played: a bitmap is
   drawn from its smallest level, one alone, until the whole of it has been
   read from the disk. So one material comes in several shapes, more than
   can be told ahead. The shapes made ahead of a level leave those numbers
   open (PORT_FIXED_LEVELS_OPEN): the shader takes them from the uniform
   buffer, where every draw has them, as every shader did before round
   372, and the pixels are the same. A draw whose own shape is not made yet
   uses the open one, and the thread makes its own meanwhile. 1 where the
   shape reads a texture, so that its open one is another */
static int port_vk_open_shape(struct port_shader_key *shape)
{
	int stage, open = 0;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		if (shape->fixed[stage] & PORT_FIXED_SET)
		{
			shape->fixed[stage] = (shape->fixed[stage] & ~PORT_FIXED_LEVELS) | PORT_FIXED_LEVELS_OPEN;
			open = 1;
		}
	return open;
}

/* a pipeline's place in the table, -1 with none */
static int port_vk_pipeline_find(struct port_vulkan_pipeline_key const *key, uint32_t hash)
{
	int i;
	port_vk_lookups[0]++;
	for (i = 0; i < port_vk_pipeline_count; i++)
	{
		if (port_vk_pipeline_hashes[i] != hash)
		{
			port_vk_lookups[1]++;
			continue;
		}
		port_vk_lookups[2]++;
		if (!memcmp(&port_vk_pipeline_table[i].key, key, sizeof(*key)))
			return i;
	}
	return -1;
}

/* a new entry of the table, its pipeline not made; -1 when it is full */
static int port_vk_pipeline_entry(struct port_vulkan_pipeline_key const *key, uint32_t hash)
{
	int i = port_vk_pipeline_count;
	if (i == PORT_VULKAN_PIPELINES)
		return -1;
	port_vk_pipeline_count++;
	port_vk_pipeline_hashes[i] = hash;
	memset(&port_vk_pipeline_table[i], 0, sizeof(port_vk_pipeline_table[i]));
	port_vk_pipeline_table[i].key = *key;
	port_vk_pipeline_used(i);
	return i;
}

/* the place in the table of the open shape's pipeline for a record, where
   it is made (or in a thread's hand: waited for); else -1 */
static int port_vk_pipeline_open(struct port_vk_shape_record const *record)
{
	struct port_vk_shape_record open = *record;
	struct port_vulkan_pipeline_key key = record->pipeline;
	int i, state;
	if (!(port_vk_level_now.levels || port_vk_own_done) || !port_vk_open_shape(&open.shape))
		return -1;
	for (i = 0; i < port_vk_shader_count; i++)
		if (!port_vk_shaders[i].gone && !memcmp(&port_vk_shaders[i].key, &open.shape, sizeof(open.shape)))
		{
			key.shader = i;
			i = port_vk_pipeline_find(&key, port_vk_key_hash(&key, sizeof(key)));
			if (i >= 0)
				return port_vk_pipeline_table[i].made ? i : -1;
			break;
		}
	state = port_vk_shapes_state(port_vk_shapes_find(&open));
	if (state != PORT_VK_SHAPE_MADE && state != PORT_VK_SHAPE_IN_HAND)
		return -1;
	key.shader = port_vk_shader_of(&open.shape);
	if (key.shader < 0 || !port_vk_shaders[key.shader].made)
		return -1;
	i = port_vk_pipeline_entry(&key, port_vk_key_hash(&key, sizeof(key)));
	if (i < 0)
		return -1;
	port_vk_pipeline_table[i].made = port_vk_shapes_take(&open, &port_vk_pipeline_table[i].pipeline);
	if (!port_vk_pipeline_table[i].made)
	{
		/* (the host device refused it: the entry stays and says so) */
		return -1;
	}
	port_vk_shaders[key.shader].pipelines++;
	port_vk_pixel_count[PORT_VKP_PIPELINES]++;
	return i;
}

/* one the host device refused (short of memory, perhaps) is asked for again
   after so many seconds, and given up after so many times (round 379, lane
   15's reading; port_vk_refusals_forget has the other occasions) */
#define PORT_VK_REFUSED_REST 30
#define PORT_VK_REFUSED_MOST 4

/* the pipeline for a draw whose own the host device refused: its open
   shape's where that is there, which draws the same pixels. Without it the
   draw would be the software path's, with both images moved to the
   processor's memory and back, at every frame */
static VkPipeline port_vk_pixel_pipeline_refused(struct port_vulkan_pipeline_key const *key)
{
	struct port_vk_shape_record record;
	int open;
	memset(&record, 0, sizeof(record));
	record.shape = port_vk_shaders[key->shader].key;
	record.pipeline = *key;
	record.pipeline.shader = 0;
	open = port_vk_pipeline_open(&record);
	if (open < 0)
		return VK_NULL_HANDLE;
	port_vk_pipeline_last = open;
	return port_vk_pipeline_table[open].pipeline;
}

/* the pipeline of a shape and state, made the first time; its open shape's
   when the host device refused it; VK_NULL_HANDLE when that is not there or
   the table is full */
static VkPipeline port_vk_pixel_pipeline(struct port_vulkan_pipeline_key const *key)
{
	struct port_vk_shape_record record;
	struct port_vulkan_pipeline *entry;
	uint32_t hash = port_vk_key_hash(key, sizeof(*key));
	int i = port_vk_pipeline_find(key, hash), listed, state, open, stood;
	if (i >= 0 && !port_vk_pipeline_table[i].stands && (port_vk_pipeline_table[i].made ||
		port_vk_pipeline_table[i].refused >= PORT_VK_REFUSED_MOST ||
		port_vk_pipeline_table[i].second + PORT_VK_REFUSED_REST > port_vk_second))
	{
		port_vk_pipeline_last = i;
		return port_vk_pipeline_table[i].made ? port_vk_pipeline_table[i].pipeline : port_vk_pixel_pipeline_refused(key);
	}
	if (i < 0)
		i = port_vk_pipeline_entry(key, hash);
	if (i < 0)
		return VK_NULL_HANDLE;
	entry = &port_vk_pipeline_table[i];
	stood = entry->stands;
	/* round 349: the pipelines' time (the host device compiles the shader
	   here: graphics_time.c); round 373: or the wait for the thread that
	   has it in hand */
	port_time_enter(PORT_TIME_PIPELINE);
	memset(&record, 0, sizeof(record));
	record.shape = port_vk_shaders[key->shader].key;
	record.pipeline = *key;
	record.pipeline.shader = 0;
	listed = port_vk_shapes_find(&record);
	state = port_vk_shapes_state(listed);
	/* round 377: not made: with its open shape's meanwhile. (One asked for
	   that the host device refused the thread is made here, or refused
	   once more. Round 378: one off the list, as another level has come,
	   is asked for again; round 379: so is one that was made and given
	   back before this draw came to it) */
	if (state != PORT_VK_SHAPE_MADE && !(stood && state == PORT_VK_SHAPE_REFUSED) &&
		(open = port_vk_pipeline_open(&record)) >= 0 &&
		((stood && state < PORT_VK_SHAPE_GONE) || port_vk_shapes_ask(&record, listed)))
	{
		if (!stood)
		{
			entry->stands = 1;
			port_vk_shaders[key->shader].pipelines++;
			port_vk_shapes_add(&record);
			entry->drawn = port_vk_drawn_of(&record) + 1;
			port_vk_level_now.stood++;
		}
		port_vk_pipeline_used(i);
		port_time_leave();
		port_vk_pipeline_last = open;
		return port_vk_pipeline_table[open].pipeline;
	}
	port_vk_pipeline_last = i;
	entry->stands = 0;
	if (state == PORT_VK_SHAPE_IN_HAND)
		port_slow_count(PORT_SLOW_SHADERS_IN_HAND, 1);
	entry->made = port_vk_shapes_take(&record, &entry->pipeline);
	if (!entry->made)
	{
		port_slow_count(PORT_SLOW_SHADERS, 1);
		entry->made = port_vk_make_key_pipeline(port_vk_shaders[key->shader].module, record.shape.depth_read != 0, key,
			&entry->pipeline);
		port_vk_shapes_counts[4]++;
		port_vk_level_now.own++;
		if (!entry->made)
		{
			entry->refused++;
			entry->second = port_vk_second;
		}
	}
	/* (one that stood is counted already; round 379: refused, it is counted
	   no longer, and its shader stays for the entry that says so until
	   port_vk_refusals_forget) */
	if (entry->made && !stood)
	{
		port_vk_shaders[key->shader].pipelines++;
		port_vk_shapes_add(&record);
		entry->drawn = port_vk_drawn_of(&record) + 1;
	}
	else if (!entry->made && stood)
		port_vk_shaders[key->shader].pipelines--;
	port_time_leave();
	port_vk_pixel_count[entry->made ? PORT_VKP_PIPELINES : PORT_VKP_PIPELINES_REFUSED]++;
	return entry->made ? entry->pipeline : port_vk_pixel_pipeline_refused(key);
}

/* a colour image's framebuffer with the depth buffer's image beside it */
static VkFramebuffer port_vk_both_framebuffer(struct port_vulkan_image *image, struct port_vulkan_image *depth)
{
	VkFramebufferCreateInfo info;
	VkImageView views[2];
	if (image->both_framebuffer && image->both_depth_view == depth->view)
		return image->both_framebuffer;
	if (image->both_framebuffer)
	{
		port_vk_flush(PORT_DRAIN_IMAGE);
		vkDestroyFramebuffer(port_vk_device, image->both_framebuffer, NULL);
		image->both_framebuffer = VK_NULL_HANDLE;
	}
	views[0] = image->view;
	views[1] = depth->view;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
	info.renderPass = port_vk_both_pass;
	info.attachmentCount = 2;
	info.pAttachments = views;
	info.width = image->width;
	info.height = image->height;
	info.layers = 1;
	if (vkCreateFramebuffer(port_vk_device, &info, NULL, &image->both_framebuffer) != VK_SUCCESS)
	{
		image->both_framebuffer = VK_NULL_HANDLE;
		return VK_NULL_HANDLE;
	}
	image->both_depth_view = depth->view;
	return image->both_framebuffer;
}

/* a corner's place in the window on the software rasteriser's step
   (PORT_RASTER_STEP of a pixel, the pixel's centre at the whole step: its
   port_snap). A corner with its own w goes to the host device times w and
   comes back from the host's division a last bit off; given on the step,
   it lands on the same step there, so both rasterisers cut the triangle
   from the same three places and cover the same pixels. */
static float port_vk_on_step(float value)
{
	if (!(fabsf(value) < 32768.0f))
		return value;
	return (float)lrintf((value - 0.5f) * (float)PORT_RASTER_STEP) / (float)PORT_RASTER_STEP + 0.5f;
}

/* round 364: the same place from its step where the caller has it
   already (port_raster_snap_corners: lrintf of the same product, or the
   SSE unit's conversion only where both units round to the nearest, which
   is the same whole number), so a triangle weighed through 1/w takes no
   second rounding of each corner; a place too far out comes back as it is,
   as above (one port_raster_snap passes over has no step, and is too far
   out here too) */
static inline float port_vk_from_step(float value, long step)
{
	if (!(fabsf(value) < 32768.0f))
		return value;
	return (float)step / (float)PORT_RASTER_STEP + 0.5f;
}

/* a colour word to four parts, as graphics_pixel.c's port_word_color */
static void port_vk_word_color(DWORD word, float out[4])
{
	out[0] = (float)((word >> 16) & 0xff) / 255.0f;
	out[1] = (float)((word >> 8) & 0xff) / 255.0f;
	out[2] = (float)(word & 0xff) / 255.0f;
	out[3] = (float)(word >> 24) / 255.0f;
}

/* whether a stage's image is one of bytes: a render target's own (or its
   copy for a draw into it), or a texture's made so (round 360) */
static int port_vk_texture_of_bytes(struct port_vulkan_texture const *texture)
{
	return texture && (texture->target || texture->snapshot || texture->texel_bytes == 4 ||
		(texture->depth_colour && !texture->raw_depths));
}

/* the draw's uniform vectors (graphics_shader.c's PORT_U_ numbers): each
   stage's two constants, the final combiner's two, the fog colour (alpha
   1; port_pixel_shade's fog register), the alpha reference and the depth
   clip planes, each stage's numbers for its level of detail and for its
   texel reads (textures: the images the draw reads, a render target's own
   image being one of bytes, and since round 360 a texture's image of
   bytes, with each stage's divisors) */
static void port_vk_pixel_uniforms(struct port_pixel_state const *pixel, struct port_vulkan_texture *const textures[],
	float *u)
{
	int k;
	memset(u, 0, PORT_VULKAN_UNIFORM_SLOT);
	for (k = 0; k < 8; k++)
	{
		port_vk_word_color(pixel->definition.PSConstant0[k], u + 4 * k);
		port_vk_word_color(pixel->definition.PSConstant1[k], u + 4 * (8 + k));
	}
	port_vk_word_color(pixel->final_constants[0], u + 4 * 16);
	port_vk_word_color(pixel->final_constants[1], u + 4 * 17);
	port_vk_word_color(D3D__RenderState[D3DRS_FOGCOLOR] | 0xff000000u, u + 4 * 18);
	u[4 * 21] = (float)pixel->alpha_reference;
	u[4 * 21 + 1] = pixel->depth_near_test;
	u[4 * 21 + 2] = pixel->depth_far;
	/* the depth offset on w, which the shader adds to the pixel's w (on z
	   it is in the triangle's plane already) */
	u[4 * 21 + 3] = pixel->depth == 2 && pixel->depth_offset ? pixel->depth_offset_units : 0.0f;
	/* each stage's eight numbers for its level of detail at a pixel
	   (port_stage_lod_numbers), two vectors a stage from 22 */
	for (k = 0; k < PORT_TEXTURE_STAGES; k++)
		port_stage_lod_numbers(&pixel->samplers[k], u + 4 * (22 + 2 * k));
	/* each stage's three vectors for its texel reads, from 30
	   (graphics_pixel.c's port_sample_lod and port_sample take the same
	   numbers from the sampler): level 0's width and height and the
	   address modes; the magnifying and minifying filters (1 linear), 1
	   for coordinates in texels, 1 for an image of bytes; the border
	   colour as port_word_color makes it */
	for (k = 0; k < PORT_TEXTURE_STAGES; k++)
	{
		struct port_sampler const *s = &pixel->samplers[k];
		float *v = u + 4 * (30 + 3 * k);
		v[0] = (float)s->width;
		v[1] = (float)s->height;
		v[2] = (float)s->address_u;
		v[3] = (float)s->address_v;
		v[4] = s->mag_filter == D3DTEXF_LINEAR ? 1.0f : 0.0f;
		v[5] = s->min_filter == D3DTEXF_LINEAR ? 1.0f : 0.0f;
		v[6] = s->linear ? 1.0f : 0.0f;
		v[7] = textures && port_vk_texture_of_bytes(textures[k]) ? 1.0f : 0.0f;
		port_vk_word_color(s->border, v + 8);
		/* round 360: the divisors of an image of bytes' channels, 50 to
		   53, a vector a stage: a texture's of bytes its own
		   (port_vk_texture_divisors), a render target's own image's 255 */
		if (textures && textures[k] && (textures[k]->texel_bytes == 4 || textures[k]->texel_bytes == PORT_VK_FOURS))
			memcpy(u + 4 * (50 + k), textures[k]->divisors, 4 * sizeof(float));
		else
			u[4 * (50 + k)] = u[4 * (50 + k) + 1] = u[4 * (50 + k) + 2] = u[4 * (50 + k) + 3] = 255.0f;
		/* a volume's level 0 depth and its third address mode (round
		   343): 48 and 49, a part a stage */
		u[4 * 48 + k] = s->volume ? (float)(s->depth ? s->depth : 1) : 1.0f;
		u[4 * 49 + k] = (float)s->address_w;
		/* round 376: the four numbers of a stage of the water's (texture
		   mode 6), 42 to 45, a vector a stage */
		if (pixel->texture_modes[k] == 6)
		{
			DWORD words[PORT_TEXTURE_STAGES][4];
			port_pixel_push_words(words);
			memcpy(u + 4 * (42 + k), words[k], sizeof(words[k]));
		}
	}
	/* the blend colour (19), for the shaders that blend themselves */
	port_vk_word_color(pixel->blend_color, u + 4 * 19);
}

/* what a stage without a texture has in its set: an image of one texel that
   no shader reads. The specification lets such a place stay empty, but the
   software driver of Mesa 22 (Debian 12's) looks at every place of a set and
   ends the program at an empty one; and a kept set would go on naming the
   view an earlier draw had there, which may be gone. 0 when it cannot be
   made */
static struct port_vulkan_texture port_vk_nothing;
static int port_vk_nothing_ready(void)
{
	struct port_sampler one;
	if (port_vk_nothing.used)
		return 1;
	memset(&one, 0, sizeof(one));
	one.width = one.height = one.depth = one.mip_levels = 1;
	if (!port_vk_sampler_of(&one, 0, NULL) || !port_vk_texture_create(&port_vk_nothing, &one, 16, NULL))
	{
		port_vk_texture_destroy(&port_vk_nothing);
		return 0;
	}
	port_vk_texture_layout(&port_vk_nothing, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
	return 1;
}

/* the draw's descriptor set: its uniform slot (filled), its textures and
   the target's colour image (its view); round 355: the depth buffer's
   depth part (depth, its view; VK_NULL_HANDLE for none) */
/* round 371: the constants of the draw being recorded and of the one
   before it, as their slots have them: made here and copied into the slot
   (the slots' memory may be slow to read back), so that a draw can be
   compared with the last one */
static float port_vk_uniforms[2][PORT_VULKAN_UNIFORM_SLOT / sizeof(float)] __attribute__((aligned(64)));
static int port_vk_uniforms_now;

static int port_vk_pixel_set(struct port_vulkan_texture *const textures[], VkSampler const samplers[], VkImageView target,
	VkImageView depth, VkDescriptorSet *set)
{
	VkDescriptorSetAllocateInfo info;
	VkWriteDescriptorSet writes[PORT_TEXTURE_STAGES + 4];
	VkDescriptorImageInfo attachment, depth_attachment;
	VkDescriptorImageInfo images[PORT_TEXTURE_STAGES];
	VkDescriptorBufferInfo buffer, corners;
	VkDescriptorSet *kept = port_vk_sets_kept_asked() ? &port_vk_slot_sets[PORT_VK_PART][port_vk_uniform_used] : NULL;
	uint32_t n = 0;
	int stage;
	memset(writes, 0, sizeof(writes));
	/* round 365: the slot's kept set, its buffers' descriptors already
	   written (above port_vk_sets_kept) */
	if (kept && *kept)
	{
		*set = *kept;
		port_vk_set_counts[1]++;
		memcpy(port_vk_uniform_bytes + (PORT_VK_PART * PORT_VULKAN_UNIFORM_SLOTS + port_vk_uniform_used) *
			PORT_VULKAN_UNIFORM_SLOT, port_vk_uniforms[port_vk_uniforms_now], PORT_VULKAN_UNIFORM_SLOT);
		goto images;
	}
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
	info.descriptorPool = port_vk_descriptor_pools[PORT_VK_PART];
	info.descriptorSetCount = 1;
	info.pSetLayouts = &port_vk_pixel_set_layout;
	if (vkAllocateDescriptorSets(port_vk_device, &info, set) != VK_SUCCESS)
		return 0;
	port_vk_set_counts[0]++;
	if (kept)
		*kept = *set;
	memcpy(port_vk_uniform_bytes + (PORT_VK_PART * PORT_VULKAN_UNIFORM_SLOTS + port_vk_uniform_used) *
		PORT_VULKAN_UNIFORM_SLOT, port_vk_uniforms[port_vk_uniforms_now], PORT_VULKAN_UNIFORM_SLOT);
	buffer.buffer = port_vk_uniform_buffer;
	buffer.offset = (VkDeviceSize)(PORT_VK_PART * PORT_VULKAN_UNIFORM_SLOTS + port_vk_uniform_used) *
		PORT_VULKAN_UNIFORM_SLOT;
	buffer.range = PORT_VULKAN_UNIFORM_SLOT;
	writes[n].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
	writes[n].dstSet = *set;
	writes[n].dstBinding = PORT_TEXTURE_STAGES;
	writes[n].descriptorCount = 1;
	writes[n].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
	writes[n].pBufferInfo = &buffer;
	n++;
	/* the corners' buffer, the whole of this command buffer's part (round
	   351): the shaders that weigh a pixel's parts themselves read its
	   triangle's corners from it (binding 5), counted from the part's
	   start */
	corners.buffer = port_vk_vertex_buffer;
	corners.offset = (VkDeviceSize)PORT_VK_PART * PORT_VULKAN_VERTEX_BYTES;
	corners.range = PORT_VULKAN_VERTEX_BYTES;
	writes[n].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
	writes[n].dstSet = *set;
	writes[n].dstBinding = PORT_TEXTURE_STAGES + 1;
	writes[n].descriptorCount = 1;
	writes[n].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
	writes[n].pBufferInfo = &corners;
	n++;
images:
	/* the target's colour image as the input attachment (binding 6): the
	   shaders that blend themselves read the pixel they draw on from it
	   (none in the depth buffer's pass alone: no shape there reads it) */
	if (port_vk_blend_reads && target)
	{
		memset(&attachment, 0, sizeof(attachment));
		attachment.imageView = target;
		attachment.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
		writes[n].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
		writes[n].dstSet = *set;
		writes[n].dstBinding = PORT_TEXTURE_STAGES + 2;
		writes[n].descriptorCount = 1;
		writes[n].descriptorType = VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT;
		writes[n].pImageInfo = &attachment;
		n++;
	}
	/* round 355: the depth buffer's depth part as the input attachment
	   of binding 7 (the shaders with the early depth test read it), in
	   the general layout the pass has it in */
	if (port_vk_depth_reads && depth)
	{
		memset(&depth_attachment, 0, sizeof(depth_attachment));
		depth_attachment.imageView = depth;
		depth_attachment.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
		writes[n].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
		writes[n].dstSet = *set;
		writes[n].dstBinding = PORT_TEXTURE_STAGES + 3;
		writes[n].descriptorCount = 1;
		writes[n].descriptorType = VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT;
		writes[n].pImageInfo = &depth_attachment;
		n++;
	}
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		images[stage].sampler = textures[stage] ? samplers[stage] : port_vk_sampler_table[0].sampler;
		images[stage].imageView = (textures[stage] ? textures[stage] : &port_vk_nothing)->view;
		images[stage].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
		writes[n].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
		writes[n].dstSet = *set;
		writes[n].dstBinding = (uint32_t)stage;
		writes[n].descriptorCount = 1;
		writes[n].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
		writes[n].pImageInfo = &images[stage];
		n++;
	}
	vkUpdateDescriptorSets(port_vk_device, n, writes, 0, NULL);
	port_vk_uniform_used++;
	return 1;
}

static int port_vulkan_pixel_draw_timed(struct port_target const *target, struct port_triangle const *triangles,
	struct port_vertex_out const *vertices, unsigned const (*places)[3], unsigned count,
	DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask, struct port_pixel_state const *pixel);

/* round 359 (lane 2's request 4 of its round 244): HALO2_PORT_VULKAN_FLAT_LODS: 1, a triangle's level of detail
   worked out on the stages that stay flat alone (port_vulkan_flat_lods); unset or 0, port_pixel_lods on every stage,
   the stages worked out at each pixel then set to -1, as before; check, both ways (the old way's levels drawn), the
   record's levels compared bit for bit and the count of triangles past level 0 compared, a difference counted and
   told on the standard error. The old way stays the default: on map C the new one took a quarter fewer logarithms
   but more of the main thread in all, as the steps it shares with graphics_pixel.c (port_stage_lod_numbers,
   port_stage_lod, port_pixel_mode_looks_up) are calls from this file, where port_pixel_lods has them inlined (lane
   2's sampler, map C: about 1,900 samples of the level-of-detail work against 1,530). -1 not read yet */
static int port_vk_flat_lods_mode = -1;
/* the triangles worked out so; the stages worked out at each pixel among them, of them those that still took the
   logarithm for the count; with the check, the triangles compared and those different */
static unsigned long long port_vk_flat_lod_counts[5];

static int port_vk_flat_lods_on(void)
{
	if (port_vk_flat_lods_mode < 0)
	{
		char const *v = getenv("HALO2_PORT_VULKAN_FLAT_LODS");
		port_vk_flat_lods_mode = v && v[0] == '1' && !v[1] ? 1 : v && !strcmp(v, "check") ? 2 : 0;
	}
	return port_vk_flat_lods_mode;
}

/* the triangle's level of detail on each stage as port_pixel_lods gives
   it, its steps stage for stage, but on the stages worked out at each
   pixel (per_pixel, a bit each: port_triangle_lod_planes' stages), which
   take -1, the record's mark for them, with no logarithm. Returns 1 where
   a stage reads past level 0, as port_pixel_lods does (the notes' count of
   triangles past level 0): a stage worked out at each pixel still counts
   with the number port_pixel_lods gives it, worked out only where no
   stage before it has counted and its numbers leave the answer open.
   port_stage_lod comes above 0.25 only where the stage reads its levels
   (numbers[5]); there, where it holds a largest level of 1 or more
   (numbers[6], numbers[4]), it is that level or above, so past level 0
   with no logarithm; with no level bias (numbers[2] 0) and rho not above
   1 it is not minified, 0. Only the rest take the logarithm. */
int port_vulkan_flat_lods(struct port_pixel_state const *state, float const dtdx[4][4], float const dtdy[4][4],
	DWORD per_pixel, float lods[PORT_TEXTURE_STAGES])
{
	DWORD stage;
	int past = 0;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		float numbers[8], ux, vx, uy, vy, rho, lod;
		int flat = !(per_pixel & (1u << stage));
		if (port_pixel_mode_looks_up(state->texture_modes[stage]))
		{
			lods[stage] = 0.0f;
			continue;
		}
		port_stage_lod_numbers(&state->samplers[stage], numbers);
		if (!flat)
		{
			lods[stage] = -1.0f;
			port_vk_flat_lod_counts[1]++;
			if (past || !(numbers[5] > 0.5f))
				continue;
			if (numbers[6] > 0.5f && numbers[4] >= 1.0f)
			{
				past = 1;
				continue;
			}
		}
		ux = dtdx[stage][0] * numbers[0];
		vx = dtdx[stage][1] * numbers[1];
		uy = dtdy[stage][0] * numbers[0];
		vy = dtdy[stage][1] * numbers[1];
		rho = ux * ux + vx * vx > uy * uy + vy * vy ? ux * ux + vx * vx : uy * uy + vy * vy;
		if (!flat && numbers[2] == 0.0f && !(numbers[6] > 0.5f) && !(rho > 1.0f))
			continue;
		if (!flat)
			port_vk_flat_lod_counts[2]++;
		lod = port_stage_lod(rho, rho == 0.0f ? -INFINITY : 0.5f * log2f(rho), numbers);
		if (flat)
			lods[stage] = lod;
		if (lod > 0.25f)
			past = 1;
	}
	port_vk_flat_lod_counts[0]++;
	return past;
}

/* the triangle's levels of detail for its record and whether it reads
   past level 0: every stage, then the stages worked out at each pixel set
   to -1 (the default, as before round 359), or
   (HALO2_PORT_VULKAN_FLAT_LODS=1) the flat stages alone; with the check
   both, compared */
static int port_vk_triangle_lods(struct port_pixel_state const *pixel, float const dtdx[4][4], float const dtdy[4][4],
	DWORD per_pixel, float lods[PORT_TEXTURE_STAGES])
{
	int mode = port_vk_flat_lods_on(), past, stage;
	float old[PORT_TEXTURE_STAGES];
	if (mode == 1)
		return port_vulkan_flat_lods(pixel, dtdx, dtdy, per_pixel, lods);
	past = port_pixel_lods(pixel, dtdx, dtdy, old);
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		if (per_pixel & (1u << stage))
			old[stage] = -1.0f;
	if (mode == 2)
	{
		int flat_past = port_vulkan_flat_lods(pixel, dtdx, dtdy, per_pixel, lods);
		port_vk_flat_lod_counts[3]++;
		if (flat_past != past || memcmp(old, lods, sizeof(old)) != 0)
		{
			if (++port_vk_flat_lod_counts[4] <= 8)
				fprintf(stderr, "graphics: the flat stages' levels of detail differ (past level 0 %d against %d; "
					"stages worked out at each pixel %#lx)\n", flat_past, past, (unsigned long)per_pixel);
		}
	}
	memcpy(lods, old, sizeof(old));
	return past;
}

/* ---- round 367 (speed): the record's planes for the stages read ----

   A triangle's planes of each coordinate over w (struct port_lod_planes,
   graphics_raster.c's port_triangle_lod_planes) are read by the fragment
   shader on two kinds of stage alone (graphics_shader.c): the stages a
   cube map or a dot-product read needs (port_pixel_lookup_needs: the
   planes' needs), and the flat stages whose level the record marks -1
   (a triangle weighed through 1/w: the planes' stages). Lane 2's call
   makes all four stages' planes whenever it makes any, and works out the
   stages that are on and the reads' needs again at every triangle, where
   they are the draw's. Here the draw's masks are worked out once
   (port_vk_record_stages_of), and a triangle's planes are made for those
   two kinds of stage alone (port_vk_record_planes_made), with lane 2's
   four-lane steps in the same order, so each number made is the same, bit
   for bit, as lane 2's call gives it. Where any number made is not a
   number (or the plane of 1/w has one), lane 2's call makes them all, as
   it would (its form one number at a time). The record copies the
   stages made alone (since round 368, of lane 2's planes too, only those
   the planes' stages and needs name, so its call may leave the others
   unmade): the other stages' places in it are read by no shader, and
   where a triangle has no planes at all none is written (before, zeros).
   The draw's other numbers are as before; the frames are the same.
   A stage that takes several reads along the slant has its planes on any
   triangle (the needs have it), and a draw with one never goes to that call,
   which the software path gives such stages by another way.
   HALO2_PORT_VULKAN_RECORD_PLANES: unset or 1 so; 0, lane 2's call, and
   zeros in the record where no planes are read, as before round 367;
   check, both, and the stages, the needs, the plane of 1/w and each stage
   made compared bit for bit with lane 2's call (the record taking lane 2's
   numbers), a difference counted and told on the standard error (the
   first 8). -1 not read yet */
static int port_vk_record_planes_mode = -1;
/* triangles whose planes were made here, stages made, stages lane 2's call
   would have made that were left out, triangles handed to lane 2's call
   (a number not a number), and with the check, triangles compared and
   different */
static unsigned long long port_vk_record_plane_counts[6];

static int port_vk_record_planes_on(void)
{
	if (port_vk_record_planes_mode < 0)
	{
		char const *v = getenv("HALO2_PORT_VULKAN_RECORD_PLANES");
		port_vk_record_planes_mode = v && v[0] == '0' && !v[1] ? 0 : v && !strcmp(v, "check") ? 2 : 1;
	}
	return port_vk_record_planes_mode;
}

void port_vulkan_record_plane_counts(unsigned long long counts[6])
{
	int i;
	pthread_mutex_lock(&port_vulkan_lock);
	for (i = 0; i < 6; i++)
		counts[i] = port_vk_record_plane_counts[i];
	pthread_mutex_unlock(&port_vulkan_lock);
}

/* the draw's masks: the stages on, of them those whose texture is flat
   (not a cube map's or a dot product's read: port_pixel_mode_looks_up),
   and the stages the reads need at the pixel, as lane 2's call works
   them out at each triangle (graphics_raster.c's port_lod_planes_four) */
struct port_vk_record_stages
{
	DWORD on, flat_on, needs;
	DWORD spreads;                /* those of the needs that take several reads along the slant, on any triangle */
	int depth_on_w;
	/* the draw's counts (port_vk_record_plane_counts' first three), added
	   to the file's at the draw's end: a triangle's three adds of 64 bits
	   and two counts of bits were 0.9% of the main thread on map C */
	unsigned long tally[3];
};

/* the bits of each four-bit mask */
static unsigned char const port_vk_mask_bits[16] = { 0, 1, 1, 2, 1, 2, 2, 3, 1, 2, 2, 3, 2, 3, 3, 4 };

static void port_vk_record_stages_of(struct port_pixel_state const *pixel, struct port_vk_record_stages *out)
{
	DWORD stage;
	out->on = 0;
	out->flat_on = 0;
	out->spreads = 0;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		if (pixel->samplers[stage].on)
		{
			out->on |= 1u << stage;
			if (port_vk_spread_of(&pixel->samplers[stage], pixel->texture_modes[stage]) > 1)
				out->spreads |= 1u << stage;
			if (!port_pixel_mode_looks_up(pixel->texture_modes[stage]))
				out->flat_on |= 1u << stage;
		}
	out->needs = port_pixel_lookup_needs(pixel->texture_modes, out->on) | out->spreads;
	out->depth_on_w = pixel->depth == 2;
	out->tally[0] = out->tally[1] = out->tally[2] = 0;
}

/* graphics_raster.c's port_triangle_perspective, in line: the corners'
   w all above 0 and not all the same */
static inline int port_vk_perspective(struct port_triangle const *triangle)
{
	return triangle->w[0] > 0.0f && triangle->w[1] > 0.0f && triangle->w[2] > 0.0f &&
		!(triangle->w[0] == triangle->w[1] && triangle->w[1] == triangle->w[2]);
}

typedef int port_vk_four_bits __attribute__((vector_size(16)));

/* the planes of the stages read (made, a bit a stage): 1 with planes, 0
   with none; the steps are graphics_raster.c's port_lod_planes_four's,
   stage for stage. Where a number made is not a number, lane 2's call
   (made: all four stages) */
static int port_vk_record_planes_made(struct port_triangle const *triangle, struct port_pixel_state const *pixel,
	struct port_vk_record_stages const *draw, struct port_lod_planes *planes, DWORD *made)
{
	DWORD make, stage;
	int through_w;
	planes->stages = port_vk_perspective(triangle) ? draw->flat_on : 0;
	planes->needs = draw->needs;
	make = planes->stages | planes->needs;
	*made = make;
	if (!make)
		return 0;
	through_w = draw->depth_on_w || (triangle->w[0] > 0.0f && triangle->w[1] > 0.0f && triangle->w[2] > 0.0f);
	{
		float fx0 = triangle->x[0] - 0.5f, fx1 = triangle->x[1] - 0.5f, fx2 = triangle->x[2] - 0.5f;
		float fy0 = triangle->y[0] - 0.5f, fy1 = triangle->y[1] - 0.5f, fy2 = triangle->y[2] - 0.5f;
		float dx01 = fx0 - fx1, dy01 = fy0 - fy1, dx20 = fx2 - fx0, dy20 = fy2 - fy0;
		float twice = dx01 * dy20 - dx20 * dy01;
		float inverse = twice != 0.0f ? 1.0f / twice : 0.0f;
		port_vk_four vdx01 = { dx01, dx01, dx01, dx01 }, vdy01 = { dy01, dy01, dy01, dy01 };
		port_vk_four vdx20 = { dx20, dx20, dx20, dx20 }, vdy20 = { dy20, dy20, dy20, dy20 };
		port_vk_four vinverse = { inverse, inverse, inverse, inverse }, d = { 1.0f, 1.0f, 1.0f, 1.0f };
		port_vk_four_bits nan = { 0, 0, 0, 0 };
		if (through_w)
		{
			port_vk_four w = { triangle->w[0], triangle->w[1], triangle->w[2], 1.0f };
			float da01, da20;
			d = d / w;
			da01 = d[0] - d[1];
			da20 = d[2] - d[0];
			planes->q[0] = d[0];
			planes->q[1] = (da01 * dy20 - dy01 * da20) * inverse;
			planes->q[2] = (da20 * dx01 - dx20 * da01) * inverse;
			if (planes->q[1] != planes->q[1] || planes->q[2] != planes->q[2])
				goto whole;
		}
		else
		{
			planes->q[0] = 1.0f;
			planes->q[1] = planes->q[2] = 0.0f;
		}
		planes->q[3] = fx0;
		planes->q[4] = fy0;
		{
			port_vk_four d0 = { d[0], d[0], d[0], d[0] }, d1 = { d[1], d[1], d[1], d[1] };
			port_vk_four d2 = { d[2], d[2], d[2], d[2] };
			for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			{
				port_vk_four t0, t1, t2, p0, p1, p2, da01, da20, across, down, low, high, middle, out[3];
				if (!(make & (1u << stage)))
					continue;
				memcpy(&t0, triangle->texture[0][stage], sizeof(t0));
				memcpy(&t1, triangle->texture[1][stage], sizeof(t1));
				memcpy(&t2, triangle->texture[2][stage], sizeof(t2));
				p0 = t0 * d0;
				p1 = t1 * d1;
				p2 = t2 * d2;
				da01 = p0 - p1;
				da20 = p2 - p0;
				across = (da01 * vdy20 - vdy01 * da20) * vinverse;
				down = (da20 * vdx01 - vdx20 * da01) * vinverse;
				/* each coordinate's three numbers in turn: at the first
				   corner, across, down */
				low = __builtin_shufflevector(p0, across, 0, 4, 1, 5);
				high = __builtin_shufflevector(p0, across, 2, 6, 3, 7);
				middle = __builtin_shufflevector(low, down, 3, 5, 3, 5);
				out[0] = __builtin_shufflevector(low, down, 0, 1, 4, 2);
				out[1] = __builtin_shufflevector(middle, high, 0, 1, 4, 5);
				out[2] = __builtin_shufflevector(down, high, 2, 6, 7, 3);
				nan |= (port_vk_four_bits)(p0 != p0) | (port_vk_four_bits)(across != across) |
					(port_vk_four_bits)(down != down);
				memcpy(planes->p[stage], out, sizeof(out));
			}
		}
		if (nan[0] | nan[1] | nan[2] | nan[3])
			goto whole;
	}
	return 1;
whole:
	/* (that call knows of no stage that takes several reads: the numbers
	   stay as they are) */
	if (draw->spreads)
		return 1;
	port_vk_record_plane_counts[3]++;
	*made = 15u;
	return port_triangle_lod_planes(triangle, pixel, planes);
}

/* a triangle's planes for its record: by the mode (above); made, the
   stages the record takes */
static int port_vk_record_planes(struct port_triangle const *triangle, struct port_pixel_state const *pixel,
	struct port_vk_record_stages *draw, int mode, struct port_lod_planes *planes, DWORD *made)
{
	int got;
	if (draw->spreads)
		mode = 1;
	if (mode == 0)
	{
		*made = 15u;
		return port_triangle_lod_planes(triangle, pixel, planes);
	}
	got = port_vk_record_planes_made(triangle, pixel, draw, planes, made);
	if (got)
	{
		draw->tally[0]++;
		draw->tally[1] += port_vk_mask_bits[*made & 15u];
		draw->tally[2] += port_vk_mask_bits[15u & ~*made];
	}
	if (mode == 2)
	{
		struct port_lod_planes theirs;
		int their_got = port_triangle_lod_planes(triangle, pixel, &theirs), same, stage;
		same = their_got == got && theirs.stages == planes->stages && theirs.needs == planes->needs &&
			(!got || memcmp(theirs.q, planes->q, sizeof(theirs.q)) == 0);
		for (stage = 0; same && got && stage < PORT_TEXTURE_STAGES; stage++)
			if ((*made & (1u << stage)) && memcmp(theirs.p[stage], planes->p[stage], sizeof(theirs.p[stage])) != 0)
				same = 0;
		port_vk_record_plane_counts[4]++;
		if (!same && ++port_vk_record_plane_counts[5] <= 8)
			fprintf(stderr, "graphics: the record's planes differ from lane 2's (made %d against %d, stages %#lx "
				"against %#lx, needs %#lx against %#lx)\n", got, their_got, (unsigned long)planes->stages,
				(unsigned long)theirs.stages, (unsigned long)planes->needs, (unsigned long)theirs.needs);
		/* the record takes lane 2's numbers (round 368: of the stages the
		   planes' masks name) */
		*planes = theirs;
		*made = 15u;
		got = their_got;
	}
	return got;
}

/* ---- round 368 (speed): a triangle's record in one pass ----

   What a draw hands port_vk_record_one and port_vk_record_wide below for
   its triangles: worked out once a draw (port_vk_recording_begin). */
struct port_vk_past_stage
{
	DWORD stage;
	float scale[4];               /* the texel scale in u and v, twice (across x, across y) */
	float from;                   /* past level 0 from this rho on */
};
struct port_vk_recording
{
	struct port_pixel_state const *pixel;
	int shape_depth;              /* the shape's depth (graphics_shader.c's port_shader_key) */
	int planes_mode;              /* port_vk_record_planes_on's */
	int wide;                     /* port_vk_record_wide_on's, 0 where the draw goes one at a time */
	struct port_vk_record_stages stages;
	DWORD make;                   /* the stages whose planes a triangle weighed through 1/w takes */
	float lods[4];                /* such a triangle's levels: -1 on the flat stages on, 0 on the others */
	int past_always;              /* such a triangle reads past level 0 whatever its rho */
	unsigned past_stages;
	struct port_vk_past_stage past[PORT_TEXTURE_STAGES];
	unsigned long past_level0, wide_triangles, one_triangles, compared, different;
};

/* one over the denominator of a triangle's planes (0 for a triangle with
   none), by the steps the software path takes for its own
   (graphics_raster.c's port_texture_planes_one and the others with its
   planes): the shader has it from here, so no pixel works it out again,
   and none does so by a card's own division */
static float port_vk_over_planes(struct port_triangle const *triangle)
{
	float fx[3], fy[3], twice;
	int i;
	for (i = 0; i < 3; i++)
	{
		fx[i] = triangle->x[i] - 0.5f;
		fy[i] = triangle->y[i] - 0.5f;
	}
	twice = (fx[0] - fx[1]) * (fy[2] - fy[0]) - (fx[2] - fx[0]) * (fy[0] - fy[1]);
	return twice != 0.0f ? 1.0f / twice : 0.0f;
}

/* a triangle's three corners and its record, 160 floats
   (PORT_PIXEL_TRIANGLE_FLOATS), one number at a time: every triangle
   until round 368, now those port_vk_record_wide hands back.
   first_corner: where the triangle's first corner starts in the buffer
   (in floats: the buffer holds corners of other sizes too); a shader that
   weighs the pixel's parts itself reads its three corners back
   (graphics_shader.c's port_weigh_ids) */
static __attribute__((noinline)) void port_vk_record_one(struct port_vk_recording *draw,
	struct port_triangle const *triangle, float *corner, float first_corner)
{
	struct port_pixel_state const *pixel = draw->pixel;
	int planes_mode = draw->planes_mode;
	/* the viewport's half, as port_vulkan_pixel_draw_timed sets it */
	float scale = 1.0f / (float)PORT_HOST_VIEWPORT_HALF;
	float *record = corner + PORT_PIXEL_RECORD;
	/* round 367: graphics_raster.c's test, in line, once */
	int perspective = port_vk_perspective(triangle);
	/* weighed through 1/w as the software path weighs it, or
	   evenly on the screen (w 1); with the depth on w always
	   through w, which the fragment shader reads back */
	int even = pixel->depth != 2 && !perspective;
	/* the triangle's level of detail on each stage, the software
	   path's own number, the same at its three corners */
	float dtdx[4][4], dtdy[4][4], lods[PORT_TEXTURE_STAGES];
	/* with the depth on w, the triangle's depth plane as the
	   software path takes it: the fragment shader works each
	   pixel's depth from it, and not from the host device's own
	   weighing of w, so the two paths' depths are one number */
	float plane[8] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
	/* weighed through 1/w, the level of detail at each pixel of
	   the flat stages that are on (-1 in their place in lods);
	   and whatever its w, at each pixel of the stages that read
	   a cube map or through a dot product: the plane of 1/w (the
	   same as the depth plane) and the planes of each coordinate
	   over w, which the shader works as the software path does
	   (port_pixel_lods_at, port_lookup_lod) */
	struct port_lod_planes lod_planes;
	int i;
	DWORD per_pixel, made_stages;
	/* round 346: with the depth on z, the window z's plane as
	   the software path takes it (the depth offset in it): its
	   first three numbers in a vector of their own, the place
	   less a half with the planes' (the plane of 1/w below has
	   the same) */
	float z_plane[5] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
	/* round 366 (speed): the levels' planes first, and the
	   depth plane only where they are not made. Where they
	   are, their plane of 1/w was copied over the depth's (or
	   the z plane's copy) anyway, so the depth plane was
	   worked out for nothing. And no clearing of the planes
	   (a call of the C library's for 220 bytes, 2.4% of the
	   main thread on map C): where the planes are made, every
	   number in them is written (both of graphics_raster.c's
	   forms); where they are not, none is read but the
	   record's copy below, which then writes zeros, as the
	   cleared planes gave it. The record's bytes are the same. */
	/* round 367: the planes of the stages read alone (above
	   port_vk_record_planes_mode) */
	int made = port_vk_record_planes(triangle, pixel, &draw->stages, planes_mode, &lod_planes, &made_stages);
	if (pixel->depth != 2 && draw->shape_depth == 1)
		port_triangle_z_plane(triangle, pixel, z_plane);
	per_pixel = 0;
	if (made)
	{
		memcpy(plane, lod_planes.q, sizeof(lod_planes.q));
		per_pixel = lod_planes.stages;
	}
	else if (pixel->depth == 2)
		port_triangle_depth_plane(triangle, plane);
	else if (draw->shape_depth == 1)
		memcpy(plane, z_plane, sizeof(z_plane));
	/* round 359: the levels (the stages worked out at each pixel
	   -1 in their place) and the count, either way. Round 367:
	   with no stage on, none: no shader reads a level then, and
	   port_pixel_lods counts no stage that is off (its level is
	   0 or 0.25 at most), so the count is the same */
	if (draw->stages.on || planes_mode != 1)
	{
		port_triangle_texture_planes(triangle, dtdx, dtdy);
		if (port_vk_triangle_lods(pixel, (float const (*)[4])dtdx, (float const (*)[4])dtdy, per_pixel, lods))
			draw->past_level0++;
	}
	else
		lods[0] = lods[1] = lods[2] = lods[3] = 0.0f;
	/* whether the software path weighs it through 1/w */
	int through_w = perspective;
	long step_x[3] = { 0, 0, 0 }, step_y[3] = { 0, 0, 0 };
	/* round 366 (speed): one over each corner's w and one over
	   the area (below) in one division of four lanes, where
	   they were four divisions; each lane's quotient is the
	   same as its own division's (1, 1, 1 and 0 where the
	   triangle is not weighed through 1/w, as before) */
	port_vk_four over = { 1.0f, 1.0f, 1.0f, 0.0f };
	long long area = 0;
	/* lane 2's round 250: the three corners' steps at once
	   (the rounding read once for the six numbers) */
	if (through_w)
	{
		port_vk_four ones = { 1.0f, 1.0f, 1.0f, 1.0f }, under;
		port_raster_snap_corners(triangle->x, triangle->y, step_x, step_y);
		area = (long long)(step_x[1] - step_x[0]) * (step_y[2] - step_y[0]) -
			(long long)(step_y[1] - step_y[0]) * (step_x[2] - step_x[0]);
		under[0] = triangle->w[0];
		under[1] = triangle->w[1];
		under[2] = triangle->w[2];
		under[3] = (float)(area < 0 ? -area : area);
		over = ones / under;
	}
	for (i = 0; i < 3; i++, corner += PORT_PIXEL_CORNER_FLOATS)
	{
		float w = even ? 1.0f : triangle->w[i];
		/* the middle of the host's depth range: the shader
		   writes the depth on w and (round 346) on z itself, so
		   the host device cuts nothing at its depth range */
		float z = 0.5f;
		/* round 364: through 1/w, from the steps above */
		float x = even ? triangle->x[i] : through_w ? port_vk_from_step(triangle->x[i], step_x[i]) :
			port_vk_on_step(triangle->x[i]);
		float y = even ? triangle->y[i] : through_w ? port_vk_from_step(triangle->y[i], step_y[i]) :
			port_vk_on_step(triangle->y[i]);
		corner[0] = x * scale * w;
		corner[1] = y * scale * w;
		corner[2] = z * w;
		corner[3] = w;
		memcpy(corner + PORT_PIXEL_CORNER_COLOR, triangle->color[i], 4 * sizeof(float));
		memcpy(corner + PORT_PIXEL_CORNER_SPECULAR, triangle->specular[i], 4 * sizeof(float));
		memcpy(corner + PORT_PIXEL_CORNER_TEXTURE, triangle->texture[i], 16 * sizeof(float));
		corner[PORT_PIXEL_CORNER_FOG] = triangle->fog[i];
		/* round 354: one over the corner's w, as the software
		   path works it out once a triangle (graphics_raster.c's
		   port_raster_band, over_w), where the shader divided at
		   every pixel */
		corner[PORT_PIXEL_CORNER_OVER_W] = over[i];
		/* the place as the software path takes it: as it is
		   for its planes, in steps for its edges */
		corner[PORT_PIXEL_CORNER_X] = triangle->x[i];
		corner[PORT_PIXEL_CORNER_Y] = triangle->y[i];
		if (through_w)
		{
			corner[PORT_PIXEL_CORNER_X] = (float)step_x[i];
			corner[PORT_PIXEL_CORNER_Y] = (float)step_y[i];
		}
	}
	/* the record: the triangle's own numbers, once */
	memcpy(record + PORT_PIXEL_RECORD_LODS, lods, sizeof(lods));
	memcpy(record + PORT_PIXEL_RECORD_PLANE, plane, sizeof(plane));
	record[PORT_PIXEL_RECORD_FIRST] = first_corner;
	record[PORT_PIXEL_RECORD_THROUGH_W] = through_w ? 1.0f : 0.0f;
	/* round 354: one over the area in steps, as the software path
	   takes it (1.0f / (float) of its size: port_raster_band's
	   over_area), with the area's sign; the shader worked the
	   area out again at every pixel (the same bits: a float
	   turned is exact) */
	record[PORT_PIXEL_RECORD_OVER_AREA] = !through_w ? port_vk_over_planes(triangle) : area < 0 ? -over[3] : over[3];
	/* round 361: copied in line (PORT_VK_COPY_INLINE), where it was a
	   call of the C library's for every triangle. Round 367: the stages
	   made alone, and nothing where the triangle has no planes (no shader
	   reads them then). Round 368 (lane 2's request 1 of its round 253):
	   of lane 2's planes too, those of the planes' stages and needs alone,
	   so its call may leave the others unmade: the fragment shader reads
	   no other stage's; with the switch at 0 or the check, zeros in the
	   others' places */
	for (i = 0; i < PORT_TEXTURE_STAGES; i++)
	{
		float *to = record + PORT_PIXEL_RECORD_LOD_PLANES + 12 * i;
		if (made && (made_stages & (lod_planes.stages | lod_planes.needs) & (1u << i)))
			PORT_VK_COPY_INLINE(to, lod_planes.p[i], sizeof(lod_planes.p[i]));
		else if (planes_mode != 1)
			PORT_VK_ZERO_INLINE(to, sizeof(lod_planes.p[i]));
	}
	record[PORT_PIXEL_RECORD_Z_PLANE] = z_plane[0];
	record[PORT_PIXEL_RECORD_Z_PLANE + 1] = z_plane[1];
	record[PORT_PIXEL_RECORD_Z_PLANE + 2] = z_plane[2];
	record[PORT_PIXEL_RECORD_Z_PLANE + 3] = 0.0f;
}

/* round 368: the wide form of port_vk_record_one: a triangle weighed
   through 1/w (nearly every triangle of a level's draws) written straight
   into the corners' buffer from the SSE registers. Until now its planes
   went through a struct on the stack and were copied from there into the
   record (the plane of 1/w's copy alone was 1.4% of the main thread on
   map C, the stages' 1.1%), its corners' steps through a call and two
   arrays, one over the corners' w was worked out twice, and the levels of
   detail were worked out on all four stages only for the notes' count of
   triangles past level 0, as every one of them was then set to -1 (the
   shader works them out at each pixel). Here:

   - the corners' places in steps, their differences and one over w come
     from one conversion and one division each;
   - the planes of 1/w and of the stages read (draw->make) go from the
     registers into the record;
   - the level is asked only whether it is past level 0: rho against the
     least rho that is (port_vk_past_from), on the stages that read their
     levels, with no logarithm;
   - each number written is the one port_vk_record_one writes, bit for
     bit: the same single-precision steps in the same order, a lane each.
     The area is taken in double precision, which holds the products of
     two steps' differences (each below 2^25) and their difference whole,
     as the 64-bit integers did.

   The places of the stages with no planes keep what they held, as since
   round 367 (no shader reads them). A record's 40 vectors fill ten whole
   cache lines, and the buffer is far larger than a processor's own
   caches, so each line has to be fetched before it is written: the lines
   of the triangle PORT_VK_RECORD_AHEAD on are asked for as each triangle
   is written, which took a third off the form's time (stores past the
   caches, _mm_stream_ps, were tried too: on the round's host they took
   three times as long as plain ones).

   0, and the triangle is port_vk_record_one's, where it is not weighed
   through 1/w (or a w is not above 0), a corner's place is not within
   32,768 pixels (port_vk_from_step), or a number made is not a number.

   HALO2_PORT_VULKAN_RECORD_WIDE: unset or 1, the wide form; 0, every
   triangle one number at a time, as before round 368; check, both, every
   float a shader reads and the answer past level 0 compared bit for bit
   (the buffer taking the old way's), a difference counted and told on the
   standard error (the first 8). With HALO2_PORT_VULKAN_RECORD_PLANES or
   HALO2_PORT_VULKAN_FLAT_LODS set away from their defaults, and while the
   units do not both round to the nearest, a draw goes one at a time. -1
   not read yet */
static int port_vk_record_wide_mode = -1;
/* triangles written the wide way, one at a time, compared, different */
static unsigned long long port_vk_record_wide_counts[4];

static int port_vk_record_wide_on(void)
{
	if (port_vk_record_wide_mode < 0)
	{
		char const *v = getenv("HALO2_PORT_VULKAN_RECORD_WIDE");
		port_vk_record_wide_mode = v && v[0] == '0' && !v[1] ? 0 : v && !strcmp(v, "check") ? 2 : 1;
	}
	return port_vk_record_wide_mode;
}

void port_vulkan_record_wide_counts(unsigned long long counts[4])
{
	int i;
	pthread_mutex_lock(&port_vulkan_lock);
	for (i = 0; i < 4; i++)
		counts[i] = port_vk_record_wide_counts[i];
	pthread_mutex_unlock(&port_vulkan_lock);
}

/* the layout port_vk_record_wide reads a triangle in, in floats */
typedef char port_vk_triangle_layout[offsetof(struct port_triangle, x) == 0 &&
	offsetof(struct port_triangle, y) == 3 * sizeof(float) && offsetof(struct port_triangle, z) == 6 * sizeof(float) &&
	offsetof(struct port_triangle, w) == 9 * sizeof(float) && offsetof(struct port_triangle, color) == 12 * sizeof(float) &&
	offsetof(struct port_triangle, specular) == 24 * sizeof(float) &&
	offsetof(struct port_triangle, texture) == 36 * sizeof(float) &&
	offsetof(struct port_triangle, fog) == 84 * sizeof(float) ? 1 : -1];
/* and the one it writes */
typedef char port_vk_record_layout[PORT_PIXEL_CORNER_FLOATS == 32 && PORT_PIXEL_CORNER_W == 3 &&
	PORT_PIXEL_CORNER_COLOR == 4 && PORT_PIXEL_CORNER_SPECULAR == 8 && PORT_PIXEL_CORNER_TEXTURE == 12 &&
	PORT_PIXEL_CORNER_FOG == 28 && PORT_PIXEL_CORNER_OVER_W == 29 && PORT_PIXEL_CORNER_X == 30 &&
	PORT_PIXEL_CORNER_Y == 31 && PORT_PIXEL_RECORD_FLOATS == 64 && PORT_PIXEL_RECORD_LODS == 0 &&
	PORT_PIXEL_RECORD_PLANE == 4 && PORT_PIXEL_RECORD_FIRST == 9 && PORT_PIXEL_RECORD_THROUGH_W == 10 &&
	PORT_PIXEL_RECORD_OVER_AREA == 11 && PORT_PIXEL_RECORD_LOD_PLANES == 12 && PORT_PIXEL_RECORD_Z_PLANE == 60 ? 1 : -1];

/* whether a stage with these eight numbers reads past level 0 at rho, by
   the levels' own steps (graphics_pixel.c's port_pixel_lods) */
static int port_vk_past_at(float rho, float const numbers[8])
{
	return port_stage_lod(rho, rho == 0.0f ? -INFINITY : 0.5f * log2f(rho), numbers) > 0.25f;
}

/* the least rho at which it does, searched for between 0 and infinity:
   port_stage_lod never falls as rho grows. 0 where it does at any rho,
   and *never set where at none. Kept for the numbers met last (the two
   texel scales are not among them: they make rho); a level's materials
   have few */
static float port_vk_past_from(float const numbers[8], int *never)
{
	static struct { float numbers[6]; float from; int never, used; } kept[16];
	DWORD bias, last;
	unsigned slot;
	memcpy(&bias, &numbers[2], sizeof(bias));
	memcpy(&last, &numbers[3], sizeof(last));
	slot = ((bias >> 20) ^ (bias >> 12) ^ (last >> 19) ^ (numbers[7] > 0.5f ? 5u : 0)) & 15u;
	if (!kept[slot].used || memcmp(kept[slot].numbers, numbers + 2, sizeof(kept[slot].numbers)) != 0)
	{
		DWORD low = 0, high = 0x7f800000u;   /* the bits of 0 and of infinity */
		memcpy(kept[slot].numbers, numbers + 2, sizeof(kept[slot].numbers));
		kept[slot].used = 1;
		kept[slot].never = !port_vk_past_at(INFINITY, numbers);
		if (port_vk_past_at(0.0f, numbers))
			high = 0;
		while (high - low > 1)
		{
			DWORD middle = low + (high - low) / 2;
			float rho;
			memcpy(&rho, &middle, sizeof(rho));
			if (port_vk_past_at(rho, numbers))
				high = middle;
			else
				low = middle;
		}
		memcpy(&kept[slot].from, &high, sizeof(high));
	}
	*never = kept[slot].never;
	return kept[slot].from;
}

/* a draw's recording: its stages and, for the wide form, what its
   triangles share */
static void port_vk_recording_begin(struct port_vk_recording *draw, struct port_pixel_state const *pixel,
	int shape_depth, int wide)
{
	DWORD stage;
	unsigned short control;
	draw->pixel = pixel;
	draw->shape_depth = shape_depth;
	draw->planes_mode = port_vk_record_planes_on();
	port_vk_record_stages_of(pixel, &draw->stages);
	draw->past_level0 = draw->wide_triangles = draw->one_triangles = draw->compared = draw->different = 0;
	/* the wide form's conversion to steps is lrintf's where both units
	   round to the nearest (graphics_raster.c's port_raster_both_nearest,
	   the start-up's rounding, which the game keeps) */
#if defined(__i386__) || defined(__x86_64__)
	__asm__ __volatile__("fnstcw %0" : "=m"(control));
#else
	control = port_x87_control_word();   /* port/compat/not_x86 */
#endif
	draw->wide = draw->planes_mode == 1 && port_vk_flat_lods_on() == 0 && !(control & 0x0c00u) &&
		!(_mm_getcsr() & 0x6000u) ? wide : 0;
	if (!draw->wide)
		return;
	draw->make = draw->stages.flat_on | draw->stages.needs;
	draw->past_always = 0;
	draw->past_stages = 0;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		float numbers[8], from;
		int never;
		draw->lods[stage] = 0.0f;
		if (!(draw->stages.flat_on & (1u << stage)))
			continue;
		draw->lods[stage] = -1.0f;
		port_stage_lod_numbers(&pixel->samplers[stage], numbers);
		if (!(numbers[5] > 0.5f))
			continue;   /* it reads level 0 alone */
		from = port_vk_past_from(numbers, &never);
		if (never)
			continue;
		if (from == 0.0f)
			draw->past_always = 1;
		else
		{
			struct port_vk_past_stage *past = &draw->past[draw->past_stages++];
			past->stage = stage;
			past->scale[0] = past->scale[2] = numbers[0];
			past->scale[1] = past->scale[3] = numbers[1];
			past->from = from;
		}
	}
}

#define PORT_VK_SPLAT(v, lane) _mm_shuffle_ps((v), (v), _MM_SHUFFLE(lane, lane, lane, lane))

/* round 373: a triangle's corners as the wide form reads them: the three
   places and w's in registers (the fourth lane not read), the rest where
   it lies. Two sources: a triangle written out (port_triangle, 348 bytes:
   the draws a cut touched, and every draw before this round) or the
   draw's vertices themselves with the triangle's three numbers among
   them, so a draw no cut touches never writes its triangles out. The
   numbers read are the same either way */
struct port_vk_corners
{
	__m128 x, y, z, w, fog;
	float const *color[3], *specular[3], *texture[3];
};

typedef char port_vk_vertex_layout[offsetof(struct port_vertex_out, x) == 0 && offsetof(struct port_vertex_out, w) == 3 *
	sizeof(float) && offsetof(struct port_vertex_out, color) == 4 * sizeof(float) &&
	offsetof(struct port_vertex_out, specular) == 8 * sizeof(float) &&
	offsetof(struct port_vertex_out, texture) == 12 * sizeof(float) &&
	offsetof(struct port_vertex_out, fog) == 28 * sizeof(float) ? 1 : -1];

static inline __attribute__((always_inline)) void port_vk_corners_of_triangle(struct port_triangle const *triangle,
	struct port_vk_corners *out)
{
	float const *from = (float const *)triangle;
	__m128 fog = _mm_loadu_ps(from + 83);   /* the last three floats, and the one before them */
	int i;
	out->x = _mm_loadu_ps(from);
	out->y = _mm_loadu_ps(from + 3);
	out->z = _mm_loadu_ps(from + 6);
	out->w = _mm_loadu_ps(from + 9);
	out->fog = _mm_shuffle_ps(fog, fog, _MM_SHUFFLE(3, 3, 2, 1));
	for (i = 0; i < 3; i++)
	{
		out->color[i] = from + 12 + 4 * i;
		out->specular[i] = from + 24 + 4 * i;
		out->texture[i] = from + 36 + 16 * i;
	}
}

static inline __attribute__((always_inline)) void port_vk_corners_of_places(struct port_vertex_out const *vertices,
	unsigned const place[3], struct port_vk_corners *out)
{
	__m128 a, b, c, d = _mm_setzero_ps();
	int i;
	a = _mm_loadu_ps(&vertices[place[0]].x);
	b = _mm_loadu_ps(&vertices[place[1]].x);
	c = _mm_loadu_ps(&vertices[place[2]].x);
	_MM_TRANSPOSE4_PS(a, b, c, d);
	out->x = a;
	out->y = b;
	out->z = c;
	out->w = d;
	out->fog = _mm_movelh_ps(_mm_unpacklo_ps(_mm_load_ss(&vertices[place[0]].fog), _mm_load_ss(&vertices[place[1]].fog)),
		_mm_load_ss(&vertices[place[2]].fog));
	for (i = 0; i < 3; i++)
	{
		out->color[i] = vertices[place[i]].color;
		out->specular[i] = vertices[place[i]].specular;
		out->texture[i] = vertices[place[i]].texture[0];
	}
}

/* the triangle written out from its places, where one number at a time is
   asked for (graphics_raster.c's port_triangle_of) */
static void port_vk_triangle_of_places(struct port_vertex_out const *vertices, unsigned const place[3],
	struct port_triangle *out)
{
	int i;
	for (i = 0; i < 3; i++)
	{
		struct port_vertex_out const *corner = &vertices[place[i]];
		out->x[i] = corner->x;
		out->y[i] = corner->y;
		out->z[i] = corner->z;
		out->w[i] = corner->w;
		memcpy(out->color[i], corner->color, sizeof(out->color[i]));
		memcpy(out->specular[i], corner->specular, sizeof(out->specular[i]));
		memcpy(out->texture[i], corner->texture, sizeof(out->texture[i]));
		out->fog[i] = corner->fog;
	}
}

/* one triangle the wide way (above); *is_past: a stage reads past level 0 */
static inline __attribute__((always_inline)) int port_vk_record_wide(struct port_vk_recording const *draw,
	struct port_vk_corners const *from, float *out, float first_corner, int *is_past)
{
	float *record = out + PORT_PIXEL_RECORD;
	__m128 const half = _mm_set1_ps(0.5f), one = _mm_set1_ps(1.0f), none = _mm_setzero_ps();
	__m128 const size = _mm_castsi128_ps(_mm_set1_epi32(0x7fffffff)), far = _mm_set1_ps(32768.0f);
	__m128 const three = _mm_castsi128_ps(_mm_setr_epi32(-1, -1, -1, 0));
	__m128 x = _mm_and_ps(from->x, three), y = _mm_and_ps(from->y, three);
	__m128 w = from->w;   /* the fourth lane not read */
	__m128 fx, fy, dx, dy, dx01, dx20, dy01, dy20, twice, inverse, over, d0, d1, d2, plane, tail;
	__m128 bad = none;
	__m128i step_x, step_y;
	float area_sign;
	DWORD stage;
	int i;
	/* every w above 0, not all three the same (port_vk_perspective), and
	   every place within port_vk_from_step's reach */
	if ((_mm_movemask_ps(_mm_and_ps(_mm_cmpgt_ps(w, none), _mm_and_ps(_mm_cmplt_ps(_mm_and_ps(x, size), far),
		_mm_cmplt_ps(_mm_and_ps(y, size), far)))) & 7) != 7 ||
		(_mm_movemask_ps(_mm_cmpeq_ps(w, _mm_shuffle_ps(w, w, _MM_SHUFFLE(3, 0, 2, 1)))) & 3) == 3)
		return 0;
	fx = _mm_and_ps(_mm_sub_ps(x, half), three);
	fy = _mm_and_ps(_mm_sub_ps(y, half), three);
	/* the corners' places in steps (port_raster_snap_corners) */
	step_x = _mm_cvtps_epi32(_mm_mul_ps(fx, _mm_set1_ps((float)PORT_RASTER_STEP)));
	step_y = _mm_cvtps_epi32(_mm_mul_ps(fy, _mm_set1_ps((float)PORT_RASTER_STEP)));
	/* the area in steps: (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0) */
	{
		__m128i across = _mm_sub_epi32(step_x, _mm_shuffle_epi32(step_x, _MM_SHUFFLE(0, 0, 0, 0)));
		__m128i down = _mm_sub_epi32(step_y, _mm_shuffle_epi32(step_y, _MM_SHUFFLE(0, 0, 0, 0)));
		__m128d products = _mm_mul_pd(_mm_cvtepi32_pd(_mm_shuffle_epi32(across, _MM_SHUFFLE(3, 3, 2, 1))),
			_mm_cvtepi32_pd(_mm_shuffle_epi32(down, _MM_SHUFFLE(3, 3, 1, 2))));
		__m128d area = _mm_sub_sd(products, _mm_unpackhi_pd(products, products));
		__m128 room;
		area_sign = _mm_comilt_sd(area, _mm_setzero_pd()) ? -1.0f : 1.0f;
		area = _mm_andnot_pd(_mm_set_sd(-0.0), area);
		room = _mm_cvtsd_ss(none, area);
		/* one over each w and over the area's size, in one division */
		room = _mm_shuffle_ps(w, room, _MM_SHUFFLE(0, 0, 2, 2));
		over = _mm_div_ps(one, _mm_shuffle_ps(w, room, _MM_SHUFFLE(2, 0, 1, 0)));
	}
	/* the planes' shared numbers (graphics_raster.c's plane arithmetic) */
	dx = _mm_sub_ps(fx, _mm_shuffle_ps(fx, fx, _MM_SHUFFLE(3, 0, 2, 1)));
	dy = _mm_sub_ps(fy, _mm_shuffle_ps(fy, fy, _MM_SHUFFLE(3, 0, 2, 1)));
	dx01 = PORT_VK_SPLAT(dx, 0);
	dx20 = PORT_VK_SPLAT(dx, 2);
	dy01 = PORT_VK_SPLAT(dy, 0);
	dy20 = PORT_VK_SPLAT(dy, 2);
	twice = _mm_sub_ps(_mm_mul_ps(dx01, dy20), _mm_mul_ps(dx20, dy01));
	inverse = _mm_comineq_ss(twice, none) ? _mm_div_ss(one, twice) : none;
	inverse = PORT_VK_SPLAT(inverse, 0);
	d0 = PORT_VK_SPLAT(over, 0);
	d1 = PORT_VK_SPLAT(over, 1);
	d2 = PORT_VK_SPLAT(over, 2);
	/* the plane the record takes: 1/w's (with stages' planes, or the depth
	   on w), z's, or none; its fifth number and the triangle's own */
	tail = _mm_setr_ps(0.0f, first_corner, 1.0f, _mm_cvtss_f32(PORT_VK_SPLAT(over, 3)) * area_sign);
	if (draw->make || draw->pixel->depth == 2)
	{
		__m128 da01 = _mm_sub_ss(d0, d1), da20 = _mm_sub_ss(d2, d0);
		__m128 q1 = _mm_mul_ss(_mm_sub_ss(_mm_mul_ss(da01, dy20), _mm_mul_ss(dy01, da20)), inverse);
		__m128 q2 = _mm_mul_ss(_mm_sub_ss(_mm_mul_ss(da20, dx01), _mm_mul_ss(dx20, da01)), inverse);
		plane = _mm_movelh_ps(_mm_unpacklo_ps(d0, q1), _mm_unpacklo_ps(q2, fx));
		bad = _mm_cmpunord_ps(plane, plane);
		tail = _mm_move_ss(tail, fy);
	}
	else
		plane = none;
	{
		__m128 z_place = none;
		if (draw->pixel->depth != 2 && draw->shape_depth == 1)
		{
			/* (the call reads the corners' x, y and z alone) */
			struct port_triangle places;
			float z_plane[5];
			_mm_storeu_ps(places.x, x);
			_mm_storeu_ps(places.y, y);
			_mm_storeu_ps(places.z, from->z);
			port_triangle_z_plane(&places, draw->pixel, z_plane);
			z_place = _mm_and_ps(_mm_loadu_ps(z_plane), three);
			if (!draw->make)
			{
				plane = _mm_loadu_ps(z_plane);
				tail = _mm_move_ss(tail, _mm_load_ss(z_plane + 4));
			}
		}
		_mm_storeu_ps(record + PORT_PIXEL_RECORD_LODS, _mm_loadu_ps(draw->lods));
		_mm_storeu_ps(record + PORT_PIXEL_RECORD_PLANE, plane);
		_mm_storeu_ps(record + PORT_PIXEL_RECORD_PLANE + 4, tail);
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		{
			float *to = record + PORT_PIXEL_RECORD_LOD_PLANES + 12 * stage;
			__m128 p0, p1, p2, da01, da20, across, down, low, high, middle;
			if (!(draw->make & (1u << stage)))
				continue;
			/* port_vk_record_planes_made's steps, straight to the record */
			p0 = _mm_mul_ps(_mm_loadu_ps(from->texture[0] + 4 * stage), d0);
			p1 = _mm_mul_ps(_mm_loadu_ps(from->texture[1] + 4 * stage), d1);
			p2 = _mm_mul_ps(_mm_loadu_ps(from->texture[2] + 4 * stage), d2);
			da01 = _mm_sub_ps(p0, p1);
			da20 = _mm_sub_ps(p2, p0);
			across = _mm_mul_ps(_mm_sub_ps(_mm_mul_ps(da01, dy20), _mm_mul_ps(dy01, da20)), inverse);
			down = _mm_mul_ps(_mm_sub_ps(_mm_mul_ps(da20, dx01), _mm_mul_ps(dx20, da01)), inverse);
			bad = _mm_or_ps(bad, _mm_or_ps(_mm_cmpunord_ps(p0, across), _mm_cmpunord_ps(down, down)));
			/* each coordinate's three numbers in turn: at the first
			   corner, across, down */
			low = _mm_unpacklo_ps(p0, across);
			high = _mm_unpackhi_ps(p0, across);
			middle = _mm_shuffle_ps(low, down, _MM_SHUFFLE(1, 1, 3, 3));
			_mm_storeu_ps(to, _mm_shuffle_ps(low, _mm_shuffle_ps(down, low, _MM_SHUFFLE(2, 2, 0, 0)),
				_MM_SHUFFLE(2, 0, 1, 0)));
			_mm_storeu_ps(to + 4, _mm_shuffle_ps(middle, high, _MM_SHUFFLE(1, 0, 2, 0)));
			_mm_storeu_ps(to + 8, _mm_shuffle_ps(_mm_shuffle_ps(down, high, _MM_SHUFFLE(2, 2, 2, 2)),
				_mm_shuffle_ps(high, down, _MM_SHUFFLE(3, 3, 3, 3)), _MM_SHUFFLE(2, 0, 2, 0)));
		}
		if (_mm_movemask_ps(bad))
			return 0;
		_mm_storeu_ps(record + PORT_PIXEL_RECORD_Z_PLANE, z_place);
	}
	/* past level 0: the flat planes' changes across a pixel in texels
	   (port_triangle_texture_planes, port_pixel_lods) against the least rho */
	*is_past = draw->past_always;
	for (i = 0; !*is_past && i < (int)draw->past_stages; i++)
	{
		struct port_vk_past_stage const *past = &draw->past[i];
		DWORD const at = 4 * past->stage;
		__m128 t0 = _mm_castsi128_ps(_mm_loadl_epi64((__m128i const *)(void const *)(from->texture[0] + at)));
		__m128 t1 = _mm_castsi128_ps(_mm_loadl_epi64((__m128i const *)(void const *)(from->texture[1] + at)));
		__m128 t2 = _mm_castsi128_ps(_mm_loadl_epi64((__m128i const *)(void const *)(from->texture[2] + at)));
		__m128 da01 = _mm_sub_ps(t0, t1), da20 = _mm_sub_ps(t2, t0);
		/* across x in the first two lanes, across y in the others */
		__m128 left = _mm_mul_ps(_mm_movelh_ps(da01, da20), _mm_movelh_ps(dy20, dx01));
		__m128 right = _mm_mul_ps(_mm_movelh_ps(dy01, dx20), _mm_movelh_ps(da20, da01));
		__m128 texels = _mm_mul_ps(_mm_mul_ps(_mm_sub_ps(left, right), inverse), _mm_loadu_ps(past->scale));
		__m128 squares = _mm_mul_ps(texels, texels);
		__m128 sums = _mm_add_ps(squares, _mm_shuffle_ps(squares, squares, _MM_SHUFFLE(2, 3, 0, 1)));
		/* the larger as a > b ? a : b gives it */
		*is_past = _mm_comige_ss(_mm_max_ss(sums, _mm_movehl_ps(sums, sums)), _mm_set_ss(past->from));
	}
	/* the three corners */
	{
		__m128 const step = _mm_set1_ps(1.0f / (float)PORT_RASTER_STEP);
		__m128 const scale = _mm_set1_ps(1.0f / (float)PORT_HOST_VIEWPORT_HALF);
		__m128 sx = _mm_cvtepi32_ps(step_x), sy = _mm_cvtepi32_ps(step_y);
		__m128 px = _mm_mul_ps(_mm_mul_ps(_mm_add_ps(_mm_mul_ps(sx, step), half), scale), w);
		__m128 py = _mm_mul_ps(_mm_mul_ps(_mm_add_ps(_mm_mul_ps(sy, step), half), scale), w);
		__m128 pz = _mm_mul_ps(half, w);
		__m128 fog = from->fog, place[3], last[3], a, b, c, d;
		a = _mm_unpacklo_ps(px, py);
		b = _mm_unpacklo_ps(pz, w);
		place[0] = _mm_movelh_ps(a, b);
		place[1] = _mm_movehl_ps(b, a);
		place[2] = _mm_movelh_ps(_mm_unpackhi_ps(px, py), _mm_unpackhi_ps(pz, w));
		c = _mm_unpacklo_ps(fog, over);
		d = _mm_unpacklo_ps(sx, sy);
		last[0] = _mm_movelh_ps(c, d);
		last[1] = _mm_movehl_ps(d, c);
		last[2] = _mm_movelh_ps(_mm_unpackhi_ps(fog, over), _mm_unpackhi_ps(sx, sy));
		for (i = 0; i < 3; i++, out += PORT_PIXEL_CORNER_FLOATS)
		{
			_mm_storeu_ps(out, place[i]);
			_mm_storeu_ps(out + PORT_PIXEL_CORNER_COLOR, _mm_loadu_ps(from->color[i]));
			_mm_storeu_ps(out + PORT_PIXEL_CORNER_SPECULAR, _mm_loadu_ps(from->specular[i]));
			_mm_storeu_ps(out + PORT_PIXEL_CORNER_TEXTURE, _mm_loadu_ps(from->texture[i]));
			_mm_storeu_ps(out + PORT_PIXEL_CORNER_TEXTURE + 4, _mm_loadu_ps(from->texture[i] + 4));
			_mm_storeu_ps(out + PORT_PIXEL_CORNER_TEXTURE + 8, _mm_loadu_ps(from->texture[i] + 8));
			_mm_storeu_ps(out + PORT_PIXEL_CORNER_TEXTURE + 12, _mm_loadu_ps(from->texture[i] + 12));
			_mm_storeu_ps(out + PORT_PIXEL_CORNER_FOG, last[i]);
		}
	}
	return 1;
}

/* the check: the wide form's floats that a shader reads (wide) against
   the old way's (old): 1 where every one of them is the same */
static int port_vk_record_same(struct port_vk_recording const *draw, float const *wide, float const *old)
{
	float const *a = wide + PORT_PIXEL_RECORD, *b = old + PORT_PIXEL_RECORD;
	DWORD stage;
	if (memcmp(wide, old, PORT_PIXEL_RECORD * sizeof(float)) != 0 ||
		memcmp(a + PORT_PIXEL_RECORD_PLANE, b + PORT_PIXEL_RECORD_PLANE, 8 * sizeof(float)) != 0 ||
		memcmp(a + PORT_PIXEL_RECORD_Z_PLANE, b + PORT_PIXEL_RECORD_Z_PLANE, 4 * sizeof(float)) != 0)
		return 0;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		if (((draw->stages.on & (1u << stage)) &&
			memcmp(a + PORT_PIXEL_RECORD_LODS + stage, b + PORT_PIXEL_RECORD_LODS + stage, sizeof(float)) != 0) ||
			((draw->make & (1u << stage)) && memcmp(a + PORT_PIXEL_RECORD_LOD_PLANES + 12 * stage,
			b + PORT_PIXEL_RECORD_LOD_PLANES + 12 * stage, 12 * sizeof(float)) != 0))
			return 0;
	return 1;
}

/* how many triangles ahead of the one written the buffer's lines are
   asked for (3 to 12 took the same time; past the draw's end they are the
   next draw's, past the buffer's nothing). The buffer is far larger than
   the processor's caches, so each line had to be fetched at the first write
   into it: asking ahead took a third off the loop. Stores past the caches
   took three times as long */
#define PORT_VK_RECORD_AHEAD 6

/* a draw's triangles into corners (160 floats each), the first of them
   the buffer's float number first_float */
static __attribute__((noinline)) void port_vk_record_triangles(struct port_vk_recording *draw,
	struct port_triangle const *triangles, unsigned count, float *corners, size_t first_float)
{
	unsigned t;
	if (draw->wide == 1)
	{
		unsigned pasts = 0, wide = 0;
		for (t = 0; t < count; t++, corners += PORT_PIXEL_TRIANGLE_FLOATS)
		{
			float first_corner = (float)(first_float + (size_t)t * PORT_PIXEL_TRIANGLE_FLOATS);
			int is_past = 0, line;
			struct port_vk_corners from;
			for (line = 0; line < PORT_PIXEL_TRIANGLE_FLOATS; line += 16)
				_mm_prefetch((char const *)(corners + PORT_VK_RECORD_AHEAD * PORT_PIXEL_TRIANGLE_FLOATS + line), _MM_HINT_T0);
			port_vk_corners_of_triangle(&triangles[t], &from);
			if (port_vk_record_wide(draw, &from, corners, first_corner, &is_past))
			{
				wide++;
				pasts += (unsigned)is_past;
			}
			else
				port_vk_record_one(draw, &triangles[t], corners, first_corner);
		}
		draw->past_level0 += pasts;
		draw->wide_triangles += wide;
		draw->one_triangles += count - wide;
		if (draw->make)
		{
			draw->stages.tally[0] += wide;
			draw->stages.tally[1] += wide * port_vk_mask_bits[draw->make & 15u];
			draw->stages.tally[2] += wide * port_vk_mask_bits[15u & ~draw->make];
		}
		return;
	}
	for (t = 0; t < count; t++, corners += PORT_PIXEL_TRIANGLE_FLOATS)
	{
		float first_corner = (float)(first_float + (size_t)t * PORT_PIXEL_TRIANGLE_FLOATS);
		unsigned long pasts = draw->past_level0;
		port_vk_record_one(draw, &triangles[t], corners, first_corner);
		draw->one_triangles++;
		if (draw->wide == 2)
		{
			float wide[PORT_PIXEL_TRIANGLE_FLOATS];
			struct port_vk_corners from;
			int is_past = 0;
			port_vk_corners_of_triangle(&triangles[t], &from);
			if (!port_vk_record_wide(draw, &from, wide, first_corner, &is_past))
				continue;
			draw->compared++;
			if (!port_vk_record_same(draw, wide, corners) || (unsigned long)is_past != draw->past_level0 - pasts)
				draw->different++;
		}
	}
}

/* round 373: the same from the draw's vertices and its triangles' places
   in them; the triangles past the wide form's reach written out one by
   one. With the wide form off or its check on every triangle is written
   out, as before */
static __attribute__((noinline)) void port_vk_record_places(struct port_vk_recording *draw,
	struct port_vertex_out const *vertices, unsigned const (*places)[3], unsigned count, float *corners, size_t first_float)
{
	struct port_triangle triangle;
	unsigned t, pasts = 0, wide = 0;
	if (draw->wide != 1)
	{
		for (t = 0; t < count; t++)
		{
			port_vk_triangle_of_places(vertices, places[t], &triangle);
			port_vk_record_triangles(draw, &triangle, 1, corners + (size_t)t * PORT_PIXEL_TRIANGLE_FLOATS,
				first_float + (size_t)t * PORT_PIXEL_TRIANGLE_FLOATS);
		}
		return;
	}
	for (t = 0; t < count; t++, corners += PORT_PIXEL_TRIANGLE_FLOATS)
	{
		float first_corner = (float)(first_float + (size_t)t * PORT_PIXEL_TRIANGLE_FLOATS);
		struct port_vk_corners from;
		int is_past = 0, line;
		for (line = 0; line < PORT_PIXEL_TRIANGLE_FLOATS; line += 16)
			_mm_prefetch((char const *)(corners + PORT_VK_RECORD_AHEAD * PORT_PIXEL_TRIANGLE_FLOATS + line), _MM_HINT_T0);
		port_vk_corners_of_places(vertices, places[t], &from);
		if (port_vk_record_wide(draw, &from, corners, first_corner, &is_past))
		{
			wide++;
			pasts += (unsigned)is_past;
		}
		else
		{
			port_vk_triangle_of_places(vertices, places[t], &triangle);
			port_vk_record_one(draw, &triangle, corners, first_corner);
		}
	}
	draw->past_level0 += pasts;
	draw->wide_triangles += wide;
	draw->one_triangles += count - wide;
	if (draw->make)
	{
		draw->stages.tally[0] += wide;
		draw->stages.tally[1] += wide * port_vk_mask_bits[draw->make & 15u];
		draw->stages.tally[2] += wide * port_vk_mask_bits[15u & ~draw->make];
	}
}

/* the draw's counts, added to the file's at its end */
static void port_vk_recording_end(struct port_vk_recording const *draw)
{
	int i;
	for (i = 0; i < 3; i++)
		port_vk_record_plane_counts[i] += draw->stages.tally[i];
	port_vk_record_wide_counts[0] += draw->wide_triangles;
	port_vk_record_wide_counts[1] += draw->one_triangles;
	port_vk_record_wide_counts[2] += draw->compared;
	if (draw->different && port_vk_record_wide_counts[3] < 8)
		fprintf(stderr, "graphics: %lu of %lu triangles' records differ between the wide form and the old way\n",
			draw->different, draw->compared);
	port_vk_record_wide_counts[3] += draw->different;
}

/* for the host test (host/wide_test.c): count triangles of a draw
   of this state into corners; wide as HALO2_PORT_VULKAN_RECORD_WIDE's 0, 1
   and 2; counts: past level 0, wide, one at a time, compared, different,
   and the masks of the stages on and of those whose planes a triangle
   takes */
void port_vulkan_record_triangles(struct port_pixel_state const *pixel, int shape_depth, int wide,
	struct port_triangle const *triangles, unsigned count, float *corners, size_t first_float, unsigned long counts[7])
{
	struct port_vk_recording draw;
	port_vk_recording_begin(&draw, pixel, shape_depth, wide);
	port_vk_record_triangles(&draw, triangles, count, corners, first_float);
	counts[0] = draw.past_level0;
	counts[1] = draw.wide_triangles;
	counts[2] = draw.one_triangles;
	counts[3] = draw.compared;
	counts[4] = draw.different;
	counts[5] = draw.stages.on;
	counts[6] = draw.stages.flat_on | draw.stages.needs;
}

/* round 373: the same from the triangles' places among vertices */
void port_vulkan_record_places(struct port_pixel_state const *pixel, int shape_depth, int wide,
	struct port_vertex_out const *vertices, unsigned const (*places)[3], unsigned count, float *corners, size_t first_float,
	unsigned long counts[7])
{
	struct port_vk_recording draw;
	port_vk_recording_begin(&draw, pixel, shape_depth, wide);
	port_vk_record_places(&draw, vertices, places, count, corners, first_float);
	counts[0] = draw.past_level0;
	counts[1] = draw.wide_triangles;
	counts[2] = draw.one_triangles;
	counts[3] = draw.compared;
	counts[4] = draw.different;
	counts[5] = draw.stages.on;
	counts[6] = draw.stages.flat_on | draw.stages.needs;
}

/* round 371: whether a draw can go into the held command (above
   port_vk_merge_mode): its state is the last recorded, its pass the open
   one, its corners come right after, and its textures and constants
   (port_vk_uniforms_now's) are the same */
static int port_vk_held_takes(VkPipeline pipeline, VkRect2D const *scissor, float const blend[4],
	uint32_t const stencil[3], VkRenderPassBeginInfo const *pass, struct port_vulkan_texture *const textures[],
	VkSampler const samplers[], uint32_t first_vertex)
{
	int stage;
	if (!port_vk_held.count || !port_vk_merge_on() || !port_vk_state_kept_asked() ||
		port_vk_open_framebuffer != pass->framebuffer || port_vk_open_pass != pass->renderPass ||
		first_vertex != port_vk_held.first + port_vk_held.count ||
		!port_vk_kept_state.pipeline_set || port_vk_kept_state.pipeline != pipeline ||
		!port_vk_kept_state.view_set || memcmp(&port_vk_kept_state.scissor, scissor, sizeof(*scissor)) != 0 ||
		!port_vk_kept_state.blend_set || memcmp(port_vk_kept_state.blend, blend, 4 * sizeof(float)) != 0 ||
		memcmp(port_vk_kept_state.stencil, stencil, 3 * sizeof(uint32_t)) != 0)
		return 0;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		if (port_vk_held.views[stage] != (textures[stage] ? textures[stage]->view : VK_NULL_HANDLE) ||
			port_vk_held.samplers[stage] != samplers[stage])
			return 0;
	return memcmp(port_vk_uniforms[0], port_vk_uniforms[1], sizeof(port_vk_uniforms[0])) == 0;
}

/* a draw that writes no colour and tests the depth or the stencil, for the
   depth buffer's pass alone (port_vulkan_pixel_draw_timed says why) */
static void port_vk_reduce(struct port_pixel_state const *pixel, struct port_pixel_state *reduced)
{
	int stage;
	*reduced = *pixel;
	reduced->blend = 0;
	if (!reduced->alpha_test && !reduced->kill)
	{
		reduced->program = 0;
		reduced->fog = 0;
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			reduced->samplers[stage].on = 0;
	}
}

/* the texture modes that read a texel */
static int port_vk_mode_reads(DWORD mode)
{
	return mode == 1 || mode == 2 || mode == 3 || mode == 6 || mode == 9 || mode == 11 || mode == 12;
}

/* the pipeline's states of a draw, but for its shader. pass: 0 the colour
   image's, 1 with the depth buffer, 2 the depth buffer's alone; write: the
   colour channels written */
static void port_vk_states_of(struct port_pixel_state const *pixel, int pass, VkFlags write,
	struct port_vulkan_pipeline_key *key)
{
	memset(key, 0, sizeof(*key));
	key->pass = pass;
	key->write = write;
	/* the blend as the pipeline's state, where the shader does not do it
	   itself (port_vk_blend_reads) */
	if (pixel->blend && !port_vk_blend_reads)
	{
		key->blend = 1;
		key->source = port_vk_blend_factor(pixel->source_factor);
		key->destination = port_vk_blend_factor(pixel->destination_factor);
		key->operation = port_vk_blend_operation(pixel->operation);
	}
	if (pixel->depth)
	{
		key->depth_test = 1;
		key->depth_write = pixel->writes_depth != 0;
		key->depth_compare = port_vk_compare(pixel->depth_function);
	}
	if (pixel->stencil)
	{
		key->stencil = 1;
		key->stencil_compare = port_vk_compare(pixel->stencil_function);
		key->stencil_fail = port_vk_stencil_operation(pixel->stencil_fail);
		key->stencil_depth_fail = port_vk_stencil_operation(pixel->stencil_depth_fail);
		key->stencil_pass = port_vk_stencil_operation(pixel->stencil_pass);
	}
}

/* ---- a level's shapes before its first frame (round 377) ----

   A shape the last runs drew with is on the list (above). For a level this
   computer has not drawn yet the game has loaded every material by the
   time it draws the first frame, and graphics_level.c goes through them:
   for each different pass a material has it sets the device's states as the
   game would, and here the shape's key and the pipeline's are made from
   them as at a draw (port_vk_level_pass), but open (port_vk_open_shape):
   how many levels a bitmap has at its first draw nobody can tell. They go
   on the list before the file's, in the order graphics_level.c finds the
   likeliest, and the threads make them while the game waits, its loading
   screen still shown:
   HALO2_PORT_LEVEL_SHAPES, the seconds it waits at most (unset, 4; 0: a
   level's shapes are not worked out). What is left then is made beside the
   game, or by the draw that comes first.

   How many: HALO2_PORT_LEVEL_SHAPES_MOST; unset, every one on a graphics
   card, and 120, the likeliest, where the host device is the processor
   itself, whose pipelines cost 2.5 MB each (port_vk_pipelines_give_back):
   with the game's own passes there (graphics_own.c), fewer than the room
   (PORT_VK_PIPELINES_PROCESSOR).

   A host device whose driver makes a pipeline's code when the pipeline is
   made has it all before the frame. llvmpipe puts its code off to a
   pipeline's first draw (0.4 to 0.6 s a shape on a busy computer, once for
   each computer, as it keeps that code on the disk), which this does not
   reach.

   Why not more than 120 there: counted over four levels on first starts, 36
   passes past the first 120 were wanted at a draw. To have 30 of them ready
   takes 320 a level, 200 more pipelines and 500 MB of a 32-bit program's
   addresses, for draws that wait 30 ms each; a second wave made beside the
   game comes too late for a third of them. What was drawn once is in the
   file, and the next start has it. */
#define PORT_VK_LEVEL_SECONDS 4.0
#define PORT_VK_LEVEL_PROCESSOR 120
static double port_vk_level_seconds = -1.0;
static int port_vk_level_most = -1;      /* of a level's shapes, the likeliest so many */
static int port_vk_level_done;           /* the level that is there has its shapes on the list */
static int port_vk_level_knew;           /* of the file's shapes, those made with the level's */
static int port_vk_level_extra;          /* of the shapes put on the list, those that do not count as of the most */
static int port_vk_level_limit;          /* the most now: port_vk_level_most, or fewer when the menus come again */

/* the shape and the pipeline of a pass whose states are set, as at a draw;
   0 where the software path has it */
static int port_vk_pass_record(struct port_level_pass const *pass, struct port_vk_shape_record *out)
{
	struct port_pixel_state pixel, reduced;
	struct port_vk_shape_record record;
	DWORD mask = D3D__RenderState[D3DRS_COLORWRITEENABLE];
	VkFlags write = ((mask & 0x00010000u) ? 1u : 0) | ((mask & 0x00000100u) ? 2u : 0) | ((mask & 0x00000001u) ? 4u : 0) |
		((mask & 0x01000000u) ? 8u : 0);
	int depth_only, stage;
	if (!port_pixel_begin_ahead(&pixel))
		return 0;
	depth_only = write == 0 && (pixel.depth || pixel.stencil);
	if (depth_only)
	{
		port_vk_reduce(&pixel, &reduced);
		pixel = reduced;
	}
	memset(&record, 0, sizeof(record));
	port_vk_key_of(&pixel, !depth_only, &record.shape);
	record.shape.stipple = pass->stipple != 0;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		struct port_sampler const *s = &pixel.samplers[stage];
		DWORD mode = record.shape.modes[stage], bytes = 0;
		float divisors[4];
		if (!(record.shape.reads & (1u << stage)) || !port_vk_mode_reads(mode))
			continue;
		if (s->format == PORT_SHADOW_FORMAT && !record.shape.shadow_functions[stage])
			return 0;                    /* the software path's */
		if (s->format != PORT_SHADOW_FORMAT)
			bytes = pass->surfaces & 1u << stage ? 4 : port_vk_texture_divisors(s, divisors);
		record.shape.fixed[stage] = port_vk_fixed_of(s, mode, record.shape.shadow_functions[stage] != 0, bytes == 4,
			bytes == PORT_VK_FOURS ? divisors : NULL);
		if (bytes == 4)
			record.shape.signs |= (DWORD)(s->signs & 15) << 4 * stage;
	}
	if (!pass->one_level)
		port_vk_open_shape(&record.shape);
	port_vk_states_of(&pixel, depth_only ? 2 : pixel.depth || pixel.stencil, write, &record.pipeline);
	*out = record;
	return 1;
}

/* whether the host device has a record's pipeline already */
static int port_vk_pass_there(struct port_vk_shape_record const *record)
{
	int i;
	for (i = 0; i < port_vk_pipeline_count; i++)
		if (!memcmp(&port_vk_shaders[port_vk_pipeline_table[i].key.shader].key, &record->shape, sizeof(record->shape)))
		{
			struct port_vulkan_pipeline_key key = port_vk_pipeline_table[i].key;
			key.shader = 0;
			if (!memcmp(&key, &record->pipeline, sizeof(key)))
			{
				/* (what a level may draw with is as good as used when it
				   comes: else it would go moments later, unused for long) */
				port_vk_pipeline_table[i].second = port_vk_second;
				port_vk_pipeline_table[i].shown = port_vk_shown;
				return 1;
			}
		}
	return 0;
}

/* the game's own passes on the list, once, at the first clear with a depth
   buffer (the backend's lock held). The one thread makes them beside the
   game, before what is left of the file's: one the file has too is made in
   the game's own turn, also where the file's was past the room */
static int port_vk_own_pass(struct port_level_pass const *pass, void *unused)
{
	struct port_vk_shape_record record;
	int i = port_vk_shapes_count, own = i - port_vk_shapes_filed, filed;
	unsigned const turn = PORT_VK_SHAPES_LATER - PORT_VK_OWN_ROOM + (unsigned)port_vk_own_turn;
	(void)unused;
	if (own == PORT_VK_OWN_ROOM || port_vk_shapes_first + port_vk_own_turn >= port_vk_pipelines_most())
		return 0;
	if (!port_vk_pass_record(pass, &record) || port_vk_pass_there(&record))
		return 1;
	filed = port_vk_shapes_find(&record);
	/* (one that both the menus and the levels draw comes twice, and has one
	   place: counted twice, the last passes had none) */
	if (filed >= port_vk_shapes_filed || (filed >= 0 && port_vk_shapes[filed].turn < PORT_VK_SHAPES_LATER))
		return 1;
	port_vk_own_turn++;
	if (filed >= 0)
	{
		pthread_mutex_lock(&port_vk_shapes_lock);
		if (port_vk_shapes[filed].state == PORT_VK_SHAPE_GONE)
			port_vk_shapes_once_more(filed);
		port_vk_shapes[filed].turn = turn;
		pthread_mutex_unlock(&port_vk_shapes_lock);
		return 1;
	}
	port_vk_own_records[own] = record;
	pthread_mutex_lock(&port_vk_shapes_lock);
	memset(&port_vk_shapes[i], 0, sizeof(port_vk_shapes[i]));
	port_vk_shapes[i].record = &port_vk_own_records[own];
	port_vk_shapes[i].hash = port_vk_key_hash(&record, sizeof(record));
	port_vk_shapes[i].turn = turn;
	port_vk_shapes[i].state = PORT_VK_SHAPE_WAITS;
	port_vk_shapes[i].pipeline = VK_NULL_HANDLE;
	port_vk_shapes[i].second = port_vk_second;
	port_vk_shapes[i].shown = port_vk_shown;
	port_vk_shapes_count = port_vk_shapes_listed = i + 1;
	port_vk_own_counts[0]++;
	pthread_mutex_unlock(&port_vk_shapes_lock);
	return 1;
}

static void port_vk_own_begin(void)
{
	char const *wait = getenv("HALO2_PORT_SHAPES_WAIT");
	int const rank = port_vk_own_rank_read();
	if (port_vk_own_done || port_vk_shapes_count != port_vk_shapes_listed || !port_shapes_wanted())
		return;
	port_vk_own_done = 1;
	port_vk_own_rank = rank;
	if (rank < 0)
		return;
	if (port_vk_fixed_state < 0)
		port_vk_fixed_state_read();
	if (!port_vk_level_records)
		port_vk_level_records = malloc((PORT_VK_LEVEL_ROOM + PORT_VK_ASKED_ROOM) * sizeof(*port_vk_level_records));
	/* (the menus' first: they are drawn first) */
	port_own_passes(PORT_OWN_MENUS, rank, port_vk_own_pass, NULL);
	port_own_passes(PORT_OWN_LEVELS, rank, port_vk_own_pass, NULL);
	if (!port_vk_own_turn || !port_vk_shapes_start(1))
		return;
	pthread_mutex_lock(&port_vk_shapes_lock);
	pthread_cond_broadcast(&port_vk_shapes_signal);
	while (wait && *wait == '1' && port_vk_shapes_open(0))
		pthread_cond_wait(&port_vk_shapes_signal, &port_vk_shapes_lock);
	pthread_mutex_unlock(&port_vk_shapes_lock);
}

/* the threads for a level's shapes, begun as soon as it is known that some
   are wanted and before the list is made: they make the first ones while
   the game's thread still puts the others on it. One for each processor but
   one (the sound goes on meanwhile), eight at most. How many there are */
static int port_vk_level_threads;
static int port_vk_level_hurry(void)
{
	int const processors = (int)port_raster_processors();
	if (!port_vk_level_threads)
		port_vk_level_threads = port_vk_shapes_start(processors < 3 ? 1 : processors - 1);
	return port_vk_level_threads;
}

/* an entry that was on the list before the level: made with the level's
   from here on, and once more where its pipeline was given back; sure to
   be drawn, before those that are not */
static void port_vk_level_listed(int i, int sure)
{
	pthread_mutex_lock(&port_vk_shapes_lock);
	if (port_vk_shapes[i].state >= PORT_VK_SHAPE_GONE)
		port_vk_shapes_once_more(i);
	port_vk_shapes[i].level = 1;
	port_vk_shapes[i].turn = (sure ? 0 : PORT_VK_LEVEL_LATER) + (unsigned)port_vk_level_now.told++;
	/* (as new: port_vk_pipelines_give_back) */
	port_vk_shapes[i].second = port_vk_second;
	port_vk_shapes[i].shown = port_vk_shown;
	if (port_vk_shapes[i].state == PORT_VK_SHAPE_MADE)
		port_vk_level_now.made++;
	pthread_cond_signal(&port_vk_shapes_signal);
	pthread_mutex_unlock(&port_vk_shapes_lock);
}

/* whether the level has as many as it may (what was put on the list past
   the most does not count) */
static int port_vk_level_full(void)
{
	return port_vk_shapes_count - port_vk_shapes_listed + port_vk_level_knew - port_vk_level_extra >= port_vk_level_limit;
}

/* a shape the list does not have yet, after the rest of the level's; 0
   with no place left */
static int port_vk_level_append(struct port_vk_shape_record const *record, int sure)
{
	int i = port_vk_shapes_count;
	uint32_t const hash = port_vk_key_hash(record, sizeof(*record));
	VkPipeline there;
	if (!port_vk_level_records || i - port_vk_shapes_listed >= PORT_VK_LEVEL_ROOM)
		return 0;
	there = port_vk_aside_take(record, hash);
	port_vk_level_records[i - port_vk_shapes_listed] = *record;
	pthread_mutex_lock(&port_vk_shapes_lock);
	port_vk_shapes[i].record = &port_vk_level_records[i - port_vk_shapes_listed];
	port_vk_shapes[i].hash = hash;
	port_vk_shapes[i].turn = (sure ? 0 : PORT_VK_LEVEL_LATER) + (unsigned)port_vk_level_now.told++;
	port_vk_shapes[i].state = there ? PORT_VK_SHAPE_MADE : PORT_VK_SHAPE_WAITS;
	port_vk_shapes[i].level = 1;
	port_vk_shapes[i].asked = 0;
	port_vk_shapes[i].pipeline = there;
	port_vk_level_now.made += there != VK_NULL_HANDLE;
	port_vk_shapes[i].second = port_vk_second;
	port_vk_shapes[i].shown = port_vk_shown;
	port_vk_shapes_count++;
	pthread_cond_signal(&port_vk_shapes_signal);
	pthread_mutex_unlock(&port_vk_shapes_lock);
	return 1;
}

/* round 378: what this computer has drawn before is the surest to be drawn:
   the file's shapes that a pass of the level may come to (its open shape is
   theirs) are made with the level's, before the others, and once more where
   they were given back meanwhile. How many of them there are. (Round 379: on
   the whole list: those the last runs drew stand first there). past: also
   when the level has as many as it may (port_vk_level_put) */
static int port_vk_level_known(struct port_vk_shape_record const *record, int past)
{
	uint32_t const hash = port_vk_key_hash(record, sizeof(*record));
	int i, known = 0;
	for (i = 0; i < port_vk_shapes_filed; i++)
	{
		struct port_vk_shape_record open;
		if (port_vk_shapes[i].open != hash)
			continue;
		open = *port_vk_shapes[i].record;
		port_vk_open_shape(&open.shape);
		if (memcmp(&open, record, sizeof(open)))
			continue;
		known++;
		if (port_vk_shapes[i].level || port_vk_pass_there(port_vk_shapes[i].record))
			continue;
		if (!past && port_vk_level_full())
			break;
		port_vk_level_listed(i, 1);
		port_vk_level_knew++;
		port_vk_level_extra += past;
	}
	return known;
}

/* one of the game's own passes when a level has come, the file's or
   port_vk_own_pass's: made with the level's and before them, and made again
   where it was given back since. (One in neither, as the file had filled
   the room, is one of the level's) */
static int port_vk_own_again(struct port_level_pass const *pass, void *unused)
{
	struct port_vk_shape_record record;
	int i;
	(void)unused;
	if (!port_vk_pass_record(pass, &record))
		return 1;
	port_vk_level_known(&record, 0);
	if (port_vk_pass_there(&record))
		return 1;
	i = port_vk_shapes_find(&record);
	if (i < 0)
	{
		if (!port_vk_level_full())
			port_vk_level_append(&record, 1);
	}
	else if (i < port_vk_shapes_listed && !port_vk_shapes[i].level)
	{
		port_vk_own_counts[0] += port_vk_shapes_state(i) >= PORT_VK_SHAPE_GONE && i >= port_vk_shapes_filed;
		port_vk_level_listed(i, 1);
	}
	return 1;
}

/* The different passes of a level's materials, the likeliest first: the
   level is gone through once, and its list made from them. Kept until the
   next one's (some 600, of 250 bytes) */
static struct port_vk_level_told
{
	struct port_vk_shape_record record;
	uint32_t hash;
	int there, drawn;                    /* the host device has it; some level of this run drew it */
	int place;                           /* how many before it are not there */
} *port_vk_level_told;
static int port_vk_level_told_count, port_vk_level_told_room;

static int port_vk_level_pass(struct port_level_pass const *pass, void *unused)
{
	struct port_vk_level_told *told;
	(void)unused;
	if (port_vk_level_told_count == port_vk_level_told_room)
	{
		int const room = port_vk_level_told_room ? 2 * port_vk_level_told_room : 1024;
		void *more = realloc(port_vk_level_told, (size_t)room * sizeof(*port_vk_level_told));
		if (!more)
			return 0;
		port_vk_level_told = more;
		port_vk_level_told_room = room;
	}
	told = &port_vk_level_told[port_vk_level_told_count];
	if (!port_vk_pass_record(pass, &told->record))
		return 1;
	told->hash = port_vk_key_hash(&told->record, sizeof(told->record));
	port_vk_level_told_count++;
	return 1;
}

/* a shape put on the level's list: made with it, and once more where it
   was given back. past: also when the level has as many as it may. 0 with
   no place */
static int port_vk_level_put(struct port_vk_shape_record const *record, int sure, int past)
{
	int const i = port_vk_shapes_find(record);
	if (i >= 0 && port_vk_shapes[i].level)
		return 1;
	if (!past && port_vk_level_full())
		return 0;
	if (i < 0)
	{
		if (!port_vk_level_append(record, sure))
			return 0;
	}
	else
	{
		port_vk_level_listed(i, sure);
		if (i >= port_vk_shapes_filed)
			return 1;                    /* (the game's own passes have places of their own) */
		port_vk_level_knew++;
	}
	port_vk_level_extra += past;
	return 1;
}

/* A level that comes again: what it drew here before goes on its list
   first, whatever drew it (a material, or the game's own code: the menus'
   own passes were made at a draw after every game).

   The menus come after every game, and are the same place each time. Of a
   whole list of the likeliest they draw some thirty, and with each of the
   others the program gives megabytes of its addresses (the host device is
   the processor where the list has a most). So beside what they drew they
   get PORT_VK_LEVEL_BESIDE shapes, those some other level drew before the
   likeliest: with 30 none was missing over 14 returns, with 20 two were.

   Not so the other levels: one of the campaign's is left and gone on with
   at a later place, a shared one is walked through on other ways, and both
   draw others there. Of what later places drew in four levels, nothing
   short of the whole list had as many ready. So those have the whole list
   of the likeliest each time, and on top of it what is past its end and
   was drawn before, here or on another level.

   The levels that were here are known by their passes' hashes together (the
   game may lay another one at the same address) */
#ifndef PORT_VK_LEVEL_BESIDE             /* (a test has fewer passes, and less time) */
#define PORT_VK_LEVEL_BESIDE 30
#define PORT_VK_LEVEL_STAYED 20          /* the seconds the menus were there before their list is a short one */
#endif
#ifndef PORT_VK_LEVELS_SEEN
#define PORT_VK_LEVELS_SEEN 64           /* (a bit each in port_vk_drawn's levels) */
#endif
static struct
{
	uint32_t sum;
	unsigned seconds;                    /* it was there, all times together */
	unsigned long came;                  /* the last time: the how manieth level of this run */
} port_vk_levels_seen[PORT_VK_LEVELS_SEEN];
static int port_vk_levels_seen_count;
static uint64_t port_vk_level_since;     /* the second the level that is there came */

/* the level's place among them, a new one's too. With all taken that of the
   one which came longest ago: a fixed one would be the menus', or the
   level's before, and an evening of many levels goes by way of the menus */
static int port_vk_level_place(uint32_t sum)
{
	int i, k, oldest = 0;
	for (i = 0; i < port_vk_levels_seen_count && port_vk_levels_seen[i].sum != sum; i++)
		if (port_vk_levels_seen[i].came < port_vk_levels_seen[oldest].came)
			oldest = i;
	if (i == port_vk_levels_seen_count)
	{
		if (i < PORT_VK_LEVELS_SEEN)
			port_vk_levels_seen_count++;
		else
			for (i = oldest, k = 0; k < port_vk_drawn_count; k++)
				port_vk_drawn[k].levels &= ~((uint64_t)1 << i);
		port_vk_levels_seen[i].sum = sum;
		port_vk_levels_seen[i].seconds = 0;
	}
	port_vk_levels_seen[i].came = port_vk_level_now.levels;
	return i;
}

/* the new level's list (the backend's lock held) */
static void port_vk_level_list(void)
{
	uint64_t const second = port_vk_nanoseconds() / 1000000000u;
	uint32_t sum = 2166136261u;
	int i, k, place = 0, turn, shorter;
	port_vk_level_told_count = 0;
	port_level_passes(port_vk_level_pass, NULL);
	for (i = 0; i < port_vk_level_told_count; i++)
	{
		struct port_vk_level_told *told = &port_vk_level_told[i];
		sum = (sum ^ told->hash) * 16777619u;
		told->there = port_vk_pass_there(&told->record);
		told->drawn = port_vk_drawn_before(told->hash);
		told->place = place;
		place += !told->there;
		port_vk_level_now.shapes++;
		port_vk_level_now.had += told->there != 0;
	}
	if (place)
		port_vk_level_hurry();
	if (port_vk_level_seen >= 0)
		port_vk_levels_seen[port_vk_level_seen].seconds += (unsigned)(second - port_vk_level_since);
	port_vk_level_seen = port_vk_level_place(sum);
	port_vk_level_since = second;
	shorter = port_vk_level_most < PORT_VK_LEVEL_ROOM && port_level_menus() &&
		port_vk_levels_seen[port_vk_level_seen].seconds >= PORT_VK_LEVEL_STAYED;
	/* what the file knows of the level (not for a short list: what the
	   menus drew comes next), */
	for (i = 0; i < port_vk_level_told_count && port_vk_shapes_filed && !shorter; i++)
		port_vk_level_known(&port_vk_level_told[i].record, port_vk_level_told[i].place >= port_vk_level_most);
	/* what it drew before, */
	for (i = 0; i < port_vk_drawn_count; i++)
		if ((port_vk_drawn[i].levels >> port_vk_level_seen & 1) && !port_vk_pass_there(&port_vk_drawn[i].record))
		{
			for (k = 0; k < port_vk_level_told_count && port_vk_level_told[k].hash != port_vk_drawn[i].open; k++)
			{
			}
			port_vk_level_put(&port_vk_drawn[i].record, 1,
				shorter || k == port_vk_level_told_count || port_vk_level_told[k].place >= port_vk_level_most);
		}
	i = port_vk_shapes_count - port_vk_shapes_listed + port_vk_level_knew - port_vk_level_extra + PORT_VK_LEVEL_BESIDE;
	if (shorter && i < port_vk_level_limit)
		port_vk_level_limit = i;
	/* its passes: those drawn elsewhere, and the rest; */
	for (turn = 1; turn >= 0; turn--)
		for (i = 0; i < port_vk_level_told_count; i++)
		{
			struct port_vk_level_told const *told = &port_vk_level_told[i];
			if (told->drawn != turn || told->there)
				continue;
			/* (one the file has in another form comes last) */
			if (port_vk_shapes_find(&told->record) < 0 && port_vk_level_known(&told->record, 0))
				continue;
			if (!port_vk_level_put(&told->record, 0, !shorter && turn && told->place >= port_vk_level_most))
				port_vk_level_now.over++;
		}
	/* and the open shapes of those the file has in another form. They are
	   likely to be drawn again, and not always in the forms the file has (a
	   bitmap may still be coming from the disk); but where a level has more
	   shapes than places, each would take two of them, and what this
	   computer has never drawn would get none */
	for (i = 0; i < port_vk_level_told_count && port_vk_shapes_filed; i++)
		if (!port_vk_level_told[i].there && port_vk_level_known(&port_vk_level_told[i].record, 0))
			port_vk_level_put(&port_vk_level_told[i].record, 0, 0);
}

void port_vulkan_level(void)
{
	int there, open, i;
	unsigned long long from, end;
	if (port_vk_level_seconds < 0.0)
	{
		char const *v = getenv("HALO2_PORT_LEVEL_SHAPES"), *most = getenv("HALO2_PORT_LEVEL_SHAPES_MOST");
		port_vk_level_seconds = v && *v ? strtod(v, NULL) : PORT_VK_LEVEL_SECONDS;
		if (!(port_vk_level_seconds >= 0.0 && port_vk_level_seconds <= 600.0))
			port_vk_level_seconds = PORT_VK_LEVEL_SECONDS;
		if (most && *most >= '0' && *most <= '9')
			port_vk_level_most = atoi(most);
	}
	/* (without a depth buffer the passes' depth tests are not a draw's:
	   the next clear asks again) */
	if (port_vulkan_state <= 0 || !port_graphics.depth_target)
		return;
	/* (these have a setting of their own) */
	if (!port_vk_own_done)
	{
		pthread_mutex_lock(&port_vulkan_lock);
		if (port_vulkan_state > 0 && port_vk_pixel_draw_ready())
			port_vk_own_begin();
		pthread_mutex_unlock(&port_vulkan_lock);
	}
	if (port_vk_level_seconds == 0.0)
		return;
	there = port_level_arrived();
	if (!there || (there == 1 && port_vk_level_done))
		return;
	/* (this may take some seconds: the blanks of a stop) */
	port_stop_begin();
	pthread_mutex_lock(&port_vulkan_lock);
	if (port_vulkan_state <= 0 || !port_vk_pixel_draw_ready())
	{
		pthread_mutex_unlock(&port_vulkan_lock);
		port_stop_end();
		return;
	}
	from = port_vk_nanoseconds();
	port_slow_count(PORT_SLOW_LEVELS, 1);
	port_vk_level_done = 1;
	if (port_vk_level_most < 0)
		port_vk_level_most = port_vk_processor ? PORT_VK_LEVEL_PROCESSOR : PORT_VK_LEVEL_ROOM;
	if (port_vk_level_most > PORT_VK_LEVEL_ROOM)
		port_vk_level_most = PORT_VK_LEVEL_ROOM;
	port_time_enter(PORT_TIME_PIPELINE);
	port_vk_shapes_level_off(1);
	port_vk_refusals_forget();
	if (port_vk_fixed_state < 0)
		port_vk_fixed_state_read();
	if (!port_vk_level_records)
		port_vk_level_records = malloc((PORT_VK_LEVEL_ROOM + PORT_VK_ASKED_ROOM) * sizeof(*port_vk_level_records));
	pthread_mutex_lock(&port_vk_shapes_lock);
	{
		unsigned long levels = port_vk_level_now.levels, unused = port_vk_level_now.unused;
		memset(&port_vk_level_now, 0, sizeof(port_vk_level_now));
		port_vk_level_now.levels = levels + 1;
		port_vk_level_now.unused = unused;
	}
	pthread_mutex_unlock(&port_vk_shapes_lock);
	port_vk_level_knew = port_vk_level_extra = port_vk_level_threads = 0;
	port_vk_level_limit = port_vk_level_most;
	for (i = 0; i < port_vk_shapes_filed; i++)
	{
		struct port_vk_shape_record open_one = *port_vk_shapes[i].record;
		port_vk_open_shape(&open_one.shape);
		port_vk_shapes[i].open = port_vk_key_hash(&open_one, sizeof(open_one));
	}
	if (port_vk_own_done && port_vk_own_rank >= 0)
		port_own_passes(PORT_OWN_LEVELS, port_vk_own_rank, port_vk_own_again, NULL);
	if (port_vk_level_records)
		port_vk_level_list();
	port_vk_aside_settle();
	port_vk_memory_back();
	port_vk_level_now.walk = (unsigned long)((port_vk_nanoseconds() - from) / 1000u);
	open = port_vk_level_now.told ? port_vk_level_hurry() : 0;
	pthread_mutex_unlock(&port_vulkan_lock);
	/* the wait, the backend's lock free: the window goes on showing the
	   last frame */
	end = from + (unsigned long long)(port_vk_level_seconds * 1e9);
	pthread_mutex_lock(&port_vk_shapes_lock);
	port_vk_shapes_hurry = 1;
	pthread_cond_broadcast(&port_vk_shapes_signal);
	while (open && !port_vk_shapes_end && port_vk_shapes_open(1) && port_vk_nanoseconds() < end)
	{
		/* (round 379: no wait on the signal by the wall clock, which may be
		   set back meanwhile) */
		struct timespec const rest = { 0, 2000000 };
		pthread_mutex_unlock(&port_vk_shapes_lock);
		nanosleep(&rest, NULL);
		/* (some seconds with a slow driver: the window takes its events) */
		port_target_window_answer();
		pthread_mutex_lock(&port_vk_shapes_lock);
	}
	port_vk_shapes_hurry = 0;
	pthread_cond_broadcast(&port_vk_shapes_signal);
	port_vk_level_now.in_time = port_vk_level_now.made;
	port_vk_level_now.waited = (unsigned long)((port_vk_nanoseconds() - from) / 1000u);
	pthread_mutex_unlock(&port_vk_shapes_lock);
	port_time_leave();
	port_stop_end();
}

/* round 349: the backend's recording of a draw: its time (its textures',
   pipelines', memory's and waits' are parts of their own: graphics_time.c) */
int port_vulkan_pixel_draw(struct port_target const *target, struct port_triangle const *triangles, unsigned count,
	DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask, struct port_pixel_state const *pixel)
{
	int done;
	port_time_enter(PORT_TIME_RECORD);
	done = port_vulkan_pixel_draw_timed(target, triangles, NULL, NULL, count, x0, y0, x1, y1, mask, pixel);
	port_time_leave();
	return done;
}

/* round 373: the same draw from its vertices and its triangles' places */
int port_vulkan_pixel_draw_places(struct port_target const *target, struct port_vertex_out const *vertices,
	unsigned const (*places)[3], unsigned count, DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask,
	struct port_pixel_state const *pixel)
{
	int done;
	port_time_enter(PORT_TIME_RECORD);
	done = port_vulkan_pixel_draw_timed(target, NULL, vertices, places, count, x0, y0, x1, y1, mask, pixel);
	port_time_leave();
	return done;
}

static int port_vulkan_pixel_draw_timed(struct port_target const *target, struct port_triangle const *triangles,
	struct port_vertex_out const *vertices, unsigned const (*places)[3], unsigned count,
	DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask, struct port_pixel_state const *pixel)
{
	static uint64_t draws = PORT_VK_DRAWS_FROM;
	struct port_vulkan_image *image = NULL, *depth = NULL;
	/* the image the pass is the size of: the colour image, or in the depth
	   buffer's pass alone the depth buffer's */
	struct port_vulkan_image *drawn = NULL;
	struct port_vulkan_texture *textures[PORT_TEXTURE_STAGES];
	VkSampler samplers[PORT_TEXTURE_STAGES];
	struct port_vulkan_pipeline_key key;
	struct port_shader_key const *shape;
	struct port_shader_key wanted;
	VkPipeline pipeline;
	VkFramebuffer framebuffer;
	int done = 0, reason = PORT_VKP_OTHER, shader, stage;
	VkFlags write = ((mask & 0x00ff0000u) ? 1u : 0) | ((mask & 0x0000ff00u) ? 2u : 0) | ((mask & 0x000000ffu) ? 4u : 0) |
		((mask & 0xff000000u) ? 8u : 0);
	/* round 346: a draw that writes no colour but tests the depth or the
	   stencil (the light passes' casters, whose colour target lies over
	   their depth buffer: render mode 10, shadow_map_states_begin with the colour
	   writes off) is drawn in the depth buffer's pass alone, with no
	   colour image: its colour target is not touched, so it may lie over
	   the depth buffer. What it leaves is its depths and stencils (and the
	   pixels a visibility test counts): those depend on the alpha test
	   alone of the pixel stage (port_pixel_finish), so without the alpha
	   test the shape is the plain one (no program, no texture read), and
	   with it the draw's own; neither blends (nothing to blend with) */
	int depth_only = write == 0 && (pixel->depth || pixel->stencil);
	struct port_pixel_state reduced;
	/* the visibility test the draw counts for (0: none) */
	unsigned long serial = port_visibility_serial();
	DWORD stipple[32];
	pthread_mutex_lock(&port_vulkan_lock);
	draws++;
	port_vk_draw_now = draws;
	if (port_vk_fixed_state < 0)
		port_vk_fixed_state_read();
	memset(textures, 0, sizeof(textures));
	memset(samplers, 0, sizeof(samplers));
	if (port_vulkan_state <= 0 || port_vk_half_viewport(target) > 2048 || !port_vk_pixel_draw_ready() ||
		(serial && !port_vk_queries_ready()))
		goto out;
	if (depth_only)
	{
		port_vk_reduce(pixel, &reduced);
		pixel = &reduced;
	}
	port_vk_key_of(pixel, !depth_only, &wanted);
	wanted.stipple = (DWORD)port_vk_stipple_of(stipple);
	shape = &wanted;
	/* the textures the shape reads (graphics_shader.c declares a sampler
	   for these alone) */
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		DWORD mode = shape->modes[stage];
		int no_border = 0;
		if (!(shape->reads & (1u << stage)) || !port_vk_mode_reads(mode))
			continue;
		/* a depth texture: the shaders compare it under modes 1 and 2
		   alone (round 344); the software path reads it under the rest */
		if (pixel->samplers[stage].format == PORT_SHADOW_FORMAT && !shape->shadow_functions[stage])
		{
			reason = PORT_VKP_TEXTURE;
			goto out;
		}
		textures[stage] = port_vk_texture_of(&pixel->samplers[stage], draws, target->physical);
		if (!textures[stage])
		{
			reason = PORT_VKP_TEXTURE;
			goto out;
		}
		/* the sampler, for the view's format: a texture image's four
		   floats, a render target's own image, and none for the view that
		   reads its alpha as 1 */
		samplers[stage] = port_vk_sampler_of(&pixel->samplers[stage], !textures[stage]->target ?
			VK_FORMAT_R32G32B32A32_SFLOAT : port_format_linear_of(pixel->samplers[stage].format) == 0x1e ? 0 :
			VK_FORMAT_B8G8R8A8_UNORM,
			&no_border);
		if (!samplers[stage])
		{
			reason = no_border ? PORT_VKP_BORDER : PORT_VKP_OTHER;
			goto out;
		}
		wanted.fixed[stage] = port_vk_fixed_of(&pixel->samplers[stage], mode, shape->shadow_functions[stage] != 0,
			port_vk_texture_of_bytes(textures[stage]), textures[stage]->texel_bytes == PORT_VK_FOURS ?
			textures[stage]->divisors : NULL);
		if (port_vk_texture_of_bytes(textures[stage]))
			wanted.signs |= (DWORD)(pixel->samplers[stage].signs & 15) << 4 * stage;
	}
	shader = port_vk_shader_of(&wanted);
	if (shader < 0 || !port_vk_shaders[shader].made)
	{
		reason = PORT_VKP_SHADER;
		goto out;
	}
	if (!depth_only)
	{
		image = port_vk_image_of(target, 1);
		if (!image)
			goto out;
	}
	if (pixel->depth || pixel->stencil)
	{
		/* the depth buffer: as large as the target at least (the software
		   path tests the pixels within it alone), and not its memory but
		   in the depth buffer's pass alone (the colour image not drawn) */
		struct port_target depth_target;
		DWORD depth_end = pixel->depth_physical + pixel->depth_pitch * pixel->depth_height;
		DWORD target_end = target->physical + target->pitch * target->height;
		reason = PORT_VKP_DEPTH;
		if (!port_vk_depth_format || (!depth_only && !port_vk_both_pass) || !pixel->depth_bits ||
			target->width > pixel->depth_width || target->height > pixel->depth_height ||
			(!depth_only && target->physical < depth_end && pixel->depth_physical < target_end))
			goto out;
		/* round 346: with the depth on z from the plane (the shape's depth
		   1, graphics_shader.c), a triangle weighed through 1/w goes to
		   the host device at its corners' w, which cuts away what lies at
		   or behind the eye; the software path draws such a triangle at
		   its corners' window places. The light passes' cut at the depth
		   range leaves none, and no other draw on z had one in the runs
		   (round 345): a draw with one is the software path's */
		if (shape->depth == 1)
		{
			unsigned t;
			/* (round 373: a triangle given by its places has every w above
			   0, port_target_draw_places) */
			for (t = 0; t < count && triangles; t++)
			{
				struct port_triangle const *triangle = &triangles[t];
				if (port_triangle_perspective(triangle) &&
					!(triangle->w[0] > 0.0f && triangle->w[1] > 0.0f && triangle->w[2] > 0.0f))
					goto out;
			}
		}
		memset(&depth_target, 0, sizeof(depth_target));
		depth_target.physical = pixel->depth_physical;
		depth_target.bits = pixel->depth_bits;
		depth_target.width = pixel->depth_width;
		depth_target.height = pixel->depth_height;
		depth_target.pitch = pixel->depth_pitch;
		depth_target.format = PORT_DEPTH_FORMAT;
		depth_target.depth = 1;
		depth = port_vk_image_of(&depth_target, 1);
		if (!depth || (image && (!image->used || image->physical != target->physical)))
			goto out;
		reason = PORT_VKP_OTHER;
	}
	drawn = depth_only ? depth : image;
	if (!drawn || (image && !port_vk_bring_memory(image)) || (depth && !port_vk_bring_memory(depth)))
		goto out;
	/* a render target read as a texture whose image went for the target's
	   or the depth buffer's room: the software path draws it */
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		if (textures[stage] && !textures[stage]->used)
			goto out;
	framebuffer = depth_only ? depth->framebuffer : depth ? port_vk_both_framebuffer(image, depth) : image->framebuffer;
	if (!framebuffer)
		goto out;
	port_vk_states_of(pixel, depth_only ? 2 : depth != NULL, write, &key);
	key.shader = shader;
	pipeline = port_vk_pixel_pipeline(&key);
	if (!pipeline)
	{
		reason = PORT_VKP_SHADER;
		goto out;
	}
	if (!port_vk_begin() || !port_vk_nothing_ready())
		goto out;
	if (x1 > drawn->width)
		x1 = drawn->width;
	if (y1 > drawn->height)
		y1 = drawn->height;
	{
		/* the viewport as large as every device takes (4096 wide), whatever
		   the target's size: the host device cuts a triangle that passes its
		   viewport's edge and makes new corners there, which the software
		   path does not. No triangle reaches that far: the draw's triangles
		   were cut at the guard lines, a pixel inside it, for both paths
		   (graphics_raster.c) */
		DWORD half = PORT_HOST_VIEWPORT_HALF;
		float blend_color[4];
		size_t triangle_bytes = PORT_VULKAN_TRIANGLE_FLOATS * sizeof(float);
		unsigned first = 0;
		/* round 367: the draw's stages for the record's planes, once
		   (above port_vk_record_planes_mode); round 368: and the rest
		   its triangles share */
		struct port_vk_recording recording;
		port_vk_recording_begin(&recording, pixel, shape->depth, port_vk_record_wide_on());
		port_vk_word_color(pixel->blend_color, blend_color);
		while (first < count && x0 < x1 && y0 < y1 && port_vulkan_state > 0)
		{
			/* round 354: the draw's triangles start on a whole triangle's
			   step from the part's start (the corners of the first
			   geometry, 8 floats each, may lie before them), so the vertex
			   shader finds a triangle from its vertex's number alone: the
			   draw's first vertex is three times the first triangle's
			   number */
			size_t at = (port_vk_vertex_used + triangle_bytes - 1) / triangle_bytes * triangle_bytes;
			size_t limit = port_vk_vertex_limit();
			size_t room = at < limit ? (limit - at) / triangle_bytes : 0;
			unsigned some = count - first;
			uint32_t first_vertex = (uint32_t)(3 * (at / triangle_bytes));
			VkRenderPassBeginInfo pass;
			VkViewport view;
			VkRect2D scissor;
			VkDescriptorSet set;
			float *corner;
			int query, keep, merged;
			uint32_t stencil[3];
			if (room == 0 || port_vk_uniform_used >= PORT_VULKAN_UNIFORM_SLOTS ||
				(serial && port_vk_queries_full()))
			{
				/* the queries are used up: the host device finishes what
				   it has; the corners' buffer's part or the uniform slots'
				   is: the other part (round 351, port_vk_ring_turn) */
				if (!((serial && port_vk_queries_full()) ? port_vk_flush(PORT_DRAIN_QUERIES) : port_vk_ring_turn()) ||
					!port_vk_begin())
					break;
				continue;
			}
			if (some > room)
				some = (unsigned)room;
			if (image)
				port_vk_layout(image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
			if (depth)
				port_vk_layout(depth, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);
			/* the render targets read as textures, for the fragment shaders
			   (a copy of one since may have moved it) */
			for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
				if (textures[stage] && textures[stage]->target)
					port_vk_layout(textures[stage]->target, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
			memset(&pass, 0, sizeof(pass));
			pass.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
			pass.renderPass = depth_only ? port_vk_depth_pass : depth ? port_vk_both_pass : port_vk_render_pass;
			pass.framebuffer = framebuffer;
			pass.renderArea.extent.width = drawn->width;
			pass.renderArea.extent.height = drawn->height;
			scissor.offset.x = (int32_t)x0;
			scissor.offset.y = (int32_t)y0;
			scissor.extent.width = x1 - x0;
			scissor.extent.height = y1 - y0;
			stencil[0] = pixel->stencil_mask;
			stencil[1] = pixel->stencil_write_mask;
			stencil[2] = pixel->stencil_reference;
			/* round 371: the draw's constants, and whether it goes into the
			   command held back (the layouts above first: a change of one
			   closes the pass and gives that command) */
			port_vk_uniforms_now ^= 1;
			port_vk_pixel_uniforms(pixel, textures, port_vk_uniforms[port_vk_uniforms_now]);
			if (wanted.stipple)
				memcpy(port_vk_uniforms[port_vk_uniforms_now] + 4 * 54, stipple, sizeof(stipple));
			merged = !serial && port_vk_held_takes(pipeline, &scissor, blend_color, stencil, &pass, textures, samplers,
				first_vertex);
			if (!merged && !port_vk_pixel_set(textures, samplers, image ? image->view : VK_NULL_HANDLE,
				image && depth ? depth->depth_view : VK_NULL_HANDLE, &set))
			{
				/* (the held command's constants stay the ones to compare) */
				port_vk_uniforms_now ^= 1;
				break;
			}
			port_vk_vertex_used = at;
			corner = port_vk_vertex_floats + (PORT_VK_PART * PORT_VULKAN_VERTEX_BYTES + port_vk_vertex_used) / sizeof(float);
			/* round 368: the corners and the record of each triangle (above
			   struct port_vk_recording) */
			if (triangles)
				port_vk_record_triangles(&recording, triangles + first, some, corner, port_vk_vertex_used / sizeof(float));
			else
				port_vk_record_places(&recording, vertices, places + first, some, corner, port_vk_vertex_used / sizeof(float));
			port_vk_vertex_used += (size_t)some * triangle_bytes;
			if (merged)
			{
				port_vk_held.count += some * 3;
				port_vk_merge_counts[1]++;
				port_vk_merge_counts[2] += some;
				port_vk_state_counts[1] += 7;   /* its state commands, all recorded already */
				first += some;
				continue;
			}
			query = port_vk_query_reserve(serial);
			port_vk_draw_pass(&pass);
			port_vk_held_give();
			/* round 365: only what the command buffer does not hold
			   already (above port_vk_state_kept) */
			keep = port_vk_state_kept_asked();
			if (!keep || !port_vk_kept_state.pipeline_set || port_vk_kept_state.pipeline != pipeline)
			{
				vkCmdBindPipeline(port_vk_commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
				port_vk_kept_state.pipeline = pipeline;
				port_vk_kept_state.pipeline_set = 1;
				port_vk_kept_state.blend_set = 0;
				port_vk_state_counts[0]++;
			}
			else
				port_vk_state_counts[1]++;
			view.x = -(float)half;
			view.y = -(float)half;
			view.width = 2.0f * (float)half;
			view.height = 2.0f * (float)half;
			view.minDepth = 0.0f;
			view.maxDepth = 1.0f;
			/* the viewport is the same at every draw here (the whole of the
			   host's), so the scissor alone tells */
			if (!keep || !port_vk_kept_state.view_set ||
				memcmp(&port_vk_kept_state.scissor, &scissor, sizeof(scissor)) != 0)
			{
				vkCmdSetViewport(port_vk_commands, 0, 1, &view);
				vkCmdSetScissor(port_vk_commands, 0, 1, &scissor);
				port_vk_kept_state.scissor = scissor;
				port_vk_kept_state.view_set = 1;
				port_vk_state_counts[0] += 2;
			}
			else
				port_vk_state_counts[1] += 2;
			if (!keep || !port_vk_kept_state.blend_set ||
				memcmp(port_vk_kept_state.blend, blend_color, sizeof(port_vk_kept_state.blend)) != 0 ||
				memcmp(port_vk_kept_state.stencil, stencil, sizeof(stencil)) != 0)
			{
				vkCmdSetBlendConstants(port_vk_commands, blend_color);
				vkCmdSetStencilCompareMask(port_vk_commands, VK_STENCIL_FACE_FRONT_AND_BACK, stencil[0]);
				vkCmdSetStencilWriteMask(port_vk_commands, VK_STENCIL_FACE_FRONT_AND_BACK, stencil[1]);
				vkCmdSetStencilReference(port_vk_commands, VK_STENCIL_FACE_FRONT_AND_BACK, stencil[2]);
				memcpy(port_vk_kept_state.blend, blend_color, sizeof(port_vk_kept_state.blend));
				memcpy(port_vk_kept_state.stencil, stencil, sizeof(stencil));
				port_vk_kept_state.blend_set = 1;
				port_vk_state_counts[0] += 4;
			}
			else
				port_vk_state_counts[1] += 4;
			vkCmdBindDescriptorSets(port_vk_commands, VK_PIPELINE_BIND_POINT_GRAPHICS, port_vk_pixel_layout, 0, 1, &set,
				0, NULL);
			if (query >= 0)
				vkCmdBeginQuery(port_vk_commands, port_vk_query_pool, (uint32_t)query,
					port_vk_query_precise ? VK_QUERY_CONTROL_PRECISE_BIT : 0);
			/* round 371: the draw command held back for the draws like it
			   that may follow; one with a query, or with the merging off,
			   goes at once */
			port_vk_held.first = first_vertex;
			port_vk_held.count = some * 3;
			for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			{
				port_vk_held.views[stage] = textures[stage] ? textures[stage]->view : VK_NULL_HANDLE;
				port_vk_held.samplers[stage] = samplers[stage];
			}
			if (query >= 0 || !port_vk_merge_on())
				port_vk_held_give();
			if (query >= 0)
				vkCmdEndQuery(port_vk_commands, port_vk_query_pool, (uint32_t)query);
			first += some;
		}
		/* round 367: the draw's counts of the record's planes; round 368:
		   and of its forms, and its triangles past level 0 */
		port_vk_recording_end(&recording);
		port_vk_pipeline_used(port_vk_pipeline_last);
		if (!drawn->shadow)
			port_pixel_counts.past_level0 += recording.past_level0;
		if (port_vulkan_state > 0 && (first >= count || x0 >= x1 || y0 >= y1))
		{
			if (!drawn->shadow)
			{
				if (image)
					image->image_newer = 1;
				if (depth)
					depth->image_newer = 1;
			}
			done = drawn->shadow ? 2 : 1;
			port_vk_pixel_count[PORT_VKP_DRAWN]++;
			if (wanted.stipple)
				port_vk_stipple_draws++;
			if (depth_only)
				port_vk_pixel_count[PORT_VKP_DEPTH_ONLY]++;
		}
	}
out:
	if (!done && port_vulkan_state > 0)
		port_vk_pixel_count[reason]++;
	pthread_mutex_unlock(&port_vulkan_lock);
	return done;
}

/* the kept copy of a target's rows x0 to x1, y0 to y1 from its memory */
static void port_vk_shadow_rows(struct port_vulkan_image *image, DWORD x0, DWORD y0, DWORD x1, DWORD y1)
{
	unsigned char const *memory = port_video_pointer(image->physical);
	DWORD row, column;
	if (x1 > image->width)
		x1 = image->width;
	if (y1 > image->height)
		y1 = image->height;
	for (row = y0; row < y1 && x0 < x1; row++)
	{
		size_t at = (size_t)row * image->pitch + (size_t)x0 * 4;
		/* round 348: a swizzled target's pixels from their swizzled places */
		if (image->swizzled)
			for (column = x0; column < x1; column++)
				((DWORD *)(image->shadow + (size_t)row * image->pitch))[column] =
					((DWORD const *)memory)[port_swizzle(column, row, image->width, image->height)];
		else
			memcpy(image->shadow + at, memory + at, (size_t)(x1 - x0) * 4);
	}
}

void port_vulkan_software_drew(struct port_target const *target, DWORD x0, DWORD y0, DWORD x1, DWORD y1,
	struct port_pixel_state const *pixel)
{
	struct port_vulkan_image *image;
	pthread_mutex_lock(&port_vulkan_lock);
	if (port_vulkan_state > 0)
	{
		image = port_vk_image_of(target, 0);
		if (image && image->shadow)
			port_vk_shadow_rows(image, x0, y0, x1, y1);
		if (pixel && (pixel->depth || pixel->stencil) && pixel->depth_bits)
		{
			struct port_target depth_target;
			memset(&depth_target, 0, sizeof(depth_target));
			depth_target.physical = pixel->depth_physical;
			depth_target.bits = pixel->depth_bits;
			depth_target.width = pixel->depth_width;
			depth_target.height = pixel->depth_height;
			depth_target.pitch = pixel->depth_pitch;
			depth_target.format = PORT_DEPTH_FORMAT;
			depth_target.depth = 1;
			image = port_vk_image_of(&depth_target, 0);
			if (image && image->shadow)
				port_vk_shadow_rows(image, x0, y0, x1, y1);
		}
	}
	pthread_mutex_unlock(&port_vulkan_lock);
}

void port_vulkan_pixel_counts(unsigned long counts[PORT_VULKAN_PIXEL_COUNTS])
{
	memcpy(counts, port_vk_pixel_count, sizeof(port_vk_pixel_count));
}

char const *port_vulkan_depth_format_name(void)
{
	if (port_vulkan_state <= 0 || !port_vk_depth_format)
		return "none (the depth buffer stays in the device's memory)";
	return port_vk_depth_float ? "32-bit float depth and 8-bit stencil" : "24-bit depth and 8-bit stencil";
}

void port_vulkan_memory_access(DWORD physical, int why)
{
	struct port_vulkan_image *image;
	pthread_mutex_lock(&port_vulkan_lock);
	image = port_vulkan_state > 0 ? port_vk_image_at(physical) : NULL;
	/* with the check the memory is never behind the image, and what the
	   game writes is found by comparing (port_vk_upload_changes) */
	if (image && !image->shadow)
	{
		if (image->image_newer)
		{
			port_vk_copy_back(image, why);
			image->image_newer = 0;
		}
		image->memory_newer = 1;
	}
	/* round 351: what is carried there comes to the memory too: within
	   the image's memory, or, with no image, within the 4 MB from the
	   address on (the largest surface the game makes is smaller) */
	if (port_vulkan_state > 0 && port_vk_carried.count)
		port_vk_carry_access(image ? image->physical : physical,
			image ? image->pitch * image->height : PORT_VULKAN_CARRY_REACH);
	pthread_mutex_unlock(&port_vulkan_lock);
}

/* round 374: the same for memory of a known size (graphics.h): every image over any of it, and
   what is carried there */
void port_vulkan_memory_range(DWORD physical, DWORD bytes, int why, int written)
{
	pthread_mutex_lock(&port_vulkan_lock);
	if (port_vulkan_state > 0)
	{
		port_vk_images_to_memory(physical, bytes, why, written, NULL);
		port_vk_carry_access(physical, bytes);
	}
	pthread_mutex_unlock(&port_vulkan_lock);
}

/* round 353: a clear of some channels (mask: the colour word's bytes it
   writes) is about to be done in the memory: counted by kind when the
   image's pixels must come to the memory for it (port_vk_back_kinds) */
void port_vulkan_clear_kind(DWORD physical, DWORD mask)
{
	struct port_vulkan_image *image;
	pthread_mutex_lock(&port_vulkan_lock);
	image = port_vulkan_state > 0 ? port_vk_image_at(physical) : NULL;
	if (image && !image->shadow && image->image_newer)
		port_vk_back_kind_count(PORT_DOWNLOAD_CLEAR, image, NULL, mask);
	pthread_mutex_unlock(&port_vulkan_lock);
}

/* round 353: the kinds as the notes' text: one entry for each kind, "; "
   between them */
void port_vulkan_back_kinds_text(char *text, size_t room)
{
	size_t used = 0;
	int i, n;
	if (!room)
		return;
	text[0] = 0;
	pthread_mutex_lock(&port_vulkan_lock);
	for (i = 0; i < PORT_VK_BACK_KINDS && port_vk_back_kinds[i].count; i++)
	{
		struct port_vk_back_kind const *k = &port_vk_back_kinds[i];
		if (k->what == PORT_DOWNLOAD_RETIRED)
			n = snprintf(text + used, room - used, "%s%lu: a %lu x %lu %s image (pitch %lu%s), newer than the memory, "
				"parked or retired for a %lu x %lu %s target (pitch %lu%s) at +0x%lx",
				used ? "; " : "", k->count, (unsigned long)k->target_width, (unsigned long)k->target_height,
				k->target_depth ? "depth" : "colour", (unsigned long)k->target_pitch,
				k->target_swizzled ? ", swizzled" : "", (unsigned long)k->width, (unsigned long)k->height,
				k->other_depth ? "depth" : "colour", (unsigned long)k->pitch, k->other_swizzled ? ", swizzled" : "",
				(unsigned long)k->offset);
		else if (k->what == PORT_DOWNLOAD_CLEAR)
			n = snprintf(text + used, room - used, "%s%lu: a clear of the bytes %08lx of a %lu x %lu target (pitch %lu%s)",
				used ? "; " : "", k->count, (unsigned long)k->format, (unsigned long)k->target_width,
				(unsigned long)k->target_height, (unsigned long)k->target_pitch, k->target_swizzled ? ", swizzled" : "");
		else
			n = snprintf(text + used, room - used, "%s%lu: a texture read of a %lu x %lu %s target (pitch %lu%s) at "
				"+0x%lx, format 0x%02lx, %lu x %lu, pitch %lu, %s%s%s%s%s, %lu level%s",
				used ? "; " : "", k->count, (unsigned long)k->target_width, (unsigned long)k->target_height,
				k->target_depth ? "depth" : "colour", (unsigned long)k->target_pitch,
				k->target_swizzled ? ", swizzled" : "", (unsigned long)k->offset, (unsigned long)k->format,
				(unsigned long)k->width, (unsigned long)k->height, (unsigned long)k->pitch,
				k->swizzled ? "swizzled" : "in rows", k->linear ? ", linear coordinates" : "", k->cube ? ", cube" : "",
				k->volume ? ", volume" : "", k->palette ? ", palette" : "", (unsigned long)k->levels,
				k->levels == 1 ? "" : "s");
		if (n < 0 || (size_t)n >= room - used)
			break;
		used += (size_t)n;
	}
	if (port_vk_back_kinds_other && used < room)
		snprintf(text + used, room - used, "%s%lu of other kinds", used ? "; " : "", port_vk_back_kinds_other);
	pthread_mutex_unlock(&port_vulkan_lock);
	if (!text[0])
		snprintf(text, room, "none");
}

unsigned long port_vulkan_clear_some_done(void)
{
	unsigned long n;
	pthread_mutex_lock(&port_vulkan_lock);
	n = port_vk_clear_some_count;
	pthread_mutex_unlock(&port_vulkan_lock);
	return n;
}

int port_vulkan_settle(struct port_target const *target)
{
	struct port_vulkan_image *image;
	int settled = 0;
	pthread_mutex_lock(&port_vulkan_lock);
	image = port_vulkan_state > 0 ? port_vk_image_of(target, 0) : NULL;
	if (image)
	{
		/* round 350: without the check nothing reads the image here, so
		   the frame's commands go to the host device without a wait (a
		   frame file or the window reads it through port_vulkan_sync,
		   which waits) */
		settled = port_vk_bring_memory(image) && (image->shadow ? port_vk_flush(PORT_DRAIN_PRESENT) : port_vk_submit());
		if (settled && image->shadow)
		{
			/* round 349: the check's time (graphics_time.c) */
			port_time_enter(PORT_TIME_CHECK);
			port_vk_check_frame(image);
			port_time_leave();
		}
	}
	pthread_mutex_unlock(&port_vulkan_lock);
	return settled;
}

/* ---- the window's frame without a wait (round 350) ----

   With the window on (port/window), the presented frame's image is copied
   into a buffer of host memory by the present's own commands, and the
   frame goes to the window once the host device has finished it. At a
   present the window gets the frame before, if it has not had it yet
   (its submission waited for if need be), and otherwise this present's
   own frame if that one was waited for at its present (with the check,
   a copy back the present asked for, or HALO2_PORT_VULKAN_PRESENT_WAIT);
   a frame just given without a wait is never waited for. So the window
   is a frame behind while presents go without a wait, at once while they
   wait, and every presented frame reaches it in order. Each copy keeps
   the number of the submission that carries it (port_vk_submitted), so it
   is known finished once port_vk_finished reaches it, whichever command
   buffer it went in. Before round 350 the window's frame was read back at
   its present with a wait, as the frame file still is. */
#define PORT_VULKAN_WINDOW_COPIES 3
struct port_vk_window_copy
{
	VkBuffer buffer;
	VkDeviceMemory memory;
	unsigned char *bytes;
	VkDeviceSize size;
	int filled;              /* a frame copied here, not handed on yet */
	uint64_t number;         /* the submission that carries the copy */
	unsigned long frame;     /* the frame's number */
	DWORD width, height, format;
};
static struct port_vk_window_copy port_vk_window_copies[PORT_VULKAN_WINDOW_COPIES];

/* waits for the submission numbered NUMBER (and everything before it) if
   it is not known finished; 1 when finished */
static int port_vk_wait_number(uint64_t number)
{
	int k, wait = -1;
	if (number <= port_vk_finished)
		return 1;
	/* the buffer given with its fence soonest at or after that submission */
	for (k = 0; k < PORT_VULKAN_SUBMITS; k++)
		if (port_vk_pending[k] && port_vk_numbers[k] >= number &&
			(wait < 0 || port_vk_numbers[k] < port_vk_numbers[wait]))
			wait = k;
	if (wait < 0)
		return 0;   /* not given yet (still being recorded) */
	port_slow_waits_for("something in an earlier picture");
	port_time_enter(PORT_TIME_WAIT);
	{
		VkResult waited = port_vk_wait_fence(wait);
		port_time_leave();
		if (waited != VK_SUCCESS)
			return port_vk_broke(waited, "the host device did not finish a frame's commands");
	}
	port_vk_pending[wait] = 0;
	if (port_vk_finished < port_vk_numbers[wait])
		port_vk_finished = port_vk_numbers[wait];
	port_vk_fence_waits++;
	return 1;
}

/* round 371: whether a copy not handed on yet is finished: taking it
   (port_vulkan_window_frame) then waits for nothing */
int port_vulkan_window_ready(void)
{
	int k, ready = 0;
	pthread_mutex_lock(&port_vulkan_lock);
	if (port_vulkan_state > 0)
	{
		for (k = 0; k < PORT_VULKAN_WINDOW_COPIES; k++)
			ready |= port_vk_window_copies[k].filled;
		if (ready)
		{
			port_vk_finished_look();
			for (k = 0; k < PORT_VULKAN_WINDOW_COPIES; k++)
				if (port_vk_window_copies[k].filled && port_vk_window_copies[k].number > port_vk_finished)
					ready = 0;
		}
	}
	pthread_mutex_unlock(&port_vulkan_lock);
	return ready;
}

/* the copy of a colour image into a free window buffer (made, or made
   larger, when first needed), recorded into the current command buffer;
   1 when recorded */
static int port_vk_window_record(struct port_vulkan_image *image, struct port_target const *target, unsigned long frame)
{
	struct port_vk_window_copy *copy = NULL;
	VkDeviceSize size = (VkDeviceSize)image->width * image->height * 4;
	VkBufferImageCopy region;
	int k;
	if (image->depth || image->swizzled)
		return 0;
	/* a buffer the window has had its frame from, or never used (a copy
	   handed on or passed over was finished, so nothing still writes it);
	   with none, the oldest frame not handed on is let go, once finished */
	for (k = 0; k < PORT_VULKAN_WINDOW_COPIES && !copy; k++)
		if (!port_vk_window_copies[k].filled)
			copy = &port_vk_window_copies[k];
	if (!copy)
		for (k = 0; k < PORT_VULKAN_WINDOW_COPIES; k++)
			if (!copy || port_vk_window_copies[k].frame < copy->frame)
				copy = &port_vk_window_copies[k];
	if (copy->filled && !port_vk_wait_number(copy->number) && !port_vk_flush(PORT_DRAIN_BUFFER))
		return 0;
	copy->filled = 0;
	if (copy->size < size)
	{
		if (copy->buffer)
		{
			/* the old buffer may still be read by commands given: they
			   are waited for first, as for every resource let go */
			if (!port_vk_flush(PORT_DRAIN_BUFFER))
				return 0;
			vkDestroyBuffer(port_vk_device, copy->buffer, NULL);
			vkFreeMemory(port_vk_device, copy->memory, NULL);
			memset(copy, 0, sizeof(*copy));
		}
		/* round 363 (lane 8's request of its round 341): the processor reads
		   each of these once a frame, and host-visible memory without the
		   cached kind is usually slow to read on a real graphics card, so
		   host-visible, coherent and cached memory is asked for first */
		if (!port_vk_host_buffer_of(size, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
				VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT |
				VK_MEMORY_PROPERTY_HOST_CACHED_BIT,
				&copy->buffer, &copy->memory, &copy->bytes))
		{
			port_graphics_note("graphics: no buffer for the window's frames: the window's frame is read back with a "
				"wait");
			memset(copy, 0, sizeof(*copy));
			return 0;
		}
		copy->size = size;
	}
	if (!port_vk_begin())
		return 0;
	port_vk_layout(image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
	port_vk_copy_region(image, &region);
	region.bufferRowLength = image->width;
	port_time_count(PORT_COUNT_COPIES);
	port_vk_close_pass();
	vkCmdCopyImageToBuffer(port_vk_commands, image->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, copy->buffer, 1,
		&region);
	copy->filled = 1;
	copy->number = port_vk_submitted + 1;   /* the submission the current commands go in */
	copy->frame = frame;
	copy->width = image->width;
	copy->height = image->height;
	copy->format = target->format;
	return 1;
}

int port_vulkan_present(struct port_target const *target, int window, unsigned long frame, int *copied)
{
	struct port_vulkan_image *image;
	int settled = 0;
	*copied = 0;
	pthread_mutex_lock(&port_vulkan_lock);
	image = port_vulkan_state > 0 ? port_vk_image_of(target, 0) : NULL;
	if (image)
	{
		settled = port_vk_bring_memory(image);
		if (settled && window)
			*copied = port_vk_window_record(image, target, frame);
		/* without the check nothing reads the image here, so the frame's
		   commands go to the host device without a wait (a frame file
		   reads it through port_vulkan_sync, which waits) */
		settled = settled && (image->shadow ? port_vk_flush(PORT_DRAIN_PRESENT) : port_vk_submit());
		if (settled && image->shadow)
		{
			port_time_enter(PORT_TIME_CHECK);
			port_vk_check_frame(image);
			port_time_leave();
		}
		if (settled)
			port_vk_pipelines_give_back();
	}
	pthread_mutex_unlock(&port_vulkan_lock);
	return settled;
}

/* round 375: the present of a frame left out: what the frame drew all the
   same (graphics_target.c's port_target_passed) goes to the host device
   now, without a wait, and the host device works on it while the game goes
   on. Until round 375 it was kept until a frame was drawn or a ring was
   used up: with one frame drawn every ten seconds, the work of hundreds
   of frames was then waited for at once. 1 when there was something to
   give */
static unsigned long port_vk_given_left_out;

int port_vulkan_give(void)
{
	int given = 0;
	pthread_mutex_lock(&port_vulkan_lock);
	if (port_vulkan_state > 0 && port_vk_recording)
		given = port_vk_submit();
	port_vk_given_left_out += given;
	pthread_mutex_unlock(&port_vulkan_lock);
	return given;
}

unsigned long port_vulkan_given_left_out(void)
{
	return port_vk_given_left_out;
}

int port_vulkan_window_frame(unsigned long now, unsigned long after, unsigned char const **pixels, DWORD *width,
	DWORD *height, DWORD *format, unsigned long *frame)
{
	struct port_vk_window_copy *before = NULL, *own = NULL, *best = NULL;
	int k;
	pthread_mutex_lock(&port_vulkan_lock);
	if (port_vulkan_state > 0)
	{
		/* the newest frame before this present's that the window has not
		   had, and this present's own */
		for (k = 0; k < PORT_VULKAN_WINDOW_COPIES; k++)
		{
			struct port_vk_window_copy *copy = &port_vk_window_copies[k];
			if (copy->filled && copy->frame <= after && copy->number <= port_vk_finished)
				copy->filled = 0;   /* overtaken by a frame read back for the window, and finished */
			if (!copy->filled || copy->frame <= after)
				continue;
			if (copy->frame < now)
			{
				if (!before || copy->frame > before->frame)
					before = copy;
			}
			else if (copy->frame == now)
				own = copy;
		}
		if (before)
		{
			/* given at least a present ago: waited for if need be */
			if (port_vk_wait_number(before->number))
				best = before;
		}
		else if (own && own->number <= port_vk_finished)
			best = own;   /* waited for at its own present */
		/* else this present's frame is still on the host device: never
		   waited for here; it goes at the next present */
		if (best)
		{
			*pixels = best->bytes;
			*width = best->width;
			*height = best->height;
			*format = best->format;
			*frame = best->frame;
			/* it and any older frame are let go (an older one is finished,
			   being given before it) */
			for (k = 0; k < PORT_VULKAN_WINDOW_COPIES; k++)
				if (port_vk_window_copies[k].filled && port_vk_window_copies[k].frame <= best->frame)
					port_vk_window_copies[k].filled = 0;
			port_vk_window_frames++;
		}
	}
	pthread_mutex_unlock(&port_vulkan_lock);
	return best != NULL;
}

int port_vulkan_sync(struct port_target const *target)
{
	struct port_vulkan_image *image;
	int synced = 0;
	pthread_mutex_lock(&port_vulkan_lock);
	image = port_vulkan_state > 0 ? port_vk_image_of(target, 0) : NULL;
	if (image)
		synced = port_vk_bring_memory(image) && port_vk_flush(PORT_DRAIN_SYNC);
	pthread_mutex_unlock(&port_vulkan_lock);
	return synced;
}

int port_vulkan_read(struct port_target const *target, unsigned char *pixels)
{
	struct port_vulkan_image *image;
	int read = 0;
	pthread_mutex_lock(&port_vulkan_lock);
	image = port_vulkan_state > 0 ? port_vk_image_of(target, 0) : NULL;
	if (image)
		read = port_vk_download(image, pixels, (size_t)image->width * 4);
	pthread_mutex_unlock(&port_vulkan_lock);
	return read;
}

/* round 348: with the check, each image of a swizzled target against the
   memory (unswizzled), at a presented frame: what the game wrote goes to
   the image first, as for the frame's own image; counted (graphics.h),
   and the first few differences noted */
void port_vulkan_check_swizzled(void)
{
	int i;
	pthread_mutex_lock(&port_vulkan_lock);
	for (i = 0; i < PORT_VULKAN_IMAGES && port_vulkan_state > 0; i++)
	{
		struct port_vulkan_image *image = &port_vulkan_images[i];
		unsigned char const *memory;
		unsigned long pixels = 0, first = 0;
		size_t at, count;
		int most = 0;
		if (!image->used || image->parked || !image->swizzled || !image->shadow || !port_vk_bring_memory(image) ||
			!port_vk_to_staging(image))
			continue;
		memory = port_vk_memory_rows(image);
		if (!memory)
			continue;
		count = (size_t)image->width * image->height;
		for (at = 0; at < count; at++)
		{
			DWORD drawn = ((DWORD const *)image->staging_bytes)[at], kept = ((DWORD const *)memory)[at];
			int shift;
			if (drawn == kept)
				continue;
			if (!pixels++)
				first = (unsigned long)at;
			for (shift = 0; shift < 32; shift += 8)
			{
				int a = (int)((drawn >> shift) & 0xff), b = (int)((kept >> shift) & 0xff);
				if (a - b > most)
					most = a - b;
				if (b - a > most)
					most = b - a;
			}
		}
		port_target_counts.swizzled_checked++;
		if (pixels && most <= 1)
			port_target_counts.swizzled_near++;
		else if (pixels && port_target_counts.swizzled_different++ < 8)
			fprintf(stderr, "graphics: check: frame %lu: the image of a swizzled %lu x %lu target differs from the "
				"device's memory in %lu pixels, first at %lu, %lu, %d steps apart in a byte at most\n",
				port_graphics.swaps + 1, (unsigned long)image->width, (unsigned long)image->height, pixels,
				first % image->width, first / image->width, most);
	}
	pthread_mutex_unlock(&port_vulkan_lock);
}

void port_vulkan_forget(DWORD physical)
{
	struct port_vulkan_image *image;
	int i;
	pthread_mutex_lock(&port_vulkan_lock);
	if (port_vulkan_state > 0)
	{
		while ((image = port_vk_image_at(physical)) != NULL)
		{
			port_vk_ranges_remove(&port_vk_carried, image->physical, image->physical + image->pitch * image->height);
			port_vk_image_destroy(image);
		}
		/* round 351: and the parked images over that address, with what
		   was carried for their memory */
		for (i = 0; i < PORT_VULKAN_IMAGES; i++)
		{
			image = &port_vulkan_images[i];
			if (image->used && image->parked && physical >= image->physical &&
				physical - image->physical < image->pitch * image->height)
			{
				port_vk_ranges_remove(&port_vk_carried, image->physical, image->physical + image->pitch * image->height);
				port_vk_image_destroy(image);
			}
		}
	}
	pthread_mutex_unlock(&port_vulkan_lock);
}

/* ---- memory the game hands on ---- */

/* The game says when part of its physical memory gets a new user: right
   after it hands the memory on it calls the platform's page-protection
   call (port/runtime/host_memory.h lists the callers): the texture
   cache's lend of a block (texture_cache_borrow_memory, texture_cache_bitmaps.cpp:
   PAGE_READWRITE) and its taking back (texture_cache_take_back_block: PAGE_READWRITE |
   PAGE_WRITECOMBINE), a render surface made in memory the cache lent
   (render_target_create_temporary, render_targets.cpp) or above it (render_target_create_permanent), a
   block of a map's physical memory (physical_memory_malloc_low,
   map_tags_and_load_progress.cpp), the game state's memory (game_state_lifecycle.cpp,
   game_state_module_callbacks.cpp) and the movie player's (movie_player.cpp: its
   whole block PAGE_READONLY when a movie starts). Every image over any of
   that memory goes, its pixels not copied back: the memory's new user
   writes it next, and an image written back later would overwrite that.
   Stop 13 (port/link/README.md) was such a write: render surface 18
   (render_target_create_temporary(18, 640, 480)) is memory the cache lends; the cache took
   it back at a map switch, its image stayed, and in the next level's
   first frames the image (mostly zero bytes) was written back over the
   new level's tag block when a texture inside that memory was read
   (port_vk_texture_of). Every protection the game passes counts the same:
   each of its calls follows a handing on, and pages made read-only (the
   movie player's) would fault under a write back. A texture the backend
   uploaded from that memory stays: it is hashed again at each read and
   follows the memory. */
unsigned port_vulkan_handed_on(DWORD physical, DWORD length)
{
	uint64_t end = (uint64_t)physical + length;
	unsigned dropped = 0;
	int i;
	pthread_mutex_lock(&port_vulkan_lock);
	for (i = 0; port_vulkan_state > 0 && length && i < PORT_VULKAN_IMAGES; i++)
	{
		struct port_vulkan_image *image = &port_vulkan_images[i];
		if (image->used && image->physical < end &&
			physical < (uint64_t)image->physical + (uint64_t)image->pitch * image->height)
		{
			/* round 351: a parked image holds nothing: it goes uncounted */
			if (image->parked)
			{
				port_vk_image_destroy(image);
				continue;
			}
			if (image->image_newer)
				port_target_counts.images_dropped_newer++;
			port_vk_image_destroy(image);
			dropped++;
		}
	}
	/* round 351: what was carried for that memory is dropped with it, not
	   written there (ranges outside it go to their memory first when the
	   table has no room for a range cut in two) */
	if (port_vulkan_state > 0 && length && port_vk_carried.count)
	{
		DWORD stop = end > 0xffffffffu ? 0xffffffffu : (DWORD)end;
		if (port_vk_carried.count >= PORT_VULKAN_RANGES - 1)
			port_vk_carry_settle(physical, stop, 1);
		port_vk_ranges_remove(&port_vk_carried, physical, stop);
	}
	port_target_counts.memory_handed_on++;
	port_target_counts.images_dropped += dropped;
	pthread_mutex_unlock(&port_vulkan_lock);
	return dropped;
}

/* the runtime's call (host_memory.h): after each change of protection it
   made, with the game's address (physical | 0x80000000, the range rounded
   out to whole pages) and the game's protection word, on the game's thread
   that asked, with no runtime lock held */
static void PORT_HOST_CALL port_vk_memory_handed_on(void *address, size_t length, unsigned long protection)
{
	(void)protection;
	/* lane 2's round 250: the memory's new user writes it next: the
	   queued software draws and clears that read or write it are drawn
	   first (one may write a surface made in that memory, or read a
	   texture in it); whole pages, as the game's call counts them, by
	   the address the device itself keeps for that memory (either view
	   of the console's memory comes here) */
	{
		DWORD physical = port_video_physical(address);
		port_raster_wait_memory(port_video_pointer(physical & ~0xfffu),
			(((size_t)physical & 0xfff) + length + 0xfff) & ~(size_t)0xfff);
	}
	if (length > 0xffffffffu)
		length = 0xffffffffu;
	port_vulkan_handed_on(port_video_physical(address), (DWORD)length);
}

unsigned long port_vulkan_images_dropped(void)
{
	return port_target_counts.images_dropped;
}

void port_vulkan_submit_counts(unsigned long counts[3])
{
	pthread_mutex_lock(&port_vulkan_lock);
	counts[0] = port_vk_submits_unwaited;
	counts[1] = port_vk_fence_waits;
	counts[2] = port_vk_window_frames;
	pthread_mutex_unlock(&port_vulkan_lock);
}

void port_vulkan_forget_all(void)
{
	int i;
	pthread_mutex_lock(&port_vulkan_lock);
	if (port_vulkan_state > 0)
		for (i = 0; i < PORT_VULKAN_IMAGES; i++)
			port_vk_image_destroy(&port_vulkan_images[i]);
	port_vk_carried.count = 0;
	pthread_mutex_unlock(&port_vulkan_lock);
}

void port_vulkan_texture_compare_counts(unsigned long counts[4])
{
	int i;
	pthread_mutex_lock(&port_vulkan_lock);
	counts[0] = port_vk_compare_count[0];
	counts[1] = port_vk_compare_count[1];
	counts[2] = port_vk_compare_count[2];
	counts[3] = 0;
	for (i = 0; i < port_vk_texture_top; i++)
		counts[3] += port_vk_textures[i].kept_size;
	pthread_mutex_unlock(&port_vulkan_lock);
}

void port_vulkan_texture_epoch_counts(unsigned long long counts[4])
{
	int i;
	pthread_mutex_lock(&port_vulkan_lock);
	for (i = 0; i < 3; i++)
		counts[i] = port_vk_epoch_counts[i];
	counts[3] = port_memory_epoch;
	pthread_mutex_unlock(&port_vulkan_lock);
}

/* round 362 (graphics.h): a mark sets the texture's epoch to none, so its
   next draw compares its bytes with the kept copy (and with the epoch's
   check that compare is not one the epoch would have left out) */
unsigned port_vulkan_memory_marked(void const *bits, size_t bytes)
{
	BYTE const *low = (BYTE const *)bits, *high = low + bytes;
	unsigned marked = 0;
	int i;
	pthread_mutex_lock(&port_vulkan_lock);
	if (port_vulkan_state > 0)
		for (i = 0; i < port_vk_texture_top; i++)
		{
			struct port_vulkan_texture *texture = &port_vk_textures[i];
			BYTE const *palette = (BYTE const *)texture->palette;
			if (!texture->used || !texture->compared_epoch)
				continue;
			if ((texture->kept_low < high && low < texture->kept_high) ||
				(palette && palette < high && low < palette + 256 * sizeof(DWORD)))
			{
				texture->compared_epoch = 0;
				marked++;
			}
		}
	pthread_mutex_unlock(&port_vulkan_lock);
	return marked;
}

/* round 360: the textures' images of bytes (port_vk_texture_divisors): images made of bytes, of four floats
   (not a render target's own), fillings of bytes, textures made again of floats */
void port_vulkan_texture_byte_counts(unsigned long long counts[4])
{
	int i;
	pthread_mutex_lock(&port_vulkan_lock);
	for (i = 0; i < 4; i++)
		counts[i] = port_vk_byte_counts[i];
	pthread_mutex_unlock(&port_vulkan_lock);
}

/* round 374: the textures kept: how many the backend has room for, the most
   kept at one time, the most bytes of their images, those let go to make
   room for another */
void port_vulkan_texture_room_counts(unsigned long long counts[4])
{
	pthread_mutex_lock(&port_vulkan_lock);
	counts[0] = (unsigned long long)port_vk_texture_rooms();
	counts[1] = (unsigned long long)port_vk_texture_top;
	counts[2] = port_vk_room_counts[0];
	counts[3] = port_vk_room_counts[1];
	pthread_mutex_unlock(&port_vulkan_lock);
}

/* round 372: the images of fours made, their fillings */
void port_vulkan_texture_four_counts(unsigned long long counts[2])
{
	pthread_mutex_lock(&port_vulkan_lock);
	counts[0] = port_vk_four_counts[0];
	counts[1] = port_vk_four_counts[1];
	pthread_mutex_unlock(&port_vulkan_lock);
}

/* round 359: the triangles' levels of detail on the flat stages alone (port_vulkan_flat_lods) */
void port_vulkan_flat_lod_counts(unsigned long long counts[5])
{
	int i;
	pthread_mutex_lock(&port_vulkan_lock);
	for (i = 0; i < 5; i++)
		counts[i] = port_vk_flat_lod_counts[i];
	pthread_mutex_unlock(&port_vulkan_lock);
}

void port_vulkan_lookup_counts(unsigned long long counts[3])
{
	int i;
	pthread_mutex_lock(&port_vulkan_lock);
	for (i = 0; i < 3; i++)
		counts[i] = port_vk_lookups[i];
	pthread_mutex_unlock(&port_vulkan_lock);
}

void port_vulkan_memory_compare_counts(unsigned long long counts[6])
{
	int i;
	pthread_mutex_lock(&port_vulkan_lock);
	for (i = 0; i < 6; i++)
		counts[i] = port_vk_memory_compares[i];
	pthread_mutex_unlock(&port_vulkan_lock);
}

void port_vulkan_depth_colour_counts(unsigned long counts[2])
{
	pthread_mutex_lock(&port_vulkan_lock);
	counts[0] = port_vk_dc_count[0];
	counts[1] = port_vk_dc_count[1];
	pthread_mutex_unlock(&port_vulkan_lock);
}

/* whether the host device's queue runs compute shaders: not every one does */
int port_vulkan_computes(void)
{
	return port_vulkan_state > 0 && port_vk_queue_computes;
}

/* round 353: depth images parked with their words carried on the host
   device (no copy back) */
unsigned long port_vulkan_depth_carried(void)
{
	unsigned long count;
	pthread_mutex_lock(&port_vulkan_lock);
	count = port_vk_depth_carried;
	pthread_mutex_unlock(&port_vulkan_lock);
	return count;
}

/* round 353: shadow maps' raw depths made on the host device, such reads
   left to the way through the memory, reads of raw depths made at an
   earlier draw (the map unchanged since), and reads of a depth buffer's
   words made at an earlier draw */
void port_vulkan_shadow_raw_counts(unsigned long counts[4])
{
	pthread_mutex_lock(&port_vulkan_lock);
	counts[0] = port_vk_dc_count[2];
	counts[1] = port_vk_dc_count[3];
	counts[2] = port_vk_dc_count[4];
	counts[3] = port_vk_dc_count[5];
	pthread_mutex_unlock(&port_vulkan_lock);
}

void port_vulkan_carry_counts(unsigned long counts[7])
{
	int i;
	pthread_mutex_lock(&port_vulkan_lock);
	for (i = 0; i < PORT_CARRY_COUNTS; i++)
		counts[i] = port_vk_carry_count[i];
	pthread_mutex_unlock(&port_vulkan_lock);
}

/* ---- a lost device (round 376) ----

   A driver that is updated or started again, a PC that slept, a card that
   hung or was taken away: the host's calls then say that the device is lost,
   and nothing made on it can be used again. Until this round the backend
   turned itself off for good, and the software path drew until the next
   start of the game (lane 1's review, its round 276: many times slower).

   Now the call that hears of it says so in the log, and the software path
   draws the draws that follow, as after any failure. At the end of that
   frame's present, where no call of the backend is under way, everything
   made on the lost device goes (port_vk_release) and the device is opened
   again as at the start: the next frame is drawn by it, with every texture
   and target filled from the game's memory when a draw first needs it, and
   the pipelines made from the shapes' list (port_vk_shapes_begin). A driver
   that is not there yet is asked for again after 1, 2, 4, 8 and then every
   15 seconds, for as long as the game runs; for the first ten seconds only
   the device that was lost is taken, so that a card whose driver is just
   being replaced does not lose its place to a slower one.

   After those ten seconds until round 379 any device was taken, the
   processor's own driver too, and the lost card was never asked for again:
   a driver's installation that took longer left the player with that until
   the next start (lane 1's review, its round 279). Now
   - a software device never takes a lost card's place;
   - another card may, and the first one is still asked for, every 15
     seconds and after five minutes once a minute; once it can be opened the
     images go to the memory and it draws again. Should it be lost again
     within a minute, or not open after all, the other one keeps its place;
   - only the first try, in the frame of the loss, is made on the game's
     thread. Every later one asks on a thread of its own (port_vk_ask_main):
     an instance, its devices, and the device opened once and let go, which
     takes a frame's time or more (9 to 24 ms to ask what devices there are,
     16 to 85 to open one, and a card's driver may take longer).

   What is lost: what only the device's images held. A target drawn in every
   frame is whole again at the next one. One the game drew once and only
   reads since then has in the memory what was there before that draw. The
   frame in which the device was lost is not shown (graphics_target.c).

   Round 379 (lane 15's reading): a call that fails for want of memory is
   not the end either (another program may have filled the card for a
   moment): what the images hold goes to the memory where it can, everything
   on the card goes, and it is opened again two seconds later.

   Round 380: a device that hangs (port_vk_wait_fences) is taken for a lost
   one, but nothing of it is waited for or let go (port_vk_leave_all), and
   the game's thread does not open it again before the asking thread could:
   a driver that hangs may do so in any call. The second one that hangs in a
   run is the last, and so is the first where the processor draws (what it
   had stays taken, and would be taken once more). A shortage that comes a
   second time within a minute is told to the window's watch over the
   addresses (port_vulkan_room): with everything let go in between it is no
   level left behind that fills them.

   A device lost PORT_VK_LOSSES times, each within a minute of its opening,
   is given up: something the port asks of it brings it down.
   HALO2_PORT_VULKAN_AGAIN=0 gives up at the first loss, as before. */
#define PORT_VK_LOSSES 5
/* (a test's build has shorter seconds) */
#ifndef PORT_VK_AGAIN_SECOND
#define PORT_VK_AGAIN_SECOND 1000
#endif
#define PORT_VK_SHORT_REST (2 * PORT_VK_AGAIN_SECOND)        /* all in milliseconds */
#define PORT_VK_LOSS_NEAR (60 * PORT_VK_AGAIN_SECOND)
#define PORT_VK_SAME_DEVICE (10 * PORT_VK_AGAIN_SECOND)
#define PORT_VK_AGAIN_REST (15 * PORT_VK_AGAIN_SECOND)
#define PORT_VK_AGAIN_LONG (300 * PORT_VK_AGAIN_SECOND)      /* from then on once a minute, with another card drawing */
static long long port_vk_lost_at, port_vk_again_at, port_vk_opened_at;
static int port_vk_losses_near, port_vk_tries;
static unsigned long port_vk_loss_count[3];
static int port_vk_hangs;
/* round 379: another card draws; the first one is no good (it was opened
   again and lost at once); when that one was lost; and whether the log has
   said that only software is there */
static int port_vk_away, port_vk_was_away, port_vk_first_bad, port_vk_software_said;
static long long port_vk_first_lost_at;

static long long port_vk_milliseconds(void)
{
	struct timespec now;
	PORT_VK_CLOCK(CLOCK_MONOTONIC, &now);
	return now.tv_sec * 1000LL + now.tv_nsec / 1000000;
}

static int port_vk_broke(VkResult result, char const *what)
{
	char const *again = getenv("HALO2_PORT_VULKAN_AGAIN");
	int asked = !(again && !strcmp(again, "0"));
	int const short_of = result == VK_ERROR_OUT_OF_HOST_MEMORY || result == VK_ERROR_OUT_OF_DEVICE_MEMORY;
	int const hangs = result == VK_TIMEOUT;
	if (hangs && !port_vk_hung)
	{
		port_vk_hangs++;
		port_vk_leave_hung();
	}
	if ((result != VK_ERROR_DEVICE_LOST && !short_of && !hangs) || port_vk_lost)
		return port_vulkan_fail(what);
	port_vk_shapes_no_more();
	port_vulkan_state = -1;
	port_vk_why = what;
	port_vk_lost_at = port_vk_milliseconds();
	port_vk_again_at = port_vk_lost_at + (short_of ? PORT_VK_SHORT_REST : 0);
	port_vk_losses_near = port_vk_loss_count[1] && port_vk_lost_at - port_vk_opened_at < PORT_VK_LOSS_NEAR ?
		port_vk_losses_near + 1 : 1;
	port_vk_loss_count[0]++;
	port_vk_tries = hangs;           /* (the first try, on this thread, is left out) */
	port_vk_software_said = 0;
	if (!port_vk_away)
	{
		/* (back for less than a minute after another card had drawn: that
		   one from here on) */
		port_vk_first_bad = port_vk_first_bad || (port_vk_take == PORT_VK_TAKE_FIRST && port_vk_was_away &&
			port_vk_lost_at - port_vk_opened_at < PORT_VK_LOSS_NEAR);
		port_vk_card_first = port_vk_card_open;
		port_vk_first_lost_at = port_vk_lost_at;
	}
	if (short_of)
		fprintf(stderr, "graphics: %s ran out of memory (%s: %s): what the game has there goes, and it is opened again\n",
			port_vk_card_called(&port_vk_card_open), port_vulkan_name, what);
	else if (hangs)
		fprintf(stderr, "graphics: %s has not answered for %ld seconds (%s: %s): nothing more is asked of it\n",
			port_vk_card_called(&port_vk_card_open), port_vk_patience(), port_vulkan_name, what);
	else
		fprintf(stderr, "graphics: %s was lost (%s: %s). A driver that was updated or started again does "
			"that, or a PC that slept.\n", port_vk_card_called(&port_vk_card_open), port_vulkan_name, what);
#ifdef PORT_VK_ROOM_WATCH
	if (short_of && port_vk_processor && port_vk_losses_near > 1)
		port_window_room_refused();
#endif
	if (hangs && (port_vk_hangs > 1 || port_vk_processor))
		fprintf(stderr, "graphics: the processor draws from here on, which is slow. A new start of the game tries %s again; if "
			"it comes back, install the card's current driver\n",
			port_vk_processor ? "it" : "the card");
	else if (asked && port_vk_losses_near < PORT_VK_LOSSES)
	{
		port_vk_lost = 1;
		fprintf(stderr, "graphics: the processor draws until %s can be opened again\n",
			port_vk_card_open.type == VK_PHYSICAL_DEVICE_TYPE_CPU ? "it" : "the card");
	}
	else if (asked)
		fprintf(stderr, "graphics: that was the %dth time, each within a minute: the processor draws from here on. A new "
			"start of the game tries the card again; if it comes back, install the card's current driver\n", port_vk_losses_near);
	else
		fprintf(stderr, "graphics: the processor draws from here on (HALO2_PORT_VULKAN_AGAIN is 0)\n");
	return 0;
}

/* everything made on the host device goes, once it has finished or is lost,
   and what the backend knows of it is as it was before the start. What
   stays: the settings read, the counts for the notes, the memory of the
   program's own, the loader. (Every handle may be 0: a start that failed
   half way ends here too.) */
#define PORT_VK_GO(destroy, handle) \
	do \
	{ \
		if (handle) \
			destroy(port_vk_device, handle, NULL); \
		handle = VK_NULL_HANDLE; \
	} while (0)

static void port_vk_release(void)
{
	int i;
	if (port_vk_device)
	{
		/* the shapes' thread first: it makes pipelines with the passes and
		   layouts below */
		port_vk_shapes_stop();
		port_vk_code_close();
		port_vk_level_done = 0;          /* (the level's shapes again on the next device) */
		{
			char const *what;
			VkResult const waited = port_vk_wait_idle(NULL, &what);
			if (waited == VK_TIMEOUT && !port_vk_hung)
				port_vk_leave_hung();
			/* (a lost device takes nothing more, but what it had may take a
			   moment yet to end: this wait does, the specification says) */
			else if (waited == VK_ERROR_DEVICE_LOST)
				vkDeviceWaitIdle(port_vk_device);
		}
		/* the command buffers first, with the commands of one that was not
		   given to the device: they name what is destroyed below */
		PORT_VK_GO(vkDestroyCommandPool, port_vk_pool);
		memset(port_vk_command_buffers, 0, sizeof(port_vk_command_buffers));
		port_vk_commands = NULL;
		port_vk_current = 0;
		/* nothing is out from here on: no commands, no count awaited (a
		   visibility test whose count was still out keeps what it has:
		   graphics_visibility.c), nothing carried */
		port_vk_recording = 0;
		port_vk_in_flight = 0;
		memset(port_vk_pending, 0, sizeof(port_vk_pending));
		memset(port_vk_part_due, 0, sizeof(port_vk_part_due));
		port_vk_finished = port_vk_submitted;
		port_vk_draws_given_last = port_vk_draw_now;
		port_vk_query_done = port_vk_query_copied = port_vk_query_used;
		port_vk_held.count = 0;
		port_vk_open_pass = VK_NULL_HANDLE;
		port_vk_open_framebuffer = VK_NULL_HANDLE;
		port_vk_state_forget();
		port_vk_carried.count = 0;
		port_vk_carry_busy.count = 0;
		port_vk_carry_all_busy = 0;
		for (i = 0; i < port_vk_texture_top; i++)
			port_vk_texture_destroy(&port_vk_textures[i]);
		port_vk_texture_destroy(&port_vk_nothing);
		for (i = 0; i < PORT_VK_BLOCKS; i++)
			if (port_vk_blocks[i].memory)
				port_vk_block_free(&port_vk_blocks[i]);
		port_vk_block_megabytes = -1;
		port_vk_block_refused = 0;
		port_vk_texture_top = 0;
		memset(port_vk_texture_hints, 0, sizeof(port_vk_texture_hints));
		for (i = 0; i < PORT_VULKAN_IMAGES; i++)
			port_vk_image_destroy(&port_vulkan_images[i]);
		/* the drawing's */
		for (i = 0; i < 16; i++)
			PORT_VK_GO(vkDestroyPipeline, port_vk_pipelines[i]);
		PORT_VK_GO(vkDestroyPipelineLayout, port_vk_pipeline_layout);
		PORT_VK_GO(vkDestroyShaderModule, port_vk_vertex_shader);
		PORT_VK_GO(vkDestroyShaderModule, port_vk_fragment_shader);
		PORT_VK_GO(vkDestroyBuffer, port_vk_vertex_buffer);
		PORT_VK_GO(vkFreeMemory, port_vk_vertex_memory);
		port_vk_vertex_floats = NULL;
		port_vk_vertex_used = 0;
		port_vk_drawing = 0;
		/* the pixel stage's */
		for (i = 0; i < port_vk_shader_count; i++)
			PORT_VK_GO(vkDestroyShaderModule, port_vk_shaders[i].module);
		free(port_vk_shaders);
		port_vk_shaders = NULL;
		port_vk_shader_count = 0;
		port_vk_shaders_gone = 0;
		for (i = 0; i < port_vk_pipeline_count; i++)
			if (port_vk_pipeline_table[i].made)
				PORT_VK_GO(vkDestroyPipeline, port_vk_pipeline_table[i].pipeline);
		free(port_vk_pipeline_table);
		port_vk_pipeline_table = NULL;
		port_vk_pipeline_count = 0;
		for (i = 0; i < port_vk_sampler_count; i++)
			PORT_VK_GO(vkDestroySampler, port_vk_sampler_table[i].sampler);
		port_vk_sampler_count = 0;
		/* (round 365: the kept sets go with their pools) */
		for (i = 0; i < PORT_VULKAN_SUBMITS; i++)
			PORT_VK_GO(vkDestroyDescriptorPool, port_vk_descriptor_pools[i]);
		memset(port_vk_slot_sets, 0, sizeof(port_vk_slot_sets));
		PORT_VK_GO(vkDestroyBuffer, port_vk_uniform_buffer);
		PORT_VK_GO(vkFreeMemory, port_vk_uniform_memory);
		port_vk_uniform_bytes = NULL;
		port_vk_uniform_used = 0;
		PORT_VK_GO(vkDestroyBuffer, port_vk_texture_staging);
		PORT_VK_GO(vkFreeMemory, port_vk_texture_staging_memory);
		port_vk_texture_staging_bytes = NULL;
		port_vk_texture_staging_used = 0;
		PORT_VK_GO(vkDestroyPipelineLayout, port_vk_pixel_layout);
		PORT_VK_GO(vkDestroyDescriptorSetLayout, port_vk_pixel_set_layout);
		PORT_VK_GO(vkDestroyShaderModule, port_vk_pixel_vertex);
		port_vk_pixel_ready = 0;
		port_vk_pixel_drawing = 0;
		/* (what the host device reads is asked of the next one anew) */
		memset(port_vk_bytes_refused, 0, sizeof(port_vk_bytes_refused));
		port_vk_texture_bytes_mode = -1;
		port_vk_texture_fours_mode = -1;
		/* the visibility tests' */
		PORT_VK_GO(vkDestroyQueryPool, port_vk_query_pool);
		PORT_VK_GO(vkDestroyBuffer, port_vk_query_buffer);
		PORT_VK_GO(vkFreeMemory, port_vk_query_memory);
		port_vk_query_bytes = NULL;
		port_vk_query_state = 0;
		/* the depth buffer's words' */
		PORT_VK_GO(vkDestroyPipeline, port_vk_order_pipeline);
		PORT_VK_GO(vkDestroyShaderModule, port_vk_order_module);
		port_vk_order_state = 0;
		PORT_VK_GO(vkDestroyPipeline, port_vk_dc_pipeline);
		PORT_VK_GO(vkDestroyPipelineLayout, port_vk_dc_layout);
		PORT_VK_GO(vkDestroyDescriptorPool, port_vk_dc_pool);
		port_vk_dc_set = VK_NULL_HANDLE;
		PORT_VK_GO(vkDestroyDescriptorSetLayout, port_vk_dc_set_layout);
		PORT_VK_GO(vkDestroyShaderModule, port_vk_dc_module);
		PORT_VK_GO(vkDestroyBuffer, port_vk_dc_buffer);
		PORT_VK_GO(vkFreeMemory, port_vk_dc_memory);
		port_vk_dc_size = 0;
		port_vk_dc_state = 0;
		/* the carried bytes' and the window's */
		PORT_VK_GO(vkDestroyBuffer, port_vk_carry);
		PORT_VK_GO(vkFreeMemory, port_vk_carry_memory);
		port_vk_carry_bytes = NULL;
		port_vk_carry_state = 0;
		for (i = 0; i < PORT_VULKAN_WINDOW_COPIES; i++)
		{
			PORT_VK_GO(vkDestroyBuffer, port_vk_window_copies[i].buffer);
			PORT_VK_GO(vkFreeMemory, port_vk_window_copies[i].memory);
			memset(&port_vk_window_copies[i], 0, sizeof(port_vk_window_copies[i]));
		}
		/* the start's */
		PORT_VK_GO(vkDestroyRenderPass, port_vk_render_pass);
		PORT_VK_GO(vkDestroyRenderPass, port_vk_depth_pass);
		PORT_VK_GO(vkDestroyRenderPass, port_vk_both_pass);
		port_vk_depth_format = 0;
		port_vk_depth_float = 0;
		for (i = 0; i < PORT_VULKAN_SUBMITS; i++)
			PORT_VK_GO(vkDestroyFence, port_vk_fences[i]);
		PORT_VK_GO(vkDestroyFence, port_vk_idle_fence);
#ifdef PORT_VK_ROOM_WATCH
		port_window_room_driver(NULL);
#endif
		PORT_VK_GO(vkFreeMemory, port_vk_room_held);
		if (!port_vk_hung)
			vkDestroyDevice(port_vk_device, NULL);
		port_vk_device = NULL;
		port_vk_queue = NULL;
	}
	if (port_vk_instance && !port_vk_hung)
		vkDestroyInstance(port_vk_instance, NULL);
	port_vk_instance = NULL;
	port_vk_physical = NULL;
	/* (with a thread still in the driver the calls stay as they are, and no
	   device is opened again) */
	if (port_vk_hung == 1)
	{
		port_vk_hung = 0;
		port_vk_leave_all(0);
	}
}

int port_vulkan_lost(void)
{
	return port_vk_lost;
}

void port_vulkan_loss_counts(unsigned long counts[3])
{
	int i;
	for (i = 0; i < 3; i++)
		counts[i] = port_vk_loss_count[i];
}

/* ---- the first card asked for beside the game (round 379) ----

   One question at a time, on a thread that ends with its answer: which of
   the cards the question allows can be opened (0 none, PORT_VK_TAKE_OTHER,
   PORT_VK_TAKE_FIRST). An instance of its own is asked, as the loader reads
   its drivers when one is made; the backend's own things are not touched. */
static struct
{
	pthread_t thread;
	int state;                           /* 0 none, 1 under way, 2 answered */
	int order[2];                        /* what is asked for, in this order (0: nothing more) */
	struct port_vk_card first;
	int answer;
	char const *why;                     /* of the first asked for */
	double milliseconds;
} port_vk_ask;
static unsigned long port_vk_ask_count;
/* The program may end on a thread that is not the game's (the window's close,
   the time limit's), and the game goes on drawing meanwhile: from the end's
   beginning on no question is put and no device opened, and of the two
   threads one alone joins the question's (this lock held, which nobody holds
   for longer than a thread takes to begin or to end) */
static pthread_mutex_t port_vk_ask_lock = PTHREAD_MUTEX_INITIALIZER;
static int port_vk_ending;

/* whether a card opens: with a queue that draws, let go at once */
static int port_vk_ask_card(VkPhysicalDevice physical)
{
	static float const priority = 1.0f;
	VkQueueFamilyProperties families[16];
	VkDeviceQueueCreateInfo queue_info;
	VkDeviceCreateInfo device_info;
	VkDevice device = NULL;
	uint32_t count = 0, family;
	vkGetPhysicalDeviceQueueFamilyProperties(physical, &count, NULL);
	if (count > 16)
		count = 16;
	vkGetPhysicalDeviceQueueFamilyProperties(physical, &count, families);
	for (family = 0; family < count && !((families[family].queueFlags & VK_QUEUE_GRAPHICS_BIT) && families[family].queueCount);)
		family++;
	if (family == count)
		return 0;
	memset(&queue_info, 0, sizeof(queue_info));
	queue_info.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
	queue_info.queueFamilyIndex = family;
	queue_info.queueCount = 1;
	queue_info.pQueuePriorities = &priority;
	memset(&device_info, 0, sizeof(device_info));
	device_info.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
	device_info.queueCreateInfoCount = 1;
	device_info.pQueueCreateInfos = &queue_info;
	if (vkCreateDevice(physical, &device_info, NULL, &device) != VK_SUCCESS)
		return 0;
	vkDestroyDevice(device, NULL);
	return 1;
}

static int port_vk_ask_open(VkInstance instance, int take, char const **why)
{
	unsigned passed = 0;
	for (;;)
	{
		VkPhysicalDevice physical;
		struct port_vk_card card;
		char const *none;
		int left, place = port_vk_choose(instance, take, &port_vk_ask.first, passed, &physical, &card, &left, &none);
		if (place < 0)
		{
			if (!passed)
				*why = none;
			return 0;
		}
		if (port_vk_ask_card(physical))
			return 1;
		*why = "the Vulkan device could not be opened";
		passed |= 1u << place;
	}
}

static void *port_vk_ask_main(void *unused)
{
	uint64_t const from = port_vk_nanoseconds();
	VkApplicationInfo application;
	VkInstanceCreateInfo info;
	VkInstance instance = NULL;
	int i;
	(void)unused;
	memset(&application, 0, sizeof(application));
	application.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
	application.pApplicationName = "halo2-port";
	application.apiVersion = VK_API_VERSION_1_0;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
	info.pApplicationInfo = &application;
	port_vk_ask.answer = 0;
	port_vk_ask.why = "no Vulkan instance";
	if (vkCreateInstance(&info, NULL, &instance) == VK_SUCCESS)
	{
		for (i = 0; i < 2 && port_vk_ask.order[i] && !port_vk_ask.answer; i++)
		{
			char const *why;
			if (port_vk_ask_open(instance, port_vk_ask.order[i], &why))
				port_vk_ask.answer = port_vk_ask.order[i];
			else if (!i)
				port_vk_ask.why = why;
		}
		vkDestroyInstance(instance, NULL);
	}
	port_vk_ask.milliseconds = (double)(port_vk_nanoseconds() - from) / 1e6;
	__atomic_store_n(&port_vk_ask.state, 2, __ATOMIC_RELEASE);
	return NULL;
}

/* the question put; 0 when there is no thread for it */
static int port_vk_ask_begin(void)
{
	int const others = port_vk_first_bad || port_vk_milliseconds() - port_vk_first_lost_at >= PORT_VK_SAME_DEVICE;
	int begun = 1;
	pthread_mutex_lock(&port_vk_ask_lock);
	if (port_vk_ending)
	{
		pthread_mutex_unlock(&port_vk_ask_lock);
		return 1;
	}
	port_vk_ask.first = port_vk_card_first;
	port_vk_ask.order[0] = port_vk_lost && port_vk_first_bad ? PORT_VK_TAKE_OTHER : PORT_VK_TAKE_FIRST;
	port_vk_ask.order[1] = !port_vk_lost || !others ? 0 : port_vk_first_bad ? PORT_VK_TAKE_FIRST : PORT_VK_TAKE_OTHER;
	port_vk_ask.state = 1;
	port_vk_ask_count++;
	if (pthread_create(&port_vk_ask.thread, NULL, port_vk_ask_main, NULL) != 0)
		port_vk_ask.state = begun = 0;
	pthread_mutex_unlock(&port_vk_ask_lock);
	return begun;
}

/* its answer taken, and its thread, which has ended or is about to: 1 when
   there was one */
static int port_vk_ask_taken(void)
{
	int there;
	pthread_mutex_lock(&port_vk_ask_lock);
	there = __atomic_load_n(&port_vk_ask.state, __ATOMIC_ACQUIRE) == 2;
	if (there)
	{
		pthread_join(port_vk_ask.thread, NULL);
		port_vk_ask.state = 0;
	}
	pthread_mutex_unlock(&port_vk_ask_lock);
	return there;
}

/* at the program's end: a question under way is waited for, but not longer
   than two seconds (a driver may hang in it) */
static void port_vk_ask_end(void)
{
	int i;
	pthread_mutex_lock(&port_vk_ask_lock);
	__atomic_store_n(&port_vk_ending, 1, __ATOMIC_RELEASE);
	pthread_mutex_unlock(&port_vk_ask_lock);
	for (i = 0; __atomic_load_n(&port_vk_ask.state, __ATOMIC_ACQUIRE) == 1 && i < 400; i++)
	{
		struct timespec const rest = { 0, 5000000 };
		nanosleep(&rest, NULL);
	}
	/* (one that is still in the driver is left there: nothing joins it, and
	   its answer is nobody's) */
	port_vk_ask_taken();
}

int port_vulkan_away(void)
{
	return port_vk_away;
}

/* a card that answered the question and could not be used all the same: how
   often in a row. The try is made on the game's thread and stops the picture,
   so its rest doubles, to five minutes at the most */
static int port_vk_answers_wrong;

/* when to ask next after a try that failed, and what the log says of it */
static void port_vk_again_later(long long now, char const *why)
{
	port_vk_loss_count[2]++;
	port_vk_again_at = now + (port_vk_tries < 5 ? (long long)PORT_VK_AGAIN_SECOND << (port_vk_tries - 1) : PORT_VK_AGAIN_REST);
	if (port_vk_answers_wrong > 1)
	{
		long long const rest = (long long)PORT_VK_AGAIN_REST << (port_vk_answers_wrong > 6 ? 5 : port_vk_answers_wrong - 1);
		port_vk_again_at = now + (rest < PORT_VK_AGAIN_LONG ? rest : PORT_VK_AGAIN_LONG);
	}
	if (port_vk_tries == 1)
		fprintf(stderr, "graphics: %s cannot be opened yet (%s): it is tried again every few seconds\n",
			port_vk_card_called(&port_vk_card_first), why);
	else if (!port_vk_software_said && now - port_vk_first_lost_at >= PORT_VK_SAME_DEVICE)
	{
		port_vk_software_said = 1;
		fprintf(stderr, "graphics: %s cannot be opened yet after %.0f s (%s): the processor goes on drawing, and it is "
			"asked for every 15 seconds\n", port_vk_card_called(&port_vk_card_first), (double)(now - port_vk_first_lost_at) / 1000.0,
			why);
	}
}

/* the device made anew: the card the game began with, or another one */
static void port_vk_open_again(int take)
{
	long long now;
	int opened, back = !port_vk_lost;
	/* (opening a device takes a while: the blanks of a stop) */
	port_stop_begin();
	/* what the software path was given meanwhile is in the memory before
	   an image or a texture is made from it */
	port_raster_wait(PORT_STEP_BACKEND);
	pthread_mutex_lock(&port_vulkan_lock);
	if (back)
	{
		/* from a card that still draws: its commands end, its counts are
		   read, and what only its images have goes to the memory */
		port_vk_flush(PORT_DRAIN_END);
		if (port_vulkan_state > 0)
			port_vk_images_to_memory(0, 0xffffffffu, PORT_DOWNLOAD_RETIRED, 0, NULL);
		if (port_vulkan_state > 0)
			port_vk_carry_access(0, 0xffffffffu);
		port_vk_lost = 1;
		port_vk_tries = 0;
		port_vk_software_said = 0;
		port_vk_lost_at = port_vk_milliseconds();
	}
	port_vk_tries++;
	port_vk_release();
	port_vk_take = take;
	opened = !port_vk_hung && port_vulkan_start();
	now = port_vk_milliseconds();
	if (opened)
	{
		port_vk_was_away = port_vk_away;
		port_vk_away = take == PORT_VK_TAKE_OTHER;
		port_vk_lost = 0;
		port_vk_answers_wrong = 0;
		port_vk_opened_at = now;
		port_vk_again_at = now + PORT_VK_AGAIN_REST;
		port_vk_loss_count[1]++;
		/* no texture of before is known any more, and none kept of the
		   memory (graphics.h's port_memory_changes) */
		port_memory_changes();
		port_vulkan_state = 1;
		if (port_vk_away)
			fprintf(stderr, "graphics: another graphics card draws (%s) after %.1f s, at try %d%s\n", port_vulkan_name,
				(double)(now - port_vk_lost_at) / 1000.0, port_vk_tries, port_vk_first_bad ? "" :
				": the first one is asked for every 15 seconds and draws again once it is there");
		else if (back)
			fprintf(stderr, "graphics: the first graphics card is there again and draws (%s), after %.1f s\n", port_vulkan_name,
				(double)(now - port_vk_first_lost_at) / 1000.0);
		else
			fprintf(stderr, "graphics: %s is open again (%s) after %.1f s, at try %d\n",
				port_vk_card_called(&port_vk_card_open), port_vulkan_name, (double)(now - port_vk_lost_at) / 1000.0, port_vk_tries);
	}
	else
	{
		port_vk_release();
		if (back)
		{
			/* (it could be opened a moment ago: the other one, at once) */
			port_vk_first_bad = 1;
			port_vk_away = 0;
		}
		else if (take == PORT_VK_TAKE_FIRST && port_vk_tries > 1 && now - port_vk_first_lost_at >= PORT_VK_SAME_DEVICE)
			port_vk_first_bad = 1;       /* (the same: another card first, where there is one) */
		/* (the first try, in the frame of the loss, had no answer before it) */
		port_vk_answers_wrong += !back && port_vk_tries > 1;
		port_vk_again_later(now, port_vk_why);
		if (back)
			port_vk_again_at = now;
	}
	pthread_mutex_unlock(&port_vulkan_lock);
	port_stop_end();
}

void port_vulkan_again(void)
{
	long long const now = port_vk_lost || port_vk_away ? port_vk_milliseconds() : 0;
	int state, answer;
	if (__atomic_load_n(&port_vk_ending, __ATOMIC_ACQUIRE))
		return;                          /* (the program ends on another thread) */
	/* round 379 (lane 15's reading): off for good: what it had of the host
	   device goes (often it went off because its memory was full). Round 380:
	   one that hangs is forgotten before another is asked for */
	if ((!port_vk_lost || port_vk_hung) && port_vulkan_state < 0 && port_vk_instance)
	{
		port_stop_begin();
		pthread_mutex_lock(&port_vulkan_lock);
		port_vk_release();
		pthread_mutex_unlock(&port_vulkan_lock);
		port_stop_end();
		return;
	}
	if (port_vk_hung && (port_vk_lost || port_vk_away))
	{
		port_vk_lost = port_vk_away = 0;
		fprintf(stderr, "graphics: the card's driver keeps a thread of the port as well: the processor draws from here on\n");
	}
	/* (the game's thread alone writes these) */
	if (!port_vk_lost && (!port_vk_away || port_vk_first_bad || port_vulkan_state <= 0))
		return;
	if (port_vk_lost && !port_vk_tries)
	{
		if (now < port_vk_again_at)
			return;                      /* (short of memory: a moment later) */
		/* in the frame of the loss, the card that was lost, at once (the
		   other one, when the first was only just back) */
		port_vk_open_again(port_vk_away || port_vk_first_bad ? PORT_VK_TAKE_OTHER : PORT_VK_TAKE_FIRST);
		return;
	}
	state = __atomic_load_n(&port_vk_ask.state, __ATOMIC_ACQUIRE);
	if (!state && now >= port_vk_again_at && !port_vk_ask_begin() && port_vk_lost)
		port_vk_open_again(port_vk_ask.order[0]);        /* (no thread to ask on) */
	if (state != 2 || !port_vk_ask_taken())
		return;
	answer = port_vk_ask.answer;
	if (!port_vk_lost)
	{
		if (answer == PORT_VK_TAKE_FIRST)
			port_vk_open_again(answer);
		else
			port_vk_again_at = now + (now - port_vk_first_lost_at < PORT_VK_AGAIN_LONG ? 1 : 4) * PORT_VK_AGAIN_REST;
	}
	else if (answer)
		port_vk_open_again(answer);
	else
	{
		port_vk_tries++;
		port_vk_again_later(now, port_vk_ask.why);
	}
}

/* when the program ends: the host device finishes and goes. A window that
   is closed ends the program on a thread of its own while the game's goes
   on drawing. That one has the lock nearly always, but never for long: so
   it is waited for, two seconds at most, by the steady clock (a thread that
   the driver keeps, or that ended with the lock, is not waited for longer).
   Gone without the lock, the program would end with threads inside the
   driver and commands out, while the driver's own exit handlers run. A driver
   that draws on this PC's processor gets ten seconds: on a slow or busy PC it
   compiles one draw's shaders for longer than two, it always comes back, and
   its compiler crashes when the program's end takes its data from under it.
   So it also gets them for what it was still doing when it was given up */
#define PORT_VK_END_SECONDS 10
static void port_vulkan_stop(void)
{
	struct timespec until, now;
	long const asked = port_vk_patience();
	port_vk_ask_end();
	clock_gettime(CLOCK_MONOTONIC, &until);
	until.tv_sec += !port_vk_processor ? 2 : asked <= 0 || asked > PORT_VK_END_SECONDS ? PORT_VK_END_SECONDS :
		asked < 2 ? 2 : asked;
	if (pthread_mutex_clocklock(&port_vulkan_lock, CLOCK_MONOTONIC, &until) != 0)
		return;
	while (port_vk_left_at_work.count && vkWaitForFences(port_vk_left_at_work.device, port_vk_left_at_work.count,
		port_vk_left_at_work.fences, 1, 100000000u) == VK_TIMEOUT)
	{
		clock_gettime(CLOCK_MONOTONIC, &now);
		if (now.tv_sec > until.tv_sec || (now.tv_sec == until.tv_sec && now.tv_nsec >= until.tv_nsec))
			break;
	}
	port_vk_left_at_work.count = 0;
	/* the backend went off with commands given, or with threads that make
	   pipelines: the driver is done with both before its own exit handlers
	   run */
	if (port_vulkan_state < 0 && port_vk_instance)
		port_vk_release();
	if (port_vulkan_state > 0)
	{
		port_vk_flush(PORT_DRAIN_END);
		port_vk_release();
		port_vulkan_state = -1;
	}
	pthread_mutex_unlock(&port_vulkan_lock);
}
