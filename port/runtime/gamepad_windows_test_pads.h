/* port/runtime/gamepad_windows_test_pads.h: the pads of the Windows gamepad
   test (gamepad_windows_test.cpp) that the system's gamepad library does not
   present, as records both sides of the test share: the test sets them, and
   the stand-in library answers the backend's calls by them. */

/* the system's list of input devices is empty until the test asks for its
   parts, a bit each */
enum
{
	/* a mouse, a keyboard's volume keys, a gamepad that the gamepad library
	   presents (its name says so), two pads that nobody knows, and the first
	   of these once more */
	FAKE_LIST_MIXED = 1,
	/* two that the joystick calls read */
	FAKE_LIST_DUALSENSE = 2,
	FAKE_LIST_SWITCH = 4,
	/* the pads of port_fake_report_pads: two PlayStation 5 ones, a
	   PlayStation 4 one, and the wireless adapter for such a pad */
	FAKE_LIST_REPORT_1 = 8,
	FAKE_LIST_REPORT_2 = 32,
	FAKE_LIST_REPORT_3 = 64,
	FAKE_LIST_REPORT_4 = 128,
	/* the pads of port_fake_switch_pads */
	FAKE_LIST_SWITCH_1 = 256,
	FAKE_LIST_SWITCH_2 = 512,
	/* two pads of other makers and a wheel, for the joystick calls */
	FAKE_LIST_OTHER_MAKERS = 1024,
	/* the first of the halves in port_fake_switch_pads, the others' bits behind it */
	FAKE_LIST_HALF_1 = 2048,
	/* pads whose triggers are buttons, and a flight stick */
	FAKE_LIST_TWO_STICKS = 131072
};

/* the axes and the direction pad a joystick has, as the joystick calls say it
   (the first two axes, X and Y, are always there) */
enum
{
	FAKE_HAS_Z = 1, FAKE_HAS_R = 2, FAKE_HAS_U = 4, FAKE_HAS_V = 8, FAKE_HAS_DIRECTION = 16,
	FAKE_HAS_ALL = 31
};

/* a pad of the joystick calls, and its state as those calls give it */
struct fake_joypad
{
	volatile long plugged_in;
	unsigned short maker, model;
	unsigned int has;   /* its axes, FAKE_HAS_... */
	unsigned int count; /* its buttons, where their number matters */
	volatile unsigned long axis[6]; /* X, Y, Z, R, U, V, from 0 to 65535 */
	volatile unsigned long buttons;
	volatile unsigned long direction;
	volatile long checking; /* pause the search while another pad goes */
	volatile long state_calls;
};

/* a PlayStation pad of the stand-in's: set by the test, but for the counts */
struct fake_report_pad
{
	volatile long here;             /* 0: a read of it fails */
	volatile long kept;             /* another program has it for itself */
	volatile long silent;           /* it sends nothing */
	volatile long shorter;          /* so many bytes of a report are not sent */
	volatile unsigned char report[64];
	volatile long opened, closed, reads;
	volatile long wireless;         /* it has no cable: longer reports, a checksum */
	volatile long own_form;         /* it sends the maker's own form (a wireless one from its first motor report on) */
	volatile long sound_lookups;    /* the system was asked to read a sound report as buttons */
	volatile long sound_only;       /* a PlayStation 4 pad's report that has no buttons in it */
	volatile long refuses;          /* it takes no motor report */
	volatile long out_kept;         /* another program lets nobody write to it */
	volatile long out_opened, out_closed, writes, wrong;
	volatile unsigned char strong, weak; /* the motors, as last sent */
	volatile long busy;             /* set by the test: a report stays on its way, 1 until it is taken back, 2 until this is 0 */
	unsigned long *volatile on_its_way; /* that one's record of the system's */
	volatile long taken_back;
};

/* the pads of port_fake_switch_pads: two Switch Pro Controllers, two left and
   two right halves of a gamepad, and the two sides of the charging grip */
enum
{
	FAKE_HALF_LEFT = 2, FAKE_HALF_RIGHT, FAKE_HALF_LEFT_2, FAKE_HALF_RIGHT_2, FAKE_GRIP_SIDE, FAKE_GRIP_SIDE_2,
	FAKE_SWITCH_PADS
};

struct fake_switch_pad
{
	/* set by the test */
	volatile long here;
	volatile long wireless;        /* it has no cable: short reports at first, each for a change */
	volatile long opening;         /* hold a read open in the system, then refuse it */
	volatile long reject;          /* answer this order once without doing it */
	volatile long mute;            /* it answers nothing */
	volatile long out_kept;        /* another program lets nobody write to it */
	volatile long quiet;           /* it is out of reach: nothing comes from it, and nobody has said that it is gone */
	volatile long sits;            /* 1: it is a left half, 2: a right one, more: something else in the grip; 0: a whole pad */
	volatile unsigned char keys[3]; /* the bytes of its full report */
	volatile unsigned short place[4]; /* the sticks: 12 bits each, right and up positive */
	volatile unsigned char makers[18], players[22]; /* what it was measured to be */
	/* kept by the library, but the test may set the first */
	volatile long full;            /* it sends full reports, by itself */
	volatile long greeted, line, stays, asked, motors_on, shortened;
	volatile long opened, closed, reads, out_opened, out_closed, writes, wrong, motor_reports;
	volatile long left_step, right_step; /* the motors: 0 to 100 */
	volatile long lamps, lamp_orders;    /* the lamps that are lit, a bit each, 0 while they blink; and how often they were set */
	/* its own: the answer that waits, the next count, the short report last sent */
	volatile long answer;
	volatile unsigned char answers[64];
	volatile long turn;
	volatile unsigned char sent[12];
};
