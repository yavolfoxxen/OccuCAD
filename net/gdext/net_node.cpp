// SPDX-License-Identifier: LGPL-2.1-or-later
#include "net_node.h"
#include <csignal>
#include <gdextension_interface.h>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/godot.hpp>
#include <strings.h>
#ifdef __ANDROID__
#include <sys/resource.h>
#endif
using namespace occunet;
namespace godot {
namespace {
std::string utf8(const String& s) { const CharString c = s.utf8(); return {c.get_data(), size_t(c.length())}; }
String text(const std::string& s) { return String::utf8(s.c_str(), int(s.size())); }
/// Clears the password from the memory.
void wipe(std::string& s) { volatile char* p = s.data(); for (size_t i = 0; i < s.size(); ++i) p[i] = 0; s.clear(); }
}
VrNet::VrNet() : thread_([this] { loop(); }) {}
VrNet::~VrNet() {
    { std::lock_guard<std::mutex> l(m_); quit_ = true; stop_ = true; }
    wake_.notify_all(); thread_.join();
}
void VrNet::loop() {
#ifdef __ANDROID__
    setpriority(PRIO_PROCESS, 0, 10);         // The frame rate has priority.
#endif
    sigset_t s; sigemptyset(&s); sigaddset(&s, SIGPIPE); pthread_sigmask(SIG_BLOCK, &s, nullptr);   // A connection that ends must not stop the app.
    std::unique_lock<std::mutex> l(m_);
    for (;;) {
        wake_.wait(l, [this] { return quit_ || !items_.empty(); });
        if (quit_) break;
        Done d; d.item = std::move(items_.front()); items_.pop_front(); busy_ = true; stop_ = false; got_ = 0; size_ = -1; l.unlock();
        try { run(d.item, d); }
        catch (const UnknownKey& e) { d.error = e.what(); d.key = e.key; }
        catch (const std::exception& e) { d.error = e.what(); }
        wipe(d.item.server.password); l.lock(); done_.push_back(std::move(d)); busy_ = false;
    }
    l.unlock(); stop_ = true; link_.reset(); wipe(server_.password);
}
void VrNet::run(const Item& i, Done& d) {
    if (i.cmd == "close") { link_.reset(); wipe(server_.password); server_ = {}; return; }
    if (i.cmd == "open") { link_.reset(); server_ = i.server; link_ = occunet::connect(server_, stop_); d.home = link_->home(); return; }
    if (server_.type.empty()) throw occunet::Error("There is no connection to a server");
    const auto work = [&] {
        if (!link_) link_ = occunet::connect(server_, stop_);
        if (i.cmd == "list") { d.list = link_->list(i.path); sort(d.list); }
        else link_->get(i.path, i.to, [this](int64_t done, int64_t size) { got_ = done; size_ = size; });
    };
    // A server ends a connection that is not in use. Thus the second try makes a new connection.
    const bool old = link_ != nullptr;
    try { work(); return; } catch (const Stopped&) { link_.reset(); throw; } catch (const UnknownKey&) { link_.reset(); throw; } catch (const occunet::Error&) { link_.reset(); if (!old || stop_) throw; }
    try { work(); } catch (...) { link_.reset(); throw; }
}
Dictionary VrNet::exec(const Dictionary& c) {
    Item i; i.cmd = utf8(c.get("cmd", "")); i.id = c.get("id", 0); Dictionary r; r["ok"] = true;
    const bool known = i.cmd == "open" || i.cmd == "list" || i.cmd == "get" || i.cmd == "close" || i.cmd == "stop";
    if (!known) { r["ok"] = false; r["error"] = "Unknown command"; return r; }
    i.path = utf8(c.get("path", "/")); i.to = utf8(c.get("to", ""));
    if (i.path.empty() || i.path[0] != '/') i.path = "/" + i.path;
    if (i.cmd == "open") { Server& s = i.server; s.type = utf8(c.get("type", "")); s.host = utf8(c.get("host", "")); s.port = c.get("port", 0); s.user = utf8(c.get("user", "")); s.password = utf8(c.get("password", "")); s.key = utf8(c.get("key", "")); }
    {
        std::lock_guard<std::mutex> l(m_);
        if (i.cmd == "stop" || i.cmd == "open" || i.cmd == "close") { items_.clear(); stop_ = true; }   // The command that operates gives the error "The copy stopped".
        if (i.cmd != "stop") items_.push_back(std::move(i));
    }
    wake_.notify_one(); return r;
}
Array VrNet::poll() {
    std::deque<Done> l; { std::lock_guard<std::mutex> g(m_); l.swap(done_); }
    Array out;
    for (const Done& d : l) {
        Dictionary r; r["cmd"] = text(d.item.cmd); r["id"] = d.item.id; r["path"] = text(d.item.path); r["ok"] = d.error.empty();
        if (!d.error.empty()) r["error"] = text(d.error);
        if (!d.key.empty()) r["key"] = text(d.key);
        if (d.item.cmd == "open") r["home"] = text(d.home);
        if (d.item.cmd == "get") r["to"] = text(d.item.to);
        if (d.item.cmd == "list") { Array a; for (const Entry& e : d.list) { Dictionary q; q["name"] = text(e.name); q["folder"] = e.folder; q["size"] = e.size; q["time"] = e.time; a.push_back(q); } r["list"] = a; }
        out.push_back(r);
    }
    return out;
}
bool VrNet::is_busy() { std::lock_guard<std::mutex> l(m_); return busy_ || !items_.empty(); }
double VrNet::progress() const { const int64_t n = size_; return n > 0 ? double(got_) / double(n) : -1.0; }
String VrNet::address() const { return text(ownAddress()); }
void VrNet::_bind_methods() {
    ClassDB::bind_method(D_METHOD("exec", "cmd"), &VrNet::exec); ClassDB::bind_method(D_METHOD("poll"), &VrNet::poll); ClassDB::bind_method(D_METHOD("is_busy"), &VrNet::is_busy);
    ClassDB::bind_method(D_METHOD("progress"), &VrNet::progress); ClassDB::bind_method(D_METHOD("address"), &VrNet::address);
}
}

extern "C" GDExtensionBool GDE_EXPORT occunet_init(GDExtensionInterfaceGetProcAddress get, GDExtensionClassLibraryPtr lib, GDExtensionInitialization* init) {
    godot::GDExtensionBinding::InitObject o(get, lib, init);
    o.register_initializer([](godot::ModuleInitializationLevel l) { if (l == godot::MODULE_INITIALIZATION_LEVEL_SCENE) GDREGISTER_CLASS(godot::VrNet); });
    o.register_terminator([](godot::ModuleInitializationLevel) {});
    o.set_minimum_library_initialization_level(godot::MODULE_INITIALIZATION_LEVEL_SCENE);
    return o.init();
}
