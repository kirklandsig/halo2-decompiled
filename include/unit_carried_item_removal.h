/* Removes the equipment a unit carries. Using a power-up empties the slot this way even if the power-up has no
   effect. */

#ifndef UNIT_CARRIED_ITEM_REMOVAL_H
#define UNIT_CARRIED_ITEM_REMOVAL_H

/* Request deletion of the equipment and clear the slot immediately. An empty slot needs no work. */
void __fastcall unit_remove_carried_item(long unit_index);

#endif
