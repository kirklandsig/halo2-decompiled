/* The numbers and records for listing a game with the online matchmaking service and for finding one.
   A host lists its session with attributes. A search sends parameters. A search result carries seven
   properties from the listing. online_match_attributes.cpp converts between these and the game's own data.
   Matchmaking compares the party's playlist, level range and size against the games listed by hosts.
   The game calls a matchmaking playlist a hopper. Its index identifies the playlist in listings
   and searches. */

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
	k_online_match_property_count = 7,             /* of a found session (s_online_match_properties) */
	k_online_match_attribute_count = k_online_match_property_count + k_online_match_size_flag_count,
	k_maximum_match_search_results = 50
};

struct _XONLINE_ATTRIBUTE_SPEC;

/* One parameter of a search, passed to the service as an XONLINE_ATTRIBUTE. data_type is
   X_ATTRIBUTE_DATATYPE_INTEGER or, for an omitted parameter, X_ATTRIBUTE_DATATYPE_NULL.
   The search builder clears changed and gives omitted parameters a zero value. */
struct s_online_search_parameter
{
	long data_type;
	long changed;
	__int64 value;
};
CHECK_SIZE(s_online_search_parameter, 0x10);

/* What the game searches with. online_match_search_build_parameters turns it into the parameters above. A search
   always gives the playlist and the party's average level. It can also limit the lowest and highest levels and
   specify party size. Sizes 1 to 7 each have a flag and larger parties share one. */
struct s_online_match_search_input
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

/* One attribute of a listed session, passed to the service as an XONLINE_ATTRIBUTE. attribute_id is an
   e_online_match_attribute. For each listing or update the host sets changed on every attribute. */
struct s_online_session_attribute
{
	long attribute_id;
	long changed;
	__int64 value;
};
CHECK_SIZE(s_online_session_attribute, 0x10);

/* The seven properties of a session, which its host lists and a search reads back. s_online_match_property_values
   holds the same as an array. A listing without a playlist sets hopper_index and the three levels to NONE.
   Bit n of party_size_mask admits a party of n + 1. The service also gets eight separate flags,
   one per bit through bit 6 and one for any higher bit. */
struct s_online_match_properties
{
	long hopper_index;
	long average_level;
	long available_slot_count;
	long adjusted_minimum_level; /* Lowest player level, raised if needed to the bottom of the continuous range
	                                that can play with the highest player. */
	long maximum_level;
	long session_age; /* Seconds since the session started. */
	dword party_size_mask;
};

/* The search keeps the low 32 bits of each 64-bit value as a long, in s_online_match_properties order. */
struct s_online_match_property_values
{
	long values[k_online_match_property_count];
};
CHECK_SIZE(s_online_match_property_values, sizeof(s_online_match_properties));
CHECK_OFFSET(s_online_match_properties, party_size_mask, 0x18);

/* Tells the service calls that read search results the type and size of each property.
   Each one is a 64-bit integer. */
extern _XONLINE_ATTRIBUTE_SPEC const g_online_match_attribute_spec_table[k_online_match_property_count];

#endif
