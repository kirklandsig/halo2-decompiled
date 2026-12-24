// @flags /O2 /Ob1 /arch:SSE /Gr
/* Gets the action that the simulation applies for a player on a tick of a network game. */

#include "base_definitions.h"
#include "simulation_event_dispatch_and_controls.h"
#include "replication_entity_channel.h"
#include "simulation_view_records.h"
#include "network_message_types.h"
#include <string.h>

struct s_simulation_controller
{
	long player_index;
	long field_04;
	long control_mode;
	t_player_key key;
	s_machine_address machine;
	byte field_1e[2];
	c_simulation_world_state *world;
	bool field_24;
	bool field_25;
	byte field_26[2];
	long state_time;
	s_player_action action;
};

struct s_object_relevance_result
{
 real first;
 real second;
 long object_index;
 long identifier;
};
struct s_weapon_activity_result
{
 byte unknown00[0x18];
 bool active[2][2];
 bool update_relevance;
 byte unknown1d[3];
 s_object_relevance_result relevance;
 bool consumed[2];
};

static inline bool controller_world_is_authority(c_simulation_world_state *world)
{
	return world->state != 3 && world->state != 5;
}

c_simulation_view *simulation_world_get_authority_view(c_simulation_world_state *world);
c_simulation_view *simulation_world_find_view_by_address(c_simulation_world_state *world, const s_machine_address *address);
void simulation_control_to_player_action(const s_weapon_activity_result *input, s_player_action *action);
bool player_action_input_has_valid_values(const s_player_action *action);

// Gets the last action of a player. The control of a remote player of a distributed game (control modes 4
// and 5) is first taken from the view of the player's machine or, on a client, from the view of the
// authority. Fails in control mode 2, and when the action is not valid or is older than
// g_network_configuration.control_expiry_time seconds.
// @retail 0x84990
bool __stdcall simulation_controller_get_action(s_simulation_controller *controller, s_player_action *output)
{
 bool result = false;
 if (controller->control_mode >= 4 && controller->control_mode <= 5)
 {
  c_simulation_world_state *world = controller->world;
  c_simulation_view *view;
  if (controller_world_is_authority(world))
   view = simulation_world_find_view_by_address(world, &controller->machine);
  else
   view = simulation_world_get_authority_view(world);
  if (view)
  {
   // the control replicator of the view: updates in c_replication_view_storage
   c_control_replicator *source = (c_control_replicator *)((byte *)view->data + 0x5098);
   if (source)
   {
    long control_index = controller->player_index;
    s_weapon_activity_result activity;
    if (source->take_data18(control_index, (s_dword34 *)&activity))
    {
     s_player_action action;
     simulation_control_to_player_action(&activity, &action);
     controller->action = action;
     controller->state_time = g_game_time_globals->game_time;
    }
   }
  }
 }
 if (controller->control_mode != 2 && controller->state_time != NONE &&
  (g_game_time_globals->game_time - controller->state_time) * g_game_time_globals->rate < g_network_configuration.control_expiry_time &&
  player_action_input_has_valid_values(&controller->action))
 {
  *output = controller->action;
  result = true;
 }
 return result;
}
