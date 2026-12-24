// @flags /O2 /GL- /GX
// Havok (third-party physics library): creating an object holding a child
// object and a counted handle from a description; constructing, in place, a
// cleared object; and copying an object's description out, as a free
// function.
#include <new>
#include "havok_shape_base.h"
#include "havok_reference.h"

struct c_havok_tree_reference
{
	char unknown0[0x24];
	long field_24;

	void havok_tree_add_reference();
};

struct s_havok_tree_shape_description : s_havok_shape_description_header
{
	c_havok_reference_counted *child;
	long handle;
};

class c_havok_tree_child_owner : public c_havok_shape_base
{
public:
	c_havok_reference_counted *child;

	c_havok_tree_child_owner(c_havok_reference_counted *child_) : child(child_)
	{
		child_->reference_count++;
	}
	c_havok_tree_child_owner(s_havok_tree_shape_description const &info) : c_havok_shape_base(info), child(info.child)
	{
		child->reference_count++;
	}
};

struct c_shape_library_base_a : c_havok_tree_child_owner
{
	long handle;

	REFERENCED_NEW_2D88A0(0x22)

	c_shape_library_base_a(s_havok_tree_shape_description const &info);
	virtual ~c_shape_library_base_a();
};

// Creates a shape that retains both its child collection and the tree used to query it.
// @retail 0x2fdff0
c_shape_library_base_a *__cdecl havok_tree_type_create(s_havok_tree_shape_description const &info)
{
	return new c_shape_library_base_a(info);
}

struct s_havok_shape_description
{
	long field_0;

	s_havok_shape_description();
};

struct s_havok_empty_shape_pair : s_havok_shape_description
{
	long field_4;

	s_havok_empty_shape_pair();
};

struct s_havok_empty_tree_description : s_havok_empty_shape_pair
{
	long tree_code;

	s_havok_empty_tree_description() : tree_code(0) {}
};

// Constructs an empty tree shape description in the supplied storage.
// @retail 0x2fe050
void __cdecl havok_tree_type_init_description(void *memory)
{
	new (memory) s_havok_empty_tree_description();
}

struct s_havok_paired_shape_description
{
	long field_0;
	long field_4;
	long field_8;
};

class c_havok_paired_shape_source
{
public:
	char field_0[0xc];
	long field_c;
	long field_10;

	void havok_paired_shape_export_description(s_havok_paired_shape_description *out) const;
};

// Copies the user value, bounding shape and ray target into a paired shape description.
// @retail 0x2fe0a0
void __cdecl havok_paired_shape_get_description(c_havok_paired_shape_source const *object, s_havok_paired_shape_description *out)
{
	object->havok_paired_shape_export_description(out);
}
