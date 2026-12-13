#include "plugin.hpp"
#include "QuadSequencer.hpp"
#include <algorithm>
#include <array>
#include <cmath>

static inline float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
static inline float sanitizef(float v) { return std::isfinite(v) ? v : 0.f; }
static inline float clamp01(float v) { return v < 0.f ? 0.f : (v > 1.f ? 1.f : v); }

static const char* NOTE_NAMES[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

struct Stage304 {
	int interval = 4; // Quarter
	bool dotted = false;
	bool triplet = false;
	int gate = 0;     // Transient
	int semis = 0;
	int cents = 0;
	int marker = 0;   // 0 None, 1 Begin, 2 End
	int markerCount = 1;
	int endCycle = 0; // 0 None, 1 End, 2 Cycle
};

struct SeqData {
	float tempoBpm = 120.f;
	int progress = 0;
	float initDelay = 0.01f;
	bool syncNext = false;
	bool reverse = false;
	Stage304 stages[50];
};

struct SeqRuntime {
	int stage = 0;
	float elapsed = 0.f;
	float clockAccum = 0.f;
	bool hasStarted = false;
	bool active = false; // entered the current stage (post init delay)
	bool initPending = false;
	float initTimer = 0.f;
	bool prevRun = false;
	bool prevStart = false;
	bool prevStop = false;
	LoopMarkerState loops;
	dsp::PulseGenerator gatePulse;
	float effBpm = 120.f;
};

struct SGS304 : Module {
	enum ParamId {
		EDIT_SEQ, EDIT_STAGE,
		TEMPO, PROGRESS, INIT_DELAY, SYNC_NEXT, REVERSE,
		INTERVAL, DOTTED, TRIPLET, GATE_LEN, STAGE_CV, STAGE_CENTS, LOOP_MARKER, LOOP_COUNT, END_CYCLE,
		MASTER_MULT, MASTER_ATTEN,
		RUN_A, RUN_B, RUN_C, RUN_D,
		PARAMS_LEN
	};
	enum InputId {
		MASTER_CV, CLOCK_IN,
		A_START, A_STOP, B_START, B_STOP, C_START, C_STOP, D_START, D_STOP,
		INPUTS_LEN
	};
	enum OutputId { A_PULSE, A_CV, B_PULSE, B_CV, C_PULSE, C_CV, D_PULSE, D_CV, OUTPUTS_LEN };
	enum LightId { LIGHTS_LEN };

	SeqData seqs[4];
	SeqRuntime rt[4];
	int lastEditSeq = -1;
	int lastEditStage = -1;
	bool prevClock = false;
	float masterEff = 1.f;

	int intParam(int id, int lo, int hi) {
		return clamp((int)std::round(sanitizef(params[id].getValue())), lo, hi);
	}
	float floatParam(int id, float lo, float hi) {
		return clampf(sanitizef(params[id].getValue()), lo, hi);
	}
	bool switchOn(int id) { return sanitizef(params[id].getValue()) > 0.5f; }
	int editSeq() { return intParam(EDIT_SEQ, 0, 3); }
	int editStage() { return intParam(EDIT_STAGE, 0, 49); }
	static int runParam(int seq) { return RUN_A + seq; }
	static int startInput(int seq) { return A_START + seq * 2; }
	static int stopInput(int seq) { return A_STOP + seq * 2; }

	struct TempoQuantity : ParamQuantity {
		float baseBpm() {
			float v = clampf(sanitizef(getValue()), 0.f, 1.f);
			return 6.f * std::pow(50.f, v);
		}
		float effBpm() {
			auto* m = dynamic_cast<SGS304*>(module);
			if (m && m->inputs[MASTER_CV].isConnected())
				return clampf(baseBpm() * m->masterEff, 1.f, 3000.f);
			return baseBpm();
		}
		std::string getDisplayValueString() override { return string::f("%.3g BPM", (double)effBpm()); }
		float getDisplayValue() override { return effBpm(); }
		void setDisplayValue(float bpm) override {
			float b = clampf(sanitizef(bpm), 6.f, 300.f);
			setValue(clampf(std::log(b / 6.f) / std::log(50.f), 0.f, 1.f));
		}
	};

	struct MasterQuantity : ParamQuantity {
		float baseMult() {
			float v = clampf(sanitizef(getValue()), 0.f, 1.f);
			return 0.5f + v;
		}
		float effMult() {
			auto* m = dynamic_cast<SGS304*>(module);
			if (m && m->inputs[MASTER_CV].isConnected())
				return m->masterEff;
			return baseMult();
		}
		std::string getDisplayValueString() override { return string::f("x%.3g", (double)effMult()); }
		float getDisplayValue() override { return effMult(); }
		void setDisplayValue(float mult) override {
			setValue(clampf(sanitizef(mult) - 0.5f, 0.f, 1.f));
		}
	};

	struct StageCvQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			int semis = clamp((int)std::round(sanitizef(getValue())), 0, 99);
			auto* m = dynamic_cast<SGS304*>(module);
			int cents = m ? clamp((int)std::round(sanitizef(m->params[STAGE_CENTS].getValue())), 0, 99) : 0;
			int nn = ((semis % 12) + 12) % 12;
			int oct = (int)std::floor((float)semis / 12.f) - 1;
			if (cents == 0)
				return string::f("%s%d (%d semitones)", NOTE_NAMES[nn], oct, semis);
			return string::f("%s%d %+d cents (%d semitones)", NOTE_NAMES[nn], oct, cents, semis);
		}
	};

	struct LoopCountQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			int v = clamp((int)std::round(sanitizef(getValue())), 0, 9);
			if (v >= 9)
				return "Always";
			return string::f("%d", v + 1);
		}
		float getDisplayValue() override {
			return (float)(clamp((int)std::round(sanitizef(getValue())), 0, 9) + 1);
		}
		void setDisplayValue(float v) override {
			setValue(clampf(std::round(sanitizef(v)) - 1.f, 0.f, 9.f));
		}
	};

	void resetSeqData() {
		for (auto& s : seqs)
			s = SeqData();
	}
	void initCounters(int seq) {
		int markers[50], counts[50];
		for (int i = 0; i < 50; i++) {
			markers[i] = seqs[seq].stages[i].marker;
			counts[i] = seqs[seq].stages[i].markerCount;
		}
		rt[seq].loops.init(markers, counts);
	}
	void resetRuntime(int seq) {
		rt[seq].stage = 0;
		rt[seq].elapsed = 0.f;
		rt[seq].clockAccum = 0.f;
		rt[seq].hasStarted = false;
		rt[seq].active = false;
		rt[seq].initPending = false;
		rt[seq].initTimer = 0.f;
		rt[seq].prevStart = false;
		rt[seq].prevStop = false;
		rt[seq].gatePulse.reset();
		initCounters(seq);
	}

	SGS304() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		resetSeqData();
		for (int i = 0; i < 4; i++)
			resetRuntime(i);

		configSwitch(EDIT_SEQ, 0.f, 3.f, 0.f, "Edit sequence", {"Sequence A", "Sequence B", "Sequence C", "Sequence D"});
		configParam(EDIT_STAGE, 0.f, 49.f, 0.f, "Edit stage");
		if (auto* pq = getParamQuantity(EDIT_STAGE)) { pq->snapEnabled = true; pq->displayOffset = 1.f; }
		configParam<TempoQuantity>(TEMPO, 0.f, 1.f, 0.7646f, "Selected sequence tempo");
		configSwitch(PROGRESS, 0.f, 4.f, 0.f, "Selected sequence progress mode", {"Advance and Backward by Pulse", "Jump to Loop Begin", "Sample and Hold Stage Select", "Direct CV Stage Select", "Clock Input"});
		configParam(INIT_DELAY, 0.01f, 0.99f, 0.01f, "Selected sequence init delay", " s");
		configSwitch(SYNC_NEXT, 0.f, 1.f, 0.f, "Selected sequence sync next", {"Off", "On"});
		configSwitch(REVERSE, 0.f, 1.f, 0.f, "Selected sequence reverse", {"Off", "On"});
		paramQuantities[PROGRESS]->randomizeEnabled = false;
		paramQuantities[SYNC_NEXT]->randomizeEnabled = false;
		paramQuantities[REVERSE]->randomizeEnabled = false;

		configSwitch(INTERVAL, 0.f, 6.f, 4.f, "Selected stage interval", {"Skip", "32nd note", "16th note", "Eighth note", "Quarter note", "Half note", "Whole note"});
		configSwitch(DOTTED, 0.f, 1.f, 0.f, "Selected stage dotted", {"Off", "On"});
		configSwitch(TRIPLET, 0.f, 1.f, 0.f, "Selected stage triplet", {"Off", "On"});
		configSwitch(GATE_LEN, 0.f, 5.f, 0.f, "Selected stage gate length", {"Transient", "Quarter", "Half", "Three Quarters", "Full", "None"});
		configParam<StageCvQuantity>(STAGE_CV, 0.f, 99.f, 0.f, "Selected stage CV");
		getParamQuantity(STAGE_CV)->snapEnabled = true;
		configParam(STAGE_CENTS, 0.f, 99.f, 0.f, "Selected stage cents", " cents");
		getParamQuantity(STAGE_CENTS)->snapEnabled = true;
		configSwitch(LOOP_MARKER, 0.f, 2.f, 0.f, "Loop marker", {"None", "Begin", "End"});
		configParam<LoopCountQuantity>(LOOP_COUNT, 0.f, 9.f, 0.f, "Loop repeat count");
		getParamQuantity(LOOP_COUNT)->snapEnabled = true;
		configSwitch(END_CYCLE, 0.f, 2.f, 0.f, "End/Cycle", {"None", "End", "Cycle"});
		paramQuantities[DOTTED]->randomizeEnabled = false;
		paramQuantities[TRIPLET]->randomizeEnabled = false;
		paramQuantities[LOOP_MARKER]->randomizeEnabled = false;
		paramQuantities[LOOP_COUNT]->randomizeEnabled = false;
		paramQuantities[END_CYCLE]->randomizeEnabled = false;

		configParam<MasterQuantity>(MASTER_MULT, 0.f, 1.f, 0.5f, "Master tempo multiplier");
		configParam(MASTER_ATTEN, -1.f, 1.f, 1.f, "Master tempo CV attenuverter", "%", -100.f, 100.f);

		const char* seqLetters[4] = {"A", "B", "C", "D"};
		for (int i = 0; i < 4; i++) {
			configSwitch(runParam(i), 0.f, 1.f, 0.f, string::f("Sequence %s run", seqLetters[i]), {"Off", "On"});
			paramQuantities[runParam(i)]->randomizeEnabled = false;
		}

		configInput(MASTER_CV, "Master tempo CV input");
		configInput(CLOCK_IN, "Clock input");
		for (int i = 0; i < 4; i++) {
			configInput(startInput(i), string::f("Sequence %s start pulse input", seqLetters[i]));
			configInput(stopInput(i), string::f("Sequence %s stop pulse input", seqLetters[i]));
			configOutput(i * 2 + 0, string::f("Sequence %s pulse output", seqLetters[i]));
			configOutput(i * 2 + 1, string::f("Sequence %s CV output", seqLetters[i]));
		}
	}

	void syncEditor() {
		int sq = editSeq();
		int st = editStage();
		const SeqData& d = seqs[sq];
		float bpm = clampf(d.tempoBpm, 6.f, 300.f);
		params[TEMPO].setValue(clampf(std::log(bpm / 6.f) / std::log(50.f), 0.f, 1.f));
		params[PROGRESS].setValue((float)d.progress);
		params[INIT_DELAY].setValue(d.initDelay);
		params[SYNC_NEXT].setValue(d.syncNext ? 1.f : 0.f);
		params[REVERSE].setValue(d.reverse ? 1.f : 0.f);
		const Stage304& s = d.stages[st];
		params[INTERVAL].setValue((float)s.interval);
		params[DOTTED].setValue(s.dotted ? 1.f : 0.f);
		params[TRIPLET].setValue(s.triplet ? 1.f : 0.f);
		params[GATE_LEN].setValue((float)s.gate);
		params[STAGE_CV].setValue((float)s.semis);
		params[STAGE_CENTS].setValue((float)s.cents);
		params[LOOP_MARKER].setValue((float)s.marker);
		params[LOOP_COUNT].setValue((float)(clamp(s.markerCount, 1, 10) - 1));
		params[END_CYCLE].setValue((float)s.endCycle);
		lastEditSeq = sq;
		lastEditStage = st;
	}

	void applyEditor() {
		int sq = editSeq();
		int st = editStage();
		SeqData& d = seqs[sq];
		float v = clampf(sanitizef(params[TEMPO].getValue()), 0.f, 1.f);
		d.tempoBpm = clampf(6.f * std::pow(50.f, v), 6.f, 300.f);
		d.progress = intParam(PROGRESS, 0, 4);
		d.initDelay = floatParam(INIT_DELAY, 0.01f, 0.99f);
		d.syncNext = switchOn(SYNC_NEXT);
		d.reverse = switchOn(REVERSE);
		Stage304& s = d.stages[st];
		s.interval = intParam(INTERVAL, 0, 6);
		s.dotted = switchOn(DOTTED);
		s.triplet = switchOn(TRIPLET);
		s.gate = intParam(GATE_LEN, 0, 5);
		s.semis = intParam(STAGE_CV, 0, 99);
		s.cents = intParam(STAGE_CENTS, 0, 99);
		s.marker = intParam(LOOP_MARKER, 0, 2);
		s.markerCount = intParam(LOOP_COUNT, 0, 9) + 1;
		s.endCycle = intParam(END_CYCLE, 0, 2);
	}

	void onReset(const Module::ResetEvent& e) override {
		Module::onReset(e);
		resetSeqData();
		for (int i = 0; i < 4; i++) {
			resetRuntime(i);
			rt[i].prevRun = false;
		}
		prevClock = false;
		lastEditSeq = -1;
		lastEditStage = -1;
		syncEditor();
	}

	float stageBeats(const Stage304& s) {
		float b = intervalBeats(s.interval);
		if (s.dotted)
			b *= 1.5f;
		if (s.triplet)
			b *= (2.f / 3.f);
		return b;
	}

	int nextNonSkip(int from, int dir) {
		int cand = from;
		for (int k = 0; k < 50; k++) {
			cand = wrapStage(cand + dir);
			// caller supplies candidate stage data via seqs; checked by caller loop instead
			(void)cand;
			break;
		}
		return cand;
	}

	void setupGate(int seq) {
		const Stage304& st = seqs[seq].stages[rt[seq].stage];
		if (st.gate == 0)
			rt[seq].gatePulse.trigger(0.001f);
	}

	// Enter a stage (non-skip assumed by callers except initial stage,
	// which may be skip: then gate stays off and timing advances it).
	void enterStage(int seq, int idx, bool enforceMarker) {
		SeqRuntime& r = rt[seq];
		r.stage = clamp(idx, 0, 49);
		r.elapsed = 0.f;
		r.clockAccum = 0.f;
		r.active = true;
		setupGate(seq);
		if (!enforceMarker)
			return;
		const Stage304& st = seqs[seq].stages[r.stage];
		if (st.marker != 2 || st.interval == 0)
			return;
		int markers[50];
		for (int i = 0; i < 50; i++)
			markers[i] = seqs[seq].stages[i].marker;
		int target = r.loops.enforceEnd(r.stage, markers);
		if (target >= 0 && target != r.stage) {
			r.stage = target;
			r.elapsed = 0.f;
			r.clockAccum = 0.f;
			setupGate(seq);
		}
	}

	// Sequential advance one step in the play direction, skipping
	// zero-interval stages. Returns false if every stage skips.
	bool advanceSequential(int seq) {
		SeqRuntime& r = rt[seq];
		int dir = seqs[seq].reverse ? -1 : 1;
		int cand = r.stage;
		bool wrappedForward = false;
		for (int k = 0; k < 50; k++) {
			int nxt = cand + dir;
			if (nxt > 49) { nxt = 0; if (dir > 0) wrappedForward = true; }
			if (nxt < 0) nxt = 49;
			cand = nxt;
			if (seqs[seq].stages[cand].interval != 0) {
				enterStage(seq, cand, true);
				if (wrappedForward && seqs[seq].syncNext) {
					int fol = (seq + 1) % 4;
					resetRuntime(fol);
					rt[fol].prevRun = switchOn(runParam(fol));
					if (switchOn(runParam(fol))) {
						rt[fol].initPending = true;
						rt[fol].initTimer = 0.f;
					}
				}
				return true;
			}
		}
		// All stages skip: hold stage 0 with no gate.
		r.stage = 0;
		r.elapsed = 0.f;
		r.active = true;
		return false;
	}

	void moveToStage(int seq, int idx) {
		// Pulse/direct jumps land with marker enforcement.
		int target = clamp(idx, 0, 49);
		if (seqs[seq].stages[target].interval == 0) {
			// Land on next non-skip forward from target.
			for (int k = 0; k < 50; k++) {
				target = wrapStage(target + 1);
				if (seqs[seq].stages[target].interval != 0)
					break;
			}
		}
		enterStage(seq, target, true);
	}

	void completeStage(int seq) {
		SeqRuntime& r = rt[seq];
		const Stage304& st = seqs[seq].stages[r.stage];
		if (st.endCycle == 1) {
			params[runParam(seq)].setValue(0.f);
			r.prevRun = false;
			r.elapsed = 0.f;
			r.clockAccum = 0.f;
			return;
		}
		if (st.endCycle == 2) {
			int first = seqs[seq].reverse ? 49 : 0;
			// Cycle landing does not enforce markers (design §11).
			if (seqs[seq].stages[first].interval == 0) {
				advanceSequential(seq);
			} else {
				enterStage(seq, first, false);
			}
			return;
		}
		advanceSequential(seq);
	}

	void startSequence(int seq) {
		SeqRuntime& r = rt[seq];
		if (!r.hasStarted) {
			r.hasStarted = true;
			r.stage = 0;
			r.elapsed = 0.f;
			r.clockAccum = 0.f;
			initCounters(seq);
			r.initTimer = 0.f;
			r.initPending = seqs[seq].initDelay > 0.0101f;
			r.active = false;
			if (!r.initPending) {
				if (seqs[seq].stages[0].interval == 0) {
					advanceSequential(seq);
				} else {
					enterStage(seq, 0, false);
				}
			}
		} else {
			r.active = true;
		}
	}

	void process(const ProcessArgs& args) override {
		float dt = sanitizef(args.sampleTime);
		if (dt < 0.f)
			dt = 0.f;

		if (editSeq() != lastEditSeq || editStage() != lastEditStage)
			syncEditor();
		else
			applyEditor();

		// Master effective multiplier.
		{
			float base = 0.5f + clamp01(sanitizef(params[MASTER_MULT].getValue()));
			float eff = base;
			if (inputs[MASTER_CV].isConnected()) {
				float att = clampf(sanitizef(params[MASTER_ATTEN].getValue()), -1.f, 1.f);
				eff = clampf(base + att * clampf(sanitizef(inputs[MASTER_CV].getVoltage()), -10.f, 10.f) / 10.f * 0.5f, 0.5f, 1.5f);
			}
			masterEff = eff;
		}

		bool clockGateNow = sanitizef(inputs[CLOCK_IN].getVoltage()) >= 1.f;
		bool clockEdge = clockGateNow && !prevClock;
		prevClock = clockGateNow;

		for (int seq = 0; seq < 4; seq++) {
			SeqRuntime& r = rt[seq];
			SeqData& d = seqs[seq];
			r.effBpm = clampf(d.tempoBpm * masterEff, 1.f, 3000.f);

			bool runOn = switchOn(runParam(seq));
			if (runOn && !r.prevRun)
				startSequence(seq);
			r.prevRun = runOn;
			if (!runOn) {
				// Frozen: gate off, CV holds current stage (below).
				outputs[seq * 2 + 0].setVoltage(0.f);
				r.gatePulse.reset();
				const Stage304& st0 = d.stages[r.stage];
				float volts0 = ((float)st0.semis + (float)st0.cents / 100.f) / 12.f;
				outputs[seq * 2 + 1].setVoltage(clampf(volts0, 0.f, 10.f));
				continue;
			}

			// Init delay before first entry.
			if (r.initPending) {
				r.initTimer += dt;
				if (r.initTimer >= d.initDelay) {
					r.initPending = false;
					if (d.stages[0].interval == 0)
						advanceSequential(seq);
					else
						enterStage(seq, 0, false);
				}
				const Stage304& st0 = d.stages[r.stage];
				outputs[seq * 2 + 0].setVoltage(0.f);
				outputs[seq * 2 + 1].setVoltage(clampf(((float)st0.semis + (float)st0.cents / 100.f) / 12.f, 0.f, 10.f));
				continue;
			}
			if (!r.hasStarted)
				startSequence(seq);

			const Stage304& st = d.stages[r.stage];
			float beats = stageBeats(st);
			bool startGateIn = sanitizef(inputs[startInput(seq)].getVoltage()) >= 1.f;
			bool stopGateIn = sanitizef(inputs[stopInput(seq)].getVoltage()) >= 1.f;
			bool startEdge = startGateIn && !r.prevStart;
			bool stopEdge = stopGateIn && !r.prevStop;
			r.prevStart = startGateIn;
			r.prevStop = stopGateIn;

			bool completed = false;
			float durationSec = 0.f;
			float progress = 0.f;

			if (d.progress == 4) {
				// Clock Input mode: counted beats.
				if (clockEdge)
					r.clockAccum += 1.f;
				if (beats <= 0.f)
					completed = true;
				else if (r.clockAccum >= beats)
					completed = true;
				progress = beats > 0.f ? clampf(r.clockAccum / beats, 0.f, 1.f) : 1.f;
			} else {
				durationSec = (r.effBpm > 0.f) ? beats * 60.f / r.effBpm : 0.f;
				// Direct CV selection (before timer advance).
				if (d.progress == 3 && inputs[stopInput(seq)].isConnected() && !startGateIn) {
					float v = clampf(sanitizef(inputs[stopInput(seq)].getVoltage()), 0.f, 10.f);
					int desired = clamp((int)std::floor(v / 10.f * 50.f), 0, 49);
					if (desired != r.stage && d.stages[desired].interval != 0)
						enterStage(seq, desired, true);
				}
				bool frozen = (d.progress == 3 && inputs[stopInput(seq)].isConnected() && !startGateIn);
				if (!frozen)
					r.elapsed += dt;
				progress = durationSec > 0.f ? clampf(r.elapsed / durationSec, 0.f, 1.f) : 1.f;
				completed = beats > 0.f && r.elapsed >= durationSec;
				if (beats <= 0.f)
					completed = true;

				// Pulse-driven moves.
				if (d.progress == 0) {
					if (startEdge) {
						int cand = wrapStage(r.stage + 1);
						moveToStage(seq, cand);
						completed = false;
					} else if (stopEdge) {
						int cand = wrapStage(r.stage - 1);
						moveToStage(seq, cand);
						completed = false;
					}
				} else if (d.progress == 1) {
					if (startEdge) {
						moveToStage(seq, wrapStage(r.stage + 1));
						completed = false;
					} else if (stopEdge) {
						int markers[50];
						for (int i = 0; i < 50; i++)
							markers[i] = d.stages[i].marker;
						moveToStage(seq, findNextBegin(r.stage, markers));
						completed = false;
					}
				} else if (d.progress == 2) {
					if (startEdge && inputs[stopInput(seq)].isConnected()) {
						float v = clampf(sanitizef(inputs[stopInput(seq)].getVoltage()), 0.f, 10.f);
						int desired = clamp((int)std::floor(v / 10.f * 50.f), 0, 49);
						moveToStage(seq, desired);
						completed = false;
					}
				}
			}

			if (completed) {
				if (d.progress == 3 && inputs[stopInput(seq)].isConnected() && !startGateIn) {
					// Direct repeat of the addressed stage, unless End/Cycle applies.
					if (st.endCycle == 1) {
						completeStage(seq);
					} else if (st.endCycle == 2) {
						completeStage(seq);
					} else {
						enterStage(seq, r.stage, true);
					}
				} else {
					completeStage(seq);
				}
				progress = 0.f;
			}

			// Gate and CV outputs for the (possibly new) current stage.
			const Stage304& cur = d.stages[r.stage];
			float gateFrac = 0.f;
			switch (cur.gate) {
				case 0: gateFrac = 0.f; break; // Transient handled by pulse generator
				case 1: gateFrac = 0.25f; break;
				case 2: gateFrac = 0.5f; break;
				case 3: gateFrac = 0.75f; break;
				case 4: gateFrac = 1.f; break;
				default: gateFrac = 0.f; break;
			}
			bool gateHigh = false;
			if (cur.gate == 0)
				gateHigh = r.gatePulse.process(dt);
			else if (cur.gate != 5)
				gateHigh = progress < gateFrac;
			outputs[seq * 2 + 0].setVoltage(gateHigh ? 10.f : 0.f);
			float volts = ((float)cur.semis + (float)cur.cents / 100.f) / 12.f;
			outputs[seq * 2 + 1].setVoltage(clampf(volts, 0.f, 10.f));
		}
	}

	json_t* dataToJson() override {
		json_t* rootJ = json_object();
		json_t* seqsJ = json_array();
		for (int s = 0; s < 4; s++) {
			json_t* sj = json_object();
			json_object_set_new(sj, "tempoBpm", json_real(seqs[s].tempoBpm));
			json_object_set_new(sj, "progress", json_integer(seqs[s].progress));
			json_object_set_new(sj, "initDelay", json_real(seqs[s].initDelay));
			json_object_set_new(sj, "syncNext", json_boolean(seqs[s].syncNext));
			json_object_set_new(sj, "reverse", json_boolean(seqs[s].reverse));
			json_t* stagesJ = json_array();
			for (int i = 0; i < 50; i++) {
				const Stage304& st = seqs[s].stages[i];
				json_t* o = json_object();
				json_object_set_new(o, "interval", json_integer(st.interval));
				json_object_set_new(o, "dotted", json_boolean(st.dotted));
				json_object_set_new(o, "triplet", json_boolean(st.triplet));
				json_object_set_new(o, "gate", json_integer(st.gate));
				json_object_set_new(o, "semis", json_integer(st.semis));
				json_object_set_new(o, "cents", json_integer(st.cents));
				json_object_set_new(o, "marker", json_integer(st.marker));
				json_object_set_new(o, "markerCount", json_integer(st.markerCount));
				json_object_set_new(o, "endCycle", json_integer(st.endCycle));
				json_array_append_new(stagesJ, o);
			}
			json_object_set_new(sj, "stages", stagesJ);
			json_array_append_new(seqsJ, sj);
		}
		json_object_set_new(rootJ, "sequences", seqsJ);
		return rootJ;
	}

	void dataFromJson(json_t* rootJ) override {
		if (!rootJ)
			return;
		json_t* seqsJ = json_object_get(rootJ, "sequences");
		if (seqsJ && json_is_array(seqsJ)) {
			size_t ns = std::min((size_t)4, json_array_size(seqsJ));
			for (size_t si = 0; si < ns; si++) {
				json_t* sj = json_array_get(seqsJ, si);
				if (!sj || !json_is_object(sj))
					continue;
				SeqData& d = seqs[si];
				json_t* v;
				v = json_object_get(sj, "tempoBpm"); if (v && (json_is_real(v) || json_is_integer(v))) d.tempoBpm = clampf((float)json_number_value(v), 6.f, 300.f);
				v = json_object_get(sj, "progress"); if (v && json_is_integer(v)) d.progress = clamp((int)json_integer_value(v), 0, 4);
				v = json_object_get(sj, "initDelay"); if (v && (json_is_real(v) || json_is_integer(v))) d.initDelay = clampf((float)json_number_value(v), 0.01f, 0.99f);
				v = json_object_get(sj, "syncNext"); if (v && json_is_boolean(v)) d.syncNext = json_boolean_value(v);
				v = json_object_get(sj, "reverse"); if (v && json_is_boolean(v)) d.reverse = json_boolean_value(v);
				json_t* stagesJ = json_object_get(sj, "stages");
				if (stagesJ && json_is_array(stagesJ)) {
					size_t n = std::min((size_t)50, json_array_size(stagesJ));
					for (size_t i = 0; i < n; i++) {
						json_t* o = json_array_get(stagesJ, i);
						if (!o || !json_is_object(o))
							continue;
						Stage304& st = d.stages[i];
						v = json_object_get(o, "interval"); if (v && json_is_integer(v)) st.interval = clamp((int)json_integer_value(v), 0, 6);
						v = json_object_get(o, "dotted"); if (v && json_is_boolean(v)) st.dotted = json_boolean_value(v);
						v = json_object_get(o, "triplet"); if (v && json_is_boolean(v)) st.triplet = json_boolean_value(v);
						v = json_object_get(o, "gate"); if (v && json_is_integer(v)) st.gate = clamp((int)json_integer_value(v), 0, 5);
						v = json_object_get(o, "semis"); if (v && json_is_integer(v)) st.semis = clamp((int)json_integer_value(v), 0, 99);
						v = json_object_get(o, "cents"); if (v && json_is_integer(v)) st.cents = clamp((int)json_integer_value(v), 0, 99);
						v = json_object_get(o, "marker"); if (v && json_is_integer(v)) st.marker = clamp((int)json_integer_value(v), 0, 2);
						v = json_object_get(o, "markerCount"); if (v && json_is_integer(v)) st.markerCount = clamp((int)json_integer_value(v), 1, 10);
						v = json_object_get(o, "endCycle"); if (v && json_is_integer(v)) st.endCycle = clamp((int)json_integer_value(v), 0, 2);
					}
				}
			}
		}
		for (int i = 0; i < 4; i++) {
			resetRuntime(i);
			rt[i].prevRun = switchOn(runParam(i));
		}
		prevClock = false;
		lastEditSeq = -1;
		lastEditStage = -1;
		syncEditor();
	}

	void onRandomize(const Module::RandomizeEvent& e) override {
		for (int s = 0; s < 4; s++) {
			SeqData& d = seqs[s];
			d.tempoBpm = 6.f * std::pow(50.f, random::uniform());
			d.initDelay = 0.01f + random::uniform() * 0.08f;
			for (int i = 0; i < 50; i++) {
				Stage304& st = d.stages[i];
				st.semis = clamp((int)std::round(random::uniform() * 36.f), 0, 99);
				st.cents = (random::uniform() < 0.5f) ? 0 : clamp((int)std::round(random::uniform() * 99.f), 0, 99);
				float r = random::uniform();
				st.interval = (r < 0.1f) ? 0 : (r < 0.2f) ? 2 : (r < 0.35f) ? 3 : (r < 0.75f) ? 4 : (r < 0.9f) ? 5 : 6;
				st.dotted = random::uniform() < 0.2f;
				st.triplet = random::uniform() < 0.2f;
				float gr = random::uniform();
				st.gate = (gr < 0.4f) ? 0 : (gr < 0.6f) ? 1 : (gr < 0.8f) ? 2 : 4;
				st.marker = 0;
				st.markerCount = 1 + clamp((int)std::floor(random::uniform() * 3.f), 0, 2);
				if (random::uniform() < 0.08f)
					st.marker = 1;
				else if (random::uniform() < 0.08f)
					st.marker = 2;
				st.endCycle = (random::uniform() < 0.05f) ? 2 : 0;
			}
			initCounters(s);
		}
		Module::onRandomize(e);
		lastEditSeq = -1;
		lastEditStage = -1;
		syncEditor();
	}
};

struct SGS304Widget : ModuleWidget {
	SGS304Widget(SGS304* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/SGS304.svg")));

		addChild(createWidget<ScrewSilver>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewSilver>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewSilver>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewSilver>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		// Panel redesign (2026-12-12, Chunk 8): focused editor full-width at
		// top, master/clock below it, per-sequence port blocks spread across
		// the width. Creation order = panel order.
		auto EP = [](int col, float y) { return Vec(35.f + (float)col * 70.f, y); };

		// Selected-sequence / selected-stage editor
		addParam(createParamCentered<RoundBlackSnapKnob>(EP(0, 56.f), module, SGS304::EDIT_SEQ));
		addParam(createParamCentered<RoundBlackSnapKnob>(EP(1, 56.f), module, SGS304::EDIT_STAGE));
		addParam(createParamCentered<RoundBlackSnapKnob>(EP(2, 56.f), module, SGS304::TEMPO));
		addParam(createParamCentered<RoundBlackSnapKnob>(EP(3, 56.f), module, SGS304::PROGRESS));
		addParam(createParamCentered<RoundBlackSnapKnob>(EP(4, 56.f), module, SGS304::INIT_DELAY));
		addParam(createParamCentered<CKSS>(EP(5, 56.f), module, SGS304::SYNC_NEXT));
		addParam(createParamCentered<CKSS>(EP(0, 120.f), module, SGS304::REVERSE));
		addParam(createParamCentered<RoundBlackSnapKnob>(EP(1, 120.f), module, SGS304::INTERVAL));
		addParam(createParamCentered<CKSS>(EP(2, 120.f), module, SGS304::DOTTED));
		addParam(createParamCentered<CKSS>(EP(3, 120.f), module, SGS304::TRIPLET));
		addParam(createParamCentered<RoundBlackSnapKnob>(EP(4, 120.f), module, SGS304::GATE_LEN));
		addParam(createParamCentered<RoundBlackSnapKnob>(EP(5, 120.f), module, SGS304::STAGE_CV));
		addParam(createParamCentered<RoundBlackSnapKnob>(EP(0, 184.f), module, SGS304::STAGE_CENTS));
		addParam(createParamCentered<RoundBlackSnapKnob>(EP(1, 184.f), module, SGS304::LOOP_MARKER));
		addParam(createParamCentered<RoundBlackSnapKnob>(EP(2, 184.f), module, SGS304::LOOP_COUNT));
		addParam(createParamCentered<RoundBlackSnapKnob>(EP(3, 184.f), module, SGS304::END_CYCLE));

		// Master / clock
		addParam(createParamCentered<RoundBlackKnob>(EP(0, 244.f), module, SGS304::MASTER_MULT));
		addParam(createParamCentered<RoundBlackKnob>(EP(1, 244.f), module, SGS304::MASTER_ATTEN));
		addInput(createInputCentered<PJ301MPort>(EP(2, 244.f), module, SGS304::MASTER_CV));
		addInput(createInputCentered<PJ301MPort>(EP(3, 244.f), module, SGS304::CLOCK_IN));

		// Per-sequence blocks: Run, Start, Pulse (row 1), Stop, CV (row 2)
		for (int s = 0; s < 4; s++) {
			float bx = 30.f + (float)s * 95.f;
			addParam(createParamCentered<CKSS>(Vec(bx, 288.f), module, SGS304::runParam(s)));
			addInput(createInputCentered<PJ301MPort>(Vec(bx + 26.f, 288.f), module, SGS304::startInput(s)));
			addOutput(createOutputCentered<PJ301MPort>(Vec(bx + 52.f, 288.f), module, s * 2 + 0));
			addInput(createInputCentered<PJ301MPort>(Vec(bx, 324.f), module, SGS304::stopInput(s)));
			addOutput(createOutputCentered<PJ301MPort>(Vec(bx + 52.f, 324.f), module, s * 2 + 1));
		}
	}
};

Model* modelSGS304 = createModel<SGS304, SGS304Widget>("SGS304");
