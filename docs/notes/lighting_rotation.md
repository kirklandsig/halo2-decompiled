# Rotating directional lighting

`spherical_harmonics_rotate` takes the result first, then the rotation, coefficients and order.
The renderer calls it separately for red, green and blue. Each coefficient weights a
function of direction. Functions of the same degree form a band. The order counts
the bands, including the constant band of degree 0. The constant coefficient
at index 0 survives unchanged. The remaining coefficients mix only within their band.

| Band | Indices | Matrix | When applied |
| --- | --- | --- | --- |
| 1 | 1 to 3 | 3 by 3 | Always |
| 2 | 4 to 8 | 5 by 5 | Order above 2 |
| 3 | 9 to 15 | 7 by 7 | Order above 3 |

The renderer uses order 3, which takes nine values per color. Even at order 1, the input and output each
need room for four values. Orders above 4 use the same 16 values as order 4.

Read the forward, left and up axes as nine successive values `r0` through `r8`. Band 1
uses the order -y, z, -x from `spherical_harmonics_evaluate_direction`. Its matrix has
these rows.

```
 r4  -r7   r1
-r5   r8  -r2
 r3  -r6   r0
```

The next two matrices use quadratic and cubic terms. The same 49 slots hold each matrix in turn.
`square_matrix_multiply_vector` adds up each row's dot product in the output itself. Keep the
output separate from the input or the rows will read values already overwritten.

[matrix4x3.cpp](../../src/base/math/matrix4x3.cpp) · [spherical_harmonics.cpp](../../src/rendering/spherical_harmonics.cpp)
