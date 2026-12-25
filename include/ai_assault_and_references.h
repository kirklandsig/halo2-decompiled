/* AI assault state, placed objects on paths and lists of references. */

#ifndef AI_ASSAULT_AND_REFERENCES_H
#define AI_ASSAULT_AND_REFERENCES_H

struct s_path_object_counts;
struct s_record_pool;
struct s_collision_bsp2d_tree;
struct point2f;

/* Fills objects with the objects of the scenario's scenery, then of its machines, each in scenario order. */
long __fastcall path_collect_placed_objects(s_path_object_counts *counts, long *objects, long maximum_count);

/* Resets the assault at the start of a map. */
void __fastcall ai_assault_reset(void);

/* Creates a pool for reference lists. Each record is a header of 12 bytes (s_reference_list_entry) and
   size bytes of payload. Records of 32 bytes are also aligned to 32. */
s_record_pool *__fastcall reference_list_create_pool(char const *name, long size, long count);

/* Returns the index that path_bind_objects_to_bsp stored on a piece of scenery (type 6) or a machine (type
   7), or -1 for other objects. */
short __fastcall path_get_object_owner_index(long object_index);

/* Copies a new payload into the first reference with the requested key. */
void __fastcall reference_list_update_payload(
	s_record_pool *pool, long *head, long key, long size, void const *value);

/* Three counted casualties start an assault. */
void __fastcall ai_assault_update();

/* Unlinks and frees the first reference with the requested key. */
void __fastcall reference_list_unlink_first_match(s_record_pool *pool, long *head, long key);

bool __fastcall reference_list_has_key(long *head, s_record_pool *pool, long key);

/* Releases every pooled reference starting at the supplied list index. */
void __fastcall reference_list_free(s_record_pool *pool, long index);

/* Returns the surface that holds a point projected onto the tree's plane, or -1. */
long __fastcall collision_bsp2d_find_surface(s_collision_bsp2d_tree *tree, long index, point2f const *point);

/* Binds placed scenery and machines to the BSP. */
void __fastcall path_bind_objects_to_bsp(short bsp_index);

#endif
