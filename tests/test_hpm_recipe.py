from __future__ import annotations
import hashlib
import unittest
from tools.hpm_recipe import RecipeError, validate_recipe_bytes

VALID = b'''schema = "hios-hpm-recipe/v1"
[package]
id = "hello-world"
version = "1.2.3"
architecture = "x86_64"
abi = "hios-native-v1"
license = "MIT"
license_files = ["LICENSE", "NOTICE"]
[source]
url = "https://example.invalid/hello-world.git"
commit = "0123456789abcdef0123456789abcdef01234567"
tree_sha256 = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"
[build]
adapter = "cmake"
profile = "max-debug"
configure_args = ["-S", ".", "-B", "build"]
build_args = ["--build", "build"]
test_args = ["--test-dir", "build", "--output-on-failure"]
outputs = ["bin/hello-world", "share/hello-world/README.txt"]
[dependencies]
build = ["cmake@3.28.3", "ninja@1.11.1"]
runtime = []
[capabilities]
requests = ["filesystem.read:/home"]
'''

class HPMRecipeTests(unittest.TestCase):
    def test_accepts_pinned_recipe_and_hashes_exact_bytes(self):
        result = validate_recipe_bytes(VALID)
        self.assertEqual(result.package_id, "hello-world")
        self.assertEqual(result.adapter, "cmake")
        self.assertEqual(result.recipe_sha256, hashlib.sha256(VALID).hexdigest())
    def test_rejects_mutable_source_reference(self):
        with self.assertRaisesRegex(RecipeError, "immutable"):
            validate_recipe_bytes(VALID.replace(b"0123456789abcdef0123456789abcdef01234567", b"main"))
    def test_rejects_unpinned_dependency(self):
        with self.assertRaisesRegex(RecipeError, "pinned"):
            validate_recipe_bytes(VALID.replace(b"runtime = []", b'runtime = ["libc@latest"]'))
    def test_rejects_release_profile(self):
        with self.assertRaisesRegex(RecipeError, "max-debug"):
            validate_recipe_bytes(VALID.replace(b'max-debug', b'release'))
    def test_rejects_privileged_hooks(self):
        with self.assertRaisesRegex(RecipeError, "unsupported"):
            validate_recipe_bytes(VALID + b'\n[build.hooks]\npost_install = "rm -rf /"\n')
    def test_rejects_path_traversal(self):
        with self.assertRaisesRegex(RecipeError, "normalized"):
            validate_recipe_bytes(VALID.replace(b'"bin/hello-world"', b'"../../escape"'))
    def test_rejects_non_https_source(self):
        with self.assertRaisesRegex(RecipeError, "HTTPS"):
            validate_recipe_bytes(VALID.replace(b"https://", b"git://"))
    def test_requires_license_notices(self):
        with self.assertRaisesRegex(RecipeError, "license"):
            validate_recipe_bytes(VALID.replace(b'["LICENSE", "NOTICE"]', b"[]"))
    def test_rejects_unknown_keys(self):
        with self.assertRaises(RecipeError):
            validate_recipe_bytes(VALID + b'\n[package]\nrun_as_root = true\n')

if __name__ == "__main__":
    unittest.main()
