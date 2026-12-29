/* The graphics device takes its commands from a buffer in memory, the push buffer. Some drawing code writes
   commands there itself. A command is a word made by D3DPUSH_ENCODE from its number and the count of values,
   then the values. */

#ifndef DEVICE_PUSH_WORDS_H
#define DEVICE_PUSH_WORDS_H

/* The first words of the device (D3D__pDevice) */
enum
{
	_device_push_current = 0, /* where the next command goes */
	_device_push_limit = 1, /* from here on the device has to make room first */
	_device_draw_flags = 2
};

/* Bits of the word at _device_draw_flags. k_device_primitive_flags combines k_device_fence_wanted_flag
   (0x1000) with bit 0x800, and the end of a primitive clears both bits. If k_device_fence_wanted_flag is
   set, it also asks for a fence, a number that marks a place in the device's work and is two higher each time. */
enum
{
	k_device_fence_wanted_flag = 0x1000,
	k_device_primitive_flags = 0x1800
};

/* The commands that set a vertex input, for input 0. Each following input adds the value's size in bytes:
   8 for k_push_two_reals, 4 for k_push_four_bytes and 16 for k_push_four_reals. */
enum
{
	k_push_two_reals = 0x1880,
	k_push_four_bytes = 0x1940,
	k_push_four_reals = 0x1a00
};

/* Takes two values. A 1 in the first sets the count of visible pixels to zero, a 1 in the second turns it on. */
enum { k_push_start_pixel_count = 0x17c8 };

#endif
