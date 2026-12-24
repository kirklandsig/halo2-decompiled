/* The values that matchmaking sends to the online service: the parameters of a search and the attributes of a
   session, and what online_match_search_build_parameters and online_match_session_build_attributes build them
   from. */

#ifndef ONLINE_ATTRIBUTES_H
#define ONLINE_ATTRIBUTES_H

#include "base_definitions.h"

struct _XONLINE_ATTRIBUTE_SPEC;
/* the types of the seven attributes of a search result, all integers */
extern _XONLINE_ATTRIBUTE_SPEC const g_online_match_attribute_spec_table[7];

/* One search parameter, as the online library expects it. attribute_id holds its type: integer, or null for a
   parameter that is left out. */
struct s_entry_pair
{
	long attribute_id;
	long changed;
	__int64 value;
};
typedef char assert_entry_pair_size[(sizeof(s_entry_pair) == 0x10) ? 1 : -1];

/* A search always gives the playlist and the party's average level. It can also limit the lowest and
   highest levels and specify party size. Sizes 1 to 7 each have a flag and larger parties share one. */
struct s_range_input
{
	long x;
	long y;
	bool has_min;
	long min;
	bool has_max;
	long max;
	bool has_count;
	long count;
};

/* one session attribute, as the online library expects it: its number and an integer */
struct s_property_entry
{
	long attribute_id;
	long changed;
	__int64 value;
};
typedef char assert_property_entry_size[(sizeof(s_property_entry) == 0x10) ? 1 : -1];

/* The flags mask says which party sizes fit in the session. The service gets both the full mask and
   eight separate attributes to match the search, one per low bit through bit 6 and one for any higher bit. */
struct s_property_input
{
	long v0;
	long v1;
	long v2;
	long v3;
	long maximum_rating;
	long session_age;
	dword flags;
};

#endif
