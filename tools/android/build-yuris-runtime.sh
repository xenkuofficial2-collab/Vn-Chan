#!/usr/bin/env bash
# Build the pinned upstream YU-RIS Android host and copy its JNI libraries
# into Nyanroid. This does not build an APK or include game data.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
TEXT_BASE_PATCH="$ROOT/tools/android/yuris-kernel-text-base.patch"
PIN="70adf3a455c95bcc6cbc566621e1cef37bb75d04"
URL="https://github.com/NotFaceGUI/yuris-kernel.git"
WORK="${YURIS_BUILD_WORKDIR:-${TMPDIR:-/tmp}/nyanroid-yuris-kernel-$PIN}"
if [[ $# -gt 0 ]]; then ABIS=("$@"); else ABIS=(arm64-v8a); fi

if ! command -v git >/dev/null 2>&1; then
  echo "error: git is required" >&2; exit 2
fi
if [[ -z "${ANDROID_HOME:-${ANDROID_SDK_ROOT:-}}" ]]; then
  echo "error: set ANDROID_HOME (or ANDROID_SDK_ROOT)" >&2; exit 2
fi

if [[ ! -d "$WORK/.git" ]]; then
  rm -rf "$WORK"
  git clone --filter=blob:none "$URL" "$WORK"
fi
git -C "$WORK" fetch --depth 1 origin "$PIN"
git -C "$WORK" checkout --detach "$PIN"
# A reused work dir still carries the previous run's edits, which would make
# the patch apply fail on the second run.
git -C "$WORK" checkout -- .

# Cargo's cache lives outside the disposable upstream checkout. The pinned
# upstream build script copies its output from "$WORK/target", so expose the
# external cache at that exact path through a symlink.
CARGO_TARGET_CACHE="${CARGO_TARGET_DIR:-$WORK/target}"
if [[ "$CARGO_TARGET_CACHE" != "$WORK/target" ]]; then
  mkdir -p "$CARGO_TARGET_CACHE"
  rm -rf "$WORK/target"
  ln -s "$CARGO_TARGET_CACHE" "$WORK/target"
fi

# Apply the Android-specific upstream fixes maintained in this fork.
if ! git -C "$WORK" apply --unidiff-zero --check "$ROOT/tools/android/yuris-kernel-android.patch"; then
  echo "error: tools/android/yuris-kernel-android.patch does not apply to $PIN" >&2
  echo "       regenerate it from a diff of a real upstream checkout; hunk" >&2
  echo "       counts or context lines edited by hand will not apply." >&2
  exit 1
fi
git -C "$WORK" apply --unidiff-zero "$ROOT/tools/android/yuris-kernel-android.patch"
if ! git -C "$WORK" apply --unidiff-zero --check "$TEXT_BASE_PATCH"; then
  echo "error: tools/android/yuris-kernel-text-base.patch does not apply after the main YU-RIS patch" >&2
  exit 1
fi
git -C "$WORK" apply --unidiff-zero "$TEXT_BASE_PATCH"

# Run the font, bounded dialogue-reveal, and WGPU text parity regressions on
# the host before the slower Android cross-build. The WGPU test verifies both
# first-glyph and appended-glyph automatic dialogue frames against the CPU path.
if [[ "${YURIS_RUN_FONT_TESTS:-1}" == "1" ]]; then
  (
    cd "$WORK"
    cargo test --locked -p yu-font -p yu-rt --lib
    cargo test --locked -p yu-backend-wgpu --test wgpu text_layout_frames_match_soft_exactly
  )
fi

# Upstream builds look for FFmpeg relative to their own checkout. CI builds
# FFmpeg once in Nyanroid, so point upstream at that exact, already-built tree.
# Invoke with bash because the pinned upstream tree lacks the executable bit.
(
  cd "$WORK"
  YURIS_FFMPEG_ANDROID_DIR="$ROOT/third_party/ffmpeg/android" \
    YURIS_SO_ONLY=1 bash tools/android/build.sh "${ABIS[@]}"
)

for abi in "${ABIS[@]}"; do
  case "$abi" in arm64-v8a|x86_64) ;;
    *) echo "error: unsupported ABI: $abi" >&2; exit 2 ;;
  esac
  src="$WORK/android/app/src/main/jniLibs/$abi"
  dst="$ROOT/android/app/src/main/jniLibs/$abi"
  for lib in libyu_host_android.so libc++_shared.so; do
    if [[ ! -s "$src/$lib" ]]; then
      echo "error: upstream build did not produce $src/$lib" >&2; exit 1
    fi
  done
  mkdir -p "$dst"
  cp "$src/libyu_host_android.so" "$dst/"
  cp "$src/libc++_shared.so" "$dst/"
  echo "staged $abi YU-RIS host libraries in $dst"
done

echo "YU-RIS native libraries staged. They are not wired into game launch yet."
