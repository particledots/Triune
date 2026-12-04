# Triune

An original AU / VST3 instrument for Logic Pro: three analog-style oscillators with wave crossfaders, PWM on the third,
linear FM and hard sync between them, and a built-in mixer. Inspired by the Instruō troika. It is not a copy, contains
no Instruō code or artwork, and is not affiliated with Instruō. The troika is an analog module with no published
firmware; its manual was used only to understand what the controls do.

Status: **milestone 1 (version 0.1.0) finished: tested in Logic on both Macs and works.** Next: milestone 2.

## The panel

The panel is in the "gold sections" look of Anamnesis 0.3.1: black, gold hairline frames grouping the controls, cream knob
caps inside gold range arcs, and blue lamps as the only colour (they mean "on" or "chosen"). Sections: **Preset / Quality**,
**Osc 1**, **Osc 2**, **Osc 3** (tuning, FM depth, Keys, Wave, the crossfader, a live scope), **Routes** (FM, Sync and
PWM between the oscillators), **Mixer** (the three Levels, a scope of the mix, Volume), **Pitch and Voices** and
**Envelope · Amp**.

Gold flow lines show how the sound moves: each oscillator's output line runs straight down through the Routes into its
Level; a route row has a lamp where it crosses another oscillator's line (click it to choose that source, click a lit
lamp to turn the route off) and hops over its own oscillator's line. The Levels run into the mix line, the envelope works
the Amp on it, and the mix runs into Volume.

The panel is 680 x 728 units and opens at 100%. The **Zoom** menu (top right) offers 75%, 100%, 125%, 150% and 200%, and
is saved with the project. The fixed artwork is drawn once into a stored picture; 30 times a second only the four scopes,
the three Coarse values and the crossfader end names are redrawn, and nothing is drawn while the window is closed.

A control that does nothing at the moment is dimmed but still works (so it can be set up in advance): an FM depth with no
FM route, Osc 3's crossfader on the pulse, Osc 3's PWM controls on Sine-Ramp, and the envelope, Velocity and Voices in
Drone. Controls that arrive in milestone 2 are dimmed, switched off and tagged "M2": the Preset menu, Low, Glide, Drift.

## What works (milestone 1)

- **Three oscillators**, each with **Coarse** (±48 semitones), **Fine** (±1 semitone), **FM** depth and **Keys** (on:
  follows the notes; off: stays at MIDI note 48, about 130.8 Hz, plus its Coarse and Fine). Each oscillator is one core
  that makes sine, triangle, ramp and pulse from one phase, so the waveforms keep a fixed relation, as in an analog core.
- **Wave** (the module's toggle) picks the pair the **crossfader** moves between, exactly as in the manual:
  Osc 1: Sine-Tri / Ramp-Square. Osc 2: Sine-Square / Tri-Ramp. Osc 3: Sine-Ramp / Pulse-PWM (on the pulse the
  crossfader does nothing). The crossfade is a straight blend. Switching Wave cross-fades over 4 ms (no click).
- **PWM** (Osc 3): the knob alone keeps the duty cycle between 5% and 95% (always audible); the **PWM route** (Osc 1,
  Osc 2, the envelope or the mod wheel, with an **Amount** of ±100%) can push it all the way.
- **FM routes**: each oscillator can be frequency-modulated by either of the others' waves (as if patched from its
  Waveform Output). **FM type**: Linear (the frequency stops at 0 Hz) or TZ (through-zero: it can pass through zero and
  run backwards; the module does not have this). The depth follows the note, so the tone stays the same up the keyboard.
- **Sync routes**: each oscillator can be hard-synced to either of the others: it restarts every time the source starts
  a new cycle (the moment its ramp jumps back), timed to a fraction of a sample. Routes may form loops; they stay bounded.
- **Mixer**: Level 1, 2, 3 (all three at full still leave headroom; the mix does not clip), then the amp, then **Volume**.
- **Voices**: Mono, or 2 to 8 voices (4 on first load). Mono: last note wins, releasing it goes back to the note still
  held. Poly: a note already sounding plays again on its voice; otherwise a silent voice, else the oldest released one,
  else the oldest held one, which fades out over 3 ms first (no click). Pitch bend ±2 semitones.
- **Envelope · Amp**: A, D, S, R, **Velocity** (how much velocity changes the loudness; 0% = none) and **Env / Drone**
  (Drone: always sounding at the last note, one voice, like the module).
- **Pitch Snap** (Off / Semitones / Steps), **Scale** (Off + the same 28 scales as the other particledots plugins) and
  **Key**, as in COMPLICATOR: they act on each oscillator's Coarse only (Fine is never moved); the small number under
  each Coarse knob shows the offset really played. All Off on first load.
- **Quality** (2x / 4x / 8x heavy, 4x on first load): everything runs at that multiple of the project's sample rate, with
  band-limited waveforms (every jump and corner is smoothed), and is brought back down with one steep filter for all
  voices together. Changing it while playing fades out and in over 4 ms.
- **First load**: three ramps (the manual's detuned voice): Osc 2 is 6 cents sharp, Osc 3 an octave down, all Levels
  at 70%. One note at velocity 100 plays at about -24 dB RMS.
- **Scopes**: each oscillator's wave (of the newest voice; with no note held one voice keeps running silently so the
  scopes always show the waves) and the mix. They record only while the panel is open.

### CPU and the Quality menu

Measured by the engine test on the GitHub Linux machine (busy patch: all three oscillators mixed, FM and sync routes on,
PWM moving), % of one core at 48 kHz, first Actions run of 0.1.0. A voice whose release has finished costs nothing.

| Quality | 1 voice | 4 voices | 8 voices |
|---|---|---|---|
| 2x | 1.3 | 3.4 | 6.3 |
| 4x (default) | 2.2 | 6.0 | 11.3 |
| 8x (heavy) | 4.1 | 11.2 | 20.9 |

Each oscillator computes only the waveforms its Wave and crossfader settings let you hear; the engine test proves the
sound is bit-identical to computing all of them. That halved the cost. The engine test fails the build if 4 voices at
4x go over 8% or 8 voices over 16% on the GitHub machine. On the Intel Mac, Logic showed about 5-7% for one note and
8-10% for a three-note chord (4x).

Aliasing (non-harmonic energy, Osc 1 ramp at note 100, about 2.6 kHz): 2x about -53 dB, 4x about -74 dB, 8x about -88 dB.

## Plan

1. **Milestone 1 (0.1.0)**: repo, build, installer, the real panel, three oscillators with Wave, crossfaders, PWM, the FM,
   Sync and PWM routes, mixer, Voices, envelope, Velocity, Volume, Quality, Pitch Snap / Scale / Key, the complete
   control list. Tested on both Macs.
2. **Milestone 2 (0.2.0)**: factory presets (Init, the manual's three patches, about 10 of my own, level matched; never
   touching Snap, Scale, Key or Quality), Low range per oscillator, Glide, Drift. Tested on the Intel Mac.

How the module maps to the plugin: Coarse / Fine are the same; the 1V/Oct inputs are the notes played; the 1V/Oct Link
toggles become a Keys lamp on each oscillator (with one keyboard, passing Osc 1's input down the chain is the same as
"follows the keys"); the Linear FM inputs and attenuators are the FM routes and FM depth knobs; the Sync inputs are the
Sync routes; the Waveform toggles and crossfaders are the same; PWM and the PWM CV input are PWM and the PWM route;
the Levels and Mix output are the Mixer. Added because a plugin needs them: Voices, the envelope, Velocity, Volume,
Quality, Pitch Snap / Scale / Key, TZ FM.

Decisions where the manual says nothing: the ramp rises; the crossfade is a straight blend; the PWM knob covers 5-95%;
Linear FM is not through-zero and its depth follows the note; Coarse ±48 and Fine ±1 semitones; sync restarts at the
source's new cycle (no 2.5 V threshold); the mix stays clean (no clipping); every waveform is full size.

## Later (ideas, not built unless asked)

- Separate outputs for each oscillator.
- Outside audio (a side chain) into FM, Sync or PWM.
- A mixer drive that clips like the module's unity-gain mix.
- A "three notes" mode after the manual's polyphonic patch (each oscillator plays its own note).
- An oscillator frequency-modulating itself.
- Sustain pedal.

## How it is built and checked

Every push runs the **Build Triune** workflow (GitHub Actions). Nothing is compiled on a Mac at home.

1. **Engine self-test** (Linux): pitch of every oscillator, wave and crossfader position; Coarse, Fine, Keys, bend; all
   ten crossfader ends are the named waveforms; Osc 3's pulse ignores the crossfader and follows PWM and its routes;
   aliasing per waveform and per Quality; sync locks to its source; FM at a whole ratio stays harmonic; 150 random route
   set-ups (loops, both FM types, every quality) stay bounded; voice limits, stealing without clicks, Mono, Drone,
   Velocity; finished voices cost nothing; the first-load sound; switching Wave and Quality while playing does not click;
   heavy random automation; skipping unused waveforms is bit-identical; CPU limits.
2. **Plugin-layer check** (`TroikaCheck`, Linux, no host): the control list against `check/golden/layout-0.1.0.txt`;
   saved projects (this version's, and `check/golden/state-0.1.0.xml`, a project saved by 0.1.0, restored exactly);
   Init; Quality loudness and switching; the panel at every zoom (window size, the title between its ornaments measured
   in the drawn pixels), every text fits and none touches another, no controls overlap, every control is on the panel,
   M2 controls dimmed and off, the right controls dimmed now, route lamps and Zoom menu work, recording stops when the
   panel closes; the stored artwork is used and the live update costs much less than drawing the whole panel; heavy
   automation. The run uploads **panel-pictures**.
3. **macOS build**: AU and VST3, universal (Apple Silicon and Intel), ad-hoc signed, Apple's **auval**, **pluginval**
   (strictness 5, AU and VST3), and the package with the shared installer (checked byte-identical) and INSTALL.txt.

## Reused code (all from particledots repos)

- From **COMPLICATOR** `engine/`: the oscillator core (its Osc A "sawtooth core": sine, triangle, ramp and pulse from one
  phase, polyBLEP / polyBLAMP smoothing, hard sync timed to a fraction of a sample, audio-rate PWM), `Blep.h`, the
  down-filter (`Decimator`) and its click-free Quality switch, the knob smoothing, the Lin / through-zero FM maths, the
  ADSR, the DC filter, Pitch Snap / Scale / Key (`Pitch.h`, `Scales.h`, unchanged) and the Mono note handling. One
  addition to the core: waveforms nobody listens to are not computed.
- From **Anamnesis 0.3.1**: `Style.h` (colours, fonts, lamp; renamed namespace) and the Zoom menu. From **COMPLICATOR
  0.3.1**: the knob, switch and menu controls, the stored-artwork drawing, the check program's structure, the workflow,
  the README / CHANGELOG style, and the shared installer (unchanged).
- New: the voices, the crossfade stage, Osc 3's pulse and PWM route, the route matrix and its panel, the four scopes.

## Folders

| Folder | What it is |
|---|---|
| `engine/` | The audio engine. Plain C++, no plugin code: oscillator core, band-limiting, down-filter, voices, routes, pitch rules, envelope. Reusable for later plugins. |
| `plugin/` | The plugin wrapper: what Logic sees, the list of controls (`Parameters`), and the panel (`PluginEditor`, `Controls`, `Style`, fonts). |
| `check/` | `TroikaCheck`: a console program that tests the plugin layer without a host, and its stored references (`golden/`). |
| `tools/install/` | The same installer as the other particledots plugins (unchanged). |
| `.github/workflows/` | The automatic build. |

## Getting the plugin

1. Open the **Actions** tab of this repo and click the latest **Build Triune** run.
2. At the bottom, under **Artifacts**, download **Triune-macOS** and unzip it (twice: the download is a zip containing
   `Triune-macOS.zip`).
3. Inside the `Triune-macOS` folder are `Triune.component`, `Triune.vst3`, `INSTALL.txt`, `auval.log`, the pluginval logs
   and `Install-Unofficial-Plugin.command`.
4. In Terminal, once, clear the download block: `xattr -dr com.apple.quarantine ~/Downloads/Triune-macOS/*`
   (adjust the path if you unzipped elsewhere).
5. **Easy install (Logic, Audio Unit):** double-click `Install-Unofficial-Plugin.command`. It asks for your Mac password
   once, installs the AU for all users and restarts the AU registrar.
6. Restart Logic. If it was already scanned, Logic Pro > Settings > Plug-In Manager > Reset & Rescan Selection.

Triune is an instrument: on a Software Instrument track it appears under **AU Instruments > particledots > Triune**.
The same package also sits in a private draft release of this repo (only people with access see it).

## Notes

- Built as a universal binary (Apple Silicon and Intel), macOS 11 or newer. Test machines: M4 Mac mini (macOS Tahoe,
  Logic Pro 11.2.2) and an Intel Mac (macOS 12.7.8, Logic Pro 10.7.8).
- Signed ad-hoc only (no Apple Developer account), hence the quarantine step above.
- Fixed identifiers (never to be changed): name in Logic Triune, bundle id `com.particledots.troika`, manufacturer code
  `Pdot` (shared by the particledots plugins), plugin code `Trka` (used by no other particledots plugin), AU type
  instrument (`aumu`). Internal name `Troika`.
- Double-click a knob or crossfader to return it to its default; hold Shift while dragging for finer moves.

## Test results

**Milestone 1 (0.1.0), Actions run 47254211396, tested 2026-12-03 on the M4 Mac mini (macOS Tahoe, Logic Pro 11.2.2) and
the Intel Mac (macOS 12.7.8, Logic Pro 10.7.8): works.**

1. Installs with the shared installer; appears under AU Instruments > particledots > Triune; the panel opens and looks
   like the approved draft.
2. Single notes and three-note chords: three slightly detuned ramps, up to 4 notes.
3. FM route (Osc 2 into Osc 1) with the FM knob: brighter, metallic tone. Sync route (Osc 1 into Osc 2) with Osc 2's
   Coarse: the sync sweep. Osc 3 Pulse-PWM: PWM lights up, hollow to thin. "The cross modulation sounds are crazy."
4. Quality 2x / 4x / 8x while holding a note: no clicks. Each setting sounds slightly different, like changing the sample
   rate (expected: each one has a different amount of aliasing and its own down-filter).
5. Zoom 150%, saved, closed, reopened: same sound, same zoom.
6. Intel Mac, 4-note chord: no crackles. Logic's CPU meter: about 5-7% for one note, 8-10% for a three-note chord. With
   PEDWAR, Continuo, Triune and ChromaVerb together on one track: 40% or less.
7. Also fine: Pitch Snap, Drone, switching waveforms (no artefacts), the mixer Levels and Volume, the envelope.
8. M4 Mac mini: no issues.
