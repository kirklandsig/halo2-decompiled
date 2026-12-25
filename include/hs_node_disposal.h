/* At shutdown, entry 54 in g_game_subsystem_callback_table frees the script node pool. */

#ifndef HS_NODE_DISPOSAL_H
#define HS_NODE_DISPOSAL_H

void script_nodes_dispose(void);

#endif
