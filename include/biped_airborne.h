/* When a biped counts as airborne. */

#ifndef BIPED_AIRBORNE_H
#define BIPED_AIRBORNE_H

#include "base_definitions.h"

#define k_airborne_delay_seconds 0.18f
enum
{
	_biped_airborne_bit = 0,
	k_biped_airborne_flag = 1 << _biped_airborne_bit
};

/* An awake, unattached walker or fallen body counts as airborne when its airborne flag is set
   and its timer has reached k_airborne_delay_seconds. biped_mark_airborne skips the delay. */
bool __fastcall biped_is_airborne(long object_index);

#endif
