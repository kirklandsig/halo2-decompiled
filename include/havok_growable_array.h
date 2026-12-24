// Physics arrays grow on demand. The high bit of capacity_and_flags marks storage
// owned by someone else. The remaining bits give the capacity in elements.
#ifndef HAVOK_GROWABLE_ARRAY_H
#define HAVOK_GROWABLE_ARRAY_H
#include "havok_referenced_objects.h"

struct s_havok_growable_array
{
	void *data;
	long size;
	long capacity_and_flags;
};

void __cdecl havok_memory_copy_bytes(void *destination, void const *source, long count);

// Capacity counts elements and element_size counts bytes.
void __cdecl havok_array_set_capacity(void *array, long capacity, long element_size);

// The new capacity is twice the current element count, or one if the array is empty.
void __cdecl havok_array_double_capacity(void *array, long element_size);

// Macros keep the typed operations inline to match the original code.
#define ELEMENTS_2D91D0_MEMBERS(type) \
	type *data; \
	long size; \
	long capacity_and_flags; \
	ELEMENTS_2D91D0_OPERATIONS(type)

// Appending to a full array can invalidate references to its elements.
// Removal fills the gap with the last element, so the order can change.
#define ELEMENTS_2D91D0_OPERATIONS(type) \
	/* Reserve the next slot and leave its value for the caller to set. */ \
	__forceinline type &next_slot() \
	{ \
		if (size == (capacity_and_flags & 0x7fffffff)) \
		{ \
			havok_array_double_capacity(this, sizeof(type)); \
		} \
		return data[size++]; \
	} \
	/* Growth happens before the copy, so the source must survive reallocation. */ \
	__forceinline void append_copy(type const &value) \
	{ \
		if (size == (capacity_and_flags & 0x7fffffff)) \
		{ \
			havok_array_double_capacity(this, sizeof(type)); \
		} \
		data[size] = value; \
		size++; \
	} \
	/* When growth is needed, reserve at least twice the old capacity. */ \
	__forceinline void ensure_capacity(long count) \
	{ \
		long capacity = capacity_and_flags & 0x7fffffff; \
		if (capacity < count) \
		{ \
			capacity *= 2; \
			havok_array_set_capacity(this, count >= capacity ? count : capacity, sizeof(type)); \
		} \
	} \
	__forceinline void resize(long count) \
	{ \
		ensure_capacity(count); \
		size = count; \
	} \
	__forceinline type &operator[](long index) { return data[index]; } \
	__forceinline type const &operator[](long index) const { return data[index]; } \
	__forceinline void remove_at(long index) \
	{ \
		size--; \
		(*this)[index] = (*this)[size]; \
	}

// This form also accepts an element by value.
#define ELEMENTS_2D91D0(name, type) \
	struct name \
	{ \
		ELEMENTS_2D91D0_MEMBERS(type) \
		/* The local copy survives reallocation of the array. */ \
		__forceinline void append(type value) \
		{ \
			if (size == (capacity_and_flags & 0x7fffffff)) \
			{ \
				havok_array_double_capacity(this, sizeof(type)); \
			} \
			data[size] = value; \
			size++; \
		} \
	}

// Elements with 16-byte alignment cannot be passed by value. Use append_copy for these arrays.
#define ELEMENTS_2D91D0_ALIGNED(name, type) \
	struct name \
	{ \
		ELEMENTS_2D91D0_MEMBERS(type) \
	}

#endif
