#ifndef SESSION_PROPERTY_VALUE_H
#define SESSION_PROPERTY_VALUE_H

#include "layout_checks.h"

struct s_session_property_value
{
	long kind;
	long search_step;
	long maximum_search_step;
	long valid_result_count;
	long public_player_count;
	long remaining_gather_time;
	long remaining_start_time;
};
CHECK_SIZE(s_session_property_value, 0x1c);
CHECK_OFFSET(s_session_property_value, kind, 0x0);
CHECK_OFFSET(s_session_property_value, search_step, 0x4);
CHECK_OFFSET(s_session_property_value, maximum_search_step, 0x8);
CHECK_OFFSET(s_session_property_value, valid_result_count, 0xc);
CHECK_OFFSET(s_session_property_value, public_player_count, 0x10);
CHECK_OFFSET(s_session_property_value, remaining_gather_time, 0x14);
CHECK_OFFSET(s_session_property_value, remaining_start_time, 0x18);

#endif
