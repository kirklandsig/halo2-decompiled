/* The values that matchmaking sends to the online service: the parameters of a search and the attributes of a
   session, and what online_match_search_build_parameters and online_match_session_build_attributes build them
   from. */

#ifndef ONLINE_ATTRIBUTES_H
#define ONLINE_ATTRIBUTES_H

#include "base_definitions.h"
#include "layout_checks.h"

struct _XONLINE_ATTRIBUTE_SPEC;
/* the types of the seven attributes of a search result, all integers */
extern _XONLINE_ATTRIBUTE_SPEC const g_online_match_attribute_spec_table[7];

/* An omitted search parameter has the null data type. */
struct s_online_search_parameter
{
	long data_type;
	long changed;
	__int64 value;
};
CHECK_SIZE(s_online_search_parameter, 0x10);

/* A search always gives the playlist and the party's average level. It can also limit the lowest and
   highest levels and specify party size. Sizes 1 to 7 each have a flag and larger parties share one. */
struct s_range_input
{
	long hopper_identifier;
	long average_level;
	bool has_minimum_level;
	long minimum_level;
	bool has_maximum_level;
	long maximum_level;
	bool has_party_size;
	long party_size;
};

/* one session attribute, as the online library expects it: its number and an integer */
struct s_online_session_attribute
{
	long attribute_id;
	long changed;
	__int64 value;
};
CHECK_SIZE(s_online_session_attribute, 0x10);

/* The flags mask says which party sizes fit in the session. The service gets both the full mask and
   eight separate attributes to match the search, one per low bit through bit 6 and one for any higher bit. */
struct s_property_input
{
	long hopper_identifier;
	long average_level;
	long available_slot_count;
	long adjusted_minimum_level;
	long maximum_level;
	long session_age;
	dword party_size_mask;
};

/* the seven properties of a found session */
struct s_long7
{
	long v[7];
};

#endif
