#pragma once

namespace iceberg::juce_app::audio {

/// Head-related impulse responses of a head and torso simulator (Bruel &
/// Kjaer 4128-C) in the horizontal plane, for the binaural preview.
///
/// Measured by Sergio Aguirre in October 2020 in an anechoic room: 24
/// loudspeakers on a ring, one every 15 degrees, at 48 kHz, each
/// loudspeaker equalised, and every response of the simulator divided by
/// that of a microphone at the centre of the head with the head away.
///
/// Processing for this table: 256 samples from 1 ms before the earlier
/// ear's peak, faded at both ends; the part common to all directions (the
/// rms magnitude over the 24 directions and both ears, in third octaves,
/// 100 Hz to 16 kHz: mostly the ear canal resonance) divided out with a
/// minimum-phase filter; scaled so the energy of the two ears together,
/// averaged over the directions, is 1.
///
/// `kHatsHrir[d][ear][tap]`: direction d is at `d * kHatsHrirStepDeg`
/// degrees, counter-clockwise (0 front, 90 left); ear 0 is the left one.
inline constexpr int kHatsHrirDirections = 24;
inline constexpr int kHatsHrirStepDeg    = 15;
inline constexpr int kHatsHrirTaps       = 256;
inline constexpr double kHatsHrirRate    = 48000.0;
extern const float kHatsHrir[kHatsHrirDirections][2][kHatsHrirTaps];

}  // namespace iceberg::juce_app::audio
