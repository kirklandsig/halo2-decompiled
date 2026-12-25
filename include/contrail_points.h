/* The contrails, the ribbons that attachments of moving objects draw behind them. */

#ifndef CONTRAIL_POINTS_H
#define CONTRAIL_POINTS_H

#include "base_definitions.h"

struct s_record_pool;

/* Allocates the pools: 256 contrails and 1024 points. */
void contrails_pools_allocate(void);

/* Forgets the pools; their memory belongs to the game state. */
void contrails_pools_forget(void);

/* Empties the pools and marks them as usable for a new map. */
void contrails_pools_make_valid(void);

/* Marks the pools as unusable when a map ends. */
void contrails_pools_make_invalid(void);

/* Removes every point, and every contrail that no object holds any more. The others go on without points. */
void __fastcall contrails_delete_all(void);

/* Finds the leaf and cluster of every point again after another part of the level has been loaded. Points
   outside of any cluster are left as they are. */
void contrails_update_locations(void);

/* Creates a contrail for an attachment of an object and adds its first points if it is switched on. */
long __fastcall contrail_create_for_attachment(long object_index, short marker_index, long tag_index);

/* During a tick, an emitting contrail requests at least one point per marker, skipping markers that
   coincide with their newest point. Detaching stops emission and leaves the existing points to age. */
void __fastcall contrail_update(long contrail_index, bool detach, real dt);

/* Emission and aging use the full frame time. A change in emission adds a zero-scale point, which tapers
   the ribbon if its width scales. Detached contrails disappear when their last point expires. */
void __fastcall contrails_advance_frame(real dt);

void __fastcall contrail_delete_points(long contrail_index);

extern s_record_pool *g_contrail_points;
extern s_record_pool *g_contrails;

#endif
