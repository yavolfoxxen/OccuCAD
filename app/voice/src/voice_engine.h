// SPDX-License-Identifier: LGPL-2.1-or-later
// The class that Godot uses. All the slow work is on one second thread.
#pragma once
#include "meaning.h"
#include "understand.h"
#include <atomic>
#include <condition_variable>
#include <deque>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_float32_array.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <memory>
#include <mutex>
#include <thread>
class OccuVoiceEngine : public godot::RefCounted {
    GDCLASS(OccuVoiceEngine, godot::RefCounted)
public:
    enum State { LOADING, READY, FAILED };
    ~OccuVoiceEngine();
    void start(const godot::String& folder, int threads);  // Returns immediately. Then look at get_state().
    int get_state() const { return state_; }
    godot::String get_error() const;
    void set_variables(const godot::PackedStringArray& names);
    void set_commands(const godot::Dictionary& phrases);  // Spoken phrase to command id.
    // `last` is false for a request that gives an early result. The engine ignores such a request when it is busy.
    void request(int id, const godot::String& mode, const godot::PackedFloat32Array& samples, int rate, bool last);
    void clear();  // Removes the requests that did not start.
    // Gives the next result, or an empty Dictionary. Fields: id, last, ok, words, heard (the words without a list), text, command, name, expr, expr2, expr3, sizes, ms, loss, near (tool -> similarity, only for refused words).
    godot::Dictionary take_result();
protected:
    static void _bind_methods();
private:
    struct Job { int id; occuvoice::Mode mode; std::vector<float> samples; int rate; bool last; };
    struct Answer { int id; bool last; occuvoice::Understood u; double ms, loss; std::string heard; std::map<std::string, float> near; };
    void run(godot::String folder, int threads);
    void readWords();
    occuvoice::Grammar& list(occuvoice::Recognizer& r, occuvoice::Mode mode);
    void prepare(occuvoice::Recognizer& r);
    void answer(occuvoice::Recognizer& r, Job job);
    std::map<std::string, float> nearest(const std::string& words);
    std::thread worker_;
    mutable std::mutex lock_;
    std::condition_variable wake_;
    std::deque<Job> jobs_;
    std::deque<Answer> answers_;
    std::vector<std::string> variables_;
    occuvoice::Commands commands_;
    bool variables_changed_ = true, commands_changed_ = true, stop_ = false, busy_ = false;
    std::string error_;
    std::atomic<int> state_{LOADING};
    // Only the second thread uses these.
    std::unique_ptr<occuvoice::Grammar> grammars_[7];
    bool old_[7] = {};  // The list used old words.
    std::vector<std::string> used_variables_;
    occuvoice::Commands used_commands_;
    std::unique_ptr<occuvoice::Meaning> meaning_;  // The first refused words load it.
    godot::String folder_;
    bool lists_ready_ = false;  // All lists agree with the used words.
};
