#ifndef WORD_HOLDER_2DF1F0_H
#define WORD_HOLDER_2DF1F0_H
// Havok (third-party physics library): a base holding one word at offset 8,
// read out by function_2df210 (src/unknown_2df1e0.cpp).

struct object_4802f8;

struct class_2df1f0
{
	char unknown0[8];
	long field_8;

	object_4802f8 *function_2df1f0();
	void function_2df200(long const *value);
	void function_2df210(long *value) const;
};

#endif
