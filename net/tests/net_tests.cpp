// SPDX-License-Identifier: LGPL-2.1-or-later
// net_tests: the functions that need no server.
// net_tests read <type> <host> <port> <user> <password> <folder> <files>: reads each file of a folder of a real server, and compares it with the same name in the local folder <files>.
#include "../src/net.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <thread>
#include <unistd.h>
using namespace occunet;
static int count = 0, fails = 0;
static void check(bool ok, const std::string& what) { ++count; if (!ok) { ++fails; std::printf("FAIL: %s\n", what.c_str()); } }
static std::string text(const std::vector<Entry>& l) { std::string s; for (const Entry& e : l) s += e.name + (e.folder ? "/" : "") + ":" + std::to_string(e.size) + " "; return s; }
static std::string bytes(const std::string& p) { std::ifstream f(p, std::ios::binary); return {std::istreambuf_iterator<char>(f), {}}; }
template <class F> static std::string error(F f) { try { f(); } catch (const Error& e) { return e.what(); } return ""; }
static void direct() {
    auto l = parseMlsd("type=cdir;modify=20260102030405; .\r\ntype=dir;modify=20260102030405; my parts\r\nType=file;Size=12;Modify=20260102030405.123; a b.step\r\ntype=file;size=1; ../evil\r\nbad\r\n");
    check(text(l) == "my parts/:-1 a b.step:12 " && l[1].time == 1767323045, "MLSD: " + text(l));
    check(text(parseList("total 3\r\n-rw-r--r--    1 1000     1000      4096 Jan 02 03:04  two spaces.stl\r\ndrwxr-xr-x 2 u g 4096 Jan  2  2025 dir one\r\nlrwxrwxrwx 1 u g 9 Jan  2  2025 link.stl -> /x/y.stl\r\nlrwxrwxrwx 1 u g 9 Jan  2  2025 parts -> /mnt/parts\r\n"))
        == " two spaces.stl:4096 dir one/:-1 link.stl:-1 parts/:-1 ", "LIST of UNIX");
    check(text(parseList("01-31-26  10:20AM       <DIR>          my parts\r\n01-31-2026  10:20AM                 1234 a b.stl\r\n")) == "my parts/:-1 a b.stl:1234 ", "LIST of Windows");
    check(text(parseLs("dir one/\na b.stl\n.hidden\n")) == "dir one/:-1 a b.stl:-1 .hidden:-1 ", "ls");
    check(quote("it's $(a) `b`") == "'it'\\''s $(a) `b`'", "a name for the shell");
    unsigned char h[32]; for (int i = 0; i < 32; ++i) h[i] = static_cast<unsigned char>(i * 7);
    check(fingerprint(h) == "SHA256:AAcOFRwjKjE4P0ZNVFtiaXB3foWMk5qhqK+2vcTL0tk", "the fingerprint: " + fingerprint(h));
    std::vector<Entry> s{{"b.stl"}, {"A.stl"}, {"z", true}}; sort(s); check(text(s) == "z/:-1 A.stl:-1 b.stl:-1 ", "the sequence");
    const std::string p = "/tmp/net_test_" + std::to_string(::getpid());
    { NewFile f(p); f.write("abc", 3); } check(::access(p.c_str(), F_OK) != 0, "a copy that stops leaves no file");
    check(error([&] { NewFile f(p); f.write("abc", 3); f.finish(4); }) == "The server did not send the full file" && ::access(p.c_str(), F_OK) != 0, "a short file");
    { NewFile f(p); f.write("abc", 3); f.finish(3); } check(bytes(p) == "abc", "a full file"); ::unlink(p.c_str());
    Stop stop{false};
    for (const char* t : {"sftp", "shell", "ftp", "ftps", "smb"}) { Server v; v.type = t; v.host = "127.0.0.1"; v.port = 1; const std::string e = error([&] { connect(v, stop); }); check(!e.empty(), std::string(t) + " without a server: " + e); }
    Server v; v.type = "ftp"; v.host = "127.0.0.1"; v.user = "a\r\nDELE x"; check(error([&] { connect(v, stop); }).find("incorrect character") != std::string::npos, "a name with a line end");
    std::printf("Address: %s\n", ownAddress().c_str());
}
static void read(char** a) {
    Server s; s.type = a[0]; s.host = a[1]; s.port = std::atoi(a[2]); s.user = a[3]; s.password = a[4]; const std::string folder = a[5], local = a[6]; Stop stop{false};
    std::unique_ptr<Link> l;
    if (s.type != "ftp" && s.type != "smb") {
        try { l = connect(s, stop); check(false, "an unknown server must give its key"); } catch (const UnknownKey& k) { std::printf("%s\n", k.key.c_str()); s.key = k.key; }
        Server w = s; w.key = "SHA256:other"; bool unknown = false; try { connect(w, stop); } catch (const UnknownKey&) { unknown = true; } check(unknown, "a server with a different key");
    }
    Server w = s; w.password += "x"; check(error([&] { connect(w, stop); }) == "The user name or the password is not correct", "an incorrect password: " + error([&] { connect(w, stop); }));
    l = connect(s, stop); const std::string home = l->home(); check(!home.empty() && home[0] == '/', "the first folder: " + home);
    check(!error([&] { l->list(folder + "/not there"); }).empty(), "a folder that does not exist"); check(!error([&] { l->get(folder + "/not there", "/tmp/net_none", [](int64_t, int64_t) {}); }).empty() && ::access("/tmp/net_none", F_OK) != 0, "a file that does not exist");
    if (s.type == "smb") std::printf("Shares: %s\n", text(l->list("/")).c_str()); else check(!l->list("/").empty(), "the top folder");
    std::string big; size_t most = 0; auto all = l->list(folder); sort(all); std::printf("%s\n", text(all).c_str()); int files = 0, folders = 0;
    for (const Entry& e : all) {
        if (e.folder) { ++folders; check(!l->list(folder + "/" + e.name).empty(), "the folder " + e.name); continue; }
        ++files; const std::string to = "/tmp/net_copy_" + std::to_string(::getpid()), same = bytes(local + "/" + e.name); int64_t last = 0; const auto t = std::chrono::steady_clock::now();
        const std::string wrong = error([&] { l->get(folder + "/" + e.name, to, [&](int64_t d, int64_t n) { check(d >= last && (n < 0 || n == int64_t(same.size())), "the progress"); last = d; }); });
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
        check(wrong.empty() && bytes(to) == same && (e.size < 0 || e.size == int64_t(same.size())), "the file " + e.name + ": " + wrong); if (same.size() > most) { most = same.size(); big = e.name; }
        if (same.size() > 1000000) std::printf("%s: %.0f MB/s\n", e.name.c_str(), same.size() / 1000.0 / ms);
        ::unlink(to.c_str());
    }
    check(files >= 3 && folders >= 1, "the files and the folders");
    const std::string e = error([&] { l->get(folder + "/" + big, "/tmp/net_stop", [&](int64_t, int64_t) { stop = true; }); }); stop = false;
    check(e == "The copy stopped" && ::access("/tmp/net_stop", F_OK) != 0, "the user stops a copy: " + e);
}
int main(int n, char** a) {
    if (n == 9 && std::string(a[1]) == "read") read(a + 2); else direct();
    std::printf("net_tests: %d checks, %d failures\n", count, fails); return fails > 0;
}
