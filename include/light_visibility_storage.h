/* Light and shadow passes keep their visibility results separate from the camera's.
   This lets visibility_query_run intersect a light's view with the current camera view. */

#ifndef LIGHT_VISIBILITY_STORAGE_H
#define LIGHT_VISIBILITY_STORAGE_H

#include "visibility_storage.h"

extern s_bit_vector_pool g_visibility_light_query;

#endif
