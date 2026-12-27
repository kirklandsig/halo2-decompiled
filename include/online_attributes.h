/* Matchmaking compares the party's playlist, level range and size against the games listed by hosts.
   The game calls a matchmaking playlist a hopper. Its index identifies the playlist in listings
   and searches. A search result carries seven properties from the listing. */

#ifndef ONLINE_ATTRIBUTES_H
#define ONLINE_ATTRIBUTES_H

#include "base_definitions.h"
#include "layout_checks.h"

enum { k_online_match_size_flag_count = 8 };

/* The attributes that a session is listed with (s_online_session_attribute::attribute_id). Number 4 is not used. */
enum e_online_match_attribute
{
	_online_match_attribute_hopper = 1,
	_online_match_attribute_average_level,
	_online_match_attribute_available_slot_count,
	_online_match_attribute_minimum_level = 5,
	_online_match_attribute_maximum_level,
	_online_match_attribute_session_age,
	_online_match_attribute_party_size_mask,
	_online_match_attribute_fits_party_of_1,       /* one for each size to 7, and one for 8 or more */
	_online_match_attribute_fits_party_of_8 =
		_online_match_attribute_fits_party_of_1 + k_online_match_size_flag_count - 1
};

/* The parameters of a search, in their order. */
enum e_online_match_parameter
{
	_online_match_parameter_hopper,
	_online_match_parameter_average_level,
	_online_match_parameter_minimum_level,
	_online_match_parameter_maximum_level,
	_online_match_parameter_party_of_1,            /* one for each size to 7, and one for 8 or more */
	_online_match_parameter_party_of_8 = _online_match_parameter_party_of_1 + k_online_match_size_flag_count - 1,

	k_online_match_parameter_count
};

enum
{
	k_online_match_property_count = 7,             /* of a found session (s_property_input) */
	k_online_match_attribute_count = k_online_match_property_count + k_online_match_size_flag_count,
	k_maximum_match_search_results = 50
};

struct _XONLINE_ATTRIBUTE_SPEC;

/* The search builder clears changed and gives omitted parameters the null type and a zero value. */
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
	long hopper_index;
	long average_level;
	bool has_minimum_level;
	long minimum_level;
	bool has_maximum_level;
	long maximum_level;
	bool has_party_size;
	long party_size; /* Only a positive size with has_party_size set selects a search flag. */
};

/* For each listing or update the host sets changed on every integer attribute. */
struct s_online_session_attribute
{
	long attribute_id;
	long changed;
	__int64 value;
};
CHECK_SIZE(s_online_session_attribute, 0x10);

/* Named view of s_online_match_property_values. A listing without a playlist sets hopper_index
   and the three levels to NONE.
   Bit n of party_size_mask admits a party of n + 1. The service also gets eight separate flags,
   one per bit through bit 6 and one for any higher bit. */
struct s_property_input
{
	long hopper_index;
	long average_level;
	long available_slot_count;
	long adjusted_minimum_level; /* Lowest player level raised to the playlist minimum for the highest player. */
	long maximum_level;
	long session_age; /* Seconds since the session started. */
	dword party_size_mask;
};

/* The search keeps the low 32 bits of each 64-bit value as a long, in s_property_input order. */
struct s_online_match_property_values
{
	long values[k_online_match_property_count];
};
CHECK_SIZE(s_online_match_property_values, sizeof(s_property_input));
CHECK_OFFSET(s_property_input, party_size_mask, 0x18);

/* Each property returned by the service is a 64-bit integer. */
extern _XONLINE_ATTRIBUTE_SPEC const g_online_match_attribute_spec_table[k_online_match_property_count];

#endif
