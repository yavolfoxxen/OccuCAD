// SPDX-License-Identifier: LGPL-2.1-or-later
// SFTP, and a shell through SSH for a server without SFTP. The shell needs only ls, cat and wc.
#include "net.h"
#include <cstring>
#include <libssh2.h>
#include <libssh2_sftp.h>
#include <poll.h>
#include <unistd.h>
namespace occunet {
namespace {
constexpr size_t BLOCK = 256 << 10;
class Ssh : public Link {
public:
    Ssh(const Server& s, Stop& stop) : stop_(stop), fd_(openSocket(s.host, s.port > 0 ? s.port : 22, stop)) {
        try { login(s); } catch (...) { end(); throw; }
    }
    ~Ssh() override { end(); }
    std::string home() override {
        if (!sftp_) { const std::string p = run("pwd"); return p.substr(0, p.find_last_not_of("\r\n") + 1); }
        char b[4096]; const int n = wait([&] { return ::libssh2_sftp_realpath(sftp_, ".", b, sizeof b - 1); }); return n > 0 ? std::string(b, size_t(n)) : "/";
    }
    std::vector<Entry> list(const std::string& path) override {
        if (!sftp_) {   // A link that has no target gives an error for its name only.
            int code = 0; const std::string t = run("cd " + quote(path) + " && { ls -1ApL 2>/dev/null; true; }", &code); if (code != 0) throw Error("The server does not open this folder");
            return parseLs(t);
        }
        Handle d(*this, path, true); std::vector<Entry> out; std::vector<char> b(4096);
        for (;;) {
            LIBSSH2_SFTP_ATTRIBUTES a{}; const int n = wait([&] { return ::libssh2_sftp_readdir(d.h, b.data(), b.size(), &a); });
            if (n == 0) break;
            if (n < 0) throw Error("The server does not open this folder");
            Entry e; e.name.assign(b.data(), size_t(n)); if (e.name == "." || e.name == "..") continue;
            if (a.flags & LIBSSH2_SFTP_ATTR_PERMISSIONS && LIBSSH2_SFTP_S_ISLNK(a.permissions)) {
                const std::string p = path + "/" + e.name; if (wait([&] { return ::libssh2_sftp_stat_ex(sftp_, p.c_str(), unsigned(p.size()), LIBSSH2_SFTP_STAT, &a); }) != 0) continue;
            }
            e.folder = a.flags & LIBSSH2_SFTP_ATTR_PERMISSIONS && LIBSSH2_SFTP_S_ISDIR(a.permissions);
            if (a.flags & LIBSSH2_SFTP_ATTR_SIZE && !e.folder) e.size = int64_t(a.filesize);
            if (a.flags & LIBSSH2_SFTP_ATTR_ACMODTIME) e.time = int64_t(a.mtime);
            out.push_back(std::move(e));
        }
        return out;
    }
    void get(const std::string& path, const std::string& to, const Progress& progress) override {
        NewFile f(to); std::vector<char> b(BLOCK);
        if (!sftp_) {
            int code = 0; const std::string t = run("wc -c < " + quote(path), &code); const size_t a = t.find_first_of("0123456789");
            if (code != 0 || a == std::string::npos) throw Error("The server does not open this file");
            const int64_t size = std::strtoll(t.c_str() + a, nullptr, 10);
            exec("cat < " + quote(path), &code, [&](const char* d, size_t n) { f.write(d, n); progress(f.done(), size); });
            if (code != 0) throw Error("The server does not open this file");
            f.finish(size); return;
        }
        Handle h(*this, path, false); LIBSSH2_SFTP_ATTRIBUTES a{}; int64_t size = -1;
        if (wait([&] { return ::libssh2_sftp_fstat_ex(h.h, &a, 0); }) == 0 && a.flags & LIBSSH2_SFTP_ATTR_SIZE) size = int64_t(a.filesize);
        for (;;) {
            const ssize_t n = wait([&] { return ::libssh2_sftp_read(h.h, b.data(), b.size()); });
            if (n < 0) throw Error("The connection to the server stopped");
            if (n == 0) break;
            f.write(b.data(), size_t(n)); progress(f.done(), size);
        }
        f.finish(size);
    }
private:
    struct Handle {
        Ssh& s; LIBSSH2_SFTP_HANDLE* h;
        Handle(Ssh& s_, const std::string& p, bool folder) : s(s_), h(nullptr) {
            h = s.make([&] { return ::libssh2_sftp_open_ex(s.sftp_, p.c_str(), unsigned(p.size()), LIBSSH2_FXF_READ, 0, folder ? LIBSSH2_SFTP_OPENDIR : LIBSSH2_SFTP_OPENFILE); });
            if (!h) throw Error(folder ? "The server does not open this folder" : "The server does not open this file");
        }
        ~Handle() { s.quiet([&] { return ::libssh2_sftp_close_handle(h); }); }
    };
    void ready() {     // Waits until the socket can continue.
        const int d = ::libssh2_session_block_directions(s_); short e = 0; if (d & LIBSSH2_SESSION_BLOCK_INBOUND) e |= POLLIN; if (d & LIBSSH2_SESSION_BLOCK_OUTBOUND) e |= POLLOUT;
        if (!waitFor(fd_, e ? e : short(POLLIN), TIMEOUT * 1000, stop_)) throw Error("The server does not answer");
    }
    template <class F> auto wait(F f) -> decltype(f()) { for (;;) { if (stop_) throw Stopped(); const auto r = f(); if (r != LIBSSH2_ERROR_EAGAIN) return r; ready(); } }
    template <class F> auto make(F f) -> decltype(f()) { for (;;) { if (stop_) throw Stopped(); const auto r = f(); if (r || ::libssh2_session_last_errno(s_) != LIBSSH2_ERROR_EAGAIN) return r; ready(); } }
    template <class F> void quiet(F f) { for (int i = 0; i < 20 && f() == LIBSSH2_ERROR_EAGAIN; ++i) { pollfd p{fd_, POLLIN, 0}; ::poll(&p, 1, 50); } }   // For the end: no error, and not more than 1 s
    void exec(const std::string& cmd, int* code, const std::function<void(const char*, size_t)>& out) {
        LIBSSH2_CHANNEL* c = make([&] { return ::libssh2_channel_open_session(s_); }); if (!c) throw Error("The server permits no shell");
        struct End { Ssh& s; LIBSSH2_CHANNEL* c; ~End() { s.quiet([&] { return ::libssh2_channel_free(c); }); } } end{*this, c};
        ::libssh2_channel_handle_extended_data2(c, LIBSSH2_CHANNEL_EXTENDED_DATA_IGNORE);
        if (wait([&] { return ::libssh2_channel_exec(c, cmd.c_str()); }) != 0) throw Error("The server permits no shell");
        std::vector<char> b(BLOCK);
        for (;;) { const ssize_t n = wait([&] { return ::libssh2_channel_read(c, b.data(), b.size()); }); if (n < 0) throw Error("The connection to the server stopped"); if (n == 0 && ::libssh2_channel_eof(c)) break; if (n > 0) out(b.data(), size_t(n)); }
        wait([&] { return ::libssh2_channel_close(c); }); wait([&] { return ::libssh2_channel_wait_closed(c); });
        if (code) *code = ::libssh2_channel_get_exit_status(c);
    }
    std::string run(const std::string& cmd, int* code = nullptr) { std::string t; exec(cmd, code, [&](const char* d, size_t n) { t.append(d, n); if (t.size() > 32u << 20) throw Error("The folder has too many files"); }); return t; }
    static void answers(const char*, int, const char*, int, int n, const LIBSSH2_USERAUTH_KBDINT_PROMPT*, LIBSSH2_USERAUTH_KBDINT_RESPONSE* r, void** self) {
        const std::string& p = static_cast<Ssh*>(*self)->password_;
        for (int i = 0; i < n; ++i) { r[i].text = ::strdup(p.c_str()); r[i].length = unsigned(p.size()); }
    }
    void login(const Server& s) {
        s_ = ::libssh2_session_init_ex(nullptr, nullptr, nullptr, this); if (!s_) throw Error("There is not sufficient memory");
        ::libssh2_session_set_blocking(s_, 0);
        if (const int e = wait([&] { return ::libssh2_session_handshake(s_, fd_); })) throw Error(e == LIBSSH2_ERROR_KEX_FAILURE || e == LIBSSH2_ERROR_METHOD_NONE ? "The server and the app have no common encryption. The server needs an RSA or ECDSA key" : "This is not an SSH server. Examine the port");
        const char* h = ::libssh2_hostkey_hash(s_, LIBSSH2_HOSTKEY_HASH_SHA256); if (!h) throw Error("The server has no key");
        const std::string key = fingerprint(reinterpret_cast<const unsigned char*>(h)); if (key != s.key) throw UnknownKey(key);
        password_ = s.password; const unsigned un = unsigned(s.user.size());
        int e = wait([&] { return ::libssh2_userauth_password_ex(s_, s.user.c_str(), un, s.password.c_str(), unsigned(s.password.size()), nullptr); });
        if (e != 0 && !::libssh2_userauth_authenticated(s_)) {     // Some servers ask for the password as a question.
            const char* l = make([&] { return ::libssh2_userauth_list(s_, s.user.c_str(), un); });
            if (l && std::strstr(l, "keyboard-interactive")) e = wait([&] { return ::libssh2_userauth_keyboard_interactive_ex(s_, s.user.c_str(), un, answers); });
            else if (l && !std::strstr(l, "password")) throw Error("The server does not permit a login with a password");
        }
        if (!::libssh2_userauth_authenticated(s_)) throw Error("The user name or the password is not correct");
        if (s.type == "sftp") { sftp_ = make([&] { return ::libssh2_sftp_init(s_); }); if (!sftp_) throw Error("The server has no SFTP. Select \"SSH shell\""); }
    }
    void end() {
        if (sftp_) quiet([&] { return ::libssh2_sftp_shutdown(sftp_); });
        if (s_) { quiet([&] { return ::libssh2_session_disconnect(s_, "End"); }); quiet([&] { return ::libssh2_session_free(s_); }); }
        ::close(fd_);
    }
    Stop& stop_; int fd_; LIBSSH2_SESSION* s_ = nullptr; LIBSSH2_SFTP* sftp_ = nullptr; std::string password_;
};
}
std::unique_ptr<Link> connectSsh(const Server& s, Stop& stop) { static const int started = ::libssh2_init(0); if (started != 0) throw Error("There is not sufficient memory"); return std::make_unique<Ssh>(s, stop); }
}
