/* The entity definitions of turrets and generic objects. The simulation treats a vehicle that is attached to another object
   as a child of its model variant as a turret. All crates use the generic definition. Scenery uses it if its model has
   damage regions or joints. */

#ifndef SIMULATION_OBJECT_ENTITIES_H
#define SIMULATION_OBJECT_ENTITIES_H

class c_turret_entity_definition;
class c_generic_type;

extern c_turret_entity_definition g_simulation_entity_turret;
extern c_generic_type g_simulation_entity_generic;

#endif
