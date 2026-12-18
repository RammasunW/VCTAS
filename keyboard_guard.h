#pragma once
#include "jp_input.h"
// The controller only queues ApplyCheckpoint after matching the first
// parked input against the saved input (or its imported fingerprint).
inline bool ClearedAfterVerifiedLoad(const jp::InputStates& verified, const jp::InputStates& live) {
    const auto diff = jp::InputDifferenceMask(verified, live);
    return diff && !(diff & ~3u) && live.keyboardOld == decltype(live.keyboardOld){} &&
           live.keyboardNew == decltype(live.keyboardNew){};
}
