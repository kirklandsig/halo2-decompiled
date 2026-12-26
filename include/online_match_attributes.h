/* Converts between the game's match data and the attribute lists that the online matchmaking service works
   with: the parameters of a search, the attributes a session is listed with, and the properties read
   back from a session that was found. */

#ifndef ONLINE_MATCH_ATTRIBUTES_H
#define ONLINE_MATCH_ATTRIBUTES_H

#include "online_attributes.h"
struct s_online_search_parameter;
struct s_range_input;
struct s_online_session_attribute;
struct s_property_input;

/* Shortens the seven 64-bit attributes of a found session to its properties. */
void __fastcall online_match_properties_from_attributes(s_long7 *properties, const __int64 *attributes);

/* Returns the k_online_match_parameter_count parameters for the playlist, average party level, optional level bounds and eight party sizes
   (1 through 7 and 8 or more). */
long __fastcall online_match_search_build_parameters(s_online_search_parameter *parameters, const s_range_input *input);

/* Fills the k_online_match_attribute_count attributes a session is listed with and returns their number: its six values, the mask
   of party sizes that still fit, and that mask again as eight flags for 1 to 7 players and for 8 or
   more, which the flags of a search are compared with. */
long __fastcall online_match_session_build_attributes(
	long count, s_online_session_attribute *attributes, const s_property_input *properties);

#endif
