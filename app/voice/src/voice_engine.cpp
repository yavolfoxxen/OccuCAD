// SPDX-License-Identifier: LGPL-2.1-or-later
#include "voice_engine.h"
#include "fbank.h"
#include <chrono>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/godot.hpp>
#if defined(__linux__)
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif
using namespace godot;
using namespace occuvoice;
namespace {
std::string readFile(const String& path) {
    const PackedByteArray b = FileAccess::get_file_as_bytes(path);
    return std::string(reinterpret_cast<const char*>(b.ptr()), size_t(b.size()));
}
String str(const std::string& s) { return String::utf8(s.c_str(), int64_t(s.size())); }
}
OccuVoiceEngine::~OccuVoiceEngine() {
    { std::lock_guard<std::mutex> l(lock_); stop_ = true; }
    wake_.notify_all();
    if (worker_.joinable()) worker_.join();
}
void OccuVoiceEngine::start(const String& folder, int threads) {
    if (!worker_.joinable()) worker_ = std::thread([this, folder, threads] { run(folder, threads); });
}
String OccuVoiceEngine::get_error() const { std::lock_guard<std::mutex> l(lock_); return str(error_); }
void OccuVoiceEngine::set_variables(const PackedStringArray& names) {
    std::vector<std::string> v;
    for (int64_t i = 0; i < names.size(); ++i) v.push_back(names[i].utf8().get_data());
    std::lock_guard<std::mutex> l(lock_);
    if (v == variables_) return;
    variables_ = std::move(v);
    variables_changed_ = true;
    wake_.notify_one();
}
void OccuVoiceEngine::set_commands(const Dictionary& phrases) {
    Commands c;
    const Array keys = phrases.keys();
    for (int64_t i = 0; i < keys.size(); ++i)
        c.push_back({String(keys[i]).to_lower().utf8().get_data(), String(phrases[keys[i]]).utf8().get_data()});
    std::lock_guard<std::mutex> l(lock_);
    if (c == commands_) return;
    commands_ = std::move(c);
    commands_changed_ = true;
    wake_.notify_one();
}
void OccuVoiceEngine::request(int id, const String& mode, const PackedFloat32Array& samples, int rate, bool last) {
    Job j{id, mode == "name" ? Mode::Name : mode == "command" ? Mode::Command : mode == "value" ? Mode::Value : mode == "size" ? Mode::Size : mode == "shape" ? Mode::Shape : mode == "pad_sizes" ? Mode::PadSizes : Mode::Number, {}, rate, last};
    std::lock_guard<std::mutex> l(lock_);
    if (!last && (busy_ || !jobs_.empty() || state_ != READY)) return;
    j.samples.assign(samples.ptr(), samples.ptr() + samples.size());
    jobs_.push_back(std::move(j));
    wake_.notify_one();
}
void OccuVoiceEngine::clear() {
    std::lock_guard<std::mutex> l(lock_);
    jobs_.clear();
    answers_.clear();
}
Dictionary OccuVoiceEngine::take_result() {
    Dictionary d;
    std::lock_guard<std::mutex> l(lock_);
    if (answers_.empty()) return d;
    const Answer a = std::move(answers_.front());
    answers_.pop_front();
    d["id"] = a.id;
    d["last"] = a.last;
    d["ok"] = a.u.ok;
    d["words"] = str(a.u.words);
    d["heard"] = str(a.heard);
    d["text"] = str(a.u.text);
    d["command"] = str(a.u.command.id);
    d["name"] = str(a.u.command.name);
    d["expr"] = str(a.u.command.expr);
    d["expr2"] = str(a.u.command.expr2);
    d["expr3"] = str(a.u.command.expr3);
    Array sizes;
    for (const auto& s : a.u.sizes) {
        Dictionary one;
        one["name"] = str(s.name);
        one["expr"] = str(s.expr);
        sizes.push_back(one);
    }
    d["sizes"] = sizes;
    d["ms"] = a.ms;
    d["loss"] = a.loss;
    Dictionary near;
    for (const auto& n : a.near) near[str(n.first)] = n.second;
    d["near"] = near;
    return d;
}
void OccuVoiceEngine::run(String folder, int threads) {
#if defined(__linux__)
    // A low priority keeps the frame rate of the headset. The threads of the model get the same priority.
    setpriority(PRIO_PROCESS, id_t(syscall(SYS_gettid)), 10);
#endif
    folder_ = folder;
    Recognizer r;
    std::string error;
    Commands defaults;
    readCommands(readFile(folder + String("/commands.txt")), defaults);
    const bool ok = r.load({readFile(folder + String("/tokens.txt")), readFile(folder + String("/encoder.onnx")),
                            readFile(folder + String("/decoder.onnx")), readFile(folder + String("/joiner.onnx"))}, threads, error);
    {
        std::lock_guard<std::mutex> l(lock_);
        error_ = error;
        if (commands_.empty()) commands_ = defaults;
    }
    state_ = ok ? READY : FAILED;
    while (ok) {
        Job j;
        {
            std::unique_lock<std::mutex> l(lock_);
            busy_ = false;
            wake_.wait(l, [this] { return stop_ || !jobs_.empty() || variables_changed_ || commands_changed_ || !lists_ready_; });
            if (stop_) return;
            if (!jobs_.empty()) {
                j = std::move(jobs_.front());
                jobs_.pop_front();
                busy_ = true;
            } else {
                j.id = -1;
            }
        }
        try {
            if (j.id >= 0) answer(r, std::move(j));
            else prepare(r);
        } catch (const std::exception& e) {
            std::lock_guard<std::mutex> l(lock_);
            error_ = e.what();
            if (j.id >= 0) answers_.push_back({j.id, true, {}, 0, -1, {}, {}});
            else lists_ready_ = true;   // Do not try again without an end.
        }
    }
}
// Copies the changed words, and marks the lists that used the old words. To remove them here needs time while the user waits.
void OccuVoiceEngine::readWords() {
    std::lock_guard<std::mutex> l(lock_);
    if (!variables_changed_ && !commands_changed_) return;
    for (Mode m : {Mode::Number, Mode::Value, Mode::PadSizes}) if (variables_changed_) old_[int(m)] = true;
    for (Mode m : {Mode::Command, Mode::Size, Mode::Shape}) old_[int(m)] = true;
    used_variables_ = variables_;
    used_commands_ = commands_;
    variables_changed_ = commands_changed_ = lists_ready_ = false;
}
Grammar& OccuVoiceEngine::list(Recognizer& r, Mode mode) {
    auto& g = grammars_[int(mode)];
    if (!g || old_[int(mode)]) {
        auto n = std::make_unique<Grammar>(r.tokenizer());
        if (mode == Mode::Number) buildNumber(*n, used_variables_);
        else if (mode == Mode::Name) buildName(*n);
        else if (mode == Mode::Value) buildValue(*n, used_variables_);
        else if (mode == Mode::PadSizes) buildPadSizes(*n, used_variables_);
        else buildCommand(*n, used_variables_, used_commands_, mode == Mode::Size ? Extra::Number : mode == Mode::Shape ? Extra::Sizes : Extra::None);
        g = std::move(n);
        old_[int(mode)] = false;
    }
    return *g;
}
// Makes one list while there is no request, so that the user does not wait for it after the words.
void OccuVoiceEngine::prepare(Recognizer& r) {
    readWords();
    for (Mode m : {Mode::Command, Mode::Size, Mode::Shape, Mode::PadSizes, Mode::Value, Mode::Number, Mode::Name})
        if (!grammars_[int(m)] || old_[int(m)]) { list(r, m); return; }
    lists_ready_ = true;
}
// The tools with a meaning near to these words. Without the model, the result is empty, and the interface compares the words.
std::map<std::string, float> OccuVoiceEngine::nearest(const std::string& words) {
    if (!meaning_) {
        meaning_ = std::make_unique<Meaning>();
        meaning_->load(readFile(folder_ + String("/meaning.bin")), readFile(folder_ + String("/meaning.txt")));
    }
    return meaning_->find(words);
}
void OccuVoiceEngine::answer(Recognizer& r, Job j) {
    const auto t = std::chrono::steady_clock::now();
    readWords();
    const std::vector<float> speech = prepareSpeech(resampleTo16k(j.samples, j.rate));
    const Heard h = speech.empty() ? Heard{} : r.hear(speech, &list(r, j.mode));   // Without speech, no list is necessary.
    Answer a{j.id, j.last, understand(j.mode, h, used_variables_, used_commands_), 0, h.words.empty() ? -1 : h.loss, h.free, {}};
    const bool command = j.mode == Mode::Command || j.mode == Mode::Size || j.mode == Mode::Shape;
    if (j.last && !a.u.ok && command && !h.free.empty()) a.near = nearest(h.free);
    a.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
    std::lock_guard<std::mutex> l(lock_);
    answers_.push_back(std::move(a));
}
void OccuVoiceEngine::_bind_methods() {
    ClassDB::bind_method(D_METHOD("start", "folder", "threads"), &OccuVoiceEngine::start);
    ClassDB::bind_method(D_METHOD("get_state"), &OccuVoiceEngine::get_state);
    ClassDB::bind_method(D_METHOD("get_error"), &OccuVoiceEngine::get_error);
    ClassDB::bind_method(D_METHOD("set_variables", "names"), &OccuVoiceEngine::set_variables);
    ClassDB::bind_method(D_METHOD("set_commands", "phrases"), &OccuVoiceEngine::set_commands);
    ClassDB::bind_method(D_METHOD("request", "id", "mode", "samples", "rate", "last"), &OccuVoiceEngine::request);
    ClassDB::bind_method(D_METHOD("clear"), &OccuVoiceEngine::clear);
    ClassDB::bind_method(D_METHOD("take_result"), &OccuVoiceEngine::take_result);
}
static void initialize(ModuleInitializationLevel level) {
    if (level == MODULE_INITIALIZATION_LEVEL_SCENE) GDREGISTER_CLASS(OccuVoiceEngine);
}
static void terminate(ModuleInitializationLevel) {}
extern "C" GDExtensionBool GDE_EXPORT occuvoice_init(GDExtensionInterfaceGetProcAddress get, GDExtensionClassLibraryPtr library, GDExtensionInitialization* init) {
    GDExtensionBinding::InitObject o(get, library, init);
    o.register_initializer(initialize);
    o.register_terminator(terminate);
    o.set_minimum_library_initialization_level(MODULE_INITIALIZATION_LEVEL_SCENE);
    return o.init();
}
