// @flags /O2 /GL-
// The timing recorder stores one copy of each label per source address.
// Each copy follows a three-word header containing zero, the original label address
// and the padded byte count. Saved marks still contain the original addresses.
#include "havok_timing_label_store.h"
#include "havok_string_operations.h"
#include "havok_memory_copy.h"

struct s_havok_label_record
{
	long zero_word;  // The recorder never reads this word.
	char const *text;
	unsigned int size;
};

inline char *havok_byte_array_append_space(s_havok_bytes &bytes, long count)
{
	long offset = bytes.size;
	bytes.ensure_capacity(offset + count);
	char *start = bytes.data + offset;
	bytes.size = offset + count;
	return start;
}

// Copies the label unless the recorder already has a label from this address.
// With zero length, the recorder measures the string through its terminating null.
// An explicit length can cover two adjacent strings.
// The copy reads the full length rounded up to a multiple of four bytes.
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
	unsigned int padded_size = ((length - 1) & ~3) + 4;
	s_havok_label_record *copy = (s_havok_label_record *)havok_byte_array_append_space(
		bytes, padded_size + sizeof(s_havok_label_record));
	copy->zero_word = 0;
	copy->text = text;
	copy->size = padded_size;
	havok_memory_copy_bytes(copy + 1, text, padded_size);
}
