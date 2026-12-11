/* UNKNOWN_1523C0.H: the game engine base class (vtable of the engine classes at
   0x45c750, 0x45c8f0, 0x45c9c0 and 0x459d18; its default handlers live in
   unknown_072c70.cpp). Only declarations here: the argument types are opaque
   to the classes that derive from it.

   The numbering is off: the real 51-slot engine vtables start at 0x45c6d8,
   0x45c7a8, 0x45c878 and 0x45c948, so 0x45c750 is slot 30 of the first one,
   and each subclass here pairs one engine's slots 30-50 with the next
   engine's slots 0-28 (see unknown_2bbf50.cpp). A later cleanup should
   renumber from the real starts. */

#ifndef UNKNOWN_1523C0_H
#define UNKNOWN_1523C0_H

#include "unknown_11c920.h"

struct s_engine_settings;
struct s_player_update;
struct s_stats;
struct s_24de80;

class c_game_engine
{
public:
	/* retail's slot order: slots 0..28 are v22..v50, slot 29 is empty, slots
	   30..50 are v0..v20 (the v numbers keep the older reading's names) */
	virtual long v22();
	virtual bool v23() { return false; }
	virtual void v24() {}
	virtual bool v25();
	virtual bool v26(long) { return true; }
	virtual void v27(long) {}
	virtual void v28(long) {}
	virtual void v29(long) {}
	virtual void v30(long) {}
	virtual void v31(long, long) {}
	virtual void v32(long) {}
	virtual void v33() {}
	virtual void v34() {}
	virtual void v35(long) {}
	virtual void v36(long) {}
	virtual void v37(long) {}
	virtual bool v38(long, long) { return true; }
	virtual void v39(long, long) {}
	virtual void v40() {}
	virtual real v41(long);
	virtual long v42(long);
	virtual void v43(long) {}
	virtual void v44(long) {}
	virtual void v45(long, long) {}
	virtual void v46(long, long) {}
	virtual long v47(long, bool, bool);
	virtual long v48() { return NONE; }
	virtual bool v49(short, short);
	virtual void v50(long);
	virtual void slot29(long, long, long) {}
	virtual void v0(long, long, bool, long) {}
	virtual long v1(long, long, bool);
	virtual void v2(long, long);
	virtual bool v3(long, long) { return true; }
	virtual bool v4(long) { return false; }
	virtual bool v5(long, long);
	virtual void v6(long);
	virtual long v7(long, byte *);
	virtual bool v8(long) { return false; }
	virtual long v9();
	virtual void v10();
	virtual void v11(s_engine_settings *);
	virtual void v12(byte, dword *, s_engine_settings *);
	virtual bool v13(byte, s_engine_settings *);
	virtual void v14(long, s_stats *) {}
	virtual void v15(dword *, long, long) {}
	virtual bool v16(dword, long, long) { return false; }
	virtual void v17(long, long, real *);
	virtual void v18(short, dword *, long, s_24de80 *);
	virtual bool v19(short, dword, long, s_player_update *);
	virtual long v20(long, long, long, long, long);
};

/* slots 44..46 of the engines at 0x45c6d8 and 0x45c7a8 (unknown_2bcdd0.cpp) */
class c_game_engine_2bcdd0 : public c_game_engine
{
public:
	virtual void v14(long, s_stats *);
	virtual void v15(dword *, long, long);
	virtual bool v16(dword, long, long);
};

/* the engine at 0x45c6d8 (unknown_2bbf50.cpp; slot 14 is unknown_24dc60.cpp) */
class c_game_engine_45c6d8 : public c_game_engine_2bcdd0
{
public:
	virtual long v22() { return 2; }
	virtual bool v23();
	virtual void v27(long);
	virtual void v28(long);
	virtual void v31(long, long);
	virtual void v36(long);
	virtual void v0(long, long, bool, long);
	virtual bool v4(long);
};

/* slot 28 of the engines at 0x45c7a8 and 0x45c878 (unknown_072c70.cpp) */
class c_game_engine_2bd910 : public c_game_engine_2bcdd0
{
public:
	virtual void v50(long);
};

/* the engine at 0x45c7a8 (unknown_2bc1b0.cpp; slots 1, 6, 14, 15, 18, 19, 23, 24 and 28 are unknown_072c70.cpp) */
class c_game_engine_45c7a8 : public c_game_engine_2bd910
{
public:
	virtual long v9() { return 2; }
	virtual bool v23();
	virtual void v28(long);
	virtual void v36(long);
	virtual void v37(long);
	virtual void v40();
	virtual real v41(long);
	virtual void v45(long, long);
	virtual void v46(long, long);
	virtual void v0(long, long, bool, long);
	virtual void v2(long, long);
	virtual bool v5(long, long);
	virtual long v7(long, byte *);
};

/* the engine at 0x45c878 (unknown_2bd0b0.cpp; slots 30, 32, 35 and 44..46 are unknown_2bd960.cpp) */
class c_game_engine_45c878 : public c_game_engine_2bd910
{
public:
	virtual long v22() { return 0; }
	virtual long v9() { return 3; }
	virtual bool v23();
	virtual bool v25();
	virtual void v28(long);
	virtual void v35(long);
	virtual void v36(long);
	virtual void v40();
	virtual void v37(long);
	virtual void v0(long, long, bool, long);
	virtual void v2(long, long);
	virtual bool v5(long, long);
	virtual void v14(long, s_stats *);
	virtual void v15(dword *, long, long);
	virtual bool v16(dword, long, long);
};

#endif
