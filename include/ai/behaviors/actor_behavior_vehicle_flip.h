/* One actor or a team takes position beside an overturned vehicle and tries to turn it upright.
   Each actor becomes ready when in place and facing the push direction. Turning away leaves it ready.
   A flip request needs equal ready and participant counts. */

#ifndef ACTOR_BEHAVIOR_VEHICLE_FLIP_H
#define ACTOR_BEHAVIOR_VEHICLE_FLIP_H

struct s_slot_joint_action_handler;

extern s_slot_joint_action_handler g_actor_behavior_vehicle_flip;

#endif
