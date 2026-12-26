/* Finding a rigid body by the model node it carries. */

#ifndef HAVOK_COMPONENT_NODE_BODY_H
#define HAVOK_COMPONENT_NODE_BODY_H

/* Returns the index of the component body for a hit on a model node: the body whose node is the highest at
   or below maximum_node_index. The component bodies are searched in order, and the model bodies of each in
   order. The first node found is kept even if it lies above the limit, and then no other can replace it.
   Returns NONE for a limit of NONE or if no body has a node. */
long __fastcall havok_component_find_node_body(long object_index, long maximum_node_index);

#endif
