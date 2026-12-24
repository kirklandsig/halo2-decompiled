/* Objects use string handles to select a model variant or a permutation of a single region.
   Each lookup returns an index in the corresponding list, or NONE if the lookup fails. */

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
