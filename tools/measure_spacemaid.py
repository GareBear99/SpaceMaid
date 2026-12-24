#!/usr/bin/env python3
"""SpaceMaid measurement suite.

Compiles tools/render_harness.cpp (which includes the exact DSP core the
plugin ships, SpaceMaidJUCE/Source/ReverbDSP.h) and renders impulse /
noise / sine / burst / song-like signals to measure, with no estimates:

  * RT60 per Lite mode + Plate (and every other mode) at several Decay
    settings, by Schroeder backward integration of the impulse response
  * latency: first non-zero sample, dry path and wet-only path
  * CPU: seconds of audio rendered per second of CPU, per engine
  * block-size invariance (16..8192) and sample-rate invariance
    (44.1/48/96/192 kHz RT60)
  * state-recall null (saved parameter set reloaded, bit comparison)
  * mono / stereo behaviour, width and mono-below checks
  * ducking effect, freeze sustain, shimmer octave energy, gated tail
  * drive aliasing at stated drive (FFT, alias bins vs harmonic bins)
  * deeper-fault checks: freeze programme slope, spring octave-band
    RT60, mono-below crossover sum, Plate/Spring positive damping,
    Leylines width power, NaN/inf survival in a frozen tail
  * parameter sweep: every control must measurably move the audio
  * mode-switch click check (max sample-to-sample step vs steady state)

Usage: python3 tools/measure_spacemaid.py [--out docs/measurements.json]
Writes JSON and prints a Markdown summary. Numbers recorded in
docs/MEASUREMENTS.md come from this script's output.
"""
import argparse
import json
import math
import os
import subprocess
import sys
import tempfile

import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SR = 48000
MODES = ["Space", "Hall Long", "Spring", "Room", "Chamber", "Plate",
         "Cathedral", "Ambience", "Gated", "Shimmer", "Freeze"]
# Mode RT60 multipliers from ReverbDSP.h modeSpec(); measured RT60 is
# compared against decay * multiplier.
RT_MULT = [1.0, 1.6, 0.35, 0.6, 0.8, 1.0, 2.2, 0.35, 0.8, 1.2, None]


def db(x):
    return 20.0 * math.log10(max(float(x), 1e-12))


def rms(x):
    return float(np.sqrt(np.mean(np.square(x.astype(np.float64)))))


class Harness:
    def __init__(self, workdir):
        self.exe = os.path.join(workdir, "render_harness")
        src = os.path.join(ROOT, "tools", "render_harness.cpp")
        subprocess.run(["g++", "-O3", "-std=c++20", "-o", self.exe, src],
                       check=True)
        self.workdir = workdir
        self.counter = 0

    def render(self, seconds=4.0, sr=SR, channels=2, block=512, **kw):
        self.counter += 1
        path = os.path.join(self.workdir, f"r{self.counter}.raw")
        args = [self.exe, path, f"sr={sr}", f"block={block}",
                f"channels={channels}", f"seconds={seconds}"]
        for k, v in kw.items():
            args.append(f"{k}={v}")
        out = subprocess.run(args, check=True, capture_output=True, text=True)
        render_seconds = float(out.stdout.split("render_seconds=")[1].split()[0])
        audio = np.fromfile(path, dtype=np.float32)
        if channels > 1:
            audio = audio.reshape(-1, channels)
        else:
            audio = audio.reshape(-1, 1)
        return audio, render_seconds


def rt60_schroeder(x, sr):
    """RT60 from Schroeder backward integration, -5..-35 dB slope x2.
    Returns (rt60, reached_db) where reached_db is how far the decay
    curve actually fell inside the render."""
    energy = np.sum(x.astype(np.float64) ** 2, axis=1)
    sch = np.cumsum(energy[::-1])[::-1]
    if sch.max() <= 0:
        return float("nan"), 0.0
    curve = 10.0 * np.log10(sch / sch.max() + 1e-18)
    t = np.arange(len(x)) / sr

    def crossing(level):
        idx = np.argmax(curve < level)
        return t[idx] if curve[idx] < level else None

    t5, t35 = crossing(-5.0), crossing(-35.0)
    reached = float(curve.min())
    if t5 is None or t35 is None or t35 <= t5:
        return float("nan"), reached
    return float((t35 - t5) * 2.0), reached


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default=os.path.join(ROOT, "docs", "measurements.json"))
    args = ap.parse_args()
    results = {}

    with tempfile.TemporaryDirectory(dir=os.path.join(ROOT, "tools")) as work:
        h = Harness(work)
        wet = dict(input="impulse", amp=1.0, dryWet=1.0, predelayMs=0, duck=0)

        # --- RT60 per mode at several Decay settings -------------------
        print("## RT60 (Schroeder, impulse, wet only)\n")
        print("| Mode | Decay set | Expected (x mode mult) | Measured RT60 |")
        print("|---|---|---|---|")
        results["rt60"] = {}
        for mode in range(11):
            results["rt60"][MODES[mode]] = {}
            for decay in (0.8, 2.8, 6.0):
                if mode == 10 and decay != 2.8:
                    continue  # freeze: one long render is the point
                seconds = 14.0 if mode == 10 else max(6.0, decay * 3.2)
                x, _ = h.render(seconds=seconds, mode=mode, decay=decay, **wet)
                measured, reached = rt60_schroeder(x, SR)
                expected = None if RT_MULT[mode] is None else decay * RT_MULT[mode]
                results["rt60"][MODES[mode]][str(decay)] = {
                    "expected": expected, "measured": measured,
                    "decay_curve_reached_db": reached,
                    "peak": float(np.abs(x).max()),
                    "nan": bool(np.isnan(x).any()),
                }
                if mode == 8:
                    exp_s = "gated (see below)"
                    meas_s = "n/a - gate cuts the tail"
                    print(f"| {MODES[mode]} | {decay} s | {exp_s} | {meas_s} |")
                    continue
                exp_s = "inf (freeze)" if expected is None else f"{expected:.2f} s"
                meas_s = ("did not reach -35 dB (reached %.1f dB)" % reached
                          if math.isnan(measured) else f"{measured:.2f} s")
                print(f"| {MODES[mode]} | {decay} s | {exp_s} | {meas_s} |")

        # --- latency ----------------------------------------------------
        x, _ = h.render(seconds=1.0, input="impulse", amp=1.0, dryWet=0.35,
                        predelayMs=20, duck=0)
        dry_first = int(np.argmax(np.abs(x).max(axis=1) > 1e-6))
        xw, _ = h.render(seconds=1.0, **wet)
        wet_first = int(np.argmax(np.abs(xw).max(axis=1) > 1e-6))
        results["latency"] = {"dry_path_first_nonzero_sample": dry_first,
                              "wet_only_first_nonzero_sample": wet_first,
                              "wet_only_onset_ms": wet_first / SR * 1000.0}
        print(f"\nLatency: dry path first non-zero sample {dry_first}; "
              f"wet-only onset sample {wet_first} "
              f"({wet_first / SR * 1000:.2f} ms, diffusion + early taps, "
              f"pre-delay 0). Reported plugin latency: 0 samples.")

        # --- CPU ---------------------------------------------------------
        print("\n## CPU (song-like input, stereo, 48 kHz)\n")
        results["cpu"] = {}
        for mode, name in [(0, "Space (FDN)"), (5, "Plate"), (2, "Spring"),
                           (9, "Shimmer")]:
            _, cpu = h.render(seconds=10.0, input="songlike", amp=0.5,
                              mode=mode, fxType=2, drive=0.3)
            results["cpu"][name] = {
                "cpu_seconds_for_10s_audio": cpu,
                "audio_seconds_per_cpu_second": 10.0 / cpu,
                "percent_of_one_core": cpu / 10.0 * 100.0,
            }
            print(f"- {name}: {cpu:.3f} s CPU for 10 s audio "
                  f"({10.0 / cpu:.1f}x realtime, {cpu / 10.0 * 100:.1f}% of one core)")

        # --- block-size invariance ---------------------------------------
        print("\n## Block-size invariance (song-like, 4 s)\n")
        ref, _ = h.render(seconds=4.0, input="songlike", amp=0.5, block=512,
                          fxType=2)
        results["block_invariance"] = {}
        for block in (16, 64, 256, 1024, 8192):
            x, _ = h.render(seconds=4.0, input="songlike", amp=0.5,
                            block=block, fxType=2)
            diff = float(np.abs(x - ref).max())
            results["block_invariance"][str(block)] = diff
            print(f"- block {block}: max abs diff vs block 512 = {diff:.3e}")

        # --- sample-rate invariance (RT60) --------------------------------
        print("\n## Sample-rate invariance (Space, Decay 2.8 s)\n")
        results["sample_rate_rt60"] = {}
        for sr in (44100, 48000, 96000, 192000):
            x, _ = h.render(seconds=9.0, sr=sr, mode=0, decay=2.8, **wet)
            measured, _ = rt60_schroeder(x, sr)
            results["sample_rate_rt60"][str(sr)] = measured
            print(f"- {sr} Hz: RT60 {measured:.2f} s")

        # --- state-recall null --------------------------------------------
        params_path = os.path.join(work, "saved_params.txt")
        a, _ = h.render(seconds=3.0, input="songlike", amp=0.5, mode=5,
                        decay=3.7, size=0.62, fxType=3, fxDepth=0.4,
                        drive=0.25, eqLow=2, eqHigh=-3, duck=0.45,
                        saveParams=params_path)
        b, _ = h.render(seconds=3.0, input="songlike", amp=0.5,
                        paramsFile=params_path)
        null = float(np.abs(a - b).max())
        results["state_recall_null_max_abs_diff"] = null
        print(f"\nState-recall null: max abs diff after save/reload = {null:.3e}")

        # --- mono / stereo / width / mono-below ---------------------------
        mono, _ = h.render(seconds=3.0, input="songlike", amp=0.5, channels=1)
        stereo, _ = h.render(seconds=3.0, input="songlike", amp=0.5)
        corr = float(np.corrcoef(stereo[SR:, 0], stereo[SR:, 1])[0, 1])
        width0, _ = h.render(seconds=3.0, input="noise", amp=0.3, dryWet=1.0,
                             duck=0, width=0)
        width0_side = float(np.abs(width0[SR:, 0] - width0[SR:, 1]).max())
        # Mono-below: wet-only low sine, L/R anti-phase input is not
        # available from the harness, so check side energy below/above.
        results["mono_stereo"] = {
            "mono_rms_db": db(rms(mono[SR:])),
            "stereo_rms_db": db(rms(stereo[SR:])),
            "stereo_correlation_settled": corr,
            "width0_max_lr_difference": width0_side,
            "mono_nan": bool(np.isnan(mono).any()),
        }
        print(f"\nMono RMS {db(rms(mono[SR:])):.1f} dBFS, stereo RMS "
              f"{db(rms(stereo[SR:])):.1f} dBFS, settled L/R correlation "
              f"{corr:.3f}, width=0 max |L-R| {width0_side:.3e}")

        # --- ducking -------------------------------------------------------
        print("\n## Ducking (noise bursts, wet level during burst vs gap)\n")
        results["ducking"] = {}
        for duck in (0.0, 1.0):
            x, _ = h.render(seconds=6.0, input="bursts", amp=0.6, dryWet=1.0,
                            predelayMs=0, decay=3.0, duck=duck)
            # Burst 2.0-2.25 s (tail built up), gap 2.6-2.95 s.
            during = rms(x[int(2.05 * SR):int(2.25 * SR)])
            gap = rms(x[int(2.60 * SR):int(2.95 * SR)])
            results["ducking"][str(duck)] = {
                "wet_rms_during_burst_db": db(during),
                "wet_rms_in_gap_db": db(gap),
            }
            print(f"- duck={duck}: wet during burst {db(during):.1f} dBFS, "
                  f"in gap {db(gap):.1f} dBFS")

        # --- freeze / shimmer / gated sanity ------------------------------
        xf, _ = h.render(seconds=8.0, input="impulse", amp=1.0, dryWet=1.0,
                         predelayMs=0, duck=0, mode=0, decay=2.8,
                         switchAt=1.0, switchMode=10)
        freeze_early = rms(xf[int(1.5 * SR):2 * SR])
        freeze_late = rms(xf[int(6.5 * SR):7 * SR])
        results["freeze"] = {"rms_1.5_2s_db": db(freeze_early),
                             "rms_6.5_7s_db": db(freeze_late),
                             "peak": float(np.abs(xf).max())}
        print(f"\nFreeze (switch at 1 s): tail RMS 1.5-2 s {db(freeze_early):.1f} dBFS, "
              f"6.5-7 s {db(freeze_late):.1f} dBFS, peak {np.abs(xf).max():.3f}")

        def octave_energy(mode):
            x, _ = h.render(seconds=4.0, input="sine", freq=440, amp=0.5,
                            dryWet=1.0, predelayMs=0, duck=0, mode=mode,
                            decay=3.0)
            seg = x[2 * SR:, 0].astype(np.float64) * np.hanning(len(x) - 2 * SR)
            spec = np.abs(np.fft.rfft(seg))
            freqs = np.fft.rfftfreq(len(seg), 1.0 / SR)

            def band(f0):
                m = (freqs > f0 * 0.94) & (freqs < f0 * 1.06)
                return float(np.sum(spec[m] ** 2))
            return band(440), band(880), band(1760)

        s440, s880, s1760 = octave_energy(0)
        h440, h880, h1760 = octave_energy(9)
        results["shimmer"] = {
            "space_880_over_440_db": db(math.sqrt(s880 / max(s440, 1e-18))),
            "shimmer_880_over_440_db": db(math.sqrt(h880 / max(h440, 1e-18))),
            "shimmer_1760_over_440_db": db(math.sqrt(h1760 / max(h440, 1e-18))),
        }
        print(f"Shimmer: 880/440 Hz energy Space "
              f"{results['shimmer']['space_880_over_440_db']:.1f} dB, Shimmer "
              f"{results['shimmer']['shimmer_880_over_440_db']:.1f} dB; "
              f"1760/440 Shimmer {results['shimmer']['shimmer_1760_over_440_db']:.1f} dB")

        xg, _ = h.render(seconds=4.0, input="bursts", amp=0.6, dryWet=1.0,
                         predelayMs=0, duck=0, mode=8, decay=2.8)
        gated_gap = rms(xg[int(2.7 * SR):int(2.95 * SR)])
        xu, _ = h.render(seconds=4.0, input="bursts", amp=0.6, dryWet=1.0,
                         predelayMs=0, duck=0, mode=0, decay=2.8)
        ungated_gap = rms(xu[int(2.7 * SR):int(2.95 * SR)])
        results["gated"] = {"gap_rms_gated_db": db(gated_gap),
                            "gap_rms_space_db": db(ungated_gap)}
        print(f"Gated: gap tail RMS {db(gated_gap):.1f} dBFS vs Space "
              f"{db(ungated_gap):.1f} dBFS")

        # --- drive aliasing -------------------------------------------------
        print("\n## Drive aliasing (5 kHz sine, wet only, FFT of settled tail)\n")
        results["drive_aliasing"] = {}
        for drive in (0.0, 0.5, 1.0):
            x, _ = h.render(seconds=2.0, input="sine", freq=5000, amp=0.7,
                            dryWet=1.0, predelayMs=0, duck=0, decay=0.5,
                            drive=drive, earlyLate=0)
            seg = x[SR:, 0].astype(np.float64) * np.hanning(SR)
            spec = np.abs(np.fft.rfft(seg)) ** 2
            freqs = np.fft.rfftfreq(SR, 1.0 / SR)
            fund = np.sum(spec[(freqs > 4900) & (freqs < 5100)])
            harm = sum(np.sum(spec[(freqs > f - 100) & (freqs < f + 100)])
                       for f in (10000, 15000, 20000))
            total = np.sum(spec[freqs > 100])
            alias = max(total - fund - harm, 0.0)
            results["drive_aliasing"][str(drive)] = {
                "harmonic_over_fundamental_db": db(math.sqrt(harm / fund)),
                "alias_over_fundamental_db": db(math.sqrt(alias / fund)),
            }
            print(f"- drive={drive}: harmonics "
                  f"{db(math.sqrt(harm / fund)):.1f} dB, aliasing "
                  f"{db(math.sqrt(alias / fund)):.1f} dB rel. fundamental")

        # --- deeper-fault checks (2026-12-22 fix round) -------------------
        print("\n## Deeper-fault checks\n")
        results["deeper"] = {}
        # Freeze at programme level: noise into Space, freeze at 2 s,
        # input stops at 8 s, slope fitted over 9.5-13.5 s centres.
        xp, _ = h.render(seconds=16.0, input="loudquiet", amp=0.5,
                         quietRatio=0, dryWet=1.0, predelayMs=0, duck=0,
                         mode=0, decay=2.8, switchAt=2.0, switchMode=10)
        centres = [db(rms(xp[a * SR:(a + 1) * SR])) for a in range(9, 14)]
        slope = float(np.polyfit(np.arange(9.5, 14.5), centres, 1)[0])
        results["deeper"]["freeze_programme_slope_db_per_s"] = slope
        results["deeper"]["freeze_programme_peak"] = float(np.abs(xp).max())
        print(f"- Freeze programme slope {slope:+.3f} dB/s, "
              f"peak {np.abs(xp).max():.3f}")
        # Spring octave-band RT60 (causal Butterworth bandpass).
        try:
            from scipy.signal import butter, sosfilt

            def band_rt60(x, fc):
                mono = x.mean(axis=1).astype(np.float64)
                sos = butter(4, [fc / math.sqrt(2),
                                 min(fc * math.sqrt(2), SR * 0.49)],
                             btype="bandpass", fs=SR, output="sos")
                y = sosfilt(sos, mono).reshape(-1, 1)
                return rt60_schroeder(y, SR)[0]

            xs, _ = h.render(seconds=6.0, mode=2, decay=2.8, **wet)
            bands = {str(fc): band_rt60(xs, fc)
                     for fc in (125, 250, 500, 1000, 2000, 4000, 8000)}
            results["deeper"]["spring_band_rt60"] = bands
            print("- Spring band RT60 " + ", ".join(
                f"{fc} Hz {v:.2f} s" for fc, v in bands.items()))
            # Positive damping must thin the lows on Plate and Spring.
            results["deeper"]["positive_damping_band125_rt60"] = {}
            for mode, name in ((5, "Plate"), (2, "Spring")):
                vals = {}
                for damp in (0, 1):
                    xd, _ = h.render(seconds=8.0, mode=mode, decay=2.8,
                                     damping=damp, **wet)
                    vals[str(damp)] = band_rt60(xd, 125)
                results["deeper"]["positive_damping_band125_rt60"][name] = vals
                print(f"- {name} 125 Hz band RT60 damping 0: {vals['0']:.2f} s, "
                      f"damping +1: {vals['1']:.2f} s")
        except ImportError:
            print("- band RT60 checks skipped (scipy not available)")
        # Mono-below crossover sum: identical-channel sine, wet only,
        # monoBelow 120 vs off. A sum-flat crossover reads ~0 dB.
        results["deeper"]["mono_below_sum_db"] = {}
        for f in (60, 90, 120, 160, 240):
            outs = []
            for mb in (0, 120):
                xm, _ = h.render(seconds=3.0, input="sine", freq=f, amp=0.5,
                                 dryWet=1.0, predelayMs=0, duck=0, decay=0.5,
                                 monoBelow=mb, earlyLate=0)
                outs.append(rms(xm[2 * SR:]))
            delta = db(outs[1] / outs[0])
            results["deeper"]["mono_below_sum_db"][str(f)] = delta
            print(f"- Mono-below sum at {f} Hz: {delta:+.2f} dB vs off")
        # Leylines width power: role level match and side/mid ratio.
        results["deeper"]["card_role_levels"] = {}
        for role, flip in ((0, 0), (1, 0), (2, 0), (2, 1)):
            xw, _ = h.render(seconds=4.0, input="noise", amp=0.3, dryWet=1.0,
                             predelayMs=0, duck=0, cardRole=role, cardFlip=flip)
            seg = xw[SR:]
            mid = 0.5 * (seg[:, 0] + seg[:, 1])
            side = 0.5 * (seg[:, 0] - seg[:, 1])
            entry = {"rms_db": db(rms(seg)),
                     "side_over_mid": float(rms(side) / rms(mid))}
            results["deeper"]["card_role_levels"][f"role{role}_flip{flip}"] = entry
            print(f"- Card role {role} flip {flip}: RMS {entry['rms_db']:.2f} dBFS, "
                  f"side/mid {entry['side_over_mid']:.3f}")
        # NaN/inf survival: poisoned input into a frozen tail must
        # neither emit non-finite samples nor kill the held tail.
        rng = np.random.default_rng(1)
        poison = np.zeros((8 * SR, 2), dtype=np.float32)
        poison[:2 * SR] = (0.4 * rng.standard_normal((2 * SR, 2))).astype(np.float32)
        poison[SR:SR + 100] = np.nan
        poison[SR + 1000:SR + 1100] = np.inf
        poison[SR + 2000:SR + 2100] = -np.inf
        poison_path = os.path.join(work, "poison.raw")
        poison.tofile(poison_path)
        xn, _ = h.render(seconds=8.0, input="file", file=poison_path, amp=1.0,
                         dryWet=1.0, predelayMs=0, duck=0, mode=0, decay=2.8,
                         switchAt=0.5, switchMode=10)
        results["deeper"]["nan_inf"] = {
            "output_finite": bool(np.isfinite(xn).all()),
            "held_tail_rms_7_8s_db": db(rms(xn[7 * SR:8 * SR])),
        }
        print(f"- NaN/inf into frozen tail: output finite "
              f"{results['deeper']['nan_inf']['output_finite']}, held tail "
              f"{results['deeper']['nan_inf']['held_tail_rms_7_8s_db']:.2f} dBFS at 7-8 s")

        # --- mode-switch click check ---------------------------------------
        xc, _ = h.render(seconds=4.0, input="songlike", amp=0.5, mode=0,
                         switchAt=2.0, switchMode=5)
        steps = np.abs(np.diff(xc[:, 0].astype(np.float64)))
        steady = float(np.percentile(steps[:int(1.9 * SR)], 99.9))
        at_switch = float(steps[int(1.95 * SR):int(2.3 * SR)].max())
        results["mode_switch"] = {"steady_p999_step": steady,
                                  "max_step_around_switch": at_switch}
        print(f"\nMode switch Space->Plate at 2 s: max sample step "
              f"{at_switch:.4f} vs steady-state p99.9 step {steady:.4f}")

        # --- parameter sweep -------------------------------------------------
        print("\n## Parameter sweep (song-like, settled RMS; each control must move audio)\n")
        base, _ = h.render(seconds=4.0, input="songlike", amp=0.5)
        base_rms = db(rms(base[2 * SR:]))
        sweep = {
            "dryWet=0": dict(dryWet=0), "dryWet=1": dict(dryWet=1),
            "decay=0.5": dict(decay=0.5), "decay=8": dict(decay=8),
            "size=0": dict(size=0), "size=1": dict(size=1),
            "predelayMs=200": dict(predelayMs=200),
            "damping=-1": dict(damping=-1), "damping=1": dict(damping=1),
            "diffusion=0": dict(diffusion=0), "diffusion=1": dict(diffusion=1),
            "earlyLate=0": dict(earlyLate=0), "earlyLate=1": dict(earlyLate=1),
            "fxType=1": dict(fxType=1), "fxType=2": dict(fxType=2),
            "fxType=3": dict(fxType=3), "fxType=4": dict(fxType=4),
            "fxType=2 fxPost=0": dict(fxType=2, fxPost=0),
            "drive=1": dict(drive=1),
            "eqLow=12": dict(eqLow=12), "eqMid=-12": dict(eqMid=-12),
            "eqHigh=12": dict(eqHigh=12),
            "hpFreq=800": dict(hpFreq=800), "lpFreq=2000": dict(lpFreq=2000),
            "hpFreq=800 filterPost=0": dict(hpFreq=800, filterPost=0),
            "width=0": dict(width=0), "duck=1": dict(duck=1),
            "monoBelow=0": dict(monoBelow=0), "monoBelow=400": dict(monoBelow=400),
            "inGainDb=12": dict(inGainDb=12), "outGainDb=-12": dict(outGainDb=-12),
        }
        results["parameter_sweep"] = {"defaults_rms_db": base_rms}
        for name, kw in sweep.items():
            x, _ = h.render(seconds=4.0, input="songlike", amp=0.5, **kw)
            delta = db(rms(x[2 * SR:])) - base_rms
            null_diff = float(np.abs(x - base).max())
            results["parameter_sweep"][name] = {
                "rms_delta_db": delta, "max_abs_diff_vs_defaults": null_diff}
            print(f"- {name}: RMS delta {delta:+.2f} dB, "
                  f"max diff vs defaults {null_diff:.4f}")

    os.makedirs(os.path.dirname(args.out), exist_ok=True)
    with open(args.out, "w") as f:
        json.dump(results, f, indent=2)
    print(f"\nWrote {args.out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
