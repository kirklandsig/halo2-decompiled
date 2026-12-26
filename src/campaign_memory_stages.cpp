// @flags /O2 /Ob1 /arch:SSE /Gr

#include "campaign_memory_stages.h"
#include "game_memory_stage_callbacks.h"

// Tells whether a stage is for a campaign of a user who is connected to the online service.
// @retail 0x18eea0
bool game_stage_is_connected_campaign(long stage)
{
	if (stage > _game_memory_stage_shared && stage <= _game_memory_stage_online_cooperative_campaign)
	{
		return true;
	}
	return false;
}
