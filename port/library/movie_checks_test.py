"""Check the film fixture's verdicts on incomplete output."""
from unittest.mock import Mock

import movie_test


def test_speaker_notes():
    outputs = ("outputs", 17, [(0, 0), (1, 0), (4, 0), (5, 0)])
    levels = ("levels", 23, [(0, 0), (1, 0), (4, -361), (5, -361)])
    for notes, expected in (([], False), ([outputs], False), ([levels, outputs], False),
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


if __name__ == "__main__":
    test_speaker_notes()
    test_finished_cleanly()
