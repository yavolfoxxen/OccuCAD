// SPDX-License-Identifier: LGPL-2.1-or-later
#include "secret.h"
#ifdef __ANDROID__
#include <android/log.h>
#include <dlfcn.h>
#include <jni.h>
namespace occunet {
namespace {
constexpr const char* NAME = "occucad_passwords";
/// The Java environment of this thread
struct Java {
    JavaVM* vm = nullptr; JNIEnv* e = nullptr; bool attached = false;
    Java() {
        using Get = jint (*)(JavaVM**, jsize, jsize*); void* lib = ::dlopen("libnativehelper.so", RTLD_NOW);   // Android 12 and later
        const Get get = lib ? reinterpret_cast<Get>(::dlsym(lib, "JNI_GetCreatedJavaVMs")) : nullptr; jsize n = 0;
        if (!get || get(&vm, 1, &n) != JNI_OK || n < 1) { vm = nullptr; return; }
        const jint r = vm->GetEnv(reinterpret_cast<void**>(&e), JNI_VERSION_1_6);
        if (r == JNI_EDETACHED && vm->AttachCurrentThread(&e, nullptr) == JNI_OK) attached = true; else if (r != JNI_OK) e = nullptr;
        if (e && e->PushLocalFrame(64) != 0) { e->ExceptionClear(); leave(); }
    }
    ~Java() { if (e) { e->ExceptionClear(); e->PopLocalFrame(nullptr); leave(); } }
    void leave() { if (attached) vm->DetachCurrentThread(); attached = false; e = nullptr; }
    /// Throws the number of the step after a Java exception. The log does not contain data.
    void ok(int step) { if (e->ExceptionCheck()) { e->ExceptionClear(); throw step; } }
    jclass type(const char* n) { jclass c = e->FindClass(n); ok(1); return c; }
    jstring text(const char* t) { jstring s = e->NewStringUTF(t); ok(2); return s; }
    template <class... A> jobject make(const char* cls, const char* name, const char* sig, A... a) { jclass c = type(cls); jmethodID m = e->GetStaticMethodID(c, name, sig); ok(3); jobject r = e->CallStaticObjectMethod(c, m, a...); ok(4); return r; }
    template <class... A> jobject create(const char* cls, const char* sig, A... a) { jclass c = type(cls); jmethodID m = e->GetMethodID(c, "<init>", sig); ok(5); jobject r = e->NewObject(c, m, a...); ok(6); return r; }
    template <class... A> jobject call(jobject o, const char* cls, const char* name, const char* sig, A... a) { jmethodID m = e->GetMethodID(type(cls), name, sig); ok(7); jobject r = e->CallObjectMethod(o, m, a...); ok(8); return r; }
    template <class... A> void run(jobject o, const char* cls, const char* name, const char* sig, A... a) { jmethodID m = e->GetMethodID(type(cls), name, sig); ok(9); e->CallVoidMethod(o, m, a...); ok(10); }
    jobjectArray list(const char* t) { jobjectArray a = e->NewObjectArray(1, type("java/lang/String"), text(t)); ok(11); return a; }
    jbyteArray bytes(const uint8_t* d, size_t n) { jbyteArray a = e->NewByteArray(jsize(n)); ok(12); e->SetByteArrayRegion(a, 0, jsize(n), reinterpret_cast<const jbyte*>(d)); ok(13); return a; }
    Bytes bytes(jobject o) { const auto a = static_cast<jbyteArray>(o); if (!a) throw 14; Bytes b(size_t(e->GetArrayLength(a))); e->GetByteArrayRegion(a, 0, jsize(b.size()), reinterpret_cast<jbyte*>(b.data())); ok(15); return b; }
};
jobject key(Java& j) {
    jobject store = j.make("java/security/KeyStore", "getInstance", "(Ljava/lang/String;)Ljava/security/KeyStore;", j.text("AndroidKeyStore"));
    j.run(store, "java/security/KeyStore", "load", "(Ljava/security/KeyStore$LoadStoreParameter;)V", static_cast<jobject>(nullptr));
    if (jobject k = j.call(store, "java/security/KeyStore", "getKey", "(Ljava/lang/String;[C)Ljava/security/Key;", j.text(NAME), static_cast<jobject>(nullptr))) return k;
    const char* B = "android/security/keystore/KeyGenParameterSpec$Builder";
    jobject b = j.create(B, "(Ljava/lang/String;I)V", j.text(NAME), jint(3));      // 3: to encrypt and to decrypt
    j.call(b, B, "setBlockModes", "([Ljava/lang/String;)Landroid/security/keystore/KeyGenParameterSpec$Builder;", j.list("GCM"));
    j.call(b, B, "setEncryptionPaddings", "([Ljava/lang/String;)Landroid/security/keystore/KeyGenParameterSpec$Builder;", j.list("NoPadding"));
    j.call(b, B, "setKeySize", "(I)Landroid/security/keystore/KeyGenParameterSpec$Builder;", jint(256));
    jobject spec = j.call(b, B, "build", "()Landroid/security/keystore/KeyGenParameterSpec;");
    jobject g = j.make("javax/crypto/KeyGenerator", "getInstance", "(Ljava/lang/String;Ljava/lang/String;)Ljavax/crypto/KeyGenerator;", j.text("AES"), j.text("AndroidKeyStore"));
    j.run(g, "javax/crypto/KeyGenerator", "init", "(Ljava/security/spec/AlgorithmParameterSpec;)V", spec);
    return j.call(g, "javax/crypto/KeyGenerator", "generateKey", "()Ljavax/crypto/SecretKey;");
}
template <class F> Bytes work(F f) {
    Java j; if (!j.e) { __android_log_print(ANDROID_LOG_WARN, "occunet", "Keystore: no Java environment"); return {}; }
    try { return f(j); } catch (int step) { __android_log_print(ANDROID_LOG_WARN, "occunet", "Keystore: error in step %d", step); return {}; }
}
constexpr const char* C = "javax/crypto/Cipher";
jobject cipher(Java& j) { return j.make(C, "getInstance", "(Ljava/lang/String;)Ljavax/crypto/Cipher;", j.text("AES/GCM/NoPadding")); }
}
Bytes seal(const Bytes& data) {       // The length of the start value, the start value, and the encrypted data
    return work([&](Java& j) {
        jobject k = key(j), c = cipher(j); j.run(c, C, "init", "(ILjava/security/Key;)V", jint(1), k);
        const Bytes iv = j.bytes(j.call(c, C, "getIV", "()[B")), d = j.bytes(j.call(c, C, "doFinal", "([B)[B", j.bytes(data.data(), data.size())));
        Bytes out{uint8_t(iv.size())}; out.insert(out.end(), iv.begin(), iv.end()); out.insert(out.end(), d.begin(), d.end()); return out;
    });
}
Bytes unseal(const Bytes& data) {
    if (data.empty() || data.size() < size_t(data[0]) + 17) return {};
    return work([&](Java& j) {
        const size_t n = data[0]; jobject k = key(j), c = cipher(j), s = j.create("javax/crypto/spec/GCMParameterSpec", "(I[B)V", jint(128), j.bytes(data.data() + 1, n));
        j.run(c, C, "init", "(ILjava/security/Key;Ljava/security/spec/AlgorithmParameterSpec;)V", jint(2), k, s);
        return j.bytes(j.call(c, C, "doFinal", "([B)[B", j.bytes(data.data() + 1 + n, data.size() - 1 - n)));
    });
}
}
#else
namespace occunet { Bytes seal(const Bytes&) { return {}; } Bytes unseal(const Bytes&) { return {}; } }
#endif
