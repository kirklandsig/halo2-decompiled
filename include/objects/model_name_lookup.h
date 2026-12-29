/* These functions look up parts of a model and their alternatives by name.
   A region is a named part. A permutation is one choice for that part.
   A variant determines which choices can appear together across regions.
   Objects supply names as string handles. Each lookup returns an index in the
   corresponding list, or NONE if the lookup fails. model_index is the tag index of the model, as in
   s_object_definition::model_tag_index. NONE is allowed and fails the lookup. */

#ifndef MODEL_NAME_LOOKUP_H
#define MODEL_NAME_LOOKUP_H

#include "base_definitions.h"
#include "string_handles.h"

/* Returns the index of the named variant. With _string_id_none, take the first variant if there is one. */
long model_find_variant(long model_index, string_handle name);

/* Returns the index of the named region. Regions and permutations require a name. */
long model_find_region(long model_index, string_handle name);

/* Returns the index of the named permutation within the region.
   Supply a region index from model_find_region. NONE gives NONE.
   Other indices are used without a range check. */
long model_region_find_permutation(long region_index, long model_index, string_handle name);

#endif
