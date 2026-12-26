/* Converts matchmaking searches and host listings to Xbox Live attributes and reads back the properties
   of games found by the service. Searches and listings use the playlist's slot in the loaded list
   as hopper_index. A search or listing without a playlist uses NONE. */

#ifndef ONLINE_MATCH_ATTRIBUTES_H
#define ONLINE_MATCH_ATTRIBUTES_H

#include "online_attributes.h"

/* Copies the low 32 bits of each of the seven properties in service order. */
void __fastcall online_match_properties_from_attributes(s_online_match_property_values *properties, const __int64 *attributes);

/* Writes and returns k_online_match_parameter_count entries. Missing bounds and unused party sizes
   get the null type. A positive size with has_party_size selects one flag, shared from eight players up. */
long __fastcall online_match_search_build_parameters(
	s_online_search_parameter *parameters, const s_range_input *input);

/* Clears count entries, then fills k_online_match_attribute_count entries and returns that number.
   Supply room for both counts. The last size flag is set if any party of eight or more fits. */
long __fastcall online_match_session_build_attributes(
	long count, s_online_session_attribute *attributes, const s_property_input *properties);

#endif
