/* When a structure loads, scenery_find_lightmap_entry looks up the baked lighting for each eligible
   scenery object by its placement and the checksum of its render model. */

#ifndef LIGHTMAP_OBJECT_LOOKUP_H
#define LIGHTMAP_OBJECT_LOOKUP_H

struct s_scenery_location;

/* Only placement source 0 requires a matching origin BSP. The caller reads the render model through a
   field named collision_model_index and passes its checksum in value. The result is the first matching
   index or NONE. */
long __fastcall lightmap_find_object_entry(s_scenery_location *location, long model_checksum);

#endif
