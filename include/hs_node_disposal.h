/* At shutdown the script system frees the node pool's header and bitmap and marks the global
   values invalid. The scenario owns the nodes and the game state owns the global values. */

#ifndef HS_NODE_DISPOSAL_H
#define HS_NODE_DISPOSAL_H

void script_nodes_dispose(void);

#endif
