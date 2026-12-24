// @flags /O2 /GL-
// Havok initializes the eight fields of a type description before a descriptor exports its values.
// The export leaves the declared item list and count untouched, so both keep their zero defaults.

struct s_havok_type_description_words
{
	long values[8];
};

// The callback accepts a null pointer when there is no record to initialize.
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
