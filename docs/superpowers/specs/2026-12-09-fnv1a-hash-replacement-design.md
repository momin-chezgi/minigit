# FNV-1a Hash Replacement Design

**Status:** Approved
**Date:** 2026-12-09

## Scope

Replace SHA-256 throughout the current MiniGit implementation with the 64-bit FNV-1a
algorithm already used by the `yasin` branch for staged-file checksums.

This replacement covers staging checksums, repository commit validation, repository
payload filenames, persisted metadata validation, and the repository format marker.
Commit IDs remain unchanged and continue to use counter-style values such as `c1`.

## Shared FNV-1a Contract

The implementation will provide a private repository-detail helper equivalent to:

```cpp
std::string fnv1a_hex(std::string_view bytes);
```

It will implement FNV-1a over the exact byte sequence with:

- Offset basis: `14695981039346656037ULL`
- Prime: `1099511628211ULL`
- Each byte is interpreted as `unsigned char`
- The result is represented as exactly 16 lowercase hexadecimal characters

The yasin branch implementation uses this same algorithm and output format. The shared
helper is the integration boundary: staging and persistence code must call the helper
rather than duplicate constants or formatting logic.

## Component Changes

### Staging

`StagingArea::add` computes file size and FNV-1a while reading the file in binary mode.
The resulting `FileRecord::checksum` is exactly 16 lowercase hexadecimal characters.
Duplicate paths retain their existing queue record.

### Repository Commit and Checkout

Repository commit preparation reads staged worktree files and verifies both byte size
and `fnv1a_hex(bytes) == change.checksum`.

Checkout and conflict detection recompute FNV-1a for existing tracked files instead of
using SHA-256.

### Persistence

Repository config declares:

```text
payload-digest fnv1a-64
```

Each commit metadata entry stores the FNV-1a digest in place of the SHA-256 digest.
Payload files are stored under:

```text
commits/<commit-id>/files/<16-character-fnv1a-digest>.bin
```

Persistence validates the digest format, recomputes it from payload bytes, verifies
the payload size, and rejects missing or mismatched payloads.

## Compatibility

This is a format replacement, not an automatic migration. Loading a repository with a
`payload-digest sha256` config marker or SHA-256-length digest will fail as unsupported
or invalid content.

No conversion, dual-write, or success-shaped fallback is included. `yasin` has no
SHA-256 persistence implementation to preserve; the common `FileRecord::checksum`
contract makes FNV-1a the natural shared value.

## Build and Test Changes

The SHA-256 source/header and Makefile dependency on OpenSSL will be removed. The
hash helper and tests will be named for FNV-1a.

Tests will cover:

- Empty input known vector
- `abc` known vector
- `hello` known vector
- Binary input containing embedded null bytes
- Exact 16-character lowercase hexadecimal output
- Repository payload size/digest mismatch rejection
- Repository config and metadata FNV format validation

Known vectors for FNV-1a 64:

- Empty: `cbf29ce484222325`
- `abc`: `e71fa2190541574b`
- `hello`: `a430d84680aabd0b`

## Documentation

Update directly related repository documentation and interface contracts so SHA-256
references are replaced with FNV-1a, including decisions, architecture, interface,
build plans, and persistence terminology.
