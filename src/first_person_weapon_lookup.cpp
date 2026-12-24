// @flags /O1 /Gr
/* Lookups in the first person state of the local users: who holds a weapon object, and where the nodes of its
   model are. */

#include "base_definitions.h"
#include "first_person_storage.h"
#include "real_math_types.h"

long first_person_user_find_weapon_slot(long group_index, long key);
int __fastcall matrix4x3_concatenate(transform4x3f const *a, transform4x3f const *b, transform4x3f *result);

/* Each key holds the weapon_index of an s_first_person_weapon in first_person_users.cpp. */
struct s_first_person_weapon_nodes_view
{
	long key;
	byte unknown04[0x304 - 4];
	transform4x3f nodes[1];
	byte unknown338[0x1010 - 0x338];
};

struct s_first_person_user_nodes_view
{
	byte unknown00[0x10];
	s_first_person_weapon_nodes_view entries[2];
	byte unknown2030[0x30];
	transform4x3f matrix;
	byte unknown2094[0x20cc - 0x2094];
};

#define GROUPS ((s_first_person_user_nodes_view *)g_first_person_users)

// Returns the last local user with this weapon in either slot, or NONE. Inactive slots count too.
// @retail 0x166244
long first_person_find_user_of_weapon(long key)
{
	long matching_group_index = NONE;

	for (long i = 0; i < 4; i++)
	{
		for (long j = 0; j < 2; j++)
		{
			if (key == GROUPS[i].entries[j].key)
			{
				matching_group_index = i;
				break;
			}
		}
	}
	return matching_group_index;
}

__declspec(noinline) bool first_person_user_has_weapon(long group_index, long key);

// Checks the stored weapon index even when the user is outside first person view.
// @retail 0x166283
bool first_person_user_has_weapon(long group_index, long key)
{
	bool result = false;

	if (group_index != NONE && first_person_user_find_weapon_slot(group_index, key) != NONE)
		result = true;
	return result;
}

// Returns the matrix of a node of a first person weapon, relative to the view. The user must hold the weapon;
// this is not checked.
// @retail 0x1664a5
transform4x3f *first_person_node_matrix_pointer(long group_index, long key, short node_index)
{
	long entry_index = first_person_user_find_weapon_slot(group_index, key);

	return &GROUPS[group_index].entries[entry_index].nodes[node_index];
}

// Gives the matrix of a node of a first person weapon in the world. The user must hold the weapon here too.
// @retail 0x1664da
void first_person_node_matrix_to_world(long group_index, long key, short node_index, transform4x3f *out)
{
	s_first_person_user_nodes_view *group = &GROUPS[group_index];
	long entry_index = first_person_user_find_weapon_slot(group_index, key);

	matrix4x3_concatenate(&group->matrix, &group->entries[entry_index].nodes[node_index], out);
}
