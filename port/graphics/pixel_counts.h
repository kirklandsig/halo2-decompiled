/* port/graphics/pixel_counts.h: what the Vulkan backend counts of its pixel stage: the places in
   port_vulkan_pixel_counts's list. The notes beside a frame file (graphics_frame_notes.c) and the tests read them. */

#ifndef PORT_GRAPHICS_PIXEL_COUNTS_H
#define PORT_GRAPHICS_PIXEL_COUNTS_H

enum port_vulkan_pixel_count
{
	/* Count draws Vulkan makes, then draws it leaves to software while
	   the backend stays on. Group the latter by the reason for the fallback.
	   The groups cover a missing shader or pipeline, a missing texture,
	   a problem with the depth test or buffer, and all other reasons. */
	PORT_VKP_DRAWN, PORT_VKP_SHADER, PORT_VKP_TEXTURE, PORT_VKP_DEPTH, PORT_VKP_OTHER,
	/* of the draws made, those in the depth buffer's pass alone, as they write
	   no colour (the light passes' casters among them) */
	PORT_VKP_DEPTH_ONLY,
	/* texture images made and filled, pipelines made and refused */
	PORT_VKP_TEXTURES_MADE, PORT_VKP_UPLOADS, PORT_VKP_PIPELINES, PORT_VKP_PIPELINES_REFUSED,
	/* Render targets read as textures, directly or through copies made on the card. */
	PORT_VKP_TARGET_READS,

	/* The rest is counted under the check alone (HALO2_PORT_GRAPHICS_CHECK),
	   which compares the images with the memory at each presented frame. */

	/* the colour images' pixels one step from the memory's in a byte, two to
	   four, and more; then, of the first two, those that the software path
	   blended with the target's in the frame (PORT_CLOSE_BLEND) */
	PORT_VKP_NEAR, PORT_VKP_SMALL, PORT_VKP_FAR, PORT_VKP_NEAR_BLENDED, PORT_VKP_SMALL_BLENDED,
	/* Count color frames whose differing pixels are all within one step
	   per byte and number more than width * height / 10000 + 1, using
	   integer division. Smaller nonzero counts go to frames_one_step_off.
	   Count depth buffers with at least one difference, all depths
	   within one step and all stencils equal. */
	PORT_VKP_FRAMES_ONE_STEP, PORT_VKP_DEPTH_ONE_STEP,
	/* the depths more than a step apart, each under the first of these that the
	   software path marked at the pixel (port_close_map, graphics_raster.h):
	   the alpha within a step of the alpha test's reference, the depth within a
	   step of the near plane, of the far plane, of the depth it was tested
	   against, the alpha within four steps of the reference; or no mark */
	PORT_VKP_FAR_ALPHA, PORT_VKP_FAR_CLIP, PORT_VKP_FAR_CLIP_FAR, PORT_VKP_FAR_TEST, PORT_VKP_FAR_ALPHA_FOUR,
	PORT_VKP_FAR_OTHER,
	/* the pixels of the checked depth buffers that carry each mark, in the
	   same order */
	PORT_VKP_MARK_ALPHA, PORT_VKP_MARK_CLIP, PORT_VKP_MARK_CLIP_FAR, PORT_VKP_MARK_TEST, PORT_VKP_MARK_ALPHA_FOUR,
	PORT_VULKAN_PIXEL_COUNTS             /* how many places */
};

#endif
