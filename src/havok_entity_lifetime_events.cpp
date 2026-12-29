// @flags /O2 /GL-
// These routines set the default response type and contact delay for an entity description
// and deliver removal and destruction events to the objects attached to an entity.
#include "havok_world_object_descriptions.h"
#include "havok_entity_lifetime_events.h"
#include "havok_contact_factories.h"

enum
{
	k_havok_default_contact_report_delay = -1
};

// Sets the default response type to _contact_response_constraint and the contact report delay to -1.
// This type requests a contact constraint, which keeps the bodies apart. The contact manager reads -1 as 65,535
// and uses the shorter of the two bodies' delays between contact updates.
// @retail 0x315be0
s_havok_entity_description::s_havok_entity_description()
{
	response_type = (int)_contact_response_constraint;
	contact_report_delay = k_havok_default_contact_report_delay;
}

// Notifies listeners, constraints and actions that the entity is being destroyed.
// It visits listeners in reverse order, then constraints and actions in forward order.
// It skips cleared entries and leaves them in the arrays until compaction.
// @retail 0x315c00
void __cdecl havok_entity_notify_destroyed(c_havok_entity_listener_view *entity)
{
	for (int i = entity->listeners.size - 1; i >= 0; i--)
	{
		c_havok_entity_lifetime_listener *listener = entity->listeners.data[i];
		if (listener)
		{
			listener->on_entity_destroyed(entity);
		}
	}
	for (int j = 0; j < entity->constraints.size; j++)
	{
		c_havok_entity_attachment *constraint = entity->constraints.data[j];
		if (constraint)
		{
			constraint->on_entity_destroyed(entity);
		}
	}
	for (int k = 0; k < entity->actions.size; k++)
	{
		c_havok_entity_attachment *action = entity->actions.data[k];
		if (action)
		{
			action->on_entity_destroyed(entity);
		}
	}
}

// Notifies listeners, constraints and actions that the entity is leaving the world.
// It uses the same order as destruction but calls on_entity_removed instead.
// @retail 0x315c90
void __cdecl havok_entity_notify_removed(c_havok_entity_listener_view *entity)
{
	for (int i = entity->listeners.size - 1; i >= 0; i--)
	{
		c_havok_entity_lifetime_listener *listener = entity->listeners.data[i];
		if (listener)
		{
			listener->on_entity_removed(entity);
		}
	}
	for (int j = 0; j < entity->constraints.size; j++)
	{
		c_havok_entity_attachment *constraint = entity->constraints.data[j];
		if (constraint)
		{
			constraint->on_entity_removed(entity);
		}
	}
	for (int k = 0; k < entity->actions.size; k++)
	{
		c_havok_entity_attachment *action = entity->actions.data[k];
		if (action)
		{
			action->on_entity_removed(entity);
		}
	}
}
