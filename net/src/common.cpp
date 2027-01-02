// SPDX-License-Identifier: LGPL-2.1-or-later
#include "net.h"
#include <algorithm>
#include <arpa/inet.h>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sstream>
#include <strings.h>
#include <sys/socket.h>
#include <unistd.h>
namespace occunet {
std::unique_ptr<Link> connect(const Server& s, Stop& stop) {
    if (s.host.empty()) throw Error("The address of the server is empty");
    for (const std::string* t : {&s.host, &s.user, &s.password})
        if (t->find_first_of(std::string("\r\n\0", 3)) != std::string::npos) throw Error("The address, the name or the password has an incorrect character");
    if (s.type == "sftp" || s.type == "shell") return connectSsh(s, stop);
    if (s.type == "ftp" || s.type == "ftps") return connectFtp(s, stop);
    if (s.type == "smb") return connectSmb(s, stop);
    throw Error("The app does not know this type of server");
}
bool waitFor(int fd, short events, int ms, Stop& stop) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
    for (;;) {
        if (stop) throw Stopped();
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(end - std::chrono::steady_clock::now()).count();
        if (left <= 0) return false;
        pollfd p{fd, events, 0};
        if (::poll(&p, 1, int(std::min<int64_t>(left, 100))) > 0) return true;
    }
}
int openSocket(const std::string& host, int port, Stop& stop) {
    addrinfo want{}, *all = nullptr; want.ai_socktype = SOCK_STREAM;
    if (::getaddrinfo(host.c_str(), std::to_string(port).c_str(), &want, &all) != 0) throw Error("The app cannot find this address");
    const std::unique_ptr<addrinfo, void (*)(addrinfo*)> keep(all, ::freeaddrinfo);
    bool refused = false;
    for (const addrinfo* a = all; a; a = a->ai_next) {
        const int fd = ::socket(a->ai_family, a->ai_socktype | SOCK_CLOEXEC, a->ai_protocol); if (fd < 0) continue;
        ::fcntl(fd, F_SETFL, ::fcntl(fd, F_GETFL) | O_NONBLOCK);
        try {
            int e = ::connect(fd, a->ai_addr, a->ai_addrlen) == 0 ? 0 : errno;
            if (e == EINPROGRESS) { socklen_t n = sizeof e; if (!waitFor(fd, POLLOUT, 8000, stop)) e = ETIMEDOUT; else ::getsockopt(fd, SOL_SOCKET, SO_ERROR, &e, &n); }
            if (e == 0) { const int on = 1; ::setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof on); return fd; }
            refused = refused || e == ECONNREFUSED;
        } catch (...) { ::close(fd); throw; }
        ::close(fd);
    }
    throw Error(refused ? "The server refuses the connection. Examine the type and the port" : "The server does not answer");
}
std::string ownAddress() {
    // The connection of a UDP socket sends no data. It only selects the network.
    const int fd = ::socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0); if (fd < 0) return "";
    sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(9); ::inet_pton(AF_INET, "192.0.2.1", &a.sin_addr);
    socklen_t n = sizeof a; char text[INET_ADDRSTRLEN] = "";
    if (::connect(fd, reinterpret_cast<sockaddr*>(&a), sizeof a) == 0 && ::getsockname(fd, reinterpret_cast<sockaddr*>(&a), &n) == 0) ::inet_ntop(AF_INET, &a.sin_addr, text, sizeof text);
    ::close(fd); return text;
}
std::string fingerprint(const unsigned char* h) {
    static const char* C = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"; std::string s = "SHA256:";
    for (int i = 0; i < 32; i += 3) {
        const unsigned v = unsigned(h[i]) << 16 | (i + 1 < 32 ? unsigned(h[i + 1]) << 8 : 0) | (i + 2 < 32 ? unsigned(h[i + 2]) : 0);
        for (int k = 0; k < std::min(4, 32 - i + 1); ++k) s += C[v >> (18 - 6 * k) & 63];
    }
    return s;
}
std::string quote(const std::string& s) { std::string o = "'"; for (char c : s) { if (c == '\'') o += "'\\''"; else o += c; } return o + "'"; }
namespace {
bool usable(const std::string& n) { return !n.empty() && n != "." && n != ".." && n.find('/') == std::string::npos && std::none_of(n.begin(), n.end(), [](unsigned char c) { return c < 32 || c == 127; }); }
template <class F> void lines(const std::string& text, F f) { std::istringstream in(text); std::string l; while (std::getline(in, l)) { if (!l.empty() && l.back() == '\r') l.pop_back(); if (!l.empty()) f(l); } }
bool same(const std::string& a, const char* b) { return ::strcasecmp(a.c_str(), b) == 0; }
int64_t number(const std::string& s) { return !s.empty() && s.size() < 19 && s.find_first_not_of("0123456789") == std::string::npos ? std::stoll(s) : -1; }
}
std::vector<Entry> parseMlsd(const std::string& text) {
    std::vector<Entry> out;
    lines(text, [&](const std::string& l) {
        const size_t at = l.find(' '); if (at == std::string::npos) return;
        Entry e; e.name = l.substr(at + 1); bool good = true; std::istringstream facts(l.substr(0, at)); std::string f;
        while (std::getline(facts, f, ';')) {
            const size_t q = f.find('='); if (q == std::string::npos) continue;
            const std::string k = f.substr(0, q), v = f.substr(q + 1);
            if (same(k, "type")) { e.folder = same(v, "dir"); good = !same(v, "cdir") && !same(v, "pdir"); }
            else if (same(k, "size")) e.size = number(v);
            else if (same(k, "modify") && v.size() >= 14) { tm t{}; if (::strptime(v.substr(0, 14).c_str(), "%Y%m%d%H%M%S", &t)) e.time = ::timegm(&t); }
        }
        if (good && usable(e.name)) out.push_back(std::move(e));
    });
    return out;
}
std::vector<Entry> parseList(const std::string& text) {
    std::vector<Entry> out;
    lines(text, [&](const std::string& l) {
        std::vector<std::pair<size_t, size_t>> w;       // The start and the end of each word
        for (size_t i = 0; i < l.size() && w.size() < 9;) { const size_t a = l.find_first_not_of(' ', i); if (a == std::string::npos) break; i = std::min(l.find(' ', a), l.size()); w.emplace_back(a, i); }
        const auto word = [&](size_t i) { return l.substr(w[i].first, w[i].second - w[i].first); };
        Entry e;
        if (w.size() >= 4 && std::isdigit(static_cast<unsigned char>(l[0]))) {                  // 01-31-26  10:20AM  <DIR>  name
            e.folder = word(2) == "<DIR>"; e.size = e.folder ? -1 : number(word(2)); e.name = l.substr(w[3].first); if (!e.folder && e.size < 0) return;
        } else if (w.size() == 9 && std::strchr("-dl", l[0])) {  // -rw-r--r-- 1 user group 123 Jan 31 10:20 name
            e.folder = l[0] == 'd'; e.size = e.folder ? -1 : number(word(4)); e.name = l.substr(w[7].second + 1);
            if (l[0] == 'l') { const size_t at = e.name.find(" -> "); const std::string to = at == std::string::npos ? "" : e.name.substr(at + 4); e.name = e.name.substr(0, at); e.size = -1; e.folder = to.substr(to.find_last_of('/') + 1).find('.') == std::string::npos; }
        } else return;
        if (usable(e.name)) out.push_back(std::move(e));
    });
    return out;
}
std::vector<Entry> parseLs(const std::string& text) {
    std::vector<Entry> out;
    lines(text, [&](std::string l) { Entry e; if (l.back() == '/') { e.folder = true; l.pop_back(); } e.name = std::move(l); if (usable(e.name)) out.push_back(std::move(e)); });
    return out;
}
void sort(std::vector<Entry>& l) {
    std::stable_sort(l.begin(), l.end(), [](const Entry& a, const Entry& b) { if (a.folder != b.folder) return a.folder; return ::strcasecmp(a.name.c_str(), b.name.c_str()) < 0; });
}
NewFile::NewFile(const std::string& path) : path_(path), f_(::fopen(path.c_str(), "wb")) { if (!f_) throw Error("The headset cannot write the file"); }
NewFile::~NewFile() { if (f_) { ::fclose(f_); ::unlink(path_.c_str()); } }
void NewFile::write(const void* data, size_t n) { if (::fwrite(data, 1, n, f_) != n) throw Error("The storage of the headset is full"); done_ += int64_t(n); }
void NewFile::finish(int64_t size) {
    if (size >= 0 && size != done_) throw Error("The server did not send the full file");
    FILE* f = f_; f_ = nullptr;
    if (::fclose(f) != 0) { ::unlink(path_.c_str()); throw Error("The storage of the headset is full"); }
}
}
