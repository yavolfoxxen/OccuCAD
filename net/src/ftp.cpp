// SPDX-License-Identifier: LGPL-2.1-or-later
// FTP and FTPS with libcurl. The app compares the certificate with the one that the user accepted, because a server at home has no public certificate.
#include "net.h"
#include <curl/curl.h>
#include <mbedtls/sha256.h>
#include <mbedtls/ssl.h>
namespace occunet {
namespace {
class Ftp : public Link {
public:
    Ftp(const Server& s, Stop& stop) : s_(s), stop_(stop), c_(::curl_easy_init()) {
        if (!c_) throw Error("There is not sufficient memory");
        set(CURLOPT_PROTOCOLS_STR, "ftp,ftps"); set(CURLOPT_NOSIGNAL, 1L); set(CURLOPT_CONNECTTIMEOUT, 10L); set(CURLOPT_SERVER_RESPONSE_TIMEOUT, long(TIMEOUT));
        set(CURLOPT_LOW_SPEED_LIMIT, 1L); set(CURLOPT_LOW_SPEED_TIME, long(TIMEOUT)); set(CURLOPT_PROXY, "");
        set(CURLOPT_USERNAME, s.user.empty() ? "anonymous" : s.user.c_str()); set(CURLOPT_PASSWORD, s.user.empty() ? "guest" : s.password.c_str());
        set(CURLOPT_NOPROGRESS, 0L); set(CURLOPT_XFERINFODATA, this); set(CURLOPT_XFERINFOFUNCTION, onProgress); set(CURLOPT_WRITEDATA, this); set(CURLOPT_WRITEFUNCTION, onData);
        if (s.type == "ftps") { set(CURLOPT_USE_SSL, long(CURLUSESSL_ALL)); set(CURLOPT_SSL_VERIFYPEER, 0L); set(CURLOPT_SSL_VERIFYHOST, 0L); set(CURLOPT_SSL_CTX_DATA, this); set(CURLOPT_SSL_CTX_FUNCTION, onTls); }
        try {
            set(CURLOPT_NOBODY, 1L); run(""); set(CURLOPT_NOBODY, 0L);
        } catch (...) { ::curl_easy_cleanup(c_); throw; }
        const char* p = nullptr; ::curl_easy_getinfo(c_, CURLINFO_FTP_ENTRY_PATH, &p); if (p && *p == '/') home_ = p;
    }
    ~Ftp() override { ::curl_easy_cleanup(c_); }
    std::string home() override { return home_; }
    std::vector<Entry> list(const std::string& path) override {
        const std::string u = address(path) + (path == "/" ? "" : "/"); text_.clear(); file_ = nullptr;
        if (mlsd_) {
            set(CURLOPT_CUSTOMREQUEST, "MLSD"); const Reset reset{*this};
            try { run(u); return parseMlsd(text_); } catch (const Refused& e) { if (e.code != 500 && e.code != 501 && e.code != 502 && e.code != 504) throw Error("The server does not open this folder"); mlsd_ = false; text_.clear(); }   // An old server
        }
        try { run(u); } catch (const Refused&) { throw Error("The server does not open this folder"); }
        return parseList(text_);
    }
    void get(const std::string& path, const std::string& to, const Progress& progress) override {
        NewFile f(to); file_ = &f; progress_ = &progress; const Reset reset{*this};
        try { run(address(path)); } catch (const Refused&) { throw Error("The server does not open this file"); }
        curl_off_t n = -1; ::curl_easy_getinfo(c_, CURLINFO_CONTENT_LENGTH_DOWNLOAD_T, &n); f.finish(n);
    }
private:
    struct Refused : Error { long code; explicit Refused(long c) : Error("The server refuses the command"), code(c) {} };
    struct Reset { Ftp& f; ~Reset() { f.file_ = nullptr; f.progress_ = nullptr; f.set(CURLOPT_CUSTOMREQUEST, static_cast<char*>(nullptr)); } };
    template <class T> void set(CURLoption o, T v) { ::curl_easy_setopt(c_, o, v); }
    std::string address(const std::string& path) const {     // The path is absolute: %2F, then each folder
        std::string u = "%2F"; size_t i = 1;
        while (i < path.size()) { const size_t k = std::min(path.find('/', i), path.size()); if (k > i) { char* e = ::curl_easy_escape(c_, path.c_str() + i, int(k - i)); if (u.size() > 3) u += '/'; u += e; ::curl_free(e); } i = k + 1; }
        return u;
    }
    void run(const std::string& path) {
        const bool v6 = s_.host.find(':') != std::string::npos; const std::string port = s_.port > 0 ? ":" + std::to_string(s_.port) : "";
        const std::string u = (s_.type == "ftps" && s_.port == 990 ? "ftps://" : "ftp://") + (v6 ? "[" + s_.host + "]" : s_.host) + port + "/" + path;
        set(CURLOPT_URL, u.c_str()); error_.clear(); seen_.clear(); const CURLcode r = ::curl_easy_perform(c_); long code = 0; ::curl_easy_getinfo(c_, CURLINFO_RESPONSE_CODE, &code);
        if (r == CURLE_OK) return;
        if (stop_) throw Stopped();
        if (!error_.empty()) throw Error(error_);
        if (!seen_.empty()) throw UnknownKey(seen_);
        switch (r) {
            case CURLE_URL_MALFORMAT: throw Error("The address is not correct");
            case CURLE_COULDNT_RESOLVE_HOST: throw Error("The app cannot find this address");
            case CURLE_COULDNT_CONNECT: throw Error("The server does not answer. Examine the address and the port");
            case CURLE_LOGIN_DENIED: throw Error("The user name or the password is not correct");
            case CURLE_USE_SSL_FAILED: throw Error("The server has no encryption. Select \"FTP\"");
            case CURLE_SSL_CONNECT_ERROR: throw Error("The encrypted connection did not start");
            case CURLE_WEIRD_SERVER_REPLY: throw Error("This is not an FTP server. Examine the type and the port");
            case CURLE_PARTIAL_FILE: throw Error("The server did not send the full file");
            case CURLE_OPERATION_TIMEDOUT: throw Error("The server does not answer");
            case CURLE_QUOTE_ERROR: case CURLE_REMOTE_ACCESS_DENIED: case CURLE_FTP_COULDNT_RETR_FILE: case CURLE_REMOTE_FILE_NOT_FOUND: case CURLE_FTP_COULDNT_SET_TYPE: throw Refused(code);
            default: if (code >= 400) throw Refused(code); throw Error(std::string("The FTP connection has an error: ") + ::curl_easy_strerror(r));
        }
    }
    static size_t onData(char* d, size_t, size_t n, void* self) {
        Ftp& f = *static_cast<Ftp*>(self);
        try { if (f.file_) f.file_->write(d, n); else { f.text_.append(d, n); if (f.text_.size() > 32u << 20) throw Error("The folder has too many files"); } } catch (const Error& e) { f.error_ = e.what(); return CURL_WRITEFUNC_ERROR; }
        return n;
    }
    static int onProgress(void* self, curl_off_t size, curl_off_t done, curl_off_t, curl_off_t) { Ftp& f = *static_cast<Ftp*>(self); if (f.progress_ && done > 0) (*f.progress_)(done, size > 0 ? size : -1); return f.stop_ ? 1 : 0; }
    static CURLcode onTls(CURL*, void* config, void* self) { ::mbedtls_ssl_conf_verify(static_cast<mbedtls_ssl_config*>(config), onCertificate, self); return CURLE_OK; }
    static int onCertificate(void* self, mbedtls_x509_crt* crt, int depth, uint32_t* flags) {
        *flags = 0; if (depth != 0) return 0;
        Ftp& f = *static_cast<Ftp*>(self); unsigned char h[32]; if (::mbedtls_sha256(crt->raw.p, crt->raw.len, h, 0) != 0) return -1;
        const std::string key = fingerprint(h); if (key == f.s_.key) return 0;
        f.seen_ = key; *flags = MBEDTLS_X509_BADCERT_NOT_TRUSTED; return 0;
    }
    Server s_; Stop& stop_; CURL* c_; std::string home_ = "/", text_, error_, seen_; bool mlsd_ = true; NewFile* file_ = nullptr; const Progress* progress_ = nullptr;
};
}
std::unique_ptr<Link> connectFtp(const Server& s, Stop& stop) { static const CURLcode started = ::curl_global_init(CURL_GLOBAL_DEFAULT); if (started != CURLE_OK) throw Error("There is not sufficient memory"); return std::make_unique<Ftp>(s, stop); }
}
