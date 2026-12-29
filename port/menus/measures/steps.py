"""Run the measurement that a script step's comment asks for, such as {game kills 2} or {campaign saved}.
Start with step_measurement, which finds the function to run by the words in LOOKS, DEEDS and OTHERS.
docs/measuring.md lists them all ("A player's settings", "How a game ends")."""
import struct

from measures.bombs import arm_bomb
from measures.campaign import campaign_step
from measures.carrying import drop_thing, outlast_round, pick_up, run_ahead
from measures.endings import judge_end, judge_standings, same_end_as_others
from measures.fights import (
    FightForHits, FightForLives, FightForPoints, FightWithoutHarm, end_own_lives, fire_rounds, strike_for_spite)
from measures.flags import bring_home, send_home
from measures.game import has_teams, read_game, read_game_and_player, values_of_game, weapon_choices
from measures.hill import stand_in_hill
from measures.idle import wait_for_session, watch_idle_film
from measures.layout import PLAYERS_MOST, TICKS
from measures.markers import watch_markers
from measures.results import ROWS, ROW_COUNT, ROW_SIZE, ROW_STANDING
from measures.rules import clock_within, is_grown, judge_level
from measures.variant import variant_values
from measures.variant_steps import compare_played_variant, previous_settings
from measures.vehicles import board_vehicle, drive_vehicle
from runner.memory import read_block, read_word


def results_page_shown(probe, asked):
    """{page N}: the results screen shows its page N."""
    yield probe.until_seconds(lambda: str(probe.page()) == asked, 4)
    page = probe.page()
    probe.said([("results", "page %s" % asked, "page %s" % page, str(page) == asked)])


def game_ends(probe, why):
    """{game ends WHY}: why the game that is just over ended, and whether it kept its variant's rules.
    The results must open on page 1, the teams' page, or on page 2 in a game without teams."""
    yield lambda: True
    game, page = probe.seen.games[-1] if probe.seen.games else None, probe.page()
    first = 1 if game and has_teams(*values_of_game(game)) else 2
    probe.said(judge_end(game, why) + same_end_as_others(probe, game) + [
        ("results", "open on page %d" % first, "page %s" % page, page == first)], game=game)


def game_places(probe, name):
    """{game places NAME}: the players' places on the results."""
    yield lambda: True
    count = read_word(probe.mem, probe.at(ROW_COUNT)) or 0
    raw = read_block(probe.mem, probe.at(ROWS), min(count, PLAYERS_MOST) * ROW_SIZE) or b""
    shown = [struct.unpack_from("<h", raw, i * ROW_SIZE + ROW_STANDING)[0] for i in range(len(raw) // ROW_SIZE)]
    probe.said([judge_standings(probe.seen.games[-1], shown)] if probe.seen.games
               else [("the places", name, "no game", False)])


def game_round(probe, number):
    """{game round N}: waits up to 180 real seconds for round N or a later round to start.
    It checks whether such a round is running after 30 more game ticks or when the tick goes backward."""
    def goes_on():
        got = read_game(probe.mem, probe.at)
        return got is not None and got["going"] == 1 and got["round"] + 1 >= int(number)
    yield probe.until_seconds(goes_on, 180)
    yield probe.ticks(TICKS)
    got = read_game(probe.mem, probe.at)
    probe.said([("the round", number, "round %d" % (got["round"] + 1) if got else "no game", goes_on())])


def game_holds(probe, name):
    """{game holds NAME}: the running game shows what its variant sets."""
    yield lambda: any(p["unit"] != -1 for p in (read_game(probe.mem, probe.at) or {"players": {}})["players"].values())
    yield probe.ticks(TICKS)
    yield probe.until_seconds(lambda: is_grown(probe), 10)
    got = read_game(probe.mem, probe.at)
    before = previous_settings({"what": "plays", "variant": name}, probe.results)
    verdicts = [] if before is None else compare_played_variant(variant_values(got["variant"]), before)
    probe.said(verdicts + judge_level(probe, got, weapon_choices()))


def game_over(probe):
    """Wait up to 90 seconds for {game near over}, then check again after one second.
    Treat the game as over when its finish flag is set or the game can no longer be read."""
    def over():
        got = read_game(probe.mem, probe.at)
        return got is None or got["finish"]
    yield probe.until_seconds(over, 90)    # A machine that is gone is missed after 22 seconds.
    # (its last pictures, with a dialog over them; no longer, for the dialog goes by itself when the results load)
    yield lambda at=probe.now: probe.now > at + 1
    probe.said([("the game", "over", "over" if over() else "it goes on", over())])


def game_near(probe, seconds):
    """{game near N}: waits until the round's clock shows at most N seconds, counting up or down."""
    if seconds == "over":
        yield from game_over(probe)
        return
    yield lambda: clock_within(read_game(probe.mem, probe.at), int(seconds))
    got = read_game(probe.mem, probe.at)
    probe.said([("the clock", "%s s left or less" % seconds, "%s s" % (got and got["clock"]),
                 clock_within(got, int(seconds)))])


# what a step waits for or reads in a game, by the word after {game
LOOKS = {"ends": game_ends, "places": game_places, "round": game_round, "holds": game_holds, "near": game_near}
# what the step's player does in it, with a whole number of its own
# For spites, the runner picks the first player who is not a juggernaut.
DEEDS = {"dies": end_own_lives, "kills": lambda probe, lives: FightForLives(probe, lives).run(),
         "spares": lambda probe, seconds: FightWithoutHarm(probe, seconds).run(),
         "hits": lambda probe, hits_wanted: FightForHits(probe, hits_wanted).run(),
         "strikes": lambda probe, lives: FightForPoints(probe, lives).run(), "spites": strike_for_spite,
         "fires": fire_rounds,
         "runs": run_ahead, "takes": pick_up, "stands": stand_in_hill, "drops": drop_thing, "returns": send_home,
         "scores": bring_home, "extends": outlast_round,
         "primes": lambda probe, seconds: arm_bomb(probe, seconds, "falls"),
         "plants": lambda probe, seconds: arm_bomb(probe, seconds, "planted"),
         "arms": lambda probe, points: arm_bomb(probe, points, "gone off"), "marks": watch_markers,
         "boards": board_vehicle, "drives": drive_vehicle}
# the steps outside a lobby's game
OTHERS = {"session": wait_for_session, "film": watch_idle_film, "page": results_page_shown, "campaign": campaign_step}


def step_measurement(probe, name):
    """The measurement {NAME} asks for, as a Probe plays one: a generator of waits."""
    what, asked = name.split(" ", 1)
    if what in OTHERS:
        yield from OTHERS[what](probe, asked)
        return
    verb, which = asked.split()
    if verb in LOOKS:
        yield from LOOKS[verb](probe, which)
        return

    def plays():
        got, me = read_game_and_player(probe)
        return got is not None and got["going"] == 1 and me in got["players"] and got["players"][me]["unit"] != -1
    # The step may come while the lobby still counts down to its game.
    yield probe.until_seconds(plays, 120)
    if plays():
        yield from DEEDS[verb](probe, int(which))
    else:
        probe.said([("the game", "goes on", "no game with this player", False)])
