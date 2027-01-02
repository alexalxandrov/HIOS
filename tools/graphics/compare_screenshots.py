#!/usr/bin/env python3
"""Compare matched Tahoe reference and HIOS screenshots.

Requires Pillow. Deliberately refuses implicit resize/crop/alignment: capture
configuration and UI state must be matched before pixel metrics are meaningful.
"""
from __future__ import annotations

import argparse
import json
import math
import sys
from pathlib import Path
from PIL import Image, ImageChops, ImageEnhance, ImageStat


def compare(reference_path: Path, actual_path: Path, output_dir: Path, label: str) -> dict:
    reference = Image.open(reference_path).convert("RGB")
    actual = Image.open(actual_path).convert("RGB")
    if reference.size != actual.size:
        raise ValueError(
            f"Image dimensions differ: reference={reference.size}, actual={actual.size}. "
            "Capture at the same effective resolution; no automatic scaling is performed."
        )

    output_dir.mkdir(parents=True, exist_ok=True)
    width, height = reference.size
    ref_pixels = list(reference.getdata())
    act_pixels = list(actual.getdata())
    total_channels = width * height * 3
    abs_sum = 0
    changed_pixels = 0
    for rp, ap in zip(ref_pixels, act_pixels):
        pixel_changed = False
        for rv, av in zip(rp, ap):
            delta = abs(rv - av)
            abs_sum += delta
            pixel_changed = pixel_changed or delta != 0
        changed_pixels += int(pixel_changed)

    mae = abs_sum / total_channels
    ref_stats = ImageStat.Stat(reference)
    act_stats = ImageStat.Stat(actual)
    # Global SSIM over luminance; useful for tracking, not a substitute for
    # aligned visual inspection or a windowed SSIM implementation.
    ref_l = reference.convert("L")
    act_l = actual.convert("L")
    rs = ImageStat.Stat(ref_l)
    ats = ImageStat.Stat(act_l)
    mu_x, mu_y = rs.mean[0], ats.mean[0]
    var_x, var_y = rs.stddev[0] ** 2, ats.stddev[0] ** 2
    covariance = sum(
        (x - mu_x) * (y - mu_y)
        for x, y in zip(ref_l.getdata(), act_l.getdata())
    ) / (width * height)
    c1, c2 = (0.01 * 255) ** 2, (0.03 * 255) ** 2
    denominator = (mu_x * mu_x + mu_y * mu_y + c1) * (var_x + var_y + c2)
    ssim = ((2 * mu_x * mu_y + c1) * (2 * covariance + c2) / denominator
            if denominator else 1.0)

    overlay = Image.blend(reference, actual, 0.5)
    overlay.save(output_dir / "overlay.png")
    diff = ImageChops.difference(reference, actual)
    ImageEnhance.Contrast(diff).enhance(4.0).save(output_dir / "difference.png")

    result = {
        "label": label,
        "status": "MEASURED / DEVIATIONS OPEN",
        "reference": str(reference_path),
        "actual": str(actual_path),
        "width": width,
        "height": height,
        "alignment": "none; exact dimensions required; pixel coordinates compared directly",
        "mean_absolute_error_rgb_0_255": round(mae, 6),
        "changed_pixel_fraction": round(changed_pixels / (width * height), 8),
        "global_luminance_ssim": round(ssim, 8),
        "reference_rgb_mean": [round(x, 4) for x in ref_stats.mean],
        "actual_rgb_mean": [round(x, 4) for x in act_stats.mean],
        "artifacts": ["overlay.png", "difference.png"],
        "limitations": [
            "Global luminance SSIM is a coarse tracking metric, not windowed SSIM.",
            "Metrics do not establish fidelity acceptance; inspect captures and interaction evidence.",
            "Capture version/build, display scale, appearance, wallpaper, accessibility and UI state must be recorded separately."
        ]
    }
    (output_dir / "metrics.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    (output_dir / "report.md").write_text(
        "# Screenshot comparison\n\n"
        f"- Label: {label}\n- Dimensions: {width} × {height}\n"
        f"- RGB MAE: {mae:.6f} / 255\n"
        f"- Changed-pixel fraction: {changed_pixels / (width * height):.6%}\n"
        f"- Global luminance SSIM: {ssim:.8f}\n"
        "- Status: **MEASURED / DEVIATIONS OPEN** (not fidelity-accepted)\n\n"
        "Inspect `overlay.png` and `difference.png`. These global metrics do not "
        "replace region-level review or pointer/keyboard interaction tests.\n",
        encoding="utf-8"
    )
    return result


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--reference", required=True, type=Path, help="macOS Tahoe reference PNG")
    parser.add_argument("--actual", required=True, type=Path, help="HIOS screenshot PNG")
    parser.add_argument("--output-dir", required=True, type=Path)
    parser.add_argument("--label", default="unnamed-state")
    args = parser.parse_args()
    try:
        result = compare(args.reference, args.actual, args.output_dir, args.label)
    except (OSError, ValueError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2
    print(json.dumps(result, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
