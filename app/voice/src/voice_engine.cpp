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
    words_changed_ = true;
}
void OccuVoiceEngine::set_commands(const Dictionary& phrases) {
    Commands c;
    const Array keys = phrases.keys();
    for (int64_t i = 0; i < keys.size(); ++i)
        c.push_back({String(keys[i]).to_lower().utf8().get_data(), String(phrases[keys[i]]).utf8().get_data()});
    std::lock_guard<std::mutex> l(lock_);
    commands_ = std::move(c);
    words_changed_ = true;
}
void OccuVoiceEngine::request(int id, const String& mode, const PackedFloat32Array& samples, int rate, bool last) {
    Job j{id, mode == "name" ? Mode::Name : mode == "command" ? Mode::Command : mode == "value" ? Mode::Value : mode == "size" ? Mode::Size : Mode::Number, {}, rate, last};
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
    d["text"] = str(a.u.text);
    d["command"] = str(a.u.command.id);
    d["name"] = str(a.u.command.name);
    d["expr"] = str(a.u.command.expr);
    d["expr2"] = str(a.u.command.expr2);
    d["ms"] = a.ms;
    return d;
}
void OccuVoiceEngine::run(String folder, int threads) {
#if defined(__linux__)
    // A low priority keeps the frame rate of the headset. The threads of the model get the same priority.
    setpriority(PRIO_PROCESS, id_t(syscall(SYS_gettid)), 10);
#endif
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
            wake_.wait(l, [this] { return stop_ || !jobs_.empty(); });
            if (stop_) return;
            j = std::move(jobs_.front());
            jobs_.pop_front();
            busy_ = true;
        }
        try {
            answer(r, std::move(j));
        } catch (const std::exception& e) {
            std::lock_guard<std::mutex> l(lock_);
            error_ = e.what();
            answers_.push_back({j.id, true, {}, 0});
        }
    }
}
void OccuVoiceEngine::answer(Recognizer& r, Job j) {
    const auto t = std::chrono::steady_clock::now();
    std::vector<std::string> variables;
    Commands commands;
    {
        std::lock_guard<std::mutex> l(lock_);
        variables = variables_;
        commands = commands_;
        if (words_changed_) for (auto& g : grammars_) g.reset();
        words_changed_ = false;
    }
    auto& g = grammars_[int(j.mode)];
    if (!g) {
        g = std::make_unique<Grammar>(r.tokenizer());
        if (j.mode == Mode::Number) buildNumber(*g, variables);
        else if (j.mode == Mode::Name) buildName(*g);
        else if (j.mode == Mode::Value) buildValue(*g, variables);
        else buildCommand(*g, variables, commands, j.mode == Mode::Size);
    }
    const Heard h = r.hear(prepareSpeech(resampleTo16k(j.samples, j.rate)), g.get());
    Answer a{j.id, j.last, understand(j.mode, h, variables, commands), 0};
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
