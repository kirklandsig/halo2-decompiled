// @flags /O2 /Gr
/* At shutdown, entry 54 in g_game_subsystem_callback_table frees the script node pool.
   The game state owns the global values, so the script system only marks their pool invalid. */

#include "base_definitions.h"
#include "data_array.h"
#include "hs_node_disposal.h"

s_record_pool *g_hs_expression_nodes;
s_record_pool *g_hs_global_values;

// @retail 0x20a810
void script_nodes_dispose(void)
{
	data_dispose(g_hs_expression_nodes);
	g_hs_global_values->valid = false;
}
