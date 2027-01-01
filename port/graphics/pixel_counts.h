/* port/graphics/pixel_counts.h: indices for the frame comparisons in port_backend_counts and the Vulkan
   pixel stage in port_vulkan_pixel_counts. The notes beside a frame file (graphics_frame_notes.c) and the tests read them. */

#ifndef PORT_GRAPHICS_PIXEL_COUNTS_H
#define PORT_GRAPHICS_PIXEL_COUNTS_H

/* port_backend_counts reports frames compared with memory and those more than one step apart in a byte. */
enum { PORT_BACKEND_FRAMES_CHECKED = 6, PORT_BACKEND_FRAMES_DIFFERENT, PORT_BACKEND_COUNTS };

enum port_vulkan_pixel_count
{
	/* Count draws Vulkan makes, then draws it leaves to software while
	   the backend stays on. Group the latter by the reason for the fallback.
	   The groups cover a missing shader or pipeline, an unavailable texture or unsupported texture read,
	   a problem with the depth test or buffer, and all other reasons. */
	PORT_VKP_DRAWN, PORT_VKP_SHADER, PORT_VKP_TEXTURE, PORT_VKP_DEPTH, PORT_VKP_OTHER,
	/* Count draws Vulkan makes with color writes off and depth or stencil enabled.
	   These include the casters in the light passes. */
	PORT_VKP_DEPTH_ONLY,
	/* texture images made and filled, pipelines made and refused */
	PORT_VKP_TEXTURES_MADE, PORT_VKP_UPLOADS, PORT_VKP_PIPELINES, PORT_VKP_PIPELINES_REFUSED,
	/* Render targets read as textures, directly or through copies made on the card. */
	PORT_VKP_TARGET_READS,

	/* The rest is counted under the check alone (HALO2_PORT_GRAPHICS_CHECK),
	   which compares the images with the memory at each presented frame. */

	/* the color images' pixels one step from the memory's in a byte, two to
	   four, and more; then, of the first two, those where the software path
	   marked a blend at the same coordinates on any target in the frame (PORT_CLOSE_BLEND) */
	PORT_VKP_NEAR, PORT_VKP_SMALL, PORT_VKP_FAR, PORT_VKP_NEAR_BLENDED, PORT_VKP_SMALL_BLENDED,
	/* Count color frames whose differing pixels are all within one step
	   per byte and number more than width * height / 10000 + 1, using
	   integer division. Frames with at most that many such pixels, but at least one,
	   go to port_target_counts.frames_one_step_off (graphics_target.h).
	   Count depth buffers with at least one difference, all depths
	   within one step and all stencils equal. */
	PORT_VKP_FRAMES_ONE_STEP, PORT_VKP_DEPTH_ONE_STEP,
	/* the depths more than a step apart, each under the first of these that the
	   software path marked at the pixel (port_close_map, graphics_raster.h):
		   the alpha within a step of the alpha test's reference, the depth within a
		   step of the near or far test limit, the depth exactly one step from the
		   stored depth, the alpha two to four steps from the reference, or no mark */
	PORT_VKP_APART_ALPHA, PORT_VKP_APART_NEAR_PLANE, PORT_VKP_APART_FAR_PLANE,
	PORT_VKP_APART_TEST, PORT_VKP_APART_ALPHA_FOUR, PORT_VKP_APART_OTHER,
	/* the pixels of the checked depth buffers that carry each mark, in the
	   same order */
	PORT_VKP_MARK_ALPHA, PORT_VKP_MARK_NEAR_PLANE, PORT_VKP_MARK_FAR_PLANE,
	PORT_VKP_MARK_TEST, PORT_VKP_MARK_ALPHA_FOUR,
	PORT_VULKAN_PIXEL_COUNTS             /* how many places */
};

#endif
