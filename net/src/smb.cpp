// SPDX-License-Identifier: LGPL-2.1-or-later
// Samba and Windows folders (SMB 2 and 3). The first folder of a path is the name of the share.
#include "net.h"
#include <cerrno>
#include <chrono>
#include <climits>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <poll.h>
extern "C" {
#include <smb2/smb2.h>
#include <smb2/libsmb2.h>
#include <smb2/libsmb2-raw.h>
#include <smb2/libsmb2-share-enum.h>
}
namespace occunet {
namespace {
class Smb : public Link {
public:
    Smb(const Server& s, Stop& stop) : s_(s), stop_(stop) { use("IPC$"); }
    ~Smb() override { end(); }
    std::string home() override { return "/"; }
    std::vector<Entry> list(const std::string& path) override {
        std::vector<Entry> out; std::string share, rest; split(path, share, rest);
        if (share.empty()) {
            use("IPC$"); void* d = nullptr;
            if (call([&](Call* c) { return ::smb2_share_enum_async(x_, SMB2_SHARE_INFO_1, done, c); }, &d) != 0 || !d) throw Error("The server does not show its folders. Type the name of the folder");
            const auto* r = static_cast<smb2_share_enum_reply*>(d);
            for (uint32_t i = 0; i < r->entries_read; ++i) { const auto& k = r->share_info.info_1[i]; if (k.netname && (k.type & 3) == SMB2_SHARE_TYPE_DISKTREE && !(k.type & SMB2_SHARE_TYPE_HIDDEN)) { Entry e; e.name = k.netname; e.folder = true; out.push_back(std::move(e)); } }
            ::smb2_free_data(x_, d); return out;
        }
        use(share); void* d = nullptr; if (call([&](Call* c) { return ::smb2_opendir_async(x_, rest.c_str(), done, c); }, &d) != 0 || !d) throw Error("The server does not open this folder");
        auto* dir = static_cast<smb2dir*>(d);
        while (const smb2dirent* q = ::smb2_readdir(x_, dir)) {
            if (!std::strcmp(q->name, ".") || !std::strcmp(q->name, "..")) continue;
            Entry e; e.name = q->name; e.folder = q->st.smb2_type == SMB2_TYPE_DIRECTORY; if (!e.folder) e.size = int64_t(q->st.smb2_size); e.time = int64_t(q->st.smb2_mtime); out.push_back(std::move(e));
        }
        ::smb2_closedir(x_, dir); return out;
    }
    void get(const std::string& path, const std::string& to, const Progress& progress) override {
        NewFile f(to); std::string share, rest; split(path, share, rest); use(share); void* d = nullptr;
        if (call([&](Call* c) { return ::smb2_open_async(x_, rest.c_str(), O_RDONLY, done, c); }, &d) != 0 || !d) throw Error("The server does not open this file");
        auto* h = static_cast<smb2fh*>(d); smb2_stat_64 st{}; if (call([&](Call* c) { return ::smb2_fstat_async(x_, h, &st, done, c); }) != 0) throw Error("The server does not open this file");
        std::vector<uint8_t> b(std::min<uint32_t>(::smb2_get_max_read_size(x_), 1 << 20));
        while (f.done() < int64_t(st.smb2_size)) {
            const int n = call([&](Call* c) { return ::smb2_pread_async(x_, h, b.data(), uint32_t(b.size()), uint64_t(f.done()), done, c); });
            if (n < 0) throw Error("The connection to the server stopped");
            if (n == 0) break;
            f.write(b.data(), size_t(n)); progress(f.done(), int64_t(st.smb2_size));
        }
        call([&](Call* c) { return ::smb2_close_async(x_, h, done, c); }); f.finish(int64_t(st.smb2_size));
    }
private:
    struct Call { bool end = false; int status = 0; void* data = nullptr; };
    static void done(smb2_context*, int status, void* data, void* c) { auto* k = static_cast<Call*>(c); k->end = true; k->status = status; k->data = data; }
    static void split(const std::string& path, std::string& share, std::string& rest) {
        const size_t a = path.find_first_not_of('/'); if (a == std::string::npos) { share.clear(); rest.clear(); return; }
        const size_t b = std::min(path.find('/', a), path.size()); share = path.substr(a, b - a); rest = path.substr(std::min(b + 1, path.size())); while (!rest.empty() && rest.back() == '/') rest.pop_back();
    }
    // Starts one command and waits for its answer. After an exception, the connection ends, because the buffers of the command do not exist after it.
    template <class F> int call(F start, void** data = nullptr) {
        Call c; const int e = start(&c); if (e < 0) return e;
        try {
            auto last = std::chrono::steady_clock::now();
            while (!c.end) {
                size_t n = 0; int next = -1; const t_socket* fds = ::smb2_get_fds(x_, &n, &next); std::vector<pollfd> p; for (size_t i = 0; i < n; ++i) p.push_back({fds[i], short(::smb2_which_events(x_)), 0});
                const int limit = next >= 0 && next < 100 ? next : 100; const int r = ::poll(p.data(), nfds_t(p.size()), limit); const auto now = std::chrono::steady_clock::now();
                if (stop_) throw Stopped();
                if (r <= 0) { if (next >= 0 && next <= limit && ::smb2_service_fd(x_, -1, 0) < 0) break; if (now - last > std::chrono::seconds(TIMEOUT)) throw Error("The server does not answer"); continue; }
                last = now; for (const pollfd& q : p) if (q.revents && ::smb2_service_fd(x_, q.fd, q.revents) < 0 && !c.end) throw Error("The connection to the server stopped");
            }
        } catch (...) { end(); throw; }
        if (data) *data = c.data;
        return c.end ? c.status : -EIO;
    }
    void use(const std::string& share) {
        if (x_ && share == share_) return;
        end(); x_ = ::smb2_init_context(); if (!x_) throw Error("There is not sufficient memory");
        const size_t at = s_.user.find_first_of("\\/"); const std::string user = at == std::string::npos ? s_.user : s_.user.substr(at + 1);   // DOMAIN\user
        if (at != std::string::npos) ::smb2_set_domain(x_, s_.user.substr(0, at).c_str());
        ::smb2_set_authentication(x_, SMB2_SEC_NTLMSSP); ::smb2_set_user(x_, user.empty() ? "guest" : user.c_str()); ::smb2_set_password(x_, s_.password.c_str()); ::smb2_set_timeout(x_, TIMEOUT);
        if (!user.empty()) ::smb2_set_sign(x_, 1);      // With a signature, a different computer cannot change the data.
        const std::string host = s_.port > 0 ? s_.host + ":" + std::to_string(s_.port) : s_.host;
        int r = 0; try { r = call([&](Call* c) { return ::smb2_connect_share_async(x_, host.c_str(), share.c_str(), nullptr, done, c); }); } catch (const Stopped&) { throw; } catch (const Error&) { throw Error("The server does not answer. Examine the address"); }
        if (r == 0) { share_ = share; return; }
        const uint32_t nt = uint32_t(::smb2_get_nterror(x_)); end();
        if (nt == SMB2_STATUS_BAD_NETWORK_NAME || r == -ENOENT) throw Error("The server does not have this folder");
        if (nt == SMB2_STATUS_LOGON_FAILURE || (nt != SMB2_STATUS_ACCESS_DENIED && (r == -ECONNREFUSED || r == -EACCES || r == -EPERM) && nt != 0)) throw Error("The user name or the password is not correct");
        if (nt == SMB2_STATUS_ACCESS_DENIED || r == -EACCES) throw Error("The user has no permission for this folder");
        throw Error("The server does not answer. Examine the address");
    }
    void end() { if (x_) ::smb2_destroy_context(x_); x_ = nullptr; share_.clear(); }
    Server s_; Stop& stop_; smb2_context* x_ = nullptr; std::string share_;
};
}
std::unique_ptr<Link> connectSmb(const Server& s, Stop& stop) { return std::make_unique<Smb>(s, stop); }
}
