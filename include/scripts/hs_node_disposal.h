/* At shutdown the script system frees the expression node pool's header and bitmap of occupied
   slots. It marks the global value pool invalid. The scenario owns the nodes and the game state
   owns the global values. */

#ifndef HS_NODE_DISPOSAL_H
#define HS_NODE_DISPOSAL_H

void script_nodes_dispose(void);

#endif
