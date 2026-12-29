// Check the product of two rotations and the effect of a unit rotation on a vector. Compare the four quaternion
// components and the three spatial components with the console.
// @with src/physics_library/base/physlib_quaternion_rotation.cpp

#include "../../../include/base/base_definitions.h"
#include "../../../src/physics_library/base/physlib_quaternion_product.cpp"
#include <string.h>
#include "check.h"

/* Each row holds the two factors, a vector and the unit quaternion that turns it, then
   the console's product and the three spatial components of the rotated vector.
   To get the scalar part of the product, the console multiplies the two scalar parts and subtracts
   the dot product of the two vector parts before rounding. To turn the vector, it rounds 2w^2 - 1
   once. Here w is the scalar part of the unit quaternion. */
static struct
{
	unsigned long first[4], second[4], vector[4], rotation[4], expected[7];
} const port_turns[] =
{
	{ { 0x3ea7c46a, 0xbe4efbf9, 0x401403e4, 0xbfae172b },
	  { 0x3e635723, 0x3ff62295, 0xc0a319dc, 0x40cd5809 },
	  { 0xbfb7a902, 0xbf3cc49d, 0x402dd6c9, 0xc025dca4 },
	  { 0xbf17a0f8, 0xbe46d0fe, 0x3e9d727d, 0xbf380e78 },
	  { 0xbfcee218, 0xbfdd4b96, 0x41b39582, 0x40581222, 0xbfe41b67, 0xc01a7c3e, 0x3f7d2b59 } },
	{ { 0x40a7c221, 0x3f8003df, 0x3e15a8d1, 0x3f5de9b7 },
	  { 0x3ebc6ba6, 0xbe488726, 0xc018bc54, 0x3fcddc01 },
	  { 0xc0b8add0, 0x3ee81b5b, 0x3f03284d, 0x3e593f88 },
	  { 0x3ddde40b, 0x3f374ccb, 0x3dabad1c, 0xbf2f3c29 },
	  { 0x40cc8c8c, 0x41600ea0, 0xc04e9d33, 0x3c1bbca1, 0xbe1288bc, 0x3eae6f8e, 0xc0b99879 } },
	{ { 0x3fbef469, 0xc03b09d2, 0xbff0dea7, 0x3ed65068 },
	  { 0x3ef0c6ea, 0xbf1e2b75, 0x3f8f8ce6, 0xbebaf8ce },
	  { 0xbe0b5190, 0x40682985, 0x3ea4eb1b, 0x3fcdd5f1 },
	  { 0xbec2b3f4, 0xbf3072a1, 0xbf0af27b, 0xbe95e9fc },
	  { 0xc0993857, 0xbfdfecc7, 0x3fcdfba4, 0xbf0cb6a9, 0x3f8ae058, 0x3efdd7d7, 0x405c63bd } },
	{ { 0xbfcb3675, 0xbeb22da7, 0x3e134c2d, 0xbe3fffc7 },
	  { 0xbe86ea8a, 0x3e0c69ff, 0xbf4b4b41, 0xbf473421 },
	  { 0x3e9b8944, 0x3f04d943, 0x3f9814c9, 0xbe621bb8 },
	  { 0x3dbe9337, 0x3f1ef393, 0x3d994447, 0xbf465534 },
	  { 0x3fc54d02, 0xbf86db02, 0xbe8b7c76, 0xbde24b77, 0xbf70b33d, 0x3f4926b4, 0x3f05772b } },
	{ { 0x3f2df4bc, 0xbe325a1b, 0xc0f16056, 0xbe79166d },
	  { 0x3f9191b5, 0xbe7744f7, 0xbe2e048e, 0xbfca3f8b },
	  { 0xbe4f35d4, 0x4054333f, 0xbe5817bb, 0xc051b466 },
	  { 0xbefed6df, 0x3eda4623, 0x3ef36508, 0xbf164372 },
	  { 0xc049191f, 0xc1021022, 0x413fe67c, 0xbfdb2e2f, 0x3f1c82d8, 0x3ed255dc, 0x404fbdfc } },
	{ { 0x3eca1f92, 0xbe1543e3, 0xbf974fe0, 0x3f5f8b09 },
	  { 0xbf525733, 0xc058a7a6, 0xbf05253f, 0x4014878f },
	  { 0x402feaf9, 0x3f2b2bd6, 0x406e8e94, 0x3fa23cd2 },
	  { 0x3d9cf64a, 0x3d922dfd, 0x3e8bd194, 0xbf74ce46 },
	  { 0xc06e8b40, 0xc00788c4, 0xc094ebaa, 0x3f9f0e2a, 0x4014202f, 0xbe1c7798, 0x40820c88 } }
};

static void port_test(void)
{
	int const rows = NUMBEROF(port_turns);
	int wrong = 0;

	for (int i = 0; i < rows; i++)
	{
		__attribute__((aligned(16))) c_physlib_rotation_quaternion first, second, product;
		__attribute__((aligned(16))) s_physlib_quaternion rotation;
		__attribute__((aligned(16))) s_physlib_quaternion_rotated_vector vector, rotated;
		float out[7];

		memcpy(&first, port_turns[i].first, sizeof(first));
		memcpy(&second, port_turns[i].second, sizeof(second));
		product.physlib_quaternion_multiply(first, second);
		memcpy(out, &product, sizeof(product));

		memcpy(&rotation, port_turns[i].rotation, sizeof(rotation));
		memcpy(&vector, port_turns[i].vector, sizeof(vector));
		rotated.physlib_quaternion_rotate_vector(rotation, vector);
		memcpy(out + 4, &rotated, 3 * sizeof(float));

		wrong += memcmp(out, port_turns[i].expected, sizeof(out)) != 0;
	}
	printf("%d of %d rows of rotations otherwise than the console's\n", wrong, rows);
	port_check(!wrong, "a rotation's product and a vector it turns");
}
