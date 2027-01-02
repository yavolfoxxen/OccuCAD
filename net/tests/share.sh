#!/bin/bash
# SPDX-License-Identifier: LGPL-2.1-or-later
# Starts the SFTP server of the app on this PC, and uses it with the programs sftp and scp of OpenSSH.
# Use: net/tests/share.sh <net_tests>
set -uo pipefail
N=$(realpath "$1"); W=$(mktemp -d); F=$W/files; U=me; export PW="test pass'1"; bad=0; count=0; PORT=2311
mkdir -p "$F" "$W/pc"; mkfifo "$W/in"; "$N" share "$F" $PORT $U "$PW" < "$W/in" > "$W/out" 2>&1 & S=$!; exec 9> "$W/in"
trap 'kill $S 2>/dev/null; rm -rf "$W"' EXIT; trap 'exit 1' INT TERM
printf '#!/bin/sh\nprintf "%%s\\n" "$PW"\n' > "$W/ask"; chmod 755 "$W/ask"; export SSH_ASKPASS="$W/ask" SSH_ASKPASS_REQUIRE=force
check() { count=$((count + 1)); [ "$1" = 0 ] || { echo "FAIL: $2"; bad=1; cat "$W/log"; }; }
for i in $(seq 50); do [ -s "$W/out" ] && break; sleep 0.1; done
ssh-keyscan -p $PORT 127.0.0.1 > "$W/known" 2>/dev/null; grep -qF "$(head -1 "$W/out")" <(ssh-keygen -lf "$W/known"); check $? "ssh-keygen shows the same fingerprint"
O=(-o "UserKnownHostsFile=$W/known" -o StrictHostKeyChecking=yes -o NumberOfPasswordPrompts=1 -o PubkeyAuthentication=no -o BatchMode=no)
ftp() { printf '%s\n' "$@" | sftp -q "${O[@]}" -P $PORT -b - $U@127.0.0.1 > "$W/log" 2>&1; }
cd "$W/pc"; head -c 50000000 /dev/urandom > big.stl; echo a > "a b.step"; echo c > notes.exe; : > empty.stl

ftp "put big.stl" "put \"a b.step\"" "ls -l"; check $? "two files"; grep -q "50000000.*big.stl" "$W/log"; check $? "the list"; cmp -s big.stl "$F/big.stl"; check $? "the same bytes"
ftp "get big.stl copy.stl"; check $? "a copy from the server"; cmp -s big.stl copy.stl; check $? "the same bytes after the copy"
echo new > big2.stl; ftp "put big2.stl big.stl"; check $? "the same name"; cmp -s big.stl "$F/big.stl" && [ "$(cat "$F/big_1.stl")" = new ]; check $? "the first file stays"
ftp "put big2.stl x.stl.filepart" "rename x.stl.filepart x.stl"; check $? "a program that renames the file"; [ "$(cat "$F/x.stl")" = new ]; check $? "the file with its final name"
ftp "put big2.stl y.stl.filepart"; check $? "a file without its final name"
for c in "put notes.exe" "put empty.stl" "rm big.stl" "rename big.stl z.stl" "mkdir new" "put big2.stl ../../up/z.stl" "get ../../etc/passwd" "ln -s /etc/passwd p.stl" "ln big.stl q.stl" "reput big.stl x.stl"; do ! ftp "$c"; check $? "the server must refuse: $c"; ! grep -q "closed by" "$W/log"; check $? "the connection stays: $c"; done
scp -q "${O[@]}" -P $PORT "a b.step" "$U@127.0.0.1:/s.step" > "$W/log" 2>&1; check $? "scp to the server"; scp -q "${O[@]}" -P $PORT "$U@127.0.0.1:/s.step" back.step > "$W/log" 2>&1; check $? "scp from the server"; cmp -s "a b.step" back.step; check $? "the same bytes with scp"
scp -q "${O[@]}" -P $PORT big2.stl "$U@127.0.0.1:/x.stl" > "$W/log" 2>&1; check $? "scp with a name that exists"; [ "$(cat "$F/x_1.stl")" = new ]; check $? "the new name"
! ssh "${O[@]}" -p $PORT $U@127.0.0.1 ls > "$W/log" 2>&1; check $? "the server must refuse a shell"
( sleep 1; pkill -f "ssh .*$PORT" ) & printf 'put big.stl stop.stl\n' | sftp -q -l 40000 "${O[@]}" -P $PORT -b - $U@127.0.0.1 > "$W/log" 2>&1; wait $!; sleep 0.5; [ ! -e "$F/stop.stl" ]; check $? "a program that stops during the copy"
P=(); for i in 1 2 3 4; do ( printf 'put big.stl m%s.stl\nget m%s.stl m%s\n' $i $i $i | sftp -q "${O[@]}" -P $PORT -b - $U@127.0.0.1 > /dev/null 2>&1 && cmp -s big.stl m$i ) & P+=($!); done; for p in "${P[@]}"; do wait "$p"; check $? "four programs at the same time"; done
PW=wrong; ! ftp "ls"; check $? "an incorrect password"
ls -A "$F" | grep -q '\.part$'; [ $? = 1 ]; check $? "no file that is not complete: $(ls -A "$F")"
exec 9>&-; wait $S; check $? "the end of the server: $(tail -40 "$W/out")"; grep -qx "a b.step" "$W/out"; check $? "the names of the new files"
echo "share.sh: $count checks"; exit $bad
