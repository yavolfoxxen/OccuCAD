// SPDX-License-Identifier: LGPL-2.1-or-later
// Runs the speech model and finds the best phrase that a grammar permits.
#pragma once
#include "grammar.h"
#include <memory>
#include <string>
#include <vector>
namespace occuvoice {
struct Decoded { bool ok = false; std::string words; double score = 0; };  // Score: natural log of the probability.
struct Heard {
    std::string words;  // Words that agree with the grammar. Empty if there are none.
    std::string free;   // Words without a grammar.
    double loss = 0;    // Score of the free words minus the score of the grammar words.
};
class Recognizer {
public:
    Recognizer();
    ~Recognizer();
    struct Files { std::string tokens, encoder, decoder, joiner; };  // The contents of the files.
    bool load(Files files, int threads, std::string& error);
    const Tokenizer& tokenizer() const;
    Heard hear(const std::vector<float>& samples16k, Grammar* grammar);
private:
    struct Impl;
    std::unique_ptr<Impl> d_;
};
}
