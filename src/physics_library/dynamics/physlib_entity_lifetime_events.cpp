// @flags /O2 /GL-
// These routines set the default response type and contact delay for an entity description
// and deliver removal and destruction events to the objects attached to an entity.
#include "physlib_world_object_descriptions.h"
#include "physlib_entity_lifetime_events.h"
#include "physlib_contact_factories.h"

enum
{
	k_physlib_default_contact_report_delay = -1
};

// The default response requests a contact constraint to keep the bodies apart.
// The contact manager reads the default delay of -1 as 65,535. The shorter of the two bodies' delays
// tells it how many contact processing calls to skip between reports.
// @retail 0x315be0
s_physlib_entity_description::s_physlib_entity_description()
{
	response_type = (int)_contact_response_constraint;
	contact_report_delay = k_physlib_default_contact_report_delay;
}

// Notifies listeners, constraints and actions that the entity is being destroyed.
// It visits listeners in reverse order, then constraints and actions in forward order.
// It skips cleared entries and leaves them in the arrays until compaction.
// @retail 0x315c00
void __cdecl physlib_entity_notify_destroyed(c_physlib_entity_listener_view *entity)
{
	for (int i = entity->listeners.size - 1; i >= 0; i--)
	{
		c_physlib_entity_lifetime_listener *listener = entity->listeners.data[i];
		if (listener)
		{
			listener->on_entity_destroyed(entity);
		}
	}
	for (int j = 0; j < entity->constraints.size; j++)
	{
		c_physlib_entity_attachment *constraint = entity->constraints.data[j];
		if (constraint)
		{
			constraint->on_entity_destroyed(entity);
		}
	}
	for (int k = 0; k < entity->actions.size; k++)
	{
		c_physlib_entity_attachment *action = entity->actions.data[k];
		if (action)
		{
			action->on_entity_destroyed(entity);
		}
	}
}

// Notifies listeners, constraints and actions that the entity is leaving the world.
// It uses the same order as destruction but calls on_entity_removed instead.
// @retail 0x315c90
void __cdecl physlib_entity_notify_removed(c_physlib_entity_listener_view *entity)
{
	for (int i = entity->listeners.size - 1; i >= 0; i--)
	{
		c_physlib_entity_lifetime_listener *listener = entity->listeners.data[i];
		if (listener)
		{
			listener->on_entity_removed(entity);
		}
	}
	for (int j = 0; j < entity->constraints.size; j++)
	{
		c_physlib_entity_attachment *constraint = entity->constraints.data[j];
		if (constraint)
		{
			constraint->on_entity_removed(entity);
		}
	}
	for (int k = 0; k < entity->actions.size; k++)
	{
		c_physlib_entity_attachment *action = entity->actions.data[k];
		if (action)
		{
			action->on_entity_removed(entity);
		}
	}
}
