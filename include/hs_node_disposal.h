/* At shutdown the script system frees the expression node pool and marks the global values
   invalid. The game state owns the storage for those values. */

#ifndef HS_NODE_DISPOSAL_H
#define HS_NODE_DISPOSAL_H

void script_nodes_dispose(void);

#endif
