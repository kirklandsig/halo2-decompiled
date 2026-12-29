/* Provide the MMX type and five intrinsics used by physlib_sweep_box_slots.cpp
   to shift 16-bit box endpoint indices when boxes enter or leave the sweep.
   The game accesses the vector through m64_u16 and m64_i32 members.
   Plain C operations on those elements avoid the MMX registers. */

#ifndef PORT_MMINTRIN_H
#define PORT_MMINTRIN_H

/* The vector type: 8 bytes, readable as four 16-bit or two 32-bit
   elements. */
union __attribute__((aligned(8))) __m64
{
	unsigned short m64_u16[4];
	int m64_i32[2];
};
typedef union __m64 __m64;

/* Add and subtract the four 16-bit elements, wrapping around. */
static inline __m64 _m_paddw(__m64 a, __m64 b)
{
	for (int i = 0; i < 4; i++)
		a.m64_u16[i] = (unsigned short)(a.m64_u16[i] + b.m64_u16[i]);
	return a;
}
static inline __m64 _m_psubw(__m64 a, __m64 b)
{
	for (int i = 0; i < 4; i++)
		a.m64_u16[i] = (unsigned short)(a.m64_u16[i] - b.m64_u16[i]);
	return a;
}

/* All ones in each 16-bit element where a's is greater than b's, both read
   as signed. */
static inline __m64 _m_pcmpgtw(__m64 a, __m64 b)
{
	for (int i = 0; i < 4; i++)
		a.m64_u16[i] = (short)a.m64_u16[i] > (short)b.m64_u16[i] ? 0xffff : 0;
	return a;
}

/* Bitwise and of the 64 bits. */
static inline __m64 _m_pand(__m64 a, __m64 b)
{
	a.m64_i32[0] &= b.m64_i32[0];
	a.m64_i32[1] &= b.m64_i32[1];
	return a;
}

/* Marks the end of MMX use before x87 code runs. These intrinsics
   never use the MMX registers, so there is nothing to clear. */
static inline void _m_empty(void)
{
}

#endif /* PORT_MMINTRIN_H */
