/* One signed 32-bit vertex attribute at location 0. The sign bit stays clear.
   Even a 256 MiB part needs only 21 bits for the corner number. */
#ifndef PORT_VK_LIGHT_NUMBERS_H
#define PORT_VK_LIGHT_NUMBERS_H

#define PORT_VK_NUMBER_FORMAT 99   /* VK_FORMAT_R32_SINT */
enum
{
	PORT_VK_CORNER_NUMBER = (1 << 27) - 1,
	PORT_VK_CORNER_USE_W = 1 << 27,
	PORT_VK_CORNER_OUTSIDE = 1 << 28,
	PORT_VK_CORNER_FARTHEST = 1 << 29,
	PORT_VK_CORNER_FINISHED = 1 << 30
};

#endif
