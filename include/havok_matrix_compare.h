#ifndef MATRIX_COMPARE_2DA7F0_H
#define MATRIX_COMPARE_2DA7F0_H
// Havok (third-party physics library): a yes-or-no result returned through a
// hidden pointer, and the comparison of two 3x3 matrices of SSE columns
// within a tolerance (0x2da7f0).
#include <xmmintrin.h>

struct s_havok_matrix_comparison_result
{
    bool value;

    s_havok_matrix_comparison_result(bool value_)
    {
        value = value_;
    }
};

struct s_havok_comparable_matrix
{
    __m128 column[3];

    s_havok_matrix_comparison_result equal_within(s_havok_comparable_matrix const &other, float tolerance) const;
};

#endif
