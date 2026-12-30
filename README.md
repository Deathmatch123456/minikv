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
- `EXIT` or `QUIT` ends the command-line session.

Commands are case-insensitive. Double-quoted tokens may contain whitespace;
use `\"` and `\\` to include a quote or backslash.

## Architecture

```text
stdin -> parser -> command dispatcher -> storage
```

Parsing, storage, persistence, and networking are kept as separate modules as
the project grows. The core is currently in-memory and single-process.

## Limitations

The current version is in-memory and single-process; persistence, networking,
and authentication are not yet implemented. Values and keys are strings;
there is no transaction or replication support.
