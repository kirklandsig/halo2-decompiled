/* OBJECT_MEMORY_AND_UPDATE.H: object flag setters of the script functions */

#ifndef OBJECT_MEMORY_AND_UPDATE_H
#define OBJECT_MEMORY_AND_UPDATE_H

#include "base_definitions.h"

void object_set_shadow_disabled(long object_index, bool flag);
void object_set_never_fades(long object_index, bool flag);
void object_set_uses_scripted_lighting(long object_index, bool flag);
void object_set_in_all_clusters(long object_index, bool flag);

#endif
