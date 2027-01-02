// SPDX-License-Identifier: LGPL-2.1-or-later
// SFTP, and a shell through SSH for a server without SFTP. The shell needs only ls, cat and wc.
#include "net.h"
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <libssh/callbacks.h>
#include <libssh/libssh.h>
#include <libssh/sftp.h>
#include <mutex>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>
namespace occunet {
namespace {
constexpr size_t BLOCK = 128 << 10, PIECE = 32000, AHEAD = 32;   // Bytes, bytes of one request, requests that wait for an answer
/// The functions of libssh wait for the server. This thread ends the connection if the user stops them.
class Guard {
public:
    Guard(int fd, Stop& stop) : t_([this, fd, &stop] {
        std::unique_lock<std::mutex> l(m_); int n = 0;
        while (!w_.wait_for(l, std::chrono::milliseconds(50), [this] { return end_; })) { n = stop ? n + 1 : 0; if (n == 6) ::shutdown(fd, SHUT_RDWR); }
    }) {}
    ~Guard() { { std::lock_guard<std::mutex> l(m_); end_ = true; } w_.notify_all(); t_.join(); }
private:
    std::mutex m_; std::condition_variable w_; bool end_ = false; std::thread t_;
};
class Ssh : public Link {
public:
    Ssh(const Server& s, Stop& stop) : stop_(stop), fd_(openSocket(s.host, s.port > 0 ? s.port : 22, stop)) {
        try { guard_ = std::make_unique<Guard>(fd_, stop); login(s); } catch (...) { end(); throw; }
    }
    ~Ssh() override { end(); }
    std::string home() override {
        if (!sftp_) { const std::string p = run("pwd"); return p.substr(0, p.find_last_not_of("\r\n") + 1); }
        char* p = ::sftp_canonicalize_path(sftp_, "."); const std::string r = p ? p : "/"; ::ssh_string_free_char(p); return r;
    }
    std::vector<Entry> list(const std::string& path) override {
        if (!sftp_) {   // A link that has no target gives an error for its name only.
            int code = 0; const std::string t = run("cd " + quote(path) + " && { ls -1ApL 2>/dev/null; true; }", &code); if (code != 0) throw Error("The server does not open this folder");
            return parseLs(t);
        }
        const std::unique_ptr<sftp_dir_struct, int (*)(sftp_dir)> d(::sftp_opendir(sftp_, path.c_str()), ::sftp_closedir); if (!d) fail("The server does not open this folder");
        std::vector<Entry> out;
        for (;;) {
            Attributes a(::sftp_readdir(sftp_, d.get()), ::sftp_attributes_free); if (!a) break;
            Entry e; e.name = a->name ? a->name : ""; if (e.name.empty() || e.name == "." || e.name == "..") continue;
            if (a->type == SSH_FILEXFER_TYPE_SYMLINK) { a.reset(::sftp_stat(sftp_, (path + "/" + e.name).c_str())); if (!a) { if (stop_ || !::ssh_is_connected(s_)) fail(""); continue; } }
            e.folder = a->type == SSH_FILEXFER_TYPE_DIRECTORY;
            if (a->flags & SSH_FILEXFER_ATTR_SIZE && !e.folder) e.size = int64_t(a->size);
            if (a->flags & SSH_FILEXFER_ATTR_ACMODTIME) e.time = int64_t(a->mtime);
            out.push_back(std::move(e));
        }
        if (!::sftp_dir_eof(d.get())) fail("The server does not open this folder");
        return out;
    }
    void get(const std::string& path, const std::string& to, const Progress& progress) override {
        NewFile f(to);
        if (!sftp_) {
            int code = 0; const std::string t = run("wc -c < " + quote(path), &code); const size_t a = t.find_first_of("0123456789");
            if (code != 0 || a == std::string::npos) throw Error("The server does not open this file");
            const int64_t size = std::strtoll(t.c_str() + a, nullptr, 10);
            exec("cat < " + quote(path), &code, [&](const char* d, size_t n) { f.write(d, n); progress(f.done(), size); });
            if (code != 0) throw Error("The server does not open this file");
            f.finish(size); return;
        }
        const std::unique_ptr<sftp_file_struct, int (*)(sftp_file)> h(::sftp_open(sftp_, path.c_str(), 0, 0), ::sftp_close); if (!h) fail("The server does not open this file");   // 0: O_RDONLY
        int64_t size = -1; if (const Attributes a(::sftp_fstat(h.get()), ::sftp_attributes_free); a && a->flags & SSH_FILEXFER_ATTR_SIZE) size = int64_t(a->size);
        // Many requests are on their way at the same time. The answers arrive in the same sequence.
        struct Ahead { std::deque<sftp_aio> q; ~Ahead() { for (sftp_aio a : q) ::sftp_aio_free(a); } } ahead; std::vector<char> b(PIECE); bool last = false; int64_t asked = 0;
        for (;;) {
            if (stop_) throw Stopped();
            while (!last && ahead.q.size() < AHEAD && (ahead.q.empty() || size < 0 || asked < size)) { sftp_aio a = nullptr; const ssize_t n = ::sftp_aio_begin_read(h.get(), PIECE, &a); if (n <= 0) fail("The connection to the server stopped"); ahead.q.push_back(a); asked += n; }
            if (ahead.q.empty()) break;
            sftp_aio a = ahead.q.front(); ahead.q.pop_front(); const ssize_t n = ::sftp_aio_wait_read(&a, b.data(), b.size());
            if (n < 0) fail("The connection to the server stopped");
            if (last) continue;        // Only reads the answers that are on their way
            if (n == 0) { last = true; continue; }
            f.write(b.data(), size_t(n)); progress(f.done(), size);
            if (f.done() < asked && size_t(n) < PIECE && f.done() != size) {   // A short answer: the next requests have an incorrect position.
                for (sftp_aio x : ahead.q) { if (::sftp_aio_wait_read(&x, b.data(), b.size()) < 0) fail("The connection to the server stopped"); }
                ahead.q.clear(); ::sftp_seek64(h.get(), uint64_t(f.done())); asked = f.done();
            }
        }
        f.finish(size);
    }
private:
    using Attributes = std::unique_ptr<sftp_attributes_struct, void (*)(sftp_attributes)>;
    [[noreturn]] void fail(const std::string& text) { if (stop_) throw Stopped(); throw Error(::ssh_is_connected(s_) ? text : "The connection to the server stopped"); }
    void exec(const std::string& cmd, int* code, const std::function<void(const char*, size_t)>& out) {
        struct End { void operator()(ssh_channel c) const { ::ssh_channel_free(c); } };
        const std::unique_ptr<ssh_channel_struct, End> keep(::ssh_channel_new(s_)); ssh_channel c = keep.get();
        if (!c || ::ssh_channel_open_session(c) != SSH_OK || ::ssh_channel_request_exec(c, cmd.c_str()) != SSH_OK) fail("The server permits no shell");
        std::vector<char> b(BLOCK);
        for (;;) {
            if (stop_) throw Stopped();
            const int n = ::ssh_channel_read_timeout(c, b.data(), uint32_t(b.size()), 0, TIMEOUT * 1000);
            if (n > 0) { out(b.data(), size_t(n)); continue; }
            if (n == 0 && ::ssh_channel_is_eof(c)) break;
            fail(n == 0 || n == SSH_AGAIN ? "The server does not answer" : "The connection to the server stopped");
        }
        ::ssh_channel_send_eof(c); uint32_t e = 255; if (::ssh_channel_get_exit_state(c, &e, nullptr, nullptr) != SSH_OK) e = 255;
        if (code) *code = int(e);
    }
    std::string run(const std::string& cmd, int* code = nullptr) { std::string t; exec(cmd, code, [&](const char* d, size_t n) { t.append(d, n); if (t.size() > 32u << 20) throw Error("The folder has too many files"); }); return t; }
    void login(const Server& s) {
        s_ = ::ssh_new(); if (!s_) throw Error("There is not sufficient memory");
        const bool no = false; const long wait = TIMEOUT;
        // The socket is open, so libssh does not use the name.
        if (::ssh_options_set(s_, SSH_OPTIONS_PROCESS_CONFIG, &no) != 0 || ::ssh_options_set(s_, SSH_OPTIONS_HOST, "server") != 0 || ::ssh_options_set(s_, SSH_OPTIONS_USER, s.user.empty() ? "anonymous" : s.user.c_str()) != 0 || ::ssh_options_set(s_, SSH_OPTIONS_FD, &fd_) != 0 || ::ssh_options_set(s_, SSH_OPTIONS_TIMEOUT, &wait) != 0)
            throw Error("The user name has an incorrect character");
        fd_owned_ = true;
        if (::ssh_connect(s_) != SSH_OK) { const std::string e = ::ssh_get_error(s_); if (stop_) throw Stopped(); throw Error(e.find("no match") != std::string::npos ? "The server and the app have no common encryption" : "This is not an SSH server. Examine the port"); }
        ssh_key k = nullptr; unsigned char* h = nullptr; size_t n = 0;
        const int r = ::ssh_get_server_publickey(s_, &k) == SSH_OK ? ::ssh_get_publickey_hash(k, SSH_PUBLICKEY_HASH_SHA256, &h, &n) : -1; ::ssh_key_free(k);
        if (r != 0 || n != 32) { ::ssh_clean_pubkey_hash(&h); throw Error("The server has no key"); }
        const std::string key = fingerprint(h); ::ssh_clean_pubkey_hash(&h); if (key != s.key) throw UnknownKey(key);
        int e = ::ssh_userauth_none(s_, nullptr);     // The server tells which methods it permits.
        if (e != SSH_AUTH_SUCCESS) {
            const int m = ::ssh_userauth_list(s_, nullptr);
            if (!(m & (SSH_AUTH_METHOD_PASSWORD | SSH_AUTH_METHOD_INTERACTIVE)) && e != SSH_AUTH_ERROR) throw Error("The server does not permit a login with a password");
            if (m & SSH_AUTH_METHOD_PASSWORD) e = ::ssh_userauth_password(s_, nullptr, s.password.c_str());
            if (e != SSH_AUTH_SUCCESS && e != SSH_AUTH_ERROR && m & SSH_AUTH_METHOD_INTERACTIVE) {   // Some servers ask for the password as a question.
                e = ::ssh_userauth_kbdint(s_, nullptr, nullptr);
                for (int i = 0; i < 5 && e == SSH_AUTH_INFO; ++i) { for (int q = ::ssh_userauth_kbdint_getnprompts(s_) - 1; q >= 0; --q) ::ssh_userauth_kbdint_setanswer(s_, unsigned(q), s.password.c_str()); e = ::ssh_userauth_kbdint(s_, nullptr, nullptr); }
            }
        }
        if (e != SSH_AUTH_SUCCESS) { if (stop_) throw Stopped(); throw Error("The user name or the password is not correct"); }
        if (s.type == "sftp") { sftp_ = ::sftp_new(s_); if (!sftp_ || ::sftp_init(sftp_) != 0) fail("The server has no SFTP. Select \"SSH shell\""); }
    }
    void end() {
        guard_.reset();
        if (stop_) ::shutdown(fd_, SHUT_RDWR);        // No wait for a server that does not answer
        if (sftp_) ::sftp_free(sftp_);
        if (s_) { ::ssh_disconnect(s_); ::ssh_free(s_); }
        if (!fd_owned_) ::close(fd_);
    }
    Stop& stop_; int fd_; bool fd_owned_ = false; std::unique_ptr<Guard> guard_; ssh_session s_ = nullptr; sftp_session sftp_ = nullptr;
};
}
std::unique_ptr<Link> connectSsh(const Server& s, Stop& stop) { static const int started = ::ssh_init(); if (started != 0) throw Error("There is not sufficient memory"); return std::make_unique<Ssh>(s, stop); }
}
