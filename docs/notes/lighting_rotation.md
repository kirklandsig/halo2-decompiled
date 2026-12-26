# Rotating directional lighting

`spherical_harmonics_rotate` takes the result first, then the rotation, coefficients and order.
Each colour rotates separately. The constant coefficient at index 0 survives unchanged. The
remaining coefficients mix only with others of the same band.

| Band | Indices | Matrix | When applied |
| --- | --- | --- | --- |
| 1 | 1 to 3 | 3 by 3 | Always |
| 2 | 4 to 8 | 5 by 5 | Order above 2 |
| 3 | 9 to 15 | 7 by 7 | Order above 3 |

Order 3 therefore takes nine values per colour. Even at order 1, the input and output each
need room for four values. Orders above 4 use the same 16 values as order 4.

Read the rotation as nine successive values `r0` through `r8`. The first band uses these rows in
the basis of `spherical_harmonics_evaluate_direction`.

```
 r4  -r7   r1
-r5   r8  -r2
 r3  -r6   r0
```

The next two matrices use quadratic and cubic terms. The same 49 slots hold each matrix in turn.
`square_matrix_multiply_vector` writes one row's dot product before reading the next row. Keep
the output separate from the input or later rows will read values already rotated.

[matrix4x3.cpp](../../src/matrix4x3.cpp) · [spherical_harmonics.cpp](../../src/spherical_harmonics.cpp)
