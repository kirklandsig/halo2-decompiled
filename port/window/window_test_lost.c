/* port/window/window_test_lost.c lets test.py's lost mode make SDL 2
   texture updates fail and control whether the window reports keyboard
   focus. This simulates a renderer that loses its graphics device while
   the screen is locked or after the PC sleeps.
   On Linux test.py builds this file as a shared library, linked to the
   real SDL 2, and has the window load it in SDL's place. These two
   functions answer first and pass calls through to SDL as needed. */

#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdint.h>

/* mode_lost in window_test_picture.h controls texture updates and keyboard focus.
   window_test_lost_frames counts the updates still to fail. Set it to -1
   to fail every update from now on. window_test_lost_failed counts failures
   so far. SDL_GetWindowFlags adds the bits in window_test_lost_more_flags,
   then removes the bits in window_test_lost_flags. */
int window_test_lost_frames, window_test_lost_failed;
uint32_t window_test_lost_flags, window_test_lost_more_flags;

int SDL_UpdateTexture(void *texture, const void *rect, const void *pixels, int pitch)
{
	static int (*next)(void *, const void *, const void *, int);
	if (window_test_lost_frames)
	{
		if (window_test_lost_frames > 0)
			window_test_lost_frames--;
		window_test_lost_failed++;
		return -1;
	}
	if (!next)
		*(void **)&next = dlsym(RTLD_NEXT, "SDL_UpdateTexture");
	return next(texture, rect, pixels, pitch);
}

uint32_t SDL_GetWindowFlags(void *window)
{
	static uint32_t (*next)(void *);
	if (!next)
		*(void **)&next = dlsym(RTLD_NEXT, "SDL_GetWindowFlags");
	return (next(window) | window_test_lost_more_flags) & ~window_test_lost_flags;
}
