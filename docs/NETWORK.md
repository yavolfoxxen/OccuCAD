# Files from the network

This document describes the network module. It gets files from a browser, and from servers with SFTP, a shell through SSH, FTP, FTPS or Samba. The reasons are in [DESIGN.md](DESIGN.md#files-from-the-network). The [user guide](USER_GUIDE.md#get-files-from-a-server) tells you how to use it.

No person has tested the module in a headset. The tests use real servers on a PC.

## Parts

| Folder | Contents |
|---|---|
| `net/src/` | The library in C++: `ssh.cpp` (SFTP and shell), `ftp.cpp`, `smb.cpp`, and `common.cpp` with the readers for the folder lists. It does not use Godot. |
| `net/gdext/` | The class `VrNet`: commands for Godot |
| `net/tests/` | `net_tests` without a server, and `servers.sh` with OpenSSH, vsftpd and Samba on this PC |
| `app/net/` | The table and the upload page (`network.gd`, `upload_server.gd`, `upload_page.html`), and the saved servers (`servers.gd`) |

If the library is not in the app, the upload page still operates.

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

## Limits

- The login uses a password. The app cannot use SSH keys or Kerberos.
- The SSH server must have an RSA or ECDSA key. Mbed TLS does not know Ed25519.
- SMB 1 is not possible.
- The app only reads. It changes nothing on the server.
