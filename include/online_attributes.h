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

/* What a search looks for: two values that are always given, and an optional minimum, maximum and count. The
   count becomes one of eight flags, for 1 to 7 and for 8 or more. */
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

/* The properties of a session that others can search for. Beside flags as a whole, each of its first seven
   bits is sent as an attribute of its own, and one more says whether any higher bit is set. */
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
