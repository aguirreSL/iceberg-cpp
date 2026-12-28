#pragma once

namespace iceberg::juce_app::level {

// A slot's level has two meanings, chosen by the room's "Use full scale".
// With a calibration it is a target in dB SPL; at full scale it is an
// attenuation of the raw output in dBFS. The value goes to iceberg() as
// `level_db` either way: the neutral calibration (lsdBperVolt = 0, identity
// filter) turns it into a plain gain, 10^(level_db / 20). A switch between
// the two resets the level to the new meaning's default, since 80 dB SPL
// read as dBFS would be a gain of 10000.
inline constexpr double kSplMin     = 0.0;
inline constexpr double kSplMax     = 95.0;
inline constexpr double kSplDefault = 80.0;
inline constexpr const char* kSplSuffix = " dB SPL";

inline constexpr double kFsMin      = -60.0;
inline constexpr double kFsMax      = 0.0;
inline constexpr double kFsDefault  = -20.0;
inline constexpr const char* kFsSuffix = " dBFS";

}  // namespace iceberg::juce_app::level
