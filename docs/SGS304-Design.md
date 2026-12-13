# SGS 304 Design — Quad Sequential Voltage Source

Build-ready design based on the Model 251e specification in the workspace guidelines (`Buchla Modulation Design Spec.md`, Model 251e section) plus owner decisions locked during co-design on 2026-12-11. Items labelled **clone decision** are deliberate choices where sources are silent or sources disagree; implement as written.

## 1. Identity and packaging

- Module spoken name: **SGS 304**. Description field subtitle: "Quad Sequential Voltage Source — four independent 50-stage sequencers with loop markers, in the Buchla 251e manner."
- Plugin slug: `SGS304`. Brand: Warrior Audio Labs. Test build file: `SGS304-mac-arm64.vcvplugin`.
- Package lives in `SGS Buchla-style Modules/SGS304/`. All four sequencers run and output simultaneously; none is a preset bank for another.

## 2. Panel

- Size: **28HP wide (420 px) × standard Rack height (380 px)**.
- Left half (x 0–210): focused editor — Edit Sequence and Edit Stage selectors, selected-sequence editor fields, selected-stage editor fields.
- Right half (x 210–420): Master Tempo multiplier with its CV input, Clock Input, the four per-sequence Run toggles.
- Bottom: two port rows (y=330 and y=358), eight ports each in tab order groups: sequence Start/Stop inputs and Pulse/CV outputs (see §6 for exact assignment).
- Grid for halves: three columns at local x = 35, 105, 175 (right half adds 210), rows y = 48, 100, 152, 204, 256, 308; assign widgets row-major in tab order within each half/zone. Bottom port rows: x = 32 + i×52 for i=0..7.
- Screws: standard four corners. SVG (`res/SGS304.svg`, 420×380): title "SGS 304", subtitle "Quad Sequential Voltage Source", section labels (Edit Sequence/Stage, Selected Sequence, Selected Stage, Master/Clock, Runs, Outputs A–D) and small control labels including A/B/C/D output labels. All text inside panel; artwork secondary.
- Widget creation order is the §4 tab order, independent of coordinates.

## 3. Architecture summary

Four independent sequencers (A–D), each 50 stages, each with its own tempo, progress mode, init delay, Sync Next, Reverse, run toggle, pulse output, and CV output. A shared focused editor edits one selected sequence and one selected stage at a time through standard parameters; all other sequences keep running. Stage data per sequence: interval (with Skip), dotted, triplet, gate length, CV semitones + cents, loop marker (None/Begin/End) with repeat count (1–9 or Always), and End/Cycle selector. Loop Begin/End markers carry runtime counters implementing the documented tennis-match behaviour (§10).

## 4. Tab order (creation order, exact)

Edit Sequence selector, Edit Stage selector.
Selected sequence editor: Tempo, Progress Mode, Init Delay, Sync Next, Reverse.
Selected stage editor: Interval, Dotted, Triplet, Gate Length, Stage CV, Stage Cents, Loop Marker, Loop Repeat Count, End/Cycle.
Master/Clock: Master Tempo Multiplier, Master Tempo CV Attenuverter, Master Tempo CV Input, Clock Input.
Per sequence A, B, C, D: Run toggle, Start Pulse Input, Stop Pulse Input, Pulse Output, CV Output.

Totals: **22 parameters, 10 inputs, 8 outputs** (40 tab stops).

## 5. Parameters (IDs are build contract)

Tab-order parameter IDs: Edit Sequence 0, Edit Stage 1, Tempo 2, Progress Mode 3, Init Delay 4, Sync Next 5, Reverse 6, Interval 7, Dotted 8, Triplet 9, Gate Length 10, Stage CV 11, Stage Cents 12, Loop Marker 13, Loop Repeat Count 14, End/Cycle 15, Master Multiplier 16, Master CV Attenuverter 17, Run A 18, Run B 19, Run C 20, Run D 21. `PARAMS_LEN = 22`.

| Parameter | Widget | Range / labels | Default | Randomize |
|---|---|---|---|---|
| Edit sequence | RoundBlackSnapKnob switch | Sequence A/B/C/D | A | On (editor only) |
| Edit stage | RoundBlackSnapKnob | 1–50 (stored 0–49) | 1 | On (editor only) |
| Tempo (selected seq) | RoundBlackKnob log normalised→6–300 BPM | §7 quantity | 120 BPM | On |
| Progress mode (selected seq) | CKSS/Snap switch | 0 Advance/Backward by Pulse, 1 Jump to Loop Begin, 2 Sample and Hold, 3 Direct CV, 4 Clock Input | 0 | **Off** |
| Init delay (selected seq) | RoundBlackKnob | 0.01–0.99 s | 0.01 s | On |
| Sync next (selected seq) | CKSS switch | Off/On | Off | **Off** |
| Reverse (selected seq) | CKSS switch | Off/On | Off | **Off** |
| Interval (selected stage) | Snap switch | 0 Skip, 1 32nd, 2 16th, 3 Eighth, 4 Quarter, 5 Half, 6 Whole | 4 Quarter | On |
| Dotted / Triplet | CKSS switches | Off/On | Off | **Off** for editor params (custom randomize handles stored stages, §12) |
| Gate length (selected stage) | Snap switch | 0 Transient, 1 Quarter, 2 Half, 3 Three Quarters, 4 Full, 5 None | 0 Transient | On |
| Stage CV (selected stage) | RoundBlackSnapKnob | 0–99 semitones | 0 | On |
| Stage cents | RoundBlackKnob | 0–99 cents | 0 | On |
| Loop marker (selected stage) | CKSS switch | 0 None, 1 Begin, 2 End | 0 None | **Off** |
| Loop repeat count | SnapKnob | 1–9, 10 = Always (displayed "Always") | 1 | **Off** |
| End/Cycle (selected stage) | CKSS switch | 0 None, 1 End, 2 Cycle | 0 None | **Off** |
| Master multiplier | RoundBlackKnob | 0.5×–1.5× (normalised 0–1 linear) | 1× | On |
| Master CV attenuverter | RoundBlackKnob | −1…+1 | +1 | On |
| Run A/B/C/D | CKSS latching toggles | Off/On | Off (stopped) | **Off** |

Names (exact): "Edit sequence", "Edit stage", "Tempo", "Progress mode", "Init delay", "Sync next", "Reverse", "Interval", "Dotted", "Triplet", "Gate length", "Stage CV", "Stage cents", "Loop marker", "Loop repeat count", "End/Cycle", "Master tempo multiplier", "Master tempo CV attenuverter", "Sequence A run", "Sequence B run", "Sequence C run", "Sequence D run".
Tempo quantity name is "Tempo"; master quantity "Master tempo multiplier".

## 6. Ports (IDs are build contract)

Inputs in tab order: Master Tempo CV 0, Clock 1, A Start Pulse 2, A Stop Pulse 3, B Start 4, B Stop 5, C Start 6, C Stop 7, D Start 8, D Stop 9. `INPUTS_LEN = 10`.
Outputs in tab order: A Pulse 0, A CV 1, B Pulse 2, B CV 3, C Pulse 4, C CV 5, D Pulse 6, D CV 7. `OUTPUTS_LEN = 8`.

Names (exact pattern): "Master tempo CV input", "Clock input", "Sequence A start pulse input", "Sequence A stop pulse input", "Sequence A pulse output", "Sequence A CV output", and equivalents for B, C, D.

## 7. Stored data, editor sync, and JSON

- Module JSON: `{ "sequences": [ {tempoBpm, progress, initDelay, syncNext, reverse, stages:[{interval, dotted, triplet, gate, semis, cents, marker, markerCount, endCycle} ×50]} ×4 ] }`. All fields type-checked and clamped on load (tempo 6–300, progress 0–4, initDelay 0.01–0.99, interval 0–6, gate 0–5, semis/cents 0–99, marker 0–2, markerCount 1–10, endCycle 0–2). Run toggles are parameters (Rack patch persistence), not JSON. Loop counters are runtime only (§10), never saved.
- Editor pattern (suite focused-editor): changing Edit Sequence or Edit Stage syncs all editor params from stored data; every sample, editor params are applied back into the selected sequence/stage (sanitised/clamped). Tempo editor param is normalised log 6–300 BPM; stored value is BPM float (also the internal effective-tempo snapshot base).
- Defaults (stored): every sequence tempo 120 BPM, progress 0, init delay 0.01 s, Sync Next Off, Reverse Off; every stage interval Quarter, dotted/triplet Off, gate Transient, semis 0, cents 0, marker None (count 1), End/Cycle None.

## 8. Effective tempo (locked)

- Master multiplier effective: `clamp(multiplierKnob + (masterCvConnected ? masterAtten × clamp(masterCv/10,−1,1) × 0.5 : 0), 0.5, 1.5)`. Display speaks effective × while Master CV is patched.
- Sequence effective BPM snapshot = `clamp(storedTempo(clamped 6–300 after editor apply) × masterEffective, 1, 3000)` (product clamp is a numerical safety bound only; audible range is governed by tempo × multiplier). Tempo quantity display: effective BPM while Master CV is patched, else stored BPM; `setDisplayValue(bpm)` sets the selected sequence's stored tempo (clamped 6–300).
- Stage duration (timer modes): `beats × 60 / effectiveBpm`, beats from interval/dotted/triplet (§11).

## 9. Sequencer runtime (locked definitions)

Per-sequence runtime: `stage` (0–49), `elapsed`, `initPending/initTimer`, clock accumulator, previous edge states for Start/Stop inputs, gate output state, loop counters (§10).

- **Run toggles** are authoritative running states (params 18–21). Toggling Off→On starts the sequence: if it was stopped fresh/reset, stage timer begins at the current stage with Init Delay applied (§9 Init Delay below); toggling On→Off freezes elapsed/stage. End/Cycle End (§11) sets that sequence's Run toggle param to Off.
- **Init Delay:** applies when a sequence starts from stopped via Run toggle or a Start pulse, and when Sync Next resets it (§10). During the delay the sequence holds its start stage CV with gate Off, then begins timing. It does not reapply on loop/cycle jumps.
- **Progress modes** (per sequence, §5):
  - *Advance/Backward by Pulse (default):* timer advances in the play direction (Reverse flips direction). Start pulse edge: move one stage in index-up direction (wrap), reset elapsed, fire new stage. Stop pulse edge: move one stage in index-down direction (wrap), reset elapsed, fire new stage. (Pulse moves are by index, independent of Reverse, per the documented scheme names.)
  - *Jump to Loop Begin:* timer as above; Start edge moves index-up one; Stop edge jumps to the next Begin-marked stage strictly after current (wrapping); if none, stage 0.
  - *Sample and Hold Stage Select:* timer as above; Start edge samples the Stop CV input zone (`clamp(floor(clamp(v,0,10)/10×50),0,49)`) and jumps there immediately.
  - *Direct CV Stage Select:* while Stop CV is connected and Start input level <1 V, the stage is forced to the Stop CV zone every sample (jump + elapsed reset on change; on timer completion of the addressed stage, repeat it with gate re-fired). While Start level ≥1 V, selection is inhibited (timer advances normally). Unpatched Stop CV: timer advances normally.
  - *Clock Input:* Start/Stop pulses ignored. Timer durations are replaced by clock-pulse accumulation: each Clock rising edge adds 1 beat; a stage completes when accumulated beats ≥ its interval beats (interval 0 stages bypass instantly, §11). Gate fractions use accumulated fraction as progress.
- **Sync Next:** when a sequence with Sync Next On completes stage 49 moving forward to stage 0 (by timer, pulse-up, or clock), the following sequence (A→B→C→D→A) is reset: stage 0, elapsed 0, loop counters reinitialised, gate fired for stage 0 if running, Init Delay pending if running. If the follower is stopped, only its position/counters reset.

## 10. Loop marker engine (locked algorithm)

Runtime counter arrays per sequence: `endRemain[i]`, `beginRemain[i]`, initialised from stored marker counts (10 = Always → treat as infinite, never decrements). Reset/load/start-from-reset reinitialises counters. One marker per stage maximum (switch-enforced).

- **Enforcement point:** when sequential/timer/pulse/clock movement *arrives* at a stage carrying an End marker (not when a jump lands on it, and not for skipped stages, §11):
  1. If `endRemain` is infinite or > 0: decrement if finite. Choose target = nearest stage **below** the End index (scanning downward, no wrap) whose marker is Begin with `beginRemain > 0` (or Always); if none, target = 0. If target ≠ current stage: reinstate counters for all markers with index in (target, endIndex) to their stored counts (the backward-jump reinstatement rule); if the target is a Begin marker, decrement its finite `beginRemain` after choosing it; move to target (elapsed 0, fire gate/CV for target stage) and stop this advance. If target == current stage (End at stage 0 with fallback 0), stay, do not re-enforce this sample.
  2. If `endRemain == 0`: pass through normally.
- **Begin markers** crossed during normal play do not decrement; only landing on them via an End jump consumes a count. This produces the documented behaviour: finite Ends open after their counts, finite Begins go dormant after their returns, later backward jumps reinstate spent markers in their path, Always markers persist, and multiple markers bounce session-style until counts expire.
- Reverse play uses the same index-based enforcement (documented unusual interactions are preserved as emergent behaviour, not special-cased).

## 11. Stage timing, gates, CV, End/Cycle (locked)

- Interval beats: Skip 0, 32nd 0.125, 16th 0.25, Eighth 0.5, Quarter 1, Half 2, Whole 4. Duration multiplier: ×1.5 if Dotted, ×2/3 if Triplet, both multiply when both on.
- **Skip stages** (interval 0) are bypassed: sequential advance loops past them instantly (max 50 iterations per sample; if all stages skip, the sequence holds stage 0 with gate Off and CV of stage 0). Skipped stages fire no gate and do not enforce loop markers.
- **Gate output** on entering a non-skip stage: Transient → 1 ms pulse at 10 V; Quarter/Half/Three Quarters/Full → 10 V for that fraction of the stage duration from entry (progress-based in Clock mode), then 0 V; None → 0 V.
- **CV output:** `(semis + cents/100) / 12` volts (Rack 1 V/octave), held for the stage duration, stepping on advance. Range 0–8.325 V.
- **End/Cycle completion:** when a non-skip stage's duration completes: End → set this sequence's Run toggle Off, hold that stage's CV, gate Off, no advance. Cycle → jump to the first stage in the play direction (0 forward, 49 reverse) and continue (loop markers on the landing stage do not enforce on landing, §10). Precedence: loop-marker enforcement happens on *arrival* at the next stage; End/Cycle happens on *completion* of the current stage, before computing the next arrival.

## 12. Defaults, Reset, Randomize (locked)

- §7 defaults apply to stored data; Run toggles Off; Edit Sequence A, Edit Stage 1; Master ×1, attenuverter +1.
- `onReset`: Rack restores parameters; module additionally resets all stored sequences/stages to §7 defaults, clears runtime (stages 0, elapsed 0, init pending cleared, counters reinitialised, clock accumulator cleared, edge histories cleared), gate outputs Off, CV outputs at stage 0 values (0 V by default).
- `onRandomize` (custom): randomize stored data for **all** sequences — tempo log-uniform 6–300 BPM, init delay 0.01–0.09 s (small values to keep the module usable), stage semis uniform 0–36, cents uniform 0–99 with 50% probability of 0, intervals weighted (Quarter most likely), gate lengths uniform among Transient/Quarter/Half/Full, dotted/triplet each 20%, loop markers: ~8% Begin and ~8% End per stage (marker stage chooses at most one kind), marker counts 1–9 weighted low, End/Cycle mostly None (5% Cycle). Then base `Module::onRandomize` runs for editor/global continuous parameters. Progress Mode, Sync Next, Reverse, Dotted/Triplet editor switches, Loop Marker/Count/EndCycle editor switches, and Run toggles have `randomizeEnabled=false` so base randomization cannot fight the stored-data pass; editor resyncs afterwards. Master multiplier/attenuator randomize via base.

## 13. Factory presets (four, locked set)

Files in `presets/SGS304/*.vcvpreset` (params + full `sequences` data). Run toggles Off in all presets. Common defaults per §7 unless stated.

| Preset | Content |
|---|---|
| Blank | All §7 defaults (reference clean state) |
| Canon | All sequences: stages 1–16 melody semis [0,4,7,12,11,7,4,2,0,4,7,12,16,12,7,4], Quarter intervals, Transient gates, Pulse via gate length; tempos A120 B126 C132 D138 BPM; stages 17–50 defaults |
| Loop Markers | Sequence A only configured: 16-stage melody, Begin at stage 5 count 2, End at stage 12 count 3, tempo 120; B–D defaults |
| Clocked | Sequence A: Progress = Clock Input, 16-stage Quarter melody as Canon; B–D defaults |

## 14. Package file structure and verification (build contract)

```
SGS304/
  Makefile
  plugin.json               (slug SGS304, name "SGS 304", brand Warrior Audio Labs, version 2.0.0, GPL-3.0-or-later)
  src/plugin.cpp
  src/SGS304.cpp            (module + widget per §§2–12)
  src/QuadSequencer.hpp     (Rack-free sequence/loop-marker/progress logic)
  res/SGS304.svg            (420×380 panel per §2)
  presets/SGS304/*.vcvpreset (four files per §13)
```

Per `docs/Build-Checklist.md`, plus SGS 304-specific tests (standalone harness against `QuadSequencer.hpp`):

1. Timing: Quarter at 120 BPM advances every 500 ms ±1 sample; Dotted Quarter 750 ms; Triplet Quarter ≈333 ms; Skip stages bypass with no gate.
2. Gates: each Gate Length fraction measured at stage entry; Transient is a single 1 ms pulse; None stays silent.
3. CV: stage semis 69 cents 50 → 5.7917 V ±0.001.
4. Loop trace: single Begin(5,count2)/End(12,count3) sequence produces the §10 index trace (arrive 12 → jump 5 twice consuming Begin, third arrival falls through to earlier/no Begin per counters, then passes 12 after 3 enforcements) — assert the full index sequence from the harness.
5. Progress modes: bA Start/Stop edge moves; JA Stop lands on next Begin; SH samples zone on Start edge; Direct holds/repeats addressed stage and inhibits while Start high; Clock advances only on clock edges by interval beats.
6. End/Cycle: End stage completion clears the Run toggle param and holds CV; Cycle jumps to first-in-direction.
7. Sync Next: A wrapping 49→0 resets B stage/elapsed/counters (observed via B index trace).
8. Persistence: JSON round-trip of all sequences; corrupt values (progress 99, markerCount 0, semis −5) clamp to §7 ranges.
9. Static: 22 params / 10 inputs / 8 outputs once each in §4 order; no duplicates; widgets inside 420×380.
10. Compile clean + `-Wall -Wextra` syntax clean. Owner VoiceOver/ear test at build-cycle end.

## 15. Clone decisions and deviations summary

- Tempo range 6–300 BPM chosen from the detailed documentation over the 10–250 BPM summary (locked).
- Loop-marker counter algorithm (§10) is a precise clone formalisation of the documented behaviour; hardware internals are unpublished.
- Clock Input replaces hardware MIDI clock mode (§9); no BPM-counting switch on this module (stage timing is by counted beats in Clock mode).
- Init Delay application rules (§9) formalise the documented exemptions.
- No interpolation between stage CVs (251e behaviour is stepped); pitch conversion is Rack 1 V/octave per global decision, stored as semitones+cents.

## 16. Acceptance criteria

Complete when implemented exactly as above, Build Checklist Gates 1–8 pass (including §14 tests), the four presets load and fully determine the documented sounds, packaging/installation is hash-verified on go-ahead, and the plain-English completion report is delivered with owner runtime testing pending at build-cycle end.
