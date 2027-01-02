// SPDX-License-Identifier: LGPL-2.1-or-later
// net_tests: the functions that need no server.
// net_tests share <folder> <port> <user> <password>: an SFTP server for share.sh. It stops at the end of the input.
// net_tests read <type> <host> <port> <user> <password> <folder> <files>: reads each file of a folder of a real server, and compares it with the same name in the local folder <files>.
#include "../src/net.h"
#include "../src/share.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>
using namespace occunet;
static int count = 0, fails = 0;
static void check(bool ok, const std::string& what) { ++count; if (!ok) { ++fails; std::printf("FAIL: %s\n", what.c_str()); } }
static std::string text(const std::vector<Entry>& l) { std::string s; for (const Entry& e : l) s += e.name + (e.folder ? "/" : "") + ":" + std::to_string(e.size) + " "; return s; }
static std::string bytes(const std::string& p) { std::ifstream f(p, std::ios::binary); return {std::istreambuf_iterator<char>(f), {}}; }
template <class F> static std::string error(F f) { try { f(); } catch (const Error& e) { return e.what(); } return ""; }
static ShareOptions options(const std::string& folder, int port, const std::string& user, const std::string& password) {
    ShareOptions o; o.folder = folder; o.key_file = folder + "/../host_key"; o.user = user; o.realm = "OccuCAD"; o.hash = sha256(user + ":OccuCAD:" + password); o.types = {"stl", "step"}; o.ports = {port, port + 1}; o.spare = 1 << 20; o.address = "127.0.0.1"; return o;
}
static void share() {
    check(sha256("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "SHA-256");
    for (auto [a, b] : std::vector<std::pair<std::string, std::string>>{{"a b.STEP", "a b.step"}, {"../../x/evil.stl", "evil.stl"}, {"..\\evil.stl", "evil.stl"}, {"..stl", ""}, {".hidden.stl", "hidden.stl"}, {"no_type", ""}, {"", ""}, {"a:b?.stl", "a_b_.stl"}, {"a\x01\n.stl", "a.stl"}, {"Größe.stl", "Größe.stl"}, {std::string(199, 'x') + "ö.stl", std::string(199, 'x') + ".stl"}})
        check(cleanName(a) == b, "the name " + a + ": " + cleanName(a));
    for (const char* a : {"192.168.1.5", "10.0.0.1", "172.16.0.1", "172.31.9.9", "127.0.0.1"}) check(isLocal(a), a);
    for (const char* a : {"8.8.8.8", "172.32.0.1", "192.169.0.1", "100.64.0.1", "::1", ""}) check(!isLocal(a), a);
    char t[] = "/tmp/net_share_XXXXXX"; const std::string top = ::mkdtemp(t), folder = top + "/files"; ::mkdir(folder.c_str(), 0700); ::mkdir((folder + "/inner").c_str(), 0700);
    const std::string data(3000001, 'q'); std::ofstream(folder + "/a b.stl") << data; std::ofstream(folder + "/.secret") << "x"; std::ofstream(folder + "/upload_1.part") << "x"; check(::symlink("/etc/passwd", (folder + "/link.stl").c_str()) == 0, "a link");
    check(!error([&] { ShareOptions o = options(folder, 2301, "me", "pass"); o.hash.clear(); Share s(o); }).empty(), "no server without a password");
    std::string key;
    {
        Share s(options(folder, 2301, "me", "pass word")); key = s.fingerprint(); check(key.size() == 50 && s.port() == 2301, "the server starts: " + key);
        struct stat st{}; check(::stat((top + "/host_key").c_str(), &st) == 0 && (st.st_mode & 0777) == 0600, "only this user reads the key");
        Share two(options(folder, 2301, "me", "pass word")); check(two.port() == 2302 && two.fingerprint() == key, "the next port, and the same key");
        Stop stop{false}; Server v; v.type = "sftp"; v.host = "127.0.0.1"; v.port = 2301; v.user = "me"; v.password = "pass word"; v.key = key; auto l = connect(v, stop);
        check(l->home() == "/" && text(l->list("/")) == "a b.stl:3000001 ", "the list: " + text(l->list("/")) + " " + l->home()); check(s.clients() == 1, "one client");
        l->get("/a b.stl", top + "/copy", [](int64_t, int64_t) {}); check(bytes(top + "/copy") == data, "the copy");
        for (const char* p : {"/.secret", "/upload_1.part", "/link.stl", "/inner", "/../../etc/passwd", "/inner/x", "/../host_key", "/no.stl"}) check(!error([&] { l->get(p, top + "/no", [](int64_t, int64_t) {}); }).empty(), std::string("the client does not see ") + p);
        check(!error([&] { l->list("/inner"); }).empty(), "no other folder");
        Server w = v; w.type = "shell"; check(!error([&] { connect(w, stop)->home(); }).empty(), "no shell");
        w = v; w.user = "you"; check(error([&] { connect(w, stop); }) == "The user name or the password is not correct", "an incorrect user");
        w = v; w.password = ""; check(!error([&] { connect(w, stop); }).empty(), "no password");
        w.password = "x"; for (int i = 2; i < Share::TRIES; ++i) check(!error([&] { connect(w, stop); }).empty(), "an incorrect password");
        check(!error([&] { connect(v, stop); }).empty(), "too many incorrect passwords"); check(!l->list("/").empty(), "the open connection continues");
    }
    { Share s(options(folder, 2301, "me", "pass word")); check(s.fingerprint() == key, "the key stays after a new start"); }
    for (const char* f : {"/files/a b.stl", "/files/.secret", "/files/upload_1.part", "/files/link.stl", "/copy", "/host_key"}) ::unlink((top + f).c_str());
    ::rmdir((folder + "/inner").c_str()); ::rmdir(folder.c_str()); check(::rmdir(top.c_str()) == 0, "no other files");
}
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
    share();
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
    if (n == 9 && std::string(a[1]) == "read") read(a + 2);
    else if (n == 6 && std::string(a[1]) == "share") {
        Share s(options(a[2], std::atoi(a[3]), a[4], a[5])); std::printf("%s\n", s.fingerprint().c_str()); std::fflush(stdout);
        while (std::getchar() != EOF) {}
        for (const std::string& f : s.take()) std::printf("%s\n", f.c_str());
        return 0;
    } else direct();
    std::printf("net_tests: %d checks, %d failures\n", count, fails); return fails > 0;
}
