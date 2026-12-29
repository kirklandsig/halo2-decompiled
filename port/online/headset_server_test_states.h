/* What headset_server_test.c and its stand-in for the sound server's client library
   (headset_server_test_stand_in.c) both have to know: the states of the server and the
   periods by which the stand-in counts the sound. */
#ifndef PORT_HEADSET_SERVER_TEST_STATES_H
#define PORT_HEADSET_SERVER_TEST_STATES_H

/* the states of the server, in the order in which it goes through them. In STANDS_STILL it keeps its
   connections but does not answer. */
enum { NOT_THERE, THERE, WENT, BACK, STANDS_STILL, GOES_ON };

/* when a stream was opened: before the server went, after it came back, after it stood still */
enum { BEFORE_OUTAGE, AFTER_OUTAGE, AFTER_STANDSTILL, PERIODS };

/* a stream that plays, or one that records */
enum { PLAYBACK, RECORDING, DIRECTIONS };

#endif
