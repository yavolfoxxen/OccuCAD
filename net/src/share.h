// SPDX-License-Identifier: LGPL-2.1-or-later
// An SFTP server for one folder of this device. It starts only after a command, and accepts only addresses of the local network.
// A client can read the files and add new files. It cannot replace or delete a file.
#pragma once
#include "net.h"
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <thread>
namespace occunet {
struct ShareOptions {
    std::string folder;
    std::string key_file;              // The private key of the server. start() makes it if it does not exist.
    std::string user, realm;
    std::string hash;                  // SHA-256 of "user:realm:password", in hexadecimal digits
    std::vector<std::string> types;    // Permitted types for new files, in small letters
    std::vector<int> ports;            // The server uses the first free port.
    int64_t spare = 0;                 // Bytes of storage that stay free
    std::string address = "0.0.0.0";
};
struct Transfer { std::string name; int64_t done = 0; };
class Share {
public:
    static constexpr int TRIES = 10;   // Incorrect passwords from one address. Then the server refuses it.
    explicit Share(ShareOptions o);    // Starts the server, or throws Error.
    ~Share();                          // Ends all connections.
    int port() const { return port_; }
    const std::string& fingerprint() const { return print_; }
    std::vector<std::string> take();   // The names of the files that arrived since the last call
    std::vector<Transfer> now();       // The files that arrive now
    int clients();                     // Connections after the login
private:
    struct Client; class Session;
    void loop(); void serve(Client& c);
    ShareOptions o_; int port_ = 0, fd_ = -1, number_ = 0; std::string print_; void* bind_ = nullptr; Stop stop_{false};
    std::mutex m_, commit_;            // m_ protects the members below. commit_: one new name at a time.
    std::vector<std::string> done_; std::map<std::string, int> wrong_; std::map<int, Transfer> now_;
    std::vector<std::unique_ptr<Client>> clients_; std::thread thread_;
};
bool isLocal(const std::string& address);
std::string cleanName(const std::string& name);                            // A file name without folders and special characters, or ""
std::string freeName(const std::string& folder, const std::string& name);  // The name, or the name with a number if a file has it
std::string sha256(const std::string& text);                               // Hexadecimal digits
}
