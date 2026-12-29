"""port/test_witness.py: whether a busy PC held programs up during a test.

Some checks can go by no clock but the PC's: sound that a device takes
in real time, or two whole games that answer each other. When such a
check fails during a delay, the delay may explain the failure. A test
then repeats the run a few times at most and reports each retry.
A successful retry does not rule out an intermittent fault in the port.

    with test_witness.Witness() as witness:
        good = run()
    if not good and witness.saw_a_hold_up():
        ...

A program can wait for more than a processor. A test whose programs ask
the system for something that others may hold gives the witness that
question too: network_cards, for the kernel's one lock on all networks.

It needs nothing else of the port, as test_settings.py beside it.
Python 3's standard library only.
"""
import socket
import threading
import time


def network_cards():
    """Ask the kernel for the list of network cards, as the game does once a second. The answer waits while any program
    of the PC makes or removes a network, which every sandbox does"""
    socket.if_nameindex()


class Witness(threading.Thread):
    """Measure the longest delay beyond a requested 5 ms sleep while a test runs.
    If supplied, the function question runs after every fiftieth sleep.
    Its running time counts toward that sleep's delay.
    saw_a_hold_up says whether the longest delay reached HELD_UP seconds, or another limit given to it."""
    NAP, HELD_UP, NAPS_A_QUESTION = 0.005, 0.03, 50

    def __init__(self, question=None):
        super().__init__(daemon=True)
        self.question, self.over, self.longest = question, threading.Event(), 0.0

    def run(self):
        naps = 0
        while not self.over.is_set():
            before = time.monotonic()
            time.sleep(self.NAP)
            naps += 1
            if self.question and naps % self.NAPS_A_QUESTION == 0:
                self.question()
            self.longest = max(self.longest, time.monotonic() - before - self.NAP)

    def __enter__(self):
        self.start()
        return self

    def __exit__(self, *_):
        self.over.set()
        self.join()

    def saw_a_hold_up(self, seconds=HELD_UP):
        return self.longest >= seconds
