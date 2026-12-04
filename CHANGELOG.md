# Changelog

## 0.2.0 — milestone 2, the last (tested in Logic on the Intel Mac 2026-12-04: works)

- Preset menu: Init + 13 factory presets (the manual's Detuned East Coast, Triple FM and Polyphonic East Coast remade
  for Triune, and 10 of my own). Level matched to Init; never touching Pitch Snap, Scale, Key or Quality. The chosen
  preset is saved with the project; a 0.1.0 project shows "Custom".
- Low (each oscillator): 7 octaves down (about 0.06 to 16 Hz with Keys off); the oscillator then only modulates (out of
  the mix, Level dimmed); its Coarse value shows the speed in Hz and its scope shows about the last 2 seconds.
- Glide (0 to about 2 s; each voice slides from the note it last played) and Drift (slow random pitch wander per
  oscillator and voice, up to about ±20 cents).
- The "M2" tags and dimming are gone. No control added or changed: the 48 controls of 0.1.0. With Low off and Glide and
  Drift at 0 the sound is bit-identical to 0.1.0 (proved by the engine test).
- `check/golden/state-0.2.0.xml` (a project saved by 0.2.0, with a preset chosen) is restored by every later version.
- Engine self-test 802 checks, plugin-layer check 135 checks.
- After the test: Glide Bass's Glide raised from 45% to 65%, so semitone slides can be heard (asked for in the test).

## 0.1.0 — milestone 1 (tested in Logic on both Macs 2026-12-03: works)

- Three oscillators (one saw core each, from COMPLICATOR) with Coarse, Fine, FM depth, Keys, the Wave toggle and the
  crossfader between its pair (Osc 1 Sine-Tri / Ramp-Square, Osc 2 Sine-Square / Tri-Ramp, Osc 3 Sine-Ramp / Pulse-PWM).
- Osc 3 PWM (5-95% from the knob) and the PWM route (Osc 1, Osc 2, envelope, mod wheel; Amount ±100%).
- FM routes (either other oscillator; Linear or through-zero) and Sync routes (restart at the source's new cycle).
- Mixer (three Levels, headroom, no clipping), Volume, envelope (ADSR), Velocity, Env / Drone.
- Voices: Mono or 2-8 (4 on first load); stealing fades over 3 ms; finished voices cost nothing.
- Pitch Snap, Scale (28) and Key on the Coarse offsets; Quality 2x / 4x / 8x heavy (4x on first load).
- The panel in the gold sections look, 680 x 728 units, Zoom 75-200% (saved with the project), four live scopes,
  dimming of controls that do nothing at the moment, milestone-2 controls (Preset menu, Low, Glide, Drift) tagged M2.
- The complete control list (48 controls) is fixed from this version: `check/golden/layout-0.1.0.txt`. A project saved
  by 0.1.0 is stored in `check/golden/state-0.1.0.xml` and restored by every later version's check.
- Engine self-test (298 checks) and plugin-layer check (`TroikaCheck`, 118 checks), auval, pluginval in Actions.
- Tested in Logic on the M4 Mac mini and the Intel Mac: everything in the test list works; no clicks, no crackles;
  Intel CPU about 5-7% for one note, 8-10% for a three-note chord. Details in the README's Test results.
