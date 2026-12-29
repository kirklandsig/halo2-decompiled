// Check conversion of a rotation matrix to a quaternion. The console keeps the trace, square root
// and scale unrounded until it stores the four quaternion components.

#include "../../../src/physics_library/base/physlib_quaternion_from_rotation.cpp"
#include <string.h>
#include "check.h"

/* Each row holds 16 input floats and four expected quaternions. The first three matrices use the
   first 12 inputs. The fourth uses the last 12. Each matrix has three columns of four floats. */
static unsigned long const port_matrices[][32] =
{
	{ 0x3e05391c, 0x400b0c42, 0xbee8f7b1, 0xbf7ef29b, 0xbe189a04, 0xc08a33e4, 0x3ef73f48, 0x3eb31970,
	  0x3fe57ff1, 0x3fe7f7d3, 0xc07e61b4, 0xbeec42e2, 0xbe498b83, 0x3f2ce1b0, 0xbe96b994, 0x3e4fc291,
	  0x3fc4778a, 0x3ea8c116, 0x3e5f26f2, 0xbe5db779, 0x3f376673, 0x3db4c70b, 0x3d6f0d15, 0xbd6d836e,
	  0xbcddb779, 0x3d3b775f, 0x3d419c0d, 0x3fc4778a, 0xbf00704a, 0xbd9632a2, 0xbf28d06f, 0x3f144af9 },
	{ 0xc076715a, 0x3f92af19, 0x3e03f58a, 0x40cd601d, 0xbf747a17, 0xc02ad1b0, 0xbf1f9835, 0x3e6dd726,
	  0xc0f50258, 0x40d4ef13, 0x3e137834, 0x3ff1574c, 0xc074fabe, 0xbe8560e3, 0xbf644029, 0x3f3e042f,
	  0xbfae074d, 0x3f8b6c21, 0x3fb12c8d, 0x3ec248b1, 0xbeb1ec6a, 0x3e8e8af6, 0x3f2d4ba4, 0x3dc6a1dc,
	  0xbe283f4e, 0xbe33fca7, 0x3d4248b1, 0x3fb12c8d, 0x3d0b9356, 0xbe8a34b3, 0x3ed71c7e, 0x3f3defc2 },
	{ 0xc0af67e9, 0xbe5bb4c1, 0xbf4beeb2, 0x3e1e756e, 0xc0dfe279, 0xbf892c4b, 0xbee45671, 0xc0d036ab,
	  0x40d5170e, 0x3f073d23, 0xbf219e05, 0xbe624785, 0xbed34648, 0xbf9e10e7, 0x3f9cc00d, 0x3ee39b9c,
	  0x3f8e9c33, 0x3c802320, 0x3fa8611f, 0x3fa4f9a3, 0x3e8e357f, 0x3b7f8db1, 0x3f28daba, 0x3ea482d3,
	  0xbcae5c10, 0x3e26ca8b, 0x3e17b77e, 0x3fb71808, 0x3f56ab5c, 0x3ed53889, 0xbd831017, 0x3d384386 },
	{ 0x3e46c4c8, 0x3e3b0538, 0xc02e0b2b, 0x3e619a90, 0x40c67b2c, 0xc0972bb7, 0xbf57a1fe, 0x3f36a001,
	  0x3fe66615, 0x3eadca02, 0x3e7ffb25, 0x3e287b8f, 0xbeda1623, 0xbf02d9bb, 0xc07c6142, 0xbf56f0da,
	  0xbe43cefd, 0xbdd63166, 0x3f99ddaa, 0xbfa040d4, 0xbd3a3a4b, 0xbccbb66b, 0x3f21c825, 0xbe98697f,
	  0xbcf39f2f, 0x3de8ec91, 0xbe1b20d1, 0x3f9ef300, 0x3d97b440, 0x3d25fa69, 0xbf228bb1, 0x3f246693 },
	{ 0xbf672ff6, 0xbfb98880, 0xc0eb72f4, 0x3e7a3782, 0x3ea7ec2e, 0xbefab7f2, 0xc0dfa2da, 0x3e717b27,
	  0x401d976c, 0x3eab7db2, 0x3f59b796, 0xbfa15b68, 0x4013124e, 0x3ef3a35e, 0xc0934bc7, 0xbea26be7,
	  0xbfadf90c, 0xbfec7547, 0x3f6683ae, 0xbefcaaf0, 0xbe8a7106, 0xbebc2a44, 0x3f10d696, 0xbdc9106c,
	  0xbe8221db, 0x3eae7e6a, 0xbd7caaf0, 0x3f6683ae, 0x3dcb98dc, 0x3f9ebf3b, 0x3d88e2f0, 0x3eef9d2e },
	{ 0xbf4f5175, 0x3e142698, 0xbe994e0c, 0xbf3fb443, 0xc097dd81, 0x3e0db8fe, 0x3f368107, 0xbfc5301c,
	  0x40835312, 0x3e174032, 0xc0adfb57, 0xbe9e4f12, 0x3f1be2c8, 0x3ee455d2, 0x3e45a79b, 0x3f4474c5,
	  0xbf58b77b, 0x3fadec9d, 0x3e222483, 0x3f4f667b, 0xbe5b9951, 0x3f2ba43d, 0x3d244c8c, 0x3e522899,
	  0x3c54f8cd, 0x3dcf667b, 0x3de65881, 0x3fadec9d, 0x3f7727b2, 0x3e8c9c8d, 0x3daf3ffa, 0xbec2fd60 }
};

/* Convert three columns of four floats and copy the four quaternion components to the result. */
static void port_convert_matrix(float const *elements, float *result)
{
	__attribute__((aligned(16))) s_physlib_rotation matrix;
	__attribute__((aligned(16))) c_component_rotation quaternion;

	memcpy(&matrix, elements, sizeof(matrix));
	quaternion.set(matrix);
	memcpy(result, &quaternion, sizeof(quaternion));
}

static void port_test(void)
{
	int const rows = NUMBEROF(port_matrices);
	int wrong = 0;

	for (int n = 0; n < rows; n++)
	{
		float in[16], elements[12], out[16];
		unsigned int word;

		memcpy(in, port_matrices[n], sizeof(in));
		port_convert_matrix(in, out);

		for (int i = 0; i < NUMBEROF(elements); i++)
			elements[i] = in[i] * 0.125f;
		port_convert_matrix(elements, out + 4);

		/* Keep the scaled off-diagonal entries and restore the original diagonal magnitudes. Their sum, the trace,
		   is then positive, so the game takes its first path and starts from the scalar part. */
		for (int i = 0; i < NUMBEROF(elements); i += k_physlib_rotation_diagonal_stride)
			elements[i] = in[i] < 0.0f ? 0.0f - in[i] : in[i];
		port_convert_matrix(elements, out + 8);

		/* Build the fourth matrix from the last 12 inputs, with one diagonal entry raised. If the trace
		   is not positive, the game starts from the largest diagonal entry. Choose an axis from the bits
		   of input 12, skipping the lowest three bits. Raise its diagonal entry by two
		   and lower the other two by one. */
		for (int i = 0; i < NUMBEROF(elements); i++)
			elements[i] = in[i + 4] * 0.25f;
		memcpy(&word, &in[12], sizeof(word));
		int const axis = (word >> 3) % k_physlib_matrix_columns;
		elements[axis * k_physlib_rotation_diagonal_stride] += 3.0f;
		for (int i = 0; i < NUMBEROF(elements); i += k_physlib_rotation_diagonal_stride)
			elements[i] -= 1.0f;
		port_convert_matrix(elements, out + 12);

		wrong += memcmp(out, &port_matrices[n][NUMBEROF(in)], sizeof(out)) != 0;
	}
	printf("%d of %d rows of rotations from a matrix otherwise than the console's\n", wrong, rows);
	port_check(!wrong, "a rotation set from a matrix");
}
