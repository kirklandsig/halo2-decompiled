// @flags /O2 /Gr
// The game state owns the global values. Only the node pool has a separate allocation to free.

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
