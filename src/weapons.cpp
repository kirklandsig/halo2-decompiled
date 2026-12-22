// @flags /O2 /arch:SSE /Gr
/* WEAPONS.CPP: weapon state queries and updates (barrels, triggers,
   magazines, zoom). The functions of 0x101e80..0x102100 are in
   unknown_101e80.cpp. */

#include "unknown_11c920.h"
#include "globals.h"
#include "object_markers.h"
#include <math.h>
#include "unknown_1dacb0.h"
#include "effects.h"
#include "unknown_1cafc0.h"
#include "unit_requests.h"
#include "unknown_1e1f20.h"
#include "object_tag_definitions.h"
#include "bit_vector.h"
#include "axis_rotation.h"
#include "normalize3d.h"
#include "vector_products.h"

#define MIN(a, b) ((a) > (b) ? (b) : (a))

/* the weapon definition (the tag data) */
struct s_weapon_magazine_definition
{
	byte flags;
	byte unknown01[0xa - 1];
	short rounds_loaded_maximum;
	short rounds_total_maximum;
	byte unknown0e[0x14 - 0xe];
	short rounds_reloaded;
	byte unknown16[0x18 - 0x16];
	real value_18;
	byte unknown1c[0x38 - 0x1c];
	long reloading_effect;
	byte unknown3c[0x48 - 0x3c];
	long effect_48;
	byte unknown4c[0x54 - 0x4c];
	long conversion_count;
	struct s_ammo_conversion_entry *conversions;
};

struct s_weapon_trigger_definition
{
	byte unknown00[6];
	short behavior;
	byte unknown08[2];
	short primary_barrel;
	byte unknown0c[4];
	real value_10;
	real value_14;
	byte unknown18[4];
	real value_1c;
	real value_20;
	byte unknown24[0x2c - 0x24];
	real charging_time;
	byte unknown30[0x34 - 0x30];
	long effect_tag_index;
	byte unknown38[0x40 - 0x38];
};

struct s_weapon_barrel_definition
{
	dword flag0 : 1;
	dword flag1 : 1;
	dword flag2 : 1;
	dword flag3 : 1;
	dword flag4 : 1;
	dword flag5 : 1;
	dword flag6 : 1;
	dword flag7 : 1;
	dword flag8 : 1;
	dword flag9 : 1;
	dword flag10 : 1;
	dword flag11 : 1;
	dword : 20;
	byte unknown04[0x20 - 4];
	real value_20;
	real value_24;
	short magazine_index;
	short rounds_minimum;
	short rounds_per_shot;
	byte unknown2e[2];
	long name;
	byte unknown34[0x90 - 0x34];
	long projectile_definition_index;
	byte unknown94[0x9c - 0x94];
	real value_9c;
	byte unknowna0[0xa8 - 0xa0];
	real value_a8;
	byte unknownac[0xe4 - 0xac];
	long firing_effect_count;
	struct s_weapon_firing_effect *firing_effects;
};

/* a firing effect of a barrel */
struct s_weapon_firing_effect
{
	byte unknown00[0x18];
	long effect_tag_index;
};

/* an animation graph per player character (16 bytes) */
struct s_weapon_player_animation
{
	byte unknown00[0xc];
	long graph_index;
};

struct s_weapon_definition
{
	byte object_type;
	byte unknown001[0x38 - 1];
	long model_index;
	byte unknown03c[0x12c - 0x3c];
	dword flag0 : 1;
	dword flag1 : 1;
	dword flag2 : 1;
	dword flag3 : 1;
	dword flag4 : 1;
	dword flag5 : 1;
	dword prevents_grenade_throwing : 1;
	dword flag7 : 1;
	dword flag8 : 1;
	dword flag9 : 1;
	dword flag10 : 1;
	dword flag11 : 1;
	dword flag12 : 1;
	dword flag13 : 1;
	dword flag14 : 1;
	dword flag15 : 1;
	dword flag16 : 1;
	dword flag17 : 1;
	dword flag18 : 1;
	dword flag19 : 1;
	dword flag20 : 1;
	dword flag21 : 1;
	dword flag22 : 1;
	dword flag23 : 1;
	dword flag24 : 1;
	dword flag25 : 1;
	dword flag26 : 1;
	dword flag27 : 1;
	dword flag28 : 1;
	dword flag29 : 1;
	dword flag30 : 1;
	dword flag31 : 1;
	byte unknown130[0x1fe - 0x130];
	short zoom_level_count;
	real zoom_magnification_minimum;
	real zoom_magnification_maximum;
	byte unknown208[0x288 - 0x208];
	long animation_weapon_class;
	long animation_weapon_type;
	short value_290;
	short reload_style;
	short value_294;
	byte unknown296[0x2a8 - 0x296];
	long player_animation_count;
	s_weapon_player_animation *player_animations;
	byte unknown2b0[0x2c0 - 0x2b0];
	long magazine_count;
	s_weapon_magazine_definition *magazines;
	long trigger_count;
	s_weapon_trigger_definition *triggers;
	long barrel_count;
	s_weapon_barrel_definition *barrels;
	byte unknown2d8[0x2fc - 0x2d8];
	long overheated_effect;
	byte unknown300[4];
	long overheated_definition_index;
};

/* the weapon (the object data) */
struct s_weapon_barrel
{
	char timer;
	char state;
	short ticks;
	word flag0 : 1;
	word flag1 : 1;
	word flag2 : 1;
	word flag3 : 1;
	word flag4 : 1;
	word flag5 : 1;
	word flag6 : 1;
	word flag7 : 1;
	word : 8;
	word value06;
	byte unknown08[0x14 - 8];
	real value14;
	byte unknown18[0x28 - 0x18];
	real accumulator;
	byte unknown2c[0x34 - 0x2c];
};

struct s_weapon_trigger
{
	char state;
	byte unknown01;
	short timer;
	dword flag0 : 1;
	dword flag1 : 1;
	dword flag2 : 1;
	dword flag3 : 1;
	dword flag4 : 1;
	dword flag5 : 1;
	dword flag6 : 1;
	dword flag7 : 1;
	dword : 24;
	long effect_index;
};

struct s_weapon_magazine
{
	short state;
	short ticks;
	byte unknown04[2];
	short rounds_unloaded;
	short rounds_loaded;
	short rounds_fraction;
	short ticks_0c;
	short ticks_0e;
};

struct s_weapon
{
	long definition_index;
	byte unknown004[0x14 - 4];
	long parent_index;
	byte unknown018[0x12a - 0x18];
	short animation_state_offset;
	union
	{
		byte item_flags;
		struct
		{
			byte in_inventory : 1;
			byte item_flag1 : 1;
			byte item_flag2 : 1;
			byte item_flag3 : 1;
			byte item_flag4 : 1;
			byte item_flag5 : 1;
			byte item_flag6 : 1;
			byte item_flag7 : 1;
		};
	};
	byte unknown12d[0x154 - 0x12d];
	long unit_index;
	byte unknown158[0x16c - 0x158];
	union
	{
		word status_flags;
		struct
		{
			word status_flag0 : 1;
			word status_flag1 : 1;
			word status_flag2 : 1;
			word status_flag3 : 1;
			word status_flag4 : 1;
			word status_flag5 : 1;
			word status_flag6 : 1;
			word status_flag7 : 1;
			word : 8;
		};
	};
	short value_16e;
	byte value_170;
	byte value_171;
	byte value_172;
	char value_173;
	char value_174;
	byte unknown175[2];
	char entry_177;
	long state;
	short state_ticks;
	byte unknown17e[0x184 - 0x17e];
	real heat;
	byte unknown188[0x194 - 0x188];
	long object_index_194;
	byte unknown198[0x1a4 - 0x198];
	s_weapon_barrel barrels[2];
	s_weapon_trigger triggers[2];
	s_weapon_magazine magazines[2];
	byte unknown244[0x24c - 0x244];
	long time_24c;
	long value250;
	c_type_709360 animation_254;
	real value258;
};

struct s_weapon_header
{
	byte unknown00[2];
	byte flags;
	byte unknown03[5];
	s_weapon *weapon;
};

#define WEAPON_GET(index) (((s_weapon_header *)g_4e0300->data)[(index) & 0xffff].weapon)
#define WEAPON_DEFINITION(weapon) ((s_weapon_definition *)g_4e3b44[(weapon)->definition_index & 0xffff].bytes)

/* the unit holding a weapon (a view of the unit) */
struct s_weapon_unit
{
	byte unknown000[0xaa];
	byte object_type;
	byte unknown0ab[0x12a - 0xab];
	short animation_state_offset;
	byte unknown12c[0x13c - 0x12c];
	long player_index;
	byte unknown140[0x212 - 0x140];
	char current_weapon_slot;
	char other_weapon_slot;
	byte unknown214[0x218 - 0x214];
	long weapon_indices[4];
};

struct s_weapon_unit_header
{
	byte unknown00[8];
	s_weapon_unit *unit;
};

/* a sound event of a weapon's animation */
struct s_weapon_sound_event
{
	short type;
	byte unknown02[2];
	long sound_index;
	byte unknown08[8];
	long marker_name;
};

long function_189060(long object_index, short value, point3f const *position, vector3f const *direction, real scale, long tag_index);

#define WEAPON_UNIT_GET(index) (((s_weapon_unit_header *)g_4e0300->data)[(index) & 0xffff].unit)

bool function_100880(long weapon_index, long magazine_index);
bool function_159dd0(long player_index);
bool function_159d40(void);

// @retail 0x100390
bool function_100390(long weapon_index, long barrel_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	bool result = false;

	if (definition->barrel_count > barrel_index)
	{
		s_weapon_barrel *barrel = &weapon->barrels[barrel_index];
		barrel->flag2 = true;
		result = true;
	}
	return result;
}

// @retail 0x1003e0
bool function_1003e0(long weapon_index, long barrel_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	bool result = false;

	if (definition->barrel_count > barrel_index)
	{
		s_weapon_barrel *barrel = &weapon->barrels[barrel_index];
		barrel->flag5 = true;
		result = true;
	}
	return result;
}

// @retail 0x100f00
bool function_100f00(long weapon_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	bool result = true;

	if (weapon->heat >= 1.0f)
	{
		result = false;
	}
	else if (definition->magazine_count > 0 && definition->magazines[0].rounds_loaded_maximum > 0
		&& weapon->magazines[0].rounds_loaded == 0 && weapon->magazines[0].rounds_unloaded == 0)
	{
		result = false;
	}
	return result;
}

// @retail 0x101010
short function_101010(long weapon_index, short field_240)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);

	if (!function_100880(weapon_index, NONE))
	{
		if (field_240 >= 0 && field_240 < definition->zoom_level_count - 1)
		{
			field_240++;
		}
		else
		{
			field_240 = field_240 == definition->zoom_level_count - 1 ? NONE : 0;
		}
	}
	return field_240;
}

// @retail 0x100f70
bool function_100f70(long weapon_index)
{
	return function_101010(weapon_index, NONE) != NONE;
}

// @retail 0x100fd0
bool function_100fd0(long weapon_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);

	return definition->zoom_level_count > 0;
}

// @retail 0x101090
real function_101090(long weapon_index, short field_240)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	real result = 1.0f;

	if (field_240 >= 0 && field_240 < definition->zoom_level_count)
	{
		real fraction;
		real minimum;
		real maximum;

		if (definition->zoom_level_count > 1)
			fraction = (real)field_240 / (real)(definition->zoom_level_count - 1);
		else
			fraction = 0.0f;
		if (definition->zoom_magnification_minimum > 0.0f)
			minimum = definition->zoom_magnification_minimum;
		else
			minimum = 1.0f;
		if (definition->zoom_magnification_maximum > 0.0f)
			maximum = definition->zoom_magnification_maximum;
		else
			maximum = 1.0f;
		result = (real)pow(maximum / minimum, fraction) * minimum;
	}
	return result;
}

// @retail 0x101160
bool function_101160(long weapon_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	bool result = false;

	for (long i = 0; i < definition->trigger_count; i++)
	{
		byte state = weapon->triggers[i].state;
		if (state == 3 || state == 7 || state == 5 || state == 6 || state == 2 && definition->value_294)
			result = true;
	}
	return result;
}

// @retail 0x1011d0
bool function_1011d0(long weapon_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	bool result = false;

	for (long i = 0; i < definition->trigger_count; i++)
	{
		if (weapon->triggers[i].state == 0 && definition->triggers[i].behavior == 5)
			result = true;
	}
	return result;
}

// @retail 0x101240
bool function_101240(long weapon_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);

	bool result = TEST_FIELD_BIT(definition->flag3);
	return result;
}

// @retail 0x1012c0
bool function_1012c0(long weapon_index)
{
	bool result = false;

	if (weapon_index != NONE)
	{
		s_weapon *weapon = WEAPON_GET(weapon_index);
		s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
		result = TEST_FIELD_BIT(definition->flag24);
	}
	return result;
}

// @retail 0x101300
bool function_101300(long weapon_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);

	bool result = TEST_FIELD_BIT(definition->flag28);
	return result;
}

// @retail 0x101340
bool function_101340(long weapon_index)
{
	bool result = false;

	if (weapon_index != NONE)
	{
		s_weapon *weapon = WEAPON_GET(weapon_index);
		s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
		result = TEST_FIELD_BIT(definition->flag18);
	}
	return result;
}

// @retail 0x101380
bool function_101380(long weapon_index)
{
	bool result = false;

	if (weapon_index != NONE)
	{
		s_weapon *weapon = WEAPON_GET(weapon_index);
		s_weapon_definition *definition = WEAPON_DEFINITION(weapon);

		result = TEST_FIELD_BIT(definition->flag20);
		if (g_4e6948->state == 2 && !function_159d40())
			result = false;
	}
	return result;
}

// @retail 0x1013e0
bool function_1013e0(long weapon_index)
{
	bool result = false;

	if (weapon_index != NONE)
	{
		s_weapon *weapon = WEAPON_GET(weapon_index);
		s_weapon_definition *definition = WEAPON_DEFINITION(weapon);

		result = TEST_FIELD_BIT(definition->flag21);
		if (g_4e6948->state == 2 && !function_159d40())
			result = false;
	}
	return result;
}

// @retail 0x101440
bool function_101440(long weapon_index)
{
	bool result = false;

	if (weapon_index != NONE)
	{
		s_weapon *weapon = WEAPON_GET(weapon_index);
		s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
		result = TEST_FIELD_BIT(definition->prevents_grenade_throwing);
		if (weapon->state >= 5 && weapon->state <= 10)
			result = true;
	}
	return result;
}

// @retail 0x101640
bool function_101640(long weapon_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);

	if (TEST_FIELD_BIT(definition->flag22) || TEST_FIELD_BIT(definition->flag23))
		return true;
	return false;
}

// @retail 0x101980
void function_101980(long weapon_index, short rounds_loaded, short magazine_index, short rounds_total)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	s_weapon_magazine_definition *magazine_definition = &definition->magazines[magazine_index];
	short loaded = rounds_loaded < 0 ? 0 : rounds_loaded;
	short unloaded = rounds_total - loaded < 0 ? 0 : rounds_total - loaded;

	weapon->magazines[magazine_index].rounds_loaded = loaded > magazine_definition->rounds_loaded_maximum ? magazine_definition->rounds_loaded_maximum : loaded;
	weapon->magazines[magazine_index].rounds_unloaded = unloaded;
}

// @retail 0x101b10
long function_101b10(long barrel_index, long weapon_index)
{
	long result = 0;

	if (barrel_index >= 0 && barrel_index < 2)
	{
		s_weapon *weapon = WEAPON_GET(weapon_index);
		s_weapon_definition *definition = WEAPON_DEFINITION(weapon);

		result = barrel_index ? 0x110000dc : 0xf0000db;
		if (barrel_index < definition->barrel_count)
		{
			s_weapon_barrel_definition *barrel = &definition->barrels[barrel_index];
			if (barrel->name && barrel->name != NONE)
				result = barrel->name;
		}
	}
	return result;
}

// @retail 0x101d20
bool function_101d20(long weapon_index)
{
	bool result = false;
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);

	if (!definition->magazine_count)
	{
		result = true;
	}
	else
	{
		short i = 0;
		long count = definition->barrel_count;
		if (i < count)
		{
			s_weapon_barrel_definition *barrels = definition->barrels;
			do
			{
				if (barrels[i].value_a8 > 0.0f)
				{
					result = true;
					break;
				}
			}
			while (++i < count);
		}
	}
	return result;
}

// @retail 0x1029d0
bool function_1029d0(long weapon_index, short magazine_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);

	return weapon->magazines[magazine_index].state == 2;
}

static inline s_weapon *weapon_get_102e10(long weapon_index)
{
	long index = weapon_index & 0xffff;
	s_weapon_header *headers = (s_weapon_header *)g_4e0300->data;
	return headers[index].weapon;
}

// @retail 0x102e10
void function_102e10(long weapon_index, short trigger_index)
{
	s_weapon *weapon = weapon_get_102e10(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	s_weapon_trigger_definition *local_172694 = &definition->triggers[trigger_index];

	if (local_172694->charging_time > 0.0f)
	{
		real ticks_real = (real)g_510c54->field_2_3 * local_172694->charging_time;
		long ticks;
		__asm
		{
			fld ticks_real
			fistp ticks
		}
		weapon = weapon_get_102e10(weapon_index);
		weapon->triggers[trigger_index].state = 4;
		weapon->triggers[trigger_index].timer = (short)ticks;
	}
	else
	{
		short barrel_index = local_172694->primary_barrel;
		if (barrel_index != NONE)
		{
			s_weapon_barrel *barrel = &weapon->barrels[barrel_index];
			barrel->flag0 = true;
		}
		weapon = weapon_get_102e10(weapon_index);
		weapon->triggers[trigger_index].state = 0;
		weapon->triggers[trigger_index].timer = 0;
		s_weapon_trigger *trigger = &weapon_get_102e10(weapon_index)->triggers[trigger_index];
		trigger->flag3 = false;
		trigger->flag4 = false;
	}
}

// @retail 0x102f70
void function_102f70(long weapon_index, short barrel_index)
{
	if (barrel_index >= 0 && barrel_index < 2)
	{
		s_weapon_barrel *barrel = &WEAPON_GET(weapon_index)->barrels[barrel_index];
		if (barrel->state != 1)
			barrel->flag6 = false;
	}
}

// @retail 0x103a90
bool function_103a90(long weapon_index, short trigger_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	s_weapon_trigger_definition *trigger = &definition->triggers[trigger_index];
	bool result = true;

	if (trigger->primary_barrel != NONE)
	{
		short barrel_index = trigger->primary_barrel;

		if (barrel_index < definition->barrel_count && weapon->barrels[barrel_index].state)
			result = false;
	}
	if (weapon->heat >= 1.0f)
		result = false;
	return result;
}

void function_b7360(long object_index);

// @retail 0x101740
void function_101740(long weapon_index, long other_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon *other = WEAPON_GET(other_index);

	function_b7360(weapon_index);
	function_b7360(other_index);
	if (weapon->definition_index == other->definition_index)
	{
		s_weapon_definition *definition = WEAPON_DEFINITION(weapon);

		for (long i = 0; i < definition->magazine_count; i++)
		{
			s_weapon_magazine_definition *magazine_definition = &definition->magazines[i];
			s_weapon_magazine *magazine = &weapon->magazines[i];
			s_weapon_magazine *other_magazine = &other->magazines[i];

			if (magazine->rounds_unloaded < magazine_definition->rounds_total_maximum && other_magazine->rounds_unloaded > 0)
			{
				long space = magazine_definition->rounds_total_maximum - magazine->rounds_unloaded;
				short count = (short)(other_magazine->rounds_unloaded <= space ? other_magazine->rounds_unloaded : space);
				magazine->rounds_unloaded += count;
				other_magazine->rounds_unloaded -= count;
			}
			if (magazine->rounds_unloaded < magazine_definition->rounds_total_maximum && other_magazine->rounds_loaded > 0)
			{
				long space = magazine_definition->rounds_total_maximum - magazine->rounds_unloaded;
				short count = (short)(other_magazine->rounds_loaded <= space ? other_magazine->rounds_loaded : space);
				magazine->rounds_unloaded += count;
				other_magazine->rounds_loaded -= count;
			}
		}
		if (weapon->heat > other->heat)
		{
			real heat = weapon->heat;
			weapon->heat = other->heat;
			other->heat = heat;
		}
	}
}

// @retail 0x102a00
void function_102a00(long weapon_index, long trigger_index, bool flag)
{
	if (weapon_index != NONE)
	{
		s_weapon *weapon = WEAPON_GET(weapon_index);

		if (trigger_index >= 0 && trigger_index < WEAPON_DEFINITION(weapon)->trigger_count)
		{
			s_weapon_trigger *trigger = &weapon->triggers[trigger_index];

			if (flag)
				trigger->flag7 = true;
			else
				trigger->flag7 = false;
			function_b7360(weapon_index);
		}
	}
}

// @retail 0x103dd0
void function_103dd0(long weapon_index, short barrel_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	s_weapon_barrel_definition *barrel_definition = &definition->barrels[barrel_index];
	s_weapon_barrel *barrel = &weapon->barrels[barrel_index];

	barrel->timer = 0;
	barrel->value06 = 0;
	barrel->state = 0;
	if (!TEST_FIELD_BIT(barrel_definition->flag11))
	{
		barrel = &WEAPON_GET(weapon_index)->barrels[barrel_index];
		barrel->flag0 = false;
	}
}

// @retail 0x105740
void function_105740(long weapon_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);

	switch (weapon->state)
	{
	case 3:
	{
		s_weapon_barrel_definition *barrel_definition = &WEAPON_DEFINITION(weapon)->barrels[0];
		if (barrel_definition->value_9c > 0.0f && TEST_FIELD_BIT(barrel_definition->flag4))
			weapon->barrels[0].value14 = 1.0f;
		break;
	}
	case 4:
	{
		s_weapon_barrel_definition *barrel_definition = &WEAPON_DEFINITION(weapon)->barrels[1];
		if (barrel_definition->value_9c > 0.0f && TEST_FIELD_BIT(barrel_definition->flag4))
			weapon->barrels[1].value14 = 1.0f;
		break;
	}
	}
}

// @retail 0x105ba0
long function_105ba0(short type, bool flag)
{
	long result = NONE;

	switch (type)
	{
	case 1:
		result = flag ? 7 : 8;
		break;
	case 2:
		result = 9;
		break;
	case 3:
		result = flag ? 10 : 11;
		break;
	case 4:
		break;
	default:
		__assume(0);
	}
	return result;
}

// Clears the weapon's animation; the pair is cleared through a reference, the only form with which 0xfdad0 (which inlines this) matches.
// @retail 0x105be0
void function_105be0(long weapon_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	c_type_709360 &animation = weapon->animation_254;

	animation.graph_index = NONE;
	animation.index = NONE;
	weapon->value258 = 0.0f;
	weapon->value250 = NONE;
}
// @retail 0x106030
bool function_106030(long weapon_index)
{
	bool result = false;

	if (g_4e6948->state == 2)
	{
		s_weapon *weapon = WEAPON_GET(weapon_index);

		if (weapon->item_flags & 1)
		{
			long unit_index = weapon->unit_index;

			if (unit_index != NONE)
			{
				s_weapon_unit *unit = WEAPON_UNIT_GET(unit_index);

				if (unit->player_index != NONE && function_159dd0(unit->player_index))
					result = true;
			}
		}
	}
	return result;
}

static __forceinline void weapon_magazine_rounds_unloaded(s_weapon *weapon, long magazine_index, bool infinite, long &rounds)
{
	if (infinite)
	{
		s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
		if (definition->magazine_count > magazine_index)
			rounds += definition->magazines[magazine_index].rounds_total_maximum;
	}
	else
	{
		rounds += weapon->magazines[magazine_index].rounds_unloaded;
	}
}

// @retail 0x1008f0
long function_1008f0(long magazine_index, long weapon_index, bool weapon_only)
{
	long rounds = 0;
	s_weapon *weapon = WEAPON_GET(weapon_index);
	long magazine_offset = magazine_index * sizeof(s_weapon_magazine);
	bool infinite = function_106030(weapon_index);
	{
		if (infinite)
		{
			s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
			if (definition->magazine_count > magazine_index)
				rounds += definition->magazines[magazine_index].rounds_total_maximum;
		}
		else
		{
			s_weapon_magazine const *magazine = (s_weapon_magazine const *)((byte const *)weapon->magazines + magazine_offset);
			rounds += magazine->rounds_unloaded;
		}
	}

	if (weapon->unit_index != NONE && !weapon_only)
	{
		s_weapon_unit *unit = WEAPON_UNIT_GET(weapon->unit_index);

		for (long i = 0; i < 4; i++)
		{
			long other_index = unit->weapon_indices[i];

			if (other_index != NONE && other_index != weapon_index)
			{
				s_weapon *other = WEAPON_GET(other_index);
				if (other->definition_index == weapon->definition_index)
				{
					weapon_magazine_rounds_unloaded(other, magazine_index, infinite, rounds);
				}
			}
		}
	}
	return rounds;
}

// @retail 0x100b40
long function_100b40(long magazine_index, long weapon_index, bool weapon_only)
{
	s_weapon_magazine *magazine = &WEAPON_GET(weapon_index)->magazines[magazine_index];

	return function_1008f0(magazine_index, weapon_index, weapon_only) + magazine->rounds_loaded;
}

// @retail 0x103e60
void function_103e60(long weapon_index, short barrel_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	s_weapon_barrel_definition *barrel_definition = &definition->barrels[barrel_index];
	s_weapon_barrel *barrel = &weapon->barrels[barrel_index];
	real total = (real)g_510c54->field_2_3 * barrel_definition->value_20;
	real partial = (1.0f - barrel_definition->value_24) * total;
	long ticks = (long)floor(partial);
	real fraction = (real)(total - floor(total));

	barrel->accumulator += fraction;
	if (barrel->accumulator >= 1.0f)
	{
		real whole = (real)floor(barrel->accumulator);
		barrel->accumulator -= whole;
		ticks += (long)whole;
	}
	barrel->ticks = (short)ticks;
	barrel->state = 2;
}

// @retail 0x103f60
void function_103f60(long weapon_index, short barrel_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	s_weapon_barrel_definition *barrel_definition = &definition->barrels[barrel_index];
	s_weapon_barrel *barrel = &weapon->barrels[barrel_index];
	long total_ticks = (long)floor(g_510c54->field_2_3 * barrel_definition->value_20);
	long skipped_ticks = (long)floor((1.0f - barrel_definition->value_24) * g_510c54->field_2_3 * barrel_definition->value_20);
	long ticks = total_ticks - skipped_ticks;

	barrel->state = 3;
	barrel->ticks = (short)ticks;
	if (!ticks)
		function_103dd0(weapon_index, barrel_index);
}

// @retail 0x105dd0
void __stdcall function_105dd0(long object_index, real frame, s_weapon_sound_event *event)
{
	if (event->type == 1 && event->sound_index != NONE)
	{
		s_object_marker marker;

		if (event->marker_name == NONE || event->marker_name == 0x600008a || function_b8d30(object_index, event->marker_name, &marker, 1, false) < 1)
		{
			marker.node_index = 0;
			marker.node_matrix.position = *g_468788;
			marker.node_matrix.forward = *g_4687a8;
		}
		function_189060(object_index, marker.node_index, &marker.node_matrix.position, &marker.node_matrix.forward, 1.0f, event->sound_index);
	}
}

long function_101f20(long object_index);
bool function_1061c0(long object_index, long *out_index, byte *out_entry);

/* the weapon's control flags from its holder: a word, passed by value */
struct s_weapon_control_flags
{
	word bits;
};

// @retail 0x100430
void function_100430(long weapon_index, s_weapon_control_flags value, real amount)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);

	weapon->value_16e = (short)value.bits;
	weapon->value_170 = (byte)(long)(amount * 255.0f);
	if (definition->trigger_count > 0 && definition->triggers[0].behavior == 5 && weapon->triggers[0].state != 6)
	{
		long unit_index = function_101f20(weapon_index);

		if (unit_index != NONE && WEAPON_UNIT_GET(unit_index)->player_index != NONE)
		{
			long object_index;
			byte entry;

			if (function_1061c0(unit_index, &object_index, &entry))
			{
				weapon->object_index_194 = object_index;
				weapon->entry_177 = entry;
				weapon->time_24c = g_510c54->game_time;
			}
		}
	}
	if (value.bits & 0x1df)
		function_b7360(weapon_index);
}

/* a view of the player (the player data, 0x21c bytes) */
struct s_weapon_player
{
	byte unknown000[0x28];
	short value_28;
	byte unknown02a[2];
	long unit_index;
	byte unknown030[0x88 - 0x30];
	char character_index;
};

#define WEAPON_PLAYER_GET(index) ((s_weapon_player *)(g_4e8c24->data + ((index) & 0xffff) * 0x21c))

struct s_model_definition_view
{
	byte unknown00[0x14];
	long animation_graph_index;
};


long function_101ec0(long object_index);

// @retail 0x101b80
bool function_101b80(long weapon_index, short barrel_index, point3f *point)
{
	s_object_marker markers[64];
	bool result = false;
	long object_index = function_101ec0(weapon_index);
	long marker_name = function_101b10(barrel_index, weapon_index);
	short count = function_b8d30(object_index, marker_name, markers, 64, false);

	if (count > 0)
	{
		*point = *g_468788;
		for (short i = 0; i < count; i++)
		{
			point3f *position = &markers[i].matrix.position;
			point->x = position->x + point->x;
			point->y = position->y + point->y;
			point->z = position->z + point->z;
		}

		real scale = 1.0f / (real)count;
		point->x *= scale;
		point->y *= scale;
		point->z *= scale;
		result = true;
	}
	return result;
}

// @retail 0x1060a0
void function_1060a0(long weapon_index, long unit_index)
{
	s_weapon_definition *definition = WEAPON_DEFINITION(WEAPON_GET(weapon_index));

	if (definition->model_index != NONE)
	{
		long graph_index = ((s_model_definition_view *)g_4e3b44[definition->model_index & 0xffff].bytes)->animation_graph_index;
		if (graph_index != NONE)
			function_1ddaf0((s_graph_tag *)g_4e3b44[graph_index & 0xffff].bytes);
	}
	if (unit_index != NONE)
	{
		s_weapon_unit *unit = WEAPON_UNIT_GET(unit_index);

		if (WEAPON_UNIT_GET(unit_index)->animation_state_offset != NONE)
		{
			s_animation_state *state = (s_animation_state *)((byte *)unit + unit->animation_state_offset);

			state->resources_request(0x7000101, definition->animation_weapon_class, definition->animation_weapon_type, true, false);
			if (unit->player_index != NONE)
			{
				s_weapon_player *player = WEAPON_PLAYER_GET(unit->player_index);

				if (player->value_28 != NONE)
				{
					long character_index = player->character_index;

					if (character_index >= 0 && character_index < definition->player_animation_count)
					{
						s_weapon_player_animation *player_animation = &definition->player_animations[character_index];

						if (player_animation->graph_index != NONE)
							function_1ddaf0((s_graph_tag *)g_4e3b44[player_animation->graph_index & 0xffff].bytes);
					}
				}
			}
		}
	}
}

bool function_17b160(long effect_index, long tag_index);

/* the group tag of a tag instance */
struct s_tag_group_view
{
	dword group_tag;
};

// @retail 0x1039a0
long function_1039a0(long object_index, long tag_index, long effect_index, real scale_a, real scale_b)
{
	long result = NONE;

	if (tag_index != NONE)
	{
		long owner_index = function_101ec0(object_index);
		s_weapon *weapon = WEAPON_GET(object_index);
		long unit_index = NONE;

		if (TEST_FIELD_BIT(weapon->in_inventory))
			unit_index = weapon->unit_index;
		switch (((s_tag_group_view *)&g_4e3b44[(short)tag_index])->group_tag)
		{
		case 'effe':
			result = effect_index;
			if (!function_17b160(effect_index, tag_index))
				result = function_176780(tag_index, (s_effect_owner const *)NULL, owner_index, scale_a, scale_b, NULL, NULL);
			break;
		case 'snd!':
			function_189060(unit_index, NONE, g_468788, g_4687a8, scale_a, tag_index);
			break;
		}
	}
	return result;
}

long function_1766b0(long object_index, long tag_index, long unknown34, long unknown38, short unknown3c);

__declspec(noinline) long function_103a60(long object_index, long tag_index);

// @retail 0x103a60
long function_103a60(long object_index, long tag_index)
{
	long result = NONE;

	if (tag_index != NONE)
	{
		long owner_index = function_101ec0(object_index);
		if (owner_index != NONE)
			result = function_1766b0(owner_index, tag_index, 0, 0, 0);
	}
	return result;
}

real function_fa7b0(long definition_index, real distance);

// @retail 0x100ea0
real weapon_barrel_estimate_time_to_target(long weapon_index, short barrel_index, real distance)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	real result = 0.0f;

	if (barrel_index >= 0 && barrel_index < definition->barrel_count)
	{
		s_weapon_barrel_definition *barrel = &definition->barrels[barrel_index];
		if (barrel->projectile_definition_index != NONE)
			result = function_fa7b0(barrel->projectile_definition_index, distance);
	}
	return result;
}

long function_166244(long key);
void function_ee680(long user_index, long state, long secondary, long weapon_index);

static inline long user_get_unit_index(long user_index)
{
	bool valid = false;
	long player_index;

	if (user_index != NONE)
	{
		player_index = g_4e8c20->entries[user_index];
		valid = player_index != NONE;
	}
	if (valid)
		return WEAPON_PLAYER_GET(player_index)->unit_index;
	return NONE;
}

// @retail 0x105fa0
void function_105fa0(long weapon_index, long state)
{
	long user_index = function_166244(weapon_index);
	long unit_index = user_get_unit_index(user_index);
	long secondary = 0;

	if (unit_index != NONE)
	{
		s_weapon_unit *unit = WEAPON_UNIT_GET(unit_index);
		short slot = unit->current_weapon_slot;
		long current_weapon_index = NONE;

		if (slot != NONE)
			current_weapon_index = unit->weapon_indices[slot];
		secondary = current_weapon_index != weapon_index;
	}
	function_ee680(user_index, state, secondary, weapon_index);
}

bool function_cd660(long unit_index);
long function_cbd50(long unit_index, short weapon_index);

// @retail 0x101690
bool function_101690(long weapon_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	bool result = false;

	if (weapon->parent_index != NONE && ((1 << WEAPON_UNIT_GET(weapon->parent_index)->object_type) & 3))
	{
		if (function_cd660(weapon->parent_index) &&
			(weapon_index == function_cbd50(weapon->parent_index, WEAPON_UNIT_GET(weapon->parent_index)->current_weapon_slot) ||
			weapon_index == function_cbd50(weapon->parent_index, WEAPON_UNIT_GET(weapon->parent_index)->other_weapon_slot)))
			result = true;
		else
			result = false;
	}
	return result;
}

bool function_fa580(real speed, point3f const *origin, point3f const *target, vector3f *direction,
	real *distance, real *speed_out, real *time);
bool function_fa6a0(long definition_index, real const *speed_override, point3f const *origin, point3f const *target,
	real *unknown2, real const *unknown3, real const *unknown4, bool unknown5, vector3f *direction, real *speed_out,
	real *time, real *distance, bool *linear);

/* distance comes before speed_out: retail's caller (0x1ffbd0) loads distance (edx) before
   speed_out (eax), which our build does only in this declared order */
// @retail 0x100dd0
bool weapon_barrel_aim(long weapon_index, short barrel_index, point3f const *origin, point3f const *target,
	real const *unknown3, bool unknown5, vector3f *direction, real *time, real *distance, real *speed_out, bool *linear)
{
	bool result = false;
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);

	if (barrel_index >= 0 && barrel_index < definition->barrel_count)
	{
		s_weapon_barrel_definition *barrel = &definition->barrels[barrel_index];

		if (barrel->projectile_definition_index != NONE)
		{
			function_fa6a0(barrel->projectile_definition_index, NULL, origin, target, NULL, unknown3, NULL, unknown5,
				direction, speed_out, time, distance, linear);
			result = true;
		}
		else
		{
			result = function_fa580(1.0f, origin, target, direction, distance, speed_out, time);
			if (linear)
				*linear = true;
		}
	}
	return result;
}

long first_person_weapon_state_animation(short state);
short first_person_weapon_animation_ticks(long weapon_index, long animation_name, short type);

// @retail 0x105a80
void function_105a80(short state, long weapon_index, short magazine_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_magazine *magazine = &weapon->magazines[magazine_index];
	s_weapon_magazine_definition *magazine_definition = &WEAPON_DEFINITION(weapon)->magazines[magazine_index];
	bool empty = magazine->rounds_loaded == 0;
	short secondary_ticks = NONE;
	short ticks = NONE;
	long first_person_state = NONE;

	switch (state)
	{
	case 6:
	{
		real time = (real)g_510c54->field_2_3 * magazine_definition->value_18;
		long rounded;

		__asm
		{
			fld time
			fistp rounded
		}
		ticks = (short)rounded;
		break;
	}
	case 1:
	case 2:
	case 3:
	case 4:
		first_person_state = function_105ba0(state, empty);
		if (first_person_state != NONE)
		{
			long animation = first_person_weapon_state_animation((short)first_person_state);

			ticks = first_person_weapon_animation_ticks(weapon_index, animation, 0);
			if (state == 2)
				secondary_ticks = NONE;
			else
				secondary_ticks = first_person_weapon_animation_ticks(weapon_index, animation, 3);
		}
		break;
	case 0:
		break;
	case 5:
		break;
	default:
		__assume(0);
	}
	magazine->state = state;
	magazine->ticks = ticks;
	magazine->ticks_0c = secondary_ticks;
	magazine->ticks_0e = secondary_ticks;
	if (first_person_state != NONE)
		function_105fa0(weapon_index, first_person_state);
}

/* the item flags of a weapon as the item code declares them */
struct s_weapon_item_flags_view
{
	byte unknown000[0x12c];
	union
	{
		byte flags;
		struct
		{
			word in_inventory : 1;
			word flag1 : 1;
			word flag2 : 1;
			word flag3 : 1;
			word flag4 : 1;
			word flag5 : 1;
			word flag6 : 1;
			word flag7 : 1;
			word : 8;
		};
	};
};

static inline long weapon_get_owner_unit_index(long weapon_index);

// @retail 0x101db0
void function_101db0(long weapon_index, real heat)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	bool overheat_disabled = false;
	long unit_index = weapon_get_owner_unit_index(weapon_index);

	if (unit_index != NONE)
	{
		s_weapon_unit *unit = WEAPON_UNIT_GET(unit_index);

		if (unit->player_index != NONE)
			overheat_disabled = function_159dd0(unit->player_index);
	}
	if (TEST_FIELD_BIT(((s_weapon_item_flags_view *)weapon)->flag3) && weapon->heat < 1.0f && !overheat_disabled)
	{
		weapon->heat = heat + weapon->heat;
		if (weapon->heat >= 1.0f)
		{
			weapon->heat = 1.0f;
			function_1039a0(weapon_index, definition->overheated_effect, NONE, 0.0f, 0.0f);
			if (definition->overheated_definition_index != NONE)
				weapon->definition_index = definition->overheated_definition_index;
		}
	}
}

// @retail 0x105840
void function_105840(long weapon_index)
{
	s_weapon_definition *definition = WEAPON_DEFINITION(WEAPON_GET(weapon_index));

	if (definition->barrel_count > 0)
	{
		s_weapon_barrel_definition *barrel = &definition->barrels[0];

		if (barrel->firing_effect_count > 0)
		{
			long effect_tag_index = barrel->firing_effects[0].effect_tag_index;

			if (effect_tag_index != NONE)
				function_1039a0(weapon_index, effect_tag_index, NONE, 1.0f, 0.0f);
		}
	}
}

void function_c86e0(long unit_index, bool keep_weapon_zoom);

/* the unit holding a weapon, if it is held */
static inline long weapon_get_owner_unit_index(long weapon_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	long result = NONE;

	if (TEST_FIELD_BIT(weapon->in_inventory))
		result = weapon->unit_index;
	return result;
}

// @retail 0x103b10
void function_103b10(long weapon_index, short trigger_index)
{
	long unit_index = weapon_get_owner_unit_index(weapon_index);
	s_weapon *weapon = WEAPON_GET(weapon_index);

	weapon->triggers[trigger_index].state = 3;
	weapon->triggers[trigger_index].timer = 0;
	if (unit_index != NONE)
		function_c86e0(unit_index, true);
}

// @retail 0x103b70
void function_103b70(long weapon_index, short trigger_index)
{
	long unit_index = weapon_get_owner_unit_index(weapon_index);
	s_weapon *weapon = WEAPON_GET(weapon_index);

	weapon->triggers[trigger_index].state = 7;
	weapon->triggers[trigger_index].timer = 0;
	if (unit_index != NONE)
		function_c86e0(unit_index, true);
}

// @retail 0x103bd0
void function_103bd0(long weapon_index, short trigger_index)
{
	long unit_index = weapon_get_owner_unit_index(weapon_index);
	s_weapon *weapon = WEAPON_GET(weapon_index);
	long ticks = ((s_game_time_globals const volatile *)g_510c54)->field_2_3;

	weapon->triggers[trigger_index].timer = (short)ticks;
	weapon->triggers[trigger_index].state = 6;
	if (unit_index != NONE)
		function_c86e0(unit_index, true);
}

// @retail 0x103c40
void function_103c40(long weapon_index, short trigger_index)
{
	long unit_index = weapon_get_owner_unit_index(weapon_index);
	real time = (real)g_510c54->field_2_3 * 0.5f;
	long ticks;
	s_weapon *weapon;

	__asm
	{
		fld time
		fistp ticks
	}
	weapon = WEAPON_GET(weapon_index);
	weapon->triggers[trigger_index].state = 5;
	weapon->triggers[trigger_index].timer = (short)ticks;
	if (unit_index != NONE)
		function_c86e0(unit_index, true);
}

// @retail 0x103ce0
void function_103ce0(long weapon_index, short trigger_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_trigger_definition *local_172694 = &WEAPON_DEFINITION(weapon)->triggers[trigger_index];
	s_weapon_trigger *trigger = &weapon->triggers[trigger_index];
	long unit_index = weapon_get_owner_unit_index(weapon_index);
	real time;
	long ticks;

	trigger->effect_index = function_1039a0(weapon_index, local_172694->effect_tag_index, NONE, 0.0f, 0.0f);
	time = (real)g_510c54->field_2_3 * local_172694->value_1c;
	__asm
	{
		fld time
		fistp ticks
	}
	weapon = WEAPON_GET(weapon_index);
	weapon->triggers[trigger_index].state = 1;
	weapon->triggers[trigger_index].timer = (short)ticks;
	if (unit_index != NONE)
		function_c86e0(unit_index, true);
}

// @retail 0x102c60
void function_102c60(long weapon_index, short magazine_index, bool interrupted)
{
	s_weapon_magazine *magazine = &WEAPON_GET(weapon_index)->magazines[magazine_index];

	if (!interrupted && magazine->state == 3)
		function_105fa0(weapon_index, 12);
	else if (interrupted || magazine->state != 4)
		function_105fa0(weapon_index, 0);
	function_105a80(5, weapon_index, magazine_index);
}

// @retail 0x104080
void __stdcall function_104080(long weapon_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	short index;

	for (index = 0; index < definition->trigger_count; index++)
	{
		s_weapon_trigger *trigger = &weapon->triggers[index];

		trigger->state = 0;
		trigger->timer = 0;
	}
	for (index = 0; index < definition->magazine_count; index++)
		function_105a80(0, weapon_index, index);
	function_105be0(weapon_index);
	function_b7360(weapon_index);
}

struct s_object;
s_object *function_badc0(long object_index, dword type_mask);

/* a unit's definition: its campaign metagame type at +0xc0 */
struct s_weapon_unit_definition
{
	byte unknown000[0xc0];
	short metagame_type;
};

// @retail 0x101c80
void function_101c80(long weapon_index, long unit_index)
{
	s_weapon_definition *definition = WEAPON_DEFINITION(WEAPON_GET(weapon_index));

	if (TEST_FIELD_BIT(definition->flag26) && g_4e6948->state == 1)
	{
		long *unit = (long *)function_badc0(unit_index, 3);

		if (unit)
		{
			real scale = 1.0f;
			long type = ((s_weapon_unit_definition *)g_4e3b44[*unit & 0xffff].bytes)->metagame_type;

			if (type >= 4 && type <= 5)
				scale = 0.25f;
			function_101db0(weapon_index, scale * 0.1f);
		}
	}
}

void __stdcall function_c9d00(long unit_index, long weapon_index, long state);

/* whether a weapon in a state may change to another: anything may replace
   state 0, states 1 and 2 only by the same or a later state */
static inline bool weapon_state_replaceable(long current, long state)
{
	bool result = false;

	switch (current)
	{
	case 0:
		result = true;
		break;
	case 1:
	case 2:
		result = state >= current;
		break;
	}
	return result;
}

/* puts a weapon in a state and plays the state's animation */
// @retail 0x1058b0
bool function_1058b0(long weapon_index, long state, bool force)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	bool result = false;

	function_b7360(weapon_index);
	if (force || weapon_state_replaceable(weapon->state, state))
	{
		s_weapon *current = WEAPON_GET(weapon_index);
		if (current->animation_state_offset != NONE)
		{
			s_animation_state *animation = (s_animation_state *)((byte *)weapon + weapon->animation_state_offset);
			long set;

			switch (state)
			{
			case 0:
				set = 0x400000c;
				break;
			case 1:
				set = 0x6000006;
				break;
			case 2:
				set = 0x6000007;
				break;
			case 3:
				set = 0x9000004;
				break;
			case 4:
				set = 0x9000005;
				break;
			case 5:
				set = 0x8000002;
				break;
			case 6:
				set = 0x8000002;
				break;
			case 7:
				set = 0x9000009;
				break;
			case 8:
				set = 0x9000009;
				break;
			case 9:
				set = 0x5000024;
				break;
			case 10:
				set = 0x8000025;
				break;
			default:
				__assume(0);
			}

			long state_flags = 0x82;

			if (set == 0x400000c)
				state_flags = 0x96;
			long weapon_class = 0x7000001;
			long unit_index = function_101f20(weapon_index);

			if (unit_index != NONE && function_cd660(unit_index))
				weapon_class = 0x400054b;
			if (animation->animation_set(0x7000101, weapon_class, 0x7000001, set, state_flags, 0x3f))
			{
				weapon->state = state;
			}
			else if (weapon_class == 0x400054b &&
				animation->animation_set(0x7000101, 0x7000001, 0x7000001, set, state_flags, 0x3f))
			{
				weapon->state = state;
			}
		}
		weapon = WEAPON_GET(weapon_index);
		if (TEST_FIELD_BIT(weapon->in_inventory) && weapon->unit_index != NONE)
			function_c9d00(weapon->unit_index, weapon_index, state);
		result = true;
	}
	return result;
}

/* puts a weapon in state 10 back to state 0 */
// @retail 0x100350
bool function_100350(long weapon_index)
{
	bool result = false;

	if (WEAPON_GET(weapon_index)->state == 10)
	{
		function_1058b0(weapon_index, 0, true);
		result = true;
	}
	return result;
}
// @retail 0x105800
void function_105800(long weapon_index)
{
	switch (WEAPON_GET(weapon_index)->state)
	{
	case 7:
	case 8:
	case 10:
		break;
	default:
		function_1058b0(weapon_index, 0, true);
	}
}

long function_101e80(long object_index);

/* starts reloading a magazine of a weapon, if it can */
// @retail 0x102a80
bool function_102a80(long weapon_index, short magazine_index)
{
	long const *weapon_reference = &weapon_index;
	s_weapon *weapon = WEAPON_GET(*weapon_reference);
	s_weapon_magazine *magazine = &weapon->magazines[magazine_index];
	s_weapon_magazine_definition *magazine_definition = &WEAPON_DEFINITION(weapon)->magazines[magazine_index];
	bool result = false;
	short state;

	if (WEAPON_DEFINITION(weapon)->reload_style == 1)
	{
		if (magazine->state == 3 || magazine->state == 4)
			state = 3;
		else
			state = 2;
	}
	else
	{
		state = 1;
	}
	switch (magazine->state)
	{
	case 4:
		if (state != 3)
			break;
	case 0:
	case 5:
		if ((byte)function_101e80(weapon_index) && function_1008f0(magazine_index, weapon_index, false) > 0 &&
			magazine->rounds_loaded < magazine_definition->rounds_loaded_maximum)
		{
			function_1058b0(weapon_index, magazine_index + 5, false);
			function_105a80(state, weapon_index, magazine_index);
			function_1039a0(weapon_index, magazine_definition->reloading_effect, NONE, 0.0f, 0.0f);
			result = true;
		}
		break;
	}
	return result;
}

static inline s_weapon_barrel *weapon_barrel_get(long weapon_index, short barrel_index)
{
	s_weapon_barrel *result = NULL;

	if (barrel_index >= 0 && barrel_index < 2)
		result = &WEAPON_GET(weapon_index)->barrels[barrel_index];
	return result;
}

/* reloads a magazine of a weapon: resets its triggers and barrels */
// @retail 0x101490
bool function_101490(long weapon_index, long magazine_index)
{
	long const volatile *weapon_reference = &weapon_index;
	s_weapon_definition *definition = WEAPON_DEFINITION(WEAPON_GET(weapon_index));
	bool result = false;

	if (magazine_index >= 0 && magazine_index < definition->magazine_count &&
		function_102a80(weapon_index, (short)magazine_index))
	{
		long i;

		result = true;
		function_b7360(weapon_index);
		for (i = 0; i < definition->trigger_count; i++)
		{
			s_weapon_header *headers = (s_weapon_header *)((s_record_pool volatile *)g_4e0300)->data;
			s_weapon *weapon = headers[weapon_index & 0xffff].weapon;
			weapon->triggers[(short)i].state = 0;
			weapon->triggers[(short)i].timer = 0;
		}
		for (i = 0; i < definition->barrel_count; i++)
		{
			if ((short)i >= 0 && (short)i < 2)
			{
				s_weapon_barrel *barrel = &WEAPON_GET(weapon_index)->barrels[(short)i];
				if (barrel->state != 1)
					barrel->flag6 = false;
			}
			if (definition->reload_style != 1)
				function_103dd0(*weapon_reference, (short)i);
		}
	}
	return result;
}
/* finds a weapon's animation (its overlay, else the animation) in the graph
   for its holder's character, and makes it the weapon's current one */
// @retail 0x105c20
bool __stdcall function_105c20(long weapon_index, long animation_name)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	bool result = false;

	function_105be0(weapon_index);
	if (weapon->unit_index != NONE)
	{
		long player_index = WEAPON_UNIT_GET(weapon->unit_index)->player_index;

		if (player_index != NONE)
		{
			long character_index = WEAPON_PLAYER_GET(player_index)->character_index;

			if (character_index >= 0 && character_index < definition->player_animation_count)
			{
				s_weapon_player_animation *player_animation = &definition->player_animations[character_index];

				if (player_animation->graph_index != NONE)
				{
					s_animation_state state;

					if (state.initialize(player_animation->graph_index, NONE, true))
					{
						c_type_709360 animation_id = state.overlay_or_animation_get(NONE, animation_name, NONE);

						if (animation_id.index != NONE)
						{
							long graph_index = player_animation->graph_index;

							weapon->value250 = graph_index;
							weapon->animation_254 = animation_id;
							weapon->value258 = 0.0f;
							function_b7360(weapon_index);
							result = true;
						}
					}
					state.channels_clear_partial();
				}
			}
		}
	}
	return result;
}
/* the unit holding a weapon in its inventory, and whether that unit holds
   two weapons (0x101f20 and 0xcd660, inlined) */
static inline long weapon_inventory_unit_get(long weapon_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	long result = NONE;

	if (TEST_FIELD_BIT(weapon->in_inventory) && weapon->unit_index != NONE)
		result = weapon->unit_index;
	return result;
}

static inline bool unit_dual_wielding(long unit_index)
{
	s_weapon_unit *unit = WEAPON_UNIT_GET(unit_index);

	return unit->current_weapon_slot != NONE && unit->other_weapon_slot != NONE;
}

/* puts a weapon away: resets its triggers and barrels, and plays its
   put-away animation (state 10) */
/* The animation block reads the holder and its two weapon slots through one
   copy of the object pool, and the holder check is 0xc9d00's text for state 10
   with its own pool copy, its dead comparison kept as before; where each pool
   copy is read sets which operand of the lookups after it comes first. */
// @retail 0x100130
bool __stdcall function_100130(long weapon_index, bool immediate)
{
	bool result = false;
	s_weapon *weapon = weapon_get_102e10(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	long i;

	for (i = 0; i < definition->trigger_count; i++)
	{
		s_weapon *owner = WEAPON_GET(weapon_index);

		owner->triggers[(short)i].state = 0;
		owner->triggers[(short)i].timer = 0;
	}
	for (i = 0; i < definition->barrel_count; i++)
		function_103e60(weapon_index, (short)i);

	s_record_pool *objects = g_4e0300;
	s_weapon *current = WEAPON_GET(weapon_index);

	function_b7360(weapon_index);
	if (immediate || weapon_state_replaceable(current->state, 10))
	{
		s_weapon *animated = ((s_weapon_header *)objects->data)[weapon_index & 0xffff].weapon;

		if (animated->animation_state_offset != NONE)
		{
			s_animation_state *animation = (s_animation_state *)((byte *)current + current->animation_state_offset);
			long weapon_class = 0x7000001;
			long unit_index = NONE;

			if (TEST_FIELD_BIT(animated->in_inventory) && animated->unit_index != NONE)
				unit_index = animated->unit_index;
			if (unit_index != NONE &&
				((s_weapon_unit_header *)objects->data)[unit_index & 0xffff].unit->current_weapon_slot != NONE &&
				((s_weapon_unit_header *)objects->data)[unit_index & 0xffff].unit->other_weapon_slot != NONE)
				weapon_class = 0x400054b;
			if (animation->animation_set(0x7000101, weapon_class, 0x7000001, 0x8000025, 0x82, 0x3f))
			{
				current->state = 10;
			}
			else if (weapon_class == 0x400054b &&
				animation->animation_set(0x7000101, 0x7000001, 0x7000001, 0x8000025, 0x82, 0x3f))
			{
				current->state = 10;
			}
		}

		s_record_pool *units = g_4e0300;
		s_weapon *put_away = WEAPON_GET(weapon_index);

		if (TEST_FIELD_BIT(put_away->in_inventory) && put_away->unit_index != NONE)
		{
			short slot = ((s_weapon_unit_header *)units->data)[put_away->unit_index & 0xffff].unit->current_weapon_slot;
			long current_weapon_index = NONE;

			if (slot != NONE)
				current_weapon_index = ((s_weapon_unit_header *)units->data)[put_away->unit_index & 0xffff].unit->weapon_indices[slot];
			volatile bool is_current = weapon_index == current_weapon_index;
		}
		weapon->state_ticks = first_person_weapon_animation_ticks(weapon_index, 0x8000025, 1);
		result = true;
	}
	return result;
}
/* takes rounds from a weapon's reserve for a magazine: first its own, then
   the reserves of the holder's other weapons of the same kind */
// MiniMax B (11-12): no new form, no lower score (83): the difference is register roles only (retail keeps
// the magazine index in esi and the available/taken value in edi, ours the other way round, and retail holds
// the pool global in ebp where ours reloads it per slot); the pool-in-ebp shape needs the pool global to be
// known not to change across 0x106030 -> 0x159dd0, which lives in another lane's file.
// MiniMax G (11-13): matches. The unit comes out of the pool's data through the same expression as the other
// weapons' lookups, so the pool's data pointer stays in one register across the first slot, and the slot test
// compares the other weapon's definition index with the weapon's, the other way round, so that both sides of
// the comparison are materialised the way retail has them. The first block's `unloaded` is a short, which loads
// the rounds with a 16-bit move and sign-extends it, and its minimum goes through a `take` local, which gives
// retail's in-place `cmovle` on the loaded value.
// MiniMax G (11-10): no new form, no lower score (83).
// score 83 (was 107, fast): the slot test reads `weapon->definition_index == other->definition_index`, the slot take
// reads `magazine->rounds_unloaded` at each use (no short local), and the first block's `unloaded` is a long. Found
// from a permuter run (11-05) whose best form (81) also needed a volatile read, and kept without it; the operand order
// alone gives 110, the inline reads alone 163, the two together 85, with the long 83. 0x102b90 still matches.
// MiniMax A (11-04): no new form, no lower score; the result flag declared before the availability query
// scores 110 and after it 193.
// MiniMax H (11-03): no new form, no lower score; retail keeps the magazine index in esi and the available count in edi where ours has them the other way round, and retail holds the pool in ebp where ours reloads the pool global for each slot.
// score 107 (was 124): the pool pointer is read once into a local that lives across the whole body, the
// definition is read through the live weapon, `taken` is declared inside the availability gate and the
// other-weapon receiver is a single local reused by the two reserve accesses. Still open: the magazine,
// available and taken registers and the per-slot pool reload differ from retail.
// score 124 (was 124): frame eight bytes agrees; magazine, available and taken registers and pool reloads differ;
// retail holds the object pool in ebp across the four unrolled slots, the full image reloads it per slot.
// tried all lookups pool value 124; needed result first 171; positive take continue 124; availability before update 124; first reserve field reference 123.
// tried return from test 181; other reserve reference 123; weapon record reference 124.
// tried read-only settings 124; reserve publication 124; storage names 124.
// tried size policy 451; inline depth zero 124.
// Success before transfers 124; delayed tag 197; remaining need 224;
// need before holder 125; request-first clamp 182; upper bound first 124;
// actual tag reference 124; unsigned slot counter 124. Magazine/transfer
// registers and pooled receiver homes still differ.
// Original getter, per-slot getters, all object getters and header getters 124 each; first/other/both
// magazine references 124 each; unit reference 124.
// Round 127: single unavailable-reserve exit 124; signed-byte result 200;
// signed/unsigned halfword results 204/204; int slot index 124;
// state query, reserve notification and transfer noinline 124 each.
// Round 50: no definition-index local with taken declared in the transfer block 183 (574 bytes; the
// reduced image builds retail's shape at 585 bytes, the full image reloads the pool per slot);
// the same with a pool local for the holder loop 183; with an other-weapon local and continue 165
// (fast, as the previous); with `return true` on success 179 (fast); `return true` on success alone 124.
// Round 194: first/other/both magazine array roots 123/123/122 (586/586/585 bytes);
// first/other/both roots with unit observations 231/227/226; both roots with live handle
// 180, also with unit observations 211. The two-point retail-length form is restored;
// magazine, availability/transfer and pooled receiver homes remain.
// Round 271: consistent header-data snapshot with retained/live handle, entry/gate
// counter and short/long reserve values: 182/221/191/217/201/234/184/211.
// All restored; magazine/availability and receiver homes still differ.
// Round 423: consistent first/other/both reserve-field reads 124/127/127; each with
// a real per-slot weapon receiver 124/127/127; both fields with short slot counter 430,
// also with the receiver 430. Reduced previews only; complete original body restored.
// Round 87: retail-shaped body (no definition-index local, taken scoped in the success block, other-weapon
// pointer) 183 (frame four, 574 bytes; the reduced image gives retail's BL result and pool in EBP, 165); MIN-macro
// minimums same code; no definition-index local 198; taken in the success block 161; result declared first 124;
// if-form slot minimum 171; other-weapon local with continue 124. Our full image keeps the unit in EBP and
// reloads the pool global per slot where retail keeps the pool and spills the unit.
// Round 221: complete success/failure result assignments 124; first/other/both magazine
// array roots on that graph 123/123/122; entry-first result declaration with no/first/other/both
// roots 124/123/123/122. One/two-point gains rejected; original body restored.
// Round 17: no definition-index local 175 (fast, 585 bytes, aligned 72); plus taken scoped in the
// success block 165 fast (585 bytes, aligned 58: BL result and pool in EBP as retail, only ESI/EDI
// swapped between the magazine index and available/taken) but 183 in the full image (574 bytes,
// frame four: the unit takes EBP and the pool is reloaded per slot; no non-LTCG object references the
// pool global); on that, result declared first 168, other-weapon pointer 165, available renamed 165.
// Round 2 of lane 18 (plain checks; the count stays in EDX across the slots where retail rereads it
// from its slot, which leaves no register for the pool): volatile count reads in the loop 416 (loop
// no longer unrolled, 348 bytes); count's address taken 124; count read through its address in the
// loop 124 (same code); taken starting at the count with an if clamp 182; long first-magazine
// rounds 123 (586 bytes). Original body restored.
// Round 94 (LTCG test link that gives the full image's listing): no definition-index local with taken in the
// success block 183 plain (574 bytes; the reduced image's 165 shape needs 0x159dd0's callee left unresolved);
// with other-weapon pointer and continue, `count > taken`, result first or MIN-macro take: same shape; short slot
// index leaves the loop rolled (352 bytes). Original body with other-weapon pointer or unit pointer declared
// first: same code; definition index read in the success block 580 bytes. Retail's pool-in-EBP slots appear
// only when the pool global is treated as escaped, which changes 732 other functions.
// Round 241: complementary outcome alone/unsigned tag/first long reserve/other long reserve/
// both long reserves/tag-first/tag-other/tag-both 212/212/211/183/182/211/183/182.
// Original body restored; magazine/transfer and pooled receiver homes remain.
// Round 251: Remaining-expression / counter-first / both / compound reserve store / remaining-compound /
// counter-compound / all / all with magazine roots 180/130/180/124/180/130/180/180. Original restored;
// magazine/transfer and pooled receiver homes remain.
// Round 123 (lane 6; one-link LTCG harness of this file with globals, 0x157450, juggernaut and 0x0b58c0, which gives
// the full image's listing): the retail-shaped body (no definition-index local, taken in the success block) has every
// block and exit as retail; left are the unit kept in EBP (retail spills it, pool in EBP) and the magazine index /
// taken in EDI/ESI (retail ESI/EDI). Retail's pool-in-EBP and frame eight appear here only when the 0x1008f0 or
// 0x106030 call may write the pool global (an impossible-path store of it in either, or a juggernaut test left
// unresolved or built without /GL); a store in 0xb7360 or of another global does not. Retail's 0x1008f0 holds the
// pool global in EBP across its own 0x106030 call and 0xb9b90/0x100130/0x1058b0 hold it across 0xb7360, so retail
// did not see those calls as writing it: the cause is still unknown. Even with that store the ESI/EDI swap and the
// count held in EDX remain (harness 159 positional). Plain: long first-magazine rounds 123 (586 bytes, as before);
// slot take tested `>= 1` 139; reserve count added before the store 130; definition compare operands swapped 170;
// slot tests weapon-first 176. Harness only, on the retail shape: other-weapon pointer, unit-index local, slot-array
// pointer, pool local, unit/taken declared first, int/dword slot index, unloaded-first take, compound store, `count >
// taken`, `count <= available`: same code; if-form slot/magazine take, named needed, long unloaded, early false
// return, the other eleven orders of weapon/definition/available/result and 1-8 unused locals at the top or before the
// unit: none closer.
// Round 35 (fast): a pool local declared in the holder block for the slot lookups, the unit through the
// macro 170 (586 bytes; 0x102b90 then differs), the unit through the local too 124 (same code: the local
// is folded back into per-slot global reloads); the slot lookups through the existing weapon_get_102e10
// 124, every weapon lookup through it 124, a two-use other-weapon local from it with `continue` 124.
// Ours keeps the count in EDX through the slots (its stack home reused for the unit) where retail rereads
// it from the stack and keeps the pool in EBP.
// Round 62: nested other-weapon pointer as in 0x1008f0 with the slot test on weapon->definition_index
// (no definition-index local) 198 (571 bytes; fast 175 at 585); magazine-offset local 177 (fast);
// definition read in the range test 198 (fast, 568 bytes); available before weapon/definition 182 (fast);
// unit-index local 124; first-block take without the short local 124. One-link diagnostic: with the
// entry weapon read not touching the pool global, the slots take retail's pool-in-EBP/unit-spilled
// shape (aligned 83), so the entry read joins the loop's pool range; no source form found that splits it.
// Round 62, later: `taken` as a short 209 (fast, 611 bytes).
// Round 51 (lane 10, plain checks): `result = true` at the top of the success block 124; result declared after
// taken 124; taken assigned (not initialised) at the top of the success block (the check tool raised before
// scoring); the definition index read after the 0x106030 call 122 (587 bytes; a one-use field read moved past a
// call, not kept); one magazine pointer declared at the top for both blocks 124; the slot's weapon index read from
// the unit at each use 124. Retail keeps a false result in BL across the 0x106030 call and returns it on the
// failure exit (constant 1 on success), so its result is not folded at the join; ours folds both exits.
// Round 52 (lane 1, plain): `long taken = 0;` after the 0x106030 call 126 (585 bytes); the first block's
// minimum as its own `take` local added to `taken` 178 (589 bytes); `definition` read after the 0x1008f0 call
// 174; the taken placement without the definition-index local 196 (569 bytes, 0x102b90 5); the taken placement
// with `return true` in the success block and `return result` at the end 130 (0x102b90 5).
// Round 19 (lane 17, fast; the reduced image builds 0x1008f0 differently, so these are previews): the
// definition index read in the holder block 195 (571 bytes); definition index and taken both in the
// success block 160; the other magazine as `->magazines + magazine_index` 124 (same code); the holder
// test as `taken < count && unit_index != NONE` 125; the slot take as `unloaded < count - taken ? ...`
// 126. The pool-global lead stands (0x106030 reaches 0x159dd0 in a file another lane holds this round).
// Round 52 (lane 1, plain): `long taken = 0;` after the 0x106030 call 126 (585 bytes); the first block's
// minimum as its own `take` local added to `taken` 178 (589 bytes); `definition` read after the 0x1008f0 call
// 174; the taken placement without the definition-index local 196 (569 bytes, 0x102b90 5); the taken placement
// with `return true` in the success block and `return result` at the end 130 (0x102b90 5).
// w1D (11-05): walked against retail (magazine and unit slot loops, minimum, guards, exits): no logic difference;
// the score is register roles only (retail keeps the magazine index in ESI and the available/taken value in EDI,
// ours the reverse, and it pushes EDI later). One variable for available and taken 107 (same code); taken and/or
// result declared at the top 180/110/110.
// MiniMax E (11-10): no lower score (83). The remaining difference is register roles only: retail copies
// the magazine index out of EAX into ESI, which is callee-saved and so survives the 0x1008f0 and 0x106030
// calls, and keeps the available/taken value in EDI; it re-reads the count from its stack slot at every use
// instead of holding it in EDX, and it keeps the pool global in EBP across the 0x106030 call. Retail also
// saves EDI late, just before the 0x1008f0 call, because the value is dead before it; ours saves it in the
// prologue because the magazine index already lives there. Ours keeps the magazine index in EDI and the
// available value in ESI, the other way round, holds the count in EDX and reloads the pool global per slot.
// The pool-in-EBP shape needs the pool global to be known not to change across 0x106030 -> 0x159dd0, which
// lives in another lane's file. The parameter layout is the same as retail's (the magazine index in EAX, the
// weapon index and the count on the stack, the callee popping them), so nothing here is blocked by the
// declaration. A permuter over this body (25 tries, 310 s) found no variant below the baseline, and an
// earlier run was stopped by the harness before it produced a result, so no permuter form is recorded here.
// @retail 0x100b80
bool function_100b80(long magazine_index, long weapon_index, long count)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	long available = function_1008f0(magazine_index, weapon_index, false);
	bool result = false;

	function_106030(weapon_index);
	if (available >= count)
	{
		long taken = 0;
		if (magazine_index >= 0 && magazine_index < definition->magazine_count)
		{
			s_weapon_magazine *magazine = &weapon->magazines[magazine_index];
			short unloaded = magazine->rounds_unloaded;
			long take = count <= unloaded ? count : unloaded;

			taken = take;
			magazine->rounds_unloaded = unloaded - (short)taken;
			if (taken > 0)
				function_b7360(weapon_index);
		}
		if (weapon->unit_index != NONE && taken < count)
		{
			s_record_pool *pool = g_4e0300;
			s_weapon_unit *unit = ((s_weapon_unit_header *)pool->data)[weapon->unit_index & 0xffff].unit;

			for (long i = 0; i < 4; i++)
			{
				long other_index = unit->weapon_indices[i];

				if (other_index != NONE && other_index != weapon_index)
				{
					s_weapon *other = ((s_weapon_header *)pool->data)[other_index & 0xffff].weapon;
					if (other->definition_index == weapon->definition_index)
					{
						s_weapon_magazine *magazine = &other->magazines[magazine_index];
						long take = count - taken > magazine->rounds_unloaded ? magazine->rounds_unloaded : count - taken;

						if (take > 0)
						{
							magazine->rounds_unloaded = magazine->rounds_unloaded - (short)take;
							taken += take;
						}
					}
				}
			}
		}
		result = true;
	}
	return result;
}

void function_a7cd0(long weapon_index);

/* finishes reloading a magazine: moves rounds from the reserve into it */

// @retail 0x102b90
void function_102b90(long weapon_index, short magazine_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_magazine *magazine = &weapon->magazines[magazine_index];
	s_weapon_magazine_definition *magazine_definition = &WEAPON_DEFINITION(weapon)->magazines[magazine_index];

	if (magazine_definition->flags & 1)
		magazine->rounds_loaded = 0;

	long available = function_1008f0(magazine_index, weapon_index, false);
	long reloaded = magazine_definition->rounds_reloaded > available ? available : magazine_definition->rounds_reloaded;
	short rounds = (short)(magazine->rounds_loaded + reloaded);

	if (rounds > magazine_definition->rounds_loaded_maximum)
		rounds = magazine_definition->rounds_loaded_maximum;
	if (TEST_FIELD_BIT(((s_weapon_item_flags_view *)weapon)->flag3))
		function_100b80(magazine_index, weapon_index, rounds - magazine->rounds_loaded);
	magazine->rounds_loaded = rounds;
	magazine->ticks_0c = NONE;
	magazine->ticks_0e = NONE;
	function_a7cd0(weapon_index);
}

void __stdcall function_104080(long weapon_index);

/* finishes the reloads of a weapon's magazines that are past half way */
// @retail 0x1015a0
void function_1015a0(long weapon_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);

	for (short i = 0; i < definition->magazine_count; i++)
	{
		s_weapon_magazine *magazine = &weapon->magazines[i];

		if (magazine->state == 1 && magazine->ticks_0c * 2 < magazine->ticks_0e)
		{
			function_102b90(weapon_index, i);
			function_105fa0(weapon_index, 0);
			function_105a80(5, weapon_index, i);
		}
	}
	function_104080(weapon_index);
}

// @retail 0x102cc0
void function_102cc0(long weapon_index, short magazine_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	switch (weapon->magazines[magazine_index].state)
	{
	case 0:
	case 5:
		if ((byte)function_101e80(weapon_index))
		{
			function_1039a0(weapon_index, WEAPON_DEFINITION(weapon)->magazines[magazine_index].effect_48, NONE, 0.0f, 0.0f);
			function_1058b0(weapon_index, magazine_index + 3, false);
			function_105a80(6, weapon_index, magazine_index);
		}
		break;
	case 4:
		return;
	default:
		break;
	}
}

// @retail 0x102d60
void function_102d60(long weapon_index, short trigger_index)
{
	s_weapon_definition *definition = WEAPON_DEFINITION(WEAPON_GET(weapon_index));
	real duration = g_510c54->field_2_3 * definition->triggers[trigger_index].value_20;
	long ticks;
	__asm
	{
		fld duration
		fistp ticks
	}
	s_weapon *weapon = WEAPON_GET(weapon_index);
	weapon->triggers[trigger_index].state = 2;
	weapon->triggers[trigger_index].timer = (short)ticks;
	function_1058b0(weapon_index, trigger_index + 7, true);
	function_105fa0(weapon_index, 13);
}

// @retail 0x1018b0
void function_1018b0(long weapon_index, short const *rounds)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	for (short i = 0; i < definition->magazine_count; i++)
	{
		s_weapon_magazine *magazine = &weapon->magazines[i];
		s_weapon_magazine_definition *magazine_definition = &definition->magazines[i];
		magazine->rounds_loaded = magazine->rounds_loaded > rounds[i] ? rounds[i] : magazine->rounds_loaded;
		long unloaded = rounds[i] - magazine->rounds_loaded;
		magazine->rounds_unloaded = (short)(unloaded > magazine_definition->rounds_total_maximum ? magazine_definition->rounds_total_maximum : unloaded);
	}
	function_a7cd0(weapon_index);
	function_b7360(weapon_index);
}

// @retail 0x101a10
void function_101a10(long weapon_index, real fraction)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	bool heat = function_101d20(weapon_index);
	fraction = fraction < 0.0f ? 0.0f : (fraction > 1.0f ? 1.0f : fraction);
	if (heat)
		weapon->heat = 1.0f - fraction;
	else if (definition->magazine_count > 0)
	{
		s_weapon_magazine_definition *magazine_definition = &definition->magazines[0];
		real count = magazine_definition->rounds_loaded_maximum * fraction;
		long loaded;
		__asm
		{
			fld count
			fistp loaded
		}
		short unloaded = weapon->magazines[0].rounds_unloaded - (short)loaded + weapon->magazines[0].rounds_loaded;
		weapon->magazines[0].rounds_unloaded = unloaded < 0 ? 0 : (unloaded > magazine_definition->rounds_total_maximum ? magazine_definition->rounds_total_maximum : unloaded);
		weapon->magazines[0].rounds_loaded = (short)loaded;
	}
	function_b7360(weapon_index);
	function_a7cd0(weapon_index);
}

// @retail 0x105e80
bool function_105e80(volatile long weapon_index)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	bool result = false;
	if (weapon->value250 != NONE && weapon->animation_254.index != NONE)
	{
		s_animation_state state;
		if (state.initialize(weapon->value250, NONE, true))
		{
			c_animation_channel channel;
			if (state.channel_play(&channel, weapon->animation_254, 0x4201))
			{
				channel.set_frame_position(weapon->value258 * 30.0f);
				state.channel_update(&channel, (animation_event_callback)function_105dd0, weapon_index);
				weapon->value258 = channel.frame_position * (1.0f / 30.0f);
				result = !((bool)((channel.unknown11 >> 3) & 1));
			}
		}
		if (!result)
			function_105be0(weapon_index);
		state.channels_clear_partial();
	}
	return result;
}

// @retail 0x1055b0
void function_1055b0(vector3f *direction, vector3f const *axis, short index, short mode, real spacing, short flags)
{
	real offset;
	if (flags & 1)
	{
		if (!index)
			offset = 0.0f;
		else
		{
			short value = index - 1;

			if (value & 1)
				value >>= 1;
			else
				value = -(value >> 1);
			offset = (real)value;
		}
	}
	else
	{
		offset = (real)(index >> 1) - 0.5f;
		if (index & 1)
			offset = -offset;
	}
	real cosine = (real)cos(offset * spacing);
	real sine = (real)sin(offset * spacing);
	switch (mode)
	{
	case 1:
	{
		real dot = (1.0f - cosine) * dot3f(direction, axis);
		real cross_i = direction->j * axis->k - direction->k * axis->j;
		real cross_j = direction->k * axis->i - direction->i * axis->k;
		real cross_k = direction->i * axis->j - direction->j * axis->i;

		direction->i = direction->i * cosine + axis->i * dot - cross_i * sine;
		direction->j = direction->j * cosine + axis->j * dot - cross_j * sine;
		direction->k = direction->k * cosine + axis->k * dot - cross_k * sine;
	}
	}
}

#include "slot_handler.h"
static __forceinline long real_to_long(real value);

/* counts how long a trigger has been held and reports a press or a hold
   once it has been held for the given ticks */
PRIVATE __forceinline void weapon_trigger_hold(s_weapon *weapon, long ticks, long threshold, bool *pressed, bool *held)
{
	long delta = weapon->value_170 - weapon->value_172;
	weapon->value_174 = (char)MIN(weapon->value_174 + 1, 255);
	if (weapon->value_174 >= ticks)
	{
		if (delta < threshold && weapon->value_170 < 250)
			*pressed = true;
		else
			*held = true;
	}
}

/* updates a trigger's press/hold/release state from its press counters */
// @retail 0x1027b0
void function_1027b0(long weapon_index, long trigger_index, bool *pressed, bool *held, bool *released)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_trigger *trigger = &weapon->triggers[trigger_index];
	s_weapon_trigger_definition *definition = &WEAPON_DEFINITION(weapon)->triggers[trigger_index];
	real duration = g_510c54->field_2_3 * definition->value_10;
	long ticks = real_to_long(duration);
	long threshold = (byte)(long)(definition->value_14 * 255.0f);
	*pressed = false;
	*held = false;
	*released = false;
	if (weapon->value_170 < weapon->value_171)
	{
		if (weapon->value_173 == 1)
		{
			if (weapon->value_171 - weapon->value_172 > 20)
				*pressed = true;
			weapon->value_173 = -1;
			weapon->value_172 = weapon->value_171;
			weapon->value_174 = 0;
		}
	}
	else if (weapon->value_170 == weapon->value_171)
	{
		if (weapon->value_173 == 1)
			weapon_trigger_hold(weapon, ticks, threshold, pressed, held);
	}
	else if (weapon->value_173 == -1)
	{
		if (weapon->value_172 - weapon->value_171 > 20)
			*released = true;
		weapon->value_172 = weapon->value_171;
		weapon->value_173 = 1;
		weapon->value_174 = 0;
	}
	else if (!weapon->value_173)
	{
		weapon->value_172 = 0;
		weapon->value_173 = 1;
		weapon->value_174 = 0;
	}
	else
		weapon_trigger_hold(weapon, ticks, threshold, pressed, held);
	if (!weapon->value_170 && !*pressed && !*held)
		*released = true;
	else if (!*released)
	{
		if (*pressed && ((*(dword *)((byte *)trigger + 4)) & 0x18))
			*pressed = false;
		if (!*released && *held)
		{
			if (((*(dword *)((byte *)trigger + 4)) & 0x10) ||
				((*(byte *)definition & 1) && ((*(dword *)((byte *)trigger + 4)) & 8)))
				*held = false;
		}
	}
	weapon->value_171 = weapon->value_170;
	weapon->value_170 = 0;
}

point3f *function_b9dd0(long object_index, point3f *result);
bool function_11c120(s_location const *location, point3f const *point, short *zone_index);
real function_d1210(long object_index);

struct s_weapon_bits_102540
{
	byte unknown000[0x10a];
	word : 2;
	word flag10a_2 : 1;
	word : 13;
	byte unknown10c[0x16c - 0x10c];
	word : 1;
	word flag16c_1 : 1;
	word : 14;
	word : 6;
	word flag16e_6 : 1;
	word : 9;
};

// @retail 0x102540
bool function_102540(long weapon_index, short barrel_index, bool ignore_magazine_state)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	volatile bool result = false;
	if (barrel_index >= 0 && barrel_index < definition->barrel_count)
	{
		s_weapon_barrel *barrel = &weapon->barrels[barrel_index];
		s_weapon_barrel_definition *barrel_definition = &definition->barrels[barrel_index];
		long unit_index = NONE;
		if (weapon->item_flags & 1)
			unit_index = weapon->unit_index;
		if (TEST_FIELD_BIT(definition->flag11) && weapon->heat >= 1.0f && barrel->flag6 && !function_106030(weapon_index))
			goto done;
		if (TEST_FIELD_BIT(definition->flag25) && weapon->parent_index != NONE &&
			TEST_FIELD_BIT(((s_weapon_bits_102540 *)WEAPON_GET(weapon->parent_index))->flag10a_2))
			goto done;
		word flags = *(word *)((byte *)barrel + 4);
		if ((flags & 4) || barrel->state == 2)
			goto done;
		if (TEST_FIELD_BIT(definition->flag19) && unit_index != NONE &&
			((1 << g_4e0300->data[(unit_index & 0xffff) * 12 + 3]) & 2) && function_d1210(unit_index) > 0.0f)
			goto done;
		if (TEST_FIELD_BIT(((s_weapon_bits_102540 *)weapon)->flag16c_1))
			goto done;
		if (definition->trigger_count == 1 && definition->barrel_count == 2 && definition->triggers[0].behavior == 5 &&
			weapon->barrels[barrel_index == 0].state == 2)
			goto done;
		short magazine_index = barrel_definition->magazine_index;
		if (magazine_index != NONE)
		{
			s_weapon_magazine *magazine = &weapon->magazines[magazine_index];
			if (magazine->rounds_loaded < barrel_definition->rounds_minimum && !TEST_FIELD_BIT(barrel_definition->flag2) &&
				(definition->reload_style == 1 || (flags & 0x40)))
				goto done;
			if (magazine->rounds_loaded < barrel_definition->rounds_per_shot && (flags & 0x40))
				goto done;
			if (magazine->state && !ignore_magazine_state)
			{
				if (definition->reload_style != 1)
					goto done;
				function_105fa0(weapon_index, 0);
				function_105a80(5, weapon_index, magazine_index);
			}
		}
		point3f point;
		result = true;
		if (function_11c120((s_location *)((byte *)weapon + 0x28), function_b9dd0(weapon_index, &point), NULL))
			result = false;
	done:;
	}
	return result;
}

#include <string.h>

struct s_weapon_status_magazine
{
	bool active;
	bool idle;
	short loaded;
	short loaded_maximum;
	short unloaded;
	short total_maximum;
};

struct s_weapon_status
{
	real value;
	real heat;
	bool flag8;
	bool flag9;
	byte unknown0a[2];
	real fraction;
	bool charging;
	bool target_available;
	bool target_charging;
	bool target_ready;
	real target_fraction;
	point3f target_position;
	short magazine_count;
	s_weapon_status_magazine magazines[2];
};

struct s_weapon_target_marker
{
	long name;
	byte unknown04[0x1c - 4];
};

struct s_weapon_target_model
{
	byte unknown00[0x68];
	long marker_count;
	s_weapon_target_marker *markers;
};

bool function_106280(long object_index, long *out_index, byte *out_entry);

// @retail 0x100520
void function_100520(long weapon_index, s_weapon_status *status)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	memset(status, 0, sizeof(*status));
	status->value = *(real *)((byte *)weapon + 0x180);
	status->heat = weapon->heat;
	status->fraction = (real)*((byte *)weapon + 0x175) * (1.0f / 255.0f);
	status->flag8 = (bool)((*((byte *)weapon + 0x16c) >> 1) & 1);
	status->flag9 = (bool)((((byte)weapon->value_16e) >> 1) & 1);
	status->magazine_count = (short)definition->magazine_count;
	for (short i = 0; i < definition->magazine_count; i++)
	{
		s_weapon_magazine *current_magazine = &weapon->magazines[i];
		s_weapon_magazine_definition *magazine = &definition->magazines[i];
		bool active = false;
		long state = WEAPON_GET(weapon_index)->magazines[i].state;
		if (state > 0 && state <= 6)
			active = true;
		status->magazines[i].active = active;
		status->magazines[i].idle = current_magazine->state == 0;
		status->magazines[i].loaded = WEAPON_GET(weapon_index)->magazines[i].rounds_loaded;
		status->magazines[i].loaded_maximum = magazine->rounds_loaded_maximum;
		status->magazines[i].unloaded = (short)function_1008f0(i, weapon_index, false);
		status->magazines[i].total_maximum = magazine->rounds_total_maximum;
	}
	if (definition->trigger_count > 0 && definition->triggers[0].behavior == 5 && weapon->magazines[0].rounds_loaded > 0)
	{
		byte state = weapon->triggers[0].state;
		if (!state)
		{
			long index;
			byte entry;
			if (function_106280(weapon_index, &index, &entry))
				status->target_available = true;
		}
		else if (state == 5 || state == 6)
		{
			long index = weapon->object_index_194;
			if (index != NONE)
			{
				s_weapon *object = (s_weapon *)function_badc0(index, NONE);
				if (object && weapon->entry_177 != NONE)
				{
					long model_index = WEAPON_DEFINITION(object)->model_index;
					if (model_index != NONE)
					{
						s_weapon_target_model *model = (s_weapon_target_model *)g_4e3b44[model_index & 0xffff].bytes;
						char entry = weapon->entry_177;
						if (entry >= 0 && entry < model->marker_count)
						{
							s_object_marker marker;
							long name = model->markers[entry].name;
							if (function_b8d30(index, name, &marker, 1, false) == 1)
								status->target_position = marker.matrix.position;
						}
					}
				}
			}
			if (weapon->triggers[0].state == 5)
			{
				real duration = g_510c54->field_2_3 * 0.5f;
				long ticks = real_to_long(duration);
				status->target_charging = true;
				status->target_fraction = 1.0f - (real)weapon->triggers[0].timer / ticks;
			}
			else
				status->target_ready = true;
		}
	}
	weapon = WEAPON_GET(weapon_index);
	definition = WEAPON_DEFINITION(weapon);
	if (definition->trigger_count > 0)
	{
		s_weapon_trigger_definition *trigger = definition->triggers;
		if (weapon->triggers[0].state == 2 && trigger->behavior == 2 && *(short *)((byte *)trigger + 0x18) == 1)
			status->charging = true;
	}
}

extern bool g_4f55dc[16];
void __stdcall function_b9b90(long object_index, bool disable);

struct s_scenario_weapon_view
{
	byte unknown00[0x4c];
	short rounds_total;
	short rounds_loaded;
	struct
	{
		dword at_rest : 1;
		dword unknown1 : 1;
		dword accelerates : 1;
		dword unknown3 : 29;
	} flags;
};

// @retail 0xfda00
long __stdcall function_fda00(long weapon_index, s_scenario_weapon_view *placement)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	if (definition->magazine_count > 0)
	{
		short loaded = placement->rounds_loaded;
		short total = placement->rounds_total;
		if (g_4e6948->state == 1 && g_4f55dc[4])
		{
			loaded /= 2;
			total /= 2;
		}
		function_101980(weapon_index, loaded, 0, total);
	}
	function_b9b90(weapon_index, TEST_FIELD_BIT(placement->flags.at_rest));
	dword *flags = (dword *)((byte *)weapon + 4);
	*flags |= 0x8000;
	if (!TEST_FIELD_BIT(placement->flags.accelerates))
		((s_weapon_item_flags_view *)weapon)->flag7 = true;
	else
		((s_weapon_item_flags_view *)weapon)->flag7 = false;
	if (!TEST_FIELD_BIT(placement->flags.at_rest))
		*(real *)((byte *)weapon + 0x6c) += 0.05f;
	return weapon_index;
}

// @retail 0xfdad0
bool __stdcall function_fdad0(long weapon_index, void *placement, bool *flag)
{
    s_weapon *weapon = WEAPON_GET(weapon_index);
    s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
    weapon->state = 0;
    weapon->object_index_194 = NONE;
    *(long *)((byte *)weapon + 0x244) = NONE;
    *(real *)((byte *)weapon + 0x190) = 0.0f;
    *(real *)((byte *)weapon + 0x18c) = 0.0f;
    function_1058b0(weapon_index, 0, true);
    weapon->object_index_194 = NONE;
    weapon->entry_177 = NONE;
    weapon->time_24c = 0;
    weapon->value_173 = 0;
    weapon->value_174 = 0;
    weapon->value_172 = 0;
    weapon->value_171 = 0;
    short magazine_index;
    short i;
    for (magazine_index = 0; magazine_index < definition->magazine_count; magazine_index++)
    {
        s_weapon_magazine *magazine = &weapon->magazines[magazine_index];
        s_weapon_magazine_definition *magazine_definition = &definition->magazines[magazine_index];
        magazine->rounds_loaded = *(short *)((byte *)magazine_definition + 6) > magazine_definition->rounds_loaded_maximum ? magazine_definition->rounds_loaded_maximum : *(short *)((byte *)magazine_definition + 6);
        long remaining = *(short *)((byte *)magazine_definition + 6) - magazine->rounds_loaded;
        magazine->rounds_unloaded = remaining > magazine_definition->rounds_total_maximum ? magazine_definition->rounds_total_maximum : remaining;
    }
    for (i = 0; i < definition->trigger_count; i++)
        weapon->triggers[i].effect_index = NONE;
    for (i = 0; i < definition->barrel_count; i++)
    {
        s_weapon_barrel *barrel = &weapon->barrels[i];
        barrel->timer = 0x7f;
        *(long *)((byte *)barrel + 0x30) = NONE;
    }
    *(short *)((byte *)weapon + 0x17e) = NONE;
    function_105be0(weapon_index);
    return true;
}

// @retail 0xfdc70
bool __stdcall function_fdc70(long weapon_index, short magazine_index)
{
    (void)&weapon_index;
    (void)&magazine_index;
    long unit_index = NONE;
    s_record_pool *objects = g_4e0300;
    byte *volatile *headers = &objects->data;
    s_weapon *weapon = WEAPON_GET(weapon_index);
    if (TEST_FIELD_BIT(weapon->in_inventory))
        unit_index = weapon->unit_index;
    bool result = false;
    if (unit_index != NONE)
    {
        s_weapon_unit *unit = ((s_weapon_unit_header *)*headers)[unit_index & 0xffff].unit;
        short current_slot = unit->current_weapon_slot;
        long current_weapon = NONE;
        if (current_slot != NONE)
            current_weapon = unit->weapon_indices[current_slot];
        bool current = weapon_index == current_weapon;
        unit = ((s_weapon_unit_header *)*headers)[unit_index & 0xffff].unit;
        short other_slot = unit->other_weapon_slot;
        long other_weapon = NONE;
        if (other_slot != NONE)
            other_weapon = unit->weapon_indices[other_slot];
        if (current || weapon_index == other_weapon)
        {
            if (magazine_index == 0)
                result = function_e68c0(unit_index, current ? 0 : 10);
            if (magazine_index == 1)
                result = function_e68c0(unit_index, current ? 1 : 11);
        }
    }
    return result;
}

/* the weapon's flag word at 0x16e, as bits */
struct s_weapon_flags_view_1023d0
{
    word flag0 : 1;
    word flag1 : 1;
    word flag2 : 1;
    word flag3 : 1;
    word flag4 : 1;
    word flag5 : 1;
    word : 10;
};

// @retail 0xfdd50
bool __stdcall function_fdd50(long weapon_index, long magazine_index)
{
    s_weapon *weapon = WEAPON_GET(weapon_index);
    s_weapon_magazine *magazine = &weapon->magazines[magazine_index];
    s_weapon_magazine_definition *definition = &WEAPON_DEFINITION(weapon)->magazines[magazine_index];
    bool result = false;
    if (*(short *)((byte *)definition + 4) > 0 && magazine->rounds_loaded < definition->rounds_loaded_maximum)
    {
        long recharge_divisor = g_510c54->field_2_3;
        long rounds = *(short *)((byte *)definition + 4) / recharge_divisor;
        long remainder = *(short *)((byte *)definition + 4) % recharge_divisor;
        magazine->rounds_loaded += (short)rounds;
        magazine->rounds_fraction += (short)remainder;
        if (magazine->rounds_fraction >= g_510c54->field_2_3)
        {
            magazine->rounds_loaded++;
            magazine->rounds_fraction -= g_510c54->field_2_3;
        }
        if (magazine->rounds_loaded > definition->rounds_loaded_maximum)
            magazine->rounds_loaded = definition->rounds_loaded_maximum;
        function_a7cd0(weapon_index);
        result = true;
    }
    if (magazine->ticks > 0)
    {
        magazine->ticks--;
        result = true;
    }
    if (magazine->ticks_0c > 0)
    {
        magazine->ticks_0c--;
        result = true;
    }
    if (magazine->state != 0)
        result = true;
    switch (magazine->state)
    {
    case 1:
    case 2:
    case 3:
        if (magazine->ticks_0c > magazine->ticks)
            magazine->ticks_0c = magazine->ticks;
        if (magazine->ticks_0c == 0)
            function_102b90(weapon_index, (short)magazine_index);
        if (magazine->ticks == 0)
        {
            long reserve = function_1008f0(magazine_index, weapon_index, false);
            if (magazine->state == 1)
                function_105a80(0, weapon_index, (short)magazine_index);
            else
                function_105a80(4, weapon_index, (short)magazine_index);
            bool first = TEST_FIELD_BIT(((s_weapon_flags_view_1023d0 const *)&weapon->value_16e)->flag1) && function_102540(weapon_index, 0, true);
            bool second = TEST_FIELD_BIT(((s_weapon_flags_view_1023d0 const *)&weapon->value_16e)->flag2) && function_102540(weapon_index, 1, true);
            if (!(reserve > 0 && magazine->rounds_loaded < definition->rounds_loaded_maximum &&
                !(definition->flags & 1) && !first && !second && function_fdc70(weapon_index, (short)magazine_index)))
                function_102c60(weapon_index, (short)magazine_index, first | second);
        }
        break;
    case 4:
        break;
    case 5:
        function_102cc0(weapon_index, (short)magazine_index);
        break;
    case 6:
        if (magazine->ticks == 0)
            function_105a80(0, weapon_index, (short)magazine_index);
        break;
    default:
        break;
    }
    return result;
}

struct s_object_list;
extern s_object_list *g_4de2f4;
real function_102070(long object_index, short slot_index);
bool function_10cf50(long item_index);
bool function_162b10(long object_index);
real function_162b70(long object_index);
bool __stdcall function_fdfb0(long weapon_index);

/* the weapon's value for a function name, clamped to [0, 1], and whether it is above zero */
// @retail 0xff5f0
bool __stdcall function_ff5f0(long weapon_index, long name, real *value, bool *active)
{
	s_weapon *weapon = WEAPON_GET(weapon_index);
	s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
	real result = 0.0f;
	long index;
	switch (name)
	{
	case 0x1d0007ba:
		/* the 0x0c000569 value unless the list's byte at 0x82 is set: retail loops back to the top with that
		   name (the path to this case falls through the tree, and the definition is looked up again) */
		if (((byte *)g_4de2f4)[0x82])
			result = 0.0f;
		else
			return function_ff5f0(weapon_index, 0x0c000569, value, active);
		break;
	case 0x0c000569:
	{
		long i;
		for (i = 0; i < definition->barrel_count; i++)
			result = result > *(real *)((byte *)&weapon->barrels[i] + 0x18) ? result : *(real *)((byte *)&weapon->barrels[i] + 0x18);
		for (i = 0; i < definition->trigger_count; i++)
		{
			s_weapon_trigger_definition *trigger_entry = &definition->triggers[i];
			if (trigger_entry->value_1c > 0.0f)
			{
				real candidate = function_102070(weapon_index, (short)i) * *(real *)((byte *)trigger_entry + 0x28);
				result = result > candidate ? result : candidate;
			}
			if (weapon->triggers[i].state == 2)
			{
				real candidate = *(real *)((byte *)trigger_entry + 0x28) +
					(1.0f - *(real *)((byte *)trigger_entry + 0x28)) * *(real *)((byte *)weapon + 0x188);
				result = result > candidate ? result : candidate;
			}
		}
		real candidate = *(real *)((byte *)weapon + 0x180) * *(real *)((byte *)definition + 0x164);
		if (!(result > candidate)) result = candidate;
		break;
	}
	case 0x03000577: result = weapon->heat; break;
	case 0x04000567: result = *(real *)((byte *)weapon + 0x180); break;
	case 0x05000024:
		if (function_10cf50(weapon_index))
			result = 1.0f;
		break;
	case 0x05000081: result = *(real *)((byte *)weapon + 0x18c); break;
	case 0x09000568:
		if (!function_10cf50(weapon_index) || ((bool)(((dword)*(word *)((byte *)weapon + 0x16c) >> 5) & 1)))
		{
			if (weapon->heat < 1.0f)
				result = 1.0f;
		}
		break;
	case 0x0a000066:
		if (((bool)(((dword)*(word *)((byte *)weapon + 0x16c) >> 1) & 1)) && *(real *)((byte *)definition + 0x150) != 1.0f)
			result = (*(real *)((byte *)weapon + 0x180) - *(real *)((byte *)definition + 0x150)) /
				(1.0f - *(real *)((byte *)definition + 0x150));
		break;
	case 0x0b0005a9: result = (real)((byte *)weapon)[0x175] * (1.0f / 255.0f); break;
	case 0x0d0006e7:
	case 0x0e0006e6:
	case 0x0f0006e5:
		result = 0.0f; /* retail zeroes the result again here and in the next case */
		if (g_4e6948->state == 2 && *(short *)((byte *)weapon + 0x17e) != NONE && function_162b10(weapon_index))
		{
			real progress = function_162b70(weapon_index);
			if (name == 0x0f0006e5)
			{
				if (progress == 0.0f)
					result = 1.0f;
			}
			else if (name == 0x0e0006e6)
			{
				if (progress > 0.0f && progress < 1.0f)
					result = 1.0f;
			}
			else if (name == 0x0d0006e7)
			{
				if (progress == 1.0f)
					result = 1.0f;
			}
		}
		break;
	case 0x120006e4:
		result = 0.0f;
		if (g_4e6948->state == 2 && *(short *)((byte *)weapon + 0x17e) != NONE && function_162b10(weapon_index))
			result = function_162b70(weapon_index);
		break;
	case 0x0e000572:
	case 0x10000573:
		index = name == 0x0e000572 ? 0 : 1;
		if (index < definition->barrel_count)
		{
			result = *(real *)((byte *)&weapon->barrels[index] + 0x10);
			if ((long)(g_510c54->game_time - *(long *)((byte *)weapon + 0x248)) > 1)
				result = 0.0f;
		}
		break;
	case 0x0f000574:
	case 0x11000575:
		index = name == 0x0f000574 ? 0 : 1;
		if (index < definition->trigger_count)
			result = function_102070(weapon_index, (short)index);
		break;
	case 0x1200056a:
	case 0x1400056d:
		index = name == 0x1200056a ? 0 : 1;
		if (index < definition->magazine_count)
		{
			s_weapon_magazine_definition *magazine_definition = &definition->magazines[index];
			if (magazine_definition->rounds_loaded_maximum != 0)
				result = (real)weapon->magazines[index].rounds_loaded / (real)magazine_definition->rounds_loaded_maximum;
		}
		break;
	case 0x14000570:
	case 0x16000571:
		index = name == 0x14000570 ? 0 : 1;
		if (index < definition->barrel_count)
			result = *(real *)((byte *)&weapon->barrels[index] + 0x10);
		break;
	case 0x1500056e:
	case 0x1700056f:
		index = name == 0x1500056e ? 0 : 1;
		if (index < definition->barrel_count)
			result = weapon->barrels[index].value14;
		break;
	case 0x14000578:
		if (TEST_FIELD_BIT(((s_weapon_flags_view_1023d0 const *)&weapon->value_16e)->flag1))
			result = 1.0f;
		break;
	case 0x16000579:
		if (TEST_FIELD_BIT(((s_weapon_flags_view_1023d0 const *)&weapon->value_16e)->flag2))
			result = 1.0f;
		break;
	case 0x1700056b:
		if (definition->magazine_count > 0)
			result = (real)(weapon->magazines[0].rounds_loaded % 10) * 0.1f;
		break;
	case 0x1700056c:
		if (definition->magazine_count > 0)
			result = (real)((weapon->magazines[0].rounds_loaded / 10) % 10) * 0.1f;
		break;
	default:
		return false;
	}
	if (result < 0.0f)
		result = 0.0f;
	else if (result > 1.0f)
		result = 1.0f;
	*value = result;
	*active = result > 0.0f;
	return true;
}

/* The retail weapon type definition: callbacks through its export callback,
   then the type list (object, item, weapon). */
struct s_weapon_type_definition_view
{
	char const *name;
	dword group_tag;
	short datum_size;
	short unknown0a;
	short unknown0c;
	short scenario_size;
	void *unknown10[7];
	bool (__stdcall *create)(long, void *, bool *);
	long (__stdcall *place)(long, s_scenario_weapon_view *);
	void *unknown34[3];
	bool (__stdcall *update)(long);
	void *unknown44[2];
	bool (__stdcall *export_value)(long, long, real *, bool *);
	void *unknown50[13];
	void *types[3];
	byte unknown90[0xc8 - 0x90];
};

struct s_object_type_definition_0bb760;
extern s_object_type_definition_0bb760 g_4678e8;
struct s_item_type_definition;
extern s_item_type_definition g_467c08;
extern s_weapon_type_definition_view g_467cd0;

s_weapon_type_definition_view g_467cd0 =
{
	"weapon", 'weap', 0x25c, 0x90, 0x98, 0x54,
	{ NULL, NULL, NULL, NULL, NULL, NULL, NULL },
	function_fdad0, function_fda00,
	{ NULL, NULL, NULL }, function_fdfb0, { NULL, NULL }, function_ff5f0,
	{ NULL },
	{ &g_4678e8, &g_467c08, &g_467cd0 }
};


// @retail 0x1023d0
bool function_1023d0(long weapon_index, long barrel_index)
{
    s_weapon *weapon = WEAPON_GET(weapon_index);
    s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
    s_weapon_barrel_definition *barrel_definition = &definition->barrels[barrel_index];
    bool result = false;
    if (barrel_definition->magazine_index != NONE)
    {
        s_weapon_magazine_definition *magazine_definition = &definition->magazines[barrel_definition->magazine_index];
        s_weapon_magazine *magazine = &weapon->magazines[barrel_definition->magazine_index];
        if ((magazine->rounds_loaded < barrel_definition->rounds_minimum && !TEST_FIELD_BIT(barrel_definition->flag2)) ||
            magazine->rounds_loaded < barrel_definition->rounds_per_shot || magazine->rounds_loaded == 0)
        {
            long magazine_index = barrel_definition->magazine_index;
            if (function_1008f0(magazine_index, weapon_index, false) > 0 &&
                magazine->rounds_loaded < magazine_definition->rounds_loaded_maximum)
            {
                if (!TEST_FIELD_BIT(((s_weapon_flags_view_1023d0 const *)&weapon->value_16e)->flag5) && weapon->parent_index != NONE)
                    function_fdc70(weapon_index, barrel_definition->magazine_index);
                result = true;
            }
            else
            {
                for (long i = 0; i < definition->trigger_count; ++i)
                {
                    s_weapon *current = WEAPON_GET(weapon_index);
                    current->triggers[(short)i].state = 0;
                    current->triggers[(short)i].timer = 0;
                }
                for (long i = 0; i < definition->barrel_count; ++i)
                    if (weapon->barrels[i].state == 1)
                        function_103e60(weapon_index, (short)i);
            }
        }
    }
    return result;
}


void __stdcall function_b8540(long object_index);

// @retail 0x104030
void function_104030(long weapon_index)
{
    if (g_4e6948->mode != 4)
    {
        s_weapon *weapon = WEAPON_GET(weapon_index);
        s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
        function_1039a0(weapon_index, *(long *)((byte *)definition + 0x180), NONE, 0.0f, 0.0f);
        function_b8540(weapon_index);
    }
}

// @retail 0x102f10
void function_102f10(long weapon_index, short trigger_index)
{
    s_weapon *weapon = WEAPON_GET(weapon_index);
    s_weapon_trigger_definition *trigger = &WEAPON_DEFINITION(weapon)->triggers[trigger_index];
    switch (*(short *)((byte *)trigger + 0x24))
    {
    case 1: function_104030(weapon_index); break;
    case 2: function_102e10(weapon_index, trigger_index); break;
    }
}


void function_b7360(long object_index);
void function_b58c0(long index, dword mask);
long function_1896c0(real scale, long sound_index);
void function_a88a0(long player_index, long first_definition, long second_definition, long count);

struct s_ammo_conversion_entry
{
    short count;
    byte unknown02[6];
    long definition_index;
};

/* Takes ammunition for one weapon from another: per magazine, the room left against what the other weapon holds (the
   same definition) or against a conversion entry's count, debited from the other weapon's magazine and credited to this
   one and to *rounds. The same-definition count is the sum of the source magazine's two counts written inside the
   minimum, with no local for it. The sound is tested and played in each arm of the type test, and the last lookup's
   object is read for the test and again for the call. */
// @retail 0xffc60
bool __stdcall function_ffc60(long weapon_index, long other_index, long player_index, long event_index, short *rounds)
{
    s_weapon *weapon = WEAPON_GET(weapon_index);
    s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
    s_weapon *other = WEAPON_GET(other_index);
    s_weapon_definition *other_definition = WEAPON_DEFINITION(other);
    bool other_has_rounds = false;
    bool acquired = false;
    *rounds = 0;
    for (short i = 0; i < definition->magazine_count; ++i)
    {
        s_weapon_magazine *magazine = &weapon->magazines[i];
        s_weapon_magazine_definition *magazine_definition = &definition->magazines[i];
        short available = magazine_definition->rounds_total_maximum - magazine->rounds_unloaded;
        if (available > 0)
        {
            s_weapon_magazine *source = NULL;
            short transfer = 0;
            if (weapon->definition_index == other->definition_index)
            {
                source = &other->magazines[i];
                transfer = (short)MIN(source->rounds_unloaded + source->rounds_loaded, available);
                acquired = transfer > 0;
            }
            else
            {
                for (short j = 0; j < magazine_definition->conversion_count; ++j)
                {
                    s_ammo_conversion_entry *conversion = &magazine_definition->conversions[j];
                    if (conversion->definition_index == other->definition_index)
                    {
                        transfer = MIN(conversion->count, available);
                        acquired = true;
                        break;
                    }
                }
            }
            if (transfer > 0 && g_4e6948->mode != 4)
            {
                if (source)
                {
                    short unloaded = MIN(source->rounds_unloaded, transfer);
                    long loaded = transfer - unloaded;
                    loaded = MIN(source->rounds_loaded, loaded);
                    source->rounds_unloaded -= unloaded;
                    source->rounds_loaded -= (short)loaded;
                    if (source->rounds_unloaded > 0 || source->rounds_loaded > 0)
                        other_has_rounds = true;
                }
                magazine->rounds_unloaded += transfer;
                *rounds += transfer;
            }
        }
    }
    if (acquired)
    {
        function_b7360(weapon_index);
        function_b7360(other_index);
        if (g_4e6948->mode == 4)
        {
            acquired = false;
        }
        else
        {
            bool retained = ((bool)((((dword)1 << other_definition->object_type) >> 2) & 1)) ? function_101640(other_index) : false;
            if (!other_has_rounds && !retained) function_b8540(other_index);
            if (event_index != NONE)
            {
                if ((1 << other_definition->object_type) & 4)
                {
                    if (*(long *)((byte *)definition + 0x268) != NONE)
                        function_1896c0(1.0f, *(long *)((byte *)definition + 0x268));
                }
                else
                {
                    byte *other_tag = (byte *)WEAPON_DEFINITION(other);
                    if (*(long *)(other_tag + 0x138) != NONE) function_1896c0(1.0f, *(long *)(other_tag + 0x138));
                }
            }
            function_a88a0(player_index, other->definition_index, weapon->definition_index, *rounds);
            function_a7cd0(weapon_index);
            if ((1 << other_definition->object_type) & 4)
            {
                byte *other_object = (byte *)WEAPON_GET(other_index);
                if (*(long *)(other_object + 0xd4) != NONE) function_b58c0(*(long *)(other_object + 0xd4), 0x2000);
            }
        }
    }
    return acquired;
}


long function_101fb0(long object_index);
void function_1628f0(long player_index, char state);
void function_d0e60(long unit_index, real amount, real limit);
void function_bfc30(long unit_index, long value, long priority);
long function_c7100(long unit_index);
void function_d03e0(long unit_index, long definition_index);
real function_17ca10(real value, short curve);
void __stdcall function_187510(long player_index, real yaw_delta, real pitch_delta);
void function_176970(s_effect_owner const *owner, real scale_a, long tag_index, long object_index,
    short node_index, short marker_count, s_effect_marker *markers, real scale_b,
    point3f const *origin, vector3f const *direction, bool flag);

#define WEAPON_REAL_AT(base, offset) (*(real *)((byte *)(base) + (offset)))
#define WEAPON_SHORT_AT(base, offset) (*(short *)((byte *)(base) + (offset)))
#define WEAPON_LONG_AT(base, offset) (*(long *)((byte *)(base) + (offset)))
#define WEAPON_BYTE_AT(base, offset) (*((byte *)(base) + (offset)))
/* one bit of a long, as retail's `shr; test 1` */
#define WEAPON_BIT_AT(base, offset, bit) ((bool)(((dword)WEAPON_LONG_AT(base, offset) >> (bit)) & 1))

#define WEAPON_WORD_AT_102FB0(base, offset) (*(word *)((byte *)(base) + (offset)))

long unit_get_player_index(long unit_index);

/* fires one round (or burst) from a barrel: debits the magazine, picks the
   firing effect, starts the barrel's recoil and feeds the owner's heat,
   rumble and kick. Retail keeps the barrel's byte offset in its own stack
   home and adds it to the weapon again after 0x105fa0, where the weapon is
   fetched afresh; the later owner and unit lookups go through one copy of
   the object pool pointer */
// @retail 0x102fb0
void __stdcall function_102fb0(long weapon_index, short barrel_index)
{
    s_weapon *weapon = WEAPON_GET(weapon_index);
    long barrel_offset = barrel_index * (long)sizeof(s_weapon_barrel);
    s_weapon_barrel *barrel = (s_weapon_barrel *)((byte *)weapon->barrels + barrel_offset);
    s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
    s_weapon_barrel_definition *barrel_definition = &definition->barrels[barrel_index];
    long unit_index = weapon_get_owner_unit_index(weapon_index);
    long unit_tag_index = NONE, tag_index = NONE;
    real scale_a = 0.0f, scale_b = 0.0f;
    bool fired = false, failure = false;
    long rounds = barrel_definition->rounds_minimum;
    long burst = 0;
    function_b7360(weapon_index);
    if (WEAPON_REAL_AT(barrel, 0x24) >= 1.0f)
    {
        burst = (long)floor(WEAPON_REAL_AT(barrel, 0x24));
        rounds *= burst + 1;
    }
    if (barrel_definition->magazine_index != NONE)
    {
        s_weapon_magazine_definition *magazine_definition = &definition->magazines[barrel_definition->magazine_index];
        s_weapon_magazine *magazine = &weapon->magazines[barrel_definition->magazine_index];
        if (magazine->rounds_loaded < rounds && magazine->rounds_loaded >= barrel_definition->rounds_minimum)
        {
            burst = 0;
            rounds = barrel_definition->rounds_minimum;
        }
        if ((magazine->rounds_loaded >= rounds || TEST_FIELD_BIT(barrel_definition->flag2)) &&
            (!TEST_FIELD_BIT(definition->flag11) || !(weapon->heat >= 1.0f) ||
                function_106030(weapon_index)) && magazine->rounds_loaded >= barrel_definition->rounds_per_shot &&
            (!TEST_FIELD_BIT(definition->flag19) || unit_index == NONE ||
                !(((1 << ((byte *)g_4e0300->data)[(unit_index & 0xffff) * 12 + 3]) & 2)) ||
                !(function_d1210(unit_index) > 0.0f)) && !barrel->flag2)
        {
            if (TEST_FIELD_BIT(((s_weapon_item_flags_view *)weapon)->flag3)) magazine->rounds_loaded -= (short)rounds;
            if (magazine->rounds_loaded <= 0)
                magazine->rounds_loaded = 0;
            else if (magazine_definition->flags & 2)
                function_105a80(5, weapon_index, barrel_definition->magazine_index);
            fired = true;
        }
    }
    else if (!TEST_FIELD_BIT(definition->flag11) || !(weapon->heat >= 1.0f))
    {
        fired = true;
    }
    if (fired)
        function_a7cd0(weapon_index);

    if (barrel_definition->firing_effect_count > 0)
    {
        if (WEAPON_SHORT_AT(barrel, 0xc) <= 0)
        {
            short original = WEAPON_SHORT_AT(barrel, 0xa);
            short effect_index = original;
            if (TEST_FIELD_BIT(barrel_definition->flag1))
                effect_index = (short)((long)_random(&g_4e7408->unknown0, NULL, 0) % barrel_definition->firing_effect_count);
            do
            {
                if (WEAPON_WORD_AT_102FB0(barrel, 8) == ((1 << barrel_definition->firing_effect_count) - 1))
                    WEAPON_WORD_AT_102FB0(barrel, 8) = 0;
                do
                {
                    ++effect_index;
                    if (effect_index >= barrel_definition->firing_effect_count) effect_index = 0;
                } while (WEAPON_WORD_AT_102FB0(barrel, 8) & (1 << effect_index));
                byte *entry = (byte *)barrel_definition->firing_effects + effect_index * 0x34;
                WEAPON_SHORT_AT(barrel, 0xa) = effect_index;
                WEAPON_WORD_AT_102FB0(barrel, 8) |= (word)(1 << effect_index);
                short lower = WEAPON_SHORT_AT(entry, 0), upper = WEAPON_SHORT_AT(entry, 2);
                if (lower == upper)
                    WEAPON_SHORT_AT(barrel, 0xc) = lower;
                else
                    WEAPON_SHORT_AT(barrel, 0xc) = (short)(lower + ((_random(&g_4e7408->unknown0, NULL, 0) * (upper - lower)) >> 16));
            } while (WEAPON_SHORT_AT(barrel, 0xc) <= 0 && effect_index != original);
        }
        --WEAPON_SHORT_AT(barrel, 0xc);
        byte *entry = (byte *)((byte *)barrel_definition->firing_effects + WEAPON_SHORT_AT(barrel, 0xa) * 0x34);
        if (WEAPON_REAL_AT(definition, 0x25c) > 0.0f && WEAPON_REAL_AT(definition, 0x25c) < 1.0f && weapon->heat > WEAPON_REAL_AT(definition, 0x25c))
        {
            real chance = (weapon->heat - WEAPON_REAL_AT(definition, 0x25c)) * WEAPON_REAL_AT(definition, 0x260) / (1.0f - WEAPON_REAL_AT(definition, 0x25c));
            if (chance > function_x82e52f(&g_4e7408->unknown0, NULL, 0))
                failure = true;
        }
        short mode;
        if (!fired) {
            mode = 2;
            barrel->flag6 = true;
            barrel->flag7 = true;
            scale_b = 1.0f;
            scale_a = 0.0f;
        } else {
            scale_b = WEAPON_REAL_AT(barrel, 0x10);
            if (failure) {
                mode = 1;
                scale_a = 0.0f;
            } else {
                mode = 0;
                if (WEAPON_REAL_AT(definition, 0x154) == 0.0f)
                    scale_a = 0.0f;
                else
                    scale_a = WEAPON_REAL_AT(weapon, 0x180) / WEAPON_REAL_AT(definition, 0x154);
            }
        }
        tag_index = WEAPON_LONG_AT(entry, 8 + mode * 8);
        unit_tag_index = WEAPON_LONG_AT(entry, 0x20 + mode * 8);
    }

    if (fired)
    {
        if (burst) WEAPON_REAL_AT(barrel, 0x24) -= (real)burst;
        barrel->value06 += (short)(burst + 1);
        WEAPON_SHORT_AT(barrel, 0x2c) = (short)burst;
        ++WEAPON_BYTE_AT(barrel, 0x2e);
        WEAPON_LONG_AT(weapon, 0x248) = g_510c54->game_time;
        function_105fa0(weapon_index, failure ? (barrel_index ? 4 : 3) : (barrel_index ? 2 : 1));
        s_weapon *updated = WEAPON_GET(weapon_index);
        s_record_pool *objects = g_4e0300;
        s_weapon_barrel_definition *updated_definition = &WEAPON_DEFINITION(updated)->barrels[barrel_index];
        if (updated_definition->value_9c > 0.0f && !TEST_FIELD_BIT(updated_definition->flag4))
            ((s_weapon_barrel *)((byte *)updated->barrels + barrel_offset))->value14 = 1.0f;
        if (WEAPON_REAL_AT(barrel_definition, 0xa0) > 0.0f) WEAPON_REAL_AT(barrel, 0x18) = 1.0f;
        if (g_4e6948->state == 2)
        {
            long owner = function_101fb0(weapon_index);
            if (owner != NONE)
            {
                s_weapon_unit *owner_unit = ((s_weapon_unit_header *)objects->data)[owner & 0xffff].unit;
                if (owner_unit->player_index != NONE) function_1628f0(owner_unit->player_index, 1);
            }
        }
        if (unit_index != NONE && WEAPON_LONG_AT(((s_weapon_header *)objects->data)[unit_index & 0xffff].weapon, 0x13c) != NONE)
            function_d0e60(unit_index, WEAPON_REAL_AT(definition, 0x27c), WEAPON_REAL_AT(definition, 0x280));
        WEAPON_REAL_AT(weapon, 0x180) += WEAPON_REAL_AT(barrel_definition, 0xa4);
        if (!TEST_FIELD_BIT(((s_weapon_item_flags_view *)weapon)->flag3) && WEAPON_REAL_AT(weapon, 0x180) > WEAPON_REAL_AT(definition, 0x154))
            WEAPON_REAL_AT(weapon, 0x180) = WEAPON_REAL_AT(definition, 0x154);
        else if (WEAPON_REAL_AT(weapon, 0x180) > 1.0f)
            WEAPON_REAL_AT(weapon, 0x180) = 1.0f;
        if (!TEST_FIELD_BIT(definition->flag26))
            function_101db0(weapon_index, barrel_definition->value_a8);
        function_1058b0(weapon_index, barrel_index ? 2 : 1, false);
        if (!failure)
        {
            barrel->flag1 = true;
            weapon->status_flag0 = true;
            function_bfc30(unit_index, WEAPON_SHORT_AT(barrel_definition, 0x36), true);
        }
        if (unit_index != NONE && unit_tag_index != NONE)
        {
            long redirected = function_c7100(unit_index);
            long target_102fb0 = unit_index;
            if (redirected != NONE) target_102fb0 = redirected;
            function_d03e0(target_102fb0, unit_tag_index);
        }
        if (definition->reload_style == 3 && barrel_index == 1) weapon->status_flag3 = true;
        if (unit_index != NONE)
        {
            if (unit_get_player_index(unit_index) != NONE)
            {
                long player_slot = *(short *)(g_4e8c24->data + (unit_get_player_index(unit_index) & 0xffff) * 0x21c + 0x28);
                if (player_slot != NONE)
                {
                    real value = function_17ca10(WEAPON_REAL_AT(barrel, 0x20), WEAPON_SHORT_AT(barrel_definition, 0xc0));
                    point2f kick = { 0.0f, WEAPON_REAL_AT(barrel_definition, 0xb0) +
                        (WEAPON_REAL_AT(barrel_definition, 0xb4) - WEAPON_REAL_AT(barrel_definition, 0xb0)) * value };
                    function_187510(player_slot, kick.x, kick.y);
                }
            }
            function_c86e0(unit_index, true);
        }
    }

    if (WEAPON_REAL_AT(weapon, 0x180) > WEAPON_REAL_AT(definition, 0x158) &&
        WEAPON_REAL_AT(definition, 0x15c) > function_x82e52f(&g_4e7408->unknown0, NULL, 0))
        function_104030(weapon_index);
    barrel->timer = 0;
    if (WEAPON_BIT_AT(barrel_definition, 0, 12))
    {
        s_object_marker markers[64];
        long marker_name = function_101b10(barrel_index, weapon_index);
        long owner_index = function_101ec0(weapon_index);
        long count = function_b8d30(owner_index, marker_name, markers, 64, false);
        if (count >= 1)
        {
            long selected = WEAPON_BYTE_AT(barrel, 0x2e) % count;
            long model_owner_102fb0 = function_101ec0(weapon_index);
            s_effect_marker marker;
            marker.name = marker_name;
            marker.position = markers[selected].matrix.position;
            marker.forward = markers[selected].matrix.forward;
            function_176970(NULL, scale_b, tag_index, model_owner_102fb0,
                markers[selected].node_index, 1, &marker, scale_a, NULL, NULL, false);
        }
    }
    else
        WEAPON_LONG_AT(barrel, 0x30) = function_1039a0(weapon_index, tag_index, WEAPON_LONG_AT(barrel, 0x30), scale_b, scale_a);
}


real function_d1490(long object_index, long child_index);
short first_person_weapon_animation_ticks(long weapon_index, long animation_name, short type);
void function_10d4e0(long item_index);
void function_177260(long effect_index, bool flag);
bool function_177610(long effect_index);
bool function_102100(short barrel_index, long weapon_index, bool *finished, bool *blocked);
void __stdcall function_bf600(long user, real frame, s_animation_frame_event const *event);
void __stdcall function_ba7f0(long object_index, long region_index, long bit_index, long bit_mask);

PRIVATE __forceinline void weapon_clear_trigger(long weapon_index, short trigger_index)
{
    s_weapon *weapon = WEAPON_GET(weapon_index);
    long offset = trigger_index * (long)sizeof(s_weapon_trigger);
    ((s_weapon_trigger *)(offset + (byte *)weapon->triggers))->state = 0;
    ((s_weapon_trigger *)(offset + (byte *)weapon->triggers))->timer = 0;
}

PRIVATE __forceinline long weapon_visible_model_owner(long weapon_index)
{
    s_weapon *weapon = WEAPON_GET(weapon_index);
    s_weapon_header *header = &((s_weapon_header *)g_4e0300->data)[weapon_index & 0xffff];
    byte header_flags = header->flags;
    s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
    long result = weapon_index;
    bool hidden = (header_flags & 0x10) || (WEAPON_LONG_AT(weapon, 4) & 1);
    if (hidden || definition->model_index == NONE)
        if (weapon->parent_index != NONE) result = weapon->parent_index;
    return result;
}

PRIVATE __forceinline void weapon_trigger_barrel(long weapon_index, short barrel_index)
{
    s_weapon_barrel *barrel = &WEAPON_GET(weapon_index)->barrels[barrel_index];
    barrel->flag0 = true;
}
/* advances a weapon: animation, heat, cooling, magazines, triggers and barrels */
// @retail 0xfdfb0
bool __stdcall function_fdfb0(long weapon_index)
{
    s_weapon *weapon = weapon_get_102e10(weapon_index);
    s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
    bool dual = function_101690(weapon_index);
    long unit_index = weapon_get_owner_unit_index(weapon_index);
    real scale = function_d1490(unit_index, weapon_index);
    bool blocked = false;
    long player_index = NONE;
    if (TEST_FIELD_BIT(definition->flag27)) scale = dual ? 1.0f : 0.0f;
    long owner_index = function_101fb0(weapon_index);
    if (owner_index != NONE)
    {
        s_weapon_unit *owner = (s_weapon_unit *)WEAPON_GET(owner_index);
        if (owner->player_index != NONE)
            player_index = owner->player_index;
    }
    if (weapon->object_index_194 != NONE && !function_badc0(weapon->object_index_194, NONE)) weapon->object_index_194 = NONE;
    bool result = function_105e80(weapon_index);
    if (WEAPON_GET(weapon_index)->animation_state_offset != NONE)
    {
        s_animation_state *state = (s_animation_state *)((byte *)weapon + weapon->animation_state_offset);
        s_animation *animation = state->channels[0].function_1c6440();
        state->update(function_bf600, weapon_index, 0, NULL, NULL);
        long ch_flags = state->channels[0].unknown11;
        if (state->channels[0].unknown14 & 1) function_105740(weapon_index);
        else if ((ch_flags & 2) || (animation && WEAPON_SHORT_AT(animation, 0x14) == 1)) function_105800(weapon_index);
        if (state->channels[0].graph_tag_index != NONE && state->channels[0].animation_id.index != NONE &&
            (state->channels[0].flags & 1) && !(state->channels[0].unknown11 & 9) &&
            WEAPON_SHORT_AT(animation, 0x14) > 1) result = true;
    }
    if (!(bool)((weapon->status_flags >> 5) & 1))
    {
        --WEAPON_SHORT_AT(weapon, 0x19e);
        if (WEAPON_SHORT_AT(weapon, 0x19e) <= 0) WEAPON_BYTE_AT(weapon, 0x16c) |= 0x20;
        result = true;
    }
    if (TEST_FIELD_BIT(definition->flag10) && weapon->parent_index == NONE &&
        WEAPON_BIT_AT(weapon, 4, 8)) function_10d4e0(weapon_index);
    if ((bool)(((word)weapon->value_16e >> 7) & 1)) function_105840(weapon_index);
    if (weapon->value_16e & 1)
    {
        if (WEAPON_REAL_AT(weapon, 0x190) == 0.0f)
        {
            weapon->status_flags &= ~0x10;
            WEAPON_REAL_AT(weapon, 0x190) = 1.0f;
        }
        else
        {
            weapon->status_flags &= ~0x10;
            WEAPON_REAL_AT(weapon, 0x190) = 0.0f;
        }
    }
    if (WEAPON_REAL_AT(weapon, 0x18c) != WEAPON_REAL_AT(weapon, 0x190))
    {
        bool increasing = WEAPON_REAL_AT(weapon, 0x190) > WEAPON_REAL_AT(weapon, 0x18c);
        if (!(bool)((weapon->status_flags >> 4) & 1))
        {
            long tag = increasing ? WEAPON_LONG_AT(definition, 0x248) : WEAPON_LONG_AT(definition, 0x250);
            if (tag != NONE) function_1039a0(weapon_index, tag, NONE, 0.0f, 0.0f);
            WEAPON_BYTE_AT(weapon, 0x16c) |= 0x10;
        }
        if (increasing)
        {
            WEAPON_REAL_AT(weapon, 0x18c) += WEAPON_REAL_AT(definition, 0x2d8) * g_510c54->rate;
            WEAPON_REAL_AT(weapon, 0x18c) = WEAPON_REAL_AT(weapon, 0x18c) > WEAPON_REAL_AT(weapon, 0x190) ? WEAPON_REAL_AT(weapon, 0x190) : WEAPON_REAL_AT(weapon, 0x18c);
        }
        else
        {
            WEAPON_REAL_AT(weapon, 0x18c) -= WEAPON_REAL_AT(definition, 0x2dc) * g_510c54->rate;
            WEAPON_REAL_AT(weapon, 0x18c) = WEAPON_REAL_AT(weapon, 0x18c) > WEAPON_REAL_AT(weapon, 0x190) ? WEAPON_REAL_AT(weapon, 0x18c) : WEAPON_REAL_AT(weapon, 0x190);
        }
        result = true;
    }
    if (WEAPON_REAL_AT(weapon, 0x180) > 0.0f)
    {
        if (WEAPON_REAL_AT(weapon, 0x180) >= WEAPON_REAL_AT(definition, 0x154) && !TEST_FIELD_BIT(weapon->status_flag1))
        {
            word *flags = &weapon->status_flags;
            *flags |= 2;
            long owner = function_101f20(weapon_index);
            if (owner != NONE) function_c86e0(owner, false);
            if (definition->reload_style == 3 && (bool)((weapon->status_flags >> 3) & 1)) WEAPON_BYTE_AT(weapon, 0x16c) &= 0xf7;
            else function_105fa0(weapon_index, 14);
        }
        if (WEAPON_REAL_AT(weapon, 0x188) == 0.0f)
        {
            bool overheated = (bool)((weapon->status_flags >> 1) & 1);
            real rate;
            if (overheated && WEAPON_REAL_AT(definition, 0x168) > 0.0f) rate = WEAPON_REAL_AT(definition, 0x168);
            else rate = WEAPON_REAL_AT(definition, 0x160);
            real delta = g_510c54->rate * rate;
            if (WEAPON_REAL_AT(definition, 0x254) > 0.0f) delta *= 1.0f - weapon->heat * WEAPON_REAL_AT(definition, 0x254);
            WEAPON_REAL_AT(weapon, 0x180) -= delta;
            if (WEAPON_REAL_AT(weapon, 0x180) < 0.0f) WEAPON_REAL_AT(weapon, 0x180) = 0.0f;
            if (overheated && !(bool)((weapon->status_flags >> 2) & 1))
            {
                short ticks = first_person_weapon_animation_ticks(weapon_index, 0x08000071, 1);
                if (ticks <= 1) ticks = 1;
                if ((WEAPON_REAL_AT(weapon, 0x180) - WEAPON_REAL_AT(definition, 0x150)) / delta <= (real)ticks)
                {
                    weapon->status_flags |= 4;
                    function_105fa0(weapon_index, 15);
                }
            }
        }
        if ((bool)((weapon->status_flags >> 1) & 1) && WEAPON_REAL_AT(definition, 0x150) > WEAPON_REAL_AT(weapon, 0x180))
            WEAPON_BYTE_AT(weapon, 0x16c) &= 0xf9;
        result = true;
    }
    long overheated_tag = WEAPON_LONG_AT(definition, 0x170);
    if (overheated_tag != NONE)
    {
        bool item_flag = TEST_FIELD_BIT(weapon->item_flag1);
        bool active = (bool)((weapon->status_flags >> 1) & 1) && !item_flag;
        long effect = WEAPON_LONG_AT(weapon, 0x244);
        bool has_effect = (effect != NONE);
        if (active != has_effect)
        {
            if (active) WEAPON_LONG_AT(weapon, 0x244) = function_103a60(weapon_index, overheated_tag);
            else
            {
                if (item_flag) function_177610(effect);
                else function_177260(effect, true);
                WEAPON_LONG_AT(weapon, 0x244) = NONE;
            }
        }
    }
    WEAPON_REAL_AT(weapon, 0x188) = 0.0f;
    if (weapon->state_ticks > 0) { --weapon->state_ticks; result = true; }
    bool pressed[3], released[3];
    released[0] = (bool)(((word)weapon->value_16e >> 3) & 1);
    released[1] = (bool)(((word)weapon->value_16e >> 4) & 1);
    pressed[0] = (bool)(((word)weapon->value_16e >> 1) & 1);
    pressed[1] = (bool)(((word)weapon->value_16e >> 2) & 1);
    pressed[2] = (bool)(((word)weapon->value_16e >> 8) & 1);
    released[2] = false;
    s_weapon *updated = WEAPON_GET(weapon_index);
    if ((bool)(((word)updated->value_16e >> 5) & 1) || updated->state_ticks > 0 || (bool)((updated->status_flags >> 1) & 1))
    { weapon->value_174 = 0; blocked = true; result = true; }
    for (short i = 0; i < definition->magazine_count; ++i) result |= function_fdd50(weapon_index, i);
    for (short i = 0; i < definition->trigger_count; ++i)
    {
        s_weapon_trigger *trigger = &weapon->triggers[i];
        s_weapon_trigger_definition *trigger_entry = &definition->triggers[i];
        bool down = false;
        bool up = false;
        if (trigger->timer > 0) { --trigger->timer; result = true; }
        if (!blocked)
        {
            long input = WEAPON_SHORT_AT(trigger_entry, 4);
            down = pressed[input];
            up = released[input];
            if (trigger->flag7) down = true;
        }
        switch (trigger->state)
        {
        case 0:
            switch (trigger_entry->behavior)
            {
            case 0:
                if ((down || up) && WEAPON_SHORT_AT(trigger_entry, 8) != NONE && function_102540(weapon_index, WEAPON_SHORT_AT(trigger_entry, 8), false))
                { trigger->flag5 = true; weapon_trigger_barrel(weapon_index, WEAPON_SHORT_AT(trigger_entry, 8)); }
                else trigger->flag5 = false;
                if (!down || up) function_102f70(weapon_index, WEAPON_SHORT_AT(trigger_entry, 8));
                break;
            case 1:
                if (down)
                {
                    if (trigger->flag0 && WEAPON_SHORT_AT(trigger_entry, 8) != NONE && function_102540(weapon_index, WEAPON_SHORT_AT(trigger_entry, 8), false))
                    { weapon_trigger_barrel(weapon_index, WEAPON_SHORT_AT(trigger_entry, 8)); trigger->flag0 = false; }
                }
                else { trigger->flag0 = true; function_102f70(weapon_index, WEAPON_SHORT_AT(trigger_entry, 8)); }
                break;
            case 4:
                if (down)
                {
                    if (trigger->flag0)
                    {
                        bool secondary = (bool)(((word)weapon->value_16e >> 6) & 1);
                        if (!secondary)
                        {
                            if (WEAPON_SHORT_AT(trigger_entry, 8) != NONE && function_102540(weapon_index, WEAPON_SHORT_AT(trigger_entry, 8), false))
                            { weapon_trigger_barrel(weapon_index, WEAPON_SHORT_AT(trigger_entry, 8)); trigger->flag0 = false; }
                        }
                        if (secondary)
                        {
                            if (WEAPON_SHORT_AT(trigger_entry, 0xa) != NONE && function_102540(weapon_index, WEAPON_SHORT_AT(trigger_entry, 0xa), false))
                            { weapon_trigger_barrel(weapon_index, WEAPON_SHORT_AT(trigger_entry, 0xa)); trigger->flag0 = false; }
                        }
                    }
                }
                else { trigger->flag0 = true; function_102f70(weapon_index, WEAPON_SHORT_AT(trigger_entry, 8)); function_102f70(weapon_index, WEAPON_SHORT_AT(trigger_entry, 0xa)); }
                break;
            case 5:
                if (down)
                {
                    if (trigger->flag0 && function_102540(weapon_index, 0, false))
                    {
                        if (player_index != NONE)
                        {
                            long target; byte target_entry;
                            if (function_106280(weapon_index, &target, &target_entry)) function_103c40(weapon_index, i);
                            else
                            {
                                if (WEAPON_SHORT_AT(trigger_entry, 8) != NONE && function_102540(weapon_index, WEAPON_SHORT_AT(trigger_entry, 8), false))
                                { weapon_trigger_barrel(weapon_index, WEAPON_SHORT_AT(trigger_entry, 8)); trigger->flag0 = false; }
                            }
                        }
                        else if (WEAPON_SHORT_AT(trigger_entry, 0xa) != NONE && function_102540(weapon_index, WEAPON_SHORT_AT(trigger_entry, 0xa), false))
                        { weapon_trigger_barrel(weapon_index, WEAPON_SHORT_AT(trigger_entry, 0xa)); trigger->flag0 = false; }
                    }
                }
                else { trigger->flag0 = true; function_102f70(weapon_index, WEAPON_SHORT_AT(trigger_entry, 8)); function_102f70(weapon_index, WEAPON_SHORT_AT(trigger_entry, 0xa)); }
                break;
            case 2:
                if (!blocked)
                {
                    if (weapon->value_170 > 0 || weapon->value_171 > 0)
                    {
                        bool press, hold, release;
                        function_1027b0(weapon_index, i, &press, &hold, &release);
                        if (press)
                        {
                            trigger->flag3 = true;
                            switch (WEAPON_SHORT_AT(trigger_entry, 0x1a))
                            {
                            case 0: if (WEAPON_SHORT_AT(trigger_entry, 8) != NONE && function_102540(weapon_index, WEAPON_SHORT_AT(trigger_entry, 8), false)) weapon_trigger_barrel(weapon_index, WEAPON_SHORT_AT(trigger_entry, 8)); break;
                            case 3: if (WEAPON_SHORT_AT(trigger_entry, 0xa) != NONE && function_102540(weapon_index, WEAPON_SHORT_AT(trigger_entry, 0xa), false)) weapon_trigger_barrel(weapon_index, WEAPON_SHORT_AT(trigger_entry, 0xa)); break;
                            case 1: if (function_103a90(weapon_index, i)) function_103ce0(weapon_index, i); break;
                            case 2: function_103b10(weapon_index, i); break;
                            }
                        }
                        if (hold)
                        {
                            trigger->flag4 = true;
                            switch (WEAPON_SHORT_AT(trigger_entry, 0x18))
                            {
                            case 0: if (WEAPON_SHORT_AT(trigger_entry, 0xa) != NONE && function_102540(weapon_index, WEAPON_SHORT_AT(trigger_entry, 0xa), false)) weapon_trigger_barrel(weapon_index, WEAPON_SHORT_AT(trigger_entry, 0xa)); break;
                            case 3: if (WEAPON_SHORT_AT(trigger_entry, 8) != NONE && function_102540(weapon_index, WEAPON_SHORT_AT(trigger_entry, 8), false)) weapon_trigger_barrel(weapon_index, WEAPON_SHORT_AT(trigger_entry, 8)); break;
                            case 1: if (function_103a90(weapon_index, i)) function_103ce0(weapon_index, i); break;
                            case 2: if (player_index != NONE) function_103b10(weapon_index, i); else function_103bd0(weapon_index, i); break;
                            }
                        }
                        if (release)
                        { trigger->flag3 = false; trigger->flag4 = false; function_102f70(weapon_index, WEAPON_SHORT_AT(trigger_entry, 8)); function_102f70(weapon_index, WEAPON_SHORT_AT(trigger_entry, 0xa)); }
                    }
                    else
                    {
                        if (up)
                        {
                            if (WEAPON_SHORT_AT(trigger_entry, 0x18) == 1 && function_103a90(weapon_index, i))
                            { function_103ce0(weapon_index, i); trigger->flag6 = true; }
                        }
                        else
                        { trigger->flag3 = false; trigger->flag4 = false; function_102f70(weapon_index, WEAPON_SHORT_AT(trigger_entry, 8)); function_102f70(weapon_index, WEAPON_SHORT_AT(trigger_entry, 0xa)); }
                    }
                }
                else { weapon->value_171 = 0; weapon->value_170 = 0; weapon->value_173 = 0; }
                break;
            case 3:
                if ((down || up) && function_103a90(weapon_index, i))
                { if (up) trigger->flag6 = true; function_103ce0(weapon_index, i); }
                else function_102f70(weapon_index, WEAPON_SHORT_AT(trigger_entry, 8));
                break;
            }
            break;
        case 1:
            if (trigger->timer)
            {
                if (!down && !up)
                {
                    if (trigger->flag6) trigger->flag6 = false;
                    else if (WEAPON_SHORT_AT(trigger_entry, 8) != NONE) weapon_trigger_barrel(weapon_index, WEAPON_SHORT_AT(trigger_entry, 8));
                    weapon_clear_trigger(weapon_index, i);
                    if (trigger->effect_index != NONE) { function_177260(trigger->effect_index, true); trigger->effect_index = NONE; }
                }
            }
            else function_102d60(weapon_index, i);
            break;
        case 2:
            if (!trigger->flag6)
            {
                if (!down && !blocked) function_102e10(weapon_index, i);
                if (!trigger->timer) function_102f10(weapon_index, i);
            }
            else if (!up)
            {
                weapon_clear_trigger(weapon_index, i);
                if (trigger->effect_index != NONE) { function_177260(trigger->effect_index, true); trigger->effect_index = NONE; }
                trigger->flag6 = false;
            }
            break;
        case 3:
        case 7:
            if (!down && !blocked)
            {
                if (trigger->state != 7)
                {
                    if (WEAPON_SHORT_AT(trigger_entry, 8) != NONE && function_102540(weapon_index, WEAPON_SHORT_AT(trigger_entry, 8), false))
                    { weapon_trigger_barrel(weapon_index, WEAPON_SHORT_AT(trigger_entry, 8)); trigger->flag0 = false; }
                }
                weapon_clear_trigger(weapon_index, i);
            }
            else
            { long target; byte target_entry; if (function_106280(weapon_index, &target, &target_entry)) function_103c40(weapon_index, i); }
            break;
        case 5:
            if (!down && !blocked)
            {
                if (WEAPON_SHORT_AT(trigger_entry, 8) != NONE && function_102540(weapon_index, WEAPON_SHORT_AT(trigger_entry, 8), false))
                { weapon_trigger_barrel(weapon_index, WEAPON_SHORT_AT(trigger_entry, 8)); trigger->flag0 = false; }
                weapon_clear_trigger(weapon_index, i);
            }
            else
            {
                long target; byte target_entry;
                if (function_106280(weapon_index, &target, &target_entry))
                {
                    if (weapon->object_index_194 == target)
                    { weapon->entry_177 = target_entry; if (!trigger->timer) function_103bd0(weapon_index, i); }
                    else { function_103c40(weapon_index, i); weapon->object_index_194 = target; weapon->entry_177 = target_entry; }
                }
                else function_103b70(weapon_index, i);
            }
            break;
        case 6:
            if (!down && !blocked)
            { if (WEAPON_SHORT_AT(trigger_entry, 0xa) != NONE && function_102540(weapon_index, WEAPON_SHORT_AT(trigger_entry, 0xa), false)) weapon_trigger_barrel(weapon_index, WEAPON_SHORT_AT(trigger_entry, 0xa)); weapon_clear_trigger(weapon_index, i); }
            else
            {
                long target; byte target_entry;
                long owner = weapon_get_owner_unit_index(weapon_index);
                if (function_1061c0(owner, &target, &target_entry) && weapon->object_index_194 == target) function_103bd0(weapon_index, i);
                if (!trigger->timer && player_index != NONE) function_103b70(weapon_index, i);
            }
            break;
        case 4: break;
        }
        if (trigger->state || down || up) result = true;
    }
    for (short i = 0; i < definition->barrel_count; ++i)
    {
        s_weapon_barrel *barrel = &weapon->barrels[i];
        s_weapon_barrel_definition *barrel_definition = &definition->barrels[i];
        bool active = false;
        if (barrel->value14 > 0.0f)
        { barrel->value14 -= WEAPON_REAL_AT(barrel_definition, 0xd0) * g_510c54->rate; if (barrel->value14 <= 0.0f) barrel->value14 = 0.0f; result = true; }
        if (WEAPON_REAL_AT(barrel, 0x18) > 0.0f)
        { WEAPON_REAL_AT(barrel, 0x18) -= WEAPON_REAL_AT(barrel_definition, 0xcc) * g_510c54->rate; if (WEAPON_REAL_AT(barrel, 0x18) <= 0.0f) WEAPON_REAL_AT(barrel, 0x18) = 0.0f; result = true; }
        if (barrel->ticks > 0) { --barrel->ticks; result = true; }
        switch (barrel->state)
        {
        case 0:
            if (blocked) barrel->flag0 = false;
            else if (barrel->flag0)
            {
                bool wait = false;
                if ((TEST_FIELD_BIT(barrel_definition->flag9) || TEST_FIELD_BIT(barrel_definition->flag10)) && definition->barrel_count > 1)
                {
                    s_weapon_barrel *other = &weapon->barrels[i == 0];
                    if (other->state == 1 && TEST_FIELD_BIT(barrel_definition->flag9)) wait = true;
                    if (other->state == 3 && TEST_FIELD_BIT(barrel_definition->flag10)) wait = true;
                }
                if (!wait) barrel->state = 1;
                result = true;
            }
            else if (function_1023d0(weapon_index, i)) result = true;
            if (barrel->state != 1) break;
        case 1:
            {
                bool finished = false, stopped = false;
                if (blocked) function_103e60(weapon_index, i);
                else if (function_102100(i, weapon_index, &finished, &stopped))
                {
                    if (finished && !barrel->flag0) function_103e60(weapon_index, i);
                    else { barrel->flag0 = false; active = true; function_102fb0(weapon_index, i); }
                }
                else if (stopped) function_103e60(weapon_index, i);
                else if (finished && !barrel->flag0) function_103e60(weapon_index, i);
                else
                { active = true; long ticks = barrel->timer + 1; barrel->timer = (char)(ticks > 127 ? 127 : ticks); }
            }
            break;
        case 2: if (!barrel->ticks) function_103f60(weapon_index, i); break;
        case 3: if (!barrel->ticks) function_103dd0(weapon_index, i); break;
        }
        if (barrel->state || barrel->ticks > 0) result = true;
        if (active)
        {
            WEAPON_REAL_AT(barrel, 0x10) += WEAPON_REAL_AT(barrel_definition, 0xd4) * g_510c54->rate;
            if (WEAPON_REAL_AT(barrel, 0x10) > 1.0f) WEAPON_REAL_AT(barrel, 0x10) = 1.0f;
            if (WEAPON_REAL_AT(barrel_definition, 0x18) != 0.0f && !barrel->flag3 && WEAPON_REAL_AT(barrel, 0x10) > WEAPON_REAL_AT(barrel_definition, 0x18))
            { function_ba7f0(weapon_visible_model_owner(weapon_index), NONE, 0, NONE); barrel->flag3 = true; }
        }
        else
        {
            if (WEAPON_REAL_AT(barrel, 0x10) > 0.0f)
            {
                WEAPON_REAL_AT(barrel, 0x10) -= WEAPON_REAL_AT(barrel_definition, 0xd8) * g_510c54->rate;
                if (WEAPON_REAL_AT(barrel, 0x10) < 0.0f) WEAPON_REAL_AT(barrel, 0x10) = 0.0f;
                result = true;
            }
            if (barrel->flag3 && WEAPON_REAL_AT(barrel_definition, 0x18) > WEAPON_REAL_AT(barrel, 0x10))
            { function_ba7f0(weapon_visible_model_owner(weapon_index), NONE, 0, 0); barrel->flag3 = false; }
        }
        if (WEAPON_REAL_AT(barrel, 0x10) > 0.0f)
        {
            real old = (real)WEAPON_BYTE_AT(weapon, 0x175) * (1.0f / 255.0f);
            real increment = WEAPON_REAL_AT(barrel, 0x10) * (1.0f / 7.0f);
            if (WEAPON_REAL_AT(barrel_definition, 0x14) > 0.0f)
                increment = (WEAPON_REAL_AT(barrel, 0x10) * (1.0f / 7.0f)) * WEAPON_REAL_AT(barrel_definition, 0x14);
            WEAPON_BYTE_AT(weapon, 0x175) = (byte)(long)((increment + old) * 255.0f);
        }
        if (active)
        {
            WEAPON_REAL_AT(barrel, 0x20) += WEAPON_REAL_AT(barrel_definition, 0xc4) * g_510c54->rate;
            WEAPON_REAL_AT(barrel, 0x20) = (real)(WEAPON_REAL_AT(barrel, 0x20) > 1.0 ? 1.0 : WEAPON_REAL_AT(barrel, 0x20));
            WEAPON_REAL_AT(barrel, 0x1c) += ((1.0f - scale) * WEAPON_REAL_AT(barrel_definition, 0xdc) + scale * WEAPON_REAL_AT(barrel_definition, 0x50)) * g_510c54->rate;
            WEAPON_REAL_AT(barrel, 0x1c) = WEAPON_REAL_AT(barrel, 0x1c) > 1.0f ? 1.0f : WEAPON_REAL_AT(barrel, 0x1c);
            result = true;
        }
        else if (WEAPON_REAL_AT(barrel, 0x1c) > 0.0f)
        {
            WEAPON_REAL_AT(barrel, 0x20) -= WEAPON_REAL_AT(barrel_definition, 0xc8) * g_510c54->rate;
            WEAPON_REAL_AT(barrel, 0x20) = (real)(WEAPON_REAL_AT(barrel, 0x20) > 0.0 ? WEAPON_REAL_AT(barrel, 0x20) : 0.0);
            WEAPON_REAL_AT(barrel, 0x1c) -= ((1.0f - scale) * WEAPON_REAL_AT(barrel_definition, 0xe0) + scale * WEAPON_REAL_AT(barrel_definition, 0x54)) * g_510c54->rate;
            WEAPON_REAL_AT(barrel, 0x1c) = WEAPON_REAL_AT(barrel, 0x1c) > 0.0f ? WEAPON_REAL_AT(barrel, 0x1c) : 0.0f;
            result = true;
        }
    }
    return result;
}

void __stdcall function_104150(long weapon_index, short barrel_index);

struct s_entry_pair { long object_index; short entry_index; };
struct s_damage_owner;
struct s_type_1e6529;
struct s_location;
void __stdcall function_c8290(long unit_index, point3f *point, vector3f *aim, vector3f *velocity,
    real const *offsets, bool project, bool use_aim, bool clip);
bool function_109e00(long object_index, vector3f *velocity, bool required);
void function_cafc0(long unit_index, point3f *position);
long function_baf40(long object_index);
bool function_16a7c0(point3f const *from, point3f const *to, long ignore_object_index,
    long ignore_unit_index, point3f *clipped);
bool function_106400(long object_index, bool flag);
bool function_106320(s_entry_pair *pair);
bool function_1a4c00(long player_index, s_entry_pair *pair, bool primary, vector3f *direction, point3f *point);
bool function_1fddd0(long actor_index, point3f const *origin, vector3f *direction,
    real *out_speed, real *spread, long *out_object);
short function_15cca0(long player_index, byte code);
bool function_138880();
void function_b7930(void *data, long tag_index, long object_index, s_effect_owner const *owner);
long __stdcall function_b7b40(void *data);
void random_vector_in_cone(dword *seed, vector3f const *forward, real min_angle, real max_angle, vector3f *result);
vector3f *function_11d000(vector3f const *v, vector3f *out);
void __stdcall function_a7870(long object_index);
void function_fa100(long projectile_index);
transform4x3f *function_b8c00(long object_index, long *node_count);
point3f *function_b9dd0(long object_index, point3f *point);
void function_141590(transform4x3f const *in, transform4x3f *out);
point3f *transform4x3f_apply_point(transform4x3f const *matrix, point3f const *point, point3f *out);
s_location *object_get_root_location(long object_index, s_location *location);
void __stdcall object_get_damage_owner(long object_index, s_damage_owner *owner);
long __stdcall function_d6c80(s_type_1e6529 *data, long ignore_object_index);
void function_a7d50(long index, long group, long target, long node, point3f const *point);
extern short g_47d8e0;
extern short g_4686c4;

union u_weapon_mark_code
{
    byte raw;
    struct
    {
        byte type : 6;
        byte flag6 : 1;
        byte flag7 : 1;
    };
};

/* what function_b7930 builds and function_b7b40 makes a projectile from */
struct s_weapon_projectile_creation
{
	byte unknown00[0x18];
	dword flags;
	point3f position;
	vector3f forward;
	vector3f up;
	vector3f linear_velocity;
	byte unknown4c[0xc4 - 0x4c];
};

// score 734 (was 845): The first difference at +0x1 is the stack probe against retail's 0x1e98 (0x1ea4 at 1105,
// earlier 1120). Entry lookup and indexing agree before the first spills. Retail’s 0x88-byte damage event sits above the
// distinct clipping output and the creation request. The trials replace the raw damage buffer with the existing
// event layout and test whether direct member publication changes the workspace allocation while preserving the
// values and call tuples.
// Earlier at 1121 (was 1121): the projectile code is kept as a dword and narrowed to a short where it is stored (retail
// writes the code as a dword at 0x104450 and reads a word back from the slot at 0x105233), which gives the function
// retail's length (5212 bytes). What still differs is the frame (0x1ea4 against retail's 0x1e98, twelve bytes bigger)
// and the parameter offsets that follow from it, the game mode read (a byte load plus a sign extension where retail
// reads it with one move at 0x10428d) and the layout of the locals below the creation block.
// MiniMax B (11-14): lane B pass over 0x104150; the two parameters are read directly instead of through a pointer to
// them, and the projectile code is a dword narrowed at the store. Not kept: a creation block twelve bytes smaller (the
// frame stays over), the complement and the owner result held in variables, the average loop rewritten, the game mode
// helper inlined, the marker select spelled as a bool.
// Earlier 1143 from 1161 after comparing each statement with retail (11-05, w1B). The shot spread is
// computed only while it is still 0 (0x104dbe-0x104dcb: ucomiss, lahf, test ah 0x44, jp past the block) and low/high fall
// back to +0x74/+0x78 when +0x5c/+0x60 are 0, writing `spread` itself (0x104e4a; the cone call at 0x104e8b reads it);
// function_1fddd0 gets (average-or-origin, direction) (0x1048a9-0x1048da; the source passed the average as the direction);
// function_109e00 fills its own vector (0x1046a1: [esp+0xec]) for the has_motion blend (0x1050c8) while the speed dot
// product reads the function_c8290 vector (0x1046b8-0x1046e0; the source shared one vector, which differed whenever
// function_109e00 wrote it); the mark code passed to function_15cca0 is tag+0x128 & 0x3f with no 0x40 bit (0x104437-0x104444).
// The normalize is inline as in retail (0x104f1d-0x105044), summing i*i + k*k + j*j where function_30bf0 sums i, j, k
// (last-ulp only). Same results, retail's shape: the second function_101fb0 call (a lookup) only when the projectile tag is
// set (0x104c8b); the target entry is a short (0x104835, 0x104866) copied with the object index as 8 bytes (0x105276-0x105284);
// marker index and shot counter are shorts; node_count starts at 0 (0x10535b); the synchronized point starts as {0.0f}
// (0x104260, the value g_468788 points at); up/forward/velocity live in the creation block; the projectile is re-fetched
// for the target store and `&= ~2` (0x10526f, 0x105292).
// Left: retail lays the player-controlled/actor `else if` straight after the player branch (0x104890-0x104935) but ours
// outlines it after the spread block. Round 3 (w3A, fast check): the cause is the `if (!aimed) continue;` edge to the
// loop latch; with the continue replaced by a store (a diagnostic only, as it changes behaviour) the actor block stays inline
// as in retail. Not kept: `aimed` as a loop-scope bool preset true and tested after the whole unit block 1118 (retail tests
// it only inside the actor branch, 0x10492d, and the other paths jump past it to 0x10493b; a preset then overridden value);
// `if (player_index != NONE) player_controlled = true;` as at retail 0x1045df 1136, alone, at retail's 5212 bytes (a flag set
// inside a test). On top of both: the rest of the body wrapped in `if (aimed)` (identical code), the actor tested first with
// the player branch as the `else` 1123, the marker-select `continue` as a bool in three spellings (identical code;
// retail 0x1044e5-0x1044ef materialises it with sete/test/je, ours emits jne). The mark-code expression (retail 0x104437:
// `xor/and/xor` merge of the byte at [esp+0x13], the network flag's slot, with the low six bits, then `and 0xffffff3f`) has
// no natural C spelling: plain `& 0x3f` here. The average loop is retail's (0x104360): retail's `jmp`/`lea ebx,[ebx]`
// before it is the loop-head alignment pad (also at 0x104480); only its pointer anchor differs ([eax-8..eax] against ours
// [eax-4..eax+4]). Frame 0x1ea4 against retail 0x1e98: the locals below the creation block are 12 bytes bigger (retail:
// synchronized point 0xf8, creation 0x104, clipped above it at 0x1c8; ours: clipped between them); moving
// `repeated_direction` into the projectile block changed nothing.
// Steps (fast check): behaviour fixes 1221, creation block 1314, normalize_inline instead of the function_30bf0 call 1274,
// short target + loop-top initialisers 1252, shift-style flag tests + projectile refetches 1143.
// Permuter, 40 minutes (11-05): 1082 only with the `unit_index != NONE` test dropped (a behaviour change), temporaries and
// casts. Not kept.
// Lane N round 411 (fast control 1121).
// Muzzle trace point 1121.
// Ballistic placement 1121.
// Hit transform homes 1121.
// Synchronized node 1137.
// Placement owner scope 1121.
// Placement owner once 1158.
// Damage mode gate 1121.
// Shot player slot 1121.
// Unit flag field 1121 (kept after plain check).
// m3 lane 2 r105 (fast): `owner_index` renamed to sort first or last, `special_marker` renamed to sort first 1121
// each (the same homes: these are spill slots); `motion` declared just before the 0xc8290 call 1135 (5197 bytes), at
// the top of the unit block 1121; `repeated_direction` at loop scope 1121; `center` and `clipped` declared apart 1121.
// The frame stays 0x1ea4 in all of them.
// M3 lane 6 r196 (fast): retail's frame below the markers, from the top: inverse 0x274, center 0x268, point 0x25c, damage
// 0x1d4, clipped 0x1c8, creation 0x104, synchronized point 0xf8, unit velocity 0xec, motion 0xb4, average 0x78, axis 0x6c,
// origin 0x48, direction 0x28 (offsets after the four pushes). Ours has creation above clipped and 12 more bytes of small
// locals. Retail's two rotations keep no 12-byte result: the axis and the direction are written back in place, with
// single floats spilled (0xc8, 0xd0, 0xd4) and the dot product summed i, k, j; ours keeps two 12-byte results (24 bytes).
// Rotation through the shared in-place helper (axis_rotation.h, sine and cosine computed first) 1190 (5150 B, frame
// 0x1ea0); the file's helper with three scalar results written back 1239 (5115 B, frame 0x1e94); the axis read as
// `markers[marker_index].matrix.up` (retail reads it by index, not through the marker pointer) 1121 (same code), with the
// shared helper 1185 (5155 B, 0x1ea0); `point3f clipped, center;` 1121 (same code).
// Round 145 (m3 lane 16, fast, control 1121): retail rotates in place (cross terms precomputed, one spilled, result.i
// stored straight back, j/k kept in registers into the second rotation; no 12-byte result temps): the file's
// weapon_emission_rotate body written in place with the three cross terms named 1211 (5146 bytes, frame 0x1ea0,
// register-masked aligned 286 -> 212); the same with the dot summed i, k, j 1211; with only cross_j/cross_k named 1211.
// Retail's spread fallbacks are selects that re-read the field (`x != 0 ? x : y`, 0x104dd6-0x104e0a): that form 1121
// (other code, register-masked 275); control bit 6 through the 0x16e flag view (retail's shr at 0x104e66) 1120; both
// 1125 (5217 bytes); both on the in-place rotation 1194 (5162 bytes); with the axis read by marker index 1190 (5166
// bytes, register-masked 210/229). The in-place forms are 46-66 bytes short of retail, so the length gap is elsewhere
// (retail duplicates the 0x1fddd0 argument pushes in both arms of the average/origin select at 0x1048c3).
// Muzzle trace with origin as input and output 1181. Muzzle trace with center as input and output 1136.
// Marker input with the origin as trace output 1185. Clipped position transferred by point setter 1140.
// Clipping position read directly by marker index 1121. Clipped output declared after filling the center
// 1121. Creation position and forward through component setters 1122. Motion vector scoped to the admitted
// unit phase 1121. NOT kept: The three shared clipping outputs recover the 0x1e98 frame and move the first
// difference to +0x75, but they shorten the body and regress. Retail passes a separate clipped point. The
// copy and motion-scope forms tie or regress.
// M3 lane 8 r200 (fast; raw score / order-insensitive masked difference, control 1121/111). Forms that follow retail's
// code, each on top of the one before: the marker name and the marker object looked up into locals before the marker
// call (retail calls 0x101b10, then 0x101ec0, then pushes), markers read by index with no marker pointer (retail keeps
// index * 0x70), `if (player_index != NONE) player_controlled = true;`, the primary index preset NONE and then set, the
// trace's ignore index named before the call 1115/96; the rotation helper in place with the three cross terms named
// (retail computes the i row's cross term at its use and the j and k cross terms before the first store), a short
// projectile code, the unit flag as bit 18 of the dword at 0x108 1187/72 (frame 0x1e98, first difference at +0x53);
// projectile index and count as if/else arms that each read +0x6a, the owner filled in if/else arms, the spread
// fallbacks as `field == 0.0f ? fallback : field`, bit 6 of 0x16e shifted 1176/67; the actor call written in both arms
// of the bit 8 test (retail pushes the three out pointers in each arm), the target type as a long (retail movzx), the
// shot counter post-incremented inside its comparison (retail loads the limit before the store), projectile flag bit 1
// cleared through a pointer to the flags field, the unit flag from the word at 0x10a (retail shifts a byte by 2) 1122/46
// (5197 bytes; the frame is 0x1e9c from this step on); the parent walk tested through the unit pointer with the index
// read through a pointer to the parent field advanced each pass 1037/41 at 5212 bytes (retail's `add eax, 0x24c`, reload),
// against the value walk 1122, a guarded do-while 1122 and a field pointer with a guarded do-while 1091; the spread
// angle through the existing 0x259d0 range function and the turn as the same function over [0, 2 pi] (retail multiplies
// by 1/65535 and then by 2 pi), the axis copied before the angles, the dot terms written j, k, i (retail sums i, k, j)
// 1039/38, the random block then retail's instruction for instruction. The marker select and the actor's aim result as
// one flag tested after the unit block 1219/90 (the actor block stays in line as in retail, but the flag takes a stack
// byte and the frame is 0x1e94); as two preset flags 1172/71 (retail's sete/test for the select, the actor block out of
// line again); nested ifs in place of both continues: the same code.
// What still differs on the 1037 form (frame 0x1e9c): (1) this build keeps a float zero in xmm7 across the marker loop and
// direction.j in memory, where retail keeps direction i/k/j in xmm5/xmm3/xmm2 from the inherited-speed dot product to
// the end of the rotation and has a zero register only inside the projectile loop (set after the 0xb7930 call; the
// loop-top resets use xmm0); that also decides whether the actor block is laid out in line. Against it: chained reset
// `a = b = c = 0.0f` 1095; double literals in the loop's four zero comparisons 1115 (the outer zero register goes and
// the actor block comes back in line, but the loop then has no zero register); integer stores for every zero outside
// the loop 1132 (a diagnostic); a clobbering call beside 0xb7b40 and beside 0xd6c80, 0xb7b40's real body in place of
// its stand-in, and the weapons file compiled ahead of 0xb7930's file all change nothing; 0xb7930 declared inline in
// its own file gives retail's zero placement (1146, ordered masked difference 458 -> 227) but costs 0x293130 and is not
// retail's form, since retail's 0x293130 keeps a zero in xmm2 across that call. (2) The mark code: retail merges the
// tag's six bits into an uninitialised byte with xor/and/xor and clears bits 6 and 7 with a 32-bit and before the
// push; a bit-field aggregate filled in full folds to `and 0x3f` plus a store and reload (as the byte does now), and
// only the six-bit field written with `& ~0xc0` at the call gives retail's instructions in a compile-only test, which
// needs 0x15cca0's code parameter typed that way. (3) The clipped point sits above the creation block in retail
// (0x1c8) and below it here (0x104): the large locals sort by reference count over size; three references (the
// address and two fields) put it in retail's place, the address alone puts it above the damage block, and the natural
// four leave it below the creation block, so retail's creation block carries more references than ours. (4) The marker
// count in ebp (ours ebx), the average loop's pointer anchored at z (ours y), and `average * reciprocal` computed in
// place (ours copies the reciprocal; the operand order makes no difference).
// Not kept: the forms that are acceptable without a match taken alone (in-place rotation, existing random functions,
// if/else arms, field re-reads, the actor call in both arms, markers by index, long target type, short code) measure
// 1191 (5156 bytes, frame 0x1e9c), a rise, and the rest are match-only forms; the body is main's.
// Shared rotation for the axis only 1140, direction only 1143. In-place rotation with all direction
// components captured or just the first two 1205/1205, with both vectors captured 1229. Projection
// before trig 1121, with in-place direction snapshots 1204. Separate range and turn scopes 1121.
// The in-place snapshots recover the 0x1e98 frame and move the first difference to +0x79,
// but finish 93-97 bytes short. The original separate clipping workspace remains.
// Ordinary-case exclusion 1138, synchronized-only first 1143, exhaustive ordinary-first conditional
// 1140, default network case first 1153; independently computed synchronization 1143 and independent
// synchronization/network results 1157. Switch with case 2 first or default first 1121 each.
// NOT kept: the conditionals lengthen the body, and neither switch order changes the 0x1ea4 frame.
// Typed barrel tag, named projectile field, native barrel flags and aggregate placement owner 1121
// each. Owner presence branch 1122 at 5199 bytes, admitted motion 1121, tracer from the two tests
// 1119 at 5212 bytes, complete damage initializer 1121. NOT kept: tracer gains two and retains the
// 0x1ea4 frame. The owner branch shortens the body and regresses.
// Rotation through complete setter 1248, aggregate result 1121; shared dot
// with setter 1216, staged cross scalars with setter 1244. Shared cross,
// alias-safe cross, and shared cross with direct component stores 1186 each;
// shared dot/cross with setter 1165. NOT kept: the setter alone drops the frame
// to 0x1e94 and shortens the body by 107 bytes. The shared cross forms use
// 0x1eac. Separate clipping and the native frame gap remain.
// Shared marker position 1154, marker origin/direction setters 1122/1149, i-k-j inherited/perpendicular
// dot products 1144/1121, actor speed scale-add 1121, synchronized point setter 1136, inherited velocity setter 1121.
// NOT kept: the marker direction setter grows the frame to 0x1eac and the remaining forms keep 0x1ea4.
// Round 452: Creation up through a setter or an aggregate in each case 1136/1299.
// Join component outcomes before a setter, field stores, or an aggregate 1143/1143/1171.
// Repeated-direction setter on capture, restore, or both 1142/1139/1137.
// The grouped result assignments expand the 0x1ea4 frame, and neither separate
// component publication nor repeat transfer recovers retail's 0x1e98.
// M3 lane 5 r220 (fast, control 1121): retail aligns the average, marker and projectile loop heads (jmp over a pad
// where 6 to 10 bytes are needed) and not the parent walk (12 needed); ours pads only the parent walk (9 needed), so
// the pads follow the code length ahead of each loop, not a source form. The up vector's `else if (ay <= az)` with its
// arms in retail's order (the az >= ay arm falls through at 0x104f79) 1122; the mode helper's test on a long local
// 1121 (same code: the compare is still narrowed to `cmp al, 4`); the helper given the caller's long mode as a
// parameter 1135 (retail's `movsx eax` / `cmp eax, 4` section then exact; a parameter picked by score); the rotation
// dot summed i, k, j 1121 (same code); the three loop-top floats reset by one chained assignment 1154 (5197 B); the
// inherited-speed dot written j, k, i (retail computes i, k, j from direction registers) 1145 (5239 B).
// Rotation through the shared setter 1248, aggregate rotation result 1121, rotation returned by value from
// pointers 1121, fixed axis by value 1150, staged and direct shared cross 1186 each, shared i-k-j projection
// 1131, changing vector passed and returned by value 1185. NOT kept: no gain. The setter reduces the frame to
// 0x1e94 but shortens the body to 5105 bytes.
// Inherited velocity aggregate 1168, named perpendicular components and staged correction 1121 each,
// shared vector addition 1132, named actor correction, staged actor result and both staged results 1121 each,
// named cone minimum terms 1154. NOT kept: ties and regressions. The 0x1ea4 frame still exceeds 0x1e98.
// Typed damage event with member stores or value initialization 1145/1145. Typed owner aggregate 1122.
// Origin/axis/both setters 1128/1168/1140. Chained origin stores 1145. Owner aggregate with chained origins
// 1158. NOT kept: none improve the opening frame or score.
// Marker-average scalar sums, indexed with direct seeds or initial point copy and component/point stores
// 1194/1139/1135/1142. The same four forms with a marker cursor 1171/1141/1130/1204. NOT kept: the 0x1ea4 frame
// remains and the scores rise.
// Fixed axis components with complete result or direct output 1154/1190; fixed axis
// with projected products and direct output 1228. Projected products before direct
// output or complete result 1215/1138. Named cosine complement with direct output
// 1215. Shared dot and projected products before complete result or direct output
// 1138/1215. NOT kept: the 0x1e9c frame forms shorten the body to 5125–5141 bytes
// and raise the score. The separate clipping point and opening rotation remain.
// Rotation result by value, explicit destination, returned destination, or staged component stores:
// saved axis 1121/1121/1121/1239, direct marker axis 1141/1141/1141/1273.
// NOT kept: the saved-axis result forms tie. The separate clipped point and retail frame remain.
// The rotation still needs the retail scalar homes at the 0x1e98 frame.
// Dot before cosine, cross before cosine, dot then cross, or cross then dot:
// vector result 1121 each, staged scalar result stores 1239 each.
// NOT kept: the vector forms tie and the scalar forms reserve 0x1e94 and shorten the body to 5115 bytes.
// Caller-owned rotation output, component stores or setter: one result for both saved inputs 1132/1132,
// separate results 1214/1210, direct marker input with separate results 1273/1273, or direct marker input
// with a shared result 1142/1142. NOT kept: one result for the saved inputs recovers 0x1e98 and first +0x75
// at 5195 bytes, but raises the score. The separate trace point and original rotations remain.
// M3 lane 15 r135 (the coordinator's rotation-family screen, h2m fast): both weapon_emission_rotate calls through include/axis_rotation.h's helper 1190 (5150 B). Restored.
// M3 lane 3 r301 (fast, control 1121; lane 8's saved lead re-measured 1039): each marker's position read through a
// pointer inside the averaging loop (three uses) 1121: the loop is then retail's instruction for instruction, the
// pointer anchored at z (1040 on the lead); a lead, no gain here. The scaling after it as `reciprocal * average.x`,
// `average.x *= 1.0f / (real)marker_count`, `average.x /= count`, through a pointer to the average or with (real)
// casts on the products: the same code each in a compile-only screen (retail multiplies the sums in place). The game
// mode through a long-returning inline accessor used by the function and the mode-4 helper 1121 (same code).
// Diagnostics on the lead: compiled without link-time code generation it shows retail's seven zero sites exactly
// (xmm0 at the marker loop top, xmm1 at the speed clamp, a memory compare for the aim test, xmm7 after the 0xb7930
// call, after the cone call and in the unit-velocity block, a memory compare after the creation call); an
// unsummarised call right after the 0xb7930 call gives the same seven sites in the linked image and loads all three
// direction components into registers ahead of the speed dot product, 1096 (5216 bytes); the three loop-top resets as
// integer stores 962 (5199 bytes, frame 0x1ea0; a cast that only steers). So the open cause is one fact: retail sets
// the zero again after the 0xb7930 call in the projectile loop (0x104d91) where this build keeps xmm7 across that
// call. The callee writes only xmm0 and retail's 0x293130 keeps xmm2 across it, and 307 of the 311 retail call sites
// that keep an xmm register across a call fit exact kill sets of the callee, so retail does know the callee's set
// and still does not carry the zero into the loop.
// M3 lane 2 r147 (H2M_FAST, control 1121; al = aligned rows exact/register-masked/register-and-stack-masked, 771/553/287):
// the projectile tag and count assigned in both arms of the barrel-0 override (retail reads +0x6a in each arm and
// multiplies with a 16-bit imul, 0x104c2a) 1116 (5214 B; that arm is then retail's instruction for instruction); with the
// delayed-shot test as `delayed > 0` (retail jbe) 1116; with the rejected target reset as two statements, object first
// (retail's store order) 1116; with the target type as a long 1155 (5197 B); the third form with the projectile owner
// filled in if/else arms (retail 0x104cd5..0x104d15) 1131 (5195 B, al 683/533/316), with the actor call in both arms of
// the bit-8 test 1128 (5215 B, al 718/560/266); the third form with only the actor call in both arms 1159 (5245 B). The
// 1116 forms gain 5, under the bar. Lead: retail builds the mark code at 0x104437 as a six-bit field inserted into an
// uninitialised stack byte with bits 6-7 cleared, a one-byte bit-field record passed by value to 0x15cca0, which hands it
// to 0x196ef0; typing that parameter reaches 0x197160 and its caller in another lane's file. Body unchanged.
// Shared spread weight, named blended endpoints or separate endpoint products 1121 each.
// Captured default endpoints 1134; early spread position 1140; cone products 1154; shot-wide default weight 1158; selected shot scale 1154.
// NOT kept: the local blend ties; the shot-wide form grows the frame. The 0x1ea4 probe remains.
// Whole rotation result with direction, axis or cross component locals 1154/1154/1121.
// Direction/axis, direction/cross, axis/cross or all three 1121/1154/1154/1121.
// Both inputs and in-place projection 1154. NOT kept: ties or shorter bodies with higher scores.
// The separate clipping output and 0x1ea4 frame remain in the opening body.
// The 0x1ea4 frame and holder-walk register assignments still differ. NOT kept: native player fields
// tie, final actor and player reads expand the frame, and the other holder forms shorten the body and
// raise the score. first parent retained across the walk 1154; aim permission from both final tests
// 1153; aim permission seeded by the original parent 1152; native player fields in the holder walk 1121;
// actor observation from the resolved holder 1147; player observation from the resolved holder 1123; aim
// address from the resolved holder 1169; three values from the resolved holder 1152; shared typed holder
// pool during traversal 1143.
// Staged cosine contributions, additive subtotals and sine-weighted cross terms before rotation publication:
// complete vectors 1177/1154/1154, direct component stores 1245/1216/1239. Result-vector updates in two
// or three phases 1250/1257. NOT kept: all raise the score and move away from retail length. The
// 0x1ea4 frame and separate clipping output remain.
// The 0x1ea4 probe and separate point homes remain.
// Separate world point using the getter result 1120; synchronization output in place 1141 or 1140 with getter result.
// Muzzle center or clipped point reused for the world point 1136/1136, both with getter result 1134/1134.
// World point transformed in place and copied 1155.
// NOT kept: the first form gains one. Sharing a point reaches frame 0x1e98 but shortens the body; retail keeps distinct clipping and synchronization points.
// Shared setters for clip-to-origin, marker-to-origin, request position and request direction
// 1140/1125/1139/1157. Both origins 1136, both request fields 1122,
// clip and request position 1128, all four 1151.
// NOT kept: the request pair retains retail length but the 0x1ea4 probe and distinct
// point homes persist. The other transfers also raise the score.
// The 0x1ea4 probe and the clipping and request homes still differ. Standard clip copy 1121,
// named owner and wielder homes 1121, named speed and spread homes 1121, named first projectile
// direction 1121, shared special-marker draw 1121, separate target outputs 1139 (0x1eac frame),
// standard request copies 1121, interleaved request fields 1125 at 5215 B, standard motion copy
// 1121, standard synchronization point clear 1130.
// M3 lane 13 r161 (fast, control 1121): the inherited speed through the existing dot3f 1138 (5196 B); the unit-velocity
// projection through dot3f 1121 (same code); both 1138; the three loop-top resets as one chained `= 0.0f` 1154
// (5197 B); the inherited-speed clamp compared with a double zero 1168 (5165 B). A forced-ranking search over the
// zero's web (ours one xmm7 web across both loops, ranked 202/272) found no single ranking or cut that moves the
// count: the frame (0x1ea4 against 0x1e98) still decides every stack offset.
// M3 lane 12 r203 (H2M_FAST with 0x1055b0 MATCH, control 1121; aligned 1177, 740 with stack offsets masked, 508 with
// registers masked too): the rotation helper's dot through the existing dot3f 1121 (same code); the rotation in place
// as matched 0x1055b0 spells it (dot3f, three named cross terms) 1190 (5150 B; aligned 940/633/386); in place with the
// i row's cross term at its use and cross_j, cross_k named 1211 (5146 B; aligned 900/633/398); with cross_k named
// ahead of cross_j 1219 (5131 B); the 1211 form with the actor call written in both arms of the bit-8 test (retail
// pushes the three out pointers in each arm and merges the call) 1190 (5144 B; aligned 980/651/403).
// M3 lane 6 r261 (fast screen, control 1121): the frame packer places slots from the bottom by reference density
// (references x 1000 / size); ours puts the clipped point (4 references, 333) below the creation block (60, 306) where
// retail has it above, and keeps two 12-byte rotation results where retail spills three single floats, which leaves
// ours 11 bytes larger below the creation block. Forms: the marker name and object looked up into named locals before
// the marker call, as matched 0x101b80 and 0x102fb0 do (retail's call order; match-only) 1142 (5213 B, one row out of
// step behind the mode read); with the mode-4 helper given the caller's mode 1117 (5213 B); with the rotation in place
// (three cross terms named) 1172 (5150 B); the in-place rotation alone with the dot summed i, k, j 1211 (5146 B); that
// with the axis copied ahead of the angles 1209 (5146 B). Body unchanged.
// M3 lane 6 r262 (fast screen with 0x1055b0, 0x101fb0 and 0x103e60 MATCH; control 1121): the special marker's upper bound
// read at its one use with no local 1121 (same code); the turn drawn inside the first rotation call with no local (the
// same draw order) 1121 (same code); the clipped point copied into the origin member by member 1140 (5213 B); both
// bounds read at each use with no locals 1154 (5197 B); the inherited-speed clamp as a conditional expression 1121
// (same code). Frame reading: retail packs the synchronized point directly below the creation block and the clipped
// point directly above it, so its clipped point carries 3 weighted references (density between the damage block's 220
// and the creation block's 306) where ours carries 4 (333). All restored.
// M3 lane 11 r188 (fast screen with 0x1055b0, 0x101fb0, 0x103e60, 0xb7930 and 0x293130, all MATCH unless said; control
// 1121, aligned 770, 508 with registers, stack offsets and jump targets masked; body unchanged). Lane 8 r200's saved
// lead rebuilt on today's file 1039 (5212 B, frame 0x1e9c, masked 463). The zero register is the same case as
// 0x263810's seat maxima in src/unknown_265cb0.cpp: retail does not carry a float register across one call (here
// 0xb7930, there 0xc8f60) although another retail caller of that function does (0x293130, 0x274470). Measured on the
// lead: `inline` on 0xb7930's one definition 1147 (5168 B) with the masked count down from 463 to 215, the zero then
// set after the 0xb7930 call as retail has it, but 0x293130 drops to 161; the same on main's body 1157 (5176 B,
// masked 436, 0x293130 161). Inert on the lead (1039, the same code): 0xb7930 through a file-local `__forceinline`
// forwarding wrapper; an `inline` declaration of 0xb7930 in this file only. Retail holds byte-identical functions
// at different addresses (0x202370 and 0x2024c0, 169 bytes each, and nine other groups), so its link did not fold
// identical functions and the call is not to a folded twin.
// BLOCKED-BY 0xb7930: this call needs the callee's register use unknown here while 0x293130 keeps it known.
// M3 lane 12 r210 (H2M_FAST with 0x1055b0 and 0x138880, MATCH each run; control 1121 at 5212 B, aligned exact/stack/
// register-masked 771/501/305): the mode-4 test now calls the existing 0x138880, which this file had copied as a static
// inline helper; the link expands it here as retail does (same code, 1121; the existing 0x138860, "mode is not 4", in
// its place 1121, same code). Retail's expansion compares the caller's sign-extended mode (`cmp eax, 4`) where ours
// shares a byte load and compares `al`. The mode test on the caller's local (`mode != 4`) 1146 (the read becomes
// retail's `movsx eax, byte` / `cmp eax, 4`, but the result retail materialises with `sete` goes); the marker name and
// object looked up into named locals first (retail's call order, re-measured) 1142 (5213 B), with the local mode test
// 1152, with the 0x138880 call 1142. A scan of both listings finds retail keeping no XMM register across any call in this
// function, while ours carries the zero in XMM7 across 0x101fb0 and 0xb7930 into the projectile loop. Body otherwise
// unchanged.
// M3 lane 2 r176 (H2M_FAST, control 1121): the projectile owner filled in if/else arms with NONE in every field of the
// else arm (retail stores the index in each arm inside the loop where ours hoists it) 1122 (5199 B); the game mode as a
// char local 1126 (every mode compare narrows to a byte, retail's are 32-bit); the rotation helper in place with the j and
// k cross terms named ahead of the first store and the dot summed i, k, j 1207 (5150 B, frame 0x1ea0); that with the
// owner arms, the projectile index and count in if/else arms and the actor call written in both arms of the bit-8 test
// 1181 (5155 B); the index/count arms with the actor call in both arms 1159 (5245 B); the actor call in both arms alone
// 1152 (5246 B: the call is shared as in retail, but the actor block stays after the projectile-loop head). Reading:
// call-anchored offsets on the in-place form put ours 26 bytes longer from the actor call to the projectile owner lookup
// and retail longer after it (+25 to the creation call, then +14, +9, +9), so main's 5212 bytes come from a rotation
// about 116 bytes larger than retail's; the rows drift +6..+12 behind retail after row 186, and 1014 of 1198 rows differ
// even with stack offsets and registers masked. Body unchanged.
// M3 lane 5 r272 (fast screen with 0x1055b0, 0x101fb0, 0x103e60, 0xb7930 and 0x293130, all MATCH; control 1121 at 5212 B,
// aligned 771 / 501 / 306 exact, offset-masked, fully masked). Packer reading: the 12-byte excess is the two rotation
// results, which take two 12-byte cells (each refuses the other's cell as interfering, though their references do not
// overlap) where retail keeps three single floats. Forms: the marker read by index at its three uses with no marker
// pointer 1123 (masked 302); the rotation result copied back member by member 1229 (5123 B); the axis copy declared
// ahead of the two bounds 1121 (masked 302); both index reads and member copies 1195 (5138 B); each rotation call in a
// block of its own 1121 (same code, the two cells stay apart). The shared in-place rotation re-measured 1190 (5150 B,
// frame 0x1ea0, aligned 715 / 468 / 265): its 62 missing bytes are spread over about twenty places (argument pushes in
// each arm of the aim call, index-addressed marker reads, the random draws), not one block. Body unchanged.
// M3 lane 11 r195 (fast screen with 0x1055b0, 0x101fb0, 0x103e60, 0xb7930, 0x293130 and 0x1fddd0, all MATCH; control
// 1121). Kept, same code: the two angle draws through the existing function_x82e52f (the file's private copy of its
// body removed), the special-marker draw through the existing _random, and 0x1fddd0's speed output typed as the real
// it is (no `(long *)` cast at the call) 1121 each and together. On that: the rotation helper plain `inline` 1121 and its
// result declared ahead of the angles 1121 (same code each). Retail's call to 0xb7930 passes the record in ESI (a
// custom convention, so 0xb7930 was compiled ahead of this function), yet no XMM value is kept across it here.
// M3 lane 11 r198 (H2M_FAST with 0x1055b0, 0x101fb0, 0x103e60, 0xb7930 and 0x1fddd0, all MATCH; control 1121, 493 rows
// differing with registers and stack offsets masked): the game mode read at both compares with no local 1157 (5197 B,
// masked 478: the byte load and its sign extension become one load, but the loop pads move); the target pair cleared by
// two member stores 1121 (same code); the two marker-count fallbacks as one `||` test 1182 (5184 B); the damage gate
// through the existing 0x138880 1121 (same code); the delayed shots as `projectile_count *= delayed + 1` 1121 (same
// code). Reading: both builds set the zero again after the cone call (0x146320 really writes XMM7); only retail also
// sets it again after the 0xb7930 call, which writes XMM0 alone, so the open point is still that one call. Body unchanged.
// M3 lane 8 r269 (H2M_FAST with 0x1055b0, 0xb7930 and 0x293130, all MATCH; control 1121, 1197 rows against retail's
// 1198, 995 differing aligned and 549 with registers and offsets masked): the barrel-counter bool assigned from the
// compare in the else arm with no false preset 1119, but 1194 rows with 1004 / 554 differing (it becomes `setge` and a
// test where retail keeps `jl` and the store of 1 at 0x104db3, and the block after the projectile loop moves), not kept;
// the actor-speed tests against `0.0f` 1121; the repeated direction declared inside the projectile branch 1121; the
// spread fallback bounds as two `?:` that read the field again 1121; the desired-speed difference named once 1121.
// Retail reads the counter limit into CX before the counter (0x104d9d) and stores the incremented counter between the
// compare and the branch; it also sets the XMM7 zero right at the barrel's +0x10 test (0x104d91), after the 0xb7930
// call. Body unchanged.
// M3 lane 6 r282 (fast screens with 0x15cca0, 0x1055b0, 0xb7930 and 0x293130; control 1121; body unchanged). The mark
// code as a one-byte bit-field record (a six-bit code and a two-bit rest) passed by value to 0x15cca0, which only read
// its byte back (0x15cca0 then differs, 37; a real change needs the record through 0x15cca0, 0x196ef0, which switches on
// `code & 0x3f`, and the mark's code field): both fields written 1121, the rest as two one-bit flags 1121, the rest
// cleared first 1121, a braced initializer 1121 (each folds to `and 0x3f` with a store and reload, as now); only the
// six-bit field written 1154 (5188 B: retail's xor/and/xor insert, but into a register and then through memory, where
// retail inserts into the stack byte's value and clears bits 6-7 with a 32-bit and before the push). Retail's own
// 0x138880 compares the mode as a byte; only its expansion here compares the widened mode.
// M3 lane 8 r273 (fast screen with 0x1055b0, 0xb7930, 0x293130 and 0x11d000, all MATCH; control 1121; aligned exact /
// stack-masked / register-masked rows 771 / 501 / 293). Kept, 1120 in the plain check: the up vector through the
// existing 0x11d000 in place of its body written out here (retail's code there is that function's expansion instruction
// for instruction: three fabs cells, `0 - x` in each arm, the z >= y arm second), 1136 alone; with the projectile's bit-1
// clear through the existing bit_vector_set (retail forms the flags' address and reads, masks and writes through it)
// 1120 (759 / 482 / 284; the clear alone on the old body 1120). Reading: our code is 5201 bytes plus 11 bytes of padding
// against retail's 5212 bytes of code, and retail pads three loop heads (average, marker and projectile loops) where ours
// pads only the parent walk. The actor block (the 0x1fddd0 call) sits about 900 bytes later than retail's, inside the
// projectile loop; diagnostics, not source: without its `continue` it sits where retail has it (1198), and so it does
// with the three loop-top float resets as integer stores (1135), so the float zero's one register piece across both
// loops decides that layout. Forms on the kept body: each marker position read through a `point3f const *` in the
// average loop 1120 (retail's loop instruction for instruction; a pointer local, match-only); the unit flag through the
// existing 0x10a bit view, `TEST_FIELD_BIT(...->bit2)`, 1121 (retail's byte load, `shr dl, 2` and `test dl, 1` exactly),
// with the position pointer too 1121; the parent walk through a `long const *` to the parent field 1160 (5190 B: the
// pointer folds back, retail's `add eax, 0x24c` does not appear); the game mode read at both compares with no local 1125.
// M3 lane 6 r285 (H2M_FAST with 0x1055b0, MATCH each run; control 1120 at 5212 B, 1193 rows against retail's 1198,
// aligned exact / stack-masked / register-masked 1151 / 705 / 488; body unchanged). Forms: the inherited-speed dot
// product written i, k, j (the order retail sums every dot here) 1120 (other code, masked 509); k, j, i 1137
// (5229 B); j, k, i 1153 (5245 B); through the existing dot3f 1149 (5184 B); with the motion member on the left of
// each product 1121. The float zero's sites did not move in any of the five. Lane 8's lead rebuilt on today's file
// 1039 (5212 B, 859 / 631 / 463), the zero still one XMM7 piece over both loops.
// Readings, which correct two earlier lines. (1) Retail does keep XMM registers across calls in this function: the
// zero in XMM7 across the 0x1055b0 call (set at 0x104eb1, call at 0x105066, `je 0x105171` at 0x1050c2, compared at
// 0x105177; 0x105130 only sets it again after XMM7 served as a temporary at 0x105113), and direction i, k, j in
// XMM5, XMM3, XMM2 across the 0x106400 and 0x106320 calls (the 0x104831 path joins at 0x10494d, past the reloads at
// 0x10493b). So "no XMM value is kept across a call here" does not hold; only the piece's start is open. (2) The
// allocator's cost for the zero is 2 x block weight x (references - places where it is set again): 3 loop-top
// resets at weight 2 and 11 loop references at weight 4 against 8 weight-2 and 8 weight-4 places, 100 - 96 = 4, so
// the one piece over both loops is taken by a margin of one reference. With one of the three resets as an integer
// store (a diagnostic) the cost is 0 and no zero register is used anywhere, the loop included (1142, 5188 B, masked
// 416): a failed piece is not split, so the margin is not the cause. (3) Retail's first XMM7 zero sits at its
// first use (0x104d91, in the block after the `or` at 0x104d84), not right after a call, while every later one
// follows a call or a temporary at once; that is how a piece that begins there looks, and a call that clobbers
// every XMM register put (a diagnostic) either right after the second 0x101fb0 call, ahead of the loop (1150,
// 5179 B, 913 / 691 / 442), or right after the 0xb7930 call (1136, 5197 B, 898 / 667 / 419) gives exactly retail's
// sites: XMM0 at the marker loop top, XMM1 at the speed clamp, memory compares for the aim test and after the
// creation call, XMM7 at the first loop use, after the cone call and in the unit-velocity block. With it all three
// direction components count 9 references and take registers (XMM2, XMM3, XMM4) and the actor block is in line; on
// main's body they count 9, 7 and 6, and the third, at 6, has cost 0 and stays in memory. So the preheader's
// 0x101fb0 call is as good a candidate for the unknown call as 0xb7930, and it has no retail caller that keeps an
// XMM register across it (four call sites, none on the straight path after the call), where 0xb7930 has 0x293130
// (zero set at 0x29319c, call at 0x293344, compared at 0x293365). 0x101fb0 writes no XMM register and calls only
// the leaf 0xbadc0, as 0xb7930 does.
// BLOCKED-BY 0x101fb0 or 0xb7930: one of the two calls between the rotation and 0x104d91 must clobber every XMM
// register here; no source form of this function reaches that.
// M3 lane 11 r208 (fast screen with 0x1055b0, 0x101fb0, 0x103e60, 0xb7930, 0x293130, 0x1fddd0, 0x11d000 and 0x138880, all
// MATCH; control 1120 at 5212 B, aligned exact / register-and-stack-masked 1151 / 495; body unchanged). Two readings.
// (1) The unknown call: `inline` on 0x101fb0's one definition (a diagnostic; that function is a contributor's, so it
// could only be held) 1155 (5168 B, aligned 921 / 452), 0xfdfb0 and 0x103e60 still MATCH (its third caller 0x102fb0
// reads 539 in this reduced image and 523 with it): the zero is then set where retail sets it, so 0x101fb0 seen
// without its register summary is enough and 0xb7930 need not change.
// (2) Retail sums every dot here i, k, j and holds the direction's components in registers because of the order the
// members are first named: a sum's terms are sorted by rank, a member's rank is the ordinal of its first reference, and
// this function's own statements are numbered ahead of anything an expanded helper names. Retail's order needs j
// numbered first, then k, then i, with the motion member ahead of the direction member in each product. The
// inherited-speed dot written `motion.j * direction.j + motion.k * direction.k + motion.i * direction.i` gives
// retail's block instruction for instruction (direction i, k, j loaded into registers and copied, the motion members
// as memory operands, the direction at retail's +0x28) 1151 (5245 B, frame 0x1ea8, aligned 1163 / 513: the rest of the
// body shifts); direction first in the same j, k, i order 1153 (5245 B); motion first written i, j, k 1121 (k, j, i with
// the direction in registers); through the existing dot3f, (direction, motion) 1149 (5184 B) and (motion, direction)
// 1151 (5182 B): k, j, i, the helper's members are numbered late; through the vector type's array member, direction
// first 1136 (5228 B), motion first 1134 (5226 B): k, j, i. The unit-velocity dot through dot3f in either argument order
// 1120 (same code). Retail's unit-velocity block shows the same numbering (forward i above the unit velocity's i, the
// unit velocity's j and k above forward's; forward j and k loaded before i and held, i read from memory at each use),
// which no statement order of the three velocity rows gives, so the i member's late number has a cause not found yet.
// Term orders are match-only forms: leads for a round that can match the whole body.
// M3 lane GD r4 (fast with 0x1055b0, 0x101fb0, 0x103e60, 0xb7930, 0x293130, 0x1fddd0, 0x11d000, 0x138880, 0xfd980,
// 0x146320, 0x1ecf50, all MATCH; control 1120 at 5212 B, fr=0x1ea4, aligned 1128 / masked 474; 40 trials): best bundle
// rotate_vector_146320 + function_259d0 + dot3f(&motion, &direction) + has_motion vector3f_scale/vector3f_add +
// actor_speed vector3f_scale/vector3f_add (no one-use desired) + no marker ptr + short projectile_code + barrel++ >= def
// + TEST_FIELD_BIT (flag10a_2, flag6) + actor/barrel0/owner arms + spread fallbacks -> 1110 (5212 B, fr=0x1e98, +0x75,
// sy=0xf8, cr=0x104, al=758/mk=155; same 1110 with rotate_direction or uv dot without actor delta; without duplicated
// actor call 1135 at 5185 B, +0x79, al=729/mk=149). Other trials: vector3f_scale/add average 1161 (5191 B); velocity
// vector3f_scale + has_motion + vector3f_add_scaled 1119 (mk=384, 0x1fddd0 in line), with staged actor delta 1120
// (mk=396); has_motion vector3f_scale/add alone 1130 (5223 B, mk=373, 0x1fddd0 in line and clipped above creation);
// rotate_direction alone 1197 (5143 B, fr=0x1ea0, mk=349, exact 7 xmm7 zero sites); rotate_vector_146320 alone 1196
// (mk=371); rotate_direction + function_259d0 1213 (mk=299, exact 222 rotation rows); tracer limit <= barrel++ alone 1121;
// short projectile_code alone 1137 (5197 B); clean non-rot bundle 1121; full rot_dir + scale_avg + staged_vel 1203
// (mk=266); same keeping weapon_emission_rotate 1154 (mk=318); rotate_direction + has_motion 1184, + 259d0 1164, no
// marker ptr 1185, + has_motion 1139 (cr=0x10c); clean full nomot 1169 (mk=243), + has_motion 1124 (5212 B, cr=0x10c),
// dword code 1181/1125, 146320 1124, swapdot 1161 (5165 B, fr=0x1e98, +0x75, sy=0xf8, al=823/mk=155), + no mode local
// 1146; kept form with orig has_motion 1139/1116 (fr=0x1ea0, x7=7), with desired kept 1153 (5166 B, cr=0x110, mk=146),
// with vector3f_scale inherited_speed 1142 (5176 B, cr=0x110).
// Held by machine 3 (not on main): the 1110 bundle also splits the chained target store, re-indexes markers[] and
// re-reads the spread fields, types the header byte as long, writes delayed > 0 and duplicates the 0x1fddd0 call;
// those count only with a byte match. The helpers alone score worse (rotate_vector_146320 alone 1196).
// M3 lane GB r69 (36 fast trials with 0x1055b0, 0x101fb0, 0x103e60, 0xb7930, 0x293130, 0x1fddd0, 0x11d000, 0x138880,
// 0xfd980, 0x146320 and 0x1ecf50, all MATCH; plain-confirmed 1105 at 5194/5212 B, 89/89 matched peers and flippers
// MATCH). Kept 1120 -> 1105 (aligned 1151 -> 827, reg-masked 794 -> 723): short projectile_code, three-use pos pointer
// in the average loop, TEST_FIELD_BIT on flag10a_2 and flag16e_6, byte-width barrel flag0 test, if-form primary_index,
// player_controlled, barrel0, owner (single WEAPON_GET), type == 0 / else if (type != 1), mode != 4 damage wrapper, and
// post-increment barrel shot counter. Also tried (restored): with delayed > 0, ternary spread fallbacks and markers[]
// re-indexing 1051 (5232 B, match-only forms); without re-indexing 1092 (5212 B); without arms 1113/1127 (5212 B);
// existing axis_rotation.h + function_259d0 + dot3f + has_motion/actor_speed vector3f_scale/vector3f_add (breaks the
// outer-loop xmm7 zero web without touching 0x101fb0 or 0xb7930) recovers retail's 0x1e98 frame and all large stack
// struct offsets at 1179/1170/1174 (5146-5153 B, first +0x53/+0x79, aligned 526-620, reg+stack-masked 152-193 vs 488),
// and with player_controlled as if (frame 0x1e9c) 1156-1178 (reg+stack-masked 136-153, diagnostic probe with split
// 0x1fddd0 1147, reg+stack-masked 113); vector3f_scale on inherited_speed 1197; in-place parent walk 1120/1163;
// pointer parent walk 1174; dot3f alone on kept 1139 (frame 0x1ea8); switch(header[3]) 1173-1178.
// M3 lane 8 r279 (fast screen; control 1105 at 5194 B, aligned 827, stack-masked 562, register-masked 486).
// Diagnostic (0x101fb0 is not this lane's): `inline` on 0x101fb0's definition 1201 (5152 B, aligned 909,
// register-masked 376: the zero sites are then retail's, the rest moves). LEAD (a score rise, not kept): 0xa7d50's
// node parameter typed `long` at its definition and this file's declaration (retail sign-extends the synchronized
// node from its word home at the call, `movsx edx, word ptr [esp + 0x8c]`): 0xa7d50 stays MATCH and the tail is
// retail's instruction for instruction, but 1124 (5195 B, aligned 835): the average loop changes with it (a pad
// ahead of it, the z accumulate folds its load). With that, the marker name and marker object in named locals ahead
// of the marker call 1164; those two locals alone 1165; the mode range as `mode == 4 || mode == 5` 1105 (other code,
// aligned 829). Allocator reading: the three direction components are float candidates over the dot product to the
// rotation with 9, 7 and 6 references and cost 4 x references - 24, so the third stays in memory; the zero is
// coloured in a later pass and finds only XMM7 free. Body unchanged.
// M3 lane 5 r295 (fast screen with 0x1055b0, 0x101fb0, 0x103e60, 0xb7930, 0x293130, 0x1fddd0, 0x11d000, 0x138880,
// 0xfd980, 0x146320 and 0x1ecf50, all MATCH; control 1105 at 5194 B, aligned 827, stack-masked 558): the mode local
// typed `char`, the field's own type, 1155 (5178 B); the mode read twice with no local 1155 (5178 B, same code); the
// rejected target reset as two statements, object first (retail's store order), re-measured on this base 1125; the two
// loop-top flags renamed so their name order swaps 1105, the create flag renamed to sort after the network flag 1105
// (both the same code: these byte homes do not follow name order). Body unchanged.
// M3 lane 1 r214 (H2M_FAST with 0x1055b0, 0x101fb0, 0x103e60, 0xb7930, 0x293130, 0x1fddd0, 0x11d000, 0x138880, 0xfd980,
// 0x146320 and 0x1ecf50, all MATCH; control 1105 at 5194 B, aligned 827): scope moves for the frame packer, each the
// same code (1105, aligned 827): the center and clipped points declared at the marker loop's top or at the function's
// top; the creation record declared ahead of the projectile loop; the synchronized node's point and inverse declared at
// the projectile loop's top; the damage buffer declared at the marker loop's top. The packer follows interference and
// reference counts, not scope. BLOCKED-BY 0x101fb0 (a contributor's: its unknown register summary is what puts the zero
// and the direction components where retail has them, see lane 11 r208 above). Body unchanged.
// M3 lane 6 r296 (fast screen with 0x1055b0, 0x101fb0, 0x103e60, 0xb7930, 0x293130, 0x1fddd0, 0x11d000, 0x138880,
// 0xfd980, 0x146320 and 0x1ecf50, all MATCH; control 1105 at 5194 B, aligned 827, register-masked 486). Reading of the
// mode block: retail sign-extends the mode once (`movsx eax, byte ptr [eax + 0xc]`) and runs the range test and the
// expanded 0x138880's `== 4` on that one value, keeping 0x138880's result byte (clear, set under the test, then
// negated into the create flag); ours keeps the byte in AL for 0x138880's compare and widens it apart for the range
// test. 0x138880 itself compares the byte in retail, so the expanded copy reads the caller's widened value. Forms:
// 0x138880 (a machine 3 body, restored) with a widened `long` local in either declaration order 1105 (same code;
// 0x138880, 0x138860 and 0x138840 MATCH), reading the mode through a one-line accessor 1105 (same code); here the
// mode local as `int` 1105 (same code), as `short` 1108; the create flag from the mode local (`mode != 4`, three
// spellings) 1177 (5178 B, aligned 828: the one sign-extending load and all three compares on EAX are then retail's,
// but the flag is a setne with no result byte); the range test as `mode > 3 && mode < 6` 1105 (other code, aligned
// 829); 0x138880 at the loop's end in place of the open `!= 4` test 1109 (5212 B, aligned 848); the create flag
// stored ahead of the network flag 1123; the kind as an if chain 1131; the default arm falling through into case 2
// 1099 (aligned 825, under the threshold; its synchronize store then follows the create flag where retail stores it
// ahead of the second kind test), with the create flag first 1123, with case 1 last 1099 (same code), with the
// `> 3 && < 6` range 1099, with 0x138880 at the loop's end 1084 (5212 B, aligned 838, register-masked 499: a
// positional gain from the equal size while more rows differ and the mode block is further from retail's, not kept).
// Diagnostics with file-local predicates (new one-caller helpers, leads only): the `== 4` test through a predicate
// of 0x138880's shape that takes the mode local gives retail's mode block row for row, 1165 (5180 B, aligned 824);
// the range test through a predicate of 0x138840's shape 1090 (5212 B, aligned 840); both on the local 1149
// (5196 B). BLOCKED-BY 0x101fb0 as above. Body unchanged.
// M3 lane 3 r361 (reduced-image screen with 0x1055b0, 0x101fb0, 0x103e60, 0xb7930, 0x293130, 0x1fddd0, 0x11d000,
// 0x138880, 0xfd980, 0x146320 and 0x1ecf50, all MATCH; control 1105 at 5194 B, aligned 827, stack-masked 558). The
// marker select as one preset flag (`bool selected = true;`, set from the modulo test under the count and bit-12
// test, then `if (!selected) continue;`) 1151 (5192 B, aligned 832: retail's `sete` / `test` / `je` rows, the rest
// moves); the average loop's adds as `average.x += pos->x` 1105 (same code); the average's scale as `reciprocal *
// average.x` 1105 (same code: retail multiplies each sum by the reciprocal in place, ours copies the reciprocal
// first, and the operand spelling does not decide it); both 1105; the preset flag with the compound adds 1151.
// BLOCKED-BY 0x101fb0 as above. Body unchanged.
// M3 lane GA r86 (9 fast trials with 0x1055b0, 0x101fb0, 0x103e60, 0xb7930, 0x293130, 0x1fddd0, 0x11d000, 0x138880,
// 0xfd980, 0x146320 and 0x1ecf50, all MATCH each run; control 1105 at 5194/5212 B, +0x1, fr=0x1ea4, 1192/1198 insns,
// al=827, mk_st=488): on 1105, `function_259d0(&seed, NULL, 0, lower, upper)` alone 1105 (`mk_st=477`); dropping
// one-use `desired` with `actor_speed > 0.0f` 1109 (`5212 B`); calling existing `function_d6660` for `damage` init
// 1234 (`5065 B`, stays out of line because `damage.cpp` is `/Ob1`); `vector3f_scale` on `inherited_speed` +
// `vector3f_add_scaled` on `actor_speed` (no `desired`) 1104 (`5212 B`, -1 under bar); `has_motion` via `dot3f` +
// `vector3f_add_scaled` + `vector3f_add` alone 1137 (`5212 B, fr=0x1ea8, mk_st=307`). On the clean `axis_rotation.h` +
// `function_259d0` + `dot3f` x2 + `has_motion`/`actor_speed` helper base (deleting `weapon_emission_rotate`):
// `rotate_vector_170d70` 1170 (`5167 B, fr=0x1e9c, 1178/1198 insns, al=775, mk_st=147`, net-0 length across both
// rotations); `function_x84d9e8` + `vector3f_add_scaled` 1170 (`5166 B, fr=0x1ea0, mk_st=181`); `function_x84d9e8` +
// `vector3f_scale` on `inherited_speed` 1188 (`5148 B, fr=0x1e9c, mk_st=155`); `function_x84d9e8` + `uv` dot +
// `vector3f_add_scaled` `actor_speed` 1194 (`5159 B, fr=0x1e9c, mk_st=158`). Body unchanged at 1105.
// M3 lane 8 r288 (fast screen with 0x1055b0, 0x101fb0, 0x103e60, 0xb7930, 0x293130, 0x1fddd0, 0x11d000, 0x138880,
// 0xfd980, 0x146320 and 0x1ecf50, all MATCH each run; control 1105 at 5194/5212 B, first +0x1). Forms: the
// dual-wield scale as `scale = (real)dual;` 1190 (5178 B); the special marker as a short, the draw narrowed at its
// store, 1144 (5190 B); the marker count as a long 1126 (5212 B); the damage tag read at its test and at its store
// with no local 1105 (5194 B); the target type byte read by index with no header pointer 1105 (5194 B).
// BLOCKED-BY 0x101fb0 as above. Body unchanged.
// M3 lane GD r29 (98 fast trials with 0x1055b0, 0x101fb0, 0x103e60, 0xb7930, 0x293130, 0x1fddd0, 0x11d000, 0x138880,
// 0xfd980, 0x146320, 0x1ecf50 and 0xa7d50, all MATCH each run; plain-confirmed 802 from 1105 at 5216/5212 B, +0x1,
// fr=0x1e9c vs 0x1e98, 1199/1198 insns, al=515, st=183, mk_st=61 vs baseline 5194/5212 B, fr=0x1ea4, al=827, st=564,
// mk_st=487): disproves the earlier 0x101fb0/0xb7930 block — deleting file-local `weapon_emission_rotate` and calling
// existing shared helpers (`axis_rotation.h` `rotate_vector_170d70`, `function_259d0` for both angle and turn, `dot3f`
// x2, `vector3f_scale` x4, `vector3d_from_points3d`, `vector3f_add` x2) breaks the outer `xmm7` zero web naturally
// without editing 0x101fb0 or 0xb7930, brings `0x1fddd0` inline (26/26 exact with the two-arm bit-8 `if/else` call),
// and matches Seg 19 (92/93) and Seg 20 (90/90 exact). Kept by machine 3 at review (real forms only, full check 943, 0 lost): the shared vector/rotation helpers,
// the `u_weapon_mark_code` 6-bit bitfield union for the `0x15cca0` mark code (retail's exact bitfield insert
// `xor/and 0x3f/xor/and 0xffffff3f`), the two-arm bit-8 `0x1fddd0` call (retail has two call setups), `long type =
// header[3]`, `delayed > 0`, and `0xa7d50` taking `long node` (sole caller; `0xa7d50` stays MATCH, Seg 31 23/23).
// Held as a match-only lead (802 together with the forms above): dropping `desired` and the `marker` pointer local,
// reading `up` before the two angles, split target clears, `spread` fallbacks as ternaries, `owner` field order
// (`unknown4, unknown0, unknown8`) and `damage` field order matching `0xd6660` (Seg 28 64/64). At 802 (mk_st=61) what remained: frame 0x1e9c vs 0x1e98 (4 B: `actor_index` has 16 refs
// vs retail's 15 from one reload after the parent walk, splitting `0x10..0x13` into `0x12..0x13` + `0x1a..0x1b`, and
// `dual` coalesces with `has_motion` rather than `tracer`); Seg 4 `mode == 4` widened compare (`cmp al, 4` vs retail
// `cmp eax, 4`, tied to `0x138880`); Seg 8 unit setup + parent walk (`add eax, 0x24c; cmp [eax], -1` + `selected` bool);
// Seg 10/17 `direction` dot order `(k+j)+i` vs retail `(i+k)+j` (8 masked diffs in 222-insn Seg 17); Seg 21
// `creation.linear_velocity` reg set `xmm2,5,6` vs retail `xmm1,2,5` (5 masked diffs). Not kept (fast scores): on main,
// `u_weapon_mark_code` + `damage`/`owner` order 1069 (fr=0x1ea8, bigger); clean helpers without bit-8 split 1165
// (5163 B, fr=0x1ea0, mk_st=115), + `u_weapon_mark_code`/`node`/`type`/`delayed>0` 1141 (fr=0x1e9c), + `markers[]`/
// ternaries/`damage`/`owner` 1110/1109; bit-8 split without `u_weapon_mark_code` or with `code.modifier = 0` 1158;
// without `damage`/`owner`/`node` 802 (5215 B, mk_st=73); without `spread` ternaries 893; keeping `marker` pointer 992;
// `vector3f_add` in `average` loop 1131; `function_138860()` 1110 (same code); `player_controlled = player_index != NONE`
// 1110 (exact fr=0x1e98, first +0x75, al=415, mk_st=86; on match-only base 1078, fr=0x1e98, al=393, mk_st=71);
// `rotate_vector_146320` / `rotate_direction` / `function_x84d9e8` on helper base 1144/1144/1150 (fr=0x1ea0);
// `basis_dot_xzy` 945 (fr=0x1ea0); `has_motion` `dot3f`/`vector3f_add` arg swaps unchanged. Match-only structural leads
// (held as patches, not kept unmatched): one-use `marker_name`/`marker_object`/`ignore_object`/`error` + unit setup order
// 736 (5212 B, mk_st=58), + `mode == 4` predicate + `damage` + `node` 726 (1198/1198 insns, al=493, st=154, mk_st=47);
// + `selected` bool + `long *parent_slot` 1022 (5212 B, 1198/1198 insns, al=350, mk_st=56; with `uordA` 1119, mk_st=45).
// M3 lane 2 r209 (fast screen with 0x1055b0, 0x101fb0, 0x103e60, 0xb7930, 0x293130, 0x1fddd0, 0x11d000, 0x138880,
// 0xfd980, 0x146320, 0x1ecf50 and 0xa7d50, all MATCH each run; control 943 at 5182/5212 B, first +0x1, frame 0x1e9c,
// aligned 564, 245 with stack offsets masked, 195 with XMM registers masked as well). Re-measured on this body:
// `player_controlled = player_index != NONE;` 1129 (5170 B, frame 0x1e98 as retail, first +0x75, aligned 494 but
// stack-masked 291: the frame is retail's and more rows differ); the parent walk on an object pointer
// (`while (parent of active_unit != NONE)`, the index read from the pointer each turn) 1120 (5178 B, stack-masked
// 247: retail's `add eax, 0x24c` / `cmp dword ptr [eax], -1` slot walk is not reached); the unit block's locals
// declared tag, player, actor, active index, aim 943 (same code); the direct flag with the pointer walk 1128
// (stack-masked 287); the direct flag with that declaration order 1129 (same code as the flag alone). Body unchanged.
// M3 lane GD r34 (21 compiled untried fast trials across 2 batches with 0x1055b0, 0x101fb0, 0x103e60, 0xb7930,
// 0x293130, 0x1fddd0, 0x11d000, 0x138880, 0xfd980, 0x146320, 0x1ecf50 and 0xa7d50, all MATCH each run; control 943 at
// 5182/5212 B, fr=0x1e9c, 1195/1198 insns, al=551, st=259, mk=111): existing shared `vector3f_add_scaled` on
// `actor_speed` (dropping `desired` and `delta`) 943 (al 538, st 239, mk 109: matches Seg 21 `creation.linear_velocity`
// and `speed` registers `xmm1/xmm2/xmm5/xmm6` verbatim, 0 score change so not kept); `long *parent_slot` (with or
// without `parent` local) 909 (5182 B, al 565, mk 125: positional only because `unit` stays live after the loop);
// `long gunner` before loop + `parent_slot` 941 (al 547, st 255), + `vector3f_add_scaled` 941 (al 534, st 235), +
// retail unit setup order 1134 (al 538, st 245); `long gunner` + `unit` walk (no `parent_slot`) 941 (al 536, st 245),
// + `vector3f_add_scaled` 1120 (al 528, st 230); `average` 3-use `reciprocal` in-place mul 943 (same code);
// `normalize3d(&creation.up)` 1120; `bool selected` 1152 (mk 106); `basis_dot_xzy(&motion, &direction)` 1127
// (fr=0x1ea0); standalone re-measures of GD r29's held leads on 943: dropping `desired` 943 (same code), dropping
// `marker` pointer 932 (5194 B, al 561), + no `desired` 928, `spread` ternaries 845 (5200 B, al 545, st 251, mk 107),
// dropping `marker` + `spread` ternaries 708 (5212 B, 1198/1198 insns, al 555, mk 105), + `reciprocal` + no `desired`
// 836, + `parent_slot` 1126; match-pursuit stack (`GD r29` lead + `selected` + `parent_slot`) 851 (5213 B, al 524,
// st 194, mk 56), + `uord` + `gunner` + `vector3f_add_scaled` 1103 (5212 B, al 487, st 187, mk 60: eliminates the
// post-loop `actor_index` reload and lands `player_controlled` at retail `[esp+0x26]`). Body unchanged at 943.
// M3 lane 12 r242 (fast screen with 0x1055b0, 0x101fb0, 0x103e60, 0xb7930, 0x293130, 0x1fddd0, 0x11d000, 0x138880,
// 0xfd980, 0x146320, 0x1ecf50 and 0xa7d50, MATCH each run; control 943 at 5182 B, frame 0x1e9c, aligned 184 of 1195
// with stack offsets masked). Frame reading from the packer's order (byte homes first, most referenced first; a later
// object joins the newest home it does not overlap; homes are then laid out densest first, references x 1000 / size):
// here synchronize 5, tracer 4, player_controlled 3, has_motion 3, create_projectile 3, network_projectile 3, then dual
// (2) joins has_motion and the mark code (1) joins network_projectile; the dword home shared by the projectile counter,
// actor_index and the two angle temporaries has 17 references (4250) and so sorts between the two 5000 bytes and the
// two 4000 bytes, which costs the extra 4 bytes. Retail (bytes at 0x11 synchronize, 0x12 dual then tracer, 0x13
// network_projectile, the dword at 0x14; create_projectile, player_controlled and has_motion at 0x25 to 0x27) needs
// two counts: tracer at 3 references, so that it is the newest home dual can join, and that dword home at 16 (retail
// has 15 visible accesses of 0x14 where this build has 16: retail keeps actor_index in EDX from its load through the
// parent walk to the `!= NONE` test, this build reloads it once after the walk because ECX is reused for the tag
// lookup). Forms: the tracer test as one `||` condition with a single store and the counter reset in its block gives
// tracer 3 references and dual joins it, but with the dword home still at 17 the frame grows to 0x1ea0, 1128; the
// parent walk on a slot pointer (`long *parent_slot`, re-measured) 909 (frame 0x1e9c, aligned 179, 131 against 124
// with registers masked, the reload stays); both 1130 (0x1ea0, the dword home still 17); both with the tag and
// project flag read ahead of actor_index 1131 (5179 B, 0x1e9c), the single store with that order 1129. The mode
// predicate: 0x138880 with a `long mode` local, as its 2-to-5 sibling has, 943 (same code here, 0x138880 and its
// seven callers still match); 0x138880 through an inline accessor returning long 943 (same code); a predicate taking
// this function's own `mode` local (diagnostic, a one-caller helper) gives retail's `movsx eax` load and `cmp eax, 4`
// rows, 1096 (aligned 179). Body unchanged.
// M3 lane 4 r319 (fast screen with the same twelve callees, all MATCH; control 943; with registers and offsets masked
// 1128 of 1195 rows align, the same 32 calls as retail): the primary-weapon bool passed as the comparison itself 1129
// (5185 B, retail's 0x1e98 frame, first difference +0x53: one byte home fewer, the slots then shift); the projectile
// tag's byte pointer read in the test 943 and the unit tag's pointer read in the projection flag 943 (same code each);
// the spread angle bounds passed directly 1012 (5198 B); the marker array declared first 943 (same code). Body
// unchanged.
// M3 lane GA r103 (18 compiled untried fast trials across 2 batches with all 12 matched peers/callees MATCH throughout;
// control 943 at 5182/5212 B, +0x1, fr=0x1e9c; body unchanged): `active_unit` pointer walk (`while (active_unit->24c
// != NONE)`) with `unit_tag`/`project` before `player_index`/`actor_index` eliminates the post-loop `actor_index`
// reload (`cmp edx, -1`) but spills `unit->gunner` to `[esp+0x14]` (`fr=0x1ea0`, `1152`; + `||` tracer `1153`; +
// `basis_dot_xzy(&direction, &motion)`/`(&creation.forward, &unit_velocity)` `1115`, matching both `(i+k)+j` dots; +
// `vector3f_add_scaled` `actor_speed` `1122`; + reloading `spread` ternaries `1127` at `5212 B`; + no `marker` ptr
// + `add_scaled` `1100`, + `basis_dot_xzy` `1127`, + `axis`/`owner` order `1102`); `active_unit` walk keeping HEAD
// unit order `1120` (`fr=0x1e9c`, + `||` tracer `1155` at `fr=0x1ea0`); `basis_dot_xzy` both sites alone on HEAD
// `1177` (`fr=0x1ea0`); HEAD + `spread` ternaries + `||` tracer `1111` (`fr=0x1ea0`); `long gunner` + `long *parent_slot`
// keeping HEAD unit order `941` (`-2`, `fr=0x1e9c`; + `||` tracer `1128` at `fr=0x1ea0`); `long gunner` + `parent_slot`
// + `unit_tag` first + `||` tracer keeps `gunner` in `edi`, eliminates the post-loop `actor_index` reload, drops the
// `[esp+0x14]` dword home to 14 refs and `[esp+0x12]` tracer to 3 refs, and lands `player_controlled`/`has_motion` at
// retail `[esp+0x26]`/`[esp+0x27]`, but leaves `network_projectile` isolated at `[esp+0x1b]` (`fr=0x1e9c`, `1134`; on
// the `708` base + `add_scaled` + `0xd6660` damage order `1110`); `0xd6660` damage init order alone `944`; `unit_tag`
// first alone `1129` (`fr=0x1e9c`). Body unchanged at 943.
// M3 lane GB r103 (21 compiled untried fast trials across 2 batches with all 12 matched peers/callees MATCH throughout;
// control 943 at 5182/5212 B, +0x1, fr=0x1e9c, 1195/1198 insns, al=646, st=188, mk=70; body unchanged): on the `long
// gunner` + `parent_slot` + `unit_tag` first + `||` tracer base (`1134`, `fr=0x1e9c`, `[esp+0x14]` at 16 total refs
// tying `network_projectile+code` at 4 refs / density 4000), replacing the two-arm bit-8 `0x1fddd0` `if/else` with a
// single ternary `0x1fddd0(actor_index, bit8 ? &average : &origin, ...)` drops `actor_index` by 1 packer ref and snaps
// `fr` to exact retail `0x1e98`, `+0x53`, and all six low slots (`+0x11` sync, `+0x12` dual/tracer, `+0x13` net/code,
// `+0x14` 15, `+0x18` 14, `+0x1c` 13) (`1152`, `al=538`; on `nomarker` + `vector3f_add_scaled` + `spread` ternaries +
// `up` first `1108` at `al=493, st=156, mk=53`; + `0xd6660` damage/`owner` order `1118` at `al=489, st=152, mk=49`),
// though losing retail's two `0x1fddd0` push setups and shifting `+0x20` below `create_projectile`/`player_controlled`/
// `has_motion` (`+0x21..+0x23`). Keeping the two-arm `0x1fddd0` on `nomarker` + `add_scaled` + `spread` ternaries +
// `up` first + `0xd6660` damage/`owner` order hits `st=139, mk=38` (`1113`, `5197 B, fr=0x1e9c`; without damage/`owner`
// order `1113`, `st=149, mk=46`; without `spread`/`up` `1127`, `st=180, mk=70`). Other untried forms: `byte *active_unit`
// walk with retail unit setup order `1163` (+ `active_index != unit_index` `1141`, + `||` tracer `1164`); `bool selected`
// wrapping the loop body on HEAD `1152` (`mk=67`, on `t04` `1158`, + direct `g_4e6948->mode` `1142`); direct `g_4e6948->mode`
// `958` (`mk=69`); `mode == 4 || mode == 5` `1131`; pre-init `owner = { NONE, NONE, NONE }` `1125`; `average` without
// `pos` ptr `946`; nested `if (synchronize) if (...)` `943` (same code); `t04` bool decl order `1134`, `parent_slot`
// before `gunner` `1134`, `long i` `1157`. Body unchanged at 943.
// M3 lane GA r109 (20 compiled untried fast trials across 2 batches with all 12 matched peers MATCH throughout; control
// 943 at 5182/5212 B, +0x1, fr=0x1e9c, 1195/1198 insns, al=564, st=251, mk=125; body unchanged): `real error =
// WEAPON_REAL_AT(barrel, 0x1c)` ahead of ternary `low`/`high` fallbacks (`918` at `5212/5212 B`, `mk=118`; + dropping
// `marker` ptr + `vector3f_add_scaled` `918`, `st=214, mk=107`, NOT kept: hoisted one-use memory read is match-only)
// matches all 34 instructions of retail's `0x104dd1..0x104e58` spread block verbatim (including `movss xmm5, [ebx+0x1c]`
// hoisted before the `0x5c` compare and `mulss xmm0, xmm5`). Clearing the upper mark-code bits (`code.flag6 = 0;
// code.flag7 = 0;`, `code.modifier = 0;`, `code.raw &= 0x3f;`, `code.raw &= (byte)~0xc0;`, or plain bitfield struct)
// collapses the bitfield insert to `and cl, 0x3f` (`1158` at `5175 B` alone; with `||` tracer `1180`, `fr=0x1e98, +0x53,
// al=441`; + `gunner`/`parent_slot`/`unit_tag` first `1193`, `5150 B`; + match-pursuit stack `1135`/`1154`, `al=405/399,
// mk=77/80`, losing retail's `xor/and 0x3f/xor/and 0xffffff3f` at `[esp+0x13]`). On the `gunner` + `parent_slot` +
// `unit_tag` + `||` tracer base (keeping `code.raw & 0x3f` and two-arm `0x1fddd0`), renaming `network_projectile`/
// `actor_index` (`1134`, `fr=0x1e9c`) and reordering the entry bools (`1135`, `fr=0x1e9c`) do not flip the density-4000
// tie against `[esp+0x14]`. Other untried forms on HEAD: 1-expression ternary `spread` `855` (`5200 B, al=572, mk=125`,
// NOT kept: worse `al`), `dot3f(&direction, &motion)` `904` (`al=565, mk=131`, NOT kept: worse `al`/`mk`, still
// `(j+k)+i`), `switch (g_4e6948->mode)` `1131`, `for`-loop `gunner` + `unit_tag` first `1122` (`fr=0x1ea0`). Body unchanged.
// M3 lane 11 r222 (fast screen with 0x1055b0, 0x101fb0, 0x103e60, 0xb7930, 0x293130, 0x1fddd0, 0x11d000, 0x138880,
// 0xfd980, 0x146320, 0x1ecf50 and 0xa7d50, all MATCH each run; control 943, aligned 564, masked 126). Kept 943 -> 845
// (fast and plain checks agree; 5200 B): the spread fallbacks as conditional expressions reading the definition field
// at each use (`low = field 0x5c == 0 ? field 0x74 : field 0x5c`, the same for high with 0x60 and 0x78); retail's
// non-zero arm reloads `movss xmm0, [ebp + 0x5c]` (0x104deb, and 0x104e05 for 0x60) instead of keeping the tested
// value (aligned 561, masked 112). Other forms: the parent walk through a `long *parent_slot` 909 (aligned 573, worse:
// our build folds the pointer back into the value walk, so the gain is positional); that plus the marker selection as
// a `bool` 1154. On the kept body: the up-vector copy ahead of the two angle calls (retail copies it at 0x104934,
// before both 0x259d0 calls) 823 (aligned 550, masked 84; a declaration moved past calls, held as a lead); the
// slot-pointer walk 784 (positional); no `marker` pointer, `markers[marker_index]` indexed at each use (retail's
// [esp+0x20] home holds `marker_index * 0x70` and every use indexes `[esp + eax + 0x308]`) 708 at retail's 5212 B,
// 1198/1198 instructions (a named local written out at each use, held as a lead); the `tracer` test as one `||`
// condition 1111 (frame 0x1ea0); the up-vector copy and the indexed marker together 686 (5213 B, aligned 540, masked
// 78), the best lead.
// M3 lane 4 r321 (fast screen with the same twelve callees, all MATCH; control 845; with stack offsets masked 1018 of
// 1198 rows align, with registers masked too 1128). The clip's ignore index named before the 0x16a7c0 call, as matched
// 0xc8290 writes the same clip (retail calls 0xbaf40 before it pushes the clipped point) 732 (5197 B, 1198/1198
// instructions; masked alignment unchanged, so the gain is positional; a one-use call result, held as a lead); the
// unit tag and projection flag read first in the unit block 1108 (5197 B); the average scaled in place by a named
// reciprocal 845 (same code); the damage event's three 1.0f stores as separate statements 845 (same code); the
// actor-speed correction through the existing `vector3f_add_scaled` 840 (under the bar). Body unchanged.
// M3 lane GA r117 (14 compiled untried fast trials on the 845 base with all 12 matched peers 0x1055b0, 0x101fb0,
// 0x103e60, 0xb7930, 0x293130, 0x1fddd0, 0x11d000, 0x138880, 0xfd980, 0x146320, 0x1ecf50 and 0xa7d50 MATCH each run;
// control 845 at 5200/5212 B, +0x1, fr=0x1e9c, ins=1199/1198, st=251, mk=107; body unchanged): `average /= marker_count`
// 989 (`5192 B, st=256, mk=109`, still emits `movaps` + `inv * avg`); `switch` rewritten as `if (pred != 1) ... if
// (pred != 2)` 1078 (`5197 B, fr=0x1e9c, st=260, mk=110`); `case 2: network_projectile = false` 849 (`5200 B, st=253`,
// folded away before packing); `bool selected` with `continue` (no body wrap) 1139 (`5197 B, st=253, mk=102`);
// `byte *walk_unit` + `bool has_parent` 768 (`5192 B, fr=0x1e9c, ins=1198/1198, st=241, mk=110`, NOT kept: emits
// non-retail `setne dl`, shorter than 5200/5212 B and worsens `mk`); `byte *walk_unit` + `long gunner` 843 (`5200 B,
// st=247, mk=108`); `point3f const *aim_origin` `if/else` into single `0x1fddd0` 1121 (`5182 B, fr=0x1e9c`); split
// tracer reset in both arms 845 (`5200 B, st=253, mk=107`); `0xd6660` damage store order on 845 845 (`5200 B, st=235,
// mk=98`); `owner` store order `(unknown4, unknown0, unknown8)` on 845 845 (`5200 B, st=249`); `has_motion` via
// `vector3f_add_scaled(..., 0.0f - along)` + `vector3f_add` 1101 (`5200 B, st=321, mk=142`); `average /=` + `0xd6660`
// damage order + `vector3f_add_scaled` actor_speed 840 (`5200 B, st=217, mk=96`, -5 under bar); frame-tie probes on
// `gunner` + `parent_slot` + `unit_tag` first + `||` tracer with `if (pred != 1)` 1123 and `case 2: net=false` 1010
// (both `5213 B, fr=0x1e9c`, leaving the density-4000 tie unbroken). Body unchanged at 845.
// M3 lane GC r52 (24 compiled untried fast trials across 2 batches with all 12 matched peers 0x1055b0, 0x101fb0,
// 0x103e60, 0xb7930, 0x293130, 0x1fddd0, 0x11d000, 0x138880, 0xfd980, 0x146320, 0x1ecf50 and 0xa7d50 MATCH each run;
// control 845 at 5200/5212 B, +0x1, fr=0x1e9c, ins=1199/1198, ex=561, st=251, mk=107; body unchanged): on the `long
// gunner` + `parent_slot` + `unit_tag` first + `||` tracer base (`1115`, `fr=0x1e9c`), explicit `network_projectile =
// false` in `case 1`, `case 2`, and `else` breaks the density-4000 tie while keeping both two-arm `0x1fddd0` and
// `u_weapon_mark_code` (`1134`, `5181 B, +0x53, fr=0x1e98, ex=472, st=262, mk=113`, emitting an extra `else` store;
// `else` alone `1010` and `case 1` alone `979` stay `fr=0x1e9c`, and on `else`-only + match-pursuit stack `1122` at
// `5212 B, ex=479, st=182, mk=72`), and `point3f const *aim_origin` `if/else` into a single `0x1fddd0` call snaps to
// `fr=0x1e98` (`1100`, `5171 B, +0x75, ex=439`, losing the two push blocks); `byte *walk = unit` + `long gunner` `1100`
// (`5212 B, fr=0x1ea0`, does not emit `add eax, 0x24c`), ternary over two `0x1fddd0` calls `1115`, `while` projectile
// loop `1113` (`fr=0x1ea0`), post-inc `i++`/`i == 0` `1115`, function-scope `u_weapon_mark_code` `1115`, `else { if
// (actor_index != NONE) }` `1115`, explicit `case 0` `981`, an inline actor-state check helper `1119` (`fr=0x1e9c`),
// and an inline bit-8 `0x1fddd0` wrapper `935` (`fr=0x1ea0`) all leave the tie unbroken. On 845 HEAD: `byte *walk` +
// `gunner` + `unit_tag` first `1100` (`fr=0x1ea0`); `vector3f average` `989`; single-expression `bool fire` marker
// select `734` (`5197 B, ins=1198, ex=566, st=256, mk=105`, NOT kept: shorter, worse `ex`/`st`, and a flag set inside
// a test and tested right after); pre-initialized `projectile_index`/`projectile_count` `797` (`5212 B, ins=1209,
// ex=605, st=299, mk=152`, NOT kept: positional only); 4-use `dword *proj_flags` `857`; `vector3f_add_scaled` +
// `0xd6660` damage order + `owner` store order `844` (`5194 B, ex=528, st=218, mk=100`, -1 under bar); ternary over
// two `0x1fddd0` calls, `else { if (actor_index != NONE) }`, `bit_vector_test` on sync flags, and the inline
// actor-state check helper all tie 845 (`5200 B`). Body unchanged at 845.
// M3 lane GA r121 (22 compiled untried fast trials across 3 batches with all 12 matched peers 0x1055b0, 0x101fb0,
// 0x103e60, 0xb7930, 0x293130, 0x1fddd0, 0x11d000, 0x138880, 0xfd980, 0x146320, 0x1ecf50 and 0xa7d50 plus 0x138860
// in batch 3 MATCH every run; control 845 at 5200/5212 B, +0x1, fr=0x1e9c, ins=1199/1198, ex=568, st=257, mk=150; body
// unchanged): on the `long gunner` + `long *parent_slot` + `unit_tag` first + `||` tracer base (keeping two-arm
// `0x1fddd0` and `u_weapon_mark_code`), the full retail stack (`nomarker` + `up` first + `vector3f_add_scaled` +
// `0xd6660` damage/`owner` order + split target clear + `bool selected` + `marker_name`/`marker_object`/`ignore_object`
// + hoisted `error`) hits exact `5212/5212 B` and `1198/1198` insns at `1117` (`fr=0x1e9c, ex=510, st=189, mk=55`, with
// `[esp+0x1b]` still above `[esp+0x14]`; with `function_138860()` at `create_projectile` alone identical `1117`; with
// `function_138860()` at the damage gate alone or both sites `1107` at `5198 B, ex=478, st=216, mk=84`, flipping the
// density-4000 tie so `+0x11..+0x30` match retail's low slots while keeping `fr=0x1e9c` from a higher spill; without
// `selected` `1145` at `5212 B, mk=57`; with `long projectile_code` + `long synchronized_node` `1018` at `5199 B,
// mk=94`, + `basis_dot_xzy` x2 `1109` at `fr=0x1ea4`; `long projectile_code`/`synchronized_node` alone on `G` `1092`, +
// `selected` `1156`, + `nomarker`/`up`/damage/`owner`/split `1151`). On 845 HEAD: split target clear `843` (`5200 B,
// mk=148`), + `vector3f_add_scaled` + `0xd6660` damage/`owner` order `838` (`5200 B, ex=532, st=221, mk=134`, -7 under
// bar); `function_138860()` at both sites `734` (`5197 B, ins=1198, ex=573, st=262`, NOT kept: positional from 3 B
// shrink, worse `ex`/`st`; at `create_projectile` alone `845` identical); `TEST_FIELD_BIT` on barrel `flag3/5/7/8` ties
// `845`; `long projectile_code` `1135`, `long synchronized_node` `1044`, both `1113`; `gunner` + `parent_slot` keeping
// HEAD unit order `1116`; typed damage struct in `0xd6660` order `1109` (`fr=0x1ea0`); `vector3f_add` in `average` loop
// `1152`; `||` tracer + split target + `vector3f_add_scaled` `1132` (`fr=0x1ea0`). Body unchanged at 845.
// M3 lane 16 r254 (16 fast screens; control 845 at 5200/5212 B, 608 rows different once aligned, 281 with stack
// offsets masked; body unchanged). HELD lead, not kept: the damage event started through a call to the existing
// initialiser 0xd6660 in place of that body written out here by hand, with 0xd6660 defined `inline` in its own file.
// Retail expands the initialiser at this site (the `rep stosd` of 0x22 dwords at 0x10541b with the NONE and 1.0f
// stores after it, no call). The form gives the same 845 (5200 B, aligned 585, masked 268) with 0xd6660 and the
// seven users screened beside it unchanged, but the full check then loses four matched users of the initialiser,
// which expand it where retail calls it: 0xcfc90 233 (520/432 B), 0xcffc0 20 (181/177 B), 0x1da6d0 167 (812/774 B)
// and 0x1da9e0 173 (586/541 B). Retail calls 0xd6660 from 27 functions and expands it only here, so a plain `inline`
// on it is not retail's form; screen all 27 before trying another. Without `inline` the call stays a call: 972
// (5071 B), and 1311 / 1318 / 1448 with one or both early `continue`s ahead of it dropped as a diagnostic, so the
// site's weight is not the limit; a callee of an `/Ob1` file is expanded in another file only from an `inline`
// definition. Other trials: the marker row indexed at each of its three uses with no marker pointer 708 (5212 B and
// retail's 1198 instructions; a value written out at each use, match-only); `vector3f_add_scaled` for the actor-speed
// correction 840 (aligned 594, masked 263; 5 under the bar); `long gunner` named for the loop entry and the test
// after the loop, the walk stepping the value, 845 (other code, aligned 605, masked 283); both 980 (5192 B); the mode
// range test as a file-local inline predicate with its own widened local (diagnostic) 734 (5197 B; the mode rows stay
// `mov al` / `movsx ecx, al` / `cmp al, 4`); both marker-call arguments named in retail's call order 1113 (5197 B),
// with `vector3f_add_scaled` 837 (5192 B; one-use locals, match-only); `vector3f_add_scaled` + the two target clears
// as separate statements 838 (5200 B, aligned 592, masked 261; 7 under the bar); indexed markers +
// `vector3f_add_scaled` + the named arguments 1109 (5212 B). On the held form: + `vector3f_add_scaled` 1101 (5212 B,
// 1203 instructions), + the split clears as well 1148 (5190 B). The frame is still 4 bytes over (0x1e9c against
// 0x1e98) from the packing of the byte homes, as the earlier paragraphs say.
// M3 lane 12 r248 (fast screens with the twelve matched peers, all MATCH each run; control 845 at 5200/5212 B, 180
// rows different once aligned with stack offsets masked). The marker fetch through a file-local inline wrapper taking
// the object, the marker name, the buffer and the count (the false flag passed inside it) gives retail's
// call-then-push order at the 0xb8d30 call (both argument calls first, the marker name kept in EBX, then `push 0x40`),
// 1113 (5197 B, aligned 180: the has-motion dot product's operand order moves the other way; with the dot's operands
// swapped as well 1113); a one-caller helper, held as a lead. The has-motion dot with its operands swapped 845 (same
// code); the actor-speed correction reading `actor_speed` with no `desired` copy 845 (same code); the primary slot read
// through the unit's typed `current_weapon_slot` field 845 (same code); the pending reload count at +0x1a2 in a local
// used for the test and the product 848. Body unchanged.
// M3 lane 7 r292 (fast screens; control 845 at 5200/5212 B; with stack offsets masked 181 rows differ once aligned,
// 71 with registers masked too). The bool tracer initialised from the one `||` expression 993 (5212 B, frame 0x1ea0);
// the unit tag lookup ahead of the player and actor reads with the single-store `||` tracer test 1111 (0x1ea0; the
// scheduler still loads the actor first); the tag and projection flag first, then player, aim, the aim flag and the
// actor read last 1107 (5197 B, 0x1e9c; the walk then loads the tag first and player_controlled lands at retail's
// byte, but the parent value spills); that with the walk on a `long *parent_slot` 1110; that with the single-store
// tracer test 1107 (0x1e9c, dual moves to 0x13). Body unchanged.
// M3 lane 13 r220 (fast screen with 0x1055b0, 0x101fb0 and 0x138880, MATCH each run; control 845 at 5200/5212 B, 561
// rows differ once aligned, most by the frame's extra 4 bytes). Forms: the unit index chosen by a conditional 1130;
// the create flag declared after the two false flags 844 and the network and synchronize flags declared the other
// way round 844 (declaration orders, 1 under the bar each); the average declared beside the synchronized point 845
// (same code: the scale still multiplies the reciprocal first, retail the sum first); the two marker-count resets
// joined in one test 1167 (5187 B). Body unchanged.
// M3 lane AO r15 (fast with 0x1055b0, 0x101fb0 and 0x138880, MATCH each run; control 845 at 5200/5212 B). Retail's
// mode block reads the mode once with `movsx eax, byte` and makes the default case's mode-4 test on that widened value
// (`xor cl, cl; cmp eax, 4; jne; mov cl, 1; test cl, cl; sete`); ours expands 0x138880 there, whose byte compare
// merges with the range test's load (`mov al` / `movsx ecx, al` / `cmp al, 4`), so the inlined helper is not what
// retail compares. The default case's result as a false-then-set bool tested on the `mode` local gives retail's whole
// mode block row for row, but 968 (5200 B; the slot homes move: a lead, NOT kept: a helper's body written out). Other
// forms: the default as `!(mode == 4)` 1152 (the range rows become retail's, the result a `setne`); the mode local
// typed `char` 1000 (5192 B), `short` 965; the range test reading the field at each use 863 (5192 B); the existing
// 0x138860 called for the result 845 and `function_138880() ? false : true` 845 (same code); the switch as nested
// `if`s on the barrel's synchronize type 1078 (5197 B). Body unchanged.
// M3 lane 8 r304 (H2M_FAST with 0x1055b0, 0x101fb0 and 0x138880 MATCH each run; control 845 at 5200/5212 B; masked
// aligned rows 630). Retail's byte homes form two triples (synchronize, dual, network flag at the bottom cell; create,
// tracer and player-controlled flags in a later cell) where ours packs three pairs, which is the frame's extra 4 bytes.
// Forms: the unit tag and projection flag read after the parent walk 1124 (5187 B), with the tracer as one `||` test
// setting the flag and clearing the counter 1124; the projection flag alone after the walk 1109 (5212 B); the two aim
// tests in the other order 777 (masked 524: our code then tests the parent slot first, against retail's actor-first
// order, and one instruction fewer realigns the projectile loop; an order picked by score, not kept), that with the
// tracer `||` 1108; the aim tests swapped with the tag after the walk 1103 (5212 B); `use_aim` declared after the walk
// 1061. Body unchanged.
// M3 lane 15 r218 (H2M_FAST with 0x1055b0, 0x101fb0, 0x138880 and 0xfd980 MATCH each run; control 845, 5200/5212 B).
// Frame model: slots of a frame over 0x80 bytes sort by density (references x 1000 / size) in a middle-pivot
// quicksort; replayed on the packer's slot lists it gives our layouts exactly. On the tracer `||` form with the
// indexed marker the order is retail's (synchronize, tracer/dual, network flag, the 4-byte slot at +0x14, then the barrel definition,
// projectile count, create, player and motion flags, direction) exactly when the slot shared by the projectile index,
// `actor_index` and the two rotation cosines has 16 references instead of 17; no other one-slot change gives it.
// Likely extra reference: on the no-parent path ours reloads `actor_index` from its home after the walk, where retail
// keeps it in EDX (retail reads the unit tag, then the player and actor fields). Forms: the tracer `||` block 1111
// (frame 0x1ea0); the indexed marker 708 (5212 B; match-only per the earlier review); the marker selection as a
// `bool` started true 1139 (5197 B), with the indexed marker 698 (a flag set inside a test, match-only); the indexed
// marker with the tracer `||` 1096 (0x1ea0); either with the walk through a `long const *` parent slot 1125 / 1100;
// the unit tag declared first, with the indexed marker and tracer `||` 1096 (same code), with the projection flag
// first too 1115 (5193 B), with the indexed marker alone 708 (same code). Body unchanged.
// M3 lane 16 r264 (H2M_FAST with 0x1055b0, 0x101fb0, 0x138880 and 0xfd980, MATCH each run; control 845 at 5200 B,
// register-masked aligned 112). Retail loads the barrel's +0x1c fraction into XMM5 at the top of the spread block and
// multiplies by the register; ours multiplies by the field. Forms: that fraction read into a local at the top of the
// spread block (one use) 918 (5212 B, masked 119); the synchronized target and node declared after the flag-27 scale
// test 854; on the indexed-marker lead (708, re-measured): with the fraction local 912 (5216 B), with the
// synchronized declarations after the scale test 717; the aim flag as one direct expression after the walk (no
// `true` start and two clears) 1155 (5176 B). Body unchanged.
// M3 lane 13 r228 (H2M_FAST with 0x1055b0, 0x101fb0, 0x138880 and 0xfd980, MATCH each run; control 845 at 5200/5212 B,
// frame 0x1e9c, aligned exact/offset-masked/register-masked 468/181/71). Forms: the primary weapon test through the
// existing function_cbd50 on the slot (as this file's 0x101690 calls it) 1107; re-measured on this body: the
// player flag set directly (`player_controlled = player_index != NONE;`) 1111 (5188 B, first +0x75), the mode range as
// `mode == 4 || mode == 5` 989 (5192 B), the average loop's adds as `+=` 845 (same code); the target type byte held in
// a `byte` local 1144 (5192 B). Body unchanged.
// The 0x1e9c frame splits the dual and tracer bytes at +0x12 and +0x1b. Retail shares +0x12 in 0x1e98.
// Typed unit and driver 845, named driver slot 784, holder walk 989. Final holder for aim 1170, player and aim
// 1168, all three fields 1136 (+0x75, frame 0x1e98), player alone 1133. Keeping the first driver alongside the
// slot 732. NOT kept: a new field pointer, 5197/5212 B and the no-driver edge still reloads the actor.
// Tracer suppression by conjunction or default false 995/900, refining the zero test 888, reset on the other
// arm 993, nonzero ternary 888, suppression from both arms 995.
// M3 lane 11 r238 (H2M_FAST with 0x1055b0, 0x101fb0, 0x138880 and 0xfd980, MATCH each run; control 845 at 5200/5212 B,
// frame 0x1e9c). The parent walk: ours keeps the first parent field in EDX across the walk and reloads the actor from
// its home on the no-parent path; retail keeps the parent field in ECX and the actor in EDX. A forced-ranking search
// over the actor and first-parent decisions gives 840 at best (the actor's register choice alone). Forms: the unit
// tag declared first in the unit block 845 (same code); the final parent test as `active_index != unit_index` 789
// (5200 B; positional only: it emits `cmp esi, [esp+0x48]` where retail has `cmp ecx, -1`, and it reads the same
// fact through a second path, so it is a lead, not kept); a named `gunner_index` for the walk start and the final test 845 (same code); the final test
// through the unit fetched again from its index 1145 (5192 B); the walk as a `for` with the step on the parent field
// 1233 (5244 B). Body unchanged.
// M3 lane GC r59 (24 untried compiled fast trials across 2 batches with all 12 matched peers 0x1055b0, 0x101fb0,
// 0x103e60, 0xb7930, 0x293130, 0x1fddd0, 0x11d000, 0x138880, 0xfd980, 0x146320, 0x1ecf50 and 0xa7d50 MATCH; control
// 845 at 5200/5212 B, +0x1, frame 0x1e9c/0x1e98, al=729, mk=237; body unchanged): existing shared `vector3f_add_scaled`
// for the actor-speed adjustment 840 (`5200 B, al=716, mk=219`, -5 under keep bar, fixes the actor-speed velocity block);
// `byte *` current-unit walk without `parent` local 989 (`5192 B`, snaps all five walk registers EDI/ESI/EDX/EBP/EBX
// and actor check to retail, still reloads `[esp+0x14]` on the no-parent edge; + `unit_tag` first 989, + single-if `||`
// tracer 1132 at `0x1ea0`, + indexed `markers[marker_index]` 1097, + first-parent local 843, + 1-use gunner-slot pointer
// 784 positional at `al=729, mk=242`, + retail spread/owner/damage/add_scaled order 813 at `al=682, mk=189`); `long *`
// parent-slot walk (`while` or `for`) 784 (`5200 B, al=729, mk=242`, positional lockstep re-sync at tail, NOT kept: new
// field pointer and `mk` worse; + `unit_tag` first 784, + `tracer ||` + indexed markers 1100 at `5212 B, 0x1ea0`, + all
// retail extras 1107 at `5216 B, mk=181`, + initial-parent local 732 at `al=730, mk=238`, + clean retail extras 760 at
// `5199 B, al=694, mk=197`); on HEAD: `damage` store order 844 (`al=711, mk=220`), `axis` before `upper` 823 (`5199 B,
// al=718, mk=231`, NOT kept: statement order), `owner` store order 845 (`mk=235`), all retail extras combined 983. Frame
// stays 0x1e9c (0x1ea0 on `tracer ||`) because `[esp+0x14]` keeps its no-parent reload and 17 references.
// M3 lane GC r62 (20 untried compiled fast trials across 2 batches with all 12 matched peers 0x1055b0, 0x101fb0,
// 0x103e60, 0xb7930, 0x293130, 0x1fddd0, 0x11d000, 0x138880, 0xfd980, 0x146320, 0x1ecf50 and 0xa7d50 MATCH every run;
// control 845 at 5200/5212 B, +0x1, fr=0x1e9c, ins=1199/1198, st=251, mk=107; body unchanged): hoisting `unit_tag`
// ahead of `if (!flag10a_2)` alone 845 (same code), and with `actor_index` declared before `player_index`/
// `active_index` inside the guard 1110 (5197 B, fr=0x1e9c: eliminates the no-parent `[esp+0x14]` reload so `[esp+0x14]`
// drops to retail's exact 15 visible accesses, with `byte *` walk 1140, with `long *` first-parent/parent-slot walk
// 1110, with `long` first-parent value 1110, and with single-if `||` tracer 1139 / 1110 at `fr=0x1e9c` rather than
// `0x1ea0` because `dual` joins `tracer` at `[esp+0x13]`, though `network_projectile`+`code` at density 4000 still
// sorts after `[esp+0x14]` at `+0x1b`); adding indexed `markers[marker_index]` + `target` before `origin`/`direction`
// 1143 (5193 B, fr=0x1e9c, mk=105), + `axis` before `function_259d0`, `owner.unknown4` first, `real error`,
// `vector3f_add_scaled`, short-circuited `projectile_tag_bytes` and `synchronized_node` first 1098 (5212/5212 B,
// fr=0x1e9c, st=177, mk=72), + `0xd6660` damage order + split target clear 1098 (st=166, mk=67), + `bool selected` 1137
// (st=180, mk=74), + `mode == 4` local bool 1137 (st=172, mk=71), + both 1127 (st=174, mk=71), + retail `marker_name`/
// `marker_object`/`ignore` argument order 1076 (5212/5212 B, ins=1200, st=151, mk=51; + damage order and split target
// clear 1076 at 5212/5212 B, fr=0x1e9c, st=140, mk=46). On clean 845 HEAD: short-circuited `projectile_tag_bytes` 845
// (same code), `target` first + `synchronized_node` first + short-circuited tag 846 (5200 B, st=225, mk=104; +
// `vector3f_add_scaled` 841 at st=207, mk=102, -4 under bar), second `WEAPON_GET(weapon_index)` for `unit_index` +
// `vector3f_add_scaled` 840 (-5 under bar), and pre-`if` `unit_tag` + `vector3f_add_scaled` + short-circuited tag 840
// (-5 under bar). Body unchanged at 845.
// M3 lane 2 r229 (fast screen with 0x1055b0, 0x101fb0, 0x138880 and 0xfd980, MATCH each run; control 845 at 5200/5212
// B, frame 0x1e9c, aligned 468, stack-masked 181, register-masked 112). The frame, home by home: a replay of the slot
// packing and the density sort over the counted references puts every home of this body at retail's offset once three
// counts change, and each has a source form.
// (1) `tracer` counts 4 here (two `= true` stores, counted before the tails merge), so `has_motion` and not `tracer`
// is the newest byte home `dual` can join. One `||` test with one store counts 3 and `dual` joins it (r242's count).
// (2) The dword home of the shot counter, `actor_index` and the two rotation cosines counts 17; the 17th is the reload
// of `actor_index` after the walk on the no-parent path. With `long active_index = unit_index;` declared after the tag
// and projection flag (retail loads it there: `mov esi, [esp+0x3c]` follows the tag flags read) the unit index is not
// held in a register across the tag lookup, the actor keeps its register through the walk, the home counts 16 and ties
// at density 4000 with the network flag's home, which the sort then leaves first as in retail.
// (3) The target pair counts 15 (density 1875) against the unit index's 7 (1750) and sorts first; retail has the unit
// index at +0x3c and the target at +0x40. One clear in place of the two tail-merged ones counts 13 (1625); written `if
// (!((type == 0 && seat != NONE) || type == 1))` it also gives retail's rows (`jne` past the clear, `jmp` to it, `cmp
// edx, 1`, `je`), where `(type == 0 && seat == NONE) || (type != 0 && type != 1)` gives `je` / `jmp`.
// With all three the frame is retail's 0x1e98, all 53 homes sit at retail's offsets and the first difference moves
// from +0x1 to +0x13d (the mode read). Forms (each new): (1)+(2) 784 (5192 B, first +0x8b, aligned 198, stack-masked
// 164); (2) alone 790 (aligned 217); (1) alone 1111 as before; (3) alone 843; (1)+(3) 1111; (2)+(3) 776 (first +0xbc);
// (1)+(2)+(3) 770 (5192 B, first +0x13d, aligned 186, stack-masked 165), the best positional lead. NOT kept: the gain
// comes from the moved `active_index` declaration (1111 and 843 without it), a match-only form.
// On (1)+(2): retail's load order in the declarations (tag, player, actor, projection, active, aim, aim flag) 1118
// (5195 B; the home counts 16 but the tie leaves the network flag after it); the `byte *` walk 1132 (home still 17),
// with the late `active_index` 1095 (5176 B, first +0x8b, aligned 194), with retail's load order 1151; the indexed
// marker 785 (5212 B, aligned 209); + the clip's ignore index named and the axis copied ahead of the angles 783 (5212
// B, aligned 179, stack-masked 151); + both marker-call arguments named in retail's call order 960 (5212 B, aligned
// 167, stack-masked 139, register-masked 53); + the `long *` slot walk 1107 (aligned 174); + the marker select as a
// `bool` 1030 with the slot walk (5225 B) and 1041 without (both first +0x1: the flag takes a byte home, so retail's
// `sete` / `test` is a register value, not a local).
// On that 960 form, the target clear: as one ternary condition 1112 (first +0x13d; both arms materialise with `sete` /
// `setne`), chained 1107 (5192 B); the positive `||` 1103 (5193 B, aligned 156); a `valid` flag 1128 (5225 B, +0x1)
// and a `clear` flag 1038 (+0x1), each with a byte home; two clears as separate statements 960 (register-masked 51,
// the store order is retail's); the negated `||` 957 (5212 B, first +0x13d, aligned 151, stack-masked 138,
// register-masked 51 in 37 hunks), the best aligned lead; on (1)+(2) alone the ternary 924.
// What that lead still differs in, registers masked: the mode read, the average's scale operands, the marker select's
// `sete`, the origin copy's store schedule, the parent slot walk, the rotation block's order, the barrel fraction's
// register, the has-motion products and the damage stores. The mode read stays first: its retail rows need the `== 4`
// test on this function's own widened local, which only a copy of 0x138880 taking the mode gives (a twin of an
// existing function, not a form to keep). Body unchanged.
// M3 lane 13 r232 (H2M_FAST with 0x1055b0, 0x101fb0, 0x103e60, 0xb7930, 0x293130, 0x1fddd0, 0x11d000, 0x138880,
// 0xfd980, 0x146320, 0x1ecf50 and 0xa7d50, MATCH each run; control 845 at 5200/5212 B, 1199/1198 instructions,
// aligned exact / stack-masked / register-masked 561 / 237 / 113). Retail makes both argument calls of the marker
// lookup, and of the clip, before any push, as an inline helper taking those values as arguments would. Forms: the
// marker lookup through a file-local forceinline four-argument wrapper of 0xb8d30 (a one-caller helper, diagnostic)
// 1113 (5197 B); the marker select as `!(... == marker_index)` 845 (same code); the has-motion projection passed
// straight to vector3f_scale with no `along` local 835 (5212 B, but 1209 instructions and aligned 567 / 243 / 121:
// positional only, not kept); the spread as `(high - low) * fraction + low` 845, the low and high blends as
// `edge * (1.0f - scale) + low * scale` 845, the spread block through a file-local inline helper taking the barrel
// fraction as a parameter (diagnostic) 845 (the same code each: the fraction load stays below the selects); the
// synchronized point brace-initialised with three zeros 1159. Body unchanged.
// AC722. At 845 the frame is 0x1e9c, with the no-driver reload from +0x14 and separate dual and tracer bytes.
// Including the original unit in the walk 1170, reading the final fields after that walk 1149. unit_get_current_weapon
// and unit_action_pool_hand_weapon_get 845 each. With the first, driver_index by active index 1123, by value 845,
// all selected fields by index 1043. actor_moving_get, named seat and holder fields 845 each, two object_get
// owner reads 1110, named seat with a single rejection 843. Last driver or original unit by index or pointer 996
// each, separate no-driver arm 1112, driver result with single tracer and rejection stores 1110.
// unit_weapon_in_slot, weapon_get_owner_unit_index, weapon_get_102e10 or object_get for the new object 734 each.
// NOT kept: 5197 B, further from 5212, with the same extra reload. weapon_inventory_unit_get 1159, mark player
// via object_get 1110. With vector3f_add_scaled the owner getter gives 840, slot 980, named rejection 838 (seven points).
// Single aim rejection 1144, excluding type one first 1032, scale result passed into vector3d_from_points3d 845.
// Separate point sum 1095, vector sum via vector3f_add 1176 (retail's three multiplies but result at +0x1c4),
// component loop 1140, scale_particle_vector_2b 845.
// On the complete frame with indexed markers, early axis and named marker and clip inputs, vector3f_add_scaled
// 787, suppression from the widened mode 914, early fraction and owner and node store order 1049, selection
// local to the multi-marker arm 859, target first and event store order 835. On 835 the inherited dot in
// j,k,i order gives 1107, plus basis_dot_xzy on the projection 1127. Testing the holder and advancing through
// its link gives 701 at 5212 B (three trailing int3), first +0x170, ECX and EDX setup for 0x101b10 reversed.
// Both 0x24c adds and the actor in EDX now agree. Selection still emits jne in place of sete, test and je.
// On 701, owner index first on both paths and unit after geometry 702. On 702, chained factors 1048, single
// admission expression 702, preset selection 830 (sete, test and je with the retail frame), widened slot 700
// (5216 B, frame back to 0x1e9c and actor at +0x18). The 830 form has 1146 aligned instructions out of 1198.
// In-place vector3f_add on 701 gives 1079, on 830 gives 778 (whole average loop agrees, 1150 aligned).
// On 830, basis_dot_xzy on the first or both dots 1089/1088, function_x84d9e8 on both rotations 1119.
// NOT kept: order of active index, axis, target and stores, one-use inputs, repeated indexing, local flags
// and new field pointer are match-only. Direct mode test diagnostic only. Each lead held as a patch.
// Kept (AC r722, machine 3 review): the primary test reads the slot through unit_weapon_view_get and
// unit_weapon_in_slot, the shared form matched code uses, 845 -> 734 (5197 B); the 845 trials above predate it.
// AC731. The 0x1e9c frame still has the no-driver reload at +0x14 and tracer at +0x1b instead of +0x12.
// NOT kept: bit_vector_test on the nine barrel tests or all twelve dword tests 731 each. Only the header loads
// at 0x10522f, 0x105272 and 0x105295 improve. Three points fall short of the eight required.
// WEAPON_UNIT_GET at the mark and object_header_get for the sync parent 734 each. unit_has_index_1fc
// with two clears or one 849 each, function_101f20 for inventory 1220 (one extra call in all three).
// object_get_or_null for mark, placement, driver loop or unit 1108/925/1097/1084. The unit lookup keeps the actor in
// EDI but adds a null test. bit_vector_set on the event 734. event_mode_sends 1148 restores the mode movsx
// but still tests mode 2. With one tracer store, one rejection and active_index after projection, 1145
// (frame 0x1e98, actor in EDX, dual and tracer at +0x11, first +0xbc). The moved declaration is match-only.
// Marker sum in place through vector3f_add 1112 (all three multiplies agree), real_point3d_set 846,
// copy_point_28f8d0 for the seed or function_28f500 for the reciprocal 734 each. function_2922b5 both turns 846.
// Normalizing the function_11d000 result and using function_1d3fc1 for up 734 each. basis_dot_xzy on motion
// alone 846, dot3f_kij on both dots 888. point_offset_along_vector on motion or speed 1046/980, flock_add_direction
// on speed 980. subtract_points3f or the speed scale passed to vector3f_add 734 each, full projection through
// dot3f, vector3f_scale, subtract_points3f and vector3f_add 840. scaled_difference3f 845, function_1d24a3 on both sums 734.
// interpolate_linear for the three angle blends or the new object's factor 734 each, timed_effect_interpolate 977.
// At 734 the frame is 0x1e9c. The actor reload at the no-driver join and separate dual and tracer bytes remain.
// With the shared slot test, unit_weapon_view_get and TAG_GET on the links 734, walking the current record
// with unit_weapon_view_get or object_get 843 each. Combined aim permission with actor_moving_get 1149.
// Typed barrel counts and second entry, tracer fields, real_bounds, interpolate_real, bit_vector_set on both
// flags, bit_vector_test on projection and object_get for the effect owner 734 each. One object_header_get
// for type and seat 734, with one rejection 1109. Testing mode 5 for creation 1174 (match only).
// Typed projectile with WEAPON_GET or object_header_get, projectile tag via TAG_GET, aim record alone,
// embedded in s_weapon_unit or also using that unit for both owners 734 each. function_c7100 leaves a call,
// retaining the initial fields 1114, fetching all fields afterwards 1170 (frame 0x1e98, first +0x75).
// function_28f998 for the average gives the three in-place multiplies, 1112 with or without function_28f9e1,
// scale alone 734. Both turns via function_293133 or function_29c9ee 1014/977, marker up as direct input 1187.
// function_292220 or function_28e774 on velocity 734 each, function_294240 for the correction 980.
// function_11d580 with both outputs or just the perpendicular 1066/1078 (match only, dot grouping).
// One tracer reset, one typed rejection and the active index after projection with function_28f998 give
// 1132 (0x1e98, first +0x13d, actor kept in EDX). With function_293133 or function_29c9ee 1147/1150.
// NOT kept: the active index declaration moved, which requires a byte match.
// Both sides have 1198 instructions. The probe is four bytes over. The unlinked path reloads the actor.
// The first word store after the event clear goes to +0x22 instead of +0x7c.
// With the shared slot test, permission from the holder 1114, with the typed walk 1112, with final fields
// 1159 (all 0x1e98 but tracer at +0x13). Actor result then holder veto 952, link cursor 1145, veto
// inside the walk 1156, permission by arm 1150, link first at the join 1108, late link result 1149.
// Holder permission with a single target clear 1164, a single tracer reset 1109, both 1160.
// The reset restores the shared byte at +0x12, but the unit index stays at +0x58 instead of +0x3c.
// Transform pointer 734, word turn flag 824, typed turn byte and delay word 734, signed remainder 734,
// direct word product 846. Location pointer 845, typed event with material constructor or index 845/845,
// owner from g_440564 on the raw or typed event 998/998. Mean by record 1170, chosen record pointer
// 1170, outer or both walks by record 1165/1220, marker result by arm 1102.
// Selection predicate as in 0x1d8f50 1131 (sete, test, je at 0x1044ea), on the held frame with
// function_28f998 1126 (first +0x13d), with named call inputs 1159.
// Saving the first typed link too 1085 (both 0x24c adds still missing). Marker name alone 1108.
// NOT kept: one-caller helper, moved declaration, field pointer and one-use inputs.
// Creation from the network flag with function_138880 or widened mode 1181/1177, flags derived from
// the signed kind 1144, kind in the synchronization guard 1149. function_272af3 for the correction 980,
// bit_vector_test and bit_vector_set on all dword shift tests and masked writes 731.
// NOT kept: the same three header loads improve, below the eight-point threshold. Held as a patch.
// The probe still reserves 0x1e9c instead of 0x1e98. The unlinked path reloads the actor into ECX.
// Actor state from the upper half of the dword 1132, short via DATUM 734. Unit headers via DATUM,
// object_header_get or moving_object_get, in_inventory, seat via DATUM and new object headers via DATUM 734 each.
// Named barrel flags 12 and 13, short kind, offset array, spacing fields and six-bit event code 734 each.
// 0x1063b5 reads a dword and 0x104833 takes a word. Separate s_projectile_target with short or long
// source entry 734 each. projectile_set_target leaves a call with either source, 1166 (aligned frame 0x1eb4).
// Adding function_0bfe20 as in 0xa0c50 gives 1172.
// function_0bfe20 on the tracer alone 845 (extra movaps in the projection), on all four writes 734.
// On inherited speed, platform projection or both, dot_product2d on i,j 985/1083/972, dot_product2d_stepwise
// 989/1097/1017, function_184441 749/734/749, dot_product2d on j,k 1132/968/1104.
// scale_vector_by_double on mean, inherited speed, projection or correction 1118/916/1122/1143.
// All four double scales also raised 0x1a4c00 to 19 in preview.
// function_11d580 with only the parallel output 1071 (extra call and different dot grouping).
// M3 lane 5 r333 (fast screen with 0x1055b0, 0x101fb0 and 0xfd980 MATCH; control 734 at 5197 B), earlier forms
// re-measured on the 734 body: the player flag set directly (`player_controlled = player_index != NONE;`) 1143
// (5185 B, first +0x75); markers read by index with no marker pointer 1099 (retail's 5212 B, first +0x1); the
// tracer set by one test (`== 0.0f || counter++ >= limit`) 1114; the actor's rejected target cleared once under
// one negated test 734 (same score, main's two clears kept); the player flag, one tracer test and one clear
// together 1109 (5185 B). Body unchanged.
// m3 lane 5 r336 (fast screen, same peers, control 734). The unit's actor read declared after the type flag:
// the actor stays in a register across the unlinked path (no reload), and the frame becomes retail's 0x1e98
// with the opening rows matching up to +0x8b, but 829 (5189 B: the dual and synchronize bytes take +0x11/+0x10
// against retail's +0x12/+0x11 and the unit index stays at +0x5c against +0x3c); with the aim flag also
// declared ahead of it 830. The actor read after the type lookup but before the flag 734 (same code), the type
// lookup first 734 (same code). The marker selection as a named bool under the count and bit tests 734 (same
// code), on the 829 form 829. Body unchanged.
// m3 lane 1 r259 (fast screen with 0x1055b0, 0x101fb0 and 0xfd980 MATCH; control 734 at 5197 B). The unit index's
// NONE declared first (a constant moved earlier) 734 (same code); the unit index as one conditional definition 744 (5189
// B); the item flag and the unit index read through a second weapon lookup 1181 (5213 B); the special marker declared just before its random pick 749 (5212 B, first +0x1); the
// synchronized point zeroed member by member 1169 (5193 B). Body unchanged.
// M3 lane 5 r347 (full check): a form that matches byte for byte (5212 B, nothing else moved) was measured. It is not
// in this file yet, because it needs one-use locals whose number decides the stack slots (the marker in turn, the
// second barrel, the parent object, the game mode); without any one of them 35 rows differ, all of them slots. What
// that form shows of retail's code: the unit index comes from weapon_get_owner_unit_index; the average is summed with
// vector3f_add; the walk to the aiming driver reads +0x24c of the unit it holds at each step; the target is cleared
// unless its type is 1, or 0 with a value at +0x1fc; the tracer's count is reset in the arm that sets the flag; the
// speed limit adds the scaled forward vector in one step; the damage event's defaults are stored in 0xd6660's order;
// 0x101b10 takes the weapon first and 0x1a4c00 the point before the direction. Body unchanged at 734.
// @retail 0x104150
void __stdcall function_104150(long weapon_index, short barrel_index)
{
    s_weapon *weapon = WEAPON_GET(weapon_index);
    s_weapon_barrel *barrel = &weapon->barrels[barrel_index];
    s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
    byte *barrel_definition = (byte *)&definition->barrels[barrel_index];
    long unit_index = NONE;
    if (weapon->item_flags & 1) unit_index = weapon->unit_index;
    long owner_index = function_101fb0(weapon_index);
    dword seed = (dword)weapon_index;
    long special_marker = NONE;
    bool create_projectile = true;
    bool network_projectile = false;
    bool synchronize = false;
    short projectile_code = NONE;
    bool dual = function_101690(weapon_index);
    real scale = function_d1490(unit_index, weapon_index);
    long synchronized_target = NONE;
    short synchronized_node = NONE;
    point3f synchronized_point = { 0.0f };
    if (TEST_FIELD_BIT(definition->flag27)) scale = dual ? 1.0f : 0.0f;
    long mode = g_4e6948->mode;
    if (mode >= 4 && mode <= 5)
    {
        switch (WEAPON_SHORT_AT(barrel_definition, 0x34))
        {
        case 1:
            break;
        case 2:
            synchronize = true;
            break;
        default:
            synchronize = true;
            network_projectile = true;
            create_projectile = !function_138880();
            break;
        }
    }
    s_object_marker markers[64];
    short marker_count = function_b8d30(function_101ec0(weapon_index),
        function_101b10(barrel_index, weapon_index), markers, 64, false);
    if (!marker_count) marker_count = 1;
    if (!WEAPON_BIT_AT(barrel_definition, 0, 3)) marker_count = 1;
    point3f average;
    if (WEAPON_BIT_AT(barrel_definition, 0, 8))
    {
        average = *g_468788;
        for (short i = 0; i < marker_count; ++i)
        {
            point3f const *pos = &markers[i].matrix.position;
            average.x = pos->x + average.x;
            average.y = pos->y + average.y;
            average.z = pos->z + average.z;
        }
        vector3f_scale((vector3f *)&average, 1.0f / (real)marker_count, (vector3f *)&average);
    }
    if (WEAPON_BYTE_AT(barrel, 4) & 0x20)
    {
        special_marker = (long)_random(&seed, NULL, 0) % marker_count;
    }
    long projectile_tag = WEAPON_LONG_AT(barrel_definition, 0x90);
    if (projectile_tag != NONE && owner_index != NONE)
    {
        long player_index = WEAPON_LONG_AT(WEAPON_GET(owner_index), 0x13c);
        if (player_index != NONE)
        {
            u_weapon_mark_code code;
            code.type = WEAPON_BYTE_AT(g_4e3b44[projectile_tag & 0xffff].bytes, 0x128);
            projectile_code = function_15cca0(player_index, code.raw & 0x3f);
        }
    }
    vector3f repeated_direction;
    for (short marker_index = 0; marker_index < marker_count; ++marker_index)
    {
        vector3f motion = *g_4687a4;
        vector3f unit_velocity;
        bool has_motion = false;
        real inherited_speed = 0.0f;
        real spread = 0.0f;
        real actor_speed = 0.0f;
        bool player_controlled = false;
        if (marker_count > 1 && WEAPON_BIT_AT(barrel_definition, 0, 12) &&
            WEAPON_BYTE_AT(barrel, 0x2e) % marker_count != marker_index) continue;
        s_object_marker const *marker = &markers[marker_index];
        point3f origin = marker->matrix.position;
        vector3f direction = marker->matrix.forward;
        s_entry_pair target = { NONE, NONE };
        if (!(TEST_FIELD_BIT(((s_weapon_barrel_definition *)barrel_definition)->flag6)) && unit_index != NONE)
        {
            byte *unit = (byte *)WEAPON_GET(unit_index);
            if (!TEST_FIELD_BIT(((s_weapon_bits_102540 *)unit)->flag10a_2))
            {
                long active_index = unit_index;
                long player_index = WEAPON_LONG_AT(unit, 0x13c);
                long actor_index = WEAPON_LONG_AT(unit, 0x12c);
                s_entry_pair *aim = (s_entry_pair *)(unit + 0x1c8);
                s_unit_definition const *unit_tag = (s_unit_definition const *)g_4e3b44[WEAPON_LONG_AT(unit, 0) & 0xffff].bytes;
                bool project = (bool)((unit_tag->unit.flags >> 3) & 1);
                bool use_aim = true;
                if (player_index != NONE) player_controlled = true;
                long parent = WEAPON_LONG_AT(unit, 0x24c);
                while (parent != NONE)
                {
                    active_index = parent;
                    byte *parent_bytes = (byte *)WEAPON_GET(parent);
                    actor_index = WEAPON_LONG_AT(parent_bytes, 0x12c);
                    player_index = WEAPON_LONG_AT(parent_bytes, 0x13c);
                    aim = (s_entry_pair *)(parent_bytes + 0x1c8);
                    parent = WEAPON_LONG_AT(parent_bytes, 0x24c);
                }
                if (actor_index != NONE && WEAPON_SHORT_AT(g_4f55f0->data + (actor_index & 0xffff) * 0x888, 0x6fe) == 4)
                    use_aim = false;
                if (WEAPON_LONG_AT(unit, 0x24c) != NONE) use_aim = false;
                function_c8290(active_index, &origin, &direction, &motion,
                    player_index != NONE ? (real *)(barrel_definition + 0x7c) : NULL, project, use_aim, true);
                has_motion = function_109e00(active_index, &unit_velocity, true);
                inherited_speed = dot3f(&motion, &direction);
                if (inherited_speed < 0.0f) inherited_speed = 0.0f;
                if (WEAPON_BIT_AT(barrel_definition, 0, 3))
                {
                    origin = marker->matrix.position;
                    point3f center, clipped;
                    function_cafc0(unit_index, &center);
                    if (function_16a7c0(&center, &origin, function_baf40(unit_index), NONE, &clipped)) origin = clipped;
                }
                if (player_index != NONE)
                {
                    bool primary = unit_weapon_in_slot(unit_weapon_view_get(unit_index), unit_weapon_view_get(unit_index)->current_weapon_index) == weapon_index;
                    if ((WEAPON_BYTE_AT(barrel_definition, 0) & 1) && aim->object_index != NONE &&
                        WEAPON_REAL_AT(aim, 0x1c) > 0.0f)
                    {
                        if (!(function_106400(weapon_index, true) && barrel_index == 1 && !function_106320(aim)))
                            { target.object_index = aim->object_index; target.entry_index = aim->entry_index; }
                    }
                    else if (WEAPON_BIT_AT(barrel_definition, 0, 13) && weapon->object_index_194 != NONE)
                    {
                        target.object_index = weapon->object_index_194;
                        target.entry_index = weapon->entry_177;
                    }
                    else function_1a4c00(player_index, aim, primary, &direction, &origin);
                }
                else if (actor_index != NONE)
                {
                    bool aimed;
                    if (WEAPON_BIT_AT(barrel_definition, 0, 8))
                        aimed = function_1fddd0(actor_index, &average, &direction, &actor_speed, &spread, &target.object_index);
                    else
                        aimed = function_1fddd0(actor_index, &origin, &direction, &actor_speed, &spread, &target.object_index);
                    if (WEAPON_BIT_AT(barrel_definition, 0, 13) && target.object_index != NONE)
                    {
                        byte *header = (byte *)g_4e0300->data + (target.object_index & 0xffff) * 12;
                        long type = header[3];
                        if (type == 0)
                        {
                            if (WEAPON_SHORT_AT(WEAPON_GET(target.object_index), 0x1fc) == NONE)
                                target.object_index = target.entry_index = NONE;
                        }
                        else if (type != 1)
                            target.object_index = target.entry_index = NONE;
                    }
                    if (!aimed) continue;
                }
            }
        }
        if ((WEAPON_BYTE_AT(barrel, 4) & 0x20) && marker_index == special_marker)
        {
            real lower = WEAPON_REAL_AT(barrel_definition, 0x40) * 0.01745329238474369f;
            real upper = WEAPON_REAL_AT(barrel_definition, 0x44) * 0.01745329238474369f;
            real angle = function_259d0(&seed, NULL, 0, lower, upper);
            real turn = function_259d0(&seed, NULL, 0, 0.0f, 6.2831854820251465f);
            vector3f axis = marker->matrix.up;
            rotate_vector_170d70(&axis, &direction, (real)sin(turn), (real)cos(turn));
            rotate_vector_170d70(&direction, &axis, (real)sin(angle), (real)cos(angle));
        }
        long projectile_index;
        short projectile_count;
        if (barrel_index == 0 && WEAPON_SHORT_AT(weapon, 0x1a2) > 0)
        {
            projectile_index = WEAPON_LONG_AT(definition->barrels, 0x17c);
            projectile_count = WEAPON_SHORT_AT(barrel_definition, 0x6a) * WEAPON_SHORT_AT(weapon, 0x1a2);
            WEAPON_SHORT_AT(weapon, 0x1a2) = 0;
        }
        else
        {
            projectile_index = WEAPON_LONG_AT(barrel_definition, 0x90);
            projectile_count = WEAPON_SHORT_AT(barrel_definition, 0x6a);
        }
        word delayed = (word)WEAPON_SHORT_AT(barrel, 0x2c);
        if (delayed > 0) { projectile_count = (short)(projectile_count * (delayed + 1)); WEAPON_SHORT_AT(barrel, 0x2c) = 0; }
        if (projectile_index != NONE)
        {
            long projectile_owner_index = function_101fb0(weapon_index);
            for (short i = 0; i < projectile_count; ++i)
            {
                bool tracer = false;
                s_effect_owner owner;
                if (projectile_owner_index != NONE)
                {
                    byte *owner_obj = (byte *)WEAPON_GET(projectile_owner_index);
                    owner.unknown0 = WEAPON_LONG_AT(owner_obj, 0x13c);
                    owner.unknown4 = projectile_owner_index;
                    owner.unknown8 = WEAPON_SHORT_AT(owner_obj, 0x138);
                }
                else
                {
                    owner.unknown0 = NONE;
                    owner.unknown4 = NONE;
                    owner.unknown8 = NONE;
                }
                s_weapon_projectile_creation creation;
                function_b7930(&creation, projectile_index, projectile_owner_index, &owner);
                creation.position = origin;
                creation.forward = direction;
                if (player_controlled) creation.flags |= 4;
                /* retail: a barrel whose +0x10 is zero always fires a tracer; otherwise the
                   signed shot counter at +0xe counts up to the definition's +0x2e */
                if (WEAPON_REAL_AT(barrel, 0x10) == 0.0f) tracer = true;
                else if (WEAPON_SHORT_AT(barrel, 0xe)++ >= WEAPON_SHORT_AT(barrel_definition, 0x2e)) tracer = true;
                if (tracer) WEAPON_SHORT_AT(barrel, 0xe) = 0;
                if (spread == 0.0f)
                {
                    real low = WEAPON_REAL_AT(barrel_definition, 0x5c) == 0.0f ?
                        WEAPON_REAL_AT(barrel_definition, 0x74) : WEAPON_REAL_AT(barrel_definition, 0x5c);
                    real high = WEAPON_REAL_AT(barrel_definition, 0x60) == 0.0f ?
                        WEAPON_REAL_AT(barrel_definition, 0x78) : WEAPON_REAL_AT(barrel_definition, 0x60);
                    low = low * scale + WEAPON_REAL_AT(barrel_definition, 0x74) * (1.0f - scale);
                    high = high * scale + WEAPON_REAL_AT(barrel_definition, 0x78) * (1.0f - scale);
                    spread = low + (high - low) * WEAPON_REAL_AT(barrel, 0x1c);
                }
                if (!(WEAPON_BIT_AT(barrel_definition, 0, 5) && TEST_FIELD_BIT(((s_weapon_bits_102540 *)weapon)->flag16e_6)))
                {
                    real minimum = WEAPON_REAL_AT(barrel_definition, 0x58) * scale +
                        WEAPON_REAL_AT(barrel_definition, 0x70) * (1.0f - scale);
                    random_vector_in_cone(&g_4e7408->unknown0, &creation.forward, minimum, spread, &creation.forward);
                }
                if (WEAPON_BIT_AT(barrel_definition, 0, 7))
                {
                    if (!i) repeated_direction = creation.forward;
                    else creation.forward = repeated_direction;
                }
                function_11d000(&creation.forward, &creation.up);
                normalize_inline(&creation.up);
                function_1055b0(&creation.forward, &creation.up, i, WEAPON_SHORT_AT(barrel_definition, 0x68),
                    WEAPON_REAL_AT(barrel_definition, 0x6c), projectile_count);
                vector3f_scale(&creation.forward, inherited_speed, &creation.linear_velocity);
                if (has_motion)
                {
                    real along = dot3f(&creation.forward, &unit_velocity);
                    vector3f parallel, perpendicular;
                    vector3f_scale(&creation.forward, along, &parallel);
                    vector3d_from_points3d((point3f *)&parallel, (point3f *)&unit_velocity, &perpendicular);
                    vector3f_add(&creation.linear_velocity, &perpendicular, &creation.linear_velocity);
                }
                if (actor_speed > 0.0f)
                {
                    real speed = WEAPON_REAL_AT(g_4e3b44[WEAPON_LONG_AT(barrel_definition, 0x90) & 0xffff].bytes, 0x17c);
                    real desired = actor_speed;
                    if (speed > desired)
                    {
                        vector3f delta;
                        vector3f_scale(&creation.forward, desired - speed, &delta);
                        vector3f_add(&creation.linear_velocity, &delta, &creation.linear_velocity);
                    }
                }
                if (create_projectile)
                {
                    long index = function_b7b40(&creation);
                    if (index != NONE)
                    {
                        byte *projectile = (byte *)WEAPON_GET(index);
                        WEAPON_REAL_AT(projectile, 0x188) = (1.0f - scale) + WEAPON_REAL_AT(barrel_definition, 0x64) * scale;
                        WEAPON_SHORT_AT(projectile, 0x1a8) = projectile_code;
                        if (actor_speed > 0) WEAPON_LONG_AT(projectile, 0x12c) |= 0x100;
                        *(s_entry_pair *)((byte *)WEAPON_GET(index) + 0x144) = target;
                        if (!tracer) bit_vector_set((dword *)((byte *)WEAPON_GET(index) + 0x12c), 1, false);
                        if (network_projectile) function_a7870(index);
                        WEAPON_LONG_AT(projectile, 0x1a4) = weapon->definition_index;
                        function_fa100(index);
                        byte *projectile_tag_bytes = g_4e3b44[WEAPON_LONG_AT(projectile, 0) & 0xffff].bytes;
                        if (synchronize && WEAPON_SHORT_AT(barrel_definition, 0x34) == 2 && WEAPON_BIT_AT(projectile, 0x12c, 11) &&
                            WEAPON_BIT_AT(projectile_tag_bytes, 0xbc, 5) && WEAPON_BIT_AT(projectile, 0x12c, 13))
                        {
                            long parent_index = WEAPON_LONG_AT(projectile, 0x150);
                            if (WEAPON_LONG_AT(WEAPON_GET(parent_index), 0xd4) != NONE)
                            {
                                long node_count = 0;
                                transform4x3f *matrices = function_b8c00(parent_index, &node_count);
                                short node = WEAPON_SHORT_AT(projectile, 0x154);
                                if (node >= 0 && node < node_count)
                                {
                                    point3f point;
                                    transform4x3f inverse;
                                    function_b9dd0(index, &point);
                                    function_141590(&matrices[node], &inverse);
                                    transform4x3f_apply_point(&inverse, &point, &synchronized_point);
                                    synchronized_target = parent_index;
                                    synchronized_node = node;
                                }
                            }
                        }
                    }
                }
            }
        }
        if (g_4e6948->mode != 4)
        {
            long damage_tag = WEAPON_LONG_AT(barrel_definition, 0x98);
            if (damage_tag != NONE)
            {
                byte damage[0x88];
                memset(damage, 0, sizeof(damage));
                WEAPON_LONG_AT(damage, 0) = damage_tag;
                WEAPON_LONG_AT(damage, 4) |= 8;
                WEAPON_LONG_AT(damage, 8) = WEAPON_LONG_AT(damage, 0xc) = NONE;
                WEAPON_SHORT_AT(damage, 0x10) = NONE;
                WEAPON_LONG_AT(damage, 0x14) = NONE;
                WEAPON_LONG_AT(damage, 0x18) = unit_index;
                WEAPON_LONG_AT(damage, 0x1c) = NONE;
                WEAPON_SHORT_AT(damage, 0x20) = NONE;
                WEAPON_SHORT_AT(damage, 0x22) = g_4686c4;
                *(point3f *)(damage + 0x24) = origin;
                *(point3f *)(damage + 0x30) = origin;
                WEAPON_REAL_AT(damage, 0x54) = WEAPON_REAL_AT(damage, 0x58) = WEAPON_REAL_AT(damage, 0x5c) = 1.0f;
                *(vector3f *)(damage + 0x6c) = direction;
                WEAPON_SHORT_AT(damage, 0x7c) = g_47d8e0;
                WEAPON_SHORT_AT(damage, 0x7e) = NONE;
                damage[0x84] = barrel_definition[0x88] & 0x3f;
                object_get_root_location(weapon_index, (s_location *)(damage + 0x1c));
                if (unit_index != NONE) object_get_damage_owner(unit_index, (s_damage_owner *)(damage + 8));
                function_d6c80((s_type_1e6529 *)damage, unit_index);
            }
        }
    }
    if (synchronize) function_a7d50(weapon_index, barrel_index,
        synchronized_target, synchronized_node, &synchronized_point);
}

// @retail 0xfd980
void __stdcall function_fd980(long weapon_index)
{
    long const *index_reference = &weapon_index;
    s_weapon *weapon = WEAPON_GET(weapon_index);
    s_weapon *const *weapon_reference = &weapon;
    s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
    for (long i = 0; i < definition->barrel_count; ++i)
    {
        s_weapon_barrel *barrel = &weapon->barrels[i];
        if (*(byte *)((byte *)barrel + 4) & 2)
        {
            function_104150(*index_reference, (short)i);
            *(byte *)((byte *)barrel + 4) &= 0xfd;
        }
    }
    struct s_flag_view { word enabled : 1; word other : 15; };
    s_flag_view *flag = (s_flag_view *)((byte *)*weapon_reference + 0x16c);
    flag->enabled = false;
}

#include "object_iterator.h"

// @retail 0xfd910
void function_fd910()
{
    struct
    {
        s_weapon *weapon;
        s_type_f1af8e iterator;
    } state;
    state.iterator.signature = 0x86868686;
    state.iterator.type_mask = 4;
    state.iterator.flags = 2;
    state.iterator.index = 0;
    state.iterator.object_index = NONE;
    while ((state.weapon = (s_weapon *)function_baeb0(&state.iterator)) != NULL)
        if (WEAPON_BYTE_AT(state.weapon, 0x16c) & 1)
            function_fd980(state.iterator.object_index);
}
