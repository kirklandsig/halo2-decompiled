/* In chip mode each number tells the vertex shader which corner to read
   and how to finish its position. light_corners.h writes three numbers
   per triangle with the same flags. In graphics_shader_light.c the shader
   masks off the flags to find the corner, then port_light_position uses them.

   The attribute at location 0 is a signed 32-bit integer. Its sign bit
   stays clear. Even a 256 MiB part of positions alone needs only 24 bits. */
#ifndef PORT_VK_LIGHT_NUMBERS_H
#define PORT_VK_LIGHT_NUMBERS_H

#define PORT_VK_NUMBER_FORMAT 99   /* VK_FORMAT_R32_SINT */
enum
{
	PORT_VK_CORNER_NUMBER = (1 << 27) - 1, /* Index in the corner buffer. */
	PORT_VK_CORNER_USE_W = 1 << 27,        /* Multiply the position by the corner's w. Otherwise use 1. */
	PORT_VK_CORNER_OUTSIDE = 1 << 28,      /* Move a triangle outside the depth range off screen. */
	PORT_VK_CORNER_FARTHEST = 1 << 29,     /* Use depth 0 when all w values reach the largest depth word. */
	PORT_VK_CORNER_FINISHED = 1 << 30      /* Pass through the position the processor already finished. */
};

#endif
