/* port/runtime/gamepad_windows_test_pads.h

   The Windows gamepad test and its stand-in library share these records
   for joysticks and pads read through device reports. The test supplies
   the input. The library records what the backend asks for and sends. */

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
	/* the two Pro Controllers in port_fake_switch_pads */
	FAKE_LIST_SWITCH_1 = 256,
	FAKE_LIST_SWITCH_2 = 512,
	/* two pads of other makers and a wheel, for the joystick calls */
	FAKE_LIST_OTHER_MAKERS = 1024,
	/* the first of the four halves and two grip sides in port_fake_switch_pads.
	   The other five have the next five bits, up to 65536 */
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
	volatile long checking; /* 1 requests a pause while another pad disconnects, 2 means the search is waiting, 0 lets it resume */
	volatile long state_calls;
};

/* A PlayStation pad or its adapter. The test supplies the input report
   and controls which calls succeed. The library records calls, motor
   speeds and the progress of pending writes. */
#define FAKE_REPORT_PADS 4
struct fake_report_pad
{
	volatile long here;             /* 0: a read of it fails */
	volatile long kept;             /* another program prevents opening the pad for reading */
	volatile long silent;           /* it sends nothing */
	volatile long shorter;          /* bytes omitted from the 64-byte report unless own_form is set */
	volatile unsigned char report[64];
	volatile long opened, closed, reads;
	volatile long wireless;         /* it has no cable: longer reports, a checksum in the motor reports */
	volatile long own_form;         /* send long wireless reports after a wireless motor write completes immediately, even if the report is invalid */
	volatile long sound_lookups;    /* button, stick, trigger or direction queries on sound-only reports */
	volatile long sound_only;       /* mark long wireless PlayStation 4 reports as sound only */
	volatile long refuses;          /* it takes no motor report */
	volatile long out_kept;         /* another program lets nobody write to it */
	volatile long out_opened, out_closed, writes, wrong;
	volatile unsigned char strong, weak; /* the motors, as last written without waiting */
	/* Hold a motor write pending. With 1 the backend can cancel it.
	   With 2 it stays pending until a read sees busy cleared. */
	volatile long busy;
	unsigned long *volatile on_its_way; /* the pending write's status record, or null */
	volatile long taken_back;
};

/* the pads of port_fake_switch_pads: two Switch Pro Controllers, two left and
   two right halves of a gamepad, and the two sides of the charging grip */
enum
{
	FAKE_HALF_LEFT = 2, FAKE_HALF_RIGHT, FAKE_HALF_LEFT_2, FAKE_HALF_RIGHT_2, FAKE_GRIP_SIDE, FAKE_GRIP_SIDE_2,
	FAKE_SWITCH_PADS
};

/* These are the commands the backend sends to a Switch pad. A test can
   set reject to any of them except FAKE_READ_CALIBRATION. The pad then
   refuses that command once. Calibration reads have their own handler. */
enum
{
	FAKE_DEVICE_INFO = 0x02, FAKE_INPUT_MODE = 0x03, FAKE_READ_CALIBRATION = 0x10,
	FAKE_SET_LAMPS = 0x30, FAKE_ENABLE_MOTORS = 0x48
};

struct fake_switch_pad
{
	/* set by the test */
	volatile long here;
	volatile long wireless;        /* it has no cable: short reports at first, each for a change */
	volatile long opening;         /* 1 requests a pause, 2 means open for reading waits until 0, then fails */
	volatile long reject;          /* refuse this command once, except for calibration reads */
	volatile long mute;            /* answer neither greetings nor orders */
	volatile long leaves;          /* it goes out of the grip, mute and quiet, once it was told to stay on the cable */
	volatile long out_kept;        /* another program prevents opening the pad for writing */
	volatile long quiet;           /* block all reports while the pad remains connected */
	volatile long device_type;     /* 0 whole pad or empty grip side, 1 left half, 2 right half, higher for other contents */
	volatile unsigned char keys[3]; /* the three button bytes, 3 to 5 of its full report (layout in gamepad_nintendo.c) */
	volatile unsigned short place[4]; /* left X, left Y, right X, right Y, 12 bits each. Right and up are positive. */
	volatile unsigned char makers[18], players[22]; /* factory and player stick calibration data */

	/* The library records these. The test can also start a pad in full mode. */
	volatile long full;            /* send full reports continuously */
	/* greeted, line and stays count the cable's greetings, speed changes and
	   commands to stay while the pad is not mute.
	   asked counts all orders but those for the lamps.
	   motors_on is 1 once the motors are enabled. shortened counts the
	   accepted requests to return to short reports. */
	volatile long greeted, line, stays, asked, motors_on, shortened;
	volatile long opened, closed, reads, out_opened, out_closed, writes, wrong, motor_reports;
	volatile long processed;          /* state reports followed by another ReadFile call */
	volatile long stop_reports;       /* consecutive motor reports with both speeds zero */
	volatile long left_step, right_step; /* the motors: 0 to 100, or -1 for a bad encoding */
	volatile long lamps, lamp_orders;    /* lit lamp bits (0 while blinking) and number of lamp orders */

	/* The library keeps these. answer is 1 while the reply in answers waits
	   to be read. The low four bits of turn give the next output
	   sequence number. sent holds the initial state until the first change,
	   then the last short report, for comparison with the next one. */
	volatile long answer;
	volatile unsigned char answers[64];
	volatile long turn;
	volatile unsigned char sent[12];
};

#ifndef PORT_FAKE_GAMEPAD_LIBRARY
/* One bit per game port, starting at bit zero. */
enum { ALL_FOUR_PORTS = 0xf };

/* Expected game buttons clockwise from up. Codes 8 through 15 are neutral. */
static const unsigned short direction_masks[16] = {
	FAKE_UP, FAKE_UP | FAKE_RIGHT, FAKE_RIGHT, FAKE_RIGHT | FAKE_DOWN,
	FAKE_DOWN, FAKE_DOWN | FAKE_LEFT, FAKE_LEFT, FAKE_LEFT | FAKE_UP
};
#endif
