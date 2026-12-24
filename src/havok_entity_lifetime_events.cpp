// @flags /O2 /GL-
// Havok (third-party physics library): a description that adds a byte and a
// word; and an entity's being destroyed or removed, sent to everything that
// listens to it.
#include "havok_world_object_descriptions.h"
#include "havok_entity_lifetime_events.h"

// Extends the world object description with a material kind and a contact notification delay.
// @retail 0x315be0
s_havok_entity_description::s_havok_entity_description()
{
	material_kind = 1;
	contact_delay_ticks = -1;
}

// Tells listeners, constraints and actions that the entity is being destroyed.
// @retail 0x315c00
void __cdecl havok_entity_notify_destroyed(c_havok_entity_listener_view *entity)
{
	for (int i = entity->listeners.size - 1; i >= 0; i--)
	{
		c_havok_entity_lifetime_listener *listener = entity->listeners.data[i];
		if (listener)
		{
			listener->slot_1(entity);
		}
	}
	for (int j = 0; j < entity->constraints.size; j++)
	{
		c_havok_entity_attachment *object = entity->constraints.data[j];
		if (object)
		{
			object->slot_1(entity);
		}
	}
	for (int k = 0; k < entity->actions.size; k++)
	{
		c_havok_entity_attachment *object = entity->actions.data[k];
		if (object)
		{
			object->slot_1(entity);
		}
	}
}

// Tells listeners, constraints and actions that the entity is leaving its world.
// @retail 0x315c90
void __cdecl havok_entity_notify_removed(c_havok_entity_listener_view *entity)
{
	for (int i = entity->listeners.size - 1; i >= 0; i--)
	{
		c_havok_entity_lifetime_listener *listener = entity->listeners.data[i];
		if (listener)
		{
			listener->slot_2(entity);
		}
	}
	for (int j = 0; j < entity->constraints.size; j++)
	{
		c_havok_entity_attachment *object = entity->constraints.data[j];
		if (object)
		{
			object->slot_2(entity);
		}
	}
	for (int k = 0; k < entity->actions.size; k++)
	{
		c_havok_entity_attachment *object = entity->actions.data[k];
		if (object)
		{
			object->slot_2(entity);
		}
	}
}
