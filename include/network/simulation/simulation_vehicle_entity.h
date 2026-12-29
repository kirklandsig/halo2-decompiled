/* Declares the entity definition for vehicles, which tells the simulation how to send and create one in a network
   game. Its class, c_vehicle_type, is in simulation_objects.h.
   The simulation uses this definition for a vehicle at the root of an object hierarchy.
   A vehicle attached as a child of its parent's model variant uses the turret definition. */

#ifndef SIMULATION_VEHICLE_ENTITY_H
#define SIMULATION_VEHICLE_ENTITY_H

class c_vehicle_type;

extern c_vehicle_type g_simulation_entity_vehicle;

#endif
