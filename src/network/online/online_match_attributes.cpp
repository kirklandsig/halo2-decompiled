// @flags /O2 /arch:SSE /Gr
/* Converts between the game's match data and the attribute lists that the online matchmaking service works
   with: the parameters of a search, the attributes a session is listed with, and the properties read back
   from a session that was found. The structures are in online_attributes.h. */

#include "base_definitions.h"
#include "online_attributes.h"
#include <xtl.h>
#include <xonline.h>
#include <string.h>
#include <stddef.h>
#include "online_match_attributes.h"

/* the types of the seven attributes in a search result, all 64-bit integers */
const XONLINE_ATTRIBUTE_SPEC g_online_match_attribute_spec_table[k_online_match_property_count] =
{
	{ X_ATTRIBUTE_DATATYPE_INTEGER, sizeof(ULONGLONG) },
	{ X_ATTRIBUTE_DATATYPE_INTEGER, sizeof(ULONGLONG) },
	{ X_ATTRIBUTE_DATATYPE_INTEGER, sizeof(ULONGLONG) },
	{ X_ATTRIBUTE_DATATYPE_INTEGER, sizeof(ULONGLONG) },
	{ X_ATTRIBUTE_DATATYPE_INTEGER, sizeof(ULONGLONG) },
	{ X_ATTRIBUTE_DATATYPE_INTEGER, sizeof(ULONGLONG) },
	{ X_ATTRIBUTE_DATATYPE_INTEGER, sizeof(ULONGLONG) },
};


/* Copies the low 32 bits of each attribute into the seven properties of a found session.
   The order follows s_online_match_properties in online_attributes.h. The properties are the playlist,
   average level, available slots, adjusted minimum level, maximum level, session age and party size mask. */
// @retail 0xb4a40
void online_match_properties_from_attributes(s_online_match_property_values *properties, const __int64 *attributes)
{
	memset(properties, 0, sizeof(s_online_match_property_values));
	properties->values[0] = (long)attributes[0];
	properties->values[1] = (long)attributes[1];
	properties->values[2] = (long)attributes[2];
	properties->values[3] = (long)attributes[3];
	properties->values[4] = (long)attributes[4];
	properties->values[5] = (long)attributes[5];
	properties->values[6] = (long)attributes[6];
}

/* From this size on all parties share a flag. */
enum { k_largest_flagged_party_size = k_online_match_size_flag_count };

// Gets the search parameter from the address of its value field. The party size loop in
// online_match_search_build_parameters advances from one value field to the next.
#define SEARCH_PARAMETER_FROM_VALUE(address) \
	((s_online_search_parameter *)((byte *)(address) - (long)offsetof(s_online_search_parameter, value)))

/* Writes the parameters of a search and returns their number, k_online_match_parameter_count. They are the playlist,
   the average party level, the optional level bounds and one flag for each of eight party sizes (1 through 7 and 8 or
   more). Only a positive party size with has_party_size set selects a size flag. Unused bounds and size flags get the
   null type. */
// @retail 0xb4a90
long online_match_search_build_parameters(s_online_search_parameter *parameters, const s_online_match_search_input *input)
{
	long i;

	parameters[_online_match_parameter_hopper].data_type = X_ATTRIBUTE_DATATYPE_INTEGER;
	parameters[_online_match_parameter_hopper].changed = false;
	parameters[_online_match_parameter_hopper].value = input->hopper_index;
	parameters[_online_match_parameter_average_level].data_type = X_ATTRIBUTE_DATATYPE_INTEGER;
	parameters[_online_match_parameter_average_level].changed = false;
	parameters[_online_match_parameter_average_level].value = input->average_level;
	if (input->has_minimum_level)
	{
		parameters[_online_match_parameter_minimum_level].data_type = X_ATTRIBUTE_DATATYPE_INTEGER;
		parameters[_online_match_parameter_minimum_level].value = input->minimum_level;
	}
	else
	{
		parameters[_online_match_parameter_minimum_level].data_type = X_ATTRIBUTE_DATATYPE_NULL;
		parameters[_online_match_parameter_minimum_level].value = 0;
	}
	parameters[_online_match_parameter_minimum_level].changed = false;
	if (input->has_maximum_level)
	{
		parameters[_online_match_parameter_maximum_level].data_type = X_ATTRIBUTE_DATATYPE_INTEGER;
		parameters[_online_match_parameter_maximum_level].value = input->maximum_level;
	}
	else
	{
		parameters[_online_match_parameter_maximum_level].data_type = X_ATTRIBUTE_DATATYPE_NULL;
		parameters[_online_match_parameter_maximum_level].value = 0;
	}
	parameters[_online_match_parameter_maximum_level].changed = false;
	i = 1;
	// Sizes one through seven each have their own flag.
	__int64 *value = &parameters[_online_match_parameter_party_of_1].value;
	do
	{
		if (input->has_party_size && input->party_size == i)
		{
			SEARCH_PARAMETER_FROM_VALUE(value)->data_type = X_ATTRIBUTE_DATATYPE_INTEGER;
			*value = 1;
		}
		else
		{
			SEARCH_PARAMETER_FROM_VALUE(value)->data_type = X_ATTRIBUTE_DATATYPE_NULL;
			*value = 0;
		}
		SEARCH_PARAMETER_FROM_VALUE(value)->changed = 0;
		value += (long)(sizeof(s_online_search_parameter) / sizeof(*value));
		++i;
	} while (i < k_largest_flagged_party_size);
	if (input->has_party_size && input->party_size >= k_largest_flagged_party_size)
	{
		parameters[_online_match_parameter_party_of_8].data_type = X_ATTRIBUTE_DATATYPE_INTEGER;
		parameters[_online_match_parameter_party_of_8].value = 1;
	}
	else
	{
		parameters[_online_match_parameter_party_of_8].data_type = X_ATTRIBUTE_DATATYPE_NULL;
		parameters[_online_match_parameter_party_of_8].value = 0;
	}
	parameters[_online_match_parameter_party_of_8].changed = false;

	return k_online_match_parameter_count;
}

/* Writes the attributes a session is listed with and returns their number. Includes the mask of party sizes
   that still fit and separate search flags for sizes 1 through 7 and one for 8 or more.
   Clears count entries but always writes k_online_match_attribute_count attributes. */
// @retail 0xb4b80
long online_match_session_build_attributes(long count, s_online_session_attribute *attributes,
	const s_online_match_properties *properties)
{
	memset(attributes, 0, count * sizeof(s_online_session_attribute));

	attributes[0].attribute_id = _online_match_attribute_hopper;
	attributes[0].changed = true;
	attributes[0].value = properties->hopper_index;
	attributes[1].attribute_id = _online_match_attribute_average_level;
	attributes[1].changed = true;
	attributes[1].value = properties->average_level;
	attributes[2].attribute_id = _online_match_attribute_available_slot_count;
	attributes[2].changed = true;
	attributes[2].value = properties->available_slot_count;
	attributes[3].attribute_id = _online_match_attribute_minimum_level;
	attributes[3].changed = true;
	attributes[3].value = properties->adjusted_minimum_level;
	attributes[4].attribute_id = _online_match_attribute_maximum_level;
	attributes[4].changed = true;
	attributes[4].value = properties->maximum_level;
	attributes[5].attribute_id = _online_match_attribute_session_age;
	attributes[5].changed = true;
	attributes[5].value = properties->session_age;
	attributes[6].attribute_id = _online_match_attribute_party_size_mask;
	attributes[6].changed = true;
	attributes[6].value = properties->party_size_mask;
	// Bit n admits a party of n + 1 players. The last flag combines all sizes from eight up.
	attributes[7].attribute_id = _online_match_attribute_fits_party_of_1;
	attributes[7].changed = true;
	attributes[7].value = (long)(properties->party_size_mask & 1);
	attributes[8].attribute_id = _online_match_attribute_fits_party_of_1 + 1;
	attributes[8].changed = true;
	attributes[8].value = (long)((properties->party_size_mask >> 1) & 1);
	attributes[9].attribute_id = _online_match_attribute_fits_party_of_1 + 2;
	attributes[9].changed = true;
	attributes[9].value = (long)((properties->party_size_mask >> 2) & 1);
	attributes[10].attribute_id = _online_match_attribute_fits_party_of_1 + 3;
	attributes[10].changed = true;
	attributes[10].value = (long)((properties->party_size_mask >> 3) & 1);
	attributes[11].attribute_id = _online_match_attribute_fits_party_of_1 + 4;
	attributes[11].changed = true;
	attributes[11].value = (long)((properties->party_size_mask >> 4) & 1);
	attributes[12].attribute_id = _online_match_attribute_fits_party_of_1 + 5;
	attributes[12].changed = true;
	attributes[12].value = (long)((properties->party_size_mask >> 5) & 1);
	attributes[13].attribute_id = _online_match_attribute_fits_party_of_1 + 6;
	attributes[13].changed = true;
	attributes[13].value = (long)((properties->party_size_mask >> 6) & 1);
	attributes[14].attribute_id = _online_match_attribute_fits_party_of_8;
	attributes[14].changed = true;
	attributes[14].value =
		(long)((properties->party_size_mask & ~(dword)((1 << (k_largest_flagged_party_size - 1)) - 1)) != 0);

	return k_online_match_attribute_count;
}
