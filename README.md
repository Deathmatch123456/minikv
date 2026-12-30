# minikv

minikv is a small Redis-style key-value store written in C++17. Its initial
command-line interface supports `SET`, `GET`, `DEL`, `EXISTS`, `KEYS`, and
`EXIT`.

## Build and run

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
./build/minikv
```

GoogleTest is downloaded by CMake when tests are enabled. Build without tests
using `-DBUILD_TESTING=OFF`.

Start the TCP server and connect with its companion client:

```sh
./build/minikv-server                 # listens on 127.0.0.1:6379
./build/minikv-server 127.0.0.1 6380 # custom bind address and port
./build/minikv-server 127.0.0.1 6379 --password-file ./minikv.pass
./build/minikv-client 127.0.0.1 6379
```

The server handles multiple client connections concurrently and shuts down
cleanly on `Ctrl-C`. Commands from all clients are serialized to keep storage
and append-only-log updates ordered. The wire protocol is newline-delimited
requests with length-prefixed responses; it is intended for the bundled client.
With `--password-file`, clients must issue `AUTH password` before any other
command. The file's first line is the password; restrict its filesystem
permissions. The server defaults to a 64 KiB request limit and 128 concurrent
connections.

## Commands

- `SET key value` stores or replaces a value.
- `GET key` prints the value, or `(nil)` when the key is absent.
- `DEL key` removes a key and reports the number removed.
- `EXISTS key` reports `1` or `0`.
- `KEYS` lists all keys in lexicographic order.
- `SET key value EX seconds` stores a value with a positive-integer expiry.
- `TTL key` returns remaining whole seconds, `-1` for a persistent key, or
  `-2` when the key is missing or expired.
- `PERSIST key` removes an existing key's expiry and reports `1` on success.
- `COMPACT` atomically rewrites the append-only log with the current key
  snapshot.
- `INCR key` / `DECR key` adjust an integer string by one and return the result.
- `LPUSH key value...` / `RPUSH key value...` add one or more list items.
- `LPOP key` removes and returns the first list item.
- `LRANGE key start stop` returns an inclusive list slice; negative indexes
  count backward from the end.
- `HSET key field value` sets a hash field and returns `1` when newly added.
- `HGET key field` returns a hash field or `(nil)`.
- `HDEL key field` removes a hash field and returns `1` if it existed.
- `AUTH password` authenticates a client when server password protection is
  enabled.
- `EXIT` or `QUIT` ends the command-line session.

Commands are case-insensitive. Double-quoted tokens may contain whitespace;
use `\"` and `\\` to include a quote or backslash.

## Architecture

```text
CLI stdin -----------+
                     v
TCP client -> TCP server -> parser -> command processor -> thread-safe storage
                                             |                    |
                                             +----> persistence <-+
```

Parsing, storage, persistence, and networking are separate modules. Storage
uses a common keyspace with string, list, and hash values.

## Limitations

Mutations are recorded in `minikv.aof` and replayed on startup. Records are
length-delimited hex-encoded tokens, so arbitrary key/value bytes (including
newlines) are unambiguous. Recovery ignores a final record without its newline
and rejects malformed complete records. Compaction writes a temporary file
before replacing the log. Password authentication is optional and the TCP
service is unauthenticated by default; traffic is not encrypted, so do not
expose it to untrusted networks. There is no transaction or replication
support, and command execution is serialized even though client connections
are concurrent.
