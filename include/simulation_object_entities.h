/* The simulation treats a vehicle mounted on another object as a turret.
   Crates and scenery whose models have damage regions or joints share the generic definition. */

#ifndef SIMULATION_OBJECT_ENTITIES_H
#define SIMULATION_OBJECT_ENTITIES_H

class c_turret_entity_definition;
class c_generic_type;

extern c_turret_entity_definition g_simulation_entity_turret;
extern c_generic_type g_simulation_entity_generic;

#endif
