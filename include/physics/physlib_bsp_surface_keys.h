/* A level collision key names a structure surface, a whole geometry instance, one of its surfaces
   or a scenery permutation. A permutation is one choice of geometry for a region of a model.
   The top three bits give the kind, the low 16 the index and the middle 13 the instance surface or
   scenery region and permutation. The index selects a surface in the structure collision BSP,
   a geometry instance for both kinds of instance key, or an entry in g_physlib_scenery_map for scenery.
   Physics scenery has a physics model. Collision scenery has only a collision model.
   Keys can become inactive. */

#ifndef PHYSLIB_BSP_SURFACE_KEYS_H
#define PHYSLIB_BSP_SURFACE_KEYS_H

#include "base_definitions.h"

#define k_level_key_index_mask 0xffff
#define k_level_key_part_shift 16
#define k_level_key_part_bits 13
#define k_level_key_part_mask 0x1fff
#define k_level_key_kind_shift 29
#define k_level_key_structure_surface_bits 0x20000000
#define k_level_key_instance_bits 0x40000000

#define k_scenery_key_region_mask 31
#define k_scenery_key_permutation_shift 5
#define k_scenery_key_permutation_mask 0xff

#define k_level_key_kind_mask 0xe0000000
#define k_level_key_collision_scenery_bits 0x80000000
/* The kind of an instance surface (5) in the top three bits of a key's high word. Or this into the surface index
   before shifting the high word into place. The shift drops the upper 16 bits. */
#define k_level_key_instance_surface_high_word 0xffffa000
#define k_level_key_part_count 0x2000

enum e_level_key_kind
{
	_level_key_kind_structure_surface = 1,
	_level_key_kind_instance = 2,
	_level_key_kind_physics_scenery = 3,
	_level_key_kind_collision_scenery = 4,
	_level_key_kind_instance_surface = 5
};

struct c_physlib_object_base;
struct s_surface_key_array;

/* Returns true if the child named by the key is active. Whole instances always count.
   A breakable surface must still be intact. Scenery needs a mapped object with the selected
   permutation and no pending deletion. The owner is unused. */
bool __fastcall physlib_surface_key_is_active(void const *owner, dword key);

/* Removes inactive keys in place, preserving the order of the rest. The owner is the level tree shape. */
void __fastcall physlib_bsp_filter_surface_keys(s_surface_key_array *array, void *owner);

/* Returns an empty shape built in storage. It has zero reach and no ray hits. */
c_physlib_object_base *__fastcall surface_empty_shape(void *storage);

#endif
