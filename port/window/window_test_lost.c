/* port/window/window_test_lost.c: for test.py's lost mode, a stand-in for
   the window library on Linux: the library itself (linked behind this
   file, which answers first), whose renderer can be told to fail to take
   frames, as one does whose graphics device is lost while the screen is
   locked or after the PC slept. */

#define _GNU_SOURCE
#include <dlfcn.h>
#include <stddef.h>
#include <stdint.h>

/* the next frames that fail (-1: every one from now on), those that did,
   and what the library's window flags lack (the keyboard's focus) */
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
