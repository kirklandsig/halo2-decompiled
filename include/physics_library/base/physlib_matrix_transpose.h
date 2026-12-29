/* The physics library turns a 3x3 matrix around by exchanging its rows and columns. */

#ifndef PHYSLIB_MATRIX_TRANSPOSE_H
#define PHYSLIB_MATRIX_TRANSPOSE_H

class c_physlib_transposed_matrix
{
public:
	float columns[3][4];

	/* Stores the transpose of other and clears the fourth float of each column. The two matrices must be
	   distinct, because the function writes some values before it has read their counterparts. */
	void set_transpose(const c_physlib_transposed_matrix &other);
};

#endif
