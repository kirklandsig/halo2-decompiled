"""Test multiplayer pause screens, end dialogs and Windows memory offsets.

test_copy_offset_waits_for_mapping checks menu_copies.Copy. The remaining
tests check how menu_end_steps reads dialogs and closes the pause screen.
"""
from types import SimpleNamespace

import pytest


@pytest.fixture
def game_copy(online_path, tmp_path):
    import menu_copies

    return menu_copies.Copy("host", None, tmp_path)


def test_copy_offset_waits_for_mapping(game_copy, monkeypatch):
    import menu_copies

    copy = game_copy
    copy.proc = SimpleNamespace(pid=1)
    assert copy.memory() == (1, 0)
    copy.windows = ("test", 200)
    mappings = iter([None, 100])
    monkeypatch.setattr(menu_copies, "mapped_base", lambda pid, image: next(mappings))
    assert copy.memory() is None and copy.moved() == 0
    assert copy.memory() == (1, -100)
    assert copy.memory() == (1, copy.moved())


@pytest.fixture
def menu(game_copy, tmp_path):
    import menu_end_steps as steps
    from menu_planner import Planner

    planner = Planner(game_copy, [("end-game",)], tmp_path / "pad")
    planner.since = 0
    return steps, planner


def test_leave_dialog_logs_each_question_but_only_changes_during_focus_moves(menu):
    steps, planner = menu
    view = dict(number=steps.DIALOG_LEAVE, default=1, items=[dict(choice=0, name="leave")], focus=0)
    planner.read_choice = lambda: view
    for t in (1, 2):
        planner.results_asked = None
        planner.results_dialog(t)
    planner.answer_leaving(10, 0)
    text = steps.ChoiceDialog.describe(view)
    assert planner.end_views == [(1, text), (2, text)]
    assert planner.leaving == ["confirmed", 10, 1]
    assert planner.pad_file.read_text() == "tap b-button\ntap b-button\ntap a-button\n"


@pytest.mark.parametrize("view", [None, dict(items=[], focus=0), dict(items=[{}], focus=None)])
@pytest.mark.parametrize("leaving", [True, False])
def test_unreadable_dialog_waits_without_pressing(menu, view, leaving):
    steps, planner = menu
    planner.read_choice = lambda: view
    planner.results = [0, 1]
    act = (lambda t: planner.answer_leaving(t, 0)) if leaving else planner.results_dialog
    act(steps.CHANGE_WAIT - 1)
    assert not planner.notes
    act(steps.CHANGE_WAIT)
    warning = " (no press is made in a game on a list not read)" if leaving else ""
    message = "the dialog was not read from the copy's memory in %d s%s: the plan stops at step 1"
    assert planner.notes == [(steps.CHANGE_WAIT, message % (steps.CHANGE_WAIT, warning))]
    assert not planner.pad_file.exists()


@pytest.mark.parametrize("look", [True, False])
@pytest.mark.parametrize("stays", [True, False])
def test_pause_close_waits_between_taps_and_stops_after_three(menu, look, stays):
    steps, planner = menu
    history = {"host": {steps.SESSION_MARK % steps.SESSION_IN_GAME: 0}}
    if look:
        planner.look = ["closing", 0, 1]
        wait = steps.END_WAIT
        retry = "the pause screen: close, again"
    else:
        planner.end_goes_on(0, "closing", 1)
        wait = steps.CHANGE_WAIT / 2
        retry = "the pause list: B again"

    def advance(t, screens):
        if look:
            planner.pause_look_step(t, screens, history, 0)
        else:
            planner.end_game_step(t, screens, history)

    for count in (1, 2):
        advance(wait * count - 1, [steps.PAUSE_SCREEN])
        assert len(planner.notes) == count - 1
        advance(wait * count, [steps.PAUSE_SCREEN])
        assert planner.notes[-1] == (wait * count, "tap b-button (step 1, %s)" % retry)
    advance(wait * 3, [steps.PAUSE_SCREEN] if stays else [])
    assert planner.pad_file.read_text() == "tap b-button\ntap b-button\n"
    assert planner.index == 1
    if stays:
        assert planner.notes[-1][1] == "the pause screen stays after 3 taps of B: the plan stops at step 1"
    else:
        assert planner.stopped is None and planner.look is planner.ending is None
        if look:
            assert planner.notes[-1][1] == "the pause screen is closed"
        else:
            assert len(planner.notes) == 2
