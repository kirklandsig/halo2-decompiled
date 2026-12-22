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
long function_101b10(long weapon_index, long barrel_index)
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
	long marker_name = function_101b10(weapon_index, barrel_index);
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
        long marker_name = function_101b10(weapon_index, barrel_index);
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
bool function_1a4c00(long player_index, s_entry_pair *pair, bool primary, point3f *point, vector3f *direction);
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

/* fires one barrel of a weapon: for each marker that fires this shot it takes the aim from the unit's player or actor,
   creates the barrel's projectiles there and applies the barrel's own damage */
// @retail 0x104150
void __stdcall function_104150(long weapon_index, short barrel_index)
{
    s_weapon *weapon = WEAPON_GET(weapon_index);
    s_weapon_barrel *barrel = &weapon->barrels[barrel_index];
    s_weapon_definition *definition = WEAPON_DEFINITION(weapon);
    byte *barrel_definition = (byte *)&definition->barrels[barrel_index];
    long unit_index = weapon_get_owner_unit_index(weapon_index);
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
    long marker_name = function_101b10(weapon_index, barrel_index);
    long marker_object_index = function_101ec0(weapon_index);
    short marker_count = function_b8d30(marker_object_index, marker_name, markers, 64, false);
    if (!marker_count) marker_count = 1;
    if (!WEAPON_BIT_AT(barrel_definition, 0, 3)) marker_count = 1;
    point3f average;
    if (WEAPON_BIT_AT(barrel_definition, 0, 8))
    {
        average = *g_468788;
        for (short i = 0; i < marker_count; ++i)
        {
            point3f const *pos = &markers[i].matrix.position;
            vector3f_add((vector3f const *)pos, (vector3f const *)&average, (vector3f *)&average);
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
        byte const *owner = (byte const *)WEAPON_GET(owner_index);
        if (WEAPON_LONG_AT(owner, 0x13c) != NONE)
        {
            byte const *projectile_definition = g_4e3b44[projectile_tag & 0xffff].bytes;
            u_weapon_mark_code code;
            code.type = WEAPON_BYTE_AT(projectile_definition, 0x128);
            projectile_code = function_15cca0(WEAPON_LONG_AT(owner, 0x13c), code.raw & 0x3f);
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
        /* bit 12: the shots take the markers in turn */
        bool selected = true;
        if (marker_count > 1 && WEAPON_BIT_AT(barrel_definition, 0, 12))
        {
            long next_marker = WEAPON_BYTE_AT(barrel, 0x2e) % marker_count;
            selected = next_marker == marker_index;
        }
        if (!selected) continue;
        s_entry_pair target;
        target.object_index = NONE;
        target.entry_index = NONE;
        point3f origin = markers[marker_index].matrix.position;
        vector3f direction = markers[marker_index].matrix.forward;
        if (!(TEST_FIELD_BIT(((s_weapon_barrel_definition *)barrel_definition)->flag6)) && unit_index != NONE)
        {
            byte *unit = (byte *)WEAPON_GET(unit_index);
            if (!TEST_FIELD_BIT(((s_weapon_bits_102540 *)unit)->flag10a_2))
            {
                long player_index = WEAPON_LONG_AT(unit, 0x13c);
                long actor_index = WEAPON_LONG_AT(unit, 0x12c);
                s_entry_pair *aim = (s_entry_pair *)(unit + 0x1c8);
                s_unit_definition const *unit_tag = (s_unit_definition const *)g_4e3b44[WEAPON_LONG_AT(unit, 0) & 0xffff].bytes;
                bool project = (bool)((unit_tag->unit.flags >> 3) & 1);
                long active_index = unit_index;
                bool use_aim = true;
                if (player_index != NONE) player_controlled = true;
                /* a unit with a driver (+0x24c) is aimed by that driver */
                byte *holder = unit;
                long const *parent = (long const *)(unit + 0x24c);
                while (WEAPON_LONG_AT(holder, 0x24c) != NONE)
                {
                    active_index = *parent;
                    holder = (byte *)WEAPON_GET(active_index);
                    actor_index = WEAPON_LONG_AT(holder, 0x12c);
                    player_index = WEAPON_LONG_AT(holder, 0x13c);
                    aim = (s_entry_pair *)(holder + 0x1c8);
                    parent = (long const *)(holder + 0x24c);
                }
                if (actor_index != NONE)
                {
                    bool combat_state_four = WEAPON_SHORT_AT(g_4f55f0->data + (actor_index & 0xffff) * 0x888, 0x6fe) == 4;
                    if (combat_state_four) use_aim = false;
                }
                if (WEAPON_LONG_AT(unit, 0x24c) != NONE) use_aim = false;
                function_c8290(active_index, &origin, &direction, &motion,
                    player_index != NONE ? (real *)(barrel_definition + 0x7c) : NULL, project, use_aim, true);
                has_motion = function_109e00(active_index, &unit_velocity, true);
                inherited_speed = dot3f(&motion, &direction);
                if (inherited_speed < 0.0f) inherited_speed = 0.0f;
                if (WEAPON_BIT_AT(barrel_definition, 0, 3))
                {
                    origin = markers[marker_index].matrix.position;
                    point3f center, clipped;
                    function_cafc0(unit_index, &center);
                    long ignore_index = function_baf40(unit_index);
                    if (function_16a7c0(&center, &origin, ignore_index, NONE, &clipped)) origin = clipped;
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
                    else function_1a4c00(player_index, aim, primary, &origin, &direction);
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
                        if (!((type == 0 && WEAPON_SHORT_AT(WEAPON_GET(target.object_index), 0x1fc) != NONE) || type == 1))
                        {
                            target.object_index = NONE;
                            target.entry_index = NONE;
                        }
                    }
                    if (!aimed) continue;
                }
            }
        }
        if ((WEAPON_BYTE_AT(barrel, 4) & 0x20) && marker_index == special_marker)
        {
            vector3f axis = markers[marker_index].matrix.up;
            real lower = WEAPON_REAL_AT(barrel_definition, 0x40) * 0.01745329238474369f;
            real upper = WEAPON_REAL_AT(barrel_definition, 0x44) * 0.01745329238474369f;
            real angle = function_259d0(&seed, NULL, 0, lower, upper);
            real turn = function_259d0(&seed, NULL, 0, 0.0f, 6.2831854820251465f);
            rotate_vector_170d70(&axis, &direction, (real)sin(turn), (real)cos(turn));
            rotate_vector_170d70(&direction, &axis, (real)sin(angle), (real)cos(angle));
        }
        long projectile_index;
        short projectile_count;
        if (barrel_index == 0 && WEAPON_SHORT_AT(weapon, 0x1a2) > 0)
        {
            byte const *second_barrel = (byte const *)&definition->barrels[1];
            projectile_index = WEAPON_LONG_AT(second_barrel, 0x90);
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
                    owner.unknown4 = projectile_owner_index;
                    owner.unknown0 = WEAPON_LONG_AT(owner_obj, 0x13c);
                    owner.unknown8 = WEAPON_SHORT_AT(owner_obj, 0x138);
                }
                else
                {
                    owner.unknown4 = NONE;
                    owner.unknown0 = NONE;
                    owner.unknown8 = NONE;
                }
                s_weapon_projectile_creation creation;
                function_b7930(&creation, projectile_index, projectile_owner_index, &owner);
                creation.position = origin;
                creation.forward = direction;
                if (player_controlled) creation.flags |= 4;
                /* retail: a barrel whose +0x10 is zero always fires a tracer; otherwise the
                   signed shot counter at +0xe counts up to the definition's +0x2e */
                if (WEAPON_REAL_AT(barrel, 0x10) == 0.0f ||
                    WEAPON_SHORT_AT(barrel, 0xe)++ >= WEAPON_SHORT_AT(barrel_definition, 0x2e))
                {
                    tracer = true;
                    WEAPON_SHORT_AT(barrel, 0xe) = 0;
                }
                if (spread == 0.0f)
                {
                    real fraction = WEAPON_REAL_AT(barrel, 0x1c);
                    real low = WEAPON_REAL_AT(barrel_definition, 0x5c) == 0.0f ?
                        WEAPON_REAL_AT(barrel_definition, 0x74) : WEAPON_REAL_AT(barrel_definition, 0x5c);
                    real high = WEAPON_REAL_AT(barrel_definition, 0x60) == 0.0f ?
                        WEAPON_REAL_AT(barrel_definition, 0x78) : WEAPON_REAL_AT(barrel_definition, 0x60);
                    low = low * scale + WEAPON_REAL_AT(barrel_definition, 0x74) * (1.0f - scale);
                    high = high * scale + WEAPON_REAL_AT(barrel_definition, 0x78) * (1.0f - scale);
                    spread = low + (high - low) * fraction;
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
                    vector3f parallel, perpendicular;
                    vector3f_scale(&creation.forward, dot3f(&creation.forward, &unit_velocity), &parallel);
                    vector3d_from_points3d((point3f *)&parallel, (point3f *)&unit_velocity, &perpendicular);
                    vector3f_add(&creation.linear_velocity, &perpendicular, &creation.linear_velocity);
                }
                if (actor_speed > 0.0f)
                {
                    byte const *projectile_definition = g_4e3b44[WEAPON_LONG_AT(barrel_definition, 0x90) & 0xffff].bytes;
                    if (WEAPON_REAL_AT(projectile_definition, 0x17c) > actor_speed)
                        vector3f_add_scaled(&creation.linear_velocity, &creation.forward,
                            actor_speed - WEAPON_REAL_AT(projectile_definition, 0x17c), &creation.linear_velocity);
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
                            byte const *parent_object = (byte const *)WEAPON_GET(parent_index);
                            if (WEAPON_LONG_AT(parent_object, 0xd4) != NONE)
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
                                    synchronized_node = node;
                                    synchronized_target = parent_index;
                                }
                            }
                        }
                    }
                }
            }
        }
        long game_mode = g_4e6948->mode;
        if (game_mode != 4)
        {
            long damage_tag = WEAPON_LONG_AT(barrel_definition, 0x98);
            if (damage_tag != NONE)
            {
                /* the damage event: 0xd6660's defaults, expanded here in retail, then what the barrel sets */
                byte damage[0x88];
                memset(damage, 0, sizeof(damage));
                WEAPON_LONG_AT(damage, 0) = damage_tag;
                WEAPON_SHORT_AT(damage, 0x7c) = g_47d8e0;
                WEAPON_LONG_AT(damage, 0xc) = NONE;
                WEAPON_LONG_AT(damage, 8) = NONE;
                WEAPON_SHORT_AT(damage, 0x10) = NONE;
                WEAPON_LONG_AT(damage, 0x14) = NONE;
                WEAPON_LONG_AT(damage, 0x1c) = NONE;
                WEAPON_SHORT_AT(damage, 0x20) = NONE;
                WEAPON_SHORT_AT(damage, 0x22) = g_4686c4;
                WEAPON_REAL_AT(damage, 0x58) = 1.0f;
                WEAPON_REAL_AT(damage, 0x5c) = 1.0f;
                WEAPON_SHORT_AT(damage, 0x7e) = NONE;
                WEAPON_LONG_AT(damage, 4) |= 8;
                WEAPON_REAL_AT(damage, 0x54) = 1.0f;
                *(point3f *)(damage + 0x24) = origin;
                *(point3f *)(damage + 0x30) = origin;
                *(vector3f *)(damage + 0x6c) = direction;
                WEAPON_LONG_AT(damage, 0x18) = unit_index;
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
