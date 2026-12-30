"""Test the checks of movie_test.py on made-up results, without playing a film.

The cases are the speakers' levels, output that is cut short, the pictures' times and the tone's limits.
"""
from unittest.mock import Mock

import movie_test


def test_speaker_notes():
    """Accept only a play whose last two notes are the outputs and then the levels.
    The second item of a note is its position in the sound, which this check ignores."""
    outputs = ("outputs", 17, [(0, 0), (1, 0), (4, 0), (5, 0)])
    levels = ("levels", 23, [(0, 0), (1, 0), (4, -601), (5, -601)])
    too_loud = ("levels", 23, [(0, 0), (1, 0), (4, -361), (5, -361)])
    for notes, expected in (([], False), ([outputs], False), ([levels, outputs], False),
                            ([outputs, too_loud], False),
                            ([outputs, levels], True), ([levels, outputs, levels], True)):
        cases = Mock()
        cases.play.return_value = {"notes": notes}
        movie_test.check_rear_speakers_play_at_the_lower_level(cases, None)
        cases.check.assert_called_once()
        assert cases.check.call_args.args[1] is expected


def test_finished_cleanly():
    clean = dict(done=True, status=0, device={"open": "0"}, memory={"held": "0"})
    assert movie_test.finished_cleanly(clean)
    for change in (dict(done=False), dict(status=1), dict(device={}), dict(memory={"held": "1"})):
        assert not movie_test.finished_cleanly({**clean, **change})


def test_timing_groups():
    """Skip only the first picture of a play and stop comparing sound exactly at its end."""
    delay = 0.25
    end = 2 * movie_test.PERIOD + delay
    group = [dict(number=2, at=1, sound=2), dict(number=3, at=3, sound=4)]
    first_due = movie_test.PERIOD + delay
    assert movie_test.picture_timing(group, delay, sound_until=end) == ([1 - first_due, 3 - end], [2 - first_due])
    assert movie_test.timing({"pictures": group}, delay) == ([3 - end], [4 - end])
    assert movie_test.timing({"pictures": []}) == ([], [])
    assert movie_test.timing({"pictures": group[:1]}) == ([], [])


def test_tone_limits():
    """Check both sides of the amplitude tolerance and the inclusive step limit."""
    size = movie_test.MONO_TONE[1]
    loud = size * movie_test.UNIT
    for factor in (0.94, 1.06):
        assert not movie_test.amplitude_matches(loud * factor, size)
    for factor in (0.96, 1.04):
        assert movie_test.amplitude_matches(loud * factor, size)
    assert movie_test.tone_step_fits(2, 0, 0)
    assert not movie_test.tone_step_fits(3, 0, 0)
    assert movie_test.tone_step_fits(100, 1000, 600)
    assert not movie_test.tone_step_fits(100, 1000, 500)


if __name__ == "__main__":
    test_speaker_notes()
    test_finished_cleanly()
    test_timing_groups()
    test_tone_limits()
