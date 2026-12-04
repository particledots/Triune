# Changelog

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
