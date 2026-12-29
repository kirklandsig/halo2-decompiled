"""Fight nearby enemies one gamepad action at a time.

Start with fight_step. It decides whether to fight, calls judge_fire to check the last attack,
picks a target with pick_enemy and sends the next action through fight_push.

A nearby enemy or a recent hit can start a fight. The fight ends when no eligible enemy remains,
time runs out or a low shield calls for a retreat (retreat.py). The player aims with the game's
look-stick rule when available (aim.py). Otherwise it adjusts the horizontal and vertical aim
one at a time. It can fire during an adjustment or at the end of one.

The player checks one pending attack at a time. A second after a burst it checks how much body and
shield the target has left. It counts the burst as effective sooner if the target disappears.
It leaves an enemy alone for a while after repeated ineffective bursts. An enemy seen with a shield can kill with
one blow, so the player backs away while firing. At arm's length the player can strike and follow
the blow with a burst."""

import math
import types

from winplay.geometry import angle_change, angles, bearing, flat
from winplay.player.arms import rounds_of
from winplay.player.common import (
    FOOTING_BACK, LEVEL_ARMS_PUSHES, LEVEL_FIGHT_AIM, LEVEL_FIGHT_CLOSE, LEVEL_FIGHT_NEAR, LEVEL_FIGHT_RANGE,
    LEVEL_FIGHT_SHIELD, LEVEL_PULL_EVERY, LEVEL_PULL_TICKS, LEVEL_SEARCH_READS, LEVEL_SHIELD_LOW, LEVEL_TURN_FAST,
    LEVEL_TURN_GAIN, LEVEL_VITALS_EVERY, STICK_DEAD)
from winplay.player.look import fast_reads
from winplay.player.look_tests import PUSH_RATE_MIN
from winplay.player.pushes import reads_for, toward
from winplay.player.sight import FIGHT_WIDE

FIGHT_STALE = 3.0 * LEVEL_VITALS_EVERY    # maximum age in seconds of the unit readings used in a fight
FIGHT_HIT = 8.0                 # seconds after a hit when an enemy anywhere in range can start a fight
FIGHT_FAR = LEVEL_FIGHT_RANGE   # extended range on board, during a hunt or against an enemy seen with a shield
FIGHT_RECENT = 3.0              # seconds after an effective attack when a distant enemy can keep the fight going
FIGHT_MOST, FIGHT_REST = 60.0, 8.0  # usual fight limit and pause before the next fight, in seconds
FIGHT_LET = 25.0                # seconds to pause after an ineffective fight or to ignore a target after FIGHT_DRY misses
FIGHT_DRY = 4                   # consecutive counted misses before the player leaves a target alone
FIGHT_ALLY = 8.0                # seconds to ignore a target when an ally blocks the shot
FIGHTS_KEPT = 200               # the fights the report keeps
RETREAT_NONE = 10.0             # with no place to go back to, the fight goes on for so long before the retreat is tried again
RUN_NEAR, RUN_STUCK = 2.0, 2    # a way that is run is stopped on for an enemy this near, after so many pushes that failed
# Switch for distance only if the target is beyond SWITCH_NEAR and over SWITCH_FACTOR times as far as the nearest enemy.
SWITCH_NEAR, SWITCH_FACTOR = 1.5, 1.5
CHARGE = 5.0                    # with every weapon empty an enemy this near is walked up to
CHARGE_STOP = 0.6               # distance to leave between the unit and the enemy at the end of a charge
MELEE, MELEE_HOLD = 1.1, 2      # striking distance and reads to hold the button
GRENADE_HOLD = 4                # ticks to hold the grenade trigger
KEEP_OFF = 3.5                  # one seen with a shield is backed away from when it is this near
FIGHT_MIN_DISTANCE = 0.2        # lower bound on horizontal range for pitch and aim calculations
FIGHT_PITCH = 8.0               # degrees up or down: the view is on an enemy,
FIGHT_THIN, FIGHT_LOW = 0.2, 0.12   # or this near its middle to the side and up or down, for one without a shield is small
FIGHT_TURN, FIGHT_TILT = 14, 14     # the most reads of a turn, and of a tilt;
FIGHT_TILTS = 6                 # tilts at one target before the next grenade or burst decision
FIGHT_NUDGE = 3                 # the most reads the view is brought nearer for while the trigger is held,
FIGHT_FINE = 1.0                # when the turn or tilt per read exceeds so many degrees
# Beyond FIGHT_TRACK degrees fire only at the end of a turn. Beyond FIGHT_SNAP skip the burst altogether.
FIGHT_TRACK, FIGHT_SNAP = 15.0, 30.0
PULL_SNAP = 10.0                # tighter angle in degrees for a weapon fired pull by pull beyond PULL_NEAR
PULL_NEAR = 2.0                 # up to this distance even a single pull uses FIGHT_SNAP
FIGHT_JUDGED = 1.0              # seconds before checking damage from a burst
DAMAGE_LEAST = 0.02             # minimum combined loss of body and shield for an attack to count if the target remains
BLOW_MISS_MAX_LOSS = 0.05       # maximum combined loss of body and shield that still counts as a missed blow
BLOW_JUDGED = 0.5               # seconds before checking damage from a blow
GRENADE_JUDGED = 2.0            # seconds before checking damage from a grenade
FIGHT_HOLD = 5                  # ticks a push that only holds the trigger lasts
BLOW_BURST = 15                 # ticks of fire after a blow unless the weapon fires pull by pull
CLIMB_MOST = 16.0               # a held trigger lifts the view by so many degrees from push to push at most
TRIGGER_QUICK = (1, 2)          # the triggers pulled at the quicker rate: once per pull and press and hold
# an enemy this near whose shield is down is finished before the unit goes back, while its body holds and for so long
FINISH_NEAR, FINISH_SHIELD, FINISH_BODY, FINISH_MOST = 6.0, 0.05, 0.6, 6.0
COVER_CLOSE = 2.0               # with a place out of sight near, an enemy this near keeps the unit from going back


def range_word(away):
    """Return the distance label the report uses to group damage from bursts."""
    return "under 2" if away < 2.0 else "2 to 4" if away < 4.0 else "4 to 6" if away < 6.0 else "over 6"


def make_attack(enemy, judge_at, weapon=None, **details):
    """Record the target's strength before an attack and when judge_fire should check it again."""
    return {"index": enemy["index"], "total": enemy["body"] + enemy["shield"], "second": judge_at,
            "weapon": weapon, **details}


class Fight:
    """The fight, one push at a time."""

    def fresh(self):
        self.fight_on = True                        # (the checks also play without the rule)
        self.fight, self.fights = None, []          # the one that is on; each one's note
        self.climbs = {}                            # how far a held trigger lifts the view from push to push, by weapon
        self.turn_fast = None                       # degrees a read with the look stick right over, learned
        self.blows, self.finishes = 0, 0
        self.damage_by_range = {}                   # (weapon, distance label) to bursts, rounds used and damage
        Fight.begin_again(self)

    def begin_again(self):
        """What is kept only until the level is set back."""
        self.fight_rest = None                      # the pause after one: {"from", "until"}
        self.let_be = {}                            # a unit's index: until when it is not fought
        self.shielded = set()                       # units seen with a shield, even after it drops
        self.vain = set()                           # enemies that reach the limit for counted misses
        self.dry_by = {}                            # consecutive counted misses by weapon

    # ---- whether there is one

    def fight_step(self, view, pad, now, second, r):
        """One push of the fight; True while it has the unit, and the walk waits."""
        if not self.fight_on or self.vital is None or r.get("unit center") is None or not self.playing():
            return False
        foes, why = [], self.fight_waits(second)
        if why is None:
            foes = [o for o in self.enemies() if o["distance"] <= LEVEL_FIGHT_RANGE and self.in_sight(o)]
            self.shielded.update(o["index"] for o in foes if o["shield"] >= LEVEL_FIGHT_SHIELD)
            why = self.goes_past(foes, second, r)
        if why is not None:
            self.end_fight(why, second, r)
            return False
        unarmed = self.unarmed()
        if unarmed:
            foes = [o for o in foes if o["distance"] <= CHARGE]
        if self.fight is None and not self.begin_fight(foes, second, r):
            return False
        foes = self.clear_of_allies(self.judge_fire(foes, second), second, r)
        why = self.fight_over(foes, second, r)
        if why is not None:
            self.end_fight(why, second, r)
            return False
        enemy = self.pick_enemy(foes)
        if not unarmed and self.hand_empty() and self.may_change(second):
            self.fight["note"]["swaps"] += 1
            self.change_weapon(view, pad, now, second, r,
                               "the level: the fight, the other weapon (the one in hand is empty)", quick=True)
            return True
        return self.fight_push(view, pad, now, second, r, self.shot_at(enemy, foes, unarmed, r), foes)

    def fight_waits(self, second):
        """Why there is no fight now, whatever stands near: the units are not read, or the unit goes back."""
        old = second - self.vital["second"] > FIGHT_STALE
        if self.retreat is not None and (old or self.retreat["stand"] is None):
            return "the retreat"
        return "the units are not read" if old else None

    def goes_past(self, foes, second, r):
        """Return why the unit runs past enemies, or None. A nearby enemy can stop a run after RUN_STUCK pushes
        with little movement. A door wait or a rest near the deck found by read_carrier() also allows a fight on a run.
        While hurrying, the unit still runs past distant enemies."""
        near = bool(foes) and foes[0]["distance"] <= RUN_NEAR
        if self.hurrying(second) and not near:
            return "the way on is gone for"
        k = self.current_way
        # (at a rest beside an object its crew is fought)
        if self.running() and not k.get("door wait") and (k.get("stuck", 0) < RUN_STUCK or not near) and not (
                k.get("resting") is not None and self.deck_surfaces_asked(r)):
            return "the way is run"
        return None

    def one_near(self, foes):
        """Return True if an enemy is close enough to start or continue a fight.
        An enemy that resisted repeated bursts gets the shorter range even on a hunt, except on deck."""
        for enemy in foes:
            index = enemy["index"]
            pursue = self.hunt is not None or index in self.shielded
            extended = self.deck is not None or (pursue and index not in self.vain)
            if enemy["distance"] <= (FIGHT_FAR if extended else LEVEL_FIGHT_NEAR):
                return True
        return False

    def hit_lately(self, second):
        return self.hit_at is not None and second - self.hit_at <= FIGHT_HIT

    def begin_fight(self, foes, second, r):
        """Begin a fight when one of FOES is near, or when there are any and the unit was hit lately.
        Return True if it began. The pause after the last fight is waived on board or for a new hit with an enemy near."""
        near, hit, rest, v = self.one_near(foes), self.hit_lately(second), self.fight_rest, self.vital
        if not near and not (hit and foes):
            return False
        if rest is not None and second < rest["until"] and self.deck is None and not (
                near and self.hit_at is not None and self.hit_at > rest["from"]):
            return False
        note = {"run second": round(second, 1), "place": v["place"], "before": [v["body"], v["shield"]],
                "enemies": len(foes), "nearest": round(foes[0]["distance"], 2), "bursts": 0, "looks": 0, "blows": 0,
                "swaps": 0, "charges": 0, "rounds": None if self.arms is None else sum(rounds_of(x) for x in self.arms["held"]),
                "gone": 0, "taken": 0.0, "let be": 0, "ended": None, "to": None, "after": None,
                "answering": None if self.target is None else list(self.target)}
        if len(self.fights) < FIGHTS_KEPT:
            self.fights.append(note)
        # The fight keeps these records across pushes.
        #   from, note                  when the fight began and its note in the report
        #   target                      the current enemy's index, or None between targets
        #   dry                         consecutive counted misses
        #   tilts                       tilts since choosing this target or reaching the grenade or burst decision
        #   charges                     approaches since choosing this target
        #   effective at                when any attack in this fight last counted as effective
        #   fired                       {index, total, weapon, second, ...} for the attack awaiting judgment
        #   missed                      whether a blow has missed during this fight, even against an earlier target
        #   expected pitch error        weapon index and remaining pitch error in degrees if firing causes no recoil
        #   struck                      index and strength of the enemy last struck at
        #   finish                      since when one that is down is finished off
        # and of the steady aim (aim.py): aim, the push that is out (including push_seconds and remaining_turn); slow, what the
        # game's aim help leaves of the turns; seen at and speed, the enemy's last (index, second, place) and how fast it goes;
        # quick, tap and held from describe trigger pulls. "aim logged" is the time of the last aim row.
        self.fight = {"from": second, "target": None, "dry": 0, "fired": None, "tilts": 0, "charges": 0, "note": note}
        self._row(second, "a fight begins: %d enem%s within %g, the nearest %.2f away%s" % (
            len(foes), "y" if len(foes) == 1 else "ies", LEVEL_FIGHT_RANGE, foes[0]["distance"],
            "; the unit was hit %.0f s ago" % (second - self.hit_at) if hit else ""), r)
        return True

    def end_fight(self, why, second, r):
        """End the fight, if any. Allow a longer walk before the next fight if no attack did damage or removed a target."""
        f, self.fight = self.fight, None
        if f is None:
            return
        note, v = f["note"], self.vital or {}
        note["to"], note["ended"], note["after"] = round(second, 1), why, [v.get("body"), v.get("shield")]
        self.fight_rest = {"from": second, "until": second + (FIGHT_REST if note["gone"] or note["taken"] else FIGHT_LET)}
        self.goal_best, self.goal_best_at = None, second
        self._row(second, "the fight ends: %s (%d bursts, %d blows, %d look pushes, %d enemies gone, %.2f taken)" % (
            why, note["bursts"], note["blows"], note["looks"], note["gone"], note["taken"]), r)

    def fight_over(self, foes, second, r):
        """Why the fight is over, or None."""
        f, v = self.fight, self.vital
        if not foes:
            return "no enemy left to fight within %g" % LEVEL_FIGHT_RANGE
        if not self.one_near(foes) and not self.hit_lately(second) and second - f.get("effective at", -1e9) > FIGHT_RECENT:
            return "no enemy within %g and no hit for %g s" % (LEVEL_FIGHT_NEAR, FIGHT_HIT)
        # With no walk waiting, recent damage can extend the fight past its usual limit.
        if second - f["from"] >= FIGHT_MOST and (
                self.target is not None or second - f.get("effective at", f["from"]) >= FIGHT_MOST / 2.0):
            return "its %g s" % FIGHT_MOST
        if self.back_from_fight(foes, second, r["unit center"]):
            return "the shield is %.2f and no enemy within %g: the retreat's turn" % (v["shield"], LEVEL_FIGHT_CLOSE)
        return None

    def back_from_fight(self, foes, second, u):
        """Whether the shield is low and the unit can go back: nobody is close, and it has somewhere to go."""
        v = self.vital
        # A NaN shield allows a retreat here, as in retreat_wanted. In going_back only a known low shield delays a pickup.
        if not self.retreat_on or self.deck is not None or v["shield"] >= LEVEL_SHIELD_LOW or \
                v["max shield"] <= 0.0 or foes[0]["distance"] <= self.close_most(u) or self.finishing(foes, second):
            return False
        if self.target is None:
            may = self.stand_for is not None or self.without_target_since is not None
        else:
            may = self.state == "walk"
        return may and self.retreat is None and (self.retreat_quiet is None or second >= self.retreat_quiet) and \
            (self.no_back is None or second - self.no_back >= RETREAT_NONE) and \
            self.back_path(u, len(self.track) - 1, self.cover_near(u)) is not None

    def going_back(self, second):
        """Whether the unit's shield is so low that a retreat takes precedence over fetching a weapon, with rounds left."""
        v = self.vital
        return self.retreat_on and v is not None and v["max shield"] > 0.0 and v["shield"] < LEVEL_SHIELD_LOW and \
            (self.retreat_quiet is None or second >= self.retreat_quiet) and any(rounds_of(x) > 0 for x in self.held_arms())

    def close_most(self, u):
        """How near an enemy keeps the unit in a fight with its shield low."""
        return LEVEL_FIGHT_CLOSE if self.cover_near(u) is None else COVER_CLOSE

    # ---- which enemy, and what the last burst did to it

    def judge_fire(self, foes, second):
        """Judge the pending attack when a fresh enough reading arrives and return the remaining FOES.
        The reading must be from the attack's "second" or later. A burst whose target is gone is judged sooner, by any
        reading after its "from".
        The attack counts as effective if the target disappears or loses at least DAMAGE_LEAST in
        body and shield combined. A miss counts toward FIGHT_DRY unless the attack sets "sure"
        to False. A missed blow counts. At the limit, leave the target alone for a while and
        remove it from the returned list."""
        f, v, fired = self.fight, self.vital, self.fight["fired"]
        if fired is None:
            return foes
        o = next((o for o in self.others if o["index"] == fired["index"]), None)
        if v["second"] < round(fired["second"], 1) and (o is not None or v["second"] <= fired.get("from", v["second"])):
            return foes
        f["fired"], note, weapon = None, f["note"], fired["weapon"]
        fell = fired["total"] - (o["body"] + o["shield"] if o is not None else 0.0)
        if fired.get("rounds") is not None:
            left = next((rounds_of(x) for x in self.held_arms() if x["index"] == weapon), fired["rounds"])
            group = weapon, fired["near"]
            bursts, rounds, took = self.damage_by_range.get(group, (0, 0, 0.0))
            self.damage_by_range[group] = bursts + 1, rounds + max(0, fired["rounds"] - left), took + max(0.0, fell)
        if o is None or fell >= DAMAGE_LEAST:
            note["taken"] = round(note["taken"] + max(0.0, fell), 2)
            f["dry"], f["effective at"], self.dry_by[weapon] = 0, second, 0
            if o is None:
                note["gone"] += 1
                f["target"] = None
        elif fired.get("sure", True):
            f["dry"] += 1
            self.dry_by[weapon] = self.dry_by.get(weapon, 0) + 1
            if f["dry"] >= FIGHT_DRY:
                self.let_go_of(o["index"], second)
                self.vain.add(o["index"])
                f["dry"] = 0
                return [q for q in foes if q["index"] != o["index"]]
        return foes

    def let_go_of(self, index, second):
        """The enemy INDEX is left alone for a while."""
        self.let_be[index] = second + FIGHT_LET
        self.fight["note"]["let be"] += 1
        self.fight["target"] = None

    def clear_of_allies(self, foes, second, r):
        """Return the enemies with no ally in the line of fire and briefly mark the others to skip.
        Hitting an ally repeatedly breaks the alliance."""
        note, clear = self.fight["note"], []
        for o in foes:
            if self.ally_between(r["point"], o):
                self.let_be[o["index"]] = second + FIGHT_ALLY
                note["ally in the line"] = note.get("ally in the line", 0) + 1
            else:
                clear.append(o)
        return clear

    def pick_enemy(self, foes):
        """Choose a target, keeping the current one unless another is much closer.
        If no enemy is within melee range, give priority to a nearby enemy previously seen
        with a shield whose shield is now down."""
        f = self.fight
        o = next((o for o in foes if o["index"] == f["target"]), None)
        if o is None or o["distance"] > max(SWITCH_FACTOR * foes[0]["distance"], SWITCH_NEAR):
            o = foes[0]
        down = self.shield_down(foes)
        if down and o not in down and foes[0]["distance"] > MELEE:
            o = down[0]
        if o["index"] != f["target"]:
            f["target"], f["dry"], f["tilts"], f["charges"] = o["index"], 0, 0, 0
        return o

    def shield_down(self, foes):
        """The enemies near whose shield is down, the one with the least body first; one never seen with a shield is as any
        other."""
        return sorted((o for o in foes if o["distance"] <= FINISH_NEAR and o["index"] in self.shielded and
                       o["shield"] <= FINISH_SHIELD), key=lambda o: (o["body"], o["distance"]))

    def finishing(self, foes, second):
        """Return True to delay retreat and try to finish a nearby enemy whose shield is down.
        The enemy could regain its full shield during the retreat. Allow up to FINISH_MOST seconds
        from the first such chance in this fight while the unit has at least FINISH_BODY left."""
        f, v = self.fight, self.vital
        if f is None or v is None or v["body"] < FINISH_BODY or not self.shield_down(foes):
            return False
        if f.get("finish") is None:
            f["finish"] = second
            self.finishes += 1
            f["note"]["finishes"] = f["note"].get("finishes", 0) + 1
        return second - f["finish"] <= FINISH_MOST

    def hand_empty(self):
        """Whether the weapon in hand is empty or needs reloading while another weapon is loaded.
        On board, a weapon the player takes for one whose shots burst does not count as a loaded alternative."""
        hand = self.in_hand()
        return hand is not None and (self.empty(hand) or hand["loaded"] <= 0 < hand["spare"] and any(
            x["loaded"] > 0 and not (self.deck is not None and self.bursting(x)) for x in self.arms["held"]))

    # ---- the push

    def shot_at(self, o, foes, unarmed, r):
        """Return how things stand between the unit and the enemy O, in the fields below.
        Each call sets the fight's "quick". A matching prediction for a held trigger lets it update the recoil
        estimate. It checks a previous blow for a miss if the target is still among the foes.
          away, want, level     how far it is, flat, and how many degrees left of the view and above it
          tilt                  the last with half of what a held trigger lifts the view by taken off
          aim, high             the degrees to the side, and up or down, by which the view is on it
          hand, unarmed         the weapon in hand, and whether all are empty
          may_have_rounds       whether that one is not known to be empty
          pulls                 whether that is fired pull by pull
          keep                  whether the unit is to back away from it
          reach                 whether it is to be struck"""
        f, p, (pitch, yaw) = self.fight, r["point"], angles(r["direction"])
        hand, shield = self.in_hand(), o["index"] in self.shielded
        pulls, may_have_rounds = self.pulls(hand), hand is None or not self.empty(hand)
        away = max(flat(p, o["at"]), FIGHT_MIN_DISTANCE)
        level = tilt = math.degrees(math.atan2(o["at"][2] - p[2], away)) - pitch
        expected_weapon, expected_pitch_error = f.pop("expected pitch error", None) or (None, None)
        weapon = None if hand is None else hand["index"]
        if not pulls:
            climb = self.climbs.get(weapon, 0.0)
            if expected_pitch_error is not None and expected_weapon == weapon:
                observed = max(0.0, min(CLIMB_MOST, expected_pitch_error - level))
                climb = self.climbs[weapon] = climb + 0.5 * (observed - climb)
            tilt -= climb / 2.0
        f["quick"] = pulls and self.triggers.get(hand.get("kind")) in TRIGGER_QUICK
        keep = shield and o["distance"] <= KEEP_OFF and not unarmed and may_have_rounds and self.deck is None and \
            self.footing(r["unit center"], bearing(o["at"], r["unit center"]), FOOTING_BACK)
        # Blows can pass over a small enemy below the view. After a miss, prefer firing if possible.
        struck, strength = f.pop("struck", None) or (None, None)
        if struck is not None and any(b["index"] == struck and b["body"] + b["shield"] >= strength - BLOW_MISS_MAX_LOSS
                                      for b in foes):
            f["missed"] = True
        f["note"]["backed"] = f["note"].get("backed", 0) + (1 if keep else 0)
        return types.SimpleNamespace(
            enemy=o, away=away, want=angle_change(yaw, bearing(p, o["at"])), level=level, tilt=tilt,
            aim=max(LEVEL_FIGHT_AIM, math.degrees(math.atan2(FIGHT_WIDE if shield else FIGHT_THIN, away))),
            high=max(FIGHT_PITCH, math.degrees(math.atan2(FIGHT_LOW, away))),
            hand=hand, may_have_rounds=may_have_rounds, unarmed=unarmed, pulls=pulls, keep=keep,
            reach=o["distance"] <= MELEE and not keep and (unarmed or not may_have_rounds or not f.get("missed")))

    def fight_push(self, view, pad, now, second, r, s, foes):
        """The next push at the enemy of the shot S: the view brought to it, or a blow, a charge, a grenade, a burst."""
        rule = self.look_rule(second)
        aimed = rule is not None and s.may_have_rounds and not s.unarmed
        throws = self.may_throw(s.enemy, foes, self.fight["note"], second, aimed)
        on_side = abs(s.want) <= s.aim
        on = on_side and abs(s.tilt) <= s.high
        if rule is not None and self.vital_at is not None and not (
                on_side and (s.reach or s.unarmed) or on and throws):
            return self.track_step(view, pad, now, second, r, s)
        push = (view, pad, now, second, r, s)
        if not on_side:
            return self.turn_at(*push)
        if s.reach:
            return self.give_blow(*push)
        if s.unarmed:
            return self.charge(*push)
        if abs(s.tilt) > s.high and self.fight["tilts"] < FIGHT_TILTS:
            return self.tilt_at(*push)
        self.fight["tilts"] = 0
        return self.throw(*push) if throws else self.burst(*push)

    @staticmethod
    def back_away(degrees):
        """The move stick away from the enemy, DEGREES left of the view."""
        return ("stick", ["left"] + toward(degrees + 180.0))

    def note_burst(self, s, second, angle, sure=False):
        """Return False if the unit cannot fire while turning by ANGLE.
        Otherwise count the burst and record it for judgment if no attack is pending.
        With SURE, a miss counts against this target."""
        f, o, hand = self.fight, s.enemy, s.hand
        snap = PULL_SNAP if s.pulls and s.away > PULL_NEAR else FIGHT_SNAP
        if s.unarmed or not s.may_have_rounds or s.reach or abs(angle) > snap:
            return False
        f["note"]["bursts"] += 1
        if f["fired"] is None:
            f["fired"] = make_attack(o, second + FIGHT_JUDGED, weapon=None if hand is None else hand["index"],
                                     rounds=None if hand is None else rounds_of(hand), near=range_word(s.away), sure=sure)
            f["fired"]["from"] = second
        return True

    def give_push(self, view, pad, now, second, r, s, kind, steps, held, words, notes=1, **extra):
        """A push of the fight. HELD: the trigger is held on after it; one that goes down only at the push's end is in its
        own STEPS."""
        if held:
            # (where the view is after this push, if the fire does not lift it)
            reads = extra.get("reads") or FIGHT_NUDGE
            part = min(abs(s.tilt), max(self.pitch_rate, PUSH_RATE_MIN) * reads) if kind in ("tilt", "fire") else 0.0
            weapon = None if s.hand is None else s.hand["index"]
            self.fight["expected pitch error"] = (weapon, s.level - math.copysign(part, s.tilt))
        if held or self.trigger_may_be_on or any(words[:1] == ["right-trigger"] for _, words, *_ in steps):
            extra["fired"] = True
        if held and any(action == "down" for action, *_ in steps):
            self.trigger_may_be_on = True
        self._push(view, pad, now, second, r, kind, steps, "the level: the fight, %s%s" % (
            words, ", backing away" if s.keep else ""), notes=notes, hold=held, go=s.keep, quick=True, **extra)
        return True

    def look_steps(self, s, second, stick, angle, reads, sideways):
        """A push of the look stick that turns the view by ANGLE and fires if it may: (steps, whether the trigger stays held,
        the note's words). A turn does not fire while the height is still off. A unit that backs away has its move
        stick turned as the view turns."""
        height_off = sideways and abs(s.tilt) > s.high
        firing = not height_off and self.note_burst(s, second, angle)
        # (no trigger held while the view is brought down: it is the fire that lifts it)
        through = firing and abs(angle) <= (FIGHT_TRACK if sideways or angle >= 0.0 else 0.0)
        steps, half = [("stick", ["right"] + stick)], reads // 2 if s.keep and sideways else 0
        if half:
            steps.append(self.back_away(s.want / 2.0) + ("+%dr" % half,))
        steps.append(("stick", ["right", "0", "0"], "+%dr" % (reads - half)))
        if s.keep:
            steps = [self.back_away(s.want)] + steps + ([self.back_away(0.0)] if sideways else [])
        if firing and s.pulls:
            steps.append(self.pull())
        elif firing and not through:
            steps.append(("down", ["right-trigger", "1"]))
            if self.trigger_may_be_on:
                steps.insert(0, ("up", ["right-trigger"]))
        return steps, firing and not s.pulls, " and a burst" if firing else ""

    @staticmethod
    def pull(*after):
        """The trigger pulled once; AFTER: the time since the step before."""
        return ("press", ["right-trigger", "%dt" % LEVEL_PULL_TICKS]) + after

    def turn_at(self, view, pad, now, second, r, s):
        """A turn at the enemy; a long one with the stick right over."""
        fast, rate = abs(s.want) >= LEVEL_TURN_FAST, max(self.turn_rate, PUSH_RATE_MIN)
        if fast:
            # Use the same initial estimate as DeviceAnswer.judge, but bound the learned rate too before dividing by it.
            rate = max(self.turn_fast or LEVEL_TURN_GAIN * rate, PUSH_RATE_MIN)
        reads = max(1, min(FIGHT_TURN, int(round(fast_reads(s.want, rate) if fast else abs(s.want) / rate))))
        x = (-1 if s.want > 0 else 1) * self.turn_sign * (1.0 if fast else self.turn_deflect)
        self.fight["note"]["looks"] += 1
        self.turns += 1
        steps, held, words = self.look_steps(s, second, ["%.2f" % x, "0"], s.want, reads, True)
        return self.give_push(view, pad, now, second, r, s, "turn", steps, held,
                              "a turn %s %d reads (%.0f degrees to an enemy %.2f away)%s" % (
                                  "left" if s.want > 0 else "right", reads, abs(s.want), s.enemy["distance"], words),
                              reads=reads, want=s.want, fast=fast)

    def tilt_at(self, view, pad, now, second, r, s):
        """The view brought up or down to the enemy."""
        reads, y = self.tilt_settings(view, s.tilt, FIGHT_TILT)
        self.fight["note"]["looks"] += 1
        self.fight["tilts"] += 1
        steps, held, words = self.look_steps(s, second, ["0", "%.2f" % y], s.tilt, reads, False)
        return self.give_push(view, pad, now, second, r, s, "tilt", steps, held,
                              "the view %s %d reads (%.0f degrees to an enemy %.2f away)%s" % (
                                  "up" if s.tilt > 0 else "down", reads, abs(s.level), s.enemy["distance"], words),
                              reads=reads, want=s.tilt)

    def give_blow(self, view, pad, now, second, r, s):
        """A blow at an enemy at arm's length. If the player knows which weapon is in hand and it may have
        rounds, follow with a burst in the same push, for not every blow lands."""
        f, o = self.fight, s.enemy
        f["fired"] = make_attack(o, second + BLOW_JUDGED)
        f["struck"] = (o["index"], f["fired"]["total"])
        f["note"]["blows"] += 1
        self.blows += 1
        steps = [("press", ["b-button", "%dr" % MELEE_HOLD])]
        if s.hand is not None and s.may_have_rounds:
            steps.append(("press", ["right-trigger", "%dt" % (LEVEL_PULL_TICKS if s.pulls else BLOW_BURST)],
                          "+%dr" % (MELEE_HOLD + 1)))
        return self.give_push(view, pad, now, second, r, s, "fire", steps, False,
                              "a blow%s at an enemy %.2f away (body %.2f, shield %.2f)" % (
                                  " and a burst" if len(steps) > 1 else "", o["distance"], o["body"], o["shield"]), notes=2)

    def charge(self, view, pad, now, second, r, s):
        """Walk toward the enemy to strike it when all weapons are empty.
        Return True after a walking push. Return False and leave the enemy alone for a while
        if the unit has used up its approaches.
        The push is marked "off_way" so that LevelAnswer.judge() does not count it as a step toward the volume."""
        f, o, u = self.fight, s.enemy, r["unit center"]
        f["charges"] += 1
        if f["charges"] > LEVEL_ARMS_PUSHES:
            self.let_go_of(o["index"], second)
            return False
        f["note"]["charges"] += 1
        reads = reads_for(o["distance"] - CHARGE_STOP, self.pace(), LEVEL_SEARCH_READS)
        self.walk_by(view, pad, now, second, r, angle_change(angles(r["direction"])[1], bearing(u, o["at"])), reads,
                     "the level: the fight, no rounds: up to an enemy %.2f away (%d reads)" % (o["distance"], reads),
                     off_way=True)
        return True

    def throw(self, view, pad, now, second, r, s):
        """Throw a grenade at the target and record its strength for a later damage check.
        A miss does not count toward the limit for leaving this enemy alone.
        Return True after sending the gamepad action."""
        f, o = self.fight, s.enemy
        self.threw_at, f["note"]["throws"] = second, f["note"].get("throws", 0) + 1
        f["fired"] = make_attack(o, second + GRENADE_JUDGED, sure=False)
        steps = ([self.back_away(s.want)] if s.keep else []) + [("press", ["left-trigger", "%dt" % GRENADE_HOLD])]
        return self.give_push(view, pad, now, second, r, s, "fire", steps, False,
                              "a grenade at an enemy %.2f away (body %.2f, shield %.2f)" % (
                                  o["distance"], o["body"], o["shield"]), notes=2)

    @staticmethod
    def nudge(angle, rate, deflect):
        """The look stick's part for a read that turns by ANGLE: the turn grows with the square of its way past the dead
        zone."""
        if abs(angle) <= FIGHT_FINE:
            return 0.0
        return STICK_DEAD + max(0.0, abs(deflect) - STICK_DEAD) * math.sqrt(min(1.0, abs(angle) / max(rate, PUSH_RATE_MIN)))

    def burst(self, view, pad, now, second, r, s):
        """The view is on the enemy: the trigger held, or pulled, and the view brought the last degrees meanwhile."""
        self.note_burst(s, second, 0.0, sure=True)
        o = s.enemy
        yaw_reads = abs(s.want) / max(self.turn_rate, PUSH_RATE_MIN)
        pitch_reads = abs(s.tilt) / max(self.pitch_rate, PUSH_RATE_MIN)
        n = max(1, min(FIGHT_NUDGE, math.ceil(max(yaw_reads, pitch_reads))))
        x = self.nudge(s.want / n, self.turn_rate, self.turn_deflect) * (-1 if s.want > 0 else 1) * self.turn_sign
        y = self.nudge(s.tilt / n, self.pitch_rate, self.pitch_deflect) * (1 if s.tilt > 0 else -1) * (
            -1 if view.inverted else 1) * self.pitch_sign
        steps = [self.back_away(s.want)] if s.keep else []
        if x or y:
            steps += [("stick", ["right", "%.2f" % x, "%.2f" % y]), ("stick", ["right", "0", "0"], "+%dr" % n)]
        if s.pulls:
            steps += [self.pull(), self.pull("+%dt" % LEVEL_PULL_EVERY)]    # (a push and its judging last two pulls)
        steps.append(("stick", ["right", "0", "0"], "+%dt" % (LEVEL_PULL_EVERY if s.pulls else FIGHT_HOLD)))
        return self.give_push(view, pad, now, second, r, s, "fire", steps, not s.pulls,
                              "a burst%s at an enemy %.2f away (body %.2f, shield %.2f; %.1f and %.1f degrees off)" % (
                                  " (a pull)" if s.pulls else "", o["distance"], o["body"], o["shield"], s.want, s.level))
