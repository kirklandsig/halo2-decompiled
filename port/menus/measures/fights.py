"""Test what shots, strikes and deaths are worth under the game's settings.
Start with Fight.run for the fight itself. Its subclasses check kills, the points for them, friendly fire and shield
damage. end_own_lives tests deaths by grenade, strike_for_spite the juggernaut's rule for the other players and
fire_rounds ammunition."""
import math

from measures.game import (
    CARRIERS, JUGGERNAUT, SLAYER, Level, carries_something, in_hill, player_at, read_game, read_game_and_player,
    settings_of, trait_of)
from measures.gamepad import controlled_unit
from measures.layout import PROBE_MOST, TICKS
from measures.profile import FIRE, GRENADE, MELEE
from measures.walking import Walker, button_for, explore, feet
from runner.gamepads import PADS


# ticks to wait for death after the player releases the grenade button
GRENADE_OVER = 75
# how far a player walks from where its grenade rolled away
OTHER_GROUND = 4.0


def end_own_lives(probe, times):
    """The player at the step's gamepad throws grenades at its own feet until TIMES lives are gone, or its grenades
    are. A grenade may roll away down a slope, so a survivor walks to other ground for the next throw."""
    seen, done, deadline = probe.seen, 0, probe.now + PROBE_MOST - 20

    def dead():
        return controlled_unit(probe) == -1

    def carried():
        """What the player's unit has and where it is (Level.carried), or None."""
        got, me = read_game_and_player(probe)
        unit = got["players"][me]["unit"] if me is not None else -1
        return Level(probe).carried(unit) if unit != -1 else None

    def has_grenades():
        """Check for grenades and keep the reading so a survivor can walk away from the throw site."""
        nonlocal inventory
        inventory = carried()
        return inventory and sum(inventory.grenades)

    def moved_away():
        """Stop walking after death or once the player has left the throw site."""
        return dead() or math.dist((carried() or inventory).position, inventory.position) > OTHER_GROUND

    while done < times and probe.now < deadline:
        yield probe.until(lambda: not dead(), 1500)
        yield probe.ticks(20)
        me = player_at(probe)
        if me is None:
            yield probe.ticks(15)
            continue
        while not dead() and probe.now < deadline:
            yield from look_at_feet(probe, dead)
            inventory = None
            # (a single look that finds none proves nothing)
            yield probe.until(lambda: dead() or has_grenades(), 30)
            if dead() or not inventory or not sum(inventory.grenades):
                break
            yield from throw_grenade(probe)
            yield probe.until(dead, GRENADE_OVER)
            if not dead():
                yield from explore(probe, moved_away, probe.now + 20)
        probe.pad_line("stick %s 0 0" % feet(probe)[0]["look"][0])
        if not dead():
            break
        done += 1
        yield probe.ticks(4)
        seen.suicide(me, probe.tick)
    probe.said([("own deaths", "%d" % times, "%d" % done, done == times)])


def look_at_feet(probe, dead):
    """Keep aiming down until the pitch settles below -60 degrees, the player dies or 400 ticks pass.
    A grenade thrown ahead may roll away."""
    axes, wanted = feet(probe)
    lowest = [0.0, probe.tick]

    def settled():
        if abs(probe.pitch() - lowest[0]) > 0.5:
            lowest[:] = probe.pitch(), probe.tick
        return dead() or lowest[0] < -60 and probe.tick - lowest[1] >= 15
    probe.pad_line("stick %s 0 %d" % (axes["look"][0], 1 if wanted["inverted"] else -1))
    yield probe.until(settled, 400)


def throw_grenade(probe):
    """The step's player presses the button that throws one."""
    throw = button_for(probe, GRENADE)
    probe.pad_line("down %s" % throw)
    yield probe.ticks(3)
    probe.pad_line("up %s" % throw)


def juggernauts_of(got):
    """The players of the game GOT (read_game's) who are juggernauts now, none in another type."""
    if not got or settings_of(got)[1] != JUGGERNAUT:
        return []
    return [i for i in got["players"] if got["juggernauts"] >> i & 1]


def points_of_a_strike(values, engine, points, juggernauts, killer, victim):
    """Return the minimum and maximum points KILLER earns for killing VICTIM with a strike.
    POINTS gives each player's score before the kill. A kill normally earns one point.
    In Slayer, game_engine_player_death reports the strike to c_kill_scoring_engine::on_player_kill.
    With setting 0x1c, that function checks the lead after the killer gets the first point.
    The check expects a strike bonus and another point for killing the sole leader.
    If the victim shares the lead, accept either total. A first point that wins the round prevents both bonuses.
    In Juggernaut, JUGGERNAUTS lists the players with that role. Killing one earns nothing. A juggernaut earns one point
    for killing anyone else. Between two other players the killer loses one point with 0x44, otherwise none."""
    if engine == JUGGERNAUT:
        if victim in juggernauts:
            return 0, 0             # The killer becomes a juggernaut.
        if killer in juggernauts:
            return 1, 1
        return (-1, -1) if values[0x44] else (0, 0)
    if engine != SLAYER or not values[0x1c]:
        return 1, 1
    now = dict(points)
    now[killer] += 1
    if not values.get(0x5b) and values.get(0x2) and now[killer] >= values[0x2]:
        return 1, 1
    ahead, level = (sum(n > now[victim] for n in now.values()), sum(n == now[victim] for n in now.values()) - 1)
    return 2 + (not ahead and not level), 2 + (not ahead)


def strike_for_spite(probe, times):
    """Have the first local non-juggernaut try to take TIMES lives from other non-juggernauts."""
    def juggernauts():
        return juggernauts_of(read_game(probe.mem, probe.at))
    kept, deadline = probe.pad, probe.now + 20          # (the game draws one by lot once somebody plays)
    yield lambda: juggernauts() or probe.now > deadline
    yield probe.ticks(30)
    got = read_game(probe.mem, probe.at)
    current = juggernauts_of(got)
    players = got["players"] if got else {}
    others = [p["pad"] for i, p in sorted(players.items()) if i not in current and 0 <= p["pad"] < PADS]
    if not others:
        probe.said([("the strike", "a local player other than the juggernaut", "none" if got else "no game", False)])
        return
    probe.pad = others[0]
    yield from FightForPoints(probe, times, spites=True).run()
    probe.pad = kept


def saw_required_reload(seen, endless):
    """Return whether the last change loaded more rounds, from an empty reserve if ENDLESS.
    Wait for two changes after the initial reading before stopping the test."""
    if len(seen) < 3:
        return False
    (reserve, loaded), (_, now_loaded) = seen[-2:]
    return now_loaded > loaded and (not endless or not reserve)


def fire_rounds(probe, seconds):
    """Fire for up to SECONDS and check where the rounds for a reload come from.
    After at least two changes in ammunition, stop on a reload and check that the reserve decreases.
    A juggernaut with setting 0x46 also uses up the reserve, but weapon_get_reserve_rounds
    reports the maximum reserve. In that case keep firing until a reload from an empty reserve."""
    fire = button_for(probe, FIRE)
    got, me = read_game_and_player(probe)
    level = Level(probe)
    unit = got["players"][me]["unit"]
    values, engine = settings_of(got)
    endless = engine == JUGGERNAUT and bool(got["juggernauts"] >> me & 1 and values[0x46])
    seen = [level.rounds(unit)]
    probe.pad_line("down %s" % fire)
    end = probe.tick + seconds * TICKS
    while probe.tick < end and not saw_required_reload(seen, endless):
        yield probe.ticks(3)
        now = Level(probe).rounds(unit)
        if now != seen[-1]:
            seen.append(now)
    probe.pad_line("up %s" % fire)
    yield probe.ticks(5)
    reserves = [reserve for (reserve, loaded), (_, now_loaded) in zip(seen, seen[1:]) if now_loaded > loaded]
    loads, free = len(reserves), reserves.count(0)
    probe.said([("ammunition", "setting 0x46 on, a juggernaut: loaded again with nothing left over" if endless
                               else "no juggernaut with setting 0x46: what is loaded comes from what is left over",
                 "%d left over and %d loaded, %d and %d after %d reload%s" %
                 (seen[0] + seen[-1] + (loads, "" if loads == 1 else "s")),
                 free if endless else loads and seen[-1][0] < seen[0][0])])


class Fight:
    """Move the step's player toward the nearest eligible target and attack with shots and strikes.
    If another team is in the game, wait for an eligible opponent instead of attacking a teammate.
    A local target comes to meet the attacker unless the fight calls for it to stay put.
    The subclasses below decide who can only strike, who stays put, when to stop and what to check."""

    CLOSE = False           # whether it is fired from close by only, to keep hills and walls out of the way
    # Stopping distances in map units. In a close fight each player who moves uses CLOSE_STOP,
    # except that an attacker limited to strikes always uses ATTACKER_STOP.
    ATTACKER_STOP, TARGET_STOP, CLOSE_STOP = 0.9, 5.0, 1.6
    ROUTE_DISTANCE = 8      # Beyond this distance follow a known route if possible.
    FIRE_RANGE, CLOSE_RANGE, STRIKE_RANGE = 7, 2.8, 1.3
    FIRE_DEGREES, STRIKE_DEGREES = 12, 30     # Heading errors must be below these limits.
    FIRE_TICKS = 4          # ticks credited per firing interval, even when checking hits more often
    LOOK_TICKS = FIRE_TICKS     # ticks from one look at the fight to the next
    LAST_TICKS = 5          # ticks from the end of the fight until the verdicts are read

    def __init__(self, probe, times):
        self.probe, self.times, self.walkers = probe, times, {}
        self.fire, self.melee = button_for(probe, FIRE), button_for(probe, MELEE)
        self.lives, self.taken, self.units_before = 0, [], {}      # the others' lives that ended, and whose they were
        self.points_before, self.who = None, None
        # seconds of fire; whether the button is down; the last strike's tick
        self.fired, self.firing, self.struck = 0, False, -99
        # whether the player can only strike, as of the last look
        self.by_hand = False

    def is_over(self):
        raise NotImplementedError

    def may_attack(self, got, player):
        """Whether the fight goes for this PLAYER."""
        return True

    def look_at_other(self, got, me, units):
        """What this kind of fight reads of the two players at each look."""

    def verdicts(self):
        raise NotImplementedError

    def run(self):
        """Run the fight and report its verdicts through the probe.
        Count deaths, choose the nearest eligible target, read both players,
        move into range and attack. Yield waits between readings until the
        fight ends or time runs out. Stop the walkers and release the fire
        button before the final wait and the verdicts."""
        probe, deadline = self.probe, self.probe.now + PROBE_MOST - 20
        while not self.is_over() and probe.now < deadline:
            got, me = read_game_and_player(probe)
            if not got or me is None or got["going"] != 1:
                # (the last life may have ended the round, or the game)
                if got and me is not None and self.points_before is not None:
                    self.lives = max(self.lives, got["players"][me]["score"] - self.points_before)
                if got and got["finish"]:
                    break
                yield probe.ticks(10)
                continue
            if self.points_before is None:
                self.points_before = got["players"][me]["score"]
            self.fired += self.FIRE_TICKS / TICKS if self.firing else 0
            self.count_lives(got, me)
            level = Level(probe)
            units = {i: level.carried(p["unit"]) for i, p in got["players"].items() if p["unit"] != -1}
            nearest = self.nearest(got, me, units)
            if nearest is None:
                yield probe.ticks(6)
                continue
            far, self.who = nearest
            self.by_hand = self.strikes_only(got, me)
            self.look_at_other(got, me, units)
            if self.CLOSE and self.is_over():
                break
            off = self.close_in(got, me, units, far)
            self.attack(off, far)
            yield probe.ticks(self.LOOK_TICKS)
        for walker in self.walkers.values():
            walker.stop()
        probe.pad_line("up %s" % self.fire)
        yield probe.ticks(self.LAST_TICKS)
        probe.said(self.verdicts())

    def strikes_only(self, got, me):
        return False

    def count_lives(self, got, me):
        for i, player in got["players"].items():
            if i != me and self.units_before.get(i, -1) != -1 and player["unit"] == -1:
                self.lives += 1
                self.taken.append(i)
            self.units_before[i] = player["unit"]

    def nearest(self, got, me, units):
        """(how far off the nearest player is that the fight may go for, that player), or None."""
        if not units.get(me):
            return None
        players, side = got["players"], got["players"][me]["team"]
        others = [(math.dist(units[me].position, unit.position), i) for i, unit in units.items() if i != me and unit]
        if any(p["team"] != side for p in players.values()):
            others = [o for o in others if players[o[1]]["team"] != side]
        return min((o for o in others if self.may_attack(got, o[1])), default=None)

    def stands_still(self, got, player):
        """Whether the other player is left where it is."""
        return False

    def close_in(self, got, me, units, far):
        """Move toward the target. Move it toward the attacker too if it is local and need not stay put.
        Return how many degrees the view of the step's player is off its heading, or None during a detour or
        without control of a unit."""
        probe, other_pad = self.probe, got["players"][self.who]["pad"]
        mine, there = units[me].position, units[self.who].position
        for pad in (probe.pad, other_pad):
            if 0 <= pad < PADS and pad not in self.walkers:
                self.walkers[pad] = Walker(probe, pad)
        apart_yet = far > self.ROUTE_DISTANCE
        for walker in self.walkers.values():
            walker.patient = not apart_yet
        walker = self.walkers[probe.pad]
        off = walker.step(mine, walker.via(mine, there) if apart_yet else there,
                          self.CLOSE_STOP if self.CLOSE and not self.by_hand else self.ATTACKER_STOP)
        if other_pad in self.walkers and not self.stands_still(got, self.who):
            other = self.walkers[other_pad]
            other.step(there, other.via(there, mine) if apart_yet else mine,
                       self.CLOSE_STOP if self.CLOSE else self.TARGET_STOP)
        return off

    def attack(self, off, far):
        """Fire or strike when the range, aim and rules of this fight allow it."""
        probe = self.probe
        fire_range = self.CLOSE_RANGE if self.CLOSE else self.FIRE_RANGE
        shoot = (off is not None and far < fire_range and abs(off) < self.FIRE_DEGREES
                 and not self.by_hand and self.may_fire())
        if shoot != self.firing:
            probe.pad_line("%s %s" % ("down" if shoot else "up", self.fire))
            self.firing = shoot
        if off is not None and far < self.STRIKE_RANGE and abs(off) < self.STRIKE_DEGREES and self.may_strike():
            probe.pad_line("tap %s" % self.melee)
            self.struck = probe.tick

    def may_fire(self):
        return True

    def may_strike(self):
        return True


class FightForLives(Fight):
    """Fights for a count of TIMES lives, using the player's score gain to catch deaths missed as a round ends."""

    LAST_TICKS = 15         # (a point comes some ticks after the life)

    def is_over(self):
        return self.lives >= self.times

    def verdicts(self):
        return [("kills", "%d" % self.times, "%d" % self.lives, self.is_over())]


class FightForPoints(FightForLives):
    """Take the lives with strikes only, and check the points the player gets for them.
    If another player leads alone, attack only that leader. With SPITES, ignore the lead and attack only players
    who are not juggernauts."""

    def __init__(self, probe, times, spites=False):
        super().__init__(probe, times)
        got, self.me = read_game_and_player(probe)
        self.spites = spites
        self.values, self.engine = settings_of(got)
        self.points = dict((i, p["score"]) for i, p in got["players"].items())      # before the fight
        self.roles = []         # who was a juggernaut, each time that changed: [tick, players]

    def strikes_only(self, got, me):
        return True

    def may_attack(self, got, player):
        """Whether the fight goes for this PLAYER. Also note in roles who the juggernauts are, each time that changes."""
        juggernauts = juggernauts_of(got)
        if not self.roles or self.roles[-1][1] != juggernauts:
            self.roles.append([self.probe.tick, juggernauts])
        if self.spites:
            return player not in juggernauts
        best = sorted(((p["score"], i) for i, p in got["players"].items()), reverse=True)
        leader = best[0][1] if len(best) > 1 and best[0][0] > best[1][0] else None
        return leader in (None, self.me, player)

    def juggernauts_before_death(self, victim):
        """Who had the role before VICTIM's last death, which may have given it to another."""
        games = self.probe.seen.games
        died = next((d["tick"] for d in reversed(games[-1]["deaths"] if games else []) if d["player"] == victim),
                    self.probe.tick)
        return next((who for tick, who in reversed(self.roles) if tick < died), [])

    def points_due(self):
        """What the lives it took are worth together, (least, most)."""
        had, least, most = dict(self.points), 0, 0
        for victim in self.taken:
            each = points_of_a_strike(self.values, self.engine, had, self.juggernauts_before_death(victim), self.me,
                                      victim)
            had[self.me] += each[0]
            least, most = least + each[0], most + each[1]
        return least, most

    def whose_lives(self):
        """Describe the victims and starting scores. Include the changes of role only with SPITES."""
        words = "%d li%s of player%s %s, with %s before" % (
            len(self.taken), "fe" if len(self.taken) == 1 else "ves", "" if len(self.taken) == 1 else "s",
            " ".join(str(i + 1) for i in self.taken) or "none",
            " ".join("%d" % self.points[i] for i in sorted(self.points)))
        if not self.spites:
            return words
        return words + ", the juggernaut player " + ", then ".join(
            " ".join(str(i + 1) for i in who) or "none" for _, who in self.roles)

    def verdicts(self):
        now, (least, most) = read_game(self.probe.mem, self.probe.at), self.points_due()
        has = now["players"][self.me]["score"] - self.points[self.me] if now and self.me in now["players"] else None
        setting = 0x44 if self.engine == JUGGERNAUT else 0x1c
        return super().verdicts() + [(
            "the points", "setting 0x%x %s: %s" % (setting, "on" if self.values.get(setting) else "off",
                                                   "%d" % least if least == most else "%d to %d" % (least, most)),
            "%s for %s" % (has, self.whose_lives()),
            bool(self.taken) and has is not None and least <= has <= most)]


class FightWithoutHarm(Fight):
    """Check that friendly fire leaves the target unharmed for TIMES seconds of firing.
    Stop early and fail if the target's body vitality falls below 0.99 or another player loses a life."""

    CLOSE = True

    def __init__(self, probe, times):
        super().__init__(probe, times)
        self.hurt = False

    def is_over(self):
        return self.hurt or self.lives > 0 or self.fired >= self.times

    def look_at_other(self, got, me, units):
        self.hurt = self.hurt or Level(self.probe).harmed(got["players"][self.who]["unit"])

    def verdicts(self):
        harmed = self.hurt or self.lives > 0
        return [("friendly fire", "off: no harm in %d s of fire" % self.times, "%s in %.0f s" % (
            "harm" if harmed else "none", self.fired), not harmed and self.fired >= self.times)]


class FightForHits(Fight):
    """Checks how much damage shots or strikes do to another player's shields. Compares the smallest loss in
    TIMES hits with the first full measurement of that kind, allowing for the damage settings and the rules
    for players in the hill, carriers and juggernauts."""

    CLOSE, LOOK_TICKS = True, 2
    MIN_SHIELD_LOSS = 0.005     # Count only larger losses that leave some shield.
    STRIKE_TICKS = 45           # Wait more than this many ticks between strikes.
    WALLED_TICKS = 120          # Try a detour after more than this many quiet ticks at close range.

    def __init__(self, probe, times):
        super().__init__(probe, times)
        self.shields, self.falls = {}, []       # last shield readings by target and losses from shots or strikes
        # the settings that count for a shot: of who fires it, and of who takes it
        self.traits = None, None
        self.quiet = probe.tick                 # since when nothing got through

    def is_over(self):
        return len(self.falls) >= self.times

    def strikes_only(self, got, me):
        return carries_something(got, me)       # (who carries something has no weapon to fire)

    def stands_still(self, got, player):
        return carries_something(got, player) or in_hill(got, player)

    def look_at_other(self, got, me, units):
        shield, before = units[self.who].shield, self.shields.get(self.who, 0)
        traits = trait_of(got, me)[0], trait_of(got, self.who)[1]
        if traits != self.traits:
            self.traits, self.falls = traits, []        # (another rule from here on)
        if shield <= 0 or shield < before - self.MIN_SHIELD_LOSS:
            self.quiet = self.probe.tick
        if 0 < shield < before - self.MIN_SHIELD_LOSS:
            self.falls.append(before - shield)
        self.shields[self.who] = shield

    def close_in(self, got, me, units, far):
        off = super().close_in(got, me, units, far)
        if off is None or far > self.CLOSE_RANGE:
            self.quiet = self.probe.tick
        elif self.probe.tick - self.quiet > self.WALLED_TICKS:
            for walker in self.walkers.values():
                walker.astray()
            self.quiet = self.probe.tick
        return off

    def may_fire(self):
        return not self.firing      # release the button between firing intervals

    def may_strike(self):
        return self.by_hand and self.probe.tick - self.struck > self.STRIKE_TICKS

    def factor(self, got):
        """Return (how much the settings multiply the harm of a shot or strike, the words that say why).
        Setting 0x68 makes the harm 1.5 times as much and 0x69 halves it. The rules for carriers, juggernauts and
        players in the hill come on top."""
        values, engine = settings_of(got)
        factor, why = (1.5 if values[0x68] else 1.0) * (0.5 if values[0x69] else 1.0), ""
        if self.shields and carries_something(got, self.who) and values[CARRIERS[engine].damage_taken]:
            factor, why = factor * 0.5, "at a carrier with setting 0x%x, " % CARRIERS[engine].damage_taken
        if self.by_hand and not values[CARRIERS[engine].damage_dealt]:
            factor, why = factor * 1.5, "by a carrier with setting 0x%x at 0, " % CARRIERS[engine].damage_dealt
        where = "a juggernaut" if engine == JUGGERNAUT else "somebody in the hill"
        for setting, times_more, words in zip(self.traits, (1.5, 0.5), ("by", "at")):
            if setting and values[setting]:
                factor, why = factor * times_more, why + "%s %s with setting 0x%x, " % (words, where, setting)
            elif setting:
                why += "%s %s with setting 0x%x off, " % (words, where, setting)
        return factor, "%ssettings 0x68 at %d, 0x69 at %d" % (why, values[0x68], values[0x69])

    def verdicts(self):
        factor, why = self.factor(read_game(self.probe.mem, self.probe.at))
        way, least, kept = "a strike" if self.by_hand else "a shot", min(self.falls or [0]), self.probe.kept
        # (a measurement that was cut short is no measure for the others)
        first = kept.setdefault(way, least / factor) if self.is_over() else kept.get(way)
        times = least / (first or 1)
        return [(way, "%s: %g times the first one's" % (why, factor),
                 "%.4f of the shields, %.2f times, the least of %d" % (least, times, len(self.falls)),
                 self.is_over() and abs(times - factor) < 0.06)]
