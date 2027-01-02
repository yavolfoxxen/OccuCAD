# Files from the network

This document describes the network module. It gets files from servers with SFTP, a shell through SSH, FTP, FTPS or Samba. The headset can also be a server: a page for a browser, and SFTP. The reasons are in [DESIGN.md](DESIGN.md#files-from-the-network). The [user guide](USER_GUIDE.md#get-files-from-a-server) tells you how to use it.

No person has tested the module in a headset. The tests use real servers and programs on a PC. The Android Keystore has no test, because a PC does not have it.

## Parts

| Folder | Contents |
|---|---|
| `net/src/` | The library in C++: `ssh.cpp` (SFTP and shell), `ftp.cpp`, `smb.cpp`, `share.cpp` (the SFTP server), and `common.cpp` with the readers for the folder lists. It does not use Godot. |
| `net/gdext/` | The class `VrNet`: commands for Godot. `secret.cpp` encrypts passwords with the Android Keystore. |
| `net/tests/` | `net_tests` without a server, `servers.sh` with OpenSSH, vsftpd and Samba on this PC, and `share.sh` with the programs `sftp` and `scp` |
| `app/net/` | The saved servers (`servers.gd`), the headset as a server (`share.gd`), its page for a browser (`upload_server.gd`, `upload_page.html`), and the first table (`network.gd`) |

If the library is not in the app, the page for a browser still operates.

## Commands

`exec(cmd: Dictionary) -> Dictionary` starts a command and gives `ok`. One thread does the commands in sequence. `poll()` gives an Array of the results: a Dictionary with `cmd`, `id`, `path`, `ok`, `error` and the fields below. `id` is the number that you gave.

| `cmd` | Fields | Function and result |
|---|---|---|
| `open` | `type`, `host`, `port` (0: usual), `user`, `password`, `key` | Connects to a server. `home` is the first folder. If `key` is not the fingerprint of the server, the result is an error with `key`. The password did not go to the server. |
| `list` | `path` | `list`: an Array of `name`, `folder`, `size` (-1: not known) and `time` (0: not known). Folders are first. |
| `get` | `path`, `to` | Copies one file to the local path `to`. After an error, there is no file. |
| `stop` | | Stops the command that operates and removes the commands that wait |
| `close` | | Ends the connection and removes the password from the memory |

`open` and `close` also stop all commands. `progress()` gives 0 to 1 for the file that arrives, or -1. `is_busy()` tells if a command operates or waits. `address()` gives the IPv4 address of the headset, or "".

| `type` | Connection |
|---|---|
| `sftp` | SFTP |
| `shell` | `ls`, `wc` and `cat` in a POSIX shell through SSH, for a server without SFTP |
| `ftp` | FTP without encryption |
| `ftps` | FTP with TLS. Port 990 uses TLS from the start. Each other port uses `AUTH TLS`. |
| `smb` | SMB 2 and 3. The first folder of a path is the name of the share. `user` can be `DOMAIN\user`. |

## The headset as a server

Both servers are off when the app starts. `share.gd` starts them only with a user name and a password. They accept only addresses of the local network, and 10 incorrect passwords from one address.

| | Page for a browser | SFTP |
|---|---|---|
| Port | 8080 to 8084 | 2222 to 2226 |
| Login | HTTP Digest (SHA-256 or MD5) | Password |
| Encryption | No | Yes |
| Functions | Adds files | Reads files and adds files |

A client sees only the files in the folder of the parts. It cannot replace, change or delete a file. A new file with a known name gets a number. The type of a new file must be a type that the app can import. A copy that stops leaves no file. With some SFTP programs, a stop by the user looks the same as the end of the file.

| Function of `VrNet` | Result |
|---|---|
| `share_start(options)` | Starts the SFTP server. Gives "" or an error. Fields: `folder`, `key_file`, `user`, `realm`, `hash` (SHA-256 of `user:realm:password`), `types`, `port`, `spare` (bytes that stay free). |
| `share_state()` | `{}`, or `port`, `key` (fingerprint), `clients`, `done` (names of new files since the last call) and `now` (`name` and `bytes` of each file that arrives) |
| `share_stop()` | Ends the server and its connections |
| `seal(data)`, `unseal(data)` | Encrypts and decrypts a password. Empty: an error, or a PC. |

## Limits

- The headset cannot be a Samba server. Samba needs port 445, and Android gives an app only ports from 1024.

- The login uses a password. The app cannot use SSH keys or Kerberos.
- SMB 1 is not possible.
- From other servers, the app only reads. It changes nothing on them.
