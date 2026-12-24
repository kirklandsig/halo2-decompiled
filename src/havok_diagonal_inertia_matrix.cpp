// @flags /O2 /GL-
// The solver uses 128 bytes per motion record. The body stores inverse moments of inertia, so the
// diagonal of its 3 by 3 inertia matrix contains their reciprocals.
#include "havok_diagonal_motion.h"
#include <xmmintrin.h>

// @retail 0x31aac0
long c_motion_dispatch::output_size()
{
    return 0x80;
}

// The third component passes through an integer to match the original's code.
// @retail 0x31aad0
void c_havok_diagonal_inertia_motion::inertia(__m128 *rows) const
{
    float x = 1.0f / diagonal[0];
    float y = 1.0f / diagonal[1];
    float z = 1.0f / diagonal[2];
    int z_bits = *(int *)&z;
    float *first_row = (float *)&rows[0];
    float *second_row = (float *)&rows[1];
    float *third_row = (float *)&rows[2];
    __m128 zero = _mm_setzero_ps();
    _mm_store_ps((float *)&rows[0], zero);
    _mm_store_ps((float *)&rows[1], zero);
    _mm_store_ps((float *)&rows[2], zero);
    first_row[0] = x;
    second_row[1] = y;
    *(float *)&third_row[2] = *(float *)&z_bits;
}
