#!/bin/bash
# SPDX-License-Identifier: LGPL-2.1-or-later
# Starts real servers on this PC (OpenSSH, vsftpd, Samba) and reads files from them with net_tests.
# Use: sudo net/tests/servers.sh <net_tests> [command]    The command then runs with the data of the servers in OCCUNET_TEST. It needs the packages openssh-server, vsftpd and samba.
# It makes the user "occutest" and removes it at the end. All servers listen only on 127.0.0.1.
set -uo pipefail
N=$(realpath "$1"); W=$(mktemp -d); U=occutest; P="test pass'1"; F=$W/data; PIDS=(); bad=0
id $U >/dev/null 2>&1 && { echo "The user $U exists already."; exit 1; }
end() { for p in "${PIDS[@]}"; do kill "$p" 2>/dev/null; done; pkill -u $U 2>/dev/null; sleep 0.3; userdel -f $U 2>/dev/null; rm -rf "$W"; }
trap end EXIT; trap 'exit 1' INT TERM
chmod 755 "$W"; mkdir -p "$F/my parts" /run/sshd /var/run/vsftpd/empty "$W/smb"
useradd -M -d "$F" -s /bin/bash $U; echo "$U:$P" | chpasswd
head -c 30000000 /dev/urandom > "$F/big.stl"; echo "a" > "$F/it's a \$(part) 50%.step"; echo "b" > "$F/Größe #1.stl"; : > "$F/empty.stl"; echo "c" > "$F/my parts/c.stl"; echo "d" > "$F/notes.exe"
chown -R $U "$F"; ln -s /nothing "$F/broken"

for k in rsa ecdsa ed25519; do ssh-keygen -q -t $k -N '' -f "$W/$k"; done
printf 'Port 2222\nListenAddress 127.0.0.1\nHostKey %s/rsa\nHostKey %s/ecdsa\nUsePAM no\nPasswordAuthentication yes\nPidFile none\nSubsystem sftp internal-sftp\n' "$W" "$W" > "$W/sshd"
sed 's/2222/2223/; /rsa$\|ecdsa$/d' "$W/sshd" > "$W/sshd2"; echo "HostKey $W/ed25519" >> "$W/sshd2"     # A server that has only an Ed25519 key
for c in sshd sshd2; do $(command -v sshd || echo /usr/sbin/sshd) -D -f "$W/$c" 2> "$W/$c.log" & PIDS+=($!); done

openssl req -x509 -newkey rsa:2048 -nodes -days 2 -subj /CN=test -keyout "$W/tls.pem" -out "$W/tls.crt" 2>/dev/null; cat "$W/tls.crt" >> "$W/tls.pem"
ftp() { printf 'listen=YES\nlisten_address=127.0.0.1\nlisten_port=%s\nbackground=NO\nlocal_enable=YES\nseccomp_sandbox=NO\nsecure_chroot_dir=/var/run/vsftpd/empty\npam_service_name=vsftpd\nutf8_filesystem=YES\ncheck_shell=NO\n%s' "$1" "$2" > "$W/ftp$1"; chown root "$W/ftp$1"; vsftpd "$W/ftp$1" & PIDS+=($!); }
ftp 2121 ""
T="ssl_enable=YES\nrsa_cert_file=$W/tls.pem\nforce_local_logins_ssl=YES\nforce_local_data_ssl=YES\nssl_ciphers=HIGH\n"
ftp 2122 "$(printf "$T")"$'\n'
ftp 990 "$(printf "${T}implicit_ssl=YES")"$'\n'

printf '[global]\ninterfaces = lo\nbind interfaces only = yes\nsmb ports = 4450\nprivate dir = %s/smb\nstate directory = %s/smb\ncache directory = %s/smb\nlock directory = %s/smb\npid directory = %s/smb\nncalrpc dir = %s/smb/n\nserver min protocol = SMB2\nlog file = %s/smb/log\n[parts]\npath = %s\nread only = yes\n[locked]\npath = %s\nread only = yes\nsmb encrypt = required\n' "$W" "$W" "$W" "$W" "$W" "$W" "$W" "$F" "$F" > "$W/smb.conf"
printf '%s\n%s\n' "$P" "$P" | smbpasswd -c "$W/smb.conf" -s -a $U > /dev/null
setsid smbd -F -s "$W/smb.conf" --no-process-group > /dev/null 2>&1 & PIDS+=($!)
sleep 2
rm "$F/broken"; ln -s "$F/big.stl" "$F/link.stl"
run() { local r=0; "$N" read "$1" 127.0.0.1 "$2" $U "$P" "$3" "$F" > "$W/out$2$1" 2>&1 || r=$?; echo "== $1 $2 $3 (exit code $r)"$'\n'"$(cat "$W/out$2$1")"; return $r; }
R=()
run sftp 2222 "$F" & R+=($!); run shell 2222 "$F" & R+=($!); run sftp 2223 "$F" & R+=($!); run ftp 2121 "$F" & R+=($!); run ftps 2122 "$F" & R+=($!); run ftps 990 "$F" & R+=($!); run smb 4450 /parts & R+=($!)
for r in "${R[@]}"; do wait "$r" || bad=1; done
for t in 2222sftp 2222shell 2223sftp; do grep -qF "$(head -1 "$W/out$t")" <(ssh-keygen -lf "$W/rsa"; ssh-keygen -lf "$W/ecdsa"; ssh-keygen -lf "$W/ed25519") || { echo "FAIL: ssh-keygen shows a different fingerprint"; bad=1; }; done
run smb 4450 /locked || bad=1      # A share that needs encryption
if [ $# -gt 1 ]; then shift; OCCUNET_TEST="$U"$'\n'"$P"$'\n'"$F" "$@" || bad=1; fi
exit $bad
