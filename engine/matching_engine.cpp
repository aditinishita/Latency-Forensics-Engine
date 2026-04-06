#include "matching_engine.h"

// Force compiler to generate both versions of the engine loop
template class MatchingEngine<NullProbe>;
template class MatchingEngine<RecordingProbe>;
