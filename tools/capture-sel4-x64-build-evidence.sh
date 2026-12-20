#!/usr/bin/env bash
# Read-only capture of a completed seL4 kernel build configuration.
# Copies evidence into OUTDIR; it never changes BUILD_DIR.
set -Eeuo pipefail

usage() {
  printf 'Usage: %s BUILD_DIR OUTDIR\n' "$0" >&2
  exit 2
}

[[ $# -eq 2 ]] || usage
BUILD_INPUT="$1"
OUT_INPUT="$2"

[[ -d "$BUILD_INPUT" ]] || { echo "ERROR: build directory missing" >&2; exit 2; }
BUILD_DIR="$(cd -- "$BUILD_INPUT" && pwd -P)"
mkdir -p "$OUT_INPUT"
OUT_DIR="$(cd -- "$OUT_INPUT" && pwd -P)"

[[ -f "$BUILD_DIR/CMakeCache.txt" ]] || {
  echo "ERROR: CMakeCache.txt missing in $BUILD_DIR" >&2
  exit 2
}

cp -- "$BUILD_DIR/CMakeCache.txt" "$OUT_DIR/CMakeCache.txt"
REPORT="$OUT_DIR/report.txt"

{
  echo "HIOS seL4 X64 build configuration evidence"
  echo "Build directory: $BUILD_DIR"
  echo "Captured at: $(date -u +%Y-%m-%dT%H:%M:%SZ)"
  echo
  echo "## CMake cache values"
  grep -E '^(CMAKE_BUILD_TYPE|CMAKE_C_COMPILER|CMAKE_C_COMPILER_VERSION|CMAKE_LINKER|KernelPlatform|KernelSel4Arch|KernelVerificationBuild|KernelFastpath|KernelIOMMU|KernelMaxNumNodes|KernelOptimisation|KernelIsMCS|KernelNumDomains|KernelX86MicroArch|PLATFORM|RELEASE|SIMULATION|VERIFICATION):' "$BUILD_DIR/CMakeCache.txt" || true
  echo
  echo "## Generated and built files"
} | tee "$REPORT"

mapfile -t evidence_files < <(
  find "$BUILD_DIR" -type f \
    \( -name 'config.h' -o -name 'gen_config.h' -o -name 'kernel_all_pp.c' -o -name 'kernel.elf' \) \
    -print | sort
)

if [[ ${#evidence_files[@]} -eq 0 ]]; then
  echo "ERROR: no generated config, preprocessed kernel or kernel ELF found" | tee -a "$REPORT" >&2
  exit 1
fi

for file in "${evidence_files[@]}"; do
  rel="${file#"$BUILD_DIR"/}"
  destination="$OUT_DIR/files/$rel"
  mkdir -p "$(dirname -- "$destination")"
  cp -- "$file" "$destination"
  printf '%s\n' "$rel" | tee -a "$REPORT"
done

{
  echo
  echo "## Fastpath configuration macro"
  if grep -R -n -E '^#[[:space:]]*define[[:space:]]+CONFIG_FASTPATH([[:space:]]|$)' "$OUT_DIR/files" --include='config.h' --include='gen_config.h'; then
    echo "CONFIG_FASTPATH: defined"
  else
    echo "CONFIG_FASTPATH: not found in captured generated headers"
  fi

  echo
  echo "## Fastpath x86 syscall-entry call sites in preprocessed kernel"
  if grep -R -n -F 'fastpath_call(cptr, msgInfo)' "$OUT_DIR/files" --include='kernel_all_pp.c'; then
    echo "fastpath_call call site: present"
  else
    echo "fastpath_call call site: absent"
  fi
  if grep -R -n -E 'fastpath_reply_recv\(cptr, msgInfo(, reply)?\)' "$OUT_DIR/files" --include='kernel_all_pp.c'; then
    echo "fastpath_reply_recv call site: present"
  else
    echo "fastpath_reply_recv call site: absent"
  fi

  echo
  echo "## Relevant Ninja compile commands"
  if command -v ninja >/dev/null 2>&1 && [[ -f "$BUILD_DIR/build.ninja" ]]; then
    ninja -C "$BUILD_DIR" -t commands | grep -E 'fastpath\.c|c_traps\.c|kernel_all_pp' || true
  else
    echo "Ninja build metadata not found"
  fi

  echo
  echo "## SHA-256"
  find "$OUT_DIR" -type f ! -name 'report.txt' -print0 | sort -z | xargs -0 -r sha256sum
  echo
  echo "Scope: this captures build inputs/outputs only; it does not execute or validate l4v proofs, establish binary verification, or qualify hardware."
} | tee -a "$REPORT"

if ! find "$OUT_DIR/files" -type f -name 'kernel.elf' -print -quit | grep -q .; then
  echo "ERROR: kernel.elf was not captured" | tee -a "$REPORT" >&2
  exit 1
fi
if ! find "$OUT_DIR/files" -type f -name 'kernel_all_pp.c' -print -quit | grep -q .; then
  echo "ERROR: kernel_all_pp.c was not captured" | tee -a "$REPORT" >&2
  exit 1
fi

echo "EVIDENCE CAPTURE COMPLETE: $OUT_DIR"
