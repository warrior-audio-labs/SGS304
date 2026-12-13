#pragma once
#include <algorithm>

// Rack-free loop-marker engine for SGS 304 (design §10) plus small
// interval helpers. Marker codes: 0 None, 1 Begin, 2 End.
// Repeat counts: 1..9 are finite, 10 means Always (stored internally
// as -1 = infinite in the remain arrays).

struct LoopMarkerState {
	int endRemain[50];
	int beginRemain[50];
	int storedEnd[50];
	int storedBegin[50];

	static int toRemain(int count) { return count >= 10 ? -1 : count; }

	void init(const int* markers, const int* counts) {
		for (int i = 0; i < 50; i++) {
			storedEnd[i] = 0;
			storedBegin[i] = 0;
			endRemain[i] = 0;
			beginRemain[i] = 0;
			if (markers[i] == 2) {
				storedEnd[i] = counts[i];
				endRemain[i] = toRemain(counts[i]);
			} else if (markers[i] == 1) {
				storedBegin[i] = counts[i];
				beginRemain[i] = toRemain(counts[i]);
			}
		}
	}

	// Called when sequential movement arrives at an End stage.
	// Returns the jump target stage, or -1 to pass through.
	// A return equal to endIdx means "stay" (end at stage 0 fallback).
	int enforceEnd(int endIdx, const int* markers) {
		if (endIdx < 0 || endIdx > 49)
			return -1;
		if (markers[endIdx] != 2)
			return -1;
		int rem = endRemain[endIdx];
		if (rem == 0)
			return -1;
		if (rem > 0)
			endRemain[endIdx] = rem - 1;

		int target = 0;
		for (int j = endIdx - 1; j >= 0; j--) {
			if (markers[j] == 1 && beginRemain[j] != 0) {
				target = j;
				break;
			}
		}
		// Backward-jump reinstatement: markers strictly between the
		// target and the End stage regain their stored counts.
		for (int i = target + 1; i < endIdx; i++) {
			if (markers[i] == 2)
				endRemain[i] = toRemain(storedEnd[i]);
			else if (markers[i] == 1)
				beginRemain[i] = toRemain(storedBegin[i]);
		}
		if (target != endIdx && markers[target] == 1 && beginRemain[target] > 0)
			beginRemain[target]--;
		return target;
	}
};

inline int wrapStage(int idx) {
	int r = idx % 50;
	return r < 0 ? r + 50 : r;
}

// Next Begin-marked stage strictly after current (wrapping), or 0.
inline int findNextBegin(int current, const int* markers) {
	for (int k = 1; k <= 50; k++) {
		int idx = wrapStage(current + k);
		if (markers[idx] == 1)
			return idx;
	}
	return 0;
}

inline float intervalBeats(int interval) {
	switch (interval) {
		case 0: return 0.f;    // Skip
		case 1: return 0.125f; // 32nd
		case 2: return 0.25f;  // 16th
		case 3: return 0.5f;   // Eighth
		case 4: return 1.f;    // Quarter
		case 5: return 2.f;    // Half
		default: return 4.f;   // Whole
	}
}
