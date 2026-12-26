/* A Havok type descriptor links an object's creation record to the callbacks that read and write it. Each
   descriptor is reference counted and points to its parent for inherited fields. */

#ifndef HAVOK_TYPE_DESCRIPTOR_H
#define HAVOK_TYPE_DESCRIPTOR_H

#include "havok_shared_deactivator.h"
#include "layout_checks.h"

enum { k_havok_type_descriptor_tag = 0x19 };

typedef void (__cdecl *descriptor_callback)();

/* These eight fields describe a type without the reference count or allocation size of a live descriptor. */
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

/* A member's offset counts bytes from the start of the description record. */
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
struct s_havok_type_descriptor_block;

/* Returns the block with its recorded size if construction fails. */
void __cdecl havok_type_descriptor_free_block(s_havok_type_descriptor_block *object);

/* The descriptor shares its lists with the settings record. Lookup numbers inherited entries first,
   starting at the root, then the entries declared here. */
class c_havok_type_descriptor : public c_havok_typed_reference_base
{
public:
	REFERENCED_NEW_WITH_RELEASE(k_havok_type_descriptor_tag, s_havok_type_descriptor_block,
		havok_type_descriptor_free_block)

	/* Requires a name. Returns its full byte length and terminates the copy only if size exceeds that length. */
	virtual unsigned int copy_name(char *buffer, unsigned int size)
	{
		return havok_type_descriptor_copy_name(buffer, size);
	}

	/* Type names come from the descriptor. Requests to rename it have no effect. */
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
	union
	{
		long declared_item_count;
		int item_count;
	};
	union
	{
		long members;
		s_havok_type_member *entries;
	};
	union
	{
		long member_count;
		int entry_count;
	};

	c_havok_type_descriptor(s_havok_type_descriptor_settings const &values);

	/* The argument list puts the parent before the callbacks. The settings record puts the callbacks first. */
	c_havok_type_descriptor(long name_address, long parent_address, descriptor_callback const *operations,
		long size_in_bytes, long item_list, long number_of_items, long member_list, long number_of_members);
};

#endif
