// SPDX-License-Identifier: LGPL-2.1-or-later
// Calculates log-mel features that agree with the Kaldi defaults that the speech model uses.
#pragma once
#include <vector>
namespace occuvoice {
constexpr int kSampleRate = 16000;
constexpr int kMelBins = 80;
// Input: mono samples at 16 kHz, range -1 to 1. Output: frames * 80 values.
std::vector<float> fbank(const std::vector<float>& samples);
// Removes silence before and after the speech and sets the volume. The result is empty if there is no speech.
std::vector<float> prepareSpeech(const std::vector<float>& samples16k);
// Changes the sample rate to 16 kHz. Removes the frequencies that are too high first.
std::vector<float> resampleTo16k(const std::vector<float>& in, int rate);
}
