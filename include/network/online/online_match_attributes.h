/* Converts matchmaking searches and host listings to Xbox Live attributes and reads back the properties
   of games found by the service. Searches and listings use the playlist's slot in the loaded list
   as hopper_index. A search or listing without a playlist uses NONE. */

#ifndef ONLINE_MATCH_ATTRIBUTES_H
#define ONLINE_MATCH_ATTRIBUTES_H

#include "online_attributes.h"

/* Reads the seven properties of a found session, keeping the low 32 bits of each, in the service's order. */
void __fastcall online_match_properties_from_attributes(s_online_match_property_values *properties, const __int64 *attributes);

/* Writes the k_online_match_parameter_count entries of a search into parameters and returns that number. Missing
   bounds and unused party sizes get the null type. A positive size with has_party_size selects one flag. Parties of
   eight or more share the last flag. */
long __fastcall online_match_search_build_parameters(
	s_online_search_parameter *parameters, const s_online_match_search_input *input);

/* Writes the attributes that a host lists its session with and returns their number. Clears count entries, then
   fills k_online_match_attribute_count, so the array needs room for the larger number. The last size flag is set if
   any party of eight or more fits. */
long __fastcall online_match_session_build_attributes(
	long count, s_online_session_attribute *attributes, const s_online_match_properties *properties);

#endif
