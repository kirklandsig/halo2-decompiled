/* port/graphics/pixel_counts.h: what the backend counts of its pixel stage, for the notes beside a frame file
   (graphics_frame_notes.c) and for the tests: the places in port_vulkan_pixel_counts's list */

#ifndef PORT_GRAPHICS_PIXEL_COUNTS_H
#define PORT_GRAPHICS_PIXEL_COUNTS_H

enum port_vulkan_pixel_count
{
	/* the draws made, and those left to the software path, by why: the shader
	   was refused, a texture could not be had, the depth buffer, the rest */
	PORT_VKP_DRAWN, PORT_VKP_SHADER, PORT_VKP_TEXTURE, PORT_VKP_DEPTH, PORT_VKP_OTHER,
	/* of the drawn, those in the pass with the depth buffer alone (no colour
	   written: the light passes' casters among them) */
	PORT_VKP_DEPTH_ONLY,
	PORT_VKP_TEXTURES_MADE, PORT_VKP_UPLOADS, PORT_VKP_PIPELINES, PORT_VKP_PIPELINES_REFUSED,
	/* render targets read as textures from their own images */
	PORT_VKP_TARGET_READS,
	/* with the check: the colour image's pixels one step from the memory's in
	   a byte, two to four, and more; of the first two, those that the
	   software path blended with the target's in the frame (PORT_CLOSE_BLEND) */
	PORT_VKP_NEAR, PORT_VKP_SMALL, PORT_VKP_FAR, PORT_VKP_NEAR_BLENDED, PORT_VKP_SMALL_BLENDED,
	/* frames one step apart at most in more than a few pixels; depth buffers
	   one depth step apart at most, their stencils the same */
	PORT_VKP_FRAMES_ONE_STEP, PORT_VKP_DEPTH_ONE_STEP,
	/* the depths more than a step apart, by what the software path's
	   close-call map holds for the pixel (graphics_pixel.h): the alpha test within a
	   step of its reference; else the depth within a step of the near plane's
	   test; else of the far plane; else a depth test between depths a step
	   apart; else the alpha test within four steps; else none of them */
	PORT_VKP_FAR_ALPHA, PORT_VKP_FAR_CLIP, PORT_VKP_FAR_CLIP_FAR, PORT_VKP_FAR_TEST, PORT_VKP_FAR_ALPHA_FOUR,
	PORT_VKP_FAR_OTHER,
	/* and, over the depth buffers checked, how many pixels carried each mark
	   (in the marks' order above) */
	PORT_VKP_MARK_ALPHA, PORT_VKP_MARK_CLIP, PORT_VKP_MARK_CLIP_FAR, PORT_VKP_MARK_TEST, PORT_VKP_MARK_ALPHA_FOUR,
	PORT_VULKAN_PIXEL_COUNTS             /* how many places */
};

#endif
