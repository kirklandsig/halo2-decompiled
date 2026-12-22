#include "unknown_4cf790.h"
// @flags /O2 /arch:SSE /Gr
#include <string.h>
#include "unknown_11c920.h"
#include "unknown_0662e0.h"
#include "unknown_059ad0.h"
#include "globals.h"
#include <xtl.h>
#include <xonline.h>

/* The two vtables at 0x450b44 (slots 0..8 and 9..16) belong to two small
   helper classes sharing one layout; only the slots decompiled so far have
   bodies, the others are placeholders. */

#include "session_searches.h"
#include "online_tasks.h"

// @retail 0x72db0
void c_helper_a::v0(long a, long b)
{
	source = (s_helper_source *)a;
	ba = 0;
	lc = NONE;
	l14 = NONE;
	l1c = NONE;
	l10 = 0;
	l18 = 0;
	l20 = 0;
	l2c = b;
	b30 = 0;
	b9 = 0;
	b8 = 1;
}

// @retail 0x73750
void c_helper_update::v8(long a)
{
	source = (s_helper_source *)a;
	ba = 0;
	lc = NONE;
	l10 = 0;
	l14 = NONE;
	l18 = 0;
	l1c = NONE;
	l20 = 0;
	l2c = 3;
	b30 = 0;
	b9 = 0;
	b8 = 1;
}

// @retail 0x73790
long c_helper_a::v4()
{
	return 60000;
}

// @retail 0x73820
bool c_helper_a::v7()
{
	bool result = false;

	if (b9)
	{
		if (source->type != 0)
		{
			s_helper_game *game = source->game;

			long mode = game->mode;

			if (mode == 5 || mode == 6 || mode == 7 || mode == 8)
			{
				if (game->l18 != 0)
					result = true;
			}
			else
			{
				volatile long local_0 = mode;
			}
		}
	}
	return result;
}

// @retail 0x73860
void c_helper_a::v3(s_helper_output *out)
{
	s_helper_game *game = source->game;

	memset(out, 0, sizeof(s_helper_output));
	out->l0 = out->l4 = out->l8 = out->lc = 0;
	out->l10 = NONE;
	out->l14 = NONE;
	long bits = 16;
	if (game->mode > 2 && game->mode <= 8)
		bits = game->l4994;
	bits -= game->l1118;
	out->l24 = 0;
	out->l1c = NONE;
	out->l20 = NONE;
	out->l18 = bits;
	out->l28 = (1 << bits) - 1;
}

// @retail 0x738d0
long c_helper_a::v6()
{
	long result = g_network_configuration.valueca0;
	long type = source->type;

	if (type == 3 || type == 8)
		result = g_network_configuration.valueca4;
	return result;
}

// @retail 0x73350
long c_helper_b::v4()
{
	return g_network_configuration.valuec94;
}

// @retail 0x73470
long c_helper_b::v6()
{
	return g_network_configuration.valuec9c;
}

void function_6b640(long task_index);

struct s_xnet_registry_entry
{
	bool valid;
	byte unknown1[7];
	XNKID kid;
	XNKEY key;
};



// @retail 0x72df0
void function_72df0(c_helper_a *helper)
{
	if (helper->ba)
	{
		if (helper->l14 != NONE)
		{
			function_6b640(helper->l14);
			helper->l14 = NONE;
		}
		s_xnet_registry_entry *entry = &g_4cf7d4[helper->l2c];
		if (entry->valid)
		{
			XNetUnregisterKey(&entry->kid);
			entry->valid = false;
		}
		helper->ba = false;
	}
}

struct s_online_match_session;
long online_match_session_create(const s_online_match_session *session);

#pragma inline_depth(0)
// @retail 0x72e40
void function_72e40(c_helper_a *helper)
{
	long last = helper->l10;
	if (!last || (long)(g_510548 ? g_51054c : GetTickCount()) - last >= g_network_configuration.valuec90)
	{
		if (helper->lc != NONE)
		{
			function_6b640(helper->lc);
			helper->lc = NONE;
		}
		if (helper->l14 != NONE)
		{
			function_6b640(helper->l14);
			helper->l14 = NONE;
		}
		function_72df0(helper);
		if (!helper->b30)
		{
			memset(&helper->info, 0, sizeof(helper->info));
			helper->v3(&helper->info.output);
			helper->lc = online_match_session_create((const s_online_match_session *)&helper->info);
			if (helper->lc == NONE) memset(&helper->info, 0, sizeof(helper->info));
			helper->l10 = g_510548 ? g_51054c : GetTickCount();
		}
	}
}
#pragma inline_depth(255)

// @retail 0x73310
void c_helper_a::v1()
{
	if (lc != NONE)
	{
		function_6b640(lc);
		lc = NONE;
	}
	if (l14 != NONE)
	{
		function_6b640(l14);
		l14 = NONE;
	}
	b8 = false;
}

bool online_match_session_get_info(long task_index, s_online_match_session_info *info);
bool transport_security_register_key(long index, long local, bool host, const XNKID *kid, const XNKEY *key);

struct s_72f00
{
	unsigned __int64 field_0 : 64;
};

// @retail 0x72f00
void function_72f00(c_helper_a *helper)
{
	if (helper->lc != NONE && online_match_session_get_info(helper->lc, &helper->info))
	{
		const s_long_pair *id = (const s_long_pair *)&helper->info.session_id;
		if (((const s_72f00 *)id)->field_0 != 0 && *(long *)&helper->info.key != 0)
		{
			helper->ba = true;
			helper->b30 = true;
			if (!transport_security_register_key(helper->l2c, 0, false, &helper->info.session_id, &helper->info.key))
				helper->ba = false;
		}
		if (helper->lc != NONE)
		{
			function_6b640(helper->lc);
			helper->lc = NONE;
		}
	}
}

// @retail 0x737b0
void function_737b0(c_helper_a *helper)
{
	if (helper->v7())
	{
		c_class_58d20 *game = (c_class_58d20 *)helper->source->game;
		const s_long_pair *previous = NULL;
		if (game->state > 2 && game->state <= 8 && game->flag4998)
			previous = &game->data4999;
		const s_long_pair *current = NULL;
		if (helper->ba)
			current = (const s_long_pair *)&helper->info.session_id;
		if (current != previous && (!current || !previous || memcmp(current, previous, sizeof(*current)) != 0))
			game->set_data_4999(current);
	}
}

// @retail 0x746b0
long function_746b0(long current, long previous, long first, long second)
{
	long result = 0;
	long difference = current - previous + 127;
	short *scale = NULL;
	short *offset;
	byte *weight;
	if (first != NONE && (second == NONE || first < second))
	{
		scale = g_network_configuration.value378;
		offset = (short *)g_network_configuration.valueb74;
		weight = (byte *)g_network_configuration.value9f4;
	}
	else if (second != NONE && (first == NONE || second < first))
	{
		scale = g_network_configuration.value576;
		offset = (short *)g_network_configuration.valuea74;
		weight = (byte *)g_network_configuration.value974;
	}
	if (scale)
		result = scale[difference] * weight[current] / 100 + offset[current];
	return result;
}

struct s_surface_description
{
	long type;
	long field_4;
	dword field_8;
	char names[9][0x10];
	char descriptions[9][0x80];
	char field_51c[128];
	byte unknown59c[0x5a4 - 0x59c];
	long points[16];
	long field_5e4;
	bool flag_5e8;
	byte unknown5e9[3];
	long width;
	long height;
	long depth;
	long field_5f8;
	long field_5fc;
	long field_600;
	bool flag_604;
	byte unknown605[3];
	long field_608;
	long field_60c;
	byte unknown610[4];
};
struct s_game_variant_globals
{
	dword unknown0;
	dword flags;
	word count;
	word state;
	/* the rest of the pending message request (include/pending_messages.h,
	   0x2c-byte prefix) that the online file calls read and write */
	long unknown0c;
	long unknown10;
	long values[3];
	long pending_index;
	void *data;
	long size;
	long capacity;
};
extern s_surface_description g_551ae8[16];
extern s_game_variant_globals g_47d8f4;
bool function_1934f0(s_surface_description *variant);

// @retail 0x75790
bool __stdcall function_75790(dword identifier, long *index)
{
	bool result = false;
	for (long i = 0; i < 16 && !result; i++)
	{
		s_surface_description *variant = NULL;
		if (i >= 0 && i < 16 && g_47d8f4.count && (g_47d8f4.flags & 2) &&
			function_1934f0(&g_551ae8[i]))
			variant = &g_551ae8[i];
		if (variant && variant->field_8 == identifier)
		{
			*index = i;
			result = true;
		}
	}
	return result;
}

struct s_surface_description;
s_surface_description *function_192e60(long index);
long function_193300(s_surface_description *variant);
long network_session_get_maximum_players(c_class_58d20 *session);

// Matches in the full image since 0x64d70, which also calls 0x5b180, moved out of src/unknown_054fe0.cpp into
// src/unknown_064d70.cpp; this body is unchanged. Before the move the full image called 0x5b180 ahead of 0x193300 and
// kept the variant in EBP (33, 138 bytes against 134) while the reduced image matched. The move alone does it: a full
// check with 0x64d70's old body and flags in the new file already matched this function.
// @retail 0x73360
bool c_helper_b::v7()
{
	bool result = false;
	if (b9 && source->type == 6)
	{
		c_class_58d20 *game = (c_class_58d20 *)source->game;
		if (game->function_058d20() && game->type == 11)
		{
			c_class_58d20 *other = source->other_game;
			if (other->function_058d20())
			{
				long index = other->get_value_49c8();
				s_surface_description *variant = function_192e60(index);
				if (index != NONE && variant && network_session_get_maximum_players(other) <= function_193300(variant))
					result = true;
			}
		}
	}
	return result;
}

struct s_match_rating_entry
{
	bool active;
	signed char rank;
	short unknown02;
	short skill;
	short unknown06;
	long value;
	byte unknown0c[12];
};
struct s_match_rating_collection
{
	byte unknown00[0xdc4];
	s_match_rating_entry entries[16];
};

#pragma optimize("g", off)
static __forceinline long function_74721(const s_match_rating_entry *arg_0, long *arg_1, long *arg_2)
{
	long local_0 = arg_0->skill;
	long local_2 = arg_0->value;
	long local_1 = arg_0->rank;
	*arg_1 = local_0;
	*arg_2 = local_2;
	return local_1;
}
#pragma optimize("g", on)

extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)
// @retail 0x74720
long __stdcall function_74720(const s_match_rating_collection *collection, long selected)
{
	const s_match_rating_entry *current = &collection->entries[selected];
	struct s_74720
	{
		long field_0;
		long field_4;
		long field_8;
	} local_0;
	long count = 0;
	long total = 0;
	local_0.field_4 = function_74721(current, &local_0.field_0, &local_0.field_8);
	for (long i = 0; i < 16; i++)
	{
		const s_match_rating_entry *entry = &collection->entries[i];
		if (i != selected)
		{
			long other_skill = entry->skill;
			if (entry->active && other_skill != NONE)
			{
				long local_1 = entry->rank;
				_ReadWriteBarrier();
				long local_2 = *(volatile long *)&local_0.field_0;
				long local_3 = *(volatile long *)&local_0.field_4;
				total += function_746b0(local_2, other_skill, local_3, local_1);
				count++;
			}
		}
	}
	if (count > 0)
		total /= count;
	if (total + local_0.field_8 < 0)
		total = -local_0.field_8;
	if (total + local_0.field_8 > 0x3fffffff)
		total = 0x3fffffff - local_0.field_8;
	return total < g_network_configuration.valuec7c ? g_network_configuration.valuec7c :
		(total > g_network_configuration.valuec78 ? g_network_configuration.valuec78 : total);
}
#pragma function(_ReadWriteBarrier)

struct s_match_player_rating_entry
{
	bool active;
	byte unknown01[9];
	byte flags;
	byte unknown0b[0x8c - 0x0b];
	signed char team;
	byte unknown8d[7];
	long key;
	short skill;
	short unknown9a;
	long value;
	signed char rank;
	byte unknowna1[3];
};
/* per-player and per-team counters reported with a rating: three fifteen-bit counts */
struct s_rating_counters_player
{
	word first : 15;
	word : 1;
	byte unknown02[4];
	word second : 15;
	word : 1;
	word third : 15;
	word : 1;
	byte unknown0a[0x36a - 0xa];
};
struct s_rating_counters_team
{
	word first : 15;
	word : 1;
	byte unknown02[4];
	word second : 15;
	word : 1;
	word third : 15;
	word : 1;
	byte unknown0a[0x5a - 0xa];
};
struct s_match_player_rating_collection
{
	byte unknown00[4];
	long key;
	byte unknown08[0x12b - 8];
	bool team_mode;
	byte unknown12c[0x384 - 0x12c];
	s_match_player_rating_entry players[16];
	s_match_rating_entry teams[16];
	s_rating_counters_player player_counters[16];
	byte unknown45e4[0x49e4 - 0x45e4];
	s_rating_counters_team team_counters[16];
};

/* the rating change for a player: the average of what each active opponent is worth, kept within the
   configured bounds and within what the player's value can take */
// @retail 0x74800
long __stdcall function_74800(const s_match_player_rating_collection *collection, long selected)
{
	long key = collection->key;
	const s_match_player_rating_entry *current = &collection->players[selected];
	long count = 0;
	long skill = current->skill;
	long team = current->team;
	long value = current->value;
	bool team_mode = collection->team_mode;
	long total = 0;
	long rank;
	if (team_mode)
		rank = collection->teams[team].rank;
	else
		rank = current->rank;
	for (long i = 0; i < 16; i++)
	{
		const s_match_player_rating_entry *entry = &collection->players[i];
		if (entry->key == key)
		{
			long other_skill = entry->skill;
			if (entry->active && entry->team != NONE && !(entry->flags & 3) && other_skill != NONE)
			{
				long other_team = entry->team;
				long other_rank;
				if (team_mode)
					other_rank = collection->teams[other_team].rank;
				else
					other_rank = entry->rank;
				if (i != selected && other_team != team)
				{
					total += function_746b0(skill, other_skill, rank, other_rank);
					count++;
				}
			}
		}
	}
	if (count > 0)
		total /= count;
	if (value + total < 0)
		total = -value;
	if (value + total > 0x3fffffff)
		total = 0x3fffffff - value;
	return total < g_network_configuration.valuec7c ? g_network_configuration.valuec7c :
		(total > g_network_configuration.valuec78 ? g_network_configuration.valuec78 : total);
}

#include "online_round_state.h"
s_online_round_state g_online_round_state;

// @retail 0x73dc0
void function_73dc0(long value)
{
	if (g_510518)
	{
		if (g_510530 != NONE)
		{
			function_6b640(g_510530);
			g_510530 = NONE;
		}
		g_510518 = 0;
		g_510514 = value;
	}
}

extern long g_467214;
long online_task_get_logon_status(long task_index);

// @retail 0x73ae0
bool function_73ae0(unsigned __int64 *created_id)
{
	bool result = false;
	if (g_467214 != NONE)
	{
		switch (online_task_get_logon_status(g_467214))
		{
		case 1:
			if (SUCCEEDED(XOnlineArbitrationCreateRoundID(created_id)))
				result = true;
			break;
		}
	}
	return result;
}

// @retail 0x73b10
long __stdcall function_73b10(long a, long b)
{
	const long *a_reference = &a;
	long result = 0;
	if (g_510540.a == *a_reference && g_510540.b == b)
	{
		switch (g_510518)
		{
		case 1: result = 1; break;
		case 2: result = 2; break;
		case 3: result = 3; break;
		case 0:
			switch (g_510514)
			{
			case 0: result = 4; break;
			case 1: result = 5; break;
			case 2: result = 6; break;
			case 3: result = 7; break;
			case 4: result = 8; break;
			}
			break;
		}
	}
	return result;
}

long online_round_register(bool free_for_all, XNKID const *session_id, ULONGLONG const *round_key, long seconds);

// @retail 0x73bc0
void function_73bc0(const s_session_id *session_id, const s_session_id *round_key,
	__int64 arg_2, bool free_for_all)
{
	if (g_510518)
	{
		if (g_510530 != NONE)
		{
			function_6b640(g_510530);
			g_510530 = NONE;
		}
		g_510518 = 0;
		g_510514 = 4;
	}
	long task = online_round_register(free_for_all, (const XNKID *)session_id,
		(const ULONGLONG *)round_key, g_network_configuration.value374);
	g_510528 = *session_id;
	memcpy(&g_510520, round_key, sizeof(g_510520));
	g_510540 = *(const s_session_id *)&arg_2;
	g_510514 = 4;
	g_510534 = 0;
	g_510538 = NONE;
	g_51051c = false;
	g_51051d = false;
	g_510530 = task;
	if (task != NONE)
		g_510518 = 1;
	else
	{
		g_510518 = 0;
		g_510514 = 1;
	}
}

struct s_online_match_session;
long online_match_session_update(const s_online_match_session *session);

// @retail 0x73100
void function_73100(c_helper_a *helper)
{
	s_helper_output output;
	bool changed = false;
	helper->v3(&output);
	long last = helper->l18;
	if (!last || output.l28 != helper->info.output.l28 || output.l1c != helper->info.output.l1c || output.l20 != helper->info.output.l20)
		changed = true;
	long now = g_510548 ? g_51054c : GetTickCount();
	if ((now - last >= helper->v4() && memcmp(&helper->info.output, &output, sizeof(output)) != 0) || changed)
	{
		helper->info.output = output;
		helper->l14 = online_match_session_update((const s_online_match_session *)&helper->info);
		helper->l18 = g_510548 ? g_51054c : GetTickCount();
	}
}

long online_task_poll(long task_index);
bool online_task_continue_failed(long task_index);
struct s_search_session;
long online_match_session_delete(const s_search_session *session, bool *unavailable);
long function_75870(void);
long function_75890(long time);

// @retail 0x72f60
void function_72f60(c_helper_a *helper)
{
	if (helper->l1c != NONE)
	{
		bool clear = false;
		switch (online_task_poll(helper->l1c))
		{
		case 0:
			break;
		case 1:
			break;
		case 2:
			function_6b640(helper->l1c);
			helper->l1c = NONE;
			clear = true;
			break;
		case 3:
			if (!online_task_continue_failed(helper->l1c))
				clear = true;
			function_6b640(helper->l1c);
			helper->l1c = NONE;
			break;
		case 4:
			function_6b640(helper->l1c);
			helper->l1c = NONE;
			break;
		case 5:
			clear = false;
			helper->l1c = NONE;
			break;
		default:
			helper->l1c = NONE;
			break;
		}
		if (clear)
		{
			memset(&helper->info, 0, sizeof(helper->info));
			helper->b30 = false;
		}
	}
	if (!helper->ba && helper->b30 && helper->l1c == NONE && helper->b9 &&
		(!helper->l20 || function_75890(helper->l20) >= 3000))
	{
		bool unavailable;
		helper->l1c = online_match_session_delete((const s_search_session *)&helper->info, &unavailable);
		if (unavailable)
		{
			memset(&helper->info, 0, sizeof(helper->info));
			helper->b30 = false;
		}
		helper->l20 = function_75870();
	}
}

struct s_search_value
{
	bool valid;
	byte unknown01[3];
	long value;
};

struct s_search_player_values
{
	long state;
	long time;
	s_search_value values[6];
	byte unknown38[0x98 - 0x38];
};

struct s_search_value_group
{
	byte unknown00[4];
	XUID owner;
	XUID team;
	s_search_player_values players[16];
};

struct s_cache_property
{
	word id;
	word unknown02;
	long type;
	long value;
	long unknown0c;
};
struct s_cache_property_record
{
	XUID identity;
	long type;
	dword count;
	s_cache_property *properties;
};

/* the search value globals (0x509450, 0x70f8 bytes): set by the network
   initialize, cleared by the network dispose */
struct s_search_value_globals
{
	bool initialized;
	byte unknown01[3];
	s_search_value_group groups[5];
	long read_failures;
	long read_state;
	long read_time;
	long read_task;
	long read_record_count;
	s_cache_property_record read_records[80];
	long read_property_count;
	s_cache_property read_properties[480];
	long unknown55a8;
	byte read_buffers[2048];
	long write_state;
	long write_time;
	long write_task;
	long write_record_count;
	s_cache_property_record write_records[32];
	long write_property_count;
	s_cache_property write_properties[128];
	long unknown68c0;
	byte write_buffers[2048];
	byte unknown70c4[0x70f8 - 0x70c4];
};
s_search_value_globals g_509450;
#define g_509454 g_509450.groups
#pragma pack(push, 1)
struct s_session_interface_user
{
	bool valid;
	XUID xuid;
	byte unknown0d[3];
	long unknown10;
	byte properties[0x90];
	long unknowna4;
	long unknowna8[3];
	long unknownb4[3];
	long unknownc0[3];
	byte unknowncc[4];
};
#pragma pack(pop)

struct s_session_interface_globals
{
	bool initialized;
	byte unknown01;
	wchar_t machine_name[16];
	wchar_t session_name[32];
	bool unknown62;
	byte unknown63;
	union
	{
		byte unknown64[32];
		struct
		{
			byte unknown64_00[0x14];
			long unknown78;
		};
	};
	long unknown84;
	long unknown88;
	long unknown8c;
	long unknown90;
	long unknown94;
	long unknown98;
	s_session_interface_user users[4];
	long update3dc[3];
	long unknown3e8[3];
	long value3f4[3];
	byte data400[3][0x130];
	byte unknown790[0x7d4 - 0x790];
	void *session_manager;
};

extern s_session_interface_globals g_4cd868;

// @retail 0x73a10
bool function_73a10(long player, long group_index, long field, long *value)
{
	bool result = false;
	s_search_value_group *group = &g_509454[group_index];
	if (player >= 0 && player < 16 && g_47d8f4.count && (g_47d8f4.flags & 2) &&
		function_1934f0(&g_551ae8[player]))
	{
		s_search_player_values *values = &group->players[player];
		if (values->state == 3)
		{
			XUID xuid;
			if (g_4cd868.users[group_index].valid)
			{
				xuid = g_4cd868.users[group_index].xuid;
				if (memcmp(&group->owner, &xuid, sizeof(xuid)) == 0)
				{
					result = true;
					*value = values->values[field].value;
				}
			}
		}
	}
	return result;
}

const long g_46722c[6][2] =
{
	{0, 0x3fffffff}, {0, 127}, {0, 127},
	{0, 0x7fffffff}, {0, 0x7fffffff}, {0, 0x7fffffff}
};

// @retail 0x74970
long function_74970(long value, long previous)
{
	long level = 0;
	for (long i = 1; i < 128; i++)
	{
		if (value < g_network_configuration.value774[i])
		{
			if (level == previous - 1 && value > (g_network_configuration.value774[level] + g_network_configuration.value774[level + 1]) / 2)
				level = previous;
			return level;
		}
		level++;
	}
	return level;
}

// @retail 0x749b0
void function_749b0(long group, long player, long index, long value)
{
	if (value < g_46722c[index][0])
		value = g_46722c[index][0];
	else if (value > g_46722c[index][1])
		value = g_46722c[index][1];
	if (!g_509454[group].players[player].values[index].valid || value != g_509454[group].players[player].values[index].value)
	{
		g_509454[group].players[player].values[index].value = value;
		g_509454[group].players[player].values[index].valid = true;
	}
}

// @retail 0x74a00
void function_74a00(long group, long player, long index, long amount)
{
	if (g_509454[group].players[player].values[index].valid && amount)
	{
		long value = g_509454[group].players[player].values[index].value + amount;
		if (value < g_46722c[index][0])
			value = g_46722c[index][0];
		else if (value > g_46722c[index][1])
			value = g_46722c[index][1];
		g_509454[group].players[player].values[index].value = value;
	}
}

// @retail 0x74a60
void function_74a60(long group, long player, long index, long value)
{
	if (g_509454[group].players[player].values[index].valid)
	{
		long bounded = g_46722c[index][0];
		if (value >= bounded)
		{
			bounded = g_46722c[index][1];
			if (value <= bounded)
				bounded = value;
		}
		if (bounded > g_509454[group].players[player].values[index].value)
			g_509454[group].players[player].values[index].value = bounded;
	}
}

// @retail 0x739a0
void function_739a0(long group, long player)
{
	for (long i = 0; i < 5; i++)
	{
		if ((group == NONE || group == i) && g_509454[i].players[player].state == 3)
		{
			g_509454[i].players[player].state = 4;
			g_509454[i].players[player].time = g_510548 ? g_51054c : GetTickCount();
		}
	}
}

// @retail 0x731d0
void function_731d0(c_helper_a *helper)
{
	byte data[0x3fc];
	if (helper->listening && !helper->ba)
	{
		if (g_4cf8d4)
			XNetQosListen(&helper->info.session_id, NULL, 0, 0, 16);
		helper->listening = false;
	}
	if (helper->ba)
	{
		if (!helper->listening)
		{
			helper->listen_time = 0;
			if (g_4cf8d4 && XNetQosListen(&helper->info.session_id, NULL, 0, 0, 1) == 0)
			{
				if (g_4cf8d4)
					XNetQosListen(&helper->info.session_id, NULL, 0, 0, 5);
				helper->listening = true;
			}
		}
		if (!helper->listening)
			return;
		long last = helper->listen_time;
		if (!last || (long)(g_510548 ? g_51054c : GetTickCount()) - last >= g_network_configuration.valuec98)
		{
			long size = helper->v5(sizeof(data), data);
			if (g_4cf8d4)
				XNetQosListen(&helper->info.session_id, size > 0 ? data : NULL, size, 0, 5);
			long rate = helper->v6();
			if (g_4cf8d4)
				XNetQosListen(&helper->info.session_id, NULL, 0, rate, 9);
			helper->listen_time = g_510548 ? g_51054c : GetTickCount();
		}
	}
}

bool online_task_get_finished(long task_index, bool *succeeded);

struct s_query_batch
{
	long attribute_count;
	long unused04;
	XONLINE_STAT attributes[224];
	long operation_count;
	long unused_e0c;
	XONLINE_STAT_PROC operations[1];
};

static inline void query_stat_set(XONLINE_STAT *stat, word id, long value)
{
	stat->wID = id;
	stat->type = XONLINE_STAT_LONG;
	stat->lValue = value;
}

static inline void query_conditional_set(XONLINE_STAT_PROC *procedure, const XUID *xuid,
	dword leaderboard, byte comparison, const XONLINE_STAT *stat)
{
	procedure->wProcedureID = XONLINE_STAT_PROCID_CONDITIONAL;
	procedure->Conditional.xuid = *xuid;
	procedure->Conditional.dwLeaderBoardID = leaderboard;
	procedure->Conditional.bComparisonType = comparison;
	procedure->Conditional.StatToCompare = *stat;
}

static inline void query_update_set(XONLINE_STAT_PROC *procedure, word procedure_id, const XUID *xuid,
	dword leaderboard, dword conditional_index, dword stat_count, XONLINE_STAT *stats)
{
	procedure->wProcedureID = procedure_id;
	procedure->Update.dwConditionalIndex = conditional_index;
	procedure->Update.dwLeaderBoardID = leaderboard;
	procedure->Update.xuid = *xuid;
	procedure->Update.dwNumStats = stat_count;
	procedure->Update.pStats = stats;
}

// @retail 0x73e00
void function_73e00(long lower, s_query_batch *batch, const XUID *xuid, long value1,
	long value4, long value5, long value6, long upper, long count, const long *leaderboards)
{
	long attribute_count = batch->attribute_count;
	long operation_count = batch->operation_count;
	XONLINE_STAT *first = &batch->attributes[attribute_count];
	first[0].wID = 0xfffe;
	first[0].type = XONLINE_STAT_LONGLONG;
	first[0].llValue = value1;
	query_stat_set(&first[1], 1, value1);
	query_stat_set(&first[2], 4, value4);
	query_stat_set(&first[3], 5, value5);
	query_stat_set(&first[4], 6, value6);
	query_stat_set(&first[5], 2, lower);
	query_stat_set(&first[6], 3, lower);
	attribute_count += 7;
	XONLINE_STAT *second = &batch->attributes[attribute_count];
	second[0].wID = 0xfffe;
	second[0].type = XONLINE_STAT_LONGLONG;
	second[0].llValue = value1;
	query_stat_set(&second[1], 1, value1);
	query_stat_set(&second[2], 4, value4);
	query_stat_set(&second[3], 5, value5);
	query_stat_set(&second[4], 6, value6);
	attribute_count += 5;
	XONLINE_STAT *upper_first = &batch->attributes[attribute_count];
	query_stat_set(upper_first, 2, upper);
	attribute_count++;
	XONLINE_STAT *upper_second = &batch->attributes[attribute_count];
	query_stat_set(upper_second, 3, upper);
	attribute_count++;
	for (long i = 0; i < count; i++)
	{
		long leaderboard = leaderboards[i];
		if (leaderboard != NONE)
		{
			// an update names its conditional by the conditional's one-based index
			XONLINE_STAT_PROC *procedure = &batch->operations[operation_count];
			long first_reference = ++operation_count;
			query_conditional_set(procedure, xuid, leaderboard, XONLINE_STAT_COMPTYPE_NOT_EXISTS, first);
			procedure = &batch->operations[operation_count];
			long second_reference = ++operation_count;
			query_conditional_set(procedure, xuid, leaderboard, XONLINE_STAT_COMPTYPE_EXISTS, upper_first);
			procedure = &batch->operations[operation_count];
			long third_reference = ++operation_count;
			query_conditional_set(procedure, xuid, leaderboard, XONLINE_STAT_COMPTYPE_LESS, upper_second);
			procedure = &batch->operations[operation_count++];
			query_update_set(procedure, XONLINE_STAT_PROCID_UPDATE_REPLACE, xuid, leaderboard, first_reference, 7, first);
			procedure = &batch->operations[operation_count++];
			query_update_set(procedure, XONLINE_STAT_PROCID_UPDATE_REPLACE, xuid, leaderboard, second_reference, 1, upper_first);
			procedure = &batch->operations[operation_count++];
			query_update_set(procedure, XONLINE_STAT_PROCID_UPDATE_REPLACE, xuid, leaderboard, third_reference, 1, upper_second);
			procedure = &batch->operations[operation_count++];
			query_update_set(procedure, XONLINE_STAT_PROCID_UPDATE_INCREMENT, xuid, leaderboard, second_reference, 5, second);
		}
	}
	batch->operation_count = operation_count;
	batch->attribute_count = attribute_count;
}

// @retail 0x737a0
void c_helper_update::v2()
{
	c_helper_a::v2();
	function_737b0(this);
}

#pragma inline_depth(0)
// @retail 0x73040
void c_helper_a::v2()
{
	bool connected = false;
	if (g_467214 != NONE)
	{
		switch (online_task_get_logon_status(g_467214))
		{
		case 1: connected = true; break;
		}
	}
	b9 = connected;
	bool active = v7();
	if (!ba && lc == NONE && active)
		function_72e40(this);
	function_72f00(this);
	if (l14 != NONE)
	{
		bool succeeded;
		if (online_task_get_finished(l14, &succeeded))
		{
			if (!succeeded) function_72df0(this);
			if (l14 != NONE)
			{
				function_6b640(l14);
				l14 = NONE;
			}
		}
	}
	function_72f60(this);
	if (ba)
	{
		if (!active) function_72df0(this);
		if (ba && l14 == NONE) function_73100(this);
	}
	function_731d0(this);
}
#pragma inline_depth(255)

#include "language.h"
#include <time.h>
struct s_matchmaking_ratings;
struct s_member_quality_collection;
bool function_7e210(c_class_58d20 *session, s_matchmaking_ratings *ratings);
void function_7e100(long current, const s_member_quality_collection *collection,
	long *selected, long *first, long *second, long *level);
long function_1931a0(long count, s_surface_description *variant);

#pragma inline_depth(0)
// MiniMax B (11-05): no new form, no lower score (6); the elapsed-store forms (a named local for the difference, the start read inlined, a named local for the clock read) match on the reduced image and stay at 6 in the full build; all six differences follow from 0x7e210's full-image convention (ours reads the session from the stack, retail passes it in EAX), which also orders the elapsed store after the stack cleanup and shifts the later calls; 0x7e210 has three call sites and sits in src/unknown_07a9a0.cpp, which is not this lane's file.
// Matches retail (coordinator 11-16, lane 5 r188's lead): with 0x7e210's group-highest scan through 0x631f0 the session
// reaches 0x7e210 in EAX. Earlier 6 (was 6): BLOCKED-BY 0x7e210: everything else matches. Still differed: the
// elapsed store is ordered after the stack cleanup and the 0x7e210 call pushes the
// session (retail passes it in EAX); the one-byte-shorter push shifts the 0x7e100 call
// field and leaves one more pad byte. Earlier: the group-identity copy matches retail's
// bytes; the summary stores loaded their ratings in another order.
// Earlier transport, summary-load and copy-tail forms had fast control 32;
// native rating record, native role names, native capacity expression, native
// minimum observations, array minimum observations, capacity expression,
// inline rating declaration and inline quality declaration 32/32/60/32/32/60/32/32.
// Native output-record graph; maximum/population/both snapshots; record with maximum/population/both; native address assignment: 32 each (fast control 32). Original output graph and all calls restored.
// Further forms (fast control 17): ordinary summary/elapsed/both stores 19/17/19;
// elapsed accumulator/named expression 17/17; ratings at entry/before time 17/17;
// complete range-state observations 17. Original body and inherited qualifications restored.
// Round 114: BLOCKED-BY 0x7e210 for the session push and the elapsed store (a register-session stand-in
// for 0x7e210 gives retail's order there, fast 17 -> 10). On that stand-in: plain summary stores 19;
// minimum after/before the capacity 10/10; named capacity 56; player-count store later 23; minimum at
// each use 10; capacity ternary 54. The group/add masks still take EDX/ECX (retail EAX/EDX).
// Round 47 (m3 lane 1, fast control 17): elapsed store without the volatile cast 17; the six summary
// stores plain in the old order (0x78, 0x68, 0x60, 0x7c, 0x80, 0x6c) 19; 32 plain store orders 8-19,
// best available, maximum, minimum, average, add mask, group mask 8 (kept: plain 15 -> 6, no volatile
// left; the summary block and both masks then match); on it, minimum read after the capacity 8.
// Round 129 (lane 5, fast): diagnostic only, 0x7e210 compiled with no inlining (an inline-depth pragma
// around it): this function matches (0x7e210 then takes the session in EAX, retail's head) while 0x7e210
// goes 766 -> 1593. Ours inlines 0x192e60 into 0x7e210 and calls 0x193300 from an inlined callee; retail
// calls 0x192e60 and never 0x193300. The body here is complete; the fix is in 0x7e210's inlining.
// Round 146 (m3 lane 5, fast control 8, plain 6): session on the stack comes from 0x7e210 giving the session EBP and
// the inlined getter's pointer EDI. In 0x7e210: the output pointer's address taken 8, read through its address 8; the
// getter in the player loop, the capacity helper force-inline, a long histogram and their combinations 8 each. Diagnostic
// (not kept): the top getter call inside `if (1)` or a constant-true local test stays out of line, this function matches,
// 0x7e210 942 (2700 bytes); the call in both arms of the state test matches too, 0x7e210 915, with the capacity
// helper force-inline 856 (2828 bytes). Diagnostic in a scratch copy of 0x192e60's file (not kept): the getter's
// element pointer computed first gives the session EAX while still inlined, this function matches, but 0x192e60 31,
// 0x63220 102, 0x73ca0 148. More source in the getter with the same bytes, or `inline` on it, changes nothing.
// Round 155 (m3 lane 6, fast control 8 with 0x7e210 766): the elapsed time with the start field read after the clock
// call 78 (528 bytes); the 0x7e210 result named before its test 8. In 0x7e210 (this function / 0x7e210): the capacity
// read before the summary 8/785; the variant looked up on the accessor with the index read again after 8/867 (2844
// bytes); the result flag declared after the admission test 8/766. Retail's 0x7e210 calls 0x192e60 at its top and
// has 0x192e60's body inline in the player loop (one 0x1934f0 call there), so the two sites in one caller differ.
// Round 96 (m3 lane 16, fast control 8 / plain 6, still BLOCKED-BY 0x7e210): in 0x7e210, the player loop's written-out
// variant lookup replaced by the existing 0x192e60 call 8 (0x7e210 766 -> 857, 2772 bytes: the loop call stays out of
// line, the top one inlines); its result flag declared first 8 (766), declared last and set after the clear 8 (766).
// Here: the ratings buffer declared at the top 8; an early return when 0x7e210 fails 8. All restored.
// Round 226 (m3 lane 3, fast, still BLOCKED-BY 0x7e210): 0x7e210's player loop written as 0x63220's body with its calls
// (0x192e60, 0x631f0, a two-evaluation max of 0x1931a0) gives this function its match (the top 0x192e60 call stays out of line
// and the session arrives in EAX) but raises 0x7e210 766 -> 1032; with its capacity helper forceinline 8 here, 998 there.
// Round 109 (m3 lane 16, fast control 8 / plain 6, still BLOCKED-BY 0x7e210): the matched caller 0x6fa60's ratings buffer without
// its `__declspec(align(8))` 8 (0x7e210 766; aligned caller locals are not what keeps the session on the stack); in 0x7e210, the
// write-only machine-id copy dropped 8 (0x7e210 937, 2700 bytes: retail has the copy); the capacity test through the existing
// 0x193300 (our link already folds this file's twin into it) 8 (766, same code), with a forceinline redeclaration of it 8 (766);
// that call with the top lookup after the capacity read 1 (942, 2732 bytes, as the private-helper form). All restored.
// Round 76 (m3 lane 2, fast control 8 / plain 6; trials in 0x7e210, all restored): the output cleared first 8 (0x7e210 815);
// the top lookup made inside the `||` validity test 1 (0x7e210 954, 2700 bytes; the call there stays out of line and 0x7e210
// takes the session in ECX, retail EAX; not kept: assignment inside the test, a rise in 0x7e210, retail calls it first); the
// loop's lookup through 0x192e60 at the loop body's top level (every pass) MATCH here (0x7e210 930, 2716 bytes: the hotter loop
// site takes the one inline copy and the top call stays out of line, as retail; not kept: it looks the variant up on every pass
// and raises 0x7e210); the variant index by an explicit state test 8; the validity test split in two 8. Diagnostic (compiler
// setting, not kept): 0x7e210's file without /arch:SSE 8 (0x7e210 836; the top call still inlines).
// M3 lane 10 r100 (fast with 0x7e210, 0x63220, 0x192e60 and nine of its callers; control 6 here, 0x7e210 766 at retail's 2828
// bytes with the top 0x192e60 inlined and the capacity helper called, retail the reverse; still BLOCKED-BY 0x7e210). In
// 0x7e210: the player loop's written-out rating adjustment replaced by a call to the existing 0x63220 (retail's loop is that
// body inlined) MATCH here, 0x7e210 1097 at 2524 bytes (the 0x63220 call stays out of line in the loop; not kept: a rise in
// 0x7e210; diff saved as build/r100/lead-0x73530-loop-call.patch), the result through a named local the same; that with the
// capacity helper forceinline 8 here, 0x7e210 1033 at 2592 bytes (the top call inlines again); the capacity helper forceinline
// alone 8, 0x7e210 906 at 2872 bytes (both inlined). In 0x192e60 (does a heavier spelling keep the top call out of line?): the
// validity test written out 6 here (0x192e60 20, 0x7e210 906 at 2764 bytes, the top call still inlined), through the
// out-of-line 0x192db0 6 (0x192e60 and 0x7e210 unchanged), early returns or one ternary 6 (0x192e60 35 at 60 bytes, 0x63220
// 112, 0x73ca0 140), an element pointer local 6 (0x192e60 20). The top call inlines in every spelling.
// Round 197 (m3 lane 4, fast control 8 / plain 6; trials in 0x7e210, all restored): 0x7e210's result flag declared first 8
// (0x7e210 766, same code); the top lookup taking the getter's value directly with the loop reading the variant index from the
// session getter again 8 (0x7e210 856, 2844 bytes); the opening test with `!variant` first 8 (766, same code); the type-5 scan's
// exit as `return false` 8 (766, same code); the loop's written-out variant lookup replaced by the existing 0x192e60 called
// inside `if (variant_index)` MATCH here (0x7e210 931 at 2732 bytes: the top lookup still inlines, but its pointer takes EBX and
// the output pointer EBP, so the session takes EDI as in retail and arrives in EAX; not kept: a rise in 0x7e210; diff saved as
// build/r197/lead-0x73530-loop-lookup.patch), plus `long histogram[16]` (retail clears 16 dwords) MATCH, 0x7e210 933 (2704
// bytes). So the session's register needs no change to the inline choices, only to the first pass's register pressure.
// Diagnostic (compiler setting, reverted at once): no inlining around only the top lookup statement MATCH here, 0x7e210 942.
// M3 lane 14 r97 (fast with 0x7e210, 0x192e60, 0x63220; control 8 / 766; trials in 0x7e210, all restored): the loop's variant
// through the existing 0x192e60 after the rating reads plus `long histogram[16]` MATCH here, 0x7e210 918 (2736 B, frame 0xb4,
// session in EAX, but the top 0x192e60 still inlines, the loop call and the capacity switch stay calls); that with the
// capacity switch `__forceinline` 8 (0x7e210 868, 2788 B); that with the capacity case labels grouped 8 (888, 2768 B); the
// player value through the existing 0x63220 plus the long histogram MATCH, 0x7e210 1141 (2476 B); the 0x192e60 call as the
// loop body's first statement plus the long histogram MATCH, 0x7e210 937 (2704 B, frame 0xb0, top still inlined). Still
// BLOCKED-BY 0x7e210: every form that gives the session EAX raises 0x7e210.
// Round 123 (m3 lane 16, fast control 8 / plain 6): five new 0x7e210 forms (its note, round 123: the conditional balance
// clear, the single-exit form with it, with the player value through 0x63220, with grouped capacity labels, with a long
// histogram) leave this at 8 each; the top 0x192e60 call inlines in all of them. Still BLOCKED-BY 0x7e210.
// Round 188 (m3 lane 5, fast control 8 / plain 6, 0x7e210 766; trials in 0x7e210, all restored): its machine-id copy declared
// in the group loop 8 (766); its group-highest scan through the existing 0x631f0 MATCH here (0x7e210 964 at 2684 bytes: the
// session arrives in EAX with nothing else changed; not kept by the lane: a rise there; build/r188/lead-0x73530-631f0-call.patch; applied by the coordinator 11-16: MATCH in the full check); that
// with `long histogram[16]` MATCH (984, frame 0xb4); that with the loop's variant through 0x192e60 MATCH (1011); the group
// named before the written-out scan 8 (766). Still BLOCKED-BY 0x7e210.
// @retail 0x73530
void function_73530(c_helper_a *helper, void *description)
{
	c_class_58d20 *session = helper->source->other_game;
	long member = *(long *)((byte *)session + 0x40);
	long variant_index = NONE;
	if (session->state > 2 && session->state <= 8)
		variant_index = *(long *)((byte *)session + 0x49c8);
	s_surface_description *variant = function_192e60(variant_index);
	byte *output = (byte *)description;
	memset(output, 0, 0x14c);
	*(word *)(output + 2) = 0;
	*(long *)(output + 8) = 0x2651;
	*(long *)(output + 0xc) = 0x2651;
	*(word *)output = 2;
	*(long *)(output + 4) = 4;
	long language = g_47ff38;
	if (language == NONE)
	{
		language = function_11ca80(XGetLanguage());
		g_47ff38 = language;
	}
	if (session->state > 2 && session->state <= 8)
		language = *(long *)((byte *)session + 0x4988);
	*(long *)(output + 0x10) = language;
	XNKEY *key = (XNKEY *)(output + 0x1c);
	s_session_id *id = (s_session_id *)(output + 0x14);
	if (session->state && session->flag24)
	{
		if (id) *id = *(s_session_id *)((byte *)session + 0x1c);
		if (key) *key = *(XNKEY *)((byte *)session + 0x25);
	}
	memcpy(output + 0x2c, (byte *)session + 0x58 + member * 0x10c, sizeof(XNADDR));
	*(long *)(output + 0x70) = variant_index;
	long started = session->time78b4;
	*(long *)(output + 0x74) = time(NULL) - started;
	long ratings[0x364 / 4];
	if (function_7e210(session, (s_matchmaking_ratings *)ratings))
	{
		function_7e100(member, (const s_member_quality_collection *)&session->value4c,
			NULL, (long *)(output + 0x50), (long *)(output + 0x54), NULL);
		*(long *)(output + 0x58) = ratings[3];
		long available = 16;
		long minimum = ratings[2];
		if (session->state > 2 && session->state <= 8)
			available = *(long *)((byte *)session + 0x4994);
		available -= ratings[3];
		*(long *)(output + 0x60) = available;
		*(long *)(output + 0x7c) = ratings[1];
		*(long *)(output + 0x80) = minimum;
		*(long *)(output + 0x78) = ratings[0];
		*(long *)(output + 0x68) = ratings[0x35c / 4];
		*(long *)(output + 0x6c) = ratings[0x360 / 4];
		if (minimum != NONE)
			*(long *)(output + 0x84) = minimum > function_1931a0(ratings[1], variant) ? minimum : function_1931a0(ratings[1], variant);
		else
			*(long *)(output + 0x84) = NONE;
		*(long *)(output + 0x64) = available;
		*(long *)(output + 0x88) = 0;
		if (*(long *)variant == 5)
		{
			long group_count = ratings[0x1d4 / 4];
			*(long *)(output + 0x88) = group_count;
			if (group_count > 0)
			{
				struct s_group_identity { dword words[3]; };
				for (long i = 0; i < group_count; i++)
					((s_group_identity *)(output + 0x8c))[i] =
						((const s_group_identity *)&ratings[0x298 / 4])[i];
			}
		}
	}
}
#pragma inline_depth(255)

#include "bitstream.h"
struct s_session_description_payload;
void function_7db10(s_bitstream *stream, const s_session_description_payload *message);

// @retail 0x733f0
void c_helper_b::v3(s_helper_output *out)
{
	long description[0x14c / 4];
	function_73530((c_helper_a *)this, description);
	memset(out, 0, sizeof(*out));
	out->lc = 0;
	out->l4 = description[0x60 / 4];
	out->l8 = description[0x5c / 4];
	out->l0 = description[0x58 / 4];
	out->l10 = description[0x70 / 4];
	out->l28 = description[0x68 / 4];
	out->l18 = description[0x64 / 4];
	out->l14 = description[0x78 / 4];
	out->l20 = description[0x7c / 4];
	out->l1c = description[0x84 / 4];
	out->l24 = description[0x74 / 4];
}

// @retail 0x73480
long c_helper_b::v5(long size, void *data)
{
	long description[0x14c / 4];
	s_bitstream stream;
	stream.data = (byte *)data;
	stream.size_in_bytes = size;
	long result = 0;
	function_73530((c_helper_a *)this, description);
	stream.unknown08 = 1;
	stream.mode = 1;
	memset(data, 0, size);
	stream.bit_position = 0;
	stream.checkpoint_count = 0;
	stream.error = false;
	stream.unknown2c = 0;
	stream.unknown30 = 0;
	function_7db10(&stream, (const s_session_description_payload *)description);
	if (stream.bit_position <= (stream.size_in_bytes << 3))
		result = (stream.bit_position + 7) / 8;
	return result;
}

struct s_address_table;
long function_199250(s_address_table *table, byte const *address);
long function_199290(byte *results);
char *__stdcall function_1537a0(byte const *address);

struct s_rating_summary
{
    ULONGLONG session;
    long values[14];
    char identity[64];
    char name[64];
};

#pragma inline_depth(0)
// @retail 0x741f0
void __stdcall function_741f0(s_match_player_rating_collection *collection, s_query_batch *batch)
{
    long value, change, level, lower;
    long key = collection->key;
    s_surface_description *variant = function_192e60(key);
    batch->attribute_count = 0;
    batch->operation_count = 0;
    long players[3] = { variant->field_8, variant->field_8 + 32, variant->field_8 + 64 };
    if (variant->type != 5)
    {
        for (long i = 0; i < 16; ++i)
        {
            const s_match_player_rating_entry *player = &collection->players[i];
            if (!player->active || player->team == NONE || (*(const dword *)((const byte *)player + 0xa) & 3)) continue;
            long skill = player->unknown9a;
            value = player->value;
            if (*(const dword *)((const byte *)player + 0xa) != 0xbad00000 &&
                player->key == key && skill != NONE && value != NONE)
            {
                change = function_74800(collection, i);
                value += change;
                level = function_74970(value, skill);
                lower = value >= 0 ? function_74970(value, 0) : 0;
                long third = collection->player_counters[i].third;
                long first = collection->player_counters[i].first;
                long second = collection->player_counters[i].second;
                for (long group = 0; group < 5; group++)
                {
                    if (g_509454[group].players[key].state == 3 &&
                        memcmp((const byte *)&g_509454[group] + 4, (const byte *)player + 2, 12) == 0)
                    {
                        function_74a00(group, key, 0, change);
                        function_749b0(group, key, 1, level);
                        if (first) function_74a00(group, key, 3, first);
                        if (second) function_74a00(group, key, 4, second);
                        if (third) function_74a00(group, key, 5, third);
                        function_74a60(group, key, 2, level);
                        function_739a0(group, key);
                    }
                }
                s_rating_summary summary = { 0 };
                summary.values[0] = function_199290((byte *)collection);
                summary.values[1] = function_199250((s_address_table *)collection, g_4cf7cc);
                summary.values[2] = key;
                summary.session = *(const ULONGLONG *)((byte *)collection + 0x130);
                const XUID *identity = (const XUID *)((const byte *)player + 2);
                const char *identity_string = function_1537a0((const byte *)identity);
                strncpy(summary.identity, identity_string, 64);
                summary.identity[63] = 0;
                const word *source = (const word *)((const byte *)player + 0x10);
                char *destination = summary.name;
                long remaining = 64;
                word character;
                do
                {
                    character = *source;
                    if (remaining == 1) *destination = 0;
                    else if (character <= 127) *destination = (char)character;
                    else *destination = '?';
                    source++;
                    destination++;
                    remaining--;
                } while (character && remaining > 0);
                summary.values[3] = *(const short *)((const byte *)player + 0xa2);
                summary.values[4] = player->rank;
                summary.values[5] = value;
                summary.values[6] = change;
                summary.values[7] = level;
                summary.values[8] = first;
                summary.values[9] = second;
                summary.values[10] = third;
                summary.values[11] = player->team;
                summary.values[12] = collection->teams[player->team].unknown02;
                summary.values[13] = collection->teams[player->team].rank;
                function_73e00(lower, batch, identity, change, first, second, third, level, 3, players);
            }
        }
    }
    else
    {
        for (long i = 0; ; ++i)
        {
            long count = NONE;
            switch (variant->type)
            {
            case 1: break;
            case 2: break;
            case 3: count = variant->width; break;
            case 4: count = variant->width; break;
            case 5: count = variant->width; break;
            default: __assume(0);
            }
            if (i >= count)
                break;
            if (collection->teams[i].active && memcmp(collection->teams[i].unknown0c, g_440070, 12) != 0)
            {
                const s_match_rating_entry *team = &collection->teams[i];
                if (team->skill != NONE)
                {
                    value = team->value;
                    if (value != NONE)
                    {
                        short skill = team->skill;
                        change = function_74720((const s_match_rating_collection *)collection, i);
                        long adjusted = value + change;
                        level = function_74970(adjusted, skill);
                        lower = adjusted >= 0 ? function_74970(adjusted, 0) : 0;
                        const s_rating_counters_team *stats = &collection->team_counters[i];
                        function_73e00(lower, batch, (const XUID *)team->unknown0c, change,
                            stats->first, stats->second, stats->third, level, 3, players);
                    }
                }
            }
        }
    }
    function_739a0(NONE, key);
}
#pragma inline_depth(255)

void function_80940(long record_capacity, s_cache_property_record *records,
    long property_capacity, s_cache_property *properties, long buffer_capacity,
    byte *buffers, long *record_count, long *property_count, long *buffer_count);
void function_80bf0(long record_capacity, s_cache_property_record *records,
    long property_capacity, s_cache_property *properties, byte *buffers,
    long *record_count, long *property_count, long *buffer_count);
void function_80aa0(s_cache_property_record *records, long count);
void function_80d70(s_cache_property_record *records, long count);
long online_stats_read(word count, XONLINE_STAT_SPEC *specs);
bool online_stats_read_result(long task_index, XONLINE_STAT_SPEC *specs, word count, byte *extra_buffer, word extra_size);
long online_stats_write(XONLINE_STAT_SPEC const *specs, word count);
bool online_stats_write_succeeded(long task_index);
long online_task_poll(long task_index);

bool network_session_interface_get_user_properties(long index, long *unknown10, byte *properties, long *unknowna4);

/* the 0x90 property bytes of a session interface user, as far as this file reads them */
struct s_user_properties
{
	byte unknown00[0x70];
	XUID team;
	byte unknown7c[0x90 - 0x7c];
};

static __forceinline long query_time_now();

static inline long query_time_now()
{
    return g_510548 ? g_51054c : GetTickCount();
}

/* the clock of 0x75870 and the elapsed time of 0x75890, which retail expands in 0x74aa0 */
static inline long query_time_get(void)
{
	if (g_510548)
		return g_51054c;
	return GetTickCount();
}

static inline long query_time_since(long time)
{
	return query_time_get() - time;
}

/* the identifier of a game variant, or NONE without a variant */
static inline long variant_get_identifier(const s_surface_description *variant)
{
	long result = NONE;
	if (variant)
		result = variant->field_8;
	return result;
}

static __forceinline void query_restore_pending()
{
    for (long group = 0; group < 5; group++)
        for (long player = 0; player < 16; player++)
        {
            long *state = &g_509454[group].players[player].state;
            if (*state == 2) *state = 1;
            else if (*state == 5) *state = 4;
        }
}


bool function_1900a5(long index);

// @retail 0x74aa0
void function_074aa0(void)
{
	long i;
	if (online_logon_connected())
	{
		for (long user_index = 0; user_index < 4; user_index++)
		{
			s_search_value_group *group = &g_509454[user_index];
			XUID xuid;
			long controller_index;
			s_user_properties properties;
			bool valid = false;
			if (g_4cd868.users[user_index].valid)
			{
				xuid = g_4cd868.users[user_index].xuid;
				if (network_session_interface_get_user_properties(user_index, &controller_index, (byte *)&properties, NULL) &&
					!function_1900a5(controller_index) && !XOnlineIsUserGuest(xuid.dwUserFlags) && xuid.dwUserFlags != 0xbad00000)
				{
					valid = true;
					bool has_team = memcmp(&properties.team, g_440070, sizeof(properties.team)) != 0;
					if (memcmp(&group->owner, &xuid, sizeof(xuid)) != 0 ||
						memcmp(&group->team, &properties.team, sizeof(properties.team)) != 0)
					{
						group->owner = xuid;
						group->team = properties.team;
						for (i = 0; i < 16; i++)
							group->players[i].state = 0;
					}
					for (dword player = 0; player < 16; player++)
					{
						s_surface_description *variant = function_192e60(player);
						if (variant)
						{
							if (variant->type != 5 || has_team)
							{
								if (group->players[player].state == 0)
									group->players[player].state = 1;
							}
						}
						else
							group->players[player].state = 0;
					}
				}
			}
			if (!valid)
			{
				for (i = 0; i < 16; i++)
					group->players[i].state = 0;
			}
		}
		long interval;
		if (g_4e6948 && g_4e6948->flag1120 && g_4e6948->state != 3)
			interval = 300000;
		else
			interval = g_509450.read_failures > 3 ? 300000 : 2000;
		if (g_509450.read_state == 0 && g_47d8f4.count && (g_47d8f4.flags & 2) &&
			(!g_509450.read_time || query_time_since(g_509450.read_time) > interval))
		{
			long record_count, property_count;
			property_count = record_count = 0;
			long now = query_time_get();
			for (long group_index = 0; group_index < 5; group_index++)
			{
				s_search_value_group *group = &g_509454[group_index];
				long added = 0;
				for (long player = 0; player < 16 && added < 4; player++)
				{
					bool due = false;
					if (group->players[player].state == 1)
						due = true;
					if (group->players[player].state == 4 && now - group->players[player].time >= g_network_configuration.valuec74)
						due = true;
					if (due)
					{
						s_surface_description *variant = function_192e60(player);
						if (variant)
						{
							XUID identity;
							bool duplicate = false;
							if (variant->type == 5)
							{
								identity = group->team;
								for (long i = 0; i < record_count; i++)
								{
									const s_cache_property_record *record = &g_509450.read_records[i];
									if (memcmp(&record->identity, &identity, sizeof(identity)) == 0 && record->type == variant_get_identifier(variant))
									{
										duplicate = true;
										break;
									}
								}
							}
							else
								identity = group->owner;
							if (!duplicate)
							{
								s_cache_property_record *record = &g_509450.read_records[record_count];
								record->identity = identity;
								record->type = variant_get_identifier(variant);
								record->properties = &g_509450.read_properties[property_count];
								record->count = 6;
								record_count++;
								for (long i = 0; i < 6; i++)
								{
									s_cache_property *property = &g_509450.read_properties[property_count];
									property->id = (word)(i + 1);
									property->type = 1;
									property_count++;
								}
								added++;
								group->players[player].state = group->players[player].state == 1 ? 2 : 5;
							}
						}
					}
				}
			}
			long record_space = 80 - record_count;
			long property_space = 480 - property_count;
			if (record_space > 0 && property_space > 0)
			{
				long records_added = 0;
				long properties_added = 0;
				long buffers_added;
				function_80940(record_space, &g_509450.read_records[record_count], property_space,
					&g_509450.read_properties[property_count], 32, g_509450.read_buffers, &records_added, &properties_added, &buffers_added);
				record_count += records_added;
				property_count += properties_added;
			}
			if (record_count > 0 && property_count > 0)
			{
				long task = online_stats_read((word)record_count, (XONLINE_STAT_SPEC *)g_509450.read_records);
				g_509450.read_time = query_time_get();
				if (task != NONE)
				{
					g_509450.read_task = task;
					g_509450.read_record_count = record_count;
					g_509450.read_property_count = property_count;
					g_509450.read_state = 1;
				}
				else
				{
					query_restore_pending();
					g_509450.read_failures++;
				}
			}
		}
		if (g_509450.read_state == 1)
		{
			switch (online_task_poll(g_509450.read_task))
			{
			case 0:
			case 1:
				break;
			case 2:
				{
					bool failed = false;
					if (online_stats_read_result(g_509450.read_task, (XONLINE_STAT_SPEC *)g_509450.read_records,
						(word)g_509450.read_record_count, g_509450.read_buffers, sizeof(g_509450.read_buffers)))
					{
						for (long group_index = 0; group_index < 5; group_index++)
						{
							s_search_value_group *group = &g_509454[group_index];
							for (long player = 0; player < 16; player++)
							{
								if (group->players[player].state == 2 || group->players[player].state == 5)
								{
									s_surface_description *variant = function_192e60(player);
									if (variant)
									{
										long received = 0;
										for (i = 0; i < g_509450.read_record_count; i++)
										{
											s_cache_property_record *record = &g_509450.read_records[i];
											const XUID *identity = variant->type == 5 ? &group->team : &group->owner;
											if (memcmp(identity, &record->identity, sizeof(*identity)) == 0 && record->type == variant_get_identifier(variant))
											{
												for (dword j = 0; j < record->count; j++)
												{
													s_cache_property *property = &record->properties[j];
													long value = property->type == 0 ? 0 : property->value;
													long index;
													if (function_75790(record->type, &index))
														function_749b0(group_index, index, property->id - 1, value);
													received++;
												}
											}
										}
										if (received == 6)
											group->players[player].state = 3;
										else
										{
											if (group->players[player].state == 2)
												group->players[player].state = 1;
											else if (group->players[player].state == 5)
												group->players[player].state = 4;
											failed = true;
										}
									}
									else
										group->players[player].state = 1;
								}
							}
						}
						function_80aa0(g_509450.read_records, g_509450.read_record_count);
					}
					else
					{
						query_restore_pending();
						failed = true;
					}
					function_6b640(g_509450.read_task);
					g_509450.read_task = NONE;
					g_509450.read_state = 0;
					g_509450.read_time = query_time_get();
					if (failed)
						g_509450.read_failures++;
					else
						g_509450.read_failures = 0;
				}
				break;
			default:
				query_restore_pending();
				g_509450.read_state = 0;
				function_6b640(g_509450.read_task);
				g_509450.read_task = NONE;
				g_509450.read_time = query_time_get();
				g_509450.read_failures++;
				break;
			}
		}
		if (g_509450.write_state == 0 &&
			(!g_509450.write_time || query_time_since(g_509450.write_time) > 300000))
		{
			long record_count = 0;
			long property_count = 0;
			long buffer_count;
			function_80bf0(32, g_509450.write_records, 128, g_509450.write_properties, g_509450.write_buffers,
				&record_count, &property_count, &buffer_count);
			if (record_count > 0 && property_count > 0)
			{
				long task = online_stats_write((const XONLINE_STAT_SPEC *)g_509450.write_records, (word)record_count);
				g_509450.write_time = query_time_get();
				if (task != NONE)
				{
					g_509450.write_task = task;
					g_509450.write_record_count = record_count;
					g_509450.write_property_count = property_count;
					g_509450.write_state = 1;
				}
			}
		}
		if (g_509450.write_state == 1)
		{
			switch (online_task_poll(g_509450.write_task))
			{
			case 0:
			case 1:
				break;
			case 2:
				if (online_stats_write_succeeded(g_509450.write_task))
					function_80d70(g_509450.write_records, g_509450.write_record_count);
				function_6b640(g_509450.write_task);
				g_509450.write_state = 0;
				g_509450.write_task = NONE;
				g_509450.write_time = query_time_get();
				break;
			default:
				function_6b640(g_509450.write_task);
				g_509450.write_state = 0;
				g_509450.write_task = NONE;
				g_509450.write_time = query_time_get();
				break;
			}
		}
	}
	else
	{
		for (long group_index = 0; group_index < 5; group_index++)
			for (i = 0; i < 16; i++)
				g_509454[group_index].players[i].state = 0;
		if (g_509450.read_state == 1)
		{
			function_6b640(g_509450.read_task);
			g_509450.read_state = 0;
		}
		if (g_509450.write_state == 1)
		{
			function_6b640(g_509450.write_task);
			g_509450.write_state = 0;
		}
		g_509450.read_time = 0;
		g_509450.write_time = 0;
	}
}

long online_round_report(XNKID const *session_id, ULONGLONG const *round_key,
    long count, XONLINE_STAT_PROC const *procedures, bool flag0, bool flag1);

// @retail 0x73ca0
void function_73ca0(byte *results)
{
    byte storage[0xc090];
    bool valid = true;
    bool local_host = false;
    if (results)
    {
        s_surface_description *variant = function_192e60(*(long *)(results + 4));
        if (!variant || g_510540.a != *(long *)(results + 0x130) ||
            g_510540.b != *(long *)(results + 0x134))
            valid = false;
        for (long i = 0; i < 16 && valid; i++) {}
        if (valid)
        {
            long local = function_199250((s_address_table *)results, g_4cf7cc);
            if (local == NONE) valid = false;
            else if (!results[2]) local_host = local == function_199290(results);
        }
    }
    else valid = false;
    long count = 0;
    const XONLINE_STAT_PROC *procedures = NULL;
    if (valid)
    {
        s_query_batch *batch = (s_query_batch *)storage;
        function_741f0((s_match_player_rating_collection *)results, batch);
        count = batch->operation_count;
        procedures = (const XONLINE_STAT_PROC *)batch->operations;
    }
    long task = online_round_report((const XNKID *)&g_510528, (const ULONGLONG *)&g_510520,
        count, procedures, local_host, g_51051d);
    if (task != NONE)
    {
        g_510530 = task;
        g_510518 = 3;
    }
    else
        function_73dc0(2);
}

bool online_task_service_unavailable(long task_index);
long online_round_extend(XNKID const *session_id, ULONGLONG const *round_key, word seconds);

/* the logon task's poll result: an unknown state still drops the pending task */
// @retail 0x755d0
void function_755d0(void)
{
    if (g_467214 == NONE)
        return;
    switch (online_task_get_logon_status(g_467214))
    {
    case 1:
    {
        if (g_510518 == 2 && g_51051c)
            function_73ca0(NULL);
        if (g_510518 == 3 || g_510518 == 1)
        {
            long state = g_510518;
            long task = g_510530;
            long status = online_task_poll(task);
            if (status < 0)
                goto poll_failed;
            if (status > 1)
            {
                if (status == 2)
                {
                    switch (state)
                    {
                    case 1:
                        g_510518 = 2;
                        g_510534 = function_75870();
                    default:
                        /* an unknown state still drops the pending task */
                        function_6b640(g_510530);
                        g_510530 = NONE;
                        break;
                    case 3:
                        g_510518 = 0;
                        g_510514 = 0;
                        function_6b640(g_510530);
                        g_510530 = NONE;
                        break;
                    }
                }
                else
                {
                poll_failed:
                    function_6b640(task);
                    g_510530 = NONE;
                    switch (g_510518)
                    {
                    case 1: function_73dc0(1); break;
                    case 3: function_73dc0(2); break;
                    }
                }
            }
        }
        if (g_510518 == 2)
        {
            long task = g_510538;
            if (task == NONE)
            {
                long interval = g_network_configuration.value374 * 1000 / 3;
                long last = g_510534;
                if (query_time_now() - last >= interval)
                {
                    word seconds = (word)g_network_configuration.value374;
                    long created = online_round_extend((const XNKID *)&g_510528,
                        (const ULONGLONG *)&g_510520, seconds);
                    if (created != NONE)
                        g_510538 = created;
                }
            }
            else
            {
                long status = online_task_poll(task);
                long time;
                if (status < 0)
                    goto extension_failed;
                if (status <= 1)
                    return;
                if (status == 2)
                    time = function_75870();
                else
                {
                extension_failed:
                    if (status != 3 || !online_task_service_unavailable(task))
                        function_73dc0(3);
                    time = query_time_now();
                }
                g_510534 = time;
                function_6b640(g_510538);
                g_510538 = NONE;
            }
        }
        break;
    }
    }
}
