/* The Juggernaut taunts with a flurry of blows after taking enough damage.
   Between bursts the Sentinel chooses a weapon according to its target and nearby enemies and allies. */

#ifndef ACTOR_BEHAVIOR_TAUNT_H
#define ACTOR_BEHAVIOR_TAUNT_H

struct s_slot_action_handler;
struct s_slot_trigger_handler;

extern s_slot_action_handler g_actor_behavior_taunt;
extern s_slot_trigger_handler g_actor_behavior_choose_weapon;

#endif
