# A-weighted SNR test

`Tools/snr.py` measures the noise of a device's analog output and input together, over USB audio:

    USB out -> DAC -> loopback cable -> ADC -> patch -> USB in

It needs Python 3, and `aplay`/`arecord` (Linux) or SoX (macOS).

## Set-up

1. Cable each output to the input of the same number. Channels without a cable are reported as `not cabled`.
2. Run a patch that passes audio through unchanged, such as Unity. With no patch running, the USB input is silent.
3. Close other programs that use the device's audio.

## Running it

    python3 Tools/snr.py run --device OWL-ACDC --channels 4      # macOS: the CoreAudio name
    python3 Tools/snr.py run --device hw:CARD=OWLGENIUS          # Linux: the ALSA device
    bench run PLACE -- python3 - run < Tools/snr.py              # the HIL bench: takes $HIL_ALSA

Three runs take about a minute. `--keep PREFIX` keeps the recordings, `analyse REC.wav` reads one again, and `--json`
gives machine-readable output. For a longer dropout check, use `--runs 1 --seconds 60`. `selftest` checks the analysis
without hardware.

## What it plays

A 997 Hz sine without dither, at 48 kHz and 16 bits: -6 dBFS, then -60 dBFS, then digital silence, then a short
-6 dBFS tone. The first second of each part is not measured. The noise is what is left when the sine is removed,
from 20 Hz to 20 kHz, with the IEC 61672 A-weighting where a figure says (A).

## The figures

0 dBFS is the level of a full-scale sine.

| Figure | Meaning |
|---|---|
| SNR, dB(A) | full scale over the noise with digital silence playing |
| dynamic range, dB(A) | full scale over the noise with the -60 dBFS tone playing |
| THD+N at -6 dBFS, dB | distortion and noise under the -6 dBFS tone, unweighted |
| idle noise | the noise with digital silence, weighted and not |
| full scale returns at | the loop's gain: what a 0 dBFS output would read at the input |

Full scale is 0 dBFS, or the level a full-scale output returns at if that is lower. `spread` is the largest
difference between runs. Compare two firmwares on the same board, cables, host and power supply.

## When a run is invalid

A run counts only if no sample was lost or repeated (the tone's phase moves less than 0.5 degrees from start to end),
no 100 ms stands out from the rest of its part by more than 10 dB, and the input does not clip. The reason is printed.
The command fails if a cabled channel has an invalid run.
