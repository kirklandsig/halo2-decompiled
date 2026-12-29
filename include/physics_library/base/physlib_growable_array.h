/* Physics arrays grow on demand. The high bit of capacity_and_flags marks storage
   owned by someone else. The remaining bits give the capacity in elements. */

#ifndef PHYSLIB_GROWABLE_ARRAY_H
#define PHYSLIB_GROWABLE_ARRAY_H
#include "physlib_referenced_objects.h"

/* Aliases for the array constants in physlib_referenced_objects.h. */
#define k_physlib_growable_capacity_mask k_physlib_array_capacity_mask
#define k_physlib_growable_unowned_flag k_physlib_array_unowned_flag
#define k_physlib_growable_array_tag k_physlib_array_block_tag

/* Both growth functions read the first three fields of any typed array through this view. */
struct s_physlib_growable_array
{
	void *data;
	long size; /* Number of live elements. */
	long capacity_and_flags;
};

/* Copy the live elements byte for byte into a new owned block, even if the capacity is unchanged.
   Capacity counts elements and must cover the live ones. Element size is in bytes.
   Release the old block only if the array owned it. */
void __cdecl physlib_array_set_capacity(void *array, long capacity, long element_size);

/* Move the live elements into a new block owned by the array.
   Its capacity is twice the current element count, or one if the array is empty. */
void __cdecl physlib_array_double_capacity(void *array, long element_size);

/* Macros keep the typed operations inline to match the original code. */
#define PHYSLIB_GROWABLE_ARRAY_MEMBERS(type) \
	type *data; \
	long size; \
	long capacity_and_flags; \
	PHYSLIB_GROWABLE_ARRAY_OPERATIONS(type)

/* Appending to a full array can invalidate references to its elements.
   Removal fills the gap with the last element, so the order can change. */
#define PHYSLIB_GROWABLE_ARRAY_OPERATIONS(type) \
	/* Reserve the next slot and leave its value for the caller to set. */ \
	__forceinline type &next_slot() \
	{ \
		if (size == (capacity_and_flags & k_physlib_array_capacity_mask)) \
		{ \
			physlib_array_double_capacity(this, sizeof(type)); \
		} \
		return data[size++]; \
	} \
		/* Append a copy of value. The array grows before the copy, so the source must survive reallocation. */ \
	__forceinline void append_copy(type const &value) \
	{ \
		if (size == (capacity_and_flags & k_physlib_array_capacity_mask)) \
		{ \
			physlib_array_double_capacity(this, sizeof(type)); \
		} \
		data[size] = value; \
		size++; \
	} \
		/* Reserve room for at least count elements. Any growth at least doubles the old capacity. */ \
	__forceinline void ensure_capacity(long count) \
	{ \
		long capacity = capacity_and_flags & k_physlib_array_capacity_mask; \
		if (capacity < count) \
		{ \
			capacity *= 2; \
			physlib_array_set_capacity(this, count >= capacity ? count : capacity, sizeof(type)); \
		} \
	} \
	/* Change the count without constructing or destroying elements. */ \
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

/* Declares the struct name, a growable array of type. This form also accepts an element by value.
   The struct has no constructor or destructor. Its user must set the three fields before the first
   operation and release the block if the array owns it. */
#define PHYSLIB_GROWABLE_ARRAY(name, type) \
	struct name \
	{ \
		PHYSLIB_GROWABLE_ARRAY_MEMBERS(type) \
		/* Append an element passed by value. The local copy survives reallocation of the array. */ \
		__forceinline void append(type value) \
		{ \
			if (size == (capacity_and_flags & k_physlib_array_capacity_mask)) \
			{ \
				physlib_array_double_capacity(this, sizeof(type)); \
			} \
			data[size] = value; \
			size++; \
		} \
	}

/* Declares the same kind of struct without append. Elements with 16-byte alignment cannot be passed
   by value. Use append_copy for these arrays. */
#define PHYSLIB_GROWABLE_ARRAY_ALIGNED(name, type) \
	struct name \
	{ \
		PHYSLIB_GROWABLE_ARRAY_MEMBERS(type) \
	}

#endif
