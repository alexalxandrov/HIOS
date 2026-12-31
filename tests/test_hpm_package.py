from __future__ import annotations

import hashlib
import struct
import unittest

from tools.hpm_package import (
    HEADER, MAGIC, HPMError, PackageLimits, decode_deterministic_cbor,
    encode_deterministic_cbor, parse_hpm1, write_hpm1,
)

SOURCE = b"#include <stdio.h>\nint main(void) { return 0; }\n"
LICENSE = b"MIT License\n"
FILES = [
    {"path": "LICENSE", "role": "license-notice", "offset": 0,
     "size": len(LICENSE), "sha256": hashlib.sha256(LICENSE).digest(), "mode": 0o644},
    {"path": "src/main.c", "role": "source", "offset": len(LICENSE),
     "size": len(SOURCE), "sha256": hashlib.sha256(SOURCE).digest(), "mode": 0o644},
]
MANIFEST = {
    "schema": "hios-hpm-manifest/v1",
    "package_kind": "source-bundle/v1",
    "package_id": "hello-world",
    "version": "1.2.3",
    "architecture": "x86_64",
    "abi": "hios-native-v1",
    "source": {
        "url": "https://example.invalid/hello-world.git",
        "revision": "0123456789abcdef0123456789abcdef01234567",
        "source_tree_sha256": b"t" * 32,
    },
    "recipe_sha256": b"r" * 32,
    "license": "MIT",
    "license_files": ["LICENSE"],
    "dependencies": [],
    "build": {
        "toolchain_sha256": b"c" * 32,
        "adapter": "cmake",
        "profile": "max-debug",
        "options_sha256": b"o" * 32,
    },
    "capabilities": ["filesystem.read:/home"],
    "files": FILES,
}
PAYLOAD = LICENSE + SOURCE

def package_bytes(manifest: dict | None = None, payload: bytes = PAYLOAD) -> bytes:
    return write_hpm1(MANIFEST if manifest is None else manifest, payload)

def repack(manifest: dict, payload: bytes = PAYLOAD) -> bytes:
    encoded = encode_deterministic_cbor(manifest)
    return HEADER.pack(MAGIC, 1, 0, len(encoded), len(payload),
                       len(manifest.get("files", [])), 0) + encoded + payload

class HPM1Tests(unittest.TestCase):
    def test_valid_package_round_trip_and_deterministic_writer(self):
        first = package_bytes()
        second = package_bytes()
        self.assertEqual(first, second)
        result = parse_hpm1(first)
        self.assertEqual(result.package_id, "hello-world")
        self.assertEqual(result.version, "1.2.3")
        self.assertEqual([row.path for row in result.files], ["LICENSE", "src/main.c"])
        self.assertEqual(result.files[1].offset, len(LICENSE))
        self.assertEqual(result.package_sha256, hashlib.sha256(first).hexdigest())

    def test_header_rejects_magic_version_flags_and_lengths(self):
        raw = package_bytes()
        for bad, message in [
            (b"BADMAGIC" + raw[8:], "magic"),
            (raw[:8] + struct.pack("<H", 2) + raw[10:], "version"),
            (raw[:28] + struct.pack("<I", 1) + raw[32:], "flags"),
            (raw[:12] + struct.pack("<I", 0) + raw[16:], "manifest size"),
            (raw[:32] + raw[32:] + b"x", "lengths"),
        ]:
            with self.subTest(message=message), self.assertRaisesRegex(HPMError, message):
                parse_hpm1(bad)

    def test_truncated_header_and_policy_limit(self):
        with self.assertRaisesRegex(HPMError, "header"):
            parse_hpm1(b"short")
        with self.assertRaisesRegex(HPMError, "package size"):
            parse_hpm1(package_bytes(), PackageLimits(max_package_bytes=40))

    def test_cbor_rejects_indefinite_nonminimal_negative_tags_and_float(self):
        for encoded in (b"\x9f\xff", b"\x18\x01", b"\x20", b"\xc0\x00", b"\xfa\x00\x00\x00\x00"):
            with self.subTest(encoded=encoded), self.assertRaises(HPMError):
                decode_deterministic_cbor(encoded)

    def test_cbor_rejects_duplicate_out_of_order_and_trailing(self):
        # Two identical one-character map keys.
        with self.assertRaisesRegex(HPMError, "duplicate|ordered"):
            decode_deterministic_cbor(b"\xa2\x61a\x01\x61a\x02")
        # "z" sorts after "a"; reverse the deterministic key order.
        with self.assertRaisesRegex(HPMError, "ordered"):
            decode_deterministic_cbor(b"\xa2\x61z\x01\x61a\x02")
        with self.assertRaisesRegex(HPMError, "trailing"):
            decode_deterministic_cbor(b"\x00\x00")

    def test_cbor_encoder_uses_length_then_encoded_key_order(self):
        encoded = encode_deterministic_cbor({"bb": 2, "a": 1, "c": 3})
        self.assertEqual(decode_deterministic_cbor(encoded), {"a": 1, "c": 3, "bb": 2})

    def test_rejects_unknown_manifest_fields_and_schema(self):
        doc = {**MANIFEST, "unknown": "unsupported"}
        with self.assertRaisesRegex(HPMError, "unknown"):
            parse_hpm1(repack(doc))
        doc = {**MANIFEST, "schema": "hios-hpm-manifest/v2"}
        with self.assertRaisesRegex(HPMError, "schema"):
            parse_hpm1(repack(doc))

    def test_rejects_unpinned_source_and_wrong_architecture(self):
        doc = {**MANIFEST, "source": {**MANIFEST["source"], "revision": "main"}}
        with self.assertRaisesRegex(HPMError, "immutable"):
            parse_hpm1(repack(doc))
        doc = {**MANIFEST, "architecture": "aarch64"}
        with self.assertRaisesRegex(HPMError, "x86_64"):
            parse_hpm1(repack(doc))

    def test_rejects_path_traversal_backslash_and_non_nfc(self):
        for path in ("../escape", "/absolute", "a//b", "a\\b", "e\u0301.txt"):
            doc = {**MANIFEST, "files": [dict(FILES[0], path=path), FILES[1]]}
            with self.subTest(path=path), self.assertRaises(HPMError):
                parse_hpm1(repack(doc))
    
    def test_rejects_unsorted_duplicate_and_prefix_collision(self):
        doc = {**MANIFEST, "files": [dict(FILES[1], offset=0), dict(FILES[0], offset=len(SOURCE))]}
        with self.assertRaisesRegex(HPMError, "sorted"):
            parse_hpm1(repack(doc, SOURCE + LICENSE))
        collision = [
            dict(FILES[0], path="a", offset=0, size=1, sha256=hashlib.sha256(LICENSE[:1]).digest()),
            dict(FILES[1], path="a/b", offset=1, size=len(PAYLOAD)-1,
                 sha256=hashlib.sha256(PAYLOAD[1:]).digest()),
        ]
        doc = {**MANIFEST, "files": collision}
        with self.assertRaisesRegex(HPMError, "prefix collision"):
            parse_hpm1(repack(doc))

    def test_rejects_gapped_overlapping_and_unaccounted_offsets(self):
        for offset in (1, len(LICENSE) - 1, len(LICENSE) + 1):
            rows = [dict(FILES[0], offset=offset), FILES[1]]
            doc = {**MANIFEST, "files": rows}
            with self.subTest(offset=offset), self.assertRaises(HPMError):
                parse_hpm1(repack(doc))
        with self.assertRaisesRegex(HPMError, "complete payload"):
            parse_hpm1(repack(MANIFEST, PAYLOAD + b"x"))

    def test_rejects_payload_digest_and_mode_mismatch(self):
        with self.assertRaisesRegex(HPMError, "digest"):
            parse_hpm1(repack(MANIFEST, LICENSE + (b"X" * len(SOURCE))))
        doc = {**MANIFEST, "files": [dict(FILES[0], mode=0o755), FILES[1]]}
        with self.assertRaisesRegex(HPMError, "mode"):
            parse_hpm1(repack(doc))

    def test_rejects_executable_and_nested_archive_signatures(self):
        for signature in (b"\x7fELF", b"MZ", b"\x00asm", b"!<arch>\n", b"PK\x03\x04"):
            payload = LICENSE + signature + b"x"
            rows = [dict(FILES[0]), dict(FILES[1], offset=len(LICENSE), size=len(signature)+1,
                   sha256=hashlib.sha256(signature+b"x").digest())]
            doc = {**MANIFEST, "files": rows}
            with self.subTest(signature=signature), self.assertRaisesRegex(HPMError, "forbidden"):
                parse_hpm1(repack(doc, payload))

    def test_license_files_must_reference_license_notice_role(self):
        doc = {**MANIFEST, "license_files": ["src/main.c"]}
        with self.assertRaisesRegex(HPMError, "license-notice"):
            parse_hpm1(repack(doc))

    def test_rejects_duplicate_or_self_dependency(self):
        dep = {"package_id": "hello-world", "version": "1.0.0", "abi": "hios-native-v1"}
        doc = {**MANIFEST, "dependencies": [dep]}
        with self.assertRaisesRegex(HPMError, "self"):
            parse_hpm1(repack(doc))

if __name__ == "__main__":
    unittest.main()
