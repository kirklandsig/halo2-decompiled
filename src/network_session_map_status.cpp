// @flags /O2 /Ob1 /arch:SSE /Gr
/* The session interface reports how far this machine has loaded the selected map.
   It also uses the active matchmaking list to refresh local player ratings. */

#include "transport_and_player_cache.h"
#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include <string.h>
#include "globals.h"
#include "network_session_records.h"
#include "party_and_match_sessions.h"

/* Each local user occupies 0xd0 bytes in the session interface. */
#pragma pack(push, 1)
struct s_session_interface_user
{
	bool valid;
	XUID xuid;
	byte unknown0d[3];
	long unknown10;
	byte properties[0x90];
	long unknowna4;
	long unknowna8[3];
	long unknownb4[3];
	long unknownc0[3];
	byte unknowncc[4];
};
#pragma pack(pop)

struct s_session_interface_globals
{
	bool initialized;
	byte unknown01;
	wchar_t machine_name[16];
	wchar_t session_name[32];
	bool unknown62;
	byte unknown63;
	union
	{
		byte unknown64[32];
		struct
		{
			byte unknown64_00[0x14];
			long unknown78;
		};
	};
	long unknown84;
	long unknown88;
	long unknown8c;
	long map_load_status;
	long map_load_percent;
	long matchmaking_list_index;
	s_session_interface_user users[4];
	long update3dc[3];
	long unknown3e8[3];
	long value3f4[3];
	byte data400[3][0x130];
	byte unknown790[0x7d4 - 0x790];
	void *session_manager;
};

extern s_session_interface_globals g_network_session_interface_globals;

#define SESSION_STATE_IS_LIVE(state) ((state) > 2 && (state) <= 8)

void __stdcall network_session_interface_update_ratings(long user_index);
bool game_loop_running(void);
long map_location_progress_get(char const *map_name);
real __stdcall map_load_get_progress(byte *map_name, long mode, long type);
bool __stdcall map_request_and_wait(char const *map_name, long mode);

// The party supplies the map for a regular game. Matchmaking and matches use the match session.
// Neither session supplies a map while the manager is joining.
static __forceinline bool network_session_interface_get_active_session(c_network_game_session **out)
{
 long state = 0;
 if (g_session_lifecycle_state.initialized)
  state = g_session_lifecycle_state.state;
 switch (state)
 {
 case 1: case 2: case 3: case 4:
  {
   bool result = false;
   if (g_session_lifecycle_state.initialized)
   {
    c_network_game_session *current = (c_network_game_session *)g_session_lifecycle_state.session_a;
    if (current->state) { *out = current; result = true; }
   }
   return result;
  }
 case 6: case 7: case 8: case 9:
  {
   bool result = false;
   if (g_session_lifecycle_state.initialized)
   {
    c_network_game_session *current = (c_network_game_session *)g_session_lifecycle_state.session_b;
    if (current->state) { *out = current; result = true; }
   }
   return result;
  }
 }
 return false;
}

/* Status 4 means the game is already running on this map. Otherwise the status is 1 after
   three failed copy attempts, 2 for a queued or ongoing copy and 3 for an open map.
   A missing map stays at 0 on the tick that requests it. */
// @retail 0x65340
void network_session_interface_update_map_status(void)
{
	c_network_game_session *session = 0;
	long status = 0;
	real progress = 0.0f;
	long variant_index = NONE;
	bool found = network_session_interface_get_active_session(&session);
	if (found && session && SESSION_STATE_IS_LIVE(session->state))
	{
		long first_id;
		long second_id;
		byte *name;
		if (session->get_values_4d08(&first_id, &second_id, &name) &&
			second_id != NONE && name[0])
		{
			if (game_loop_running() && g_current_game_options->position_a == first_id &&
				g_current_game_options->position_b == second_id &&
				!strncmp((char const *)name, g_current_game_options->name, 0x104))
			{
				status = 4;
				progress = 1.0f;
			}
			else
			{
				long location = map_location_progress_get((char const *)name);
				progress = map_load_get_progress(name, 0, first_id == NONE);
				switch (location)
				{
				case 1: status = 2; break;
				case 2: status = 3; break;
				case 3: status = 1; break;
				default:
					map_request_and_wait((char const *)name, 1);
					break;
				}
			}
		}
		long session_variant = NONE;
		if (SESSION_STATE_IS_LIVE(session->state))
			session_variant = session->matchmaking_list_index;
		variant_index = session_variant;
	}
	g_network_session_interface_globals.map_load_status = status;
	g_network_session_interface_globals.map_load_percent = (long)(progress * 100.0f);
	g_network_session_interface_globals.matchmaking_list_index = variant_index;
	for (long i = 0; i < 4; i++)
	{
		if (g_network_session_interface_globals.users[i].valid)
			network_session_interface_update_ratings(i);
	}
}

