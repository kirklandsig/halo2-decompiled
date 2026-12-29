/* Orders for _mm_shuffle_ps, which rearranges the four lanes of a vector. The searches between convex shapes share
   them. */

#ifndef PHYSLIB_SHUFFLE_ORDERS_H
#define PHYSLIB_SHUFFLE_ORDERS_H

/* A splat puts one coordinate into all four lanes. The other two move x, y and z round by one or two places, as a
   cross product needs it, and leave the fourth lane alone. */
enum
{
	k_shuffle_splat_x = 0x00,
	k_shuffle_splat_y = 0x55,
	k_shuffle_splat_z = 0xaa,
	k_shuffle_yzx = 0xc9,
	k_shuffle_zxy = 0xd2
};

#endif
