/* How many views' drawing rules to use for one player. Read the setting once
   at the first single view. The game chooses all the limits and passes itself.
   With "three" or "four", even a single view uses the split-screen rules.
   HALO2_PORT_SPLIT_SCREEN_DETAIL=1 then restores full material detail
   while keeping the simpler models and the same drawing passes. */
#include "../runtime/host_settings.h"
#include <string.h>

int PORT_HOST_CALL port_model_detail_views(int view_count)
{
	static int views;
	if (view_count != 1)
		return view_count;
	if (!views)
	{
		const char *detail = port_setting("HALO2_PORT_MODEL_DETAIL");
		/* "three" names the model limit for two or three views. */
		if (detail && !strcmp(detail, "three"))
			views = 2;
		else if (detail && !strcmp(detail, "four"))
			views = 4;
		else
			views = 1;
	}
	return views;
}
