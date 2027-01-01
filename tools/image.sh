#!/usr/bin/env bash
# image.sh <version> <llvm-project> <architecture> <out>: LLVM's compiler, linker and binary tools as an image of
# openkal, from the source of a release as upstream publishes it. cmake, ninja, a C++ compiler, git, python3 and mcpp
# are on PATH; the images started to check what was built are of this machine's architecture.
#
#   <out>/bin/llvm     the image; it is the tool it is started as (`clang++`, `ld.lld`, `llvm-ar`)
#   <out>/lib/clang    the compiler's own headers
#   <out>/LICENSE.TXT
#
# The series is applied to <llvm-project> unless it was before. What is built lies beside <out>, in <out>.work.
set -euo pipefail
die() { echo "image.sh: $*" >&2; exit 1; }
[[ $# == 4 ]] || die "usage: image.sh <version> <llvm-project> <architecture> <out>"
version="$1"; llvm="$(cd "$2" && pwd)"; arch="$3"; mkdir -p "$4" "$4.work"; out="$(cd "$4" && pwd)"; work="$(cd "$4.work" && pwd)"
here="$(cd "$(dirname "$0")/.." && pwd)"; jobs="${JOBS:-$(nproc)}"

[[ -d "$llvm/.git" ]] || git -C "$llvm" init -q
while read -r patch; do
    if git -C "$llvm" apply --check -R "$here/patches/$patch" 2>/dev/null; then continue; fi
    git -C "$llvm" apply "$here/patches/$patch" || die "$patch does not apply to LLVM $version"
done < "$here/patches/series"

echo "image.sh: this machine's tablegen"
cmake -G Ninja -S "$llvm/llvm" -B "$work/host" -DCMAKE_BUILD_TYPE=Release -DLLVM_ENABLE_PROJECTS=clang -DLLVM_TARGETS_TO_BUILD=X86 \
    -DLLVM_INCLUDE_TESTS=OFF -DLLVM_INCLUDE_BENCHMARKS=OFF -DLLVM_ENABLE_ZSTD=OFF -DLLVM_ENABLE_ZLIB=OFF -DLLVM_ENABLE_LIBXML2=OFF \
    > "$work/host.log" 2>&1 || { tail -40 "$work/host.log"; exit 1; }
ninja -C "$work/host" -j "$jobs" llvm-tblgen llvm-min-tblgen clang-tblgen >> "$work/host.log" 2>&1 || { tail -40 "$work/host.log"; exit 1; }

echo "image.sh: the image for $arch"
rm -rf "$work/image" "$work/okgen"; cp -R "$here/image" "$here/okgen" "$work/"
sed -i.was "s/^version = \"[^\"]*\"/version = \"$version\"/" "$work/image/mcpp.toml"
export LLVM_SOURCE="$llvm" LLVM_HOST_TOOLS="$work/host/bin" JOBS="$jobs"
cd "$work/image"
mcpp build --release --target "$arch-openkal"
mkdir -p "$out/bin" "$out/lib"
cp "$(ls target/"$arch"-openkal/*/bin/llvm.oke)" "$out/bin/llvm"
rm -rf "$out/lib/clang"; cp -RL "$(find target -type d -path '*/llvm/lib/clang' | head -1)" "$out/lib/clang"
cp "$llvm/llvm/LICENSE.TXT" "$out/LICENSE.TXT"

echo "image.sh: what it does"
run() { mcpp run --release --target "$arch-openkal" -- "$@"; }
t="$work/check"; rm -rf "$t"; mkdir -p "$t"
printf 'int next(int a) { return a + 1; }\n' > "$t/t.c"
run clang --version | tee "$t/version"
grep -qE "^clang version $version( |$)" "$t/version" || die "the image is not clang $version"
run clang --target="$arch-unknown-linux-musl" -O2 -c "$t/t.c" -o "$t/t.o"
run ld.lld -r "$t/t.o" -o "$t/u.o"
run llvm-nm "$t/u.o" | grep -q ' T next$' || die "the image compiles and links nothing"
run llvm-ar rcs "$t/t.a" "$t/t.o"
run llvm-objcopy --strip-debug "$t/u.o" "$t/s.o"
run clang --target=wasm32 -O2 -c "$t/t.c" -o "$t/w.o"
run wasm-ld --no-entry --export=next "$t/w.o" -o "$t/next.wasm"
[[ "$(head -c 4 "$t/next.wasm" | od -An -tx1 | tr -d ' ')" == 0061736d ]] || die "the image links no WebAssembly"
ls -l "$out/bin/llvm"
