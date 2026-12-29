/* The loan of the game's fixed addresses from the Java heap.

   The game's memory has to stand at fixed addresses (app_space.h), since the game's files hold pointers into it.
   Android reserves far more room for the Java heap of an app than most apps use, and on phones with a large heap its
   main space covers these addresses. This process has few Java objects, and the runtime fills the main space from its
   beginning, so the far end stays empty: the app takes the game's addresses out of it before the start and gives them
   back afterwards.

   docs/java_heap.md says which of the heap's spaces may lend, and why. This code borrows from the main space. The space for
   large objects lends too, but the game's library borrows from that one by itself.
   Make the calls one after another. */
#ifndef PORT_HEAP_LOAN_H
#define PORT_HEAP_LOAN_H
#include "low_map.h"
#include <stdio.h>

/* What the Java heap keeps for itself before lent addresses. */
#define HEAP_KEPT_BYTES (96ul << 20)
/* The end of that, up to the lent addresses, is closed: an object there ends the process at once, before one could lie
   in the game's memory. */
#define HEAP_GUARD_BYTES (16ul << 20)
/* The part before the closed one has to stay empty. Pages in use there mean that the heap grows toward the game. */
#define HEAP_WATCHED_BYTES (16ul << 20)

/* Frees the game's addresses where the heap's main space covers them and may lend them. Call it before port_start.
   Writes a line for each fixed place of the game with the outcome of the loan check.
   When it checks the map, it also lists up to three occupants of the place. */
void heap_loan_take(const struct low_map *map, FILE *report);

/* Returns 1 if a page of the watched part is in memory, or if the system does not say. Either can mean that the Java heap
   has grown close to lent addresses, so the game has to end. Returns 0 without a loan. */
int heap_loan_too_near(void);

/* Gives the addresses back to the heap as empty pages. Call it when port_stop has returned zero, or when port_start has
   failed. If the addresses are taken or the system refuses pages there, the loan stays open, and the next heap_loan_take
   says so in its report. */
void heap_loan_return(void);
#endif
