/* The host keeps an entity for each object it replicates. The entity's type defines how to send and apply its state.
   A vehicle counts as a turret if its parent's model variant attaches it to the parent. All crates use the generic
   definition. Scenery uses it if its model has damage regions or joints. */

#ifndef SIMULATION_OBJECT_ENTITIES_H
#define SIMULATION_OBJECT_ENTITIES_H

class c_turret_entity_definition;
class c_generic_type;

extern c_turret_entity_definition g_simulation_entity_turret;
extern c_generic_type g_simulation_entity_generic;

#endif
