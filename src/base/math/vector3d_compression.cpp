// @flags /O2 /Ob1 /arch:SSE /Gr
/* Packs a unit vector into 32 bits and unpacks it again. The directions in which sounds point are stored
   this way. i takes the low 11 bits, j the next 11 and k the top 10. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "vector3d_compression.h"
#include "vector_magnitudes.h"
#include "value_limits.h"

#define k_compressed_vector_ij_bits 11
#define k_compressed_vector_j_shift 11
#define k_compressed_vector_k_shift 22
#define k_compressed_vector_ij_mask 0x7ff
#define k_compressed_vector_ij_maximum 0x7ff
#define k_compressed_vector_k_maximum 0x3ff

/* Rounds a real value to an integer using the current floating point rounding mode.
   A cast always rounds toward zero. */
static __forceinline long float_to_int_current_rounding_mode(real value)
{
	long result;

	__asm
	{
		fld value
		fistp result
	}
	return result;
}

/* Maps the interval from minimum to maximum onto the integers from 0 to maximum_value. */
static inline long quantize_real(real value, real minimum, real maximum, long maximum_value)
{
	return float_to_int_current_rounding_mode((value - minimum) * ((real)maximum_value / (maximum - minimum)));
}

/* Reverses the mapping in quantize_real and recovers both endpoints exactly. Nothing calls this function.
   vector3d_decompress uses vector3d_dequantize_component below, which gives the same result. */
static inline real dequantize_real(long value, real minimum, real maximum, long maximum_value)
{
	if (value == 0)
	{
		return minimum;
	}
	if (value >= maximum_value)
	{
		return maximum;
	}
	return ((real)value * maximum + (real)(maximum_value - value) * minimum) * (1.0f / maximum_value);
}

// Packs the vector. Components outside -1..1 are clamped first.
// @retail 0x188dd0
dword vector3d_compress(vector3f const *vector)
{
	real k = PIN(vector->k, -1.0f, 1.0f);
	real j = PIN(vector->j, -1.0f, 1.0f);
	real i = PIN(vector->i, -1.0f, 1.0f);
	long quantized_k = quantize_real(k, -1.0f, 1.0f, k_compressed_vector_k_maximum);
	long quantized_j = quantize_real(j, -1.0f, 1.0f, k_compressed_vector_ij_maximum);
	long quantized_i = quantize_real(i, -1.0f, 1.0f, k_compressed_vector_ij_maximum);

	return (((quantized_k << k_compressed_vector_ij_bits) | quantized_j) << k_compressed_vector_ij_bits) | quantized_i;
}

/* Converts a stored integer back to a vector component between minimum and maximum.
   This version of dequantize_real uses a single return to match the original's code. */
__forceinline real vector3d_dequantize_component(long value, real minimum, real maximum, long maximum_value)
{
	real result;

	if (value == 0)
		result = minimum;
	else if (value >= maximum_value)
		result = maximum;
	else
		result = ((real)value * maximum + (real)(maximum_value - value) * minimum) * (1.0f / maximum_value);
	return result;
}

// Unpacks a vector and makes it unit length again, because the rounding changes its length.
// @retail 0x188ea0
vector3f *vector3d_decompress(dword compressed, vector3f *vector)
{
	vector->i = vector3d_dequantize_component(compressed & k_compressed_vector_ij_mask,
		-1.0f, 1.0f, k_compressed_vector_ij_maximum);
	vector->j = vector3d_dequantize_component((compressed >> k_compressed_vector_j_shift) & k_compressed_vector_ij_mask,
		-1.0f, 1.0f, k_compressed_vector_ij_maximum);
	vector->k = vector3d_dequantize_component(compressed >> k_compressed_vector_k_shift,
		-1.0f, 1.0f, k_compressed_vector_k_maximum);
	vector3f_normalize_get_length(vector);
	return vector;
}
