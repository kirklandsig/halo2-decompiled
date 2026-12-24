// Havok compares two 3x3 matrices within a tolerance. The result wrapper passes the answer
// back through a hidden pointer.
#ifndef HAVOK_MATRIX_COMPARE_H
#define HAVOK_MATRIX_COMPARE_H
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
