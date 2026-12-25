// @flags /O2 /GL-

#include "havok_multisphere_dispatch.h"
#include "havok_agent_queries.h"

// @retail 0x2e90f0
c_havok_part_agent *__cdecl havok_create_pair_agent(void const *a, void const *b, void const *input, void *contact_manager)
{
	s_havok_dispatch *table = *(s_havok_dispatch *const *)input;
	long first = ((c_havok_transform_type_view *)((s_havok_child_query_body const *)a)->shape)->type();
	long second = ((c_havok_transform_type_view *)((s_havok_child_query_body const *)b)->shape)->type();
	havok_create_handler_proc handler = table->create[first][second];
	return (c_havok_part_agent *)handler((s_havok_child_query_body const *)a, (s_havok_child_query_body const *)b, (s_havok_dispatch *const *)input, contact_manager);
}
