// @flags /O2 /GL-
// The inertia tensors are stored by column. Each addition includes the fourth float of the column.
#include <xmmintrin.h>

class c_havok_matrix_sum
{
public:
	__m128 rows[3];

	void add(const c_havok_matrix_sum &other);
};

// @retail 0x2da880
void c_havok_matrix_sum::add(const c_havok_matrix_sum &other)
{
	rows[0] = _mm_add_ps(rows[0], other.rows[0]);
	rows[1] = _mm_add_ps(rows[1], other.rows[1]);
	rows[2] = _mm_add_ps(rows[2], other.rows[2]);
}
