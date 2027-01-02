// SPDX-License-Identifier: LGPL-2.1-or-later
#include "meaning.h"
#include <cmath>
#include <cstring>
#include <sstream>
namespace occuvoice {
bool Meaning::load(const std::string& data, const std::string& names) {
    int32_t head[4];
    if (data.size() < sizeof head) return false;
    std::memcpy(head, data.data(), sizeof head);
    const size_t size = size_t(head[1]), words = size_t(head[2]), count = size_t(head[3]);
    if (head[0] != 0x314D434F || head[1] < 1 || head[2] < 1 || head[3] < 1 || size > 4096 || words > 1000000 || count > 1000000) return false;
    if (data.size() != sizeof head + words * 4 + (words + count) * size) return false;
    std::istringstream in(names);
    std::string line, id;
    for (size_t i = 0; i < words; ++i) {
        if (!std::getline(in, line)) return false;
        words_.emplace(line, int(i));
    }
    for (size_t i = 0; i < count; ++i) {
        if (!std::getline(in, line)) return false;
        for (std::istringstream ids(line); ids >> id;) tools_[id].push_back(int(i));
    }
    const char* p = data.data() + sizeof head;
    scale_.resize(words);
    std::memcpy(scale_.data(), p, words * 4);
    p += words * 4;
    rows_.assign(p, p + words * size);
    p += words * size;
    sentences_.assign(p, p + count * size);
    size_ = int(size);
    return true;
}

std::map<std::string, float> Meaning::find(const std::string& text) const {
    std::map<std::string, float> out;
    std::vector<float> v(size_t(size_), 0.0f);
    std::string word;
    bool known = false;
    for (char c : text + " ") {  // The sentence is the sum of its words.
        if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
        if (c >= 'a' && c <= 'z') { word += c; continue; }
        const auto it = words_.find(word);
        word.clear();
        if (it == words_.end()) continue;
        known = true;
        const int8_t* r = &rows_[size_t(it->second) * size_t(size_)];
        for (int i = 0; i < size_; ++i) v[size_t(i)] += r[i] * scale_[size_t(it->second)];
    }
    if (!known) return out;
    float length = 1e-12f;
    for (float x : v) length += x * x;
    for (const auto& tool : tools_) {  // The mean of the two nearest sentences
        float one = -1, two = -1;
        for (int n : tool.second) {
            const int8_t* r = &sentences_[size_t(n) * size_t(size_)];
            float s = 0, l = 1e-12f;
            for (int i = 0; i < size_; ++i) { s += v[size_t(i)] * r[i]; l += float(r[i]) * r[i]; }
            s /= std::sqrt(l * length);
            if (s > one) { two = one; one = s; }
            else if (s > two) two = s;
        }
        out[tool.first] = tool.second.size() > 1 ? (one + two) / 2 : one;
    }
    return out;
}
}
