/* Lists scenery and machines in scenario order and identifies the pathfinding data each owns
   in the loaded part of the level (the structure BSP). */

#ifndef PATHFINDING_OBJECT_OWNERS_H
#define PATHFINDING_OBJECT_OWNERS_H

#include "base_definitions.h"
#include "layout_checks.h"

struct s_path_object_counts;

/* Scenery and machines store their pathfinding owner indices at different offsets.
   The index selects the object's entry in the current BSP's owner table, or is NONE
   if the object has no owner. A node binding makes path points follow a moving part
   of the object. An owner can have sectors without any such bindings. */
struct s_pathfinding_object
{
	long definition_index;
	dword flags;
	byte unknown08[0xaa - 8];
	byte type;
	byte unknownab[0x130 - 0xab];
	short scenery_pathfinding_index;
	byte unknown132[0x1d4 - 0x132];
	short machine_pathfinding_index;
};

CHECK_OFFSET(s_pathfinding_object, type, 0xaa);
CHECK_OFFSET(s_pathfinding_object, scenery_pathfinding_index, 0x130);
CHECK_OFFSET(s_pathfinding_object, machine_pathfinding_index, 0x1d4);

/* Fill objects with the indices of placed scenery, then machines, in scenario order.
   Machine slots start after all scenery slots, including empty ones. A slot at or above
   maximum_count ends the walk for that object type. Unfilled slots and BSP instance slots
   hold NONE. Return the full slot count, including BSP instances and slots beyond the buffer. */
long __fastcall path_collect_placed_objects(s_path_object_counts *counts, long *objects, long maximum_count);

/* Return the object's index in the current BSP's pathfinding owner table, or NONE.
   Only scenery and machines have such an index. */
short __fastcall path_get_object_owner_index(long object_index);

/* Replaces the pathfinding owners of placed scenery and machines for the new BSP.
   Applies each object's policy for whether actors treat it as an obstacle.
   An existing flag to skip the obstacle survives the change of BSP. */
void __fastcall path_bind_objects_to_bsp(short bsp_index);

#endif
