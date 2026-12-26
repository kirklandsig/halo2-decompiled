// @flags /O2 /Gr
// The game state owns the global values. The scenario supplies the expression nodes.
// Only the node pool's header and occupancy bitmap have a separate allocation to free.
// Disposal also marks the global values invalid.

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
