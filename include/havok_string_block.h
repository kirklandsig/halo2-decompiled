// This part of the shared string header records the length used to free the allocation.
#ifndef HAVOK_STRING_BLOCK_H
#define HAVOK_STRING_BLOCK_H
class c_havok_string_block
{
public:
	long field_0;
	long length;

	void release();
};

#endif
