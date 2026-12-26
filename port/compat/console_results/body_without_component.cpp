// Checks that a body requests a late update only while it has a component. A body can lose its component
// as it comes to rest. The console masks the missing index to 0xffff and reads beyond the component pool.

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
	/* Put a live component at slot 0xffff so an unchecked lookup of NONE would request another update. */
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
	index.key = HAVOK_PROPERTY_COMPONENT_INDEX;
	body->m_properties = &index;
	body->m_property_count = 1;
	index.stored_setting.m_data = 0;
	havok_entity_request_late_update(body);
	printf("a body with a component: %ld updates, of object %#lx\n", port_updates, port_updated);
	port_check(port_updates == 1 && port_updated == 0x12340005, "its object is updated");

	index.stored_setting.m_data = NONE;
	havok_entity_request_late_update(body);
	printf("a body without one: %ld updates more, of object %#lx\n", port_updates - 1, port_updated);
	port_check(port_updates == 1, "no object is updated for it");
}
