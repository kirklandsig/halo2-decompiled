// @flags /O2 /GL-
// Havok (third-party physics library): a constructor from a description
// holding a value and two reference-counted objects, taking a reference to
// each.
#include "allocated_shape_queries.h"
#include "paired_shape.h"

struct s_havok_paired_shape_info : s_havok_shape_description_header
{
	c_havok_reference_counted *first;
	c_havok_reference_counted *second;
};

// @retail 0x2fe200
c_pair_shape::c_pair_shape(s_havok_paired_shape_info const &info)
	: c_havok_shape_base(info), first(info.first), second(info.second)
{
	second->reference_count++;
	first->reference_count++;
}
