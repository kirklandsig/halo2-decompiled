// @flags /O2 /Gr
/* HS_EVALUATION.CPP: the script runtime's evaluation side (the /O2 /Gr
   half; hs_scheduler.cpp has the rest): formatting a value of each type as
   text, returning a value to the frame below, popping a frame, and waking a
   sleeping thread */

#include "base_definitions.h"
#include "globals.h"
#include "hs.h"
#include "hs_scheduler.h"
#include <string.h>
#include "simulation_objects.h"

/* ---- value formatters: each writes a value of one type as text ---- */

/* the names of an enum type's values */
struct s_hs_enum_names
{
	long count;
	const char * const *names;
};

/* the enum types' name tables, starting at 0x445858 with one {count, names}
   pair per enum type from _hs_type_game_difficulty on */
extern const char * const g_hs_game_difficulty_names[4] = { "easy", "normal", "heroic", "legendary" };
extern const char * const g_hs_team_names[16] =
{
	"default", "player", "human", "covenant", "flood", "sentinel", "heretic", "prophet",
	"unused8", "unused9", "unused10", "unused11", "unused12", "unused13", "unused14", "unused15"
};
extern char const g_455b40[];
static const char * const g_hs_actor_type_names[20] =
{
	"elite", "jackal", "grunt", "hunter", "engineer", "assassin",
	"player", "marine", "crew", "combat_form", "infection_form", "carrier_form",
	"monitor", "sentinel", "none", "mounted_weapon", "brute", g_455b40,
	"bugger", "juggernaut"
};
static const char * const g_hs_hud_corner_names[6] = { "top_left", "top_right", "bottom_left", "bottom_right", "center", 0 };
static const char * const g_hs_model_state_names[5] = { "standard", "minor damage", "medium damage", "major damage", "destroyed" };
static const char * const g_hs_network_event_names[6] = { "verbose", "status", "message", "warning", "error", "critical" };

__declspec(align(8)) s_hs_enum_names const g_445858[6] =
{
	{ 4, g_hs_game_difficulty_names },
	{ 16, g_hs_team_names },
	{ 20, g_hs_actor_type_names },
	{ 6, g_hs_hud_corner_names },
	{ 5, g_hs_model_state_names },
	{ 6, g_hs_network_event_names }
};

// @retail 0x208cc0
void __stdcall hs_boolean_format(long type, bool value, char *buffer, long maximum_count)
{
	if (value)
	{
		strncpy(buffer, "true", maximum_count);
	}
	else
	{
		strncpy(buffer, "false", maximum_count);
	}
	buffer[maximum_count - 1] = 0;
}

// Called through t_hs_value_formatter, which passes every value as a long: the
// real arrives as its bits (on x86 the same stack slot; elsewhere a float
// parameter would be read from another register).
// @retail 0x208d10
void __stdcall hs_real_format(long type, long value, char *buffer, long maximum_count)
{
	string_format_bounded(buffer, maximum_count, "%f", (double)*(real *)&value);
}

// @retail 0x208d40
void __stdcall hs_short_integer_format(long type, short value, char *buffer, long maximum_count)
{
	string_format_bounded(buffer, maximum_count, "%d", (long)value);
}

// @retail 0x208d70
void __stdcall hs_long_integer_format(long type, long value, char *buffer, long maximum_count)
{
	string_format_bounded(buffer, maximum_count, "%ld", value);
}

// @retail 0x208da0
void __stdcall hs_string_format(long type, const char *value, char *buffer, long maximum_count)
{
	strncpy(buffer, value, maximum_count);
	buffer[maximum_count - 1] = 0;
}

/* writes the name of an enum type's value */
// @retail 0x208dd0
void __stdcall hs_enum_format(short type, short value, char *buffer, long maximum_count)
{
	strncpy(buffer, g_445858[type - _hs_type_game_difficulty].names[value], maximum_count);
	buffer[maximum_count - 1] = 0;
}

typedef void (__stdcall *t_hs_value_formatter)(long, long, char *, long);

/* retail's value formatter table (indexed by type) at the entries of
   _hs_type_boolean to _hs_type_string, and of _hs_type_game_difficulty to
   _hs_type_network_event */
t_hs_value_formatter g_hs_primitive_value_formatters[5] =
{
	(t_hs_value_formatter)hs_boolean_format,
	(t_hs_value_formatter)hs_real_format,
	(t_hs_value_formatter)hs_short_integer_format,
	(t_hs_value_formatter)hs_long_integer_format,
	(t_hs_value_formatter)hs_string_format,
};

t_hs_value_formatter g_hs_enum_value_formatters[6] =
{
	(t_hs_value_formatter)hs_enum_format,
	(t_hs_value_formatter)hs_enum_format,
	(t_hs_value_formatter)hs_enum_format,
	(t_hs_value_formatter)hs_enum_format,
	(t_hs_value_formatter)hs_enum_format,
	(t_hs_value_formatter)hs_enum_format,
};

/* ---- returning values ---- */

/* converts a value of one type to another; indexed
   [wanted type * k_hs_type_count + returned type] */
typedef long (__stdcall *t_hs_type_cast_proc)(long value);

s_record_pool *g_4f9384;
extern s_hs_builtin_signature const g_44b098;
extern s_hs_builtin_signature const g_44b0a8;
extern s_hs_builtin_signature const g_44b0b8;
extern s_hs_builtin_signature const g_44b0c8;
extern s_hs_builtin_signature const g_44b0d8;
extern s_hs_builtin_signature const g_44b0e8;
extern s_hs_builtin_signature const g_44b0f8;
extern s_hs_builtin_signature const g_44b108;
extern s_hs_builtin_signature const g_44b118;
extern s_hs_builtin_signature const g_44b128;
extern s_hs_builtin_signature const g_44b138;
extern s_hs_builtin_signature const g_44b148;
extern s_hs_builtin_signature const g_44b158;
extern s_hs_builtin_signature const g_44b168;
extern s_hs_builtin_signature const g_44b178;
extern s_hs_builtin_signature const g_44b188;
extern s_hs_builtin_signature const g_44b198;
extern s_hs_builtin_signature const g_44b1a8;
extern s_hs_builtin_signature const g_44b1b8;
extern s_hs_builtin_signature const g_44b1c8;
extern s_hs_builtin_signature const g_44b1d8;
extern s_hs_builtin_signature const g_44b1e8;
extern s_hs_builtin_signature const g_44b1f8;
extern s_hs_builtin_signature const g_44b208;
extern s_hs_builtin_signature const g_44b218;
extern s_hs_builtin_signature const g_44b228;
extern s_hs_builtin_signature const g_44b23c;
extern s_hs_builtin_signature const g_44b254;
extern s_hs_builtin_signature const g_44b268;
extern s_hs_builtin_signature const g_44b278;
extern s_hs_builtin_signature const g_44b28c;
extern s_hs_builtin_signature const g_44b2a0;
extern s_hs_builtin_signature const g_44b2b4;
extern s_hs_builtin_signature const g_44b2c8;
extern s_hs_builtin_signature const g_44b2dc;
extern s_hs_builtin_signature const g_44b2f0;
extern s_hs_builtin_signature const g_44b304;
extern s_hs_builtin_signature const g_44b318;
extern s_hs_builtin_signature const g_44b32c;
extern s_hs_builtin_signature const g_44b340;
extern s_hs_builtin_signature const g_44b354;
extern s_hs_builtin_signature const g_44b368;
extern s_hs_builtin_signature const g_44b380;
extern s_hs_builtin_signature const g_44b394;
extern s_hs_builtin_signature const g_44b3a8;
extern s_hs_builtin_signature const g_44b3bc;
extern s_hs_builtin_signature const g_44b3d0;
extern s_hs_builtin_signature const g_44b3e4;
extern s_hs_builtin_signature const g_44b3f8;
extern s_hs_builtin_signature const g_44b40c;
extern s_hs_builtin_signature const g_44b420;
extern s_hs_builtin_signature const g_44b434;
extern s_hs_builtin_signature const g_44b448;
extern s_hs_builtin_signature const g_44b45c;
extern s_hs_builtin_signature const g_44b470;
extern s_hs_builtin_signature const g_44b480;
extern s_hs_builtin_signature const g_44b494;
extern s_hs_builtin_signature const g_44b4a8;
extern s_hs_builtin_signature const g_44b4bc;
extern s_hs_builtin_signature const g_44b4d0;
extern s_hs_builtin_signature const g_44b4e4;
extern s_hs_builtin_signature const g_44b4fc;
extern s_hs_builtin_signature const g_44b510;
extern s_hs_builtin_signature const g_44b524;
extern s_hs_builtin_signature const g_44b538;
extern s_hs_builtin_signature const g_44b54c;
extern s_hs_builtin_signature const g_44b560;
extern s_hs_builtin_signature const g_44b574;
extern s_hs_builtin_signature const g_44b588;
extern s_hs_builtin_signature const g_44b598;
extern s_hs_builtin_signature const g_44b5ac;
extern s_hs_builtin_signature const g_44b5c0;
extern s_hs_builtin_signature const g_44b5d8;
extern s_hs_builtin_signature const g_44b5ec;
extern s_hs_builtin_signature const g_44b600;
extern s_hs_builtin_signature const g_44b618;
extern s_hs_builtin_signature const g_44b62c;
extern s_hs_builtin_signature const g_44b640;
extern s_hs_builtin_signature const g_44b658;
extern s_hs_builtin_signature const g_44b66c;
extern s_hs_builtin_signature const g_44b684;
extern s_hs_builtin_signature const g_44b698;
extern s_hs_builtin_signature const g_44b6ac;
extern s_hs_builtin_signature const g_44b6c0;
extern s_hs_builtin_signature const g_44b6d4;
extern s_hs_builtin_signature const g_44b6ec;
extern s_hs_builtin_signature const g_44b700;
extern s_hs_builtin_signature const g_44b714;
extern s_hs_builtin_signature const g_44b724;
extern s_hs_builtin_signature const g_44b734;
extern s_hs_builtin_signature const g_44b744;
extern s_hs_builtin_signature const g_44b758;
extern s_hs_builtin_signature const g_44b76c;
extern s_hs_builtin_signature const g_44b780;
extern s_hs_builtin_signature const g_44b794;
extern s_hs_builtin_signature const g_44b7a8;
extern s_hs_builtin_signature const g_44b7bc;
extern s_hs_builtin_signature const g_44b7d8;
extern s_hs_builtin_signature const g_44b7f4;
extern s_hs_builtin_signature const g_44b80c;
extern s_hs_builtin_signature const g_44b820;
extern s_hs_builtin_signature const g_44b834;
extern s_hs_builtin_signature const g_44b848;
extern s_hs_builtin_signature const g_44b85c;
extern s_hs_builtin_signature const g_44b870;
extern s_hs_builtin_signature const g_44b884;
extern s_hs_builtin_signature const g_44b898;
extern s_hs_builtin_signature const g_44b8ac;
extern s_hs_builtin_signature const g_44b8c0;
extern s_hs_builtin_signature const g_44b8d4;
extern s_hs_builtin_signature const g_44b8e8;
extern s_hs_builtin_signature const g_44b900;
extern s_hs_builtin_signature const g_44b918;
extern s_hs_builtin_signature const g_44b930;
extern s_hs_builtin_signature const g_44b948;
extern s_hs_builtin_signature const g_44b95c;
extern s_hs_builtin_signature const g_44b970;
extern s_hs_builtin_signature const g_44b980;
extern s_hs_builtin_signature const g_44b998;
extern s_hs_builtin_signature const g_44b9ac;
extern s_hs_builtin_signature const g_44b9c0;
extern s_hs_builtin_signature const g_44b9d0;
extern s_hs_builtin_signature const g_44b9e0;
extern s_hs_builtin_signature const g_44b9f4;
extern s_hs_builtin_signature const g_44ba04;
extern s_hs_builtin_signature const g_44ba18;
extern s_hs_builtin_signature const g_44ba2c;
extern s_hs_builtin_signature const g_44ba3c;
extern s_hs_builtin_signature const g_44ba50;
extern s_hs_builtin_signature const g_44ba68;
extern s_hs_builtin_signature const g_44ba7c;
extern s_hs_builtin_signature const g_44ba8c;
extern s_hs_builtin_signature const g_44baa0;
extern s_hs_builtin_signature const g_44bab0;
extern s_hs_builtin_signature const g_44bac0;
extern s_hs_builtin_signature const g_44bad0;
extern s_hs_builtin_signature const g_44bae0;
extern s_hs_builtin_signature const g_44baf4;
extern s_hs_builtin_signature const g_44bb04;
extern s_hs_builtin_signature const g_44bb18;
extern s_hs_builtin_signature const g_44bb2c;
extern s_hs_builtin_signature const g_44bb40;
extern s_hs_builtin_signature const g_44bb54;
extern s_hs_builtin_signature const g_44bb68;
extern s_hs_builtin_signature const g_44bb7c;
extern s_hs_builtin_signature const g_44bb94;
extern s_hs_builtin_signature const g_44bba4;
extern s_hs_builtin_signature const g_44bbbc;
extern s_hs_builtin_signature const g_44bbcc;
extern s_hs_builtin_signature const g_44bbdc;
extern s_hs_builtin_signature const g_44bbec;
extern s_hs_builtin_signature const g_44bc04;
extern s_hs_builtin_signature const g_44bc14;
extern s_hs_builtin_signature const g_44bc28;
extern s_hs_builtin_signature const g_44bc38;
extern s_hs_builtin_signature const g_44bc50;
extern s_hs_builtin_signature const g_44bc60;
extern s_hs_builtin_signature const g_44bc78;
extern s_hs_builtin_signature const g_44bc88;
extern s_hs_builtin_signature const g_44bc9c;
extern s_hs_builtin_signature const g_44bcac;
extern s_hs_builtin_signature const g_44bcc8;
extern s_hs_builtin_signature const g_44bcd8;
extern s_hs_builtin_signature const g_44bcf0;
extern s_hs_builtin_signature const g_44bd00;
extern s_hs_builtin_signature const g_44bd14;
extern s_hs_builtin_signature const g_44bd24;
extern s_hs_builtin_signature const g_44bd38;
extern s_hs_builtin_signature const g_44bd48;
extern s_hs_builtin_signature const g_44bd5c;
extern s_hs_builtin_signature const g_44bd6c;
extern s_hs_builtin_signature const g_44bd80;
extern s_hs_builtin_signature const g_44bd90;
extern s_hs_builtin_signature const g_44bda4;
extern s_hs_builtin_signature const g_44bdb8;
extern s_hs_builtin_signature const g_44bdcc;
extern s_hs_builtin_signature const g_44bde0;
extern s_hs_builtin_signature const g_44bdf4;
extern s_hs_builtin_signature const g_44be08;
extern s_hs_builtin_signature const g_44be1c;
extern s_hs_builtin_signature const g_44be30;
extern s_hs_builtin_signature const g_44be48;
extern s_hs_builtin_signature const g_44be60;
extern s_hs_builtin_signature const g_44be78;
extern s_hs_builtin_signature const g_44be8c;
extern s_hs_builtin_signature const g_44bea4;
extern s_hs_builtin_signature const g_44bebc;
extern s_hs_builtin_signature const g_44bed4;
extern s_hs_builtin_signature const g_44beec;
extern s_hs_builtin_signature const g_44bf04;
extern s_hs_builtin_signature const g_44bf18;
extern s_hs_builtin_signature const g_44bf2c;
extern s_hs_builtin_signature const g_44bf40;
extern s_hs_builtin_signature const g_44bf54;
extern s_hs_builtin_signature const g_44bf6c;
extern s_hs_builtin_signature const g_44bf80;
extern s_hs_builtin_signature const g_44bf94;
extern s_hs_builtin_signature const g_44bfa8;
extern s_hs_builtin_signature const g_44bfbc;
extern s_hs_builtin_signature const g_44bfd0;
extern s_hs_builtin_signature const g_44bfe4;
extern s_hs_builtin_signature const g_44bff8;
extern s_hs_builtin_signature const g_44c010;
extern s_hs_builtin_signature const g_44c028;
extern s_hs_builtin_signature const g_44c044;
extern s_hs_builtin_signature const g_44c060;
extern s_hs_builtin_signature const g_44c078;
extern s_hs_builtin_signature const g_44c094;
extern s_hs_builtin_signature const g_44c0a8;
extern s_hs_builtin_signature const g_44c0bc;
extern s_hs_builtin_signature const g_44c0d0;
extern s_hs_builtin_signature const g_44c0e4;
extern s_hs_builtin_signature const g_44c0f8;
extern s_hs_builtin_signature const g_44c10c;
extern s_hs_builtin_signature const g_44c120;
extern s_hs_builtin_signature const g_44c134;
extern s_hs_builtin_signature const g_44c148;
extern s_hs_builtin_signature const g_44c160;
extern s_hs_builtin_signature const g_44c174;
extern s_hs_builtin_signature const g_44c188;
extern s_hs_builtin_signature const g_44c19c;
extern s_hs_builtin_signature const g_44c1b4;
extern s_hs_builtin_signature const g_44c1c8;
extern s_hs_builtin_signature const g_44c1dc;
extern s_hs_builtin_signature const g_44c1f4;
extern s_hs_builtin_signature const g_44c20c;
extern s_hs_builtin_signature const g_44c220;
extern s_hs_builtin_signature const g_44c234;
extern s_hs_builtin_signature const g_44c248;
extern s_hs_builtin_signature const g_44c260;
extern s_hs_builtin_signature const g_44c278;
extern s_hs_builtin_signature const g_44c290;
extern s_hs_builtin_signature const g_44c2a8;
extern s_hs_builtin_signature const g_44c2c0;
extern s_hs_builtin_signature const g_44c2d4;
extern s_hs_builtin_signature const g_44c2e8;
extern s_hs_builtin_signature const g_44c2f8;
extern s_hs_builtin_signature const g_44c30c;
extern s_hs_builtin_signature const g_44c320;
extern s_hs_builtin_signature const g_44c334;
extern s_hs_builtin_signature const g_44c348;
extern s_hs_builtin_signature const g_44c35c;
extern s_hs_builtin_signature const g_44c370;
extern s_hs_builtin_signature const g_44c384;
extern s_hs_builtin_signature const g_44c398;
extern s_hs_builtin_signature const g_44c3ac;
extern s_hs_builtin_signature const g_44c3c0;
extern s_hs_builtin_signature const g_44c3d4;
extern s_hs_builtin_signature const g_44c3e8;
extern s_hs_builtin_signature const g_44c3fc;
extern s_hs_builtin_signature const g_44c410;
extern s_hs_builtin_signature const g_44c428;
extern s_hs_builtin_signature const g_44c440;
extern s_hs_builtin_signature const g_44c454;
extern s_hs_builtin_signature const g_44c468;
extern s_hs_builtin_signature const g_44c47c;
extern s_hs_builtin_signature const g_44c490;
extern s_hs_builtin_signature const g_44c4a4;
extern s_hs_builtin_signature const g_44c4b8;
extern s_hs_builtin_signature const g_44c4cc;
extern s_hs_builtin_signature const g_44c4e0;
extern s_hs_builtin_signature const g_44c4f8;
extern s_hs_builtin_signature const g_44c50c;
extern s_hs_builtin_signature const g_44c520;
extern s_hs_builtin_signature const g_44c534;
extern s_hs_builtin_signature const g_44c548;
extern s_hs_builtin_signature const g_44c55c;
extern s_hs_builtin_signature const g_44c574;
extern s_hs_builtin_signature const g_44c588;
extern s_hs_builtin_signature const g_44c5a4;
extern s_hs_builtin_signature const g_44c5c0;
extern s_hs_builtin_signature const g_44c5d0;
extern s_hs_builtin_signature const g_44c5e0;
extern s_hs_builtin_signature const g_44c5f0;
extern s_hs_builtin_signature const g_44c600;
extern s_hs_builtin_signature const g_44c614;
extern s_hs_builtin_signature const g_44c628;
extern s_hs_builtin_signature const g_44c638;
extern s_hs_builtin_signature const g_44c64c;
extern s_hs_builtin_signature const g_44c660;
extern s_hs_builtin_signature const g_44c670;
extern s_hs_builtin_signature const g_44c684;
extern s_hs_builtin_signature const g_44c698;
extern s_hs_builtin_signature const g_44c6a8;
extern s_hs_builtin_signature const g_44c6bc;
extern s_hs_builtin_signature const g_44c6d0;
extern s_hs_builtin_signature const g_44c6e4;
extern s_hs_builtin_signature const g_44c6f8;
extern s_hs_builtin_signature const g_44c70c;
extern s_hs_builtin_signature const g_44c720;
extern s_hs_builtin_signature const g_44c734;
extern s_hs_builtin_signature const g_44c748;
extern s_hs_builtin_signature const g_44c75c;
extern s_hs_builtin_signature const g_44c770;
extern s_hs_builtin_signature const g_44c784;
extern s_hs_builtin_signature const g_44c798;
extern s_hs_builtin_signature const g_44c7ac;
extern s_hs_builtin_signature const g_44c7c0;
extern s_hs_builtin_signature const g_44c7d4;
extern s_hs_builtin_signature const g_44c7e4;
extern s_hs_builtin_signature const g_44c7f8;
extern s_hs_builtin_signature const g_44c80c;
extern s_hs_builtin_signature const g_44c81c;
extern s_hs_builtin_signature const g_44c830;
extern s_hs_builtin_signature const g_44c844;
extern s_hs_builtin_signature const g_44c858;
extern s_hs_builtin_signature const g_44c86c;
extern s_hs_builtin_signature const g_44c880;
extern s_hs_builtin_signature const g_44c894;
extern s_hs_builtin_signature const g_44c8a8;
extern s_hs_builtin_signature const g_44c8bc;
extern s_hs_builtin_signature const g_44c8d0;
extern s_hs_builtin_signature const g_44c8e4;
extern s_hs_builtin_signature const g_44c8f8;
extern s_hs_builtin_signature const g_44c90c;
extern s_hs_builtin_signature const g_44c920;
extern s_hs_builtin_signature const g_44c934;
extern s_hs_builtin_signature const g_44c948;
extern s_hs_builtin_signature const g_44c95c;
extern s_hs_builtin_signature const g_44c970;
extern s_hs_builtin_signature const g_44c984;
extern s_hs_builtin_signature const g_44c994;
extern s_hs_builtin_signature const g_44c9a8;
extern s_hs_builtin_signature const g_44c9bc;
extern s_hs_builtin_signature const g_44c9d0;
extern s_hs_builtin_signature const g_44c9e4;
extern s_hs_builtin_signature const g_44c9f8;
extern s_hs_builtin_signature const g_44ca0c;
extern s_hs_builtin_signature const g_44ca20;
extern s_hs_builtin_signature const g_44ca34;
extern s_hs_builtin_signature const g_44ca48;
extern s_hs_builtin_signature const g_44ca5c;
extern s_hs_builtin_signature const g_44ca70;
extern s_hs_builtin_signature const g_44ca84;
extern s_hs_builtin_signature const g_44ca98;
extern s_hs_builtin_signature const g_44caac;
extern s_hs_builtin_signature const g_44cac0;
extern s_hs_builtin_signature const g_44cad4;
extern s_hs_builtin_signature const g_44cae4;
extern s_hs_builtin_signature const g_44caf4;
extern s_hs_builtin_signature const g_44cb08;
extern s_hs_builtin_signature const g_44cb1c;
extern s_hs_builtin_signature const g_44cb34;
extern s_hs_builtin_signature const g_44cb48;
extern s_hs_builtin_signature const g_44cb60;
extern s_hs_builtin_signature const g_44cb74;
extern s_hs_builtin_signature const g_44cb8c;
extern s_hs_builtin_signature const g_44cba0;
extern s_hs_builtin_signature const g_44cbb4;
extern s_hs_builtin_signature const g_44cbc8;
extern s_hs_builtin_signature const g_44cbdc;
extern s_hs_builtin_signature const g_44cbf0;
extern s_hs_builtin_signature const g_44cc04;
extern s_hs_builtin_signature const g_44cc18;
extern s_hs_builtin_signature const g_44cc2c;
extern s_hs_builtin_signature const g_44cc40;
extern s_hs_builtin_signature const g_44cc54;
extern s_hs_builtin_signature const g_44cc68;
extern s_hs_builtin_signature const g_44cc78;
extern s_hs_builtin_signature const g_44cc8c;
extern s_hs_builtin_signature const g_44cca0;
extern s_hs_builtin_signature const g_44ccb4;
extern s_hs_builtin_signature const g_44ccc8;
extern s_hs_builtin_signature const g_44cce0;
extern s_hs_builtin_signature const g_44ccf8;
extern s_hs_builtin_signature const g_44cd14;
extern s_hs_builtin_signature const g_44cd28;
extern s_hs_builtin_signature const g_44cd3c;
extern s_hs_builtin_signature const g_44cd50;
extern s_hs_builtin_signature const g_44cd68;
extern s_hs_builtin_signature const g_44cd80;
extern s_hs_builtin_signature const g_44cd94;
extern s_hs_builtin_signature const g_44cda8;
extern s_hs_builtin_signature const g_44cdbc;
extern s_hs_builtin_signature const g_44cdd0;
extern s_hs_builtin_signature const g_44cde4;
extern s_hs_builtin_signature const g_44cdf8;
extern s_hs_builtin_signature const g_44ce0c;
extern s_hs_builtin_signature const g_44ce20;
extern s_hs_builtin_signature const g_44ce34;
extern s_hs_builtin_signature const g_44ce48;
extern s_hs_builtin_signature const g_44ce5c;
extern s_hs_builtin_signature const g_44ce74;
extern s_hs_builtin_signature const g_44ce88;
extern s_hs_builtin_signature const g_44ce9c;
extern s_hs_builtin_signature const g_44ceb0;
extern s_hs_builtin_signature const g_44cec4;
extern s_hs_builtin_signature const g_44ced8;
extern s_hs_builtin_signature const g_44cef0;
extern s_hs_builtin_signature const g_44cf04;
extern s_hs_builtin_signature const g_44cf18;
extern s_hs_builtin_signature const g_44cf2c;
extern s_hs_builtin_signature const g_44cf3c;
extern s_hs_builtin_signature const g_44cf50;
extern s_hs_builtin_signature const g_44cf64;
extern s_hs_builtin_signature const g_44cf78;
extern s_hs_builtin_signature const g_44cf8c;
extern s_hs_builtin_signature const g_44cfa0;
extern s_hs_builtin_signature const g_44cfb4;
extern s_hs_builtin_signature const g_44cfc8;
extern s_hs_builtin_signature const g_44cfdc;
extern s_hs_builtin_signature const g_44cff0;
extern s_hs_builtin_signature const g_44d008;
extern s_hs_builtin_signature const g_44d01c;
extern s_hs_builtin_signature const g_44d030;
extern s_hs_builtin_signature const g_44d044;
extern s_hs_builtin_signature const g_44d058;
extern s_hs_builtin_signature const g_44d06c;
extern s_hs_builtin_signature const g_44d080;
extern s_hs_builtin_signature const g_44d094;
extern s_hs_builtin_signature const g_44d0a8;
extern s_hs_builtin_signature const g_44d0bc;
extern s_hs_builtin_signature const g_44d0d0;
extern s_hs_builtin_signature const g_44d0e4;
extern s_hs_builtin_signature const g_44d0fc;
extern s_hs_builtin_signature const g_44d110;
extern s_hs_builtin_signature const g_44d128;
extern s_hs_builtin_signature const g_44d138;
extern s_hs_builtin_signature const g_44d14c;
extern s_hs_builtin_signature const g_44d160;
extern s_hs_builtin_signature const g_44d174;
extern s_hs_builtin_signature const g_44d188;
extern s_hs_builtin_signature const g_44d19c;
extern s_hs_builtin_signature const g_44d1b0;
extern s_hs_builtin_signature const g_44d1c4;
extern s_hs_builtin_signature const g_44d1d8;
extern s_hs_builtin_signature const g_44d1ec;
extern s_hs_builtin_signature const g_44d200;
extern s_hs_builtin_signature const g_44d218;
extern s_hs_builtin_signature const g_44d22c;
extern s_hs_builtin_signature const g_44d244;
extern s_hs_builtin_signature const g_44d25c;
extern s_hs_builtin_signature const g_44d274;
extern s_hs_builtin_signature const g_44d28c;
extern s_hs_builtin_signature const g_44d29c;
extern s_hs_builtin_signature const g_44d2b0;
extern s_hs_builtin_signature const g_44d2c4;
extern s_hs_builtin_signature const g_44d2d8;
extern s_hs_builtin_signature const g_44d2ec;
extern s_hs_builtin_signature const g_44d300;
extern s_hs_builtin_signature const g_44d314;
extern s_hs_builtin_signature const g_44d328;
extern s_hs_builtin_signature const g_44d33c;
extern s_hs_builtin_signature const g_44d350;
extern s_hs_builtin_signature const g_44d364;
extern s_hs_builtin_signature const g_44d378;
extern s_hs_builtin_signature const g_44d38c;
extern s_hs_builtin_signature const g_44d3a0;
extern s_hs_builtin_signature const g_44d3b4;
extern s_hs_builtin_signature const g_44d3c8;
extern s_hs_builtin_signature const g_44d3dc;
extern s_hs_builtin_signature const g_44d3f0;
extern s_hs_builtin_signature const g_44d408;
extern s_hs_builtin_signature const g_44d41c;
extern s_hs_builtin_signature const g_44d434;
extern s_hs_builtin_signature const g_44d450;
extern s_hs_builtin_signature const g_44d464;
extern s_hs_builtin_signature const g_44d478;
extern s_hs_builtin_signature const g_44d48c;
extern s_hs_builtin_signature const g_44d49c;
extern s_hs_builtin_signature const g_44d4ac;
extern s_hs_builtin_signature const g_44d4c0;
extern s_hs_builtin_signature const g_44d4d4;
extern s_hs_builtin_signature const g_44d4f4;
extern s_hs_builtin_signature const g_44d504;
extern s_hs_builtin_signature const g_44d514;
extern s_hs_builtin_signature const g_44d528;
extern s_hs_builtin_signature const g_44d53c;
extern s_hs_builtin_signature const g_44d550;
extern s_hs_builtin_signature const g_44d560;
extern s_hs_builtin_signature const g_44d570;
extern s_hs_builtin_signature const g_44d584;
extern s_hs_builtin_signature const g_44d598;
extern s_hs_builtin_signature const g_44d5a8;
extern s_hs_builtin_signature const g_44d5b8;
extern s_hs_builtin_signature const g_44d5cc;
extern s_hs_builtin_signature const g_44d5e0;
extern s_hs_builtin_signature const g_44d5f0;
extern s_hs_builtin_signature const g_44d600;
extern s_hs_builtin_signature const g_44d614;
extern s_hs_builtin_signature const g_44d624;
extern s_hs_builtin_signature const g_44d634;
extern s_hs_builtin_signature const g_44d644;
extern s_hs_builtin_signature const g_44d654;
extern s_hs_builtin_signature const g_44d664;
extern s_hs_builtin_signature const g_44d674;
extern s_hs_builtin_signature const g_44d684;
extern s_hs_builtin_signature const g_44d694;
extern s_hs_builtin_signature const g_44d6a4;
extern s_hs_builtin_signature const g_44d6b4;
extern s_hs_builtin_signature const g_44d6c4;
extern s_hs_builtin_signature const g_44d6d4;
extern s_hs_builtin_signature const g_44d6e4;
extern s_hs_builtin_signature const g_44d6f4;
extern s_hs_builtin_signature const g_44d704;
extern s_hs_builtin_signature const g_44d714;
extern s_hs_builtin_signature const g_44d724;
extern s_hs_builtin_signature const g_44d734;
extern s_hs_builtin_signature const g_44d744;
extern s_hs_builtin_signature const g_44d754;
extern s_hs_builtin_signature const g_44d764;
extern s_hs_builtin_signature const g_44d774;
extern s_hs_builtin_signature const g_44d784;
extern s_hs_builtin_signature const g_44d794;
extern s_hs_builtin_signature const g_44d7a4;
extern s_hs_builtin_signature const g_44d7b4;
extern s_hs_builtin_signature const g_44d7c4;
extern s_hs_builtin_signature const g_44d7d8;
extern s_hs_builtin_signature const g_44d7e8;
extern s_hs_builtin_signature const g_44d7fc;
extern s_hs_builtin_signature const g_44d810;
extern s_hs_builtin_signature const g_44d820;
extern s_hs_builtin_signature const g_44d834;
extern s_hs_builtin_signature const g_44d844;
extern s_hs_builtin_signature const g_44d854;
extern s_hs_builtin_signature const g_44d86c;
extern s_hs_builtin_signature const g_44d888;
extern s_hs_builtin_signature const g_44d89c;
extern s_hs_builtin_signature const g_44d8b0;
extern s_hs_builtin_signature const g_44d8c4;
extern s_hs_builtin_signature const g_44d8d8;
extern s_hs_builtin_signature const g_44d8e8;
extern s_hs_builtin_signature const g_44d8f8;
extern s_hs_builtin_signature const g_44d90c;
extern s_hs_builtin_signature const g_44d920;
extern s_hs_builtin_signature const g_44d934;
extern s_hs_builtin_signature const g_44d948;
extern s_hs_builtin_signature const g_44d95c;
extern s_hs_builtin_signature const g_44d970;
extern s_hs_builtin_signature const g_44d984;
extern s_hs_builtin_signature const g_44d998;
extern s_hs_builtin_signature const g_44d9b0;
extern s_hs_builtin_signature const g_44d9c0;
extern s_hs_builtin_signature const g_44d9d0;
extern s_hs_builtin_signature const g_44d9e0;
extern s_hs_builtin_signature const g_44d9f0;
extern s_hs_builtin_signature const g_44da00;
extern s_hs_builtin_signature const g_44da10;
extern s_hs_builtin_signature const g_44da20;
extern s_hs_builtin_signature const g_44da30;
extern s_hs_builtin_signature const g_44da44;
extern s_hs_builtin_signature const g_44da54;
extern s_hs_builtin_signature const g_44da64;
extern s_hs_builtin_signature const g_44da74;
extern s_hs_builtin_signature const g_44da88;
extern s_hs_builtin_signature const g_44da9c;
extern s_hs_builtin_signature const g_44dab0;
extern s_hs_builtin_signature const g_44dac4;
extern s_hs_builtin_signature const g_44dad8;
extern s_hs_builtin_signature const g_44daec;
extern s_hs_builtin_signature const g_44dafc;
extern s_hs_builtin_signature const g_44db0c;
extern s_hs_builtin_signature const g_44db20;
extern s_hs_builtin_signature const g_44db38;
extern s_hs_builtin_signature const g_44db50;
extern s_hs_builtin_signature const g_44db60;
extern s_hs_builtin_signature const g_44db70;
extern s_hs_builtin_signature const g_44db80;
extern s_hs_builtin_signature const g_44db90;
extern s_hs_builtin_signature const g_44dba4;
extern s_hs_builtin_signature const g_44dbb8;
extern s_hs_builtin_signature const g_44dbcc;
extern s_hs_builtin_signature const g_44dbe0;
extern s_hs_builtin_signature const g_44dbf4;
extern s_hs_builtin_signature const g_44dc08;
extern s_hs_builtin_signature const g_44dc18;
extern s_hs_builtin_signature const g_44dc2c;
extern s_hs_builtin_signature const g_44dc3c;
extern s_hs_builtin_signature const g_44dc50;
extern s_hs_builtin_signature const g_44dc60;
extern s_hs_builtin_signature const g_44dc70;
extern s_hs_builtin_signature const g_44dc80;
extern s_hs_builtin_signature const g_44dc94;
extern s_hs_builtin_signature const g_44dca4;
extern s_hs_builtin_signature const g_44dcb4;
extern s_hs_builtin_signature const g_44dcc8;
extern s_hs_builtin_signature const g_44dcdc;
extern s_hs_builtin_signature const g_44dcec;
extern s_hs_builtin_signature const g_44dd00;
extern s_hs_builtin_signature const g_44dd10;
extern s_hs_builtin_signature const g_44dd24;
extern s_hs_builtin_signature const g_44dd34;
extern s_hs_builtin_signature const g_44dd48;
extern s_hs_builtin_signature const g_44dd5c;
extern s_hs_builtin_signature const g_44dd70;
extern s_hs_builtin_signature const g_44dd80;
extern s_hs_builtin_signature const g_44dd90;
extern s_hs_builtin_signature const g_44dda0;
extern s_hs_builtin_signature const g_44ddb0;
extern s_hs_builtin_signature const g_44ddc0;
extern s_hs_builtin_signature const g_44ddd0;
extern s_hs_builtin_signature const g_44dde0;
extern s_hs_builtin_signature const g_44ddf0;
extern s_hs_builtin_signature const g_44de00;
extern s_hs_builtin_signature const g_44de10;
extern s_hs_builtin_signature const g_44de30;
extern s_hs_builtin_signature const g_44de44;
extern s_hs_builtin_signature const g_44de5c;
extern s_hs_builtin_signature const g_44de74;
extern s_hs_builtin_signature const g_44de90;
extern s_hs_builtin_signature const g_44dea8;
extern s_hs_builtin_signature const g_44debc;
extern s_hs_builtin_signature const g_44ded0;
extern s_hs_builtin_signature const g_44dee4;
extern s_hs_builtin_signature const g_44def8;
extern s_hs_builtin_signature const g_44df10;
extern s_hs_builtin_signature const g_44df24;
extern s_hs_builtin_signature const g_44df3c;
extern s_hs_builtin_signature const g_44df50;
extern s_hs_builtin_signature const g_44df64;
extern s_hs_builtin_signature const g_44df78;
extern s_hs_builtin_signature const g_44df8c;
extern s_hs_builtin_signature const g_44df9c;
extern s_hs_builtin_signature const g_44dfb0;
extern s_hs_builtin_signature const g_44dfc4;
extern s_hs_builtin_signature const g_44dfd8;
extern s_hs_builtin_signature const g_44dff0;
extern s_hs_builtin_signature const g_44e008;
extern s_hs_builtin_signature const g_44e01c;
extern s_hs_builtin_signature const g_44e030;
extern s_hs_builtin_signature const g_44e044;
extern s_hs_builtin_signature const g_44e058;
extern s_hs_builtin_signature const g_44e06c;
extern s_hs_builtin_signature const g_44e080;
extern s_hs_builtin_signature const g_44e094;
extern s_hs_builtin_signature const g_44e0a8;
extern s_hs_builtin_signature const g_44e0bc;
extern s_hs_builtin_signature const g_44e0d0;
extern s_hs_builtin_signature const g_44e0e4;
extern s_hs_builtin_signature const g_44e0f8;
extern s_hs_builtin_signature const g_44e108;
extern s_hs_builtin_signature const g_44e11c;
extern s_hs_builtin_signature const g_44e130;
extern s_hs_builtin_signature const g_44e144;
extern s_hs_builtin_signature const g_44e154;
extern s_hs_builtin_signature const g_44e164;
extern s_hs_builtin_signature const g_44e174;
extern s_hs_builtin_signature const g_44e18c;
extern s_hs_builtin_signature const g_44e1a4;
extern s_hs_builtin_signature const g_44e1bc;
extern s_hs_builtin_signature const g_44e1d4;
extern s_hs_builtin_signature const g_44e1e8;
extern s_hs_builtin_signature const g_44e1fc;
extern s_hs_builtin_signature const g_44e210;
extern s_hs_builtin_signature const g_44e224;
extern s_hs_builtin_signature const g_44e234;
extern s_hs_builtin_signature const g_44e248;
extern s_hs_builtin_signature const g_44e25c;
extern s_hs_builtin_signature const g_44e270;
extern s_hs_builtin_signature const g_44e280;
extern s_hs_builtin_signature const g_44e290;
extern s_hs_builtin_signature const g_44e2a0;
extern s_hs_builtin_signature const g_44e2b8;
extern s_hs_builtin_signature const g_44e2d0;
extern s_hs_builtin_signature const g_44e2e4;
extern s_hs_builtin_signature const g_44e2f8;
extern s_hs_builtin_signature const g_44e30c;
extern s_hs_builtin_signature const g_44e320;
extern s_hs_builtin_signature const g_44e334;
extern s_hs_builtin_signature const g_44e348;
extern s_hs_builtin_signature const g_44e35c;
extern s_hs_builtin_signature const g_44e370;
extern s_hs_builtin_signature const g_44e384;
extern s_hs_builtin_signature const g_44e398;
extern s_hs_builtin_signature const g_44e3ac;
extern s_hs_builtin_signature const g_44e3bc;
extern s_hs_builtin_signature const g_44e3d0;
extern s_hs_builtin_signature const g_44e3e4;
extern s_hs_builtin_signature const g_44e3f8;
extern s_hs_builtin_signature const g_44e40c;
extern s_hs_builtin_signature const g_44e424;
extern s_hs_builtin_signature const g_44e438;
extern s_hs_builtin_signature const g_44e44c;
extern s_hs_builtin_signature const g_44e45c;
extern s_hs_builtin_signature const g_44e470;
extern s_hs_builtin_signature const g_44e484;
extern s_hs_builtin_signature const g_44e494;
extern s_hs_builtin_signature const g_44e4a8;
extern s_hs_builtin_signature const g_44e4b8;
extern s_hs_builtin_signature const g_44e4cc;
extern s_hs_builtin_signature const g_44e4e0;
extern s_hs_builtin_signature const g_44e4f0;
extern s_hs_builtin_signature const g_44e504;
extern s_hs_builtin_signature const g_44e518;
extern s_hs_builtin_signature const g_44e528;
extern s_hs_builtin_signature const g_44e538;
extern s_hs_builtin_signature const g_44e550;
extern s_hs_builtin_signature const g_44e56c;
extern s_hs_builtin_signature const g_44e57c;
extern s_hs_builtin_signature const g_44e590;
extern s_hs_builtin_signature const g_44e5a8;
extern s_hs_builtin_signature const g_44e5c0;
extern s_hs_builtin_signature const g_44e5dc;
extern s_hs_builtin_signature const g_44e5f8;
extern s_hs_builtin_signature const g_44e610;
extern s_hs_builtin_signature const g_44e628;
extern s_hs_builtin_signature const g_44e640;
extern s_hs_builtin_signature const g_44e658;
extern s_hs_builtin_signature const g_44e670;
extern s_hs_builtin_signature const g_44e688;
extern s_hs_builtin_signature const g_44e6a0;
extern s_hs_builtin_signature const g_44e6b8;
extern s_hs_builtin_signature const g_44e6cc;
extern s_hs_builtin_signature const g_44e6dc;
extern s_hs_builtin_signature const g_44e6ec;
extern s_hs_builtin_signature const g_44e700;
extern s_hs_builtin_signature const g_44e714;
extern s_hs_builtin_signature const g_44e734;
extern s_hs_builtin_signature const g_44e748;
extern s_hs_builtin_signature const g_44e75c;
extern s_hs_builtin_signature const g_44e76c;
extern s_hs_builtin_signature const g_44e780;
extern s_hs_builtin_signature const g_44e794;
extern s_hs_builtin_signature const g_44e7ac;
extern s_hs_builtin_signature const g_44e7c0;
extern s_hs_builtin_signature const g_44e7d0;
extern s_hs_builtin_signature const g_44e7f0;
extern s_hs_builtin_signature const g_44e800;
extern s_hs_builtin_signature const g_44e818;
extern s_hs_builtin_signature const g_44e82c;
extern s_hs_builtin_signature const g_44e844;
extern s_hs_builtin_signature const g_44e860;
extern s_hs_builtin_signature const g_44e874;
extern s_hs_builtin_signature const g_44e884;
extern s_hs_builtin_signature const g_44e898;
extern s_hs_builtin_signature const g_44e8a8;
extern s_hs_builtin_signature const g_44e8bc;
extern s_hs_builtin_signature const g_44e8d0;
extern s_hs_builtin_signature const g_44e8e0;
extern s_hs_builtin_signature const g_44e8f4;
extern s_hs_builtin_signature const g_44e908;
extern s_hs_builtin_signature const g_44e918;
extern s_hs_builtin_signature const g_44e92c;
extern s_hs_builtin_signature const g_44e940;
extern s_hs_builtin_signature const g_44e954;
extern s_hs_builtin_signature const g_44e968;
extern s_hs_builtin_signature const g_44e978;
extern s_hs_builtin_signature const g_44e98c;
extern s_hs_builtin_signature const g_44e9a0;
extern s_hs_builtin_signature const g_44e9b4;
extern s_hs_builtin_signature const g_44e9c8;
extern s_hs_builtin_signature const g_44e9dc;
extern s_hs_builtin_signature const g_44e9f0;
extern s_hs_builtin_signature const g_44ea04;
extern s_hs_builtin_signature const g_44ea18;
extern s_hs_builtin_signature const g_44ea2c;
extern s_hs_builtin_signature const g_44ea40;
extern s_hs_builtin_signature const g_44ea54;
extern s_hs_builtin_signature const g_44ea68;
extern s_hs_builtin_signature const g_44ea80;
extern s_hs_builtin_signature const g_44ea94;
extern s_hs_builtin_signature const g_44eaa4;
extern s_hs_builtin_signature const g_44eab8;
extern s_hs_builtin_signature const g_44eacc;
extern s_hs_builtin_signature const g_44eae0;
extern s_hs_builtin_signature const g_44eaf0;
extern s_hs_builtin_signature const g_44eb04;
extern s_hs_builtin_signature const g_44eb14;
extern s_hs_builtin_signature const g_44eb24;
extern s_hs_builtin_signature const g_44eb34;
extern s_hs_builtin_signature const g_44eb44;
extern s_hs_builtin_signature const g_44eb54;
extern s_hs_builtin_signature const g_44eb64;
extern s_hs_builtin_signature const g_44eb74;
extern s_hs_builtin_signature const g_44eb88;
extern s_hs_builtin_signature const g_44eb9c;
extern s_hs_builtin_signature const g_44ebb0;
extern s_hs_builtin_signature const g_44ebc4;
extern s_hs_builtin_signature const g_44ebd8;
extern s_hs_builtin_signature const g_44ebe8;
extern s_hs_builtin_signature const g_44ebf8;
extern s_hs_builtin_signature const g_44ec08;
extern s_hs_builtin_signature const g_44ec1c;
extern s_hs_builtin_signature const g_44ec30;
extern s_hs_builtin_signature const g_44ec44;
extern s_hs_builtin_signature const g_44ec58;
extern s_hs_builtin_signature const g_44ec6c;
extern s_hs_builtin_signature const g_44ec80;
extern s_hs_builtin_signature const g_44ec90;
extern s_hs_builtin_signature const g_44eca4;
extern s_hs_builtin_signature const g_44ecb4;
extern s_hs_builtin_signature const g_44ecc4;
extern s_hs_builtin_signature const g_44ecd8;
extern s_hs_builtin_signature const g_44ecec;
extern s_hs_builtin_signature const g_44ed00;
extern s_hs_builtin_signature const g_44ed14;
extern s_hs_builtin_signature const g_44ed28;
extern s_hs_builtin_signature const g_44ed3c;
extern s_hs_builtin_signature const g_44ed4c;
extern s_hs_builtin_signature const g_44ed60;
extern s_hs_builtin_signature const g_44ed70;
extern s_hs_builtin_signature const g_44ed80;
extern s_hs_builtin_signature const g_44ed94;
extern s_hs_builtin_signature const g_44eda8;
extern s_hs_builtin_signature const g_44edbc;
extern s_hs_builtin_signature const g_44edcc;
extern s_hs_builtin_signature const g_44eddc;
extern s_hs_builtin_signature const g_44edec;
extern s_hs_builtin_signature const g_44edfc;
extern s_hs_builtin_signature const g_44ee10;
extern s_hs_builtin_signature const g_44ee24;
extern s_hs_builtin_signature const g_44ee34;
extern s_hs_builtin_signature const g_44ee48;
extern s_hs_builtin_signature const g_44ee5c;
extern s_hs_builtin_signature const g_44ee70;
extern s_hs_builtin_signature const g_44ee80;
extern s_hs_builtin_signature const g_44ee90;
extern s_hs_builtin_signature const g_44eea0;
extern s_hs_builtin_signature const g_44eeb0;
extern s_hs_builtin_signature const g_44eecc;
extern s_hs_builtin_signature const g_44eee8;
extern s_hs_builtin_signature const g_44eef8;
extern s_hs_builtin_signature const g_44ef0c;
extern s_hs_builtin_signature const g_44ef20;
extern s_hs_builtin_signature const g_44ef34;
extern s_hs_builtin_signature const g_44ef48;
extern s_hs_builtin_signature const g_44ef5c;
extern s_hs_builtin_signature const g_44ef70;
extern s_hs_builtin_signature const g_44ef84;
extern s_hs_builtin_signature const g_44ef98;
extern s_hs_builtin_signature const g_44efac;
extern s_hs_builtin_signature const g_44efc0;
extern s_hs_builtin_signature const g_44efd0;
extern s_hs_builtin_signature const g_44efe0;
extern s_hs_builtin_signature const g_44eff4;
extern s_hs_builtin_signature const g_44f008;
extern s_hs_builtin_signature const g_44f01c;
extern s_hs_builtin_signature const g_44f030;
extern s_hs_builtin_signature const g_44f044;
extern s_hs_builtin_signature const g_44f058;
extern s_hs_builtin_signature const g_44f068;
extern s_hs_builtin_signature const g_44f07c;
extern s_hs_builtin_signature const g_44f090;
extern s_hs_builtin_signature const g_44f0a4;
extern s_hs_builtin_signature const g_44f0b8;
extern s_hs_builtin_signature const g_44f0cc;
extern s_hs_builtin_signature const g_44f0e0;
extern s_hs_builtin_signature const g_44f0f4;
extern s_hs_builtin_signature const g_44f108;
extern s_hs_builtin_signature const g_44f11c;
extern s_hs_builtin_signature const g_44f130;
extern s_hs_builtin_signature const g_44f144;
extern s_hs_builtin_signature const g_44f158;
extern s_hs_builtin_signature const g_44f16c;
extern s_hs_builtin_signature const g_44f184;
extern s_hs_builtin_signature const g_44f198;
extern s_hs_builtin_signature const g_44f1b0;
extern s_hs_builtin_signature const g_44f1c0;
extern s_hs_builtin_signature const g_44f1d8;
extern s_hs_builtin_signature const g_44f1f0;
extern s_hs_builtin_signature const g_44f204;
extern s_hs_builtin_signature const g_44f218;
extern s_hs_builtin_signature const g_44f22c;
extern s_hs_builtin_signature const g_44f240;
extern s_hs_builtin_signature const g_44f254;
extern s_hs_builtin_signature const g_44f268;
extern s_hs_builtin_signature const g_44f27c;
extern s_hs_builtin_signature const g_44f290;
extern s_hs_builtin_signature const g_44f2a4;
extern s_hs_builtin_signature const g_44f2b8;
extern s_hs_builtin_signature const g_44f2cc;
extern s_hs_builtin_signature const g_44f2e0;
extern s_hs_builtin_signature const g_44f2f8;
extern s_hs_builtin_signature const g_44f310;
extern s_hs_builtin_signature const g_44f328;
extern s_hs_builtin_signature const g_44f340;
extern s_hs_builtin_signature const g_44f350;
extern s_hs_builtin_signature const g_44f360;
extern s_hs_builtin_signature const g_44f370;
extern s_hs_builtin_signature const g_44f384;
extern s_hs_builtin_signature const g_44f398;
extern s_hs_builtin_signature const g_44f3ac;
extern s_hs_builtin_signature const g_44f3c0;
extern s_hs_builtin_signature const g_44f3d0;
extern s_hs_builtin_signature const g_44f3e8;
extern s_hs_builtin_signature const g_44f400;
extern s_hs_builtin_signature const g_44f414;
extern s_hs_builtin_signature const g_44f428;
extern s_hs_builtin_signature const g_44f43c;
extern s_hs_builtin_signature const g_44f458;
extern s_hs_builtin_signature const g_44f468;
extern s_hs_builtin_signature const g_44f478;
extern s_hs_builtin_signature const g_44f488;
extern s_hs_builtin_signature const g_44f49c;
extern s_hs_builtin_signature const g_44f4b0;
extern s_hs_builtin_signature const g_44f4c4;
extern s_hs_builtin_signature const g_44f4dc;
extern s_hs_builtin_signature const g_44f4f0;
extern s_hs_builtin_signature const g_44f504;
extern s_hs_builtin_signature const g_44f514;
extern s_hs_builtin_signature const g_44f528;
extern s_hs_builtin_signature const g_44f53c;
extern s_hs_builtin_signature const g_44f550;
extern s_hs_builtin_signature const g_44f564;
extern s_hs_builtin_signature const g_44f578;
extern s_hs_builtin_signature const g_44f58c;
extern s_hs_builtin_signature const g_44f5a0;
extern s_hs_builtin_signature const g_44f5b4;
extern s_hs_builtin_signature const g_44f5c8;
extern s_hs_builtin_signature const g_44f5dc;
extern s_hs_builtin_signature const g_44f5f0;
extern s_hs_builtin_signature const g_44f604;
extern s_hs_builtin_signature const g_44f614;
extern s_hs_builtin_signature const g_44f624;
extern s_hs_builtin_signature const g_44f638;
extern s_hs_builtin_signature const g_44f64c;
extern s_hs_builtin_signature const g_44f660;
extern s_hs_builtin_signature const g_44f670;
extern s_hs_builtin_signature const g_44f680;
extern s_hs_builtin_signature const g_44f694;
struct s_hs_three_parameter_function;
extern s_hs_three_parameter_function const g_44f6a4;

s_hs_builtin_signature *g_4744e0[911] =
{
	(s_hs_builtin_signature *)&g_44b098,
	(s_hs_builtin_signature *)&g_44b0a8,
	(s_hs_builtin_signature *)&g_44b0b8,
	(s_hs_builtin_signature *)&g_44b0c8,
	(s_hs_builtin_signature *)&g_44b0d8,
	(s_hs_builtin_signature *)&g_44b0e8,
	(s_hs_builtin_signature *)&g_44b0f8,
	(s_hs_builtin_signature *)&g_44b108,
	(s_hs_builtin_signature *)&g_44b118,
	(s_hs_builtin_signature *)&g_44b128,
	(s_hs_builtin_signature *)&g_44b138,
	(s_hs_builtin_signature *)&g_44b148,
	(s_hs_builtin_signature *)&g_44b158,
	(s_hs_builtin_signature *)&g_44b168,
	(s_hs_builtin_signature *)&g_44b178,
	(s_hs_builtin_signature *)&g_44b188,
	(s_hs_builtin_signature *)&g_44b198,
	(s_hs_builtin_signature *)&g_44b1a8,
	(s_hs_builtin_signature *)&g_44b1b8,
	(s_hs_builtin_signature *)&g_44b1c8,
	(s_hs_builtin_signature *)&g_44b1d8,
	(s_hs_builtin_signature *)&g_44b1e8,
	(s_hs_builtin_signature *)&g_44b1f8,
	(s_hs_builtin_signature *)&g_44b208,
	(s_hs_builtin_signature *)&g_44b218,
	(s_hs_builtin_signature *)&g_44b228,
	(s_hs_builtin_signature *)&g_44b23c,
	(s_hs_builtin_signature *)&g_44b254,
	(s_hs_builtin_signature *)&g_44b268,
	(s_hs_builtin_signature *)&g_44b278,
	(s_hs_builtin_signature *)&g_44b28c,
	(s_hs_builtin_signature *)&g_44b2a0,
	(s_hs_builtin_signature *)&g_44b2b4,
	(s_hs_builtin_signature *)&g_44b2c8,
	(s_hs_builtin_signature *)&g_44b2dc,
	(s_hs_builtin_signature *)&g_44b2f0,
	(s_hs_builtin_signature *)&g_44b304,
	(s_hs_builtin_signature *)&g_44b318,
	(s_hs_builtin_signature *)&g_44b32c,
	(s_hs_builtin_signature *)&g_44b340,
	(s_hs_builtin_signature *)&g_44b354,
	(s_hs_builtin_signature *)&g_44b368,
	(s_hs_builtin_signature *)&g_44b380,
	(s_hs_builtin_signature *)&g_44b394,
	(s_hs_builtin_signature *)&g_44b3a8,
	(s_hs_builtin_signature *)&g_44b3bc,
	(s_hs_builtin_signature *)&g_44b3d0,
	(s_hs_builtin_signature *)&g_44b3e4,
	(s_hs_builtin_signature *)&g_44b3f8,
	(s_hs_builtin_signature *)&g_44b40c,
	(s_hs_builtin_signature *)&g_44b420,
	(s_hs_builtin_signature *)&g_44b434,
	(s_hs_builtin_signature *)&g_44b448,
	(s_hs_builtin_signature *)&g_44b45c,
	(s_hs_builtin_signature *)&g_44b470,
	(s_hs_builtin_signature *)&g_44b480,
	(s_hs_builtin_signature *)&g_44b494,
	(s_hs_builtin_signature *)&g_44b4a8,
	(s_hs_builtin_signature *)&g_44b4bc,
	(s_hs_builtin_signature *)&g_44b4d0,
	(s_hs_builtin_signature *)&g_44b4e4,
	(s_hs_builtin_signature *)&g_44b4fc,
	(s_hs_builtin_signature *)&g_44b510,
	(s_hs_builtin_signature *)&g_44b524,
	(s_hs_builtin_signature *)&g_44b538,
	(s_hs_builtin_signature *)&g_44b54c,
	(s_hs_builtin_signature *)&g_44b560,
	(s_hs_builtin_signature *)&g_44b574,
	(s_hs_builtin_signature *)&g_44b588,
	(s_hs_builtin_signature *)&g_44b598,
	(s_hs_builtin_signature *)&g_44b5ac,
	(s_hs_builtin_signature *)&g_44b5c0,
	(s_hs_builtin_signature *)&g_44b5d8,
	(s_hs_builtin_signature *)&g_44b5ec,
	(s_hs_builtin_signature *)&g_44b600,
	(s_hs_builtin_signature *)&g_44b618,
	(s_hs_builtin_signature *)&g_44b62c,
	(s_hs_builtin_signature *)&g_44b640,
	(s_hs_builtin_signature *)&g_44b658,
	(s_hs_builtin_signature *)&g_44b66c,
	(s_hs_builtin_signature *)&g_44b684,
	(s_hs_builtin_signature *)&g_44b698,
	(s_hs_builtin_signature *)&g_44b6ac,
	(s_hs_builtin_signature *)&g_44b6c0,
	(s_hs_builtin_signature *)&g_44b6d4,
	(s_hs_builtin_signature *)&g_44b6ec,
	(s_hs_builtin_signature *)&g_44b700,
	(s_hs_builtin_signature *)&g_44b714,
	(s_hs_builtin_signature *)&g_44b724,
	(s_hs_builtin_signature *)&g_44b734,
	(s_hs_builtin_signature *)&g_44b744,
	(s_hs_builtin_signature *)&g_44b758,
	(s_hs_builtin_signature *)&g_44b76c,
	(s_hs_builtin_signature *)&g_44b780,
	(s_hs_builtin_signature *)&g_44b794,
	(s_hs_builtin_signature *)&g_44b7a8,
	(s_hs_builtin_signature *)&g_44b7bc,
	(s_hs_builtin_signature *)&g_44b7d8,
	(s_hs_builtin_signature *)&g_44b7f4,
	(s_hs_builtin_signature *)&g_44b80c,
	(s_hs_builtin_signature *)&g_44b820,
	(s_hs_builtin_signature *)&g_44b834,
	(s_hs_builtin_signature *)&g_44b848,
	(s_hs_builtin_signature *)&g_44b85c,
	(s_hs_builtin_signature *)&g_44b870,
	(s_hs_builtin_signature *)&g_44b884,
	(s_hs_builtin_signature *)&g_44b898,
	(s_hs_builtin_signature *)&g_44b8ac,
	(s_hs_builtin_signature *)&g_44b8c0,
	(s_hs_builtin_signature *)&g_44b8d4,
	(s_hs_builtin_signature *)&g_44b8e8,
	(s_hs_builtin_signature *)&g_44b900,
	(s_hs_builtin_signature *)&g_44b918,
	(s_hs_builtin_signature *)&g_44b930,
	(s_hs_builtin_signature *)&g_44b948,
	(s_hs_builtin_signature *)&g_44b95c,
	(s_hs_builtin_signature *)&g_44b970,
	(s_hs_builtin_signature *)&g_44b980,
	(s_hs_builtin_signature *)&g_44b998,
	(s_hs_builtin_signature *)&g_44b9ac,
	(s_hs_builtin_signature *)&g_44b9c0,
	(s_hs_builtin_signature *)&g_44b9d0,
	(s_hs_builtin_signature *)&g_44b9e0,
	(s_hs_builtin_signature *)&g_44b9f4,
	(s_hs_builtin_signature *)&g_44ba04,
	(s_hs_builtin_signature *)&g_44ba18,
	(s_hs_builtin_signature *)&g_44ba2c,
	(s_hs_builtin_signature *)&g_44ba3c,
	(s_hs_builtin_signature *)&g_44ba50,
	(s_hs_builtin_signature *)&g_44ba68,
	(s_hs_builtin_signature *)&g_44ba7c,
	(s_hs_builtin_signature *)&g_44ba8c,
	(s_hs_builtin_signature *)&g_44baa0,
	(s_hs_builtin_signature *)&g_44bab0,
	(s_hs_builtin_signature *)&g_44bac0,
	(s_hs_builtin_signature *)&g_44bad0,
	(s_hs_builtin_signature *)&g_44bae0,
	(s_hs_builtin_signature *)&g_44baf4,
	(s_hs_builtin_signature *)&g_44bb04,
	(s_hs_builtin_signature *)&g_44bb18,
	(s_hs_builtin_signature *)&g_44bb2c,
	(s_hs_builtin_signature *)&g_44bb40,
	(s_hs_builtin_signature *)&g_44bb54,
	(s_hs_builtin_signature *)&g_44bb68,
	(s_hs_builtin_signature *)&g_44bb7c,
	(s_hs_builtin_signature *)&g_44bb94,
	(s_hs_builtin_signature *)&g_44bba4,
	(s_hs_builtin_signature *)&g_44bbbc,
	(s_hs_builtin_signature *)&g_44bbcc,
	(s_hs_builtin_signature *)&g_44bbdc,
	(s_hs_builtin_signature *)&g_44bbec,
	(s_hs_builtin_signature *)&g_44bc04,
	(s_hs_builtin_signature *)&g_44bc14,
	(s_hs_builtin_signature *)&g_44bc28,
	(s_hs_builtin_signature *)&g_44bc38,
	(s_hs_builtin_signature *)&g_44bc50,
	(s_hs_builtin_signature *)&g_44bc60,
	(s_hs_builtin_signature *)&g_44bc78,
	(s_hs_builtin_signature *)&g_44bc88,
	(s_hs_builtin_signature *)&g_44bc9c,
	(s_hs_builtin_signature *)&g_44bcac,
	(s_hs_builtin_signature *)&g_44bcc8,
	(s_hs_builtin_signature *)&g_44bcd8,
	(s_hs_builtin_signature *)&g_44bcf0,
	(s_hs_builtin_signature *)&g_44bd00,
	(s_hs_builtin_signature *)&g_44bd14,
	(s_hs_builtin_signature *)&g_44bd24,
	(s_hs_builtin_signature *)&g_44bd38,
	(s_hs_builtin_signature *)&g_44bd48,
	(s_hs_builtin_signature *)&g_44bd5c,
	(s_hs_builtin_signature *)&g_44bd6c,
	(s_hs_builtin_signature *)&g_44bd80,
	(s_hs_builtin_signature *)&g_44bd90,
	(s_hs_builtin_signature *)&g_44bda4,
	(s_hs_builtin_signature *)&g_44bdb8,
	(s_hs_builtin_signature *)&g_44bdcc,
	(s_hs_builtin_signature *)&g_44bde0,
	(s_hs_builtin_signature *)&g_44bdf4,
	(s_hs_builtin_signature *)&g_44be08,
	(s_hs_builtin_signature *)&g_44be1c,
	(s_hs_builtin_signature *)&g_44be30,
	(s_hs_builtin_signature *)&g_44be48,
	(s_hs_builtin_signature *)&g_44be60,
	(s_hs_builtin_signature *)&g_44be78,
	(s_hs_builtin_signature *)&g_44be8c,
	(s_hs_builtin_signature *)&g_44bea4,
	(s_hs_builtin_signature *)&g_44bebc,
	(s_hs_builtin_signature *)&g_44bed4,
	(s_hs_builtin_signature *)&g_44beec,
	(s_hs_builtin_signature *)&g_44bf04,
	(s_hs_builtin_signature *)&g_44bf18,
	(s_hs_builtin_signature *)&g_44bf2c,
	(s_hs_builtin_signature *)&g_44bf40,
	(s_hs_builtin_signature *)&g_44bf54,
	(s_hs_builtin_signature *)&g_44bf6c,
	(s_hs_builtin_signature *)&g_44bf80,
	(s_hs_builtin_signature *)&g_44bf94,
	(s_hs_builtin_signature *)&g_44bfa8,
	(s_hs_builtin_signature *)&g_44bfbc,
	(s_hs_builtin_signature *)&g_44bfd0,
	(s_hs_builtin_signature *)&g_44bfe4,
	(s_hs_builtin_signature *)&g_44bff8,
	(s_hs_builtin_signature *)&g_44c010,
	(s_hs_builtin_signature *)&g_44c028,
	(s_hs_builtin_signature *)&g_44c044,
	(s_hs_builtin_signature *)&g_44c060,
	(s_hs_builtin_signature *)&g_44c078,
	(s_hs_builtin_signature *)&g_44c094,
	(s_hs_builtin_signature *)&g_44c0a8,
	(s_hs_builtin_signature *)&g_44c0bc,
	(s_hs_builtin_signature *)&g_44c0d0,
	(s_hs_builtin_signature *)&g_44c0e4,
	(s_hs_builtin_signature *)&g_44c0f8,
	(s_hs_builtin_signature *)&g_44c10c,
	(s_hs_builtin_signature *)&g_44c120,
	(s_hs_builtin_signature *)&g_44c134,
	(s_hs_builtin_signature *)&g_44c148,
	(s_hs_builtin_signature *)&g_44c160,
	(s_hs_builtin_signature *)&g_44c174,
	(s_hs_builtin_signature *)&g_44c188,
	(s_hs_builtin_signature *)&g_44c19c,
	(s_hs_builtin_signature *)&g_44c1b4,
	(s_hs_builtin_signature *)&g_44c1c8,
	(s_hs_builtin_signature *)&g_44c1dc,
	(s_hs_builtin_signature *)&g_44c1f4,
	(s_hs_builtin_signature *)&g_44c20c,
	(s_hs_builtin_signature *)&g_44c220,
	(s_hs_builtin_signature *)&g_44c234,
	(s_hs_builtin_signature *)&g_44c248,
	(s_hs_builtin_signature *)&g_44c260,
	(s_hs_builtin_signature *)&g_44c278,
	(s_hs_builtin_signature *)&g_44c290,
	(s_hs_builtin_signature *)&g_44c2a8,
	(s_hs_builtin_signature *)&g_44c2c0,
	(s_hs_builtin_signature *)&g_44c2d4,
	(s_hs_builtin_signature *)&g_44c2e8,
	(s_hs_builtin_signature *)&g_44c2f8,
	(s_hs_builtin_signature *)&g_44c30c,
	(s_hs_builtin_signature *)&g_44c320,
	(s_hs_builtin_signature *)&g_44c334,
	(s_hs_builtin_signature *)&g_44c348,
	(s_hs_builtin_signature *)&g_44c35c,
	(s_hs_builtin_signature *)&g_44c370,
	(s_hs_builtin_signature *)&g_44c384,
	(s_hs_builtin_signature *)&g_44c398,
	(s_hs_builtin_signature *)&g_44c3ac,
	(s_hs_builtin_signature *)&g_44c3c0,
	(s_hs_builtin_signature *)&g_44c3d4,
	(s_hs_builtin_signature *)&g_44c3e8,
	(s_hs_builtin_signature *)&g_44c3fc,
	(s_hs_builtin_signature *)&g_44c410,
	(s_hs_builtin_signature *)&g_44c428,
	(s_hs_builtin_signature *)&g_44c440,
	(s_hs_builtin_signature *)&g_44c454,
	(s_hs_builtin_signature *)&g_44c468,
	(s_hs_builtin_signature *)&g_44c47c,
	(s_hs_builtin_signature *)&g_44c490,
	(s_hs_builtin_signature *)&g_44c4a4,
	(s_hs_builtin_signature *)&g_44c4b8,
	(s_hs_builtin_signature *)&g_44c4cc,
	(s_hs_builtin_signature *)&g_44c4e0,
	(s_hs_builtin_signature *)&g_44c4f8,
	(s_hs_builtin_signature *)&g_44c50c,
	(s_hs_builtin_signature *)&g_44c520,
	(s_hs_builtin_signature *)&g_44c534,
	(s_hs_builtin_signature *)&g_44c548,
	(s_hs_builtin_signature *)&g_44c55c,
	(s_hs_builtin_signature *)&g_44c574,
	(s_hs_builtin_signature *)&g_44c588,
	(s_hs_builtin_signature *)&g_44c5a4,
	(s_hs_builtin_signature *)&g_44c5c0,
	(s_hs_builtin_signature *)&g_44c5d0,
	(s_hs_builtin_signature *)&g_44c5e0,
	(s_hs_builtin_signature *)&g_44c5f0,
	(s_hs_builtin_signature *)&g_44c600,
	(s_hs_builtin_signature *)&g_44c614,
	(s_hs_builtin_signature *)&g_44c628,
	(s_hs_builtin_signature *)&g_44c638,
	(s_hs_builtin_signature *)&g_44c64c,
	(s_hs_builtin_signature *)&g_44c660,
	(s_hs_builtin_signature *)&g_44c670,
	(s_hs_builtin_signature *)&g_44c684,
	(s_hs_builtin_signature *)&g_44c698,
	(s_hs_builtin_signature *)&g_44c6a8,
	(s_hs_builtin_signature *)&g_44c6bc,
	(s_hs_builtin_signature *)&g_44c6d0,
	(s_hs_builtin_signature *)&g_44c6e4,
	(s_hs_builtin_signature *)&g_44c6f8,
	(s_hs_builtin_signature *)&g_44c70c,
	(s_hs_builtin_signature *)&g_44c720,
	(s_hs_builtin_signature *)&g_44c734,
	(s_hs_builtin_signature *)&g_44c748,
	(s_hs_builtin_signature *)&g_44c75c,
	(s_hs_builtin_signature *)&g_44c770,
	(s_hs_builtin_signature *)&g_44c784,
	(s_hs_builtin_signature *)&g_44c798,
	(s_hs_builtin_signature *)&g_44c7ac,
	(s_hs_builtin_signature *)&g_44c7c0,
	(s_hs_builtin_signature *)&g_44c7d4,
	(s_hs_builtin_signature *)&g_44c7e4,
	(s_hs_builtin_signature *)&g_44c7f8,
	(s_hs_builtin_signature *)&g_44c80c,
	(s_hs_builtin_signature *)&g_44c81c,
	(s_hs_builtin_signature *)&g_44c830,
	(s_hs_builtin_signature *)&g_44c844,
	(s_hs_builtin_signature *)&g_44c858,
	(s_hs_builtin_signature *)&g_44c86c,
	(s_hs_builtin_signature *)&g_44c880,
	(s_hs_builtin_signature *)&g_44c894,
	(s_hs_builtin_signature *)&g_44c8a8,
	(s_hs_builtin_signature *)&g_44c8bc,
	(s_hs_builtin_signature *)&g_44c8d0,
	(s_hs_builtin_signature *)&g_44c8e4,
	(s_hs_builtin_signature *)&g_44c8f8,
	(s_hs_builtin_signature *)&g_44c90c,
	(s_hs_builtin_signature *)&g_44c920,
	(s_hs_builtin_signature *)&g_44c934,
	(s_hs_builtin_signature *)&g_44c948,
	(s_hs_builtin_signature *)&g_44c95c,
	(s_hs_builtin_signature *)&g_44c970,
	(s_hs_builtin_signature *)&g_44c984,
	(s_hs_builtin_signature *)&g_44c994,
	(s_hs_builtin_signature *)&g_44c9a8,
	(s_hs_builtin_signature *)&g_44c9bc,
	(s_hs_builtin_signature *)&g_44c9d0,
	(s_hs_builtin_signature *)&g_44c9e4,
	(s_hs_builtin_signature *)&g_44c9f8,
	(s_hs_builtin_signature *)&g_44ca0c,
	(s_hs_builtin_signature *)&g_44ca20,
	(s_hs_builtin_signature *)&g_44ca34,
	(s_hs_builtin_signature *)&g_44ca48,
	(s_hs_builtin_signature *)&g_44ca5c,
	(s_hs_builtin_signature *)&g_44ca70,
	(s_hs_builtin_signature *)&g_44ca84,
	(s_hs_builtin_signature *)&g_44ca98,
	(s_hs_builtin_signature *)&g_44caac,
	(s_hs_builtin_signature *)&g_44cac0,
	(s_hs_builtin_signature *)&g_44cad4,
	(s_hs_builtin_signature *)&g_44cae4,
	(s_hs_builtin_signature *)&g_44caf4,
	(s_hs_builtin_signature *)&g_44cb08,
	(s_hs_builtin_signature *)&g_44cb1c,
	(s_hs_builtin_signature *)&g_44cb34,
	(s_hs_builtin_signature *)&g_44cb48,
	(s_hs_builtin_signature *)&g_44cb60,
	(s_hs_builtin_signature *)&g_44cb74,
	(s_hs_builtin_signature *)&g_44cb8c,
	(s_hs_builtin_signature *)&g_44cba0,
	(s_hs_builtin_signature *)&g_44cbb4,
	(s_hs_builtin_signature *)&g_44cbc8,
	(s_hs_builtin_signature *)&g_44cbdc,
	(s_hs_builtin_signature *)&g_44cbf0,
	(s_hs_builtin_signature *)&g_44cc04,
	(s_hs_builtin_signature *)&g_44cc18,
	(s_hs_builtin_signature *)&g_44cc2c,
	(s_hs_builtin_signature *)&g_44cc40,
	(s_hs_builtin_signature *)&g_44cc54,
	(s_hs_builtin_signature *)&g_44cc68,
	(s_hs_builtin_signature *)&g_44cc78,
	(s_hs_builtin_signature *)&g_44cc8c,
	(s_hs_builtin_signature *)&g_44cca0,
	(s_hs_builtin_signature *)&g_44ccb4,
	(s_hs_builtin_signature *)&g_44ccc8,
	(s_hs_builtin_signature *)&g_44cce0,
	(s_hs_builtin_signature *)&g_44ccf8,
	(s_hs_builtin_signature *)&g_44cd14,
	(s_hs_builtin_signature *)&g_44cd28,
	(s_hs_builtin_signature *)&g_44cd3c,
	(s_hs_builtin_signature *)&g_44cd50,
	(s_hs_builtin_signature *)&g_44cd68,
	(s_hs_builtin_signature *)&g_44cd80,
	(s_hs_builtin_signature *)&g_44cd94,
	(s_hs_builtin_signature *)&g_44cda8,
	(s_hs_builtin_signature *)&g_44cdbc,
	(s_hs_builtin_signature *)&g_44cdd0,
	(s_hs_builtin_signature *)&g_44cde4,
	(s_hs_builtin_signature *)&g_44cdf8,
	(s_hs_builtin_signature *)&g_44ce0c,
	(s_hs_builtin_signature *)&g_44ce20,
	(s_hs_builtin_signature *)&g_44ce34,
	(s_hs_builtin_signature *)&g_44ce48,
	(s_hs_builtin_signature *)&g_44ce5c,
	(s_hs_builtin_signature *)&g_44ce74,
	(s_hs_builtin_signature *)&g_44ce88,
	(s_hs_builtin_signature *)&g_44ce9c,
	(s_hs_builtin_signature *)&g_44ceb0,
	(s_hs_builtin_signature *)&g_44cec4,
	(s_hs_builtin_signature *)&g_44ced8,
	(s_hs_builtin_signature *)&g_44cef0,
	(s_hs_builtin_signature *)&g_44cf04,
	(s_hs_builtin_signature *)&g_44cf18,
	(s_hs_builtin_signature *)&g_44cf2c,
	(s_hs_builtin_signature *)&g_44cf3c,
	(s_hs_builtin_signature *)&g_44cf50,
	(s_hs_builtin_signature *)&g_44cf64,
	(s_hs_builtin_signature *)&g_44cf78,
	(s_hs_builtin_signature *)&g_44cf8c,
	(s_hs_builtin_signature *)&g_44cfa0,
	(s_hs_builtin_signature *)&g_44cfb4,
	(s_hs_builtin_signature *)&g_44cfc8,
	(s_hs_builtin_signature *)&g_44cfdc,
	(s_hs_builtin_signature *)&g_44cff0,
	(s_hs_builtin_signature *)&g_44d008,
	(s_hs_builtin_signature *)&g_44d01c,
	(s_hs_builtin_signature *)&g_44d030,
	(s_hs_builtin_signature *)&g_44d044,
	(s_hs_builtin_signature *)&g_44d058,
	(s_hs_builtin_signature *)&g_44d06c,
	(s_hs_builtin_signature *)&g_44d080,
	(s_hs_builtin_signature *)&g_44d094,
	(s_hs_builtin_signature *)&g_44d0a8,
	(s_hs_builtin_signature *)&g_44d0bc,
	(s_hs_builtin_signature *)&g_44d0d0,
	(s_hs_builtin_signature *)&g_44d0e4,
	(s_hs_builtin_signature *)&g_44d0fc,
	(s_hs_builtin_signature *)&g_44d110,
	(s_hs_builtin_signature *)&g_44d128,
	(s_hs_builtin_signature *)&g_44d138,
	(s_hs_builtin_signature *)&g_44d14c,
	(s_hs_builtin_signature *)&g_44d160,
	(s_hs_builtin_signature *)&g_44d174,
	(s_hs_builtin_signature *)&g_44d188,
	(s_hs_builtin_signature *)&g_44d19c,
	(s_hs_builtin_signature *)&g_44d1b0,
	(s_hs_builtin_signature *)&g_44d1c4,
	(s_hs_builtin_signature *)&g_44d1d8,
	(s_hs_builtin_signature *)&g_44d1ec,
	(s_hs_builtin_signature *)&g_44d200,
	(s_hs_builtin_signature *)&g_44d218,
	(s_hs_builtin_signature *)&g_44d22c,
	(s_hs_builtin_signature *)&g_44d244,
	(s_hs_builtin_signature *)&g_44d25c,
	(s_hs_builtin_signature *)&g_44d274,
	(s_hs_builtin_signature *)&g_44d28c,
	(s_hs_builtin_signature *)&g_44d29c,
	(s_hs_builtin_signature *)&g_44d2b0,
	(s_hs_builtin_signature *)&g_44d2c4,
	(s_hs_builtin_signature *)&g_44d2d8,
	(s_hs_builtin_signature *)&g_44d2ec,
	(s_hs_builtin_signature *)&g_44d300,
	(s_hs_builtin_signature *)&g_44d314,
	(s_hs_builtin_signature *)&g_44d328,
	(s_hs_builtin_signature *)&g_44d33c,
	(s_hs_builtin_signature *)&g_44d350,
	(s_hs_builtin_signature *)&g_44d364,
	(s_hs_builtin_signature *)&g_44d378,
	(s_hs_builtin_signature *)&g_44d38c,
	(s_hs_builtin_signature *)&g_44d3a0,
	(s_hs_builtin_signature *)&g_44d3b4,
	(s_hs_builtin_signature *)&g_44d3c8,
	(s_hs_builtin_signature *)&g_44d3dc,
	(s_hs_builtin_signature *)&g_44d3f0,
	(s_hs_builtin_signature *)&g_44d408,
	(s_hs_builtin_signature *)&g_44d41c,
	(s_hs_builtin_signature *)&g_44d434,
	(s_hs_builtin_signature *)&g_44d450,
	(s_hs_builtin_signature *)&g_44d464,
	(s_hs_builtin_signature *)&g_44d478,
	(s_hs_builtin_signature *)&g_44d48c,
	(s_hs_builtin_signature *)&g_44d49c,
	(s_hs_builtin_signature *)&g_44d4ac,
	(s_hs_builtin_signature *)&g_44d4c0,
	(s_hs_builtin_signature *)&g_44d4d4,
	(s_hs_builtin_signature *)&g_44d4f4,
	(s_hs_builtin_signature *)&g_44d504,
	(s_hs_builtin_signature *)&g_44d514,
	(s_hs_builtin_signature *)&g_44d528,
	(s_hs_builtin_signature *)&g_44d53c,
	(s_hs_builtin_signature *)&g_44d550,
	(s_hs_builtin_signature *)&g_44d560,
	(s_hs_builtin_signature *)&g_44d570,
	(s_hs_builtin_signature *)&g_44d584,
	(s_hs_builtin_signature *)&g_44d598,
	(s_hs_builtin_signature *)&g_44d5a8,
	(s_hs_builtin_signature *)&g_44d5b8,
	(s_hs_builtin_signature *)&g_44d5cc,
	(s_hs_builtin_signature *)&g_44d5e0,
	(s_hs_builtin_signature *)&g_44d5f0,
	(s_hs_builtin_signature *)&g_44d600,
	(s_hs_builtin_signature *)&g_44d614,
	(s_hs_builtin_signature *)&g_44d624,
	(s_hs_builtin_signature *)&g_44d634,
	(s_hs_builtin_signature *)&g_44d644,
	(s_hs_builtin_signature *)&g_44d654,
	(s_hs_builtin_signature *)&g_44d664,
	(s_hs_builtin_signature *)&g_44d674,
	(s_hs_builtin_signature *)&g_44d684,
	(s_hs_builtin_signature *)&g_44d694,
	(s_hs_builtin_signature *)&g_44d6a4,
	(s_hs_builtin_signature *)&g_44d6b4,
	(s_hs_builtin_signature *)&g_44d6c4,
	(s_hs_builtin_signature *)&g_44d6d4,
	(s_hs_builtin_signature *)&g_44d6e4,
	(s_hs_builtin_signature *)&g_44d6f4,
	(s_hs_builtin_signature *)&g_44d704,
	(s_hs_builtin_signature *)&g_44d714,
	(s_hs_builtin_signature *)&g_44d724,
	(s_hs_builtin_signature *)&g_44d734,
	(s_hs_builtin_signature *)&g_44d744,
	(s_hs_builtin_signature *)&g_44d754,
	(s_hs_builtin_signature *)&g_44d764,
	(s_hs_builtin_signature *)&g_44d774,
	(s_hs_builtin_signature *)&g_44d784,
	(s_hs_builtin_signature *)&g_44d794,
	(s_hs_builtin_signature *)&g_44d7a4,
	(s_hs_builtin_signature *)&g_44d7b4,
	(s_hs_builtin_signature *)&g_44d7c4,
	(s_hs_builtin_signature *)&g_44d7d8,
	(s_hs_builtin_signature *)&g_44d7e8,
	(s_hs_builtin_signature *)&g_44d7fc,
	(s_hs_builtin_signature *)&g_44d810,
	(s_hs_builtin_signature *)&g_44d820,
	(s_hs_builtin_signature *)&g_44d834,
	(s_hs_builtin_signature *)&g_44d844,
	(s_hs_builtin_signature *)&g_44d854,
	(s_hs_builtin_signature *)&g_44d86c,
	(s_hs_builtin_signature *)&g_44d888,
	(s_hs_builtin_signature *)&g_44d89c,
	(s_hs_builtin_signature *)&g_44d8b0,
	(s_hs_builtin_signature *)&g_44d8c4,
	(s_hs_builtin_signature *)&g_44d8d8,
	(s_hs_builtin_signature *)&g_44d8e8,
	(s_hs_builtin_signature *)&g_44d8f8,
	(s_hs_builtin_signature *)&g_44d90c,
	(s_hs_builtin_signature *)&g_44d920,
	(s_hs_builtin_signature *)&g_44d934,
	(s_hs_builtin_signature *)&g_44d948,
	(s_hs_builtin_signature *)&g_44d95c,
	(s_hs_builtin_signature *)&g_44d970,
	(s_hs_builtin_signature *)&g_44d984,
	(s_hs_builtin_signature *)&g_44d998,
	(s_hs_builtin_signature *)&g_44d9b0,
	(s_hs_builtin_signature *)&g_44d9c0,
	(s_hs_builtin_signature *)&g_44d9d0,
	(s_hs_builtin_signature *)&g_44d9e0,
	(s_hs_builtin_signature *)&g_44d9f0,
	(s_hs_builtin_signature *)&g_44da00,
	(s_hs_builtin_signature *)&g_44da10,
	(s_hs_builtin_signature *)&g_44da20,
	(s_hs_builtin_signature *)&g_44da30,
	(s_hs_builtin_signature *)&g_44da44,
	(s_hs_builtin_signature *)&g_44da54,
	(s_hs_builtin_signature *)&g_44da64,
	(s_hs_builtin_signature *)&g_44da74,
	(s_hs_builtin_signature *)&g_44da88,
	(s_hs_builtin_signature *)&g_44da9c,
	(s_hs_builtin_signature *)&g_44dab0,
	(s_hs_builtin_signature *)&g_44dac4,
	(s_hs_builtin_signature *)&g_44dad8,
	(s_hs_builtin_signature *)&g_44daec,
	(s_hs_builtin_signature *)&g_44dafc,
	(s_hs_builtin_signature *)&g_44db0c,
	(s_hs_builtin_signature *)&g_44db20,
	(s_hs_builtin_signature *)&g_44db38,
	(s_hs_builtin_signature *)&g_44db50,
	(s_hs_builtin_signature *)&g_44db60,
	(s_hs_builtin_signature *)&g_44db70,
	(s_hs_builtin_signature *)&g_44db80,
	(s_hs_builtin_signature *)&g_44db90,
	(s_hs_builtin_signature *)&g_44dba4,
	(s_hs_builtin_signature *)&g_44dbb8,
	(s_hs_builtin_signature *)&g_44dbcc,
	(s_hs_builtin_signature *)&g_44dbe0,
	(s_hs_builtin_signature *)&g_44dbf4,
	(s_hs_builtin_signature *)&g_44dc08,
	(s_hs_builtin_signature *)&g_44dc18,
	(s_hs_builtin_signature *)&g_44dc2c,
	(s_hs_builtin_signature *)&g_44dc3c,
	(s_hs_builtin_signature *)&g_44dc50,
	(s_hs_builtin_signature *)&g_44dc60,
	(s_hs_builtin_signature *)&g_44dc70,
	(s_hs_builtin_signature *)&g_44dc80,
	(s_hs_builtin_signature *)&g_44dc94,
	(s_hs_builtin_signature *)&g_44dca4,
	(s_hs_builtin_signature *)&g_44dcb4,
	(s_hs_builtin_signature *)&g_44dcc8,
	(s_hs_builtin_signature *)&g_44dcdc,
	(s_hs_builtin_signature *)&g_44dcec,
	(s_hs_builtin_signature *)&g_44dd00,
	(s_hs_builtin_signature *)&g_44dd10,
	(s_hs_builtin_signature *)&g_44dd24,
	(s_hs_builtin_signature *)&g_44dd34,
	(s_hs_builtin_signature *)&g_44dd48,
	(s_hs_builtin_signature *)&g_44dd5c,
	(s_hs_builtin_signature *)&g_44dd70,
	(s_hs_builtin_signature *)&g_44dd80,
	(s_hs_builtin_signature *)&g_44dd90,
	(s_hs_builtin_signature *)&g_44dda0,
	(s_hs_builtin_signature *)&g_44ddb0,
	(s_hs_builtin_signature *)&g_44ddc0,
	(s_hs_builtin_signature *)&g_44ddd0,
	(s_hs_builtin_signature *)&g_44dde0,
	(s_hs_builtin_signature *)&g_44ddf0,
	(s_hs_builtin_signature *)&g_44de00,
	(s_hs_builtin_signature *)&g_44de10,
	(s_hs_builtin_signature *)&g_44de30,
	(s_hs_builtin_signature *)&g_44de44,
	(s_hs_builtin_signature *)&g_44de5c,
	(s_hs_builtin_signature *)&g_44de74,
	(s_hs_builtin_signature *)&g_44de90,
	(s_hs_builtin_signature *)&g_44dea8,
	(s_hs_builtin_signature *)&g_44debc,
	(s_hs_builtin_signature *)&g_44ded0,
	(s_hs_builtin_signature *)&g_44dee4,
	(s_hs_builtin_signature *)&g_44def8,
	(s_hs_builtin_signature *)&g_44df10,
	(s_hs_builtin_signature *)&g_44df24,
	(s_hs_builtin_signature *)&g_44df3c,
	(s_hs_builtin_signature *)&g_44df50,
	(s_hs_builtin_signature *)&g_44df64,
	(s_hs_builtin_signature *)&g_44df78,
	(s_hs_builtin_signature *)&g_44df8c,
	(s_hs_builtin_signature *)&g_44df9c,
	(s_hs_builtin_signature *)&g_44dfb0,
	(s_hs_builtin_signature *)&g_44dfc4,
	(s_hs_builtin_signature *)&g_44dfd8,
	(s_hs_builtin_signature *)&g_44dff0,
	(s_hs_builtin_signature *)&g_44e008,
	(s_hs_builtin_signature *)&g_44e01c,
	(s_hs_builtin_signature *)&g_44e030,
	(s_hs_builtin_signature *)&g_44e044,
	(s_hs_builtin_signature *)&g_44e058,
	(s_hs_builtin_signature *)&g_44e06c,
	(s_hs_builtin_signature *)&g_44e080,
	(s_hs_builtin_signature *)&g_44e094,
	(s_hs_builtin_signature *)&g_44e0a8,
	(s_hs_builtin_signature *)&g_44e0bc,
	(s_hs_builtin_signature *)&g_44e0d0,
	(s_hs_builtin_signature *)&g_44e0e4,
	(s_hs_builtin_signature *)&g_44e0f8,
	(s_hs_builtin_signature *)&g_44e108,
	(s_hs_builtin_signature *)&g_44e11c,
	(s_hs_builtin_signature *)&g_44e130,
	(s_hs_builtin_signature *)&g_44e144,
	(s_hs_builtin_signature *)&g_44e154,
	(s_hs_builtin_signature *)&g_44e164,
	(s_hs_builtin_signature *)&g_44e174,
	(s_hs_builtin_signature *)&g_44e18c,
	(s_hs_builtin_signature *)&g_44e1a4,
	(s_hs_builtin_signature *)&g_44e1bc,
	(s_hs_builtin_signature *)&g_44e1d4,
	(s_hs_builtin_signature *)&g_44e1e8,
	(s_hs_builtin_signature *)&g_44e1fc,
	(s_hs_builtin_signature *)&g_44e210,
	(s_hs_builtin_signature *)&g_44e224,
	(s_hs_builtin_signature *)&g_44e234,
	(s_hs_builtin_signature *)&g_44e248,
	(s_hs_builtin_signature *)&g_44e25c,
	(s_hs_builtin_signature *)&g_44e270,
	(s_hs_builtin_signature *)&g_44e280,
	(s_hs_builtin_signature *)&g_44e290,
	(s_hs_builtin_signature *)&g_44e2a0,
	(s_hs_builtin_signature *)&g_44e2b8,
	(s_hs_builtin_signature *)&g_44e2d0,
	(s_hs_builtin_signature *)&g_44e2e4,
	(s_hs_builtin_signature *)&g_44e2f8,
	(s_hs_builtin_signature *)&g_44e30c,
	(s_hs_builtin_signature *)&g_44e320,
	(s_hs_builtin_signature *)&g_44e334,
	(s_hs_builtin_signature *)&g_44e348,
	(s_hs_builtin_signature *)&g_44e35c,
	(s_hs_builtin_signature *)&g_44e370,
	(s_hs_builtin_signature *)&g_44e384,
	(s_hs_builtin_signature *)&g_44e398,
	(s_hs_builtin_signature *)&g_44e3ac,
	(s_hs_builtin_signature *)&g_44e3bc,
	(s_hs_builtin_signature *)&g_44e3d0,
	(s_hs_builtin_signature *)&g_44e3e4,
	(s_hs_builtin_signature *)&g_44e3f8,
	(s_hs_builtin_signature *)&g_44e40c,
	(s_hs_builtin_signature *)&g_44e424,
	(s_hs_builtin_signature *)&g_44e438,
	(s_hs_builtin_signature *)&g_44e44c,
	(s_hs_builtin_signature *)&g_44e45c,
	(s_hs_builtin_signature *)&g_44e470,
	(s_hs_builtin_signature *)&g_44e484,
	(s_hs_builtin_signature *)&g_44e494,
	(s_hs_builtin_signature *)&g_44e4a8,
	(s_hs_builtin_signature *)&g_44e4b8,
	(s_hs_builtin_signature *)&g_44e4cc,
	(s_hs_builtin_signature *)&g_44e4e0,
	(s_hs_builtin_signature *)&g_44e4f0,
	(s_hs_builtin_signature *)&g_44e504,
	(s_hs_builtin_signature *)&g_44e518,
	(s_hs_builtin_signature *)&g_44e528,
	(s_hs_builtin_signature *)&g_44e538,
	(s_hs_builtin_signature *)&g_44e550,
	(s_hs_builtin_signature *)&g_44e56c,
	(s_hs_builtin_signature *)&g_44e57c,
	(s_hs_builtin_signature *)&g_44e590,
	(s_hs_builtin_signature *)&g_44e5a8,
	(s_hs_builtin_signature *)&g_44e5c0,
	(s_hs_builtin_signature *)&g_44e5dc,
	(s_hs_builtin_signature *)&g_44e5f8,
	(s_hs_builtin_signature *)&g_44e610,
	(s_hs_builtin_signature *)&g_44e628,
	(s_hs_builtin_signature *)&g_44e640,
	(s_hs_builtin_signature *)&g_44e658,
	(s_hs_builtin_signature *)&g_44e670,
	(s_hs_builtin_signature *)&g_44e688,
	(s_hs_builtin_signature *)&g_44e6a0,
	(s_hs_builtin_signature *)&g_44e6b8,
	(s_hs_builtin_signature *)&g_44e6cc,
	(s_hs_builtin_signature *)&g_44e6dc,
	(s_hs_builtin_signature *)&g_44e6ec,
	(s_hs_builtin_signature *)&g_44e700,
	(s_hs_builtin_signature *)&g_44e714,
	(s_hs_builtin_signature *)&g_44e734,
	(s_hs_builtin_signature *)&g_44e748,
	(s_hs_builtin_signature *)&g_44e75c,
	(s_hs_builtin_signature *)&g_44e76c,
	(s_hs_builtin_signature *)&g_44e780,
	(s_hs_builtin_signature *)&g_44e794,
	(s_hs_builtin_signature *)&g_44e7ac,
	(s_hs_builtin_signature *)&g_44e7c0,
	(s_hs_builtin_signature *)&g_44e7d0,
	(s_hs_builtin_signature *)&g_44e7f0,
	(s_hs_builtin_signature *)&g_44e800,
	(s_hs_builtin_signature *)&g_44e818,
	(s_hs_builtin_signature *)&g_44e82c,
	(s_hs_builtin_signature *)&g_44e844,
	(s_hs_builtin_signature *)&g_44e860,
	(s_hs_builtin_signature *)&g_44e874,
	(s_hs_builtin_signature *)&g_44e884,
	(s_hs_builtin_signature *)&g_44e898,
	(s_hs_builtin_signature *)&g_44e8a8,
	(s_hs_builtin_signature *)&g_44e8bc,
	(s_hs_builtin_signature *)&g_44e8d0,
	(s_hs_builtin_signature *)&g_44e8e0,
	(s_hs_builtin_signature *)&g_44e8f4,
	(s_hs_builtin_signature *)&g_44e908,
	(s_hs_builtin_signature *)&g_44e918,
	(s_hs_builtin_signature *)&g_44e92c,
	(s_hs_builtin_signature *)&g_44e940,
	(s_hs_builtin_signature *)&g_44e954,
	(s_hs_builtin_signature *)&g_44e968,
	(s_hs_builtin_signature *)&g_44e978,
	(s_hs_builtin_signature *)&g_44e98c,
	(s_hs_builtin_signature *)&g_44e9a0,
	(s_hs_builtin_signature *)&g_44e9b4,
	(s_hs_builtin_signature *)&g_44e9c8,
	(s_hs_builtin_signature *)&g_44e9dc,
	(s_hs_builtin_signature *)&g_44e9f0,
	(s_hs_builtin_signature *)&g_44ea04,
	(s_hs_builtin_signature *)&g_44ea18,
	(s_hs_builtin_signature *)&g_44ea2c,
	(s_hs_builtin_signature *)&g_44ea40,
	(s_hs_builtin_signature *)&g_44ea54,
	(s_hs_builtin_signature *)&g_44ea68,
	(s_hs_builtin_signature *)&g_44ea80,
	(s_hs_builtin_signature *)&g_44ea94,
	(s_hs_builtin_signature *)&g_44eaa4,
	(s_hs_builtin_signature *)&g_44eab8,
	(s_hs_builtin_signature *)&g_44eacc,
	(s_hs_builtin_signature *)&g_44eae0,
	(s_hs_builtin_signature *)&g_44eaf0,
	(s_hs_builtin_signature *)&g_44eb04,
	(s_hs_builtin_signature *)&g_44eb14,
	(s_hs_builtin_signature *)&g_44eb24,
	(s_hs_builtin_signature *)&g_44eb34,
	(s_hs_builtin_signature *)&g_44eb44,
	(s_hs_builtin_signature *)&g_44eb54,
	(s_hs_builtin_signature *)&g_44eb64,
	(s_hs_builtin_signature *)&g_44eb74,
	(s_hs_builtin_signature *)&g_44eb88,
	(s_hs_builtin_signature *)&g_44eb9c,
	(s_hs_builtin_signature *)&g_44ebb0,
	(s_hs_builtin_signature *)&g_44ebc4,
	(s_hs_builtin_signature *)&g_44ebd8,
	(s_hs_builtin_signature *)&g_44ebe8,
	(s_hs_builtin_signature *)&g_44ebf8,
	(s_hs_builtin_signature *)&g_44ec08,
	(s_hs_builtin_signature *)&g_44ec1c,
	(s_hs_builtin_signature *)&g_44ec30,
	(s_hs_builtin_signature *)&g_44ec44,
	(s_hs_builtin_signature *)&g_44ec58,
	(s_hs_builtin_signature *)&g_44ec6c,
	(s_hs_builtin_signature *)&g_44ec80,
	(s_hs_builtin_signature *)&g_44ec90,
	(s_hs_builtin_signature *)&g_44eca4,
	(s_hs_builtin_signature *)&g_44ecb4,
	(s_hs_builtin_signature *)&g_44ecc4,
	(s_hs_builtin_signature *)&g_44ecd8,
	(s_hs_builtin_signature *)&g_44ecec,
	(s_hs_builtin_signature *)&g_44ed00,
	(s_hs_builtin_signature *)&g_44ed14,
	(s_hs_builtin_signature *)&g_44ed28,
	(s_hs_builtin_signature *)&g_44ed3c,
	(s_hs_builtin_signature *)&g_44ed4c,
	(s_hs_builtin_signature *)&g_44ed60,
	(s_hs_builtin_signature *)&g_44ed70,
	(s_hs_builtin_signature *)&g_44ed80,
	(s_hs_builtin_signature *)&g_44ed94,
	(s_hs_builtin_signature *)&g_44eda8,
	(s_hs_builtin_signature *)&g_44edbc,
	(s_hs_builtin_signature *)&g_44edcc,
	(s_hs_builtin_signature *)&g_44eddc,
	(s_hs_builtin_signature *)&g_44edec,
	(s_hs_builtin_signature *)&g_44edfc,
	(s_hs_builtin_signature *)&g_44ee10,
	(s_hs_builtin_signature *)&g_44ee24,
	(s_hs_builtin_signature *)&g_44ee34,
	(s_hs_builtin_signature *)&g_44ee48,
	(s_hs_builtin_signature *)&g_44ee5c,
	(s_hs_builtin_signature *)&g_44ee70,
	(s_hs_builtin_signature *)&g_44ee80,
	(s_hs_builtin_signature *)&g_44ee90,
	(s_hs_builtin_signature *)&g_44eea0,
	(s_hs_builtin_signature *)&g_44eeb0,
	(s_hs_builtin_signature *)&g_44eecc,
	(s_hs_builtin_signature *)&g_44eee8,
	(s_hs_builtin_signature *)&g_44eef8,
	(s_hs_builtin_signature *)&g_44ef0c,
	(s_hs_builtin_signature *)&g_44ef20,
	(s_hs_builtin_signature *)&g_44ef34,
	(s_hs_builtin_signature *)&g_44ef48,
	(s_hs_builtin_signature *)&g_44ef5c,
	(s_hs_builtin_signature *)&g_44ef70,
	(s_hs_builtin_signature *)&g_44ef84,
	(s_hs_builtin_signature *)&g_44ef98,
	(s_hs_builtin_signature *)&g_44efac,
	(s_hs_builtin_signature *)&g_44efc0,
	(s_hs_builtin_signature *)&g_44efd0,
	(s_hs_builtin_signature *)&g_44efe0,
	(s_hs_builtin_signature *)&g_44eff4,
	(s_hs_builtin_signature *)&g_44f008,
	(s_hs_builtin_signature *)&g_44f01c,
	(s_hs_builtin_signature *)&g_44f030,
	(s_hs_builtin_signature *)&g_44f044,
	(s_hs_builtin_signature *)&g_44f058,
	(s_hs_builtin_signature *)&g_44f068,
	(s_hs_builtin_signature *)&g_44f07c,
	(s_hs_builtin_signature *)&g_44f090,
	(s_hs_builtin_signature *)&g_44f0a4,
	(s_hs_builtin_signature *)&g_44f0b8,
	(s_hs_builtin_signature *)&g_44f0cc,
	(s_hs_builtin_signature *)&g_44f0e0,
	(s_hs_builtin_signature *)&g_44f0f4,
	(s_hs_builtin_signature *)&g_44f108,
	(s_hs_builtin_signature *)&g_44f11c,
	(s_hs_builtin_signature *)&g_44f130,
	(s_hs_builtin_signature *)&g_44f144,
	(s_hs_builtin_signature *)&g_44f158,
	(s_hs_builtin_signature *)&g_44f16c,
	(s_hs_builtin_signature *)&g_44f184,
	(s_hs_builtin_signature *)&g_44f198,
	(s_hs_builtin_signature *)&g_44f1b0,
	(s_hs_builtin_signature *)&g_44f1c0,
	(s_hs_builtin_signature *)&g_44f1d8,
	(s_hs_builtin_signature *)&g_44f1f0,
	(s_hs_builtin_signature *)&g_44f204,
	(s_hs_builtin_signature *)&g_44f218,
	(s_hs_builtin_signature *)&g_44f22c,
	(s_hs_builtin_signature *)&g_44f240,
	(s_hs_builtin_signature *)&g_44f254,
	(s_hs_builtin_signature *)&g_44f268,
	(s_hs_builtin_signature *)&g_44f27c,
	(s_hs_builtin_signature *)&g_44f290,
	(s_hs_builtin_signature *)&g_44f2a4,
	(s_hs_builtin_signature *)&g_44f2b8,
	(s_hs_builtin_signature *)&g_44f2cc,
	(s_hs_builtin_signature *)&g_44f2e0,
	(s_hs_builtin_signature *)&g_44f2f8,
	(s_hs_builtin_signature *)&g_44f310,
	(s_hs_builtin_signature *)&g_44f328,
	(s_hs_builtin_signature *)&g_44f340,
	(s_hs_builtin_signature *)&g_44f350,
	(s_hs_builtin_signature *)&g_44f360,
	(s_hs_builtin_signature *)&g_44f370,
	(s_hs_builtin_signature *)&g_44f384,
	(s_hs_builtin_signature *)&g_44f398,
	(s_hs_builtin_signature *)&g_44f3ac,
	(s_hs_builtin_signature *)&g_44f3c0,
	(s_hs_builtin_signature *)&g_44f3d0,
	(s_hs_builtin_signature *)&g_44f3e8,
	(s_hs_builtin_signature *)&g_44f400,
	(s_hs_builtin_signature *)&g_44f414,
	(s_hs_builtin_signature *)&g_44f428,
	(s_hs_builtin_signature *)&g_44f43c,
	(s_hs_builtin_signature *)&g_44f458,
	(s_hs_builtin_signature *)&g_44f468,
	(s_hs_builtin_signature *)&g_44f478,
	(s_hs_builtin_signature *)&g_44f488,
	(s_hs_builtin_signature *)&g_44f49c,
	(s_hs_builtin_signature *)&g_44f4b0,
	(s_hs_builtin_signature *)&g_44f4c4,
	(s_hs_builtin_signature *)&g_44f4dc,
	(s_hs_builtin_signature *)&g_44f4f0,
	(s_hs_builtin_signature *)&g_44f504,
	(s_hs_builtin_signature *)&g_44f514,
	(s_hs_builtin_signature *)&g_44f528,
	(s_hs_builtin_signature *)&g_44f53c,
	(s_hs_builtin_signature *)&g_44f550,
	(s_hs_builtin_signature *)&g_44f564,
	(s_hs_builtin_signature *)&g_44f578,
	(s_hs_builtin_signature *)&g_44f58c,
	(s_hs_builtin_signature *)&g_44f5a0,
	(s_hs_builtin_signature *)&g_44f5b4,
	(s_hs_builtin_signature *)&g_44f5c8,
	(s_hs_builtin_signature *)&g_44f5dc,
	(s_hs_builtin_signature *)&g_44f5f0,
	(s_hs_builtin_signature *)&g_44f604,
	(s_hs_builtin_signature *)&g_44f614,
	(s_hs_builtin_signature *)&g_44f624,
	(s_hs_builtin_signature *)&g_44f638,
	(s_hs_builtin_signature *)&g_44f64c,
	(s_hs_builtin_signature *)&g_44f660,
	(s_hs_builtin_signature *)&g_44f670,
	(s_hs_builtin_signature *)&g_44f680,
	(s_hs_builtin_signature *)&g_44f694,
	(s_hs_builtin_signature *)&g_44f6a4,
};
t_hs_type_cast_proc g_4f5770[k_hs_type_count * k_hs_type_count];

long object_from_scenario_name(short index);
#if GAME_BUILD
extern short const g_445710[62]; /* each type's size in bytes (hs_script_execution.cpp) */
#endif

/* stores a value, cast to the type the parent wants, in the frame below the
   thread's top frame and pops the top frame */
// @retail 0x209ae0
void hs_thread_return_value(long thread_index, long value)
{
	long absolute_index = thread_index & 0xffff;
	s_hs_thread *thread = &((s_hs_thread *)g_4f9384->data)[absolute_index];
	short returned_type;
	s_hs_expression_node *node = &((s_hs_expression_node *)g_4f9394->data)[thread->frame->expression_node_index & 0xffff];
	short wanted_type;

	if (!(node->flags & _hs_expression_node_flag_script_call))
		returned_type = g_4744e0[node->function_index]->return_type;
	else
		returned_type = ((s_hs_scenario *)g_4e0350)->scripts[node->script_index].return_type;
	wanted_type = node->type;

#if GAME_BUILD
	/* A function sets as many bytes of the word as its result's type has (g_445710, the sizes the game's own
	   comparison reads); retail stores the others as its stack had them. Here they follow from the bytes that
	   were set, a byte's as zero and a short's as its sign, so every build stores one word: port/README.md,
	   "Host differences". A script's own result, and one a function only hands on, went through here when a
	   function made it. */
	if (!(node->flags & _hs_expression_node_flag_script_call))
	{
		if (g_445710[returned_type] == 1)
			value = (byte)value;
		else if (g_445710[returned_type] == 2)
			value = (short)value;
	}
#endif
	if (returned_type != wanted_type && returned_type != _hs_type_passthrough)
	{
		if (wanted_type < _hs_type_object_name)
		{
			if (wanted_type >= _hs_type_object && wanted_type <= _hs_type_scenery)
			{
				if (returned_type >= _hs_type_object_name && returned_type <= _hs_type_scenery_name)
					value = object_from_scenario_name((short)value);
			}
			else
			{
				value = g_4f5770[wanted_type * k_hs_type_count + returned_type](value);
			}
		}
		else if (wanted_type > _hs_type_scenery_name)
		{
			if (wanted_type >= _hs_type_object && wanted_type <= _hs_type_scenery)
			{
				if (returned_type >= _hs_type_object_name && returned_type <= _hs_type_scenery_name)
					value = object_from_scenario_name((short)value);
			}
			else
			{
				value = g_4f5770[wanted_type * k_hs_type_count + returned_type](value);
			}
		}
	}

	*thread->frame->next->result = value;
	thread = &((s_hs_thread *)g_4f9384->data)[absolute_index];
	thread->frame = thread->frame->next;
}

/* ---- popping frames and waking threads ---- */

/* pops the thread's top frame */
// @retail 0x209c60
void hs_thread_frame_pop(long thread_index)
{
	s_hs_thread *thread = &((s_hs_thread *)g_4f9384->data)[thread_index & 0xffff];
	thread->frame = thread->frame->next;
}

/* wakes a thread that has not finished: restores the sleep another script
   overrode, or ends a sleep until a condition by popping its frames */
// @retail 0x209c80
void __stdcall hs_thread_wake(long thread_index)
{
	s_hs_thread *thread = &((s_hs_thread *)g_4f9384->data)[thread_index & 0xffff];
	if (thread->sleep_until != k_hs_thread_finished)
	{
		thread->sleep_until = 0;
		if (thread->flags & _hs_thread_flag_sleep_overridden)
		{
			thread->sleep_until = thread->saved_sleep_until;
			thread->flags &= ~_hs_thread_flag_sleep_overridden;
		}
		else
		{
			s_hs_frame *frame = thread->frame;
			if (frame->expression_node_index != NONE &&
				((s_hs_expression_node *)g_4f9394->data)[frame->expression_node_index & 0xffff].function_index == k_hs_function_sleep_until_condition)
			{
				hs_thread_frame_pop(thread_index);
			}
			else
			{
				frame = frame->next;
				if (frame && frame->expression_node_index != NONE &&
					((s_hs_expression_node *)g_4f9394->data)[frame->expression_node_index & 0xffff].function_index == k_hs_function_sleep_until_condition)
				{
					hs_thread_frame_pop(thread_index);
					hs_thread_frame_pop(thread_index);
					thread->flags &= ~_hs_thread_flag_initialize;
				}
			}
		}
	}
}
