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

A program can also wait for a system resource that another program holds.
Pass a probe to Witness to time a call that needs the same resource.
For example, network_cards asks for the list of network cards and can
wait for the kernel's lock on all networks.

It needs nothing else of the port, as test_settings.py beside it.
Python 3's standard library only.
"""
import socket
import threading
import time


def network_cards():
    """Ask the kernel for the list of network cards. The game requests a refresh at most once a second.
    The call can wait while another program creates or removes a network."""
    socket.if_nameindex()


class Witness(threading.Thread):
    """Measure the longest delay beyond a requested 5 ms sleep while a test runs.
    After every fiftieth sleep, call the optional probe and count its running
    time toward that sleep's delay. The return value is ignored.
    saw_a_hold_up says whether the longest delay reached HELD_UP seconds, or another limit given to it."""
    NAP, HELD_UP, NAPS_PER_PROBE = 0.005, 0.03, 50

    def __init__(self, probe=None):
        super().__init__(daemon=True)
        self.probe, self.over, self.longest = probe, threading.Event(), 0.0

    def run(self):
        naps = 0
        while not self.over.is_set():
            before = time.monotonic()
            time.sleep(self.NAP)
            naps += 1
            if self.probe and naps % self.NAPS_PER_PROBE == 0:
                self.probe()
            self.longest = max(self.longest, time.monotonic() - before - self.NAP)

    def __enter__(self):
        self.start()
        return self

    def __exit__(self, *_):
        self.over.set()
        self.join()

    def saw_a_hold_up(self, seconds=HELD_UP):
        return self.longest >= seconds
