// SPDX-License-Identifier: LGPL-2.1-or-later
// Encrypts a saved password with a key that stays in the Android Keystore. A different app or a copy of the files cannot read it.
#pragma once
#include <cstdint>
#include <vector>
namespace occunet {
using Bytes = std::vector<uint8_t>;
/// Each function gives an empty result after an error, and on a PC.
Bytes seal(const Bytes& data);
Bytes unseal(const Bytes& data);
}
