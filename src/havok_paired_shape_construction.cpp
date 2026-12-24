// @flags /O2 /GL-
// Havok (third-party physics library): a constructor from a description
// holding a value and two reference-counted objects, taking a reference to
// each.
#include "allocated_shape_queries.h"
#include "paired_shape.h"

struct info_2fe200 : shape_info_2de750
{
	c_havok_reference_counted *first;
	c_havok_reference_counted *second;
};

// @retail 0x2fe200
c_pair_shape::c_pair_shape(info_2fe200 const &info)
	: shape_2de750(info), first(info.first), second(info.second)
{
	second->reference_count++;
	first->reference_count++;
}
