#!/usr/bin/env python3
"""A-weighted SNR of an OWL device through an analog loopback, over USB audio.

  USB out -> DAC -> loopback cable -> ADC -> patch -> USB in

Python 3 standard library only, plus arecord/aplay (Linux) or SoX (macOS), so
the same file runs on a test bench without installing anything:

  python3 Tools/snr.py run --device hw:CARD=OWLWIZARD          # on this host
  bench run PLACE -- python3 - run < Tools/snr.py              # on the HIL bench
  python3 Tools/snr.py analyse REC.wav                         # a kept recording
  python3 Tools/snr.py selftest                                # no hardware

See docs/SNR.md for the set-up and what the figures mean.
"""
import argparse, array, cmath, json, math, os, random, statistics, subprocess, sys, tempfile, time, wave

RATE = 48000
FREQ = 997.0            # AES17's 997 Hz: visits every code, unlike 1 kHz at 48 kHz
TONE_DB, LOW_DB = -6.0, -60.0     # -6: some boards return more than they are sent
GUARD = 1.0             # seconds not measured at the start of each segment
MARK = 0.5              # seconds of closing tone: proves no sample was lost since the first
NFFT = 32768
BAND = (20.0, 20000.0)
MAX_PHASE = 0.5         # degrees: a 48 sample slip (one USB packet) is 1.08
MIN_TONE_DB = -40.0     # a channel whose tone is below this has no loopback cable
MAX_SPIKE_DB = 10.0     # a 100 ms window this far over its segment's median is a glitch


def segments(seconds):
    """(name, level dBFS or None, start, end) in seconds from the tone's onset."""
    t, out = 0.0, []
    for name, level, length in (("tone", TONE_DB, GUARD + seconds), ("low", LOW_DB, GUARD + seconds),
                                ("idle", None, GUARD + seconds), ("mark", TONE_DB, MARK)):
        out.append((name, level, t, t + length))
        t += length
    return out


def stimulus(seconds, lead=1.0, tail=0.5):
    """One continuous-phase 997 Hz sine, gated to each segment's level; the idle
    segment is digital silence. No dither: the figures below -95 dBFS are 16 bit's."""
    x = array.array("h", bytes(2 * int(lead * RATE)))
    for _, level, a, b in segments(seconds):
        amp = 0.0 if level is None else 32767 * 10 ** (level / 20)
        x.extend(round(amp * math.sin(2 * math.pi * FREQ * n / RATE)) for n in range(round(a * RATE), round(b * RATE)))
    x.extend(array.array("h", bytes(2 * int(tail * RATE))))
    return x


def a_weight(f):
    """IEC 61672 A-weighting as a power gain, 0 dB at 1 kHz."""
    def r(f):
        f2 = f * f
        return (12194.0 ** 2 * f2 * f2) / ((f2 + 20.6 ** 2) * (f2 + 12194.0 ** 2)
                                          * math.sqrt((f2 + 107.7 ** 2) * (f2 + 737.9 ** 2)))
    return (r(f) / r(1000.0)) ** 2


def fft(x):
    n = len(x)
    if n == 1:
        return x
    if n == 2:
        return [x[0] + x[1], x[0] - x[1]]
    e, o = fft(x[0::2]), fft(x[1::2])
    t = [w * v for w, v in zip(twiddles(n), o)]
    return [a + b for a, b in zip(e, t)] + [a - b for a, b in zip(e, t)]


def twiddles(n, cache={}):
    if n not in cache:
        cache[n] = [cmath.exp(-2j * math.pi * k / n) for k in range(n // 2)]
    return cache[n]


def db(power):
    return 10 * math.log10(power) if power > 0 else -200.0


def fit(x, start):
    """Least-squares sine at FREQ plus DC. start is x's position in the
    recording, so the phase is comparable between windows. Playback and
    recording share the codec's clock, so the frequency is exact."""
    w, n = 2 * math.pi * FREQ / RATE, len(x)
    s = [math.sin(w * (start + i)) for i in range(n)]
    c = [math.cos(w * (start + i)) for i in range(n)]
    dot = lambda a, b: math.fsum(p * q for p, q in zip(a, b))
    m = [[dot(s, s), dot(s, c), math.fsum(s), dot(s, x)],
         [dot(s, c), dot(c, c), math.fsum(c), dot(c, x)],
         [math.fsum(s), math.fsum(c), float(n), math.fsum(x)]]
    for i in range(3):
        for j in range(3):
            if j != i:
                k = m[j][i] / m[i][i]
                m[j] = [p - k * q for p, q in zip(m[j], m[i])]
    a, b, dc = (m[i][3] / m[i][i] for i in range(3))
    return math.hypot(a, b), math.degrees(math.atan2(b, a)), [v - a * p - b * q - dc for v, p, q in zip(x, s, c)]


def noise(x):
    """(unweighted, A-weighted) power of x in BAND: Welch, Hann, half overlap."""
    win = [0.5 - 0.5 * math.cos(2 * math.pi * i / NFFT) for i in range(NFFT)]
    frames = [x[i:i + NFFT] for i in range(0, len(x) - NFFT + 1, NFFT // 2)]
    lo, hi = math.ceil(BAND[0] * NFFT / RATE), math.floor(BAND[1] * NFFT / RATE)
    psd = [0.0] * (hi + 1)
    for i in range(0, len(frames), 2):          # two real frames in one complex FFT
        p, q = frames[i], frames[i + 1] if i + 1 < len(frames) else [0.0] * NFFT
        z = fft([complex(u * w, v * w) for u, v, w in zip(p, q, win)])
        for k in range(lo, hi + 1):             # |P|^2 + |Q|^2 = (|Z[k]|^2 + |Z[-k]|^2) / 2
            u, v = z[k], z[NFFT - k]
            psd[k] += (u.real ** 2 + u.imag ** 2 + v.real ** 2 + v.imag ** 2) / 2
    scale = 2 / (len(frames) * NFFT * sum(w * w for w in win))
    return (scale * math.fsum(psd[lo:]), scale * math.fsum(psd[k] * a_weight(k * RATE / NFFT) for k in range(lo, hi + 1)))


def analyse(x, seconds):
    """One channel (floats, +/-1) to figures in dB. 0 dBFS is a full-scale sine's RMS."""
    uncabled = {"valid": False, "loopback": False, "why": ["no tone: channel not cabled"]}
    offset = math.fsum(x) / max(1, len(x))      # an input's DC offset can be larger than its noise
    x = [v - offset for v in x]
    peak = max(map(abs, x), default=0.0)
    if db(peak * peak) < MIN_TONE_DB:
        return uncabled
    onset = next(i for i, v in enumerate(x) if abs(v) > peak / 4)
    why, r, phases, power = [], {}, [], {}
    for name, level, a, b in segments(seconds):
        g = GUARD if name != "mark" else MARK * 0.3
        start = onset + round((a + g) * RATE)
        stop = onset + round((b - 0.1) * RATE)
        y = x[start:stop]
        if len(y) < stop - start:
            return {"valid": False, "loopback": True, "why": ["recording ends early"]}
        amp, _, residual = fit(y, start)
        if name == "tone" and db(amp * amp) < MIN_TONE_DB:
            return uncabled
        if level is None:
            mean = math.fsum(y) / len(y)
            residual = [v - mean for v in y]
        n = RATE // 10
        spikes = [math.fsum(v * v for v in residual[i:i + n]) / n for i in range(0, len(residual) - n + 1, n)]
        if level == TONE_DB:
            phases += [fit(y[i:i + n], start + i)[1] for i in range(0, len(y) - n + 1, n)]
        if name == "mark":
            break
        if db(max(spikes)) - db(statistics.median(spikes)) > MAX_SPIKE_DB:
            why.append("glitch in the %s segment" % name)
        power[name] = noise(residual)
        if name == "tone":
            r["full_scale_dbfs"] = 20 * math.log10(amp) - TONE_DB
            if max(abs(v + offset) for v in y) > 0.999:
                why.append("input clips: lower the gain")
    turn = max(abs((p - phases[0] + 180) % 360 - 180) for p in phases)
    if turn > MAX_PHASE:
        why.append("samples lost or repeated: phase moved %.1f degrees" % turn)
    ref = min(0.0, r["full_scale_dbfs"])        # what clips first: the output, or the input
    # a sine's RMS is 3.01 dB below its peak: noise powers relative to a full-scale sine's
    level = lambda p: db(2 * p)
    r["idle_noise_dbfs_a"] = level(power["idle"][1])
    r["idle_noise_dbfs"] = level(power["idle"][0])
    r["snr_a_db"] = ref - level(power["idle"][1])
    r["dynamic_range_a_db"] = ref - level(power["low"][1])
    r["thd_n_db"] = level(power["tone"][0]) - (r["full_scale_dbfs"] + TONE_DB)
    if r["snr_a_db"] - r["dynamic_range_a_db"] > 6:
        r["note"] = "idle far quieter than the -60 dBFS tone: the DAC may mute on silence; use dynamic_range_a_db"
    r.update(valid=not why, loopback=True, why=why)
    return r


def read_wav(path):
    with wave.open(path) as w:
        if (w.getframerate(), w.getsampwidth()) != (RATE, 2):
            sys.exit("%s: need %d Hz, 16 bits" % (path, RATE))
        n, d = w.getnchannels(), array.array("h", w.readframes(w.getnframes()))
    return [[v / 32768 for v in d[c::n]] for c in range(n)]


def write_wav(path, x, channels):
    d = array.array("h", bytes(2 * len(x) * channels))
    for c in range(channels):
        d[c::channels] = x
    with wave.open(path, "wb") as w:
        w.setparams((channels, 2, RATE, 0, "NONE", ""))
        w.writeframes(d.tobytes())


def capture(device, channels, play, rec, seconds):
    if sys.platform == "darwin":
        r = ["sox", "-q", "-D", "-t", "coreaudio", device, "-r", str(RATE), "-c", str(channels), "-b", "16", rec, "trim", "0", str(seconds)]
        p = ["sox", "-q", "-D", play, "-t", "coreaudio", device]
    else:
        r = ["arecord", "-q", "-D", device, "-f", "S16_LE", "-r", str(RATE), "-c", str(channels), "-d", str(math.ceil(seconds)), rec]
        p = ["aplay", "-q", "-D", device, play]
    recorder = subprocess.Popen(r)
    try:
        time.sleep(0.5)
        subprocess.run(p, check=True)
        if recorder.wait(timeout=seconds + 10):
            sys.exit("recording failed: " + " ".join(r))
    finally:
        if recorder.poll() is None:
            recorder.kill()


FIGURES = (("snr_a_db", "SNR, dB(A)"), ("dynamic_range_a_db", "dynamic range, dB(A)"), ("thd_n_db", "THD+N at -6 dBFS, dB"),
           ("idle_noise_dbfs_a", "idle noise, dBFS(A)"), ("idle_noise_dbfs", "idle noise, dBFS"),
           ("full_scale_dbfs", "full scale returns at, dBFS"))


def report(runs, label, as_json):
    """runs: one list of channel results per run. Status 0 if every cabled channel is valid."""
    if as_json:
        print(json.dumps({"label": label, "runs": runs}))
    good = False
    bad = False
    for c in range(len(runs[0])):
        rs = [r[c] for r in runs]
        if not any(r["loopback"] for r in rs):
            print("ch%d: not cabled" % (c + 1), file=sys.stderr if as_json else sys.stdout)
            continue
        ok = [r for r in rs if r["valid"]]
        why = sorted({w for r in rs for w in r["why"]})
        good, bad = good or bool(ok), bad or len(ok) < len(rs)
        if as_json:
            continue
        print("ch%d: %s, %d of %d runs valid%s" % (c + 1, "PASS" if len(ok) == len(rs) else "INVALID", len(ok), len(rs),
                                                  " (%s)" % "; ".join(why) if why else ""))
        for key, name in FIGURES if ok else ():
            v = [r[key] for r in ok]
            print("  %-28s %7.1f   spread %.2f" % (name, statistics.mean(v), max(v) - min(v)))
        for note in {r["note"] for r in ok if "note" in r}:
            print("  note: " + note)
    return 0 if good and not bad else 1


def selftest():
    fails = 0
    def check(name, ok, detail=""):
        nonlocal fails
        fails += not ok
        print("%s %s %s" % ("PASS" if ok else "FAIL", name, detail))
    for f, want in ((31.623, -39.4), (100, -19.1), (1000, 0.0), (3981.1, 1.0), (10000, -2.5), (15849, -6.6)):
        check("A-weighting %.0f Hz" % f, abs(db(a_weight(f)) - want) < 0.11, "%.2f" % db(a_weight(f)))
    rng, seconds, gain, noise_db = random.Random(1), 3.0, 0.5, -80.0
    clean = [v / 32768 for v in stimulus(seconds)]
    sigma = 10 ** (noise_db / 20) / math.sqrt(2)        # noise_db relative to a full-scale sine
    noisy = [gain * v + rng.gauss(0, sigma) for v in clean]
    r = analyse(noisy, seconds)
    df = RATE / NFFT
    bins = [k * df for k in range(math.ceil(BAND[0] / df), math.floor(BAND[1] / df) + 1)]
    flat = noise_db + db(len(bins) * df / (RATE / 2))   # the white noise that falls in BAND
    weighted = noise_db + db(sum(map(a_weight, bins)) * df / (RATE / 2))
    ref = 20 * math.log10(gain)
    for key, want in (("full_scale_dbfs", ref), ("idle_noise_dbfs", flat), ("idle_noise_dbfs_a", weighted), ("snr_a_db", ref - weighted),
                      ("dynamic_range_a_db", ref - weighted), ("thd_n_db", flat - ref - TONE_DB)):
        check("white noise " + key, abs(r[key] - want) < 0.3, "%.2f, expected %.2f" % (r[key], want))
    check("clean recording valid", r["valid"], str(r["why"]))
    q = analyse(clean, seconds)
    check("16 bit limit", q["valid"] and q["dynamic_range_a_db"] > 97, "dynamic range %.1f dB(A)" % q["dynamic_range_a_db"])
    at = RATE + round((GUARD + 1.5) * RATE)             # inside the first tone
    idle = RATE + round((3 * GUARD + 2.5 * seconds) * RATE)
    for name, y in (("48 samples lost in the tone", noisy[:at] + noisy[at + 48:]),
                    ("48 samples lost in silence", noisy[:idle] + noisy[idle + 48:] + noisy[-48:]),
                    ("1 sample repeated in silence", noisy[:idle] + noisy[idle:idle + 1] + noisy[idle:]),
                    ("32 zero samples in the tone", noisy[:at] + [0.0] * 32 + noisy[at + 32:]),
                    ("clipping", [max(-1.0, min(1.0, 4.2 * v)) for v in noisy])):
        r = analyse(y, seconds)
        check("invalid: " + name, not r["valid"], str(r["why"]))
    r = analyse([max(-1.0, 3.7 * v - 0.1) for v in noisy], seconds)
    check("invalid: one-sided clipping with an offset", not r["valid"], str(r["why"]))
    check("no cable, with an offset", not analyse([v - 0.07 for v in (rng.gauss(0, 3e-4) for _ in noisy)], seconds)["loopback"])
    check("no cable", not analyse([rng.gauss(0, 1e-4) for _ in range(RATE)], seconds)["loopback"])
    return 1 if fails else 0


def main():
    p = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    s = p.add_subparsers(dest="cmd", required=True)
    for name in ("run", "analyse", "selftest"):
        q = s.add_parser(name)
        if name == "selftest":
            continue
        q.add_argument("--seconds", type=float, default=3.0, help="measured length of each segment (default 3)")
        q.add_argument("--json", action="store_true", help="machine-readable output")
        if name == "analyse":
            q.add_argument("recording", nargs="+")
        else:
            q.add_argument("--device", default=os.environ.get("HIL_ALSA"), help="ALSA or CoreAudio device (default $HIL_ALSA)")
            q.add_argument("--channels", type=int, default=2, help="the device's channel count (default 2)")
            q.add_argument("--runs", type=int, default=3)
            q.add_argument("--keep", metavar="PREFIX", help="keep the recordings as PREFIX<n>.wav")
    a = p.parse_args()
    if a.cmd == "selftest":
        return selftest()
    if a.cmd == "analyse":
        return report([[analyse(c, a.seconds) for c in read_wav(f)] for f in a.recording], " ".join(a.recording), a.json)
    if not a.device:
        p.error("--device, or HIL_ALSA in the environment")
    x, runs = stimulus(a.seconds), []
    label = " ".join(filter(None, (os.environ.get("HIL_PRODUCT"), a.device, time.strftime("%Y-%m-%dT%H:%M:%S"))))
    if not a.json:
        print("%s: %d runs, %g s segments, %d Hz, 16 bits" % (label, a.runs, a.seconds, RATE), flush=True)
    with tempfile.TemporaryDirectory() as d:
        write_wav(d + "/play.wav", x, a.channels)
        recs = [(a.keep or d + "/rec") + "%d.wav" % (i + 1) for i in range(a.runs)]
        for f in recs:                                  # record all first: no analysis load while recording
            capture(a.device, a.channels, d + "/play.wav", f, len(x) / RATE + 1.5)
        for f in recs:
            runs.append([analyse(c, a.seconds) for c in read_wav(f)])
    return report(runs, label, a.json)


if __name__ == "__main__":
    sys.exit(main())
