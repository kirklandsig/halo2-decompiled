// @flags /O2 /arch:SSE /Gr
/* Converts between the game's match data and the attribute lists that the online matchmaking service works
   with: the parameters of a search, the attributes a session is listed with, and the properties read back
   from a session that was found. The structures are in online_attributes.h. */

#include "base_definitions.h"
#include "online_attributes.h"
#include <xtl.h>
#include <xonline.h>
#include <string.h>
#include "online_match_attributes.h"

/* the types of the attributes in a search result: seven 64-bit integers */
const XONLINE_ATTRIBUTE_SPEC g_online_match_attribute_spec_table[7] =
{
	{ X_ATTRIBUTE_DATATYPE_INTEGER, sizeof(ULONGLONG) },
	{ X_ATTRIBUTE_DATATYPE_INTEGER, sizeof(ULONGLONG) },
	{ X_ATTRIBUTE_DATATYPE_INTEGER, sizeof(ULONGLONG) },
	{ X_ATTRIBUTE_DATATYPE_INTEGER, sizeof(ULONGLONG) },
	{ X_ATTRIBUTE_DATATYPE_INTEGER, sizeof(ULONGLONG) },
	{ X_ATTRIBUTE_DATATYPE_INTEGER, sizeof(ULONGLONG) },
	{ X_ATTRIBUTE_DATATYPE_INTEGER, sizeof(ULONGLONG) },
};


/* Shortens the seven 64-bit attributes of a found session to its properties. */
// @retail 0xb4a40
void online_match_properties_from_attributes(s_long7 *properties, const __int64 *attributes)
{
	memset(properties, 0, sizeof(s_long7));
	properties->v[0] = (long)attributes[0];
	properties->v[1] = (long)attributes[1];
	properties->v[2] = (long)attributes[2];
	properties->v[3] = (long)attributes[3];
	properties->v[4] = (long)attributes[4];
	properties->v[5] = (long)attributes[5];
	properties->v[6] = (long)attributes[6];
}

/* Returns 12 parameters for the playlist, average party level, optional level bounds and eight party
   sizes (1 through 7 and 8 or more). Only a positive party size with has_party_size set selects a size flag.
   Unused bounds and size flags get the null type. */
// @retail 0xb4a90
long online_match_search_build_parameters(s_online_search_parameter *parameters, const s_range_input *input)
{
	long i;

	parameters[0].data_type = X_ATTRIBUTE_DATATYPE_INTEGER;
	parameters[0].changed = 0;
	parameters[0].value = input->hopper_identifier;
	parameters[1].data_type = X_ATTRIBUTE_DATATYPE_INTEGER;
	parameters[1].changed = 0;
	parameters[1].value = input->average_level;
	if (input->has_minimum_level)
	{
		parameters[2].data_type = X_ATTRIBUTE_DATATYPE_INTEGER;
		parameters[2].value = input->minimum_level;
	}
	else
	{
		parameters[2].data_type = X_ATTRIBUTE_DATATYPE_NULL;
		parameters[2].value = 0;
	}
	parameters[2].changed = 0;
	if (input->has_maximum_level)
	{
		parameters[3].data_type = X_ATTRIBUTE_DATATYPE_INTEGER;
		parameters[3].value = input->maximum_level;
	}
	else
	{
		parameters[3].data_type = X_ATTRIBUTE_DATATYPE_NULL;
		parameters[3].value = 0;
	}
	parameters[3].changed = 0;
	i = 1;
	/* The loop addresses parameters 4 to 10 through their values to match the original's code. */
	long *value = (long *)&parameters[4].value;
	do
	{
		if (input->has_party_size && input->party_size == i)
		{
			value[-2] = X_ATTRIBUTE_DATATYPE_INTEGER;
			*(__int64 *)value = 1;
		}
		else
		{
			value[-2] = X_ATTRIBUTE_DATATYPE_NULL;
			*(__int64 *)value = 0;
		}
		value[-1] = 0;
		value += 4;
		++i;
	} while (i < 8);
	if (input->has_party_size && input->party_size >= 8)
	{
		parameters[11].data_type = X_ATTRIBUTE_DATATYPE_INTEGER;
		parameters[11].value = 1;
	}
	else
	{
		parameters[11].data_type = X_ATTRIBUTE_DATATYPE_NULL;
		parameters[11].value = 0;
	}
	parameters[11].changed = 0;

	return 12;
}

/* Fills the fifteen attributes a session is listed with and returns their number: its six values, the mask of
   party sizes that still fit, and that mask again as eight flags for 1 to 7 players and for 8 or more, which
   the flags of a search are compared with. Attribute id 4 is not used. */
// @retail 0xb4b80
long online_match_session_build_attributes(long count, s_online_session_attribute *attributes, const s_property_input *properties)
{
	memset(attributes, 0, count * sizeof(s_online_session_attribute));

	attributes[0].attribute_id = 1;
	attributes[0].changed = 1;
	attributes[0].value = properties->hopper_identifier;
	attributes[1].attribute_id = 2;
	attributes[1].changed = 1;
	attributes[1].value = properties->average_level;
	attributes[2].attribute_id = 3;
	attributes[2].changed = 1;
	attributes[2].value = properties->available_slot_count;
	attributes[3].attribute_id = 5;
	attributes[3].changed = 1;
	attributes[3].value = properties->adjusted_minimum_level;
	attributes[4].attribute_id = 6;
	attributes[4].changed = 1;
	attributes[4].value = properties->maximum_level;
	attributes[5].attribute_id = 7;
	attributes[5].changed = 1;
	attributes[5].value = properties->session_age;
	attributes[6].attribute_id = 8;
	attributes[6].changed = 1;
	attributes[6].value = properties->party_size_mask;
	attributes[7].attribute_id = 9;
	attributes[7].changed = 1;
	attributes[7].value = (long)(properties->party_size_mask & 1);
	attributes[8].attribute_id = 10;
	attributes[8].changed = 1;
	attributes[8].value = (long)((properties->party_size_mask >> 1) & 1);
	attributes[9].attribute_id = 11;
	attributes[9].changed = 1;
	attributes[9].value = (long)((properties->party_size_mask >> 2) & 1);
	attributes[10].attribute_id = 12;
	attributes[10].changed = 1;
	attributes[10].value = (long)((properties->party_size_mask >> 3) & 1);
	attributes[11].attribute_id = 13;
	attributes[11].changed = 1;
	attributes[11].value = (long)((properties->party_size_mask >> 4) & 1);
	attributes[12].attribute_id = 14;
	attributes[12].changed = 1;
	attributes[12].value = (long)((properties->party_size_mask >> 5) & 1);
	attributes[13].attribute_id = 15;
	attributes[13].changed = 1;
	attributes[13].value = (long)((properties->party_size_mask >> 6) & 1);
	attributes[14].attribute_id = 16;
	attributes[14].changed = 1;
	attributes[14].value = (long)((properties->party_size_mask & 0xffffff80) != 0);

	return 15;
}
