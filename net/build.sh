#!/bin/bash
# SPDX-License-Identifier: LGPL-2.1-or-later
# Builds the network library and puts it in app/net/bin. Use: net/build.sh host|arm64|tests
# "tests" needs no Godot source. Run scripts/get_deps.sh first.
set -euo pipefail
T="${1:?Use: build.sh host | arm64 | tests}"; REPO=$(cd "$(dirname "$0")/.." && pwd); R=$(dirname "$REPO"); X=(-G Ninja -DCMAKE_BUILD_TYPE=Release)
[ "$T" = arm64 ] && X+=(-DCMAKE_TOOLCHAIN_FILE="$R/tools/sdk/ndk/29.0.14206865/build/cmake/android.toolchain.cmake" -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-29 -DANDROID_STL=c++_static)
A=host; F=; [ "$T" = arm64 ] && { A=arm64; F="-DGLOB_TILDE=0 -DS_IWRITE=S_IWUSR"; }   # Android does not have these names, and libssh uses them. GLOB_TILDE is only for configuration files, and we do not read them.
B="$R/build/net-deps-$A"; D="$B/install"
KEY=$(cat "$0" "$REPO/net/mbedtls_options.h" "$REPO/scripts/get_deps.sh" | sha256sum)
if [ "$(cat "$D/key" 2>/dev/null)" != "$KEY" ]; then
  rm -rf "$B"; mkdir -p "$D"
  Y=("${X[@]}" -DCMAKE_INSTALL_PREFIX="$D" -DCMAKE_INSTALL_LIBDIR=lib -DCMAKE_POSITION_INDEPENDENT_CODE=ON -DBUILD_SHARED_LIBS=OFF "-DCMAKE_C_FLAGS=$F -ffunction-sections -fdata-sections -DMBEDTLS_USER_CONFIG_FILE=\\\"$REPO/net/mbedtls_options.h\\\"")
  M=(-DMBEDTLS_INCLUDE_DIR="$D/include" -DMBEDTLS_LIBRARY="$D/lib/libmbedtls.a" -DMBEDX509_LIBRARY="$D/lib/libmbedx509.a" -DMBEDCRYPTO_LIBRARY="$D/lib/libmbedcrypto.a")
  part() { local n=$1; shift; cmake -S "$R/src/$n" -B "$B/$n" "${Y[@]}" "$@" > "$B/$n.log" 2>&1 && ninja -C "$B/$n" install >> "$B/$n.log" 2>&1 || { tail -40 "$B/$n.log"; exit 1; }; }
  part mbedtls -DENABLE_PROGRAMS=OFF -DENABLE_TESTING=OFF -DMBEDTLS_FATAL_WARNINGS=OFF
  part libssh "${M[@]}" -DMBEDTLS_ROOT_DIR="$D" -DMBEDTLS_SSL_LIBRARY="$D/lib/libmbedtls.a" -DMBEDTLS_X509_LIBRARY="$D/lib/libmbedx509.a" -DMBEDTLS_CRYPTO_LIBRARY="$D/lib/libmbedcrypto.a" -DWITH_MBEDTLS=ON -DWITH_SERVER=ON -DWITH_GSSAPI=OFF -DWITH_ZLIB=OFF -DWITH_PCAP=OFF -DWITH_EXEC=OFF -DWITH_NACL=OFF -DWITH_EXAMPLES=OFF -DWITH_DEBUG_CALLTRACE=OFF
  OFF=(); for p in ALTSVC COOKIES BASIC_AUTH BEARER_AUTH DIGEST_AUTH KERBEROS_AUTH NEGOTIATE_AUTH AWS DICT DOH FILE GETOPTIONS GOPHER HEADERS_API HSTS HTTP HTTP_AUTH IMAP LDAP LDAPS MIME FORM_API MQTT NETRC POP3 PROXY IPFS RTSP SMTP WEBSOCKETS TELNET TFTP; do OFF+=("-DCURL_DISABLE_$p=ON"); done
  part curl "${M[@]}" "${OFF[@]}" -DCURL_USE_MBEDTLS=ON -DCURL_USE_OPENSSL=OFF -DCURL_USE_LIBSSH2=OFF -DCURL_USE_LIBPSL=OFF -DCURL_USE_PKGCONFIG=OFF -DUSE_NGHTTP2=OFF -DUSE_LIBIDN2=OFF -DCURL_ZLIB=OFF -DCURL_BROTLI=OFF -DCURL_ZSTD=OFF \
    -DBUILD_CURL_EXE=OFF -DBUILD_STATIC_LIBS=ON -DBUILD_TESTING=OFF -DBUILD_EXAMPLES=OFF -DBUILD_LIBCURL_DOCS=OFF -DBUILD_MISC_DOCS=OFF -DENABLE_CURL_MANUAL=OFF -DCURL_CA_BUNDLE=none -DCURL_CA_PATH=none
  part libsmb2 -DENABLE_LIBKRB5=OFF -DENABLE_GSSAPI=OFF -DENABLE_LIBDCERPC=OFF -DENABLE_LIBQUIC=OFF -DENABLE_RDMA=OFF -DENABLE_EXAMPLES=OFF -DENABLE_UTILS=OFF
  echo "$KEY" > "$D/key"
fi
[ "$T" = tests ] || X+=(-DGODOT_CPP="$R/src/godot-cpp")
cmake "${X[@]}" -DDEPS="$D" -S "$REPO/net" -B "$R/build/net-$T" >/dev/null
if [ "$T" = tests ]; then ninja -C "$R/build/net-$T" net_tests; else ninja -C "$R/build/net-$T" occunet net_tests; fi
