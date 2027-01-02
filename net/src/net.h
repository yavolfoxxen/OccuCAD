// SPDX-License-Identifier: LGPL-2.1-or-later
// Reads folders and files of a server: SFTP, a shell through SSH, FTP, FTPS and Samba (SMB 2 and 3).
// All functions wait for the server. Use one thread for each connection.
#pragma once
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>
namespace occunet {
struct Server {
    std::string type;          // "sftp", "shell", "ftp", "ftps" or "smb"
    std::string host, user, password;
    int port = 0;              // 0: the usual port of the type
    std::string key;           // The known fingerprint of the server, or ""
};
struct Entry { std::string name; bool folder = false; int64_t size = -1, time = 0; };   // size -1, time 0: not known
using Stop = std::atomic<bool>;
using Progress = std::function<void(int64_t done, int64_t size)>;
struct Error : std::runtime_error { using std::runtime_error::runtime_error; };
struct Stopped : Error { Stopped() : Error("The copy stopped") {} };
/// The user did not accept this server before, or its key changed. The password did not go to the server.
struct UnknownKey : Error { std::string key; explicit UnknownKey(std::string k) : Error("The server is not known"), key(std::move(k)) {} };
class Link {
public:
    virtual ~Link() = default;
    virtual std::string home() = 0;                                // The first folder for the user
    virtual std::vector<Entry> list(const std::string& path) = 0;  // path starts with "/"
    virtual void get(const std::string& path, const std::string& to, const Progress& progress) = 0;
};
std::unique_ptr<Link> connect(const Server& s, Stop& stop);        // Makes the connection and does the login.

std::unique_ptr<Link> connectSsh(const Server& s, Stop& stop);
std::unique_ptr<Link> connectFtp(const Server& s, Stop& stop);
std::unique_ptr<Link> connectSmb(const Server& s, Stop& stop);
constexpr int TIMEOUT = 15;                                        // Seconds without an answer
int openSocket(const std::string& host, int port, Stop& stop);     // Not blocking. Throws Error.
bool waitFor(int fd, short events, int ms, Stop& stop);            // false: no event in this time
std::string ownAddress();                                          // The IPv4 address in the local network, or ""
std::string fingerprint(const unsigned char* sha256);              // The same text as ssh-keygen: SHA256:...
std::string quote(const std::string& s);                           // One word for a POSIX shell
std::vector<Entry> parseMlsd(const std::string& text);
std::vector<Entry> parseList(const std::string& text);             // The answer of LIST: UNIX or Windows
std::vector<Entry> parseLs(const std::string& text);               // The output of ls -1Ap
void sort(std::vector<Entry>& l);                                  // Folders first, then the names
/// A new file that does not stay after an error.
class NewFile {
public:
    explicit NewFile(const std::string& path);
    ~NewFile();
    void write(const void* data, size_t n);
    void finish(int64_t size);                                     // size: the expected size, or -1
    int64_t done() const { return done_; }
private:
    std::string path_; FILE* f_; int64_t done_ = 0;
};
}
