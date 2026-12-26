#ifndef HAVOK_MATRIX_TRANSPOSE_H
#define HAVOK_MATRIX_TRANSPOSE_H

class c_havok_transposed_matrix
{
public:
	float columns[3][4];

	void set_transpose(const c_havok_transposed_matrix &other);
};

#endif
