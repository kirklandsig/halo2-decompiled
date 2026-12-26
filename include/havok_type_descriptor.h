/* A Havok type descriptor links an object's creation record to the callbacks that read and write it. Each
   descriptor is reference counted and points to its parent for inherited fields. */

#ifndef HAVOK_TYPE_DESCRIPTOR_H
#define HAVOK_TYPE_DESCRIPTOR_H

#include "havok_shared_deactivator.h"
#include "layout_checks.h"

enum { k_havok_type_descriptor_tag = 0x19 };

enum { k_havok_descriptor_callback_count = 6 };

typedef void (__cdecl *descriptor_callback)();

/* These eight fields describe a type without the reference count or allocation size of a live descriptor.
   declared_items and members are array addresses. Their counts cover only this type's own declarations. */
struct s_havok_type_descriptor_settings
{
	long type_name; // Address of the name, or zero.
	descriptor_callback const *callbacks;
	long parent; // Address of the parent descriptor, or zero at the root.
	long description_size; // Bytes in the creation record.
	long declared_items;
	long declared_item_count;
	long members;
	long member_count;
};

/* Member types in s_havok_type_member. These two are certain from what they describe. */
enum e_havok_type_member_type
{
	_havok_type_member_vector = 12,
	_havok_type_member_array = 19 /* The array's header. element_type gives the type of its elements. */
};

/* A descriptor keeps one entry per field it describes. The offset counts bytes from the start
   of the creation record. For an array, element_type describes each element. */
struct s_havok_type_member
{
	char const *name;
	void const *type_info;
	unsigned short type;
	unsigned short element_type;
	unsigned short flags;
	unsigned short offset;
};

CHECK_SIZE(s_havok_type_member, 16);

struct s_havok_descriptor_own_type;
struct s_havok_block_header;

/* Releases the block to the allocator if construction fails. The allocator uses the recorded block size. */
void __cdecl havok_type_descriptor_free_block(s_havok_block_header *object);

/* The descriptor shares its lists with the settings record. Each list holds only this type's own
   declarations. Items and members have separate indices. Lookup numbers inherited entries first,
   starting at the root, then numbers this type's own entries. */
class c_havok_type_descriptor : public c_havok_typed_reference_base
{
public:
	REFERENCED_NEW_WITH_RELEASE(k_havok_type_descriptor_tag, s_havok_block_header,
		havok_type_descriptor_free_block)

	/* Copies the type name and returns its full length in bytes. The descriptor must have a name.
	   The copy includes a terminator only if size exceeds that length. */
	virtual unsigned int copy_name(char *buffer, unsigned int size)
	{
		return havok_type_descriptor_copy_name(buffer, size);
	}

	/* Ignores requests to rename the type. The name comes from the descriptor. */
	virtual void set_name(char const *) {}
	virtual void *get_type_descriptor() { return havok_type_descriptor_get_own_type(); }
	virtual void add_referenced_object(dword) {}

	/* Returns the address of the name or zero for an unnamed type. */
	virtual long havok_type_descriptor_get_name() const;

	/* Returns the item at a zero-based index below get_item_count(). */
	virtual long item_at(int index);
	virtual int get_item_count();

	/* Returns the member at a zero-based index below get_entry_count(). */
	virtual s_havok_type_member *get_entry(int index);
	virtual int get_entry_count();

	unsigned int havok_type_descriptor_copy_name(char *buffer, unsigned int size) const;

	/* All type descriptors return the same descriptor for their own type. */
	s_havok_descriptor_own_type *havok_type_descriptor_get_own_type();

	/* The stored counts exclude inherited entries. The count methods include them. */
	union
	{
		long type_name;
		char const *text;
	};
	union
	{
		long parent_type;
		c_havok_type_descriptor *parent;
	};
	descriptor_callback const *callbacks;
	long description_size; // Bytes in the creation record.
	union
	{
		long declared_items;
		long *items;
	};
	int item_count;
	union
	{
		long members;
		s_havok_type_member *entries;
	};
	long member_count;

	c_havok_type_descriptor(s_havok_type_descriptor_settings const &values);

	/* Builds a descriptor from eight individual values. The parent comes before the callbacks
	   in the argument list. The settings record puts the callbacks first. */
	c_havok_type_descriptor(long name_address, long parent_address, descriptor_callback const *operations,
		long size_in_bytes, long item_list, long number_of_items, long member_list, long number_of_members);
};

#endif
