#pragma once
#include "jp_input.h"
namespace jp {
inline PopulationBudget VerifiedBudget(PopulationBudget original, PopulationBudget measured) {
    if (original.streaming || original.population) return original;
    if ((measured.streaming == 1 && (measured.population == 1 || measured.population == 2)) ||
        (measured.streaming == 2 && measured.population == 0)) return measured;
    return {};
}
}
