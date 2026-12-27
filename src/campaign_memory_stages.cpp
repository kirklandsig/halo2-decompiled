// @flags /O2 /Ob1 /arch:SSE /Gr
/* Tests whether a game memory stage, a division of subsystem memory by kind of game, is one of the
   online campaign stages. */

#include "campaign_memory_stages.h"
#include "game_memory_stage_callbacks.h"

// Returns true for the two campaign memory stages selected while signed in to the online service for
// local or synchronous play, solo and cooperative. Distributed campaigns use the shared stage.
// @retail 0x18eea0
bool game_stage_is_connected_campaign(long stage)
{
	if (stage > _game_memory_stage_shared && stage <= _game_memory_stage_online_cooperative_campaign)
	{
		return true;
	}
	return false;
}
