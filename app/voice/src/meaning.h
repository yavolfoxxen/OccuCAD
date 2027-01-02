// SPDX-License-Identifier: LGPL-2.1-or-later
// Finds the tools with the nearest meaning for a sentence. scripts/meaning makes the model.
#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>
namespace occuvoice {
class Meaning {
public:
    bool load(const std::string& data, const std::string& names);  // The contents of meaning.bin and meaning.txt
    std::map<std::string, float> find(const std::string& text) const;  // Tool id -> similarity, 1 for the same sentence. Empty if all words are unknown.
private:
    int size_ = 0;
    std::unordered_map<std::string, int> words_;
    std::map<std::string, std::vector<int>> tools_;  // Tool id -> its sentences
    std::vector<float> scale_;
    std::vector<int8_t> rows_, sentences_;
};
}
