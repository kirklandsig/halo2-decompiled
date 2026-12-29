/* The registry of entity definitions, as the simulation reads it to ask whether an entity stands for an object in
   the game. An entity is an object or shared state that the machines of a distributed game keep in step.
   Start at s_entity_definitions. The entity itself is in the database of the world, under
   ((c_simulation_world_state *)g_simulation_shared_game)->distribution->entity_store (simulation_view_records.h).
   Its entity_type selects the definition here, whose has_live_object gives the answer.
   simulation_entity_get_object in simulation_entity_object.cpp shows both steps. */

#ifndef SIMULATION_WORLD_ENTITIES_H
#define SIMULATION_WORLD_ENTITIES_H

#include "base_definitions.h"
#include "globals.h"
#include "simulation_objects.h"
#include "simulation_view_records.h"
#include "layout_checks.h"

/* The first fields of s_simulation_definition_registry (network_lifecycle.h), with definitions of game objects
   and shared game state in the table. The single entry stands for the start of the table, which entity types index. */
struct s_entity_definitions
{
	long count;
	c_object_type_definition *definitions[1];
};

/* Address of the network's s_simulation_definition_registry, or zero after simulation disposal. */
extern long g_simulation_definition_registry;

#endif
