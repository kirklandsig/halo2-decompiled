/* The records of the decals: making them, keeping them in lists by layer and cluster, fading them, and
   deleting them. */

#ifndef DECAL_RECORDS_H
#define DECAL_RECORDS_H

struct s_decal_globals;

/* Allocates the decal records and the decal lists of the game state, and sets up the vertex cache. */
void decals_allocate_pool(void);

/* Forgets the decal records and releases the vertex buffer and the vertex cache. */
void decals_free_vertex_memory(void);

/* Empties all lists and frees every decal for a new map. */
void decals_initialize_for_new_map(void);

/* Unmarks all kept and permanent decals, empties the vertex cache, which deletes them, and closes the
   records. */
void decals_end_map(void);

/* Makes a copy of a decal that belongs to the same group and links it into another cluster (cell_y). The
   caller chains the copies by next_in_group_index. */
long __stdcall decal_copy_to_cluster(long cell_y, long source_index);

/* Moves the decals of the unassigned list into the clusters that their positions lie in, when a part of
   the level has been loaded. One that lies in no cluster stays in the list. */
void decals_update_locations(void);

/* Deletes the decals placed by the level and moves all others from the cluster lists to the unassigned
   list. */
void decals_leave_structure_bsp(void);

void __stdcall decals_render(long a, long b, long c);

/* Links a decal in layer decal_type to its cluster and vertex cache block (definition_index). */
long __fastcall decal_create(
	long definition_index, long first_index, short cluster_index, short decal_type, bool permanent);

/* Starts a new frame of the vertex cache and ages and fades every decal group. */
void __fastcall decals_frame_update(void);

/* Clears the kept marks and deletes every decal group that is not permanent. */
void __fastcall decals_delete_all_temporary(void);

/* Deletes permanent groups whose first decal is in this cluster, or in the unassigned list for -1. */
void __fastcall decals_delete_permanent_in_cluster(short cluster_index);

/* Deletes a decal and the copies that follow it in its group. */
void __fastcall decal_delete_group(long decal_index);

extern s_decal_globals *g_decal_globals;

#endif
