// @flags /O2 /GL-
// Havok (third-party physics library): clearing eight words when given a
// place to clear.

struct s_havok_type_description_words
{
	long values[8];
};

// Clears the eight values of a type description, if there is one.
// @retail 0x2da010
void __cdecl havok_type_description_construct(s_havok_type_description_words *block)
{
	if (block)
	{
		block->values[0] = 0;
		block->values[1] = 0;
		block->values[2] = 0;
		block->values[3] = 0;
		block->values[4] = 0;
		block->values[5] = 0;
		block->values[6] = 0;
		block->values[7] = 0;
	}
}
