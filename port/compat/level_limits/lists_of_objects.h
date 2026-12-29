/* Supplies the pools of the object lists that a level's scripts make, and access to one list.
   The tests that include it fill all 48 lists to check what happens when a script asks for one more. */

#include "../../../include/scripts/script_object_list.h"
#include "record_pools.h"

enum { LISTS = 48, REFERENCES = 128 };

/* Gives the lists their headers and a shared pool of links to objects. */
static void make_list_pools(void)
{
	g_object_list_headers = new_pool("object list header", LISTS, sizeof(s_script_object_list));
	g_object_list_references = new_pool("list object", REFERENCES, sizeof(s_script_object_reference));
}

/* Returns the header for a live list. Only the low bits of its index select the slot. */
static s_script_object_list *list_at(long index)
{
	return &((s_script_object_list *)g_object_list_headers->data)[index & k_record_pool_index_mask];
}
