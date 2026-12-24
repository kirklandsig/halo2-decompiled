/* MODEL_NAME_LOOKUP.H: the lookups of a model's variants, regions and
   permutations by name (src/model_name_lookup.cpp) */

#ifndef MODEL_NAME_LOOKUP_H
#define MODEL_NAME_LOOKUP_H

#include "base_definitions.h"

enum string_handle
{
	_string_id_none = 0
};

long model_find_variant(long model_index, string_handle name);
long model_find_region(long model_index, string_handle name);
long model_region_find_permutation(long region_index, long model_index, string_handle name);

#endif
