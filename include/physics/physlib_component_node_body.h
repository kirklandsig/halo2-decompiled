/* Finding a rigid body by the model node it carries. */

#ifndef PHYSLIB_COMPONENT_NODE_BODY_H
#define PHYSLIB_COMPONENT_NODE_BODY_H

/* Returns the index of the component body for a hit on a model node. The search requires an
   object with a physics component and a physics model. One component body can represent several
   model bodies, each with its own node or none.
   Searches component bodies in order and their model bodies in order. The highest node index
   at or below maximum_node_index wins, unless the first node found exceeds the limit. In that
   case the first node wins.
   Returns NONE for a limit of NONE or if no body has a node. */
long __fastcall physlib_component_find_node_body(long object_index, long maximum_node_index);

#endif
