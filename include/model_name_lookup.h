/* Objects use string handles to select a model variant or a permutation of a single region.
   Each lookup returns an index in the corresponding list, or NONE if the lookup fails. */

#ifndef MODEL_NAME_LOOKUP_H
#define MODEL_NAME_LOOKUP_H

#include "base_definitions.h"
#include "string_handles.h"

/* With _string_id_none, take the first variant if there is one. */
long model_find_variant(long model_index, string_handle name);

/* Regions and permutations require a name. */
long model_find_region(long model_index, string_handle name);

/* Supply a region index from model_find_region. NONE gives NONE. Other indices are used without a range check. */
long model_region_find_permutation(long region_index, long model_index, string_handle name);

#endif
