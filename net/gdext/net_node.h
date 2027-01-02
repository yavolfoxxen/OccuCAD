// SPDX-License-Identifier: LGPL-2.1-or-later
// The class that Godot uses for the files of a server. docs/NETWORK.md has the commands.
// One thread does all commands in their sequence. Thus the display never waits.
#pragma once
#include "../src/net.h"
#include "../src/share.h"
#include <condition_variable>
#include <deque>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <mutex>
#include <thread>
namespace godot {
class VrNet : public RefCounted {
    GDCLASS(VrNet, RefCounted)
public:
    VrNet();
    ~VrNet();
    Dictionary exec(const Dictionary& cmd);   // Starts a command. poll() gives its result.
    Array poll();                             // The results since the last call
    bool is_busy();
    double progress() const;                  // 0 to 1 for the file that arrives. -1: not known
    String address() const;                   // The IPv4 address of the headset, or ""
    PackedByteArray seal(const PackedByteArray& data) const;     // Encrypts a password with the Android Keystore. Empty: not possible, for example on a PC
    PackedByteArray unseal(const PackedByteArray& data) const;
    String share_start(const Dictionary& options);               // Starts the SFTP server. Gives "" or an error.
    void share_stop();
    Dictionary share_state();                                    // {} if the server does not operate
protected:
    static void _bind_methods();
private:
    struct Item { std::string cmd, path, to; occunet::Server server; int64_t id = 0; };
    struct Done { Item item; std::string error, key, home; std::vector<occunet::Entry> list; };
    void loop();
    void run(const Item& i, Done& d);
    std::unique_ptr<occunet::Link> link_;     // Only the thread uses these two.
    occunet::Server server_;
    std::mutex m_; std::condition_variable wake_; std::deque<Item> items_; std::deque<Done> done_; bool quit_ = false, busy_ = false;
    occunet::Stop stop_{false}; std::atomic<int64_t> got_{0}, size_{-1};
    std::thread thread_;
    std::unique_ptr<occunet::Share> share_;
};
}
