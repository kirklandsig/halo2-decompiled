/* port/window/window_test_lost.c: for test.py's lost mode, a stand-in for
   SDL 2, the window library on Linux: the library itself (linked behind this
   file, which answers first), whose renderer can be told to fail to take
   frames, as one does whose graphics device is lost while the screen is
   locked or after the PC slept. */

#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdint.h>

/* set and read by the test (window_test_picture.h, mode_lost): the next frames that
   fail (-1: every one from now on) and those that did; and what the library's flags of
   the window lack, or have in addition (the keyboard's focus) */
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
