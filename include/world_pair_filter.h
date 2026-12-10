#ifndef WORLD_PAIR_FILTER_H
#define WORLD_PAIR_FILTER_H

#include "reference_base_318970.h"

struct s_result_319230;
struct s_operand_319230;

// The world owns a reference to this two-slot pair filter at +0x250.
class class_30cea0 : public reference_base_318970
{
public:
	REFERENCED_NEW_2D88A0(4)
	virtual s_result_319230 query_pair(s_operand_319230 const *a, s_operand_319230 const *b) const;
};

typedef char assert_world_pair_filter_size[(sizeof(class_30cea0) == 8) ? 1 : -1];

#endif
