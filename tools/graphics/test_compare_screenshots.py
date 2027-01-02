import tempfile
import unittest
from pathlib import Path
from PIL import Image
from compare_screenshots import compare


class ScreenshotCompareTests(unittest.TestCase):
    def test_identical_images_report_zero_error_and_full_ssim(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            image = Image.new("RGB", (8, 8), (40, 80, 120))
            ref, actual = root / "ref.png", root / "actual.png"
            image.save(ref)
            image.save(actual)
            result = compare(ref, actual, root / "out", "identical")
            self.assertEqual(result["mean_absolute_error_rgb_0_255"], 0)
            self.assertEqual(result["changed_pixel_fraction"], 0)
            self.assertAlmostEqual(result["global_luminance_ssim"], 1.0)
            self.assertTrue((root / "out" / "overlay.png").is_file())
            self.assertTrue((root / "out" / "difference.png").is_file())
            self.assertTrue((root / "out" / "metrics.json").is_file())

    def test_dimension_mismatch_is_rejected_not_resized(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            Image.new("RGB", (8, 8)).save(root / "ref.png")
            Image.new("RGB", (9, 8)).save(root / "actual.png")
            with self.assertRaisesRegex(ValueError, "dimensions differ"):
                compare(root / "ref.png", root / "actual.png", root / "out", "mismatch")


if __name__ == "__main__":
    unittest.main()
