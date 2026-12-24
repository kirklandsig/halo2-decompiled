// @flags /O2 /GL-
// Havok (third-party physics library): keeping a copy of a string once: a
// string already kept is left alone; otherwise it is recorded, and copied,
// with its length rounded up to whole words, after a three-word header in a
// growable block of bytes.
#include "havok_growable_array.h"
#include "havok_string_operations.h"

struct s_havok_kept_label
{
	char const *text;
	char const *key;
};

ELEMENTS_2D91D0(s_havok_labels, s_havok_kept_label);
ELEMENTS_2D91D0(s_havok_bytes, char);

// the header before each copy
struct s_havok_label_record
{
	long field_0;
	char const *text;
	unsigned int size;
};

// room for `count` more bytes at the end of the block, and where they start
inline char *havok_byte_array_append_space(s_havok_bytes &bytes, long count)
{
	long offset = bytes.size;
	bytes.ensure_capacity(offset + count);
	char *start = bytes.data + offset;
	bytes.size = offset + count;
	return start;
}

class c_havok_timing_label_store
{
public:
	s_havok_labels names;
	s_havok_bytes bytes;

	void havok_timing_keep_label(char const *text, unsigned int length);
};

// Copies a string into the block, unless the same string is kept already.
// @retail 0x2d89d0
void c_havok_timing_label_store::havok_timing_keep_label(char const *text, unsigned int length)
{
	for (int i = names.size - 1; i >= 0; i--)
	{
		if (text == names.data[i].key)
		{
			return;
		}
	}
	s_havok_kept_label name;
	name.text = text;
	name.key = text;
	names.append(name);
	if (length == 0)
	{
		length = havok_string_get_length(text) + 1;
	}
	unsigned int size = ((length - 1) & ~3) + 4;
	s_havok_label_record *copy = (s_havok_label_record *)havok_byte_array_append_space(bytes, size + sizeof(s_havok_label_record));
	copy->field_0 = 0;
	copy->text = text;
	copy->size = size;
	havok_memory_copy_bytes(copy + 1, text, size);
}
