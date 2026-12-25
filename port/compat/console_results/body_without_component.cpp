// port/compat/console_results/body_without_component.cpp: a body that lost its component in the step in which it came
// to rest (src/havok_world.cpp). The console's code has this fault too: it reads the record 65,535 places into the
// table, and what lies there decides whether the game goes on.

#include "../../../src/havok_world.cpp"
#include "check.h"

s_record_pool *g_havok_components;
static long port_updated = NONE, port_updates;

void object_request_late_update(long object_index)
{
	port_updated = object_index;
	port_updates++;
}

static void port_test(void)
{
	/* room for the record that the index NONE stands for, as other data of the game lies there in play */
	static byte records[0x10000 * sizeof(s_havok_component)], place[sizeof(hkEntity)];
	static s_havok_entity_property index;
	static s_record_pool pool;
	s_havok_component *component = (s_havok_component *)records, *beyond = component + 0xffff;
	hkEntity *body = (hkEntity *)place;

	pool.data = records;
	g_havok_components = &pool;
	component->object_index = 0x12340005;
	component->is_in_world = 1;
	beyond->object_index = 0x541;
	beyond->is_in_world = 1;
	index.m_key = HAVOK_PROPERTY_COMPONENT_INDEX;
	body->m_properties = &index;
	body->m_property_count = 1;
	index.m_value.m_data = 0;
	havok_entity_request_late_update(body);
	printf("a body with a component: %ld updates, of object %#lx\n", port_updates, port_updated);
	port_check(port_updates == 1 && port_updated == 0x12340005, "its object is updated");
	index.m_value.m_data = NONE;
	havok_entity_request_late_update(body);
	printf("a body without one: %ld updates more, of object %#lx\n", port_updates - 1, port_updated);
	port_check(port_updates == 1, "no object is updated for it");
}
