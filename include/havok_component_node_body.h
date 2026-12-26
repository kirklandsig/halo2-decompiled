/* Finding a rigid body by the model node it carries. */

#ifndef HAVOK_COMPONENT_NODE_BODY_H
#define HAVOK_COMPONENT_NODE_BODY_H

/* Starts with the first valid node, even above the limit. Only a higher node at or below the limit
   can replace it. Returns the component body index, or NONE for a limit of NONE or no valid node. */
long __fastcall havok_component_find_node_body(long object_index, long maximum_node_index);

#endif
