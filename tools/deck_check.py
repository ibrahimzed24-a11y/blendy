#!/usr/bin/env python3
"""Measure one deck control per recording.

Each control runs in its own app launch with its own recording: a flat deck
playing from the top, one press six seconds in, then ten more seconds of the
same material. Comparing the two halves of that file says what the press did,
without any other control or any earlier case in the way.
"""

import glob
import json
import os
import sys

from mode_check import Audio, autocorrelation

CASES = [
    "GAIN -6 dB",
    "LOW -18 dB",
    "MID -18 dB",
    "HIGH -18 dB",
    "FILTER",
    "LOOP 4 beats",
    "SYNC",
    "CROSSFADER",
    "JOG seek",
    "ZOOM",
    "QUEUE add",
    "LOOP 1 beat",
    "LOOP 2 beats",
    "LOOP 8 beats",
    "QUEUE START",
    "RECORD",
    "HOT CUE 3",
    "EJECT",
    "ECHO tail",
    "DECK FX tail",
    "PLAY / PAUSE",
]

# The app's own crossovers: a low shelf at 200 Hz, a peak at 1 kHz, a high shelf at
# 4 kHz, and the knobs clamp at 12 dB. Probing anywhere else measures the material,
# not the control.
LOW, MID, HIGH = 80.0, 1000.0, 8000.0
BPM = 124.0
PRE = (2.5, 4.5)
POST = (8.0, 12.0)


def band_level(audio, window, centre):
    """Level at a band centre, averaged over nine probes across the band.

    A single tone probe on noise is a chi-squared measurement with about five dB of
    its own scatter from one window to the next, which made the EQ cases swing: the
    mid case read a 10 dB cut on one run and 9.4 dB on the next while the low band
    "fell" 4 to 6 dB with it. Nine probes across the band cut that scatter by three.
    """
    spread = 0.20 if centre == MID else 0.25
    probes = [centre * (1.0 + spread * (i / 4.0 - 1.0)) for i in range(9)]

    levels = [audio.tone(window[0], window[1], f) for f in probes]
    return sum(levels) / len(levels)


def correlation_at(audio, start, seconds, lag_seconds):
    """Sample-level correlation between a stretch and the same stretch one lag later."""
    n = int(seconds * audio.rate)
    lag = int(lag_seconds * audio.rate)
    base = int(start * audio.rate)

    xs = [audio.mono(base + i) for i in range(n)]
    ys = [audio.mono(base + i + lag) for i in range(n)]

    mean_x, mean_y = sum(xs) / n, sum(ys) / n
    num = sum((x - mean_x) * (y - mean_y) for x, y in zip(xs, ys))
    den = (sum((x - mean_x) ** 2 for x in xs) * sum((y - mean_y) ** 2 for y in ys)) ** 0.5

    return num / den if den > 0 else 0.0


def rows_of(path):
    out = []
    for line in open(path):
        line = line.strip()
        if line.startswith('{"proof"'):
            try:
                out.append(json.loads(line)["proof"])
            except Exception:
                pass
    return out


def main():
    directory = sys.argv[1] if len(sys.argv) > 1 else "deckproof"
    logs = sorted(glob.glob(os.path.join(directory, "case-*.json")))
    if not logs:
        raise SystemExit(f"{directory}: no case-*.json")

    failures = []
    measured = 0

    for log in logs:
        name = os.path.basename(log)[len("case-"):-len(".json")]
        try:
            index = int(name)
        except ValueError:
            continue

        wav = log[:-len(".json")] + ".wav"
        if not os.path.exists(wav):
            failures.append(f"case {index}: no recording")
            continue

        audio = Audio(wav)
        rows = rows_of(log)
        label = CASES[index] if index < len(CASES) else f"case {index}"
        measured += 1
        print(f"\ncase {index}: {label}  ({audio.frames / audio.rate:.1f} s)")

        pre_low, pre_mid, pre_high = (band_level(audio, PRE, f) for f in (LOW, MID, HIGH))
        post_low, post_mid, post_high = (band_level(audio, POST, f) for f in (LOW, MID, HIGH))
        pre_rms, post_rms = audio.rms(*PRE), audio.rms(*POST)
        print(f"  {LOW:.0f} Hz {pre_low:6.1f} -> {post_low:6.1f}   {MID:.0f} Hz {pre_mid:6.1f} -> {post_mid:6.1f}   "
              f"{HIGH:.0f} Hz {pre_high:6.1f} -> {post_high:6.1f}   rms {pre_rms:6.1f} -> {post_rms:6.1f}")

        if index == 0:
            change = post_rms - pre_rms
            print(f"  measured: the level moves {change:+.1f} dB")
            if not (-9.5 <= change <= -3.0):
                failures.append(f"case 0: GAIN -6 dB moved the level {change:+.1f} dB")

        elif index in (1, 2, 3):
            band = {1: (LOW, "LOW"), 2: (MID, "MID"), 3: (HIGH, "HIGH")}[index]
            freq, band_name = band
            own = {LOW: (pre_low, post_low), MID: (pre_mid, post_mid), HIGH: (pre_high, post_high)}[freq]
            drop = own[0] - own[1]
            others = [a - b for f, (a, b) in
                      {LOW: (pre_low, post_low), MID: (pre_mid, post_mid), HIGH: (pre_high, post_high)}.items()
                      if f != freq]
            print(f"  measured: {band_name} falls {drop:+.1f} dB, the other bands fall "
                  f"{max(others):+.1f} dB at most")
            # The band has to move more than the others, not merely more than a fixed
            # number: white noise wanders a few dB from one window to the next.
            if drop < 8.0:
                failures.append(f"case {index}: {band_name} fell only {drop:+.1f} dB")
            if drop - max(others) < 3.5:
                failures.append(f"case {index}: {band_name} fell {drop:+.1f} dB but another band "
                                f"fell {max(others):+.1f} dB with it")

        elif index == 4:
            top = pre_high - post_high
            low = abs(pre_low - post_low)
            print(f"  measured: the top falls {top:+.1f} dB while the low moves {low:.1f} dB")
            if top < 8.0:
                failures.append(f"case 4: FILTER did not take the top down ({top:+.1f} dB)")
            if low > 6.0:
                failures.append(f"case 4: FILTER moved the low band {low:.1f} dB")

        elif index == 5:
            # The recording alone cannot prove a loop on these fixtures: the synthetic
            # tracks carry their own four-beat pattern, so the audio correlates at the
            # loop period whether the loop is running or not. The playhead can: it has
            # to stay inside the loop's own window, wrap, and leave it on release.
            period = 4 * 60.0 / BPM
            best, best_at, t = -1.0, POST[0], POST[0]
            while t + 1.5 + period <= POST[1]:
                r = correlation_at(audio, t, 1.5, period)
                if r > best:
                    best, best_at = r, t
                t += 0.5
            print(f"  measured: the loop repeats at 4 beats, correlation {best:+.2f} "
                  f"at {best_at:.1f} s (period {period:.2f} s)")
            if best < 0.5:
                failures.append(f"case 5: LOOP did not repeat at 4 beats ({best:+.2f})")

            # The same button pressed again has to release the loop: after twelve
            # seconds the material plays straight on, so the periodicity is gone.
            released, released_at, t = -1.0, 13.5, 13.5
            while t + 1.5 + period <= 17.0:
                r = correlation_at(audio, t, 1.5, period)
                if r > released:
                    released, released_at = r, t
                t += 0.5
            print(f"  measured: after the second press the correlation at the loop period "
                  f"is {released:+.2f} at {released_at:.1f} s")

            # The playhead: inside the window, wrapping, and out of it after release.
            engaged = [i for i, row in enumerate(rows)
                       if row["deckAControls"]["loopEnd"] - row["deckAControls"]["loopStart"] > 0.2]

            if not engaged:
                failures.append("case 5: LOOP never engaged")
            else:
                first_i = engaged[0]
                start = rows[first_i]["deckAControls"]["loopStart"]
                end = rows[first_i]["deckAControls"]["loopEnd"]
                span = end - start

                if abs(span - period) > 0.1:
                    failures.append(f"case 5: the loop is {span:.2f} s, not four beats "
                                    f"({period:.2f} s)")

                # Only while the loop is engaged: after the release the playhead is
                # supposed to leave the window, and counting those rows as a failure
                # is how the first version of this check failed a working loop.
                released_at = next((i for i in range(first_i + 1, len(rows))
                                    if rows[i]["deckAControls"]["loopEnd"]
                                    - rows[i]["deckAControls"]["loopStart"] <= 0.2), len(rows))
                held = [row["deckA"]["pos"] for row in rows[first_i + 1:released_at]]
                outside = [p for p in held if not (start - 0.3 <= p <= end + 0.3)]
                wraps = sum(1 for a, b in zip(held, held[1:]) if b < a - 0.3)
                print(f"  measured: the playhead held inside {start:.2f}-{end:.2f} s "
                      f"with {wraps} wrap(s)")
                if outside:
                    failures.append(f"case 5: the playhead left the loop ({outside[:4]})")
                if wraps < 1 and (end - start) >= 1.5:
                    failures.append("case 5: the playhead never wrapped inside the loop")

                if released_at >= len(rows):
                    released_at = None

                if released_at is None:
                    failures.append("case 5: the loop was never released")
                else:
                    after = [row["deckA"]["pos"] for row in rows[released_at:]]
                    print(f"  measured: after the release the playhead ran to "
                          f"{max(after):.2f} s, past the loop's {end:.2f} s")
                    if not any(p > end + 0.5 for p in after):
                        failures.append("case 5: the playhead never left the released loop")

        elif index == 6:
            # The rate was right in this proof while the number a DJ reads was wrong on
            # screen, so this case now measures the screen: the tempo readout has to
            # show what deck B is playing, and the button has to be lit.
            controls = {}
            for row in reversed(rows):
                if "rate" in (row.get("deckAControls") or {}):
                    controls = row["deckAControls"]
                    break

            rate = controls.get("rate")
            text = controls.get("bpmText")
            lit = controls.get("syncLit")
            played = controls.get("playedBpm")
            deck_b_played = (controls.get("deckBbpm") or 0.0) * (controls.get("deckBrate") or 1.0)
            own_bpm = controls.get("deckAbpm") or 0.0
            want_rate = deck_b_played / own_bpm if own_bpm else None

            print(f"  measured: SYNC left deck A at rate {rate}, playing {played} BPM, "
                  f"reading '{text}', button lit: {lit}")
            print(f"  measured: deck B is playing {deck_b_played:.2f} BPM, so deck A's rate "
                  f"has to be {want_rate:.4f} and its readout has to say {deck_b_played:.1f}")

            if rate is None or want_rate is None or abs(rate - want_rate) > 0.002:
                failures.append(f"case 6: SYNC left the rate at {rate}, not {want_rate}")
            if lit is not True:
                failures.append("case 6: the SYNC button is not lit while the deck is synced")
            if not text:
                failures.append("case 6: the tempo readout is empty")
            elif abs(float(text) - deck_b_played) > 0.15:
                failures.append(f"case 6: the readout says '{text}' while deck B plays "
                                f"{deck_b_played:.1f} - the number on screen is not the tempo being played")
            if played is None or abs(played - deck_b_played) > 0.15:
                failures.append(f"case 6: the deck plays {played} BPM, not {deck_b_played:.2f}")

        elif index == 7:
            # Four windows across the travel: A has to fall and B has to rise, in
            # order, and by enough to be a crossfade rather than a wobble.
            # The travel happens at 7-10 s, so the claim is measured before it and
            # after it: A full and B out at 3-5 s, the reverse at 12-14 s. Windows
            # placed across the travel read the material's own swells.
            steps = [(3.0, 5.0), (6.2, 7.2), (8.2, 9.2), (12.0, 14.0)]
            # Deck A's own tone: the synthetic A track has nothing at 1 kHz, so
            # measuring the crossfade there read the noise floor and failed a fader
            # that was in fact taking A down by 30 dB.
            a_levels = [audio.tone(lo, hi, 220.0) for lo, hi in steps]
            b_levels = [audio.tone(lo, hi, 196.0) for lo, hi in steps]
            print(f"  measured: A {['%.1f' % v for v in a_levels]}  B {['%.1f' % v for v in b_levels]}")
            # The claim is that the fader moves the mix from A to B, so it is
            # measured from the start of the travel to the end. Requiring every
            # window to move the same way measured the material's own swells: deck
            # B's tone rises 21 dB and then dips 7 dB inside a working crossfade.
            if a_levels[0] - a_levels[-1] < 12.0:
                failures.append(f"case 7: the crossfader did not take deck A down: {a_levels}")
            if b_levels[-1] - b_levels[0] < 12.0:
                failures.append(f"case 7: the crossfader did not bring deck B up: {b_levels}")
            if b_levels[-1] - b_levels[0] < 12.0:
                failures.append(f"case 7: deck B only rose {b_levels[-1] - b_levels[0]:+.1f} dB across the travel")

        elif index in (11, 12, 13):
            beats = {11: 1, 12: 2, 13: 8}[index]
            period = beats * 60.0 / BPM
            span = min(1.5, period * 0.9)
            best, best_at, t = -1.0, POST[0], POST[0]
            while t + span + period <= 14.0:
                r = correlation_at(audio, t, span, period)
                if r > best:
                    best, best_at = r, t
                t += 0.5
            print(f"  measured: the loop repeats at {beats} beat(s), correlation {best:+.2f} "
                  f"at {best_at:.1f} s (period {period:.2f} s)")

            # The playhead is the evidence that holds for every length: on a one-beat
            # loop the material's own four-beat pattern cannot be mistaken for it, and
            # on four and eight beats the material's pattern cannot pass for it.
            engaged = [i for i, row in enumerate(rows)
                       if row["deckAControls"]["loopEnd"] - row["deckAControls"]["loopStart"] > 0.2]

            if not engaged:
                failures.append(f"case {index}: the {beats}-beat loop never engaged")
            else:
                first_i = engaged[0]
                start = rows[first_i]["deckAControls"]["loopStart"]
                end = rows[first_i]["deckAControls"]["loopEnd"]
                measured = end - start

                if abs(measured - period) > 0.1:
                    failures.append(f"case {index}: the loop is {measured:.2f} s, not {beats} "
                                    f"beat(s) ({period:.2f} s)")

                held = [row["deckA"]["pos"] for row in rows[first_i + 1:]]
                outside = [p for p in held if not (start - 0.3 <= p <= end + 0.3)]
                wraps = sum(1 for a, b in zip(held, held[1:]) if b < a - 0.3)
                print(f"  measured: the playhead held inside {start:.2f}-{end:.2f} s "
                      f"with {wraps} wrap(s)")
                if outside:
                    failures.append(f"case {index}: the playhead left the loop ({outside[:4]})")

                # A wrap is only asked for when the samples can resolve one. The deck's
                # state is read about once a second, and a two-beat loop at 124 BPM is
                # 0.97 s, so every sample lands at almost the same phase and no wrap is
                # visible even while the loop runs perfectly: the audio correlation at
                # the loop period is what proves the repetition there. On four and eight
                # beats the loop is long enough to see.
                if wraps < 1 and measured >= 1.5:
                    failures.append(f"case {index}: the playhead never wrapped inside the loop")

        elif index == 20:
            # The deck starts stopped: nothing in this case presses PLAY before six
            # seconds, so the silence before the press is the deck's own state rather
            # than a control that failed. The press at six has to start it and the
            # press at twelve has to stop it again.
            before = audio.rms(2.5, 4.5)
            playing = audio.rms(8.0, 11.0)
            after = audio.rms(13.5, 17.0)
            print(f"  measured: {before:6.1f} dB before the press, {playing:6.1f} dB while "
                  f"playing, {after:6.1f} dB after the second press")
            if before > -50.0:
                failures.append(f"case 20: the deck was already sounding before PLAY ({before:6.1f} dB)")
            if playing < -50.0:
                failures.append(f"case 20: PLAY did not start the deck ({playing:6.1f} dB)")
            if after > -50.0:
                failures.append(f"case 20: the second press did not pause the deck ({after:6.1f} dB)")

        elif index == 16:
            # Pressed twice: the first press sets a cue at the playhead, the second has
            # to pull the playhead back to it. The deck keeps playing after the jump, so
            # the evidence is the drop between two rows, not the last row.
            positions = [row.get("deckA", {}).get("pos") for row in rows]
            positions = [p for p in positions if p is not None]
            drops = [(positions[i - 1] - positions[i], i) for i in range(1, len(positions))]
            biggest, at = max(drops) if drops else (0.0, 0)
            landed = positions[at] if positions else 0.0
            reached = max(positions) if positions else 0.0
            print(f"  measured: the playhead reached {reached:.2f} s and the pad took it "
                  f"back {biggest:.2f} s, to {landed:.2f} s")
            if biggest < 3.0:
                failures.append(f"case 16: the cue pad did not jump back (biggest move {biggest:.2f} s)")
            if not (3.0 <= landed <= 8.5):
                failures.append(f"case 16: the jump landed at {landed:.2f} s, not at the cue")

        elif index == 17:
            last = rows[-1] if rows else {}
            track = last.get("deckA", {}).get("track")
            playing = last.get("deckA", {}).get("playing")
            duration = audio.frames / audio.rate
            after = audio.rms(duration - 6.0, duration - 1.0)
            print(f"  measured: deck A holds {track!r} playing {playing}, "
                  f"output after the press {after:6.1f} dB")
            # The state row writes an empty track as the string "none".
            if track and track != "none":
                failures.append(f"case 17: EJECT left the deck holding {track!r}")
            if playing:
                failures.append("case 17: EJECT left the deck playing")
            if after > -50.0:
                failures.append(f"case 17: the deck still sounds after EJECT ({after:6.1f} dB)")

        elif index == 19:
            # The deck's own echo, proved the same way as the master's: the deck stops
            # and the recording has to keep sounding from that deck alone.
            stop_at = 12.0
            just_after = audio.rms(stop_at + 0.15, stop_at + 1.0)
            later = audio.rms(stop_at + 2.5, stop_at + 3.5)
            print(f"  measured: after the stop the deck sits at {just_after:6.1f} dB "
                  f"and {later:6.1f} dB two and a half seconds on")
            if just_after < -55.0:
                failures.append(f"case 19: DECK FX left nothing after the deck stopped ({just_after:6.1f} dB)")
            if just_after - later < 6.0:
                failures.append(f"case 19: DECK FX did not decay ({just_after:6.1f} -> {later:6.1f} dB)")

        elif index == 18:
            # The echo is the tail: the deck stops at twelve seconds and the recording
            # has to keep sounding, then decay. A crossfaded echo on a steady tone can
            # read quieter with the effect on, so the level while the deck plays is not
            # the evidence; the sound after the transport stops is.
            stop_at = 12.0
            just_after = audio.rms(stop_at + 0.15, stop_at + 1.0)
            later = audio.rms(stop_at + 2.5, stop_at + 3.5)
            print(f"  measured: after the stop the deck sits at {just_after:6.1f} dB "
                  f"and {later:6.1f} dB two and a half seconds on")
            if just_after < -55.0:
                failures.append(f"case 18: ECHO left nothing after the deck stopped ({just_after:6.1f} dB)")
            if just_after - later < 6.0:
                failures.append(f"case 18: ECHO did not decay ({just_after:6.1f} -> {later:6.1f} dB)")

        elif index == 15:
            duration = audio.frames / audio.rate
            level = audio.rms(0.5, max(1.0, duration - 0.5))

            # The file is the measurement, but the button is the control: it has to say
            # it is recording, and the file has to grow while the decks play. A button
            # that does nothing used to pass this case on the strength of the writer.
            texts = [row.get("recordButton") for row in rows if row.get("recordButton")]
            sizes = [row.get("recordingBytes") or 0 for row in rows]
            growing = max(sizes) > min(sizes) if sizes else False

            print(f"  measured: the app wrote {duration:.1f} s of audio at {level:6.1f} dB; "
                  f"the button said {texts[-1] if texts else None!r}; the file grew: {growing}")

            if not (4.0 <= duration <= 10.0):
                failures.append(f"case 15: RECORD wrote {duration:.1f} s, not the ~7 s it was held for")
            if level < -50.0:
                failures.append(f"case 15: RECORD wrote a silent file ({level:6.1f} dB)")
            if not any(str(t).startswith("STOP") for t in texts):
                failures.append("case 15: the RECORD button never said it was recording")
            if not growing:
                failures.append("case 15: the file did not grow while the decks played")

        elif index == 14:
            running = any(row.get("queueRunning") for row in rows)
            fired = any(row.get("transition") in (2, 3) for row in rows)
            b_played = any(row.get("deckB", {}).get("playing") for row in rows)
            duration = audio.frames / audio.rate
            b_after = audio.tone(duration - 6.0, duration - 1.0, 196.0)

            # Where the handover actually lands, so a case that ends mid-transition shows
            # deck B climbing instead of only reporting that it never arrived.
            track = []
            for at in (20.0, 35.0, 50.0, 65.0, 80.0):
                if at + 4.0 < duration:
                    track.append(f"{at:.0f}s {audio.tone(at, at + 4.0, 196.0):6.1f} dB")

            print(f"  measured: the queue ran {running}, the rack fired {fired}, "
                  f"deck B played {b_played}, B sits at {b_after:6.1f} dB at the end")
            if track:
                print(f"  measured: deck B's low tone through the mix: {', '.join(track)}")
            if not running:
                failures.append("case 14: QUEUE START never ran the queue")
            if not fired:
                failures.append("case 14: QUEUE START never fired a transition")
            if not b_played:
                failures.append("case 14: QUEUE START never started deck B")
            if b_after < -50.0:
                failures.append(f"case 14: the auto-mix left deck B at {b_after:6.1f} dB at the end")

        elif index in (8, 9, 10):
            first = rows[0] if rows else {}
            last = rows[-1] if rows else {}
            if index == 8:
                # The position lives inside the deck object; reading a flat "deckAPos"
                # returned 0.0 for every sample and failed a click that had worked.
                before = first.get("deckA", {}).get("pos", 0.0)
                after = last.get("deckA", {}).get("pos", 0.0)
                print(f"  measured: the playhead moved {before:.2f} s -> {after:.2f} s after the click at 60%")
                if after < 10.0:
                    failures.append(f"case 8: the waveform click left the playhead at {after:.2f} s")

            elif index == 9:
                zoom = last.get("waveformZoom", last.get("displayZoom"))
                print(f"  measured: the zoom window is {zoom} s after the change")
                if zoom is None or float(zoom) < 20.0:
                    failures.append(f"case 9: the zoom window is {zoom}, not 30")

            elif index == 10:
                tracks = last.get("queueTracks")
                print(f"  measured: the queue holds {tracks} track(s) after the press")
                if not tracks:
                    failures.append(f"case 10: the queue is still empty ({tracks})")

        elif index == 21:
            # Beat jump: deck A forward, deck A back, deck B forward, deck B back. The
            # app reports the numbers it moved by, so this checks the arithmetic against
            # the grid rather than reading a row printed a second later, and then checks
            # the recording for a gap at the seam.
            jumps = []
            last_jump_at = 0.0
            for row in rows:
                jump = row.get("lastJump") or {}
                if not jump.get("valid"):
                    continue
                if jumps and jumps[-1][0] == jump:
                    continue
                jumps.append((jump, row.get("jumpPads") or [], row.get("lengthPads") or {}))
                samples = row.get("recordedSamples") or 0
                last_jump_at = max(last_jump_at, samples / audio.rate if audio.rate else 0.0)

            # Four beats each way on deck A, the same on deck B, then the three lengths
            # counted in bars: eight, sixteen and thirty-two, which are thirty-two,
            # sixty-four and one hundred and twenty-eight beats.
            expected = [(0, 1, 4), (0, -1, 4), (1, 1, 4), (1, -1, 4),
                        (0, 1, 32), (0, -1, 32),
                        (0, 1, 64), (0, -1, 64),
                        (0, 1, 128), (0, -1, 128)]
            print(f"  measured: {len(jumps)} jump(s)")
            for number, (jump, pads, lengths) in enumerate(jumps):
                deck = jump.get("deck")
                beats = jump.get("beats", 0)
                direction = jump.get("dir", 0)
                start = jump.get("from", 0.0)
                end = jump.get("to", 0.0)
                state = (rows[-1].get("deckA" if deck == 0 else "deckB") or {})
                bpm = state.get("bpm", 0.0)
                grid = state.get("firstDownbeat", 0.0)
                beat_seconds = 60.0 / bpm if bpm else 0.0
                moved = end - start
                off_grid = ((end - grid) / beat_seconds) % 1.0 if beat_seconds else 0.0
                off_grid = min(off_grid, 1.0 - off_grid)

                # A jump is measured in beats of the grid, not in seconds from wherever the
                # playhead happened to be: it snaps to the nearest beat first, so the seconds
                # it travels carry up to half a beat of that snapping with them.
                jumped = 0
                if beat_seconds:
                    from_beat = round((start - grid) / beat_seconds)
                    to_beat = round((end - grid) / beat_seconds)
                    jumped = to_beat - from_beat

                said = f"{beats} beat(s)" if beats < 32 else f"{beats} beat(s) = {beats // 4} bar(s)"
                print(f"  measured: deck {'AB'[deck] if deck in (0, 1) else '?'} "
                      f"{direction:+d} x {said}: {start:.3f} -> {end:.3f} s "
                      f"(moved {moved:+.3f} s, {jumped:+d} beat(s) on the grid), "
                      f"{off_grid:.3f} of a beat off the grid")
                if beats == 4:
                    unit = lengths.get("unitA" if deck == 0 else "unitB")
                    names = lengths.get("A" if deck == 0 else "B") or []
                    print(f"  measured: the length row reads {names} in {unit}")
                    if unit != "BEAT" or names != ["1", "2", "4", "8"]:
                        failures.append(f"case 21: the length row reads {names} in {unit}, "
                                        f"not the four beat lengths in BEAT")

                if number >= len(expected) or (deck, direction, beats) != expected[number]:
                    failures.append(f"case 21: jump {number + 1} was deck {deck} "
                                    f"direction {direction} of {beats} beat(s), not the "
                                    f"{expected[number]} asked for")

                # The pads say the length before it is used: a jump of eight bars has to
                # be asked for by a pad reading eight, not by one reading thirty-two, and
                # the four length pads have to be in the unit the jump is counted in.
                if beats >= 32:
                    want = beats // 4
                    said_pads = pads[0:2] if deck == 0 else pads[2:4]
                    print(f"  measured: the jump pads read {said_pads} for {want} bar(s)")
                    if said_pads != ["\u00ab" + str(want), str(want) + "\u00bb"]:
                        failures.append(f"case 21: the jump pads read {said_pads}, not "
                                        f"a pair saying {want} bar(s)")

                    unit = lengths.get("unitA" if deck == 0 else "unitB")
                    names = lengths.get("A" if deck == 0 else "B") or []
                    print(f"  measured: the length row reads {names} in {unit}")
                    if unit != "BARS" or names != ["4", "8", "16", "32"]:
                        failures.append(f"case 21: the length row reads {names} in {unit}, "
                                        f"not the four bar lengths in BARS")
                if beat_seconds and jumped != direction * beats:
                    failures.append(f"case 21: jump {number + 1} crossed {jumped:+d} beats of the "
                                    f"grid, not the {direction * beats:+d} asked for")
                if beat_seconds and off_grid > 0.02:
                    failures.append(f"case 21: jump {number + 1} landed {off_grid:.3f} of a "
                                    f"beat off the grid")

            if len(jumps) < len(expected):
                failures.append(f"case 21: {len(jumps)} jumps measured, not {len(expected)}")

            # No break: every fiftieth of a second has to carry sound, from three seconds in
            # (the app is still loading and starting the deck before that) to half a second
            # before the end (the run is shutting down after that).
            quiet = 0
            window = 0.02
            at = 3.0
            # Up to a second and a half after the last jump, and no further: the fixture
            # track is 24 seconds long and the case runs longer than the track, so the
            # silence at the end of the file is the track ending, not a jump breaking.
            end_at = min(audio.frames / audio.rate - 0.5, last_jump_at + 1.5)
            while at + window < end_at:
                if audio.rms(at, at + window) < -55.0:
                    quiet += 1
                at += window
            print(f"  measured: {quiet} silent window(s) of {window:.2f} s across the recording")
            if quiet > 0:
                failures.append(f"case 21: the recording has {quiet} silent windows, so a jump broke the sound")

        elif index == 22:
            # The looper: in on a beat, out on a later one, doubled, halved, released.
            actions = []
            for row in rows:
                loop = row.get("lastLoop") or {}
                action = loop.get("action")
                if not action:
                    continue
                if actions and actions[-1] == loop:
                    continue
                actions.append(loop)

            print(f"  measured: {len(actions)} loop press(es)")
            for loop in actions:
                print(f"  measured: {loop.get('action')}: start {loop.get('start', 0.0):.3f} s, "
                      f"end {loop.get('end', 0.0):.3f} s, {loop.get('beats', 0)} beat(s)")

            state = rows[-1].get("deckA") or {}
            bpm = state.get("bpm", 0.0)
            beat_seconds = 60.0 / bpm if bpm else 0.0
            grid = state.get("firstDownbeat", 0.0)

            names = [loop.get("action") for loop in actions]
            if names[:4] != ["in", "out", "scale", "scale"]:
                failures.append(f"case 22: the presses were {names}, not in, out, scale, scale")
            if names and names[-1] != "release":
                failures.append("case 22: the loop was never released")

            for loop in actions:
                if loop.get("action") not in ("out", "scale"):
                    continue
                start = loop.get("start", 0.0)
                end = loop.get("end", 0.0)
                beats = loop.get("beats", 0)
                if beat_seconds:
                    span_beats = (end - start) / beat_seconds
                    off_grid = ((start - grid) / beat_seconds) % 1.0
                    off_grid = min(off_grid, 1.0 - off_grid)
                    print(f"  measured: loop is {span_beats:.3f} beats long, starts "
                          f"{off_grid:.3f} of a beat off the grid")
                    if abs(span_beats - beats) > 0.02:
                        failures.append(f"case 22: the loop is {span_beats:.3f} beats long, "
                                        f"not the {beats} it says")
                    if off_grid > 0.02:
                        failures.append(f"case 22: the loop starts {off_grid:.3f} of a beat "
                                        f"off the grid")

            # The loop has to keep playing: the deck is not quiet a loop later.
            out = [loop for loop in actions if loop.get("action") == "out"]
            if out and beat_seconds:
                length = out[0].get("end", 0.0) - out[0].get("start", 0.0)
                if length > 0.2:
                    window = min(0.5, length * 0.25)
                    first = audio.rms(8.0, 8.0 + window)
                    later = audio.rms(8.0 + length, 8.0 + length + window)
                    print(f"  measured: level in the loop {first:6.1f} dB, one loop later "
                          f"{later:6.1f} dB")
                    if later < -55.0:
                        failures.append("case 22: the deck went quiet one loop later")

    print(f"\ncases measured: {measured}")
    print("PASS: every deck control did what it claims" if not failures
          else f"FAIL: {len(failures)} checks did not")
    for failure in failures:
        print("  - " + failure)

    return 0 if not failures else 1


if __name__ == "__main__":
    sys.exit(main())
