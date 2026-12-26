// @flags /O2 /Gr
// At shutdown the script system frees the expression node pool's header and occupancy bitmap
// and marks the global value pool invalid. The scenario supplies the expression nodes,
// and the game state owns the global values.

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
