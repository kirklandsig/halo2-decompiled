// @flags /O2 /GL-
// Havok transposes a 3x3 matrix and clears the fourth float of each destination column.
// The arrays named rows here correspond to the three columns of hkRotation.
class c_havok_transposed_matrix
{
public:
	float rows[3][4];

	void set_transpose(const c_havok_transposed_matrix &other);
};

// The source and destination must be distinct because each pair of writes still reads the source.
// @retail 0x2da7a0
void c_havok_transposed_matrix::set_transpose(const c_havok_transposed_matrix &other)
{
	rows[0][0] = other.rows[0][0];
	rows[1][1] = other.rows[1][1];
	rows[2][2] = other.rows[2][2];
	rows[0][3] = 0.0f;
	rows[1][3] = 0.0f;
	rows[2][3] = 0.0f;
	rows[0][1] = other.rows[1][0];
	rows[1][0] = other.rows[0][1];
	rows[0][2] = other.rows[2][0];
	rows[2][0] = other.rows[0][2];
	rows[1][2] = other.rows[2][1];
	rows[2][1] = other.rows[1][2];
}
