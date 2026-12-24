#ifndef FIRST_PERSON_STORAGE_H
#define FIRST_PERSON_STORAGE_H

/* 0x165cc3 allocates four 0x20cc-byte groups and a separate aligned
   orientation buffer. Each allocation has one pointer shared by its users. */
extern void *g_first_person_users;
extern void *g_first_person_orientation_memory;

#endif
