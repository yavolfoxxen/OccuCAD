// SPDX-License-Identifier: LGPL-2.1-or-later
#include "share.h"
#include <algorithm>
#include <arpa/inet.h>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <libssh/callbacks.h>
#include <libssh/libssh.h>
#include <libssh/server.h>
#include <libssh/sftp.h>
#include <mbedtls/sha256.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>
#include <utility>
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"   // libssh has no different function for the password of a message.
namespace occunet {
namespace {
constexpr int CLIENTS = 8, LOGIN = 60, IDLE = 3600, OPEN = 64;   // Connections, seconds, seconds, open files of one connection
using Clock = std::chrono::steady_clock;
std::string lower(std::string s) { for (char& c : s) if (c >= 'A' && c <= 'Z') c = char(c + 32); return s; }
std::string typeOf(const std::string& n) { const size_t at = n.rfind('.'); return at == std::string::npos ? "" : lower(n.substr(at + 1)); }
bool ours(const std::string& n) { return n.ends_with(".part") && (n.starts_with("upload_") || n.starts_with("server_") || n.starts_with("share_")); }   // A copy that is not complete
bool same(const std::string& a, const std::string& b) { unsigned char d = a.size() == b.size() ? 0 : 1; for (size_t i = 0; i < a.size() && i < b.size(); ++i) d |= static_cast<unsigned char>(a[i] ^ b[i]); return d == 0; }
}
bool isLocal(const std::string& address) {
    in_addr a{}; if (::inet_pton(AF_INET, address.c_str(), &a) != 1) return false;
    const uint32_t v = ntohl(a.s_addr), x = v >> 24, y = v >> 16 & 255;
    return x == 10 || x == 127 || (x == 192 && y == 168) || (x == 172 && y >= 16 && y < 32) || (x == 169 && y == 254);
}
std::string sha256(const std::string& t) {
    unsigned char h[32]; if (::mbedtls_sha256(reinterpret_cast<const unsigned char*>(t.data()), t.size(), h, 0) != 0) throw Error("There is not sufficient memory");
    std::string s; for (unsigned char c : h) { s += "0123456789abcdef"[c >> 4]; s += "0123456789abcdef"[c & 15]; } return s;
}
std::string cleanName(const std::string& name) {
    std::string n; for (char c : name.substr(name.find_last_of("/\\") + 1)) { const auto u = static_cast<unsigned char>(c); if (u >= 32 && u != 127) n += std::strchr(":?*\"|%<>", c) ? '_' : c; }
    const size_t a = n.find_first_not_of(". "); if (a == std::string::npos) return "";
    n = n.substr(a); const size_t at = n.rfind('.'); if (at == std::string::npos || at + 1 == n.size()) return "";
    std::string b = n.substr(0, at), t = lower(n.substr(at + 1)); while (b.size() > 200 || (!b.empty() && b.back() == ' ')) b.pop_back();
    while (!b.empty() && (static_cast<unsigned char>(n[b.size()]) & 0xC0) == 0x80) b.pop_back();   // Not in the middle of a character
    return b.empty() || t.size() > 16 ? "" : b + "." + t;
}
std::string freeName(const std::string& folder, const std::string& name) {
    std::set<std::string> used; if (DIR* d = ::opendir(folder.c_str())) { while (const dirent* e = ::readdir(d)) used.insert(lower(e->d_name)); ::closedir(d); }
    const size_t at = name.rfind('.'); std::string n = name; for (int i = 1; used.count(lower(n)); ++i) n = name.substr(0, at) + "_" + std::to_string(i) + name.substr(at);
    return n;
}
struct Share::Client { int fd = -1; std::string from; bool in = false, end = false; Clock::time_point start = Clock::now(); std::thread thread; };

/// The files of one connection. The client sees one folder without other folders.
class Share::Session {
public:
    Session(Share& s, sftp_session f) : s_(s), f_(f) {}
    ~Session() { for (auto& h : open_) drop(*h); for (auto& [n, p] : waits_) ::unlink(p.c_str()); }
    void run() { while (sftp_client_message m = ::sftp_get_client_message(f_)) { const int r = answer(m); ::sftp_client_message_free(m); if (r != SSH_OK) break; } }
private:
    struct Open { int fd = -1, id = 0; bool write = false, folder = false, bad = false; std::string name, temp; int64_t size = 0, got = 0, checked = 0; std::vector<std::string> names; size_t at = 0; };
    static int status(sftp_client_message m, uint32_t code, const char* text) { return ::sftp_reply_status(m, code, text); }
    /// "" for the folder, or the name of a file. false: this place does not exist.
    static bool place(const char* path, std::string& out) {
        std::vector<std::string> parts; std::string p = path ? path : "", w;
        for (size_t i = 0; i <= p.size(); ++i) { if (i < p.size() && p[i] != '/') { w += p[i]; continue; } if (w == "..") { if (!parts.empty()) parts.pop_back(); } else if (!w.empty() && w != ".") parts.push_back(w); w.clear(); }
        out = parts.empty() ? "" : parts[0]; return parts.size() < 2;
    }
    std::string file(const std::string& n) const {          // The real path, or "" if the client must not see it
        if (const auto w = waits_.find(n); w != waits_.end()) return w->second;
        const auto a = names_.find(n); const std::string& r = a == names_.end() ? n : a->second;
        return r.empty() || r[0] == '.' || ours(r) ? "" : s_.o_.folder + "/" + r;
    }
    static void fill(sftp_attributes_struct& a, const struct stat& t) {
        a = {}; a.flags = SSH_FILEXFER_ATTR_SIZE | SSH_FILEXFER_ATTR_UIDGID | SSH_FILEXFER_ATTR_PERMISSIONS | SSH_FILEXFER_ATTR_ACMODTIME;
        a.size = S_ISDIR(t.st_mode) ? 0 : uint64_t(t.st_size); a.permissions = S_ISDIR(t.st_mode) ? 040755 : 0100644; a.atime = a.mtime = uint32_t(t.st_mtime);
    }
    int attributes(sftp_client_message m, const std::string& n) {
        struct stat t{}; const std::string p = n.empty() ? s_.o_.folder : file(n);
        if (p.empty() || ::lstat(p.c_str(), &t) != 0 || (!n.empty() && !S_ISREG(t.st_mode))) return status(m, SSH_FX_NO_SUCH_FILE, "No such file");
        sftp_attributes_struct a; fill(a, t); return ::sftp_reply_attr(m, &a);
    }
    bool permitted(const std::string& n) const { return std::find(s_.o_.types.begin(), s_.o_.types.end(), typeOf(n)) != s_.o_.types.end(); }
    static std::string inner(const std::string& n) { for (const char* e : {".filepart", ".part", ".tmp"}) if (n.ends_with(e)) return n.substr(0, n.size() - std::strlen(e)); return ""; }   // Some programs rename the file after the copy.
    bool space(int64_t more) const { struct statvfs v{}; return ::statvfs(s_.o_.folder.c_str(), &v) == 0 && int64_t(v.f_bavail) * int64_t(v.f_frsize) >= s_.o_.spare + more; }
    Open* find(sftp_client_message m) {
        void* h = m->handle ? ::sftp_handle(f_, m->handle) : nullptr;
        for (auto& o : open_) if (o.get() == h) return o.get();
        return nullptr;
    }
    int give(sftp_client_message m, std::unique_ptr<Open> o) {
        ssh_string h = ::sftp_handle_alloc(f_, o.get()); if (!h) { drop(*o); return status(m, SSH_FX_FAILURE, "Too many open files"); }
        const int r = ::sftp_reply_handle(m, h); ::ssh_string_free(h); open_.push_back(std::move(o)); return r;
    }
    void drop(Open& o) {
        if (o.fd >= 0) ::close(o.fd);
        o.fd = -1; if (o.write) { ::unlink(o.temp.c_str()); std::lock_guard<std::mutex> l(s_.m_); s_.now_.erase(o.id); }
    }
    /// Gives the complete file its name in the app.
    bool commit(const std::string& temp, const std::string& name) {
        const std::string c = cleanName(name); if (c.empty()) return false;
        std::lock_guard<std::mutex> one(s_.commit_); const std::string n = freeName(s_.o_.folder, c);
        if (::rename(temp.c_str(), (s_.o_.folder + "/" + n).c_str()) != 0) return false;
        names_[name] = n; std::lock_guard<std::mutex> l(s_.m_); s_.done_.push_back(n); return true;
    }
    int openFile(sftp_client_message m) {
        std::string n; if (!place(m->filename, n) || n.empty()) return status(m, SSH_FX_NO_SUCH_FILE, "No such file");
        if (open_.size() >= OPEN) return status(m, SSH_FX_FAILURE, "Too many open files");
        const std::string p = file(n); auto o = std::make_unique<Open>(); o->name = n;
        if (!(m->flags & (SSH_FXF_WRITE | SSH_FXF_APPEND | SSH_FXF_CREAT | SSH_FXF_TRUNC))) {
            struct stat t{}; if (!p.empty()) o->fd = ::open(p.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
            if (o->fd < 0 || ::fstat(o->fd, &t) != 0 || !S_ISREG(t.st_mode)) { drop(*o); return status(m, SSH_FX_NO_SUCH_FILE, "No such file"); }
            return give(m, std::move(o));
        }
        const bool there = !p.empty() && ::access(p.c_str(), F_OK) == 0;
        if (there && m->flags & (SSH_FXF_APPEND | SSH_FXF_EXCL)) return status(m, SSH_FX_FAILURE, "The file exists. The app cannot change or continue it");
        if (!there && !(m->flags & SSH_FXF_CREAT)) return status(m, SSH_FX_NO_SUCH_FILE, "No such file");
        const std::string in = inner(n); if (!permitted(n) && (in.empty() || !permitted(in))) return status(m, SSH_FX_PERMISSION_DENIED, "The app cannot read this type of file");
        if (!space(0)) return status(m, SSH_FX_FAILURE, "The storage of the headset is full");
        { std::lock_guard<std::mutex> l(s_.m_); o->id = ++s_.number_; }
        o->write = true; o->temp = s_.o_.folder + "/share_" + std::to_string(o->id) + ".part"; o->fd = ::open(o->temp.c_str(), O_RDWR | O_CREAT | O_TRUNC | O_CLOEXEC | O_NOFOLLOW, 0600);
        if (o->fd < 0) { o->write = false; return status(m, SSH_FX_FAILURE, "The headset cannot write the file"); }
        { std::lock_guard<std::mutex> l(s_.m_); s_.now_[o->id] = {n, 0}; }
        return give(m, std::move(o));
    }
    int closeFile(sftp_client_message m) {
        Open* o = find(m); if (!o) return status(m, SSH_FX_INVALID_HANDLE, "Incorrect handle");
        ::sftp_handle_remove(f_, o); const auto at = std::find_if(open_.begin(), open_.end(), [&](auto& x) { return x.get() == o; }); const std::unique_ptr<Open> keep = std::move(*at); open_.erase(at);
        if (!o->write) { drop(*o); return status(m, SSH_FX_OK, "OK"); }
        const bool full = !o->bad && o->size > 0 && o->got >= o->size; const bool closed = ::close(o->fd) == 0; o->fd = -1; bool ok = false;
        if (full && closed) {
            if (permitted(o->name)) ok = commit(o->temp, o->name);
            else { const std::string w = o->temp + ".wait.part"; ok = ::rename(o->temp.c_str(), w.c_str()) == 0; if (ok) { if (const auto old = waits_.find(o->name); old != waits_.end()) ::unlink(old->second.c_str()); waits_[o->name] = w; } }
        }
        drop(*o); return ok ? status(m, SSH_FX_OK, "OK") : status(m, SSH_FX_FAILURE, o->size == 0 ? "The file is empty" : "The file is not complete");
    }
    int rename(sftp_client_message m) {
        std::string a, b; const char* to = ::sftp_client_message_get_data(m);
        if (!place(m->filename, a) || !place(to, b) || b.empty()) return status(m, SSH_FX_NO_SUCH_FILE, "No such file");
        const auto w = waits_.find(a); if (w == waits_.end()) return denied(m);
        if (!permitted(b)) return status(m, SSH_FX_PERMISSION_DENIED, "The app cannot read this type of file");
        if (!commit(w->second, b)) return status(m, SSH_FX_FAILURE, "The headset cannot write the file");
        waits_.erase(w); return status(m, SSH_FX_OK, "OK");
    }
    static int denied(sftp_client_message m) { return status(m, SSH_FX_PERMISSION_DENIED, "You can read files and add new files. You cannot change or delete them"); }
    int readFile(sftp_client_message m) {
        Open* o = find(m); if (!o || o->folder) return status(m, SSH_FX_INVALID_HANDLE, "Incorrect handle");
        buffer_.resize(std::min<size_t>(m->len, 256 << 10)); const ssize_t n = ::pread(o->fd, buffer_.data(), buffer_.size(), off_t(m->offset));
        return n < 0 ? status(m, SSH_FX_FAILURE, "The headset cannot read the file") : n == 0 ? status(m, SSH_FX_EOF, "End of the file") : ::sftp_reply_data(m, buffer_.data(), int(n));
    }
    int writeFile(sftp_client_message m) {
        Open* o = find(m); if (!o || !o->write) return status(m, SSH_FX_INVALID_HANDLE, "Incorrect handle");
        const size_t n = m->data ? ::ssh_string_len(m->data) : 0; if (m->offset > uint64_t(1) << 42) { o->bad = true; return status(m, SSH_FX_FAILURE, "The file is too large"); }
        const int64_t end = int64_t(m->offset) + int64_t(n);
        if (end > o->checked) { if (!space(end - o->size + (16 << 20))) { o->bad = true; return status(m, SSH_FX_FAILURE, "The storage of the headset is full"); } o->checked = end + (16 << 20); }
        const char* d = static_cast<const char*>(::ssh_string_data(m->data)); size_t k = 0;
        while (k < n) { const ssize_t w = ::pwrite(o->fd, d + k, n - k, off_t(m->offset + k)); if (w <= 0) { if (w < 0 && errno == EINTR) continue; o->bad = true; return status(m, SSH_FX_FAILURE, "The storage of the headset is full"); } k += size_t(w); }
        o->got += int64_t(n); o->size = std::max(o->size, end); { std::lock_guard<std::mutex> l(s_.m_); s_.now_[o->id].done = o->got; }
        return status(m, SSH_FX_OK, "OK");
    }
    int openFolder(sftp_client_message m) {
        std::string n; if (!place(m->filename, n) || !n.empty()) return status(m, SSH_FX_NO_SUCH_FILE, "No such folder");
        if (open_.size() >= OPEN) return status(m, SSH_FX_FAILURE, "Too many open files");
        auto o = std::make_unique<Open>(); o->folder = true;
        if (DIR* d = ::opendir(s_.o_.folder.c_str())) { while (const dirent* e = ::readdir(d)) if (e->d_name[0] != '.' && !ours(e->d_name)) o->names.emplace_back(e->d_name); ::closedir(d); }
        for (auto& [w, p] : waits_) o->names.push_back(w);
        std::sort(o->names.begin(), o->names.end()); return give(m, std::move(o));
    }
    int readFolder(sftp_client_message m) {
        Open* o = find(m); if (!o || !o->folder) return status(m, SSH_FX_INVALID_HANDLE, "Incorrect handle");
        int count = 0;
        while (o->at < o->names.size() && count < 50) {
            const std::string& n = o->names[o->at++]; const auto w = waits_.find(n); const std::string p = w == waits_.end() ? s_.o_.folder + "/" + n : w->second;
            struct stat t{}; if (::lstat(p.c_str(), &t) != 0 || !S_ISREG(t.st_mode)) continue;
            sftp_attributes_struct a; fill(a, t); char date[32] = ""; tm g{}; if (::localtime_r(&t.st_mtime, &g)) ::strftime(date, sizeof date, "%b %e  %Y", &g);
            const std::string line = "-rw-r--r--    1 occucad  occucad  " + std::to_string(t.st_size) + " " + date + " " + n;
            if (::sftp_reply_names_add(m, n.c_str(), line.c_str(), &a) != 0) return SSH_ERROR;
            ++count;
        }
        return count == 0 ? status(m, SSH_FX_EOF, "End of the folder") : ::sftp_reply_names(m);
    }
    int answer(sftp_client_message m) {
        std::string n;
        switch (::sftp_client_message_get_type(m)) {
            case SSH_FXP_REALPATH: { if (!place(m->filename, n)) return status(m, SSH_FX_NO_SUCH_FILE, "No such file"); return ::sftp_reply_name(m, ("/" + n).c_str(), nullptr); }
            case SSH_FXP_STAT: case SSH_FXP_LSTAT: return place(m->filename, n) ? attributes(m, n) : status(m, SSH_FX_NO_SUCH_FILE, "No such file");
            case SSH_FXP_FSTAT: {
                Open* o = find(m); struct stat t{}; if (!o) return status(m, SSH_FX_INVALID_HANDLE, "Incorrect handle");
                if (o->folder) return attributes(m, "");
                if (::fstat(o->fd, &t) != 0) return status(m, SSH_FX_FAILURE, "The headset cannot read the file");
                sftp_attributes_struct a; fill(a, t); return ::sftp_reply_attr(m, &a);
            }
            case SSH_FXP_SETSTAT: { struct stat t{}; const bool good = place(m->filename, n) && !file(n).empty() && ::lstat(file(n).c_str(), &t) == 0; return good ? status(m, SSH_FX_OK, "OK") : status(m, SSH_FX_NO_SUCH_FILE, "No such file"); }   // The app keeps its own time and mode.
            case SSH_FXP_FSETSTAT: return find(m) ? status(m, SSH_FX_OK, "OK") : status(m, SSH_FX_INVALID_HANDLE, "Incorrect handle");
            case SSH_FXP_OPEN: return openFile(m);
            case SSH_FXP_CLOSE: return closeFile(m);
            case SSH_FXP_READ: return readFile(m);
            case SSH_FXP_WRITE: return writeFile(m);
            case SSH_FXP_OPENDIR: return openFolder(m);
            case SSH_FXP_READDIR: return readFolder(m);
            case SSH_FXP_RENAME: return rename(m);
            case SSH_FXP_REMOVE: { const auto w = place(m->filename, n) ? waits_.find(n) : waits_.end(); if (w == waits_.end()) return denied(m); ::unlink(w->second.c_str()); waits_.erase(w); return status(m, SSH_FX_OK, "OK"); }
            case SSH_FXP_MKDIR: case SSH_FXP_RMDIR: case SSH_FXP_SYMLINK: return denied(m);
            case SSH_FXP_EXTENDED: if (const char* e = ::sftp_client_message_get_submessage(m); e && std::strcmp(e, "posix-rename@openssh.com") == 0) return rename(m); [[fallthrough]];
            default: return status(m, SSH_FX_OP_UNSUPPORTED, "The app does not know this command");
        }
    }
    Share& s_; sftp_session f_; std::vector<std::unique_ptr<Open>> open_; std::vector<char> buffer_;
    std::map<std::string, std::string> names_, waits_;      // The name that the client gave -> the name in the app. Files that wait for their final name -> path
};

Share::Share(ShareOptions o) : o_(std::move(o)) {
    static const int started = ::ssh_init(); if (started != 0) throw Error("There is not sufficient memory");
    if (o_.user.empty() || o_.hash.size() != 64) throw Error("The user name and the password are necessary");
    ssh_key k = nullptr;
    if (::ssh_pki_import_privkey_file(o_.key_file.c_str(), nullptr, nullptr, nullptr, &k) != SSH_OK) {
        k = nullptr; const mode_t old = ::umask(077); ::unlink(o_.key_file.c_str());
        const bool good = ::ssh_pki_generate_key(SSH_KEYTYPE_ED25519, nullptr, &k) == SSH_OK && ::ssh_pki_export_privkey_file(k, nullptr, nullptr, nullptr, o_.key_file.c_str()) == SSH_OK; ::umask(old);
        if (!good) { ::ssh_key_free(k); throw Error("The headset cannot write the key of the server"); }
    }
    unsigned char* h = nullptr; size_t n = 0; if (::ssh_get_publickey_hash(k, SSH_PUBLICKEY_HASH_SHA256, &h, &n) == 0 && n == 32) print_ = occunet::fingerprint(h);
    ::ssh_clean_pubkey_hash(&h); ssh_bind b = ::ssh_bind_new(); const bool no = false;
    if (!b || ::ssh_bind_options_set(b, SSH_BIND_OPTIONS_PROCESS_CONFIG, &no) != 0 || ::ssh_bind_options_set(b, SSH_BIND_OPTIONS_IMPORT_KEY, k) != 0) { ::ssh_key_free(k); if (b) ::ssh_bind_free(b); throw Error("The server cannot use its key"); }
    bind_ = b;
    for (int p : o_.ports) {
        fd_ = ::socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0); const int on = 1; ::setsockopt(fd_, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);
        sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(uint16_t(p)); ::inet_pton(AF_INET, o_.address.c_str(), &a.sin_addr);
        if (::bind(fd_, reinterpret_cast<sockaddr*>(&a), sizeof a) == 0 && ::listen(fd_, 8) == 0) { port_ = p; break; }
        ::close(fd_); fd_ = -1;
    }
    if (fd_ < 0) { ::ssh_bind_free(b); throw Error("The server cannot use the network"); }
    if (DIR* d = ::opendir(o_.folder.c_str())) { while (const dirent* e = ::readdir(d)) if (const std::string f = e->d_name; ours(f) && f.starts_with("share_")) ::unlink((o_.folder + "/" + f).c_str()); ::closedir(d); }   // The app stopped during a copy.
    thread_ = std::thread([this] { loop(); });
}
Share::~Share() {
    stop_ = true; thread_.join(); ::close(fd_);
    { std::lock_guard<std::mutex> l(m_); for (auto& c : clients_) if (c->fd >= 0) ::shutdown(c->fd, SHUT_RDWR); }
    for (auto& c : clients_) c->thread.join();
    ::ssh_bind_free(static_cast<ssh_bind>(bind_));
}
std::vector<std::string> Share::take() { std::lock_guard<std::mutex> l(m_); return std::exchange(done_, {}); }
std::vector<Transfer> Share::now() { std::lock_guard<std::mutex> l(m_); std::vector<Transfer> v; for (auto& [i, t] : now_) v.push_back(t); return v; }
int Share::clients() { std::lock_guard<std::mutex> l(m_); return int(std::count_if(clients_.begin(), clients_.end(), [](auto& c) { return c->in && !c->end; })); }
void Share::loop() {
    while (!stop_) {
        {
            std::vector<std::unique_ptr<Client>> old; std::lock_guard<std::mutex> l(m_);
            for (auto& c : clients_) { if (c->end) old.push_back(std::move(c)); else if (!c->in && c->fd >= 0 && Clock::now() - c->start > std::chrono::seconds(LOGIN)) ::shutdown(c->fd, SHUT_RDWR); }
            std::erase(clients_, nullptr); for (auto& c : old) c->thread.join();     // The last step of the thread does not need the lock.
        }
        pollfd p{fd_, POLLIN, 0}; if (::poll(&p, 1, 100) <= 0) continue;
        sockaddr_in a{}; socklen_t n = sizeof a; const int fd = ::accept4(fd_, reinterpret_cast<sockaddr*>(&a), &n, SOCK_CLOEXEC); if (fd < 0) continue;
        char t[INET_ADDRSTRLEN] = ""; ::inet_ntop(AF_INET, &a.sin_addr, t, sizeof t);
        std::lock_guard<std::mutex> l(m_); const auto w = wrong_.find(t);
        if (!isLocal(t) || int(clients_.size()) >= CLIENTS || (w != wrong_.end() && w->second >= TRIES)) { ::close(fd); continue; }
        auto c = std::make_unique<Client>(); c->fd = fd; c->from = t; Client* q = c.get(); clients_.push_back(std::move(c)); q->thread = std::thread([this, q] { serve(*q); });
    }
}
void Share::serve(Client& c) {
    sigset_t g; sigemptyset(&g); sigaddset(&g, SIGPIPE); ::pthread_sigmask(SIG_BLOCK, &g, nullptr);   // A connection that ends must not stop the app.
    ssh_session s = ::ssh_new(); bool taken = false;
    const auto work = [&] {
        long wait = LOGIN; const bool no = false; if (!s || ::ssh_options_set(s, SSH_OPTIONS_TIMEOUT, &wait) != 0 || ::ssh_options_set(s, SSH_OPTIONS_PROCESS_CONFIG, &no) != 0) return;
        { std::lock_guard<std::mutex> l(m_); if (::ssh_bind_accept_fd(static_cast<ssh_bind>(bind_), s, c.fd) != SSH_OK) return; taken = true; }
        ::ssh_set_auth_methods(s, SSH_AUTH_METHOD_PASSWORD); if (::ssh_handle_key_exchange(s) != SSH_OK) return;
        bool in = false; int bad = 0; ssh_channel ch = nullptr; bool sftp = false;
        while (!stop_ && !sftp) {
            ssh_message m = ::ssh_message_get(s); if (!m) return;
            const int type = ::ssh_message_type(m), sub = ::ssh_message_subtype(m); bool answered = false;
            if (type == SSH_REQUEST_AUTH && sub == SSH_AUTH_METHOD_PASSWORD && !in) {
                const char* u = ::ssh_message_auth_user(m); const char* p = ::ssh_message_auth_password(m); const std::string user = u ? u : "";
                const bool hash = same(sha256(user + ":" + o_.realm + ":" + (p ? p : "")), o_.hash), name = same(user, o_.user); std::unique_lock<std::mutex> l(m_);
                if (hash && name && wrong_[c.from] < TRIES) { in = c.in = true; l.unlock(); ::ssh_message_auth_reply_success(m, 0); answered = true; wait = IDLE; ::ssh_options_set(s, SSH_OPTIONS_TIMEOUT, &wait); }
                else { const int all = ++wrong_[c.from]; l.unlock(); for (int i = 0; i < 10 && !stop_; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100)); if (++bad >= 3 || all >= TRIES) { ::ssh_message_free(m); return; } }
            } else if (in && type == SSH_REQUEST_CHANNEL_OPEN && sub == SSH_CHANNEL_SESSION && !ch) { ch = ::ssh_message_channel_request_open_reply_accept(m); answered = ch != nullptr; }
            else if (in && ch && type == SSH_REQUEST_CHANNEL && sub == SSH_CHANNEL_REQUEST_SUBSYSTEM && std::strcmp(::ssh_message_channel_request_subsystem(m), "sftp") == 0) { ::ssh_message_channel_request_reply_success(m); answered = sftp = true; }
            if (!answered) { if (type == SSH_REQUEST_AUTH) ::ssh_message_auth_set_methods(m, SSH_AUTH_METHOD_PASSWORD); ::ssh_message_reply_default(m); }
            ::ssh_message_free(m);
        }
        if (!sftp) return;
        sftp_session f = ::sftp_server_new(s, ch); if (!f) return;
        if (::sftp_server_init(f) == 0) Session(*this, f).run();
        ::sftp_server_free(f); ::ssh_channel_request_send_exit_status(ch, 0); ::ssh_channel_send_eof(ch); ::ssh_channel_close(ch);
        wait = 2; ::ssh_options_set(s, SSH_OPTIONS_TIMEOUT, &wait); while (ssh_message m = ::ssh_message_get(s)) ::ssh_message_free(m);   // The client ends the connection. If not, it shows an error.
        ::ssh_channel_free(ch);
    };
    try { work(); } catch (const std::exception&) {}
    std::lock_guard<std::mutex> l(m_);       // The socket closes here, so a different thread must not use its number.
    if (s) { ::ssh_disconnect(s); ::ssh_free(s); }
    if (!taken) ::close(c.fd);
    c.fd = -1; c.end = true;
}
}
