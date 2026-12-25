// port/compat/console_results/root_of_products.cpp: the root of a sum of products: the shared header's two sums and a
// float root, as port/compat/math.h reads them (include/real_math_types.h), in a file that takes such roots.

#include "../../../src/sound_speaker_gains.cpp"
#include <string.h>
#include "check.h"

/* sixteen reals, and what the console's compiler makes of the five roots
   below: every product and sum under a root unrounded, and a root's result
   unrounded until it is stored */
static unsigned long const port_roots[][21] =
{
	{ 0xbf758dc8, 0xbf77870c, 0x3db0c420, 0x3e8a2448, 0x3f51ef62, 0xbf466b6e, 0xbc06b280, 0x3dc60970,
	  0x3e44d020, 0x3f112068, 0xbf6b9838, 0x3ef9a704, 0x3f6e7e90, 0xbf5a4840, 0x3ecc65c0, 0xbda2a2a0,
	  0x3faeae84, 0x3fd94682, 0x3e5c7a8f, 0x3eaca7bb, 0x3f4ab4b3 },
	{ 0xbe540078, 0x3f6b465e, 0xbe404168, 0x3f67d0b4, 0x3f7cc368, 0x3ea7a11c, 0xbe1de8f0, 0xb91e2000,
	  0xbed9d1f4, 0xbe1d13a8, 0x3eb386c0, 0xbf307c0a, 0xbf528cd8, 0x3f349340, 0xbec0f5bc, 0xbf7c613e,
	  0x3f75e9db, 0x400a226c, 0x3ee7b039, 0xbf2bac37, 0x3f6c44f1 },
	{ 0xbd98ea60, 0xbed55260, 0x3e1578c8, 0x3f6caf8a, 0xbf7814ec, 0x3f0f3c12, 0xbeca7f8c, 0xbeb72850,
	  0x3f68f42e, 0x3dbfce60, 0x3eab46c0, 0x3ea0bb60, 0x3e7cc1a8, 0xbf2d70b8, 0x3f5bae4c, 0x3f08eb9e,
	  0x3ee53e9e, 0x40067f57, 0x3f870150, 0x3ea33afa, 0x3fb183eb },
	{ 0xbdafda80, 0x3ee71898, 0xbeac43b4, 0x3ed9c154, 0x3e1bc1a0, 0x3f05d91e, 0xbdea8b40, 0xbf168ba8,
	  0xbdb05420, 0x3eaffd18, 0x3d2c1c60, 0x3f3ed2b4, 0xbe5dfeb8, 0x3f59edd8, 0x3ef810bc, 0xbf36dbbc,
	  0x3f11c8fe, 0x3ffb5b65, 0x3f1af30b, 0x3f403238, 0x3f91b5cb },
	{ 0x3ebd9fa4, 0xbe996e64, 0xbe912cfc, 0x3f161610, 0x3f17dd64, 0xbf25d64e, 0xbf431524, 0xbe447978,
	  0x3f3fc4f2, 0x3ee4d6a4, 0x3d92c4b0, 0xbf012b00, 0xbe5d4c78, 0x3f3d70f0, 0x3f206d56, 0xbe834a9c,
	  0x3f0ded92, 0x40038530, 0x3f8af718, 0xbf033866, 0x3fa6094b },
	{ 0x3f2a2e1c, 0x3ec4dcb0, 0x3d67a460, 0x3f4a81c0, 0x3e867814, 0x3f572fd0, 0xbe6dc3d8, 0x3f1105b2,
	  0x3f268c90, 0xbf4e9de0, 0x3e708738, 0x3e635a48, 0xbf467fe6, 0x3e216a40, 0x3f473738, 0xbf50df1a,
	  0x3f4520d4, 0x400a5eb7, 0x3f64b2fd, 0x3e4caba5, 0x3fa1c4f9 },
	{ 0xbee4ece0, 0x3f0f5eea, 0x3eec14e0, 0xbe7ca928, 0xbf23e9aa, 0xbedf2518, 0x3f433520, 0xbe5d35d0,
	  0x3f0cf658, 0x3edf09ec, 0xbf51a892, 0x3ef392dc, 0x3f2f43fc, 0x3df365c0, 0xbf12bffe, 0x3f4e88e4,
	  0x3f5a2708, 0x3ff13264, 0x3f770d53, 0x3ec359c9, 0x3fb83507 },
	{ 0xbe4ccf58, 0xbf17037c, 0x3eb72808, 0x3f2443f6, 0x3f7ff64a, 0xbf7e1b60, 0x3ea1ee3c, 0xbf74c5d4,
	  0xbe97a774, 0xbf480a2c, 0x3cb66ec0, 0x3f531f90, 0x3f78c284, 0xbec82d30, 0xbea43c98, 0x3f5c24a8,
	  0x3f37e256, 0x3fdafadb, 0x3f865e29, 0x3f51473e, 0x3f7468d8 }
};

/* A sum that PORT_ROUNDED stores ahead of its root is rounded, and so is each
   of its steps (sound_get_position_gain has the console's one such root of a length). It has
   a function of its own: beside the roots above its products would be theirs. */
static __declspec(noinline) bool port_stored_sum_differs(real const *in)
{
	real volatile first = in[0] * in[0], second = in[1] * in[1], third = in[2] * in[2];
	real volatile both = first + second;
	real volatile all = both + third;
	real sum = PORT_ROUNDED(length_sq3f((vector3f const *)in));
	real root = (real)sqrt(sum), plain = (real)(sqrt)((double)all);
	return memcmp(&root, &plain, 4) != 0;
}

static void port_test(void)
{
	int wrong = 0, rounded_wrong = 0;

	for (int i = 0; i < 8; i++)
	{
		real in[16], out[5];

		memcpy(in, port_roots[i], sizeof(in));
		out[0] = (real)sqrt(length_sq3f((vector3f const *)in));
		out[1] = (real)sqrt(dot3f((vector3f const *)in, (vector3f const *)(in + 3)) + 4.0f);
		out[2] = sqrtf(length_sq3f((vector3f const *)(in + 6)));
		out[3] = sqrtf(in[9] * in[10] + 1.0f) * in[11];
		out[4] = 1.0f / sqrtf(in[12] * in[12] + in[13] * in[13]);
		wrong += memcmp(out, &port_roots[i][16], sizeof(out)) != 0;

		rounded_wrong += port_stored_sum_differs(in);
	}
	printf("%d of 8 rows of roots otherwise than the console's\n", wrong);
	port_check(!wrong, "the root of a sum of products");
	port_check(!rounded_wrong, "a stored sum is rounded before its root");
}
