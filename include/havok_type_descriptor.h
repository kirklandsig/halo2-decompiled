// A Havok type descriptor links an object's creation record to the callbacks that read and write it.
// Each descriptor is reference counted and points to its parent for inherited fields.
#ifndef HAVOK_TYPE_DESCRIPTOR_H
#define HAVOK_TYPE_DESCRIPTOR_H
#include "havok_shared_deactivator.h"
#include "layout_checks.h"

struct s_havok_type_descriptor_block;
void __cdecl havok_type_descriptor_free_block(s_havok_type_descriptor_block *block);

typedef void (__cdecl *descriptor_callback)();

// These eight fields describe a type without the reference count or allocation size of a live descriptor.
struct s_havok_type_descriptor_settings
{
	long type_name;
	descriptor_callback const *callbacks;
	long parent;
	long description_size;
	long declared_items;
	long declared_item_count;
	long members;
	long member_count;
};

struct s_havok_descriptor_own_type;
struct s_havok_type_member;

// Both constructors install the same ten-slot virtual table at 0x411e40.
class c_havok_type_descriptor : public c_havok_typed_reference_base
{
public:
	REFERENCED_NEW_WITH_RELEASE(0x19, s_havok_type_descriptor_block, havok_type_descriptor_free_block)

	virtual unsigned int copy_name(char *buffer, unsigned int size) { return havok_type_descriptor_copy_name(buffer, size); }
	virtual void set_name(char const *) {}
	virtual void *get_type_descriptor() { return havok_type_descriptor_get_own_type(); }
	virtual void add_referenced_object(dword) {}
	virtual long havok_type_descriptor_get_name() const;
	virtual long item_at(int index);
	virtual int get_item_count();
	virtual s_havok_type_member *get_entry(int index);
	virtual int get_entry_count();

	unsigned int havok_type_descriptor_copy_name(char *buffer, unsigned int size) const;
	s_havok_descriptor_own_type *havok_type_descriptor_get_own_type();

	// The unions let lookups use the pointers and counts stored in the record's 32-bit fields.
	union { long type_name; char const *text; };
	union { long parent_type; c_havok_type_descriptor *parent; };
	descriptor_callback const *callbacks;
	long description_size;
	union { long declared_items; long *items; };
	union { long declared_item_count; int item_count; };
	union { long members; s_havok_type_member *entries; };
	union { long member_count; int entry_count; };

	c_havok_type_descriptor(s_havok_type_descriptor_settings const &values);
	c_havok_type_descriptor(long a, long b, descriptor_callback const *c, long d, long e, long f, long g, long h);
};

// A member's offset counts bytes from the start of the description record.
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

#endif
