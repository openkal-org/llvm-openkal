# llvm-openkal

LLVM for the [openkal](https://github.com/openkal-org/openkal) platform: what it takes to build a program of
llvm-project as an ok image, one ELF program for each architecture that is started the same on Linux, macOS, Windows
and a web page.

| Part | What it is |
|---|---|
| [`patches/`](patches/README.md) | what LLVM decides from the host when it is compiled, and an image decides when it starts |
| [`okgen/`](okgen/) | a program that has llvm-project's own CMake build the libraries and objects of one of its programs, with the conventions mcpp states for the target |
| [`image/`](image/) | the compiler, the linker and the binary tools as one image: `clang`, `lld`, `llvm-ar`, `llvm-nm`, `llvm-objcopy`, `clang-scan-deps`, for x86-64, AArch64 and WebAssembly |
| [`tools/image.sh`](tools/image.sh) | the steps from llvm-project's source to the image and its checks |

## Who uses it

- [xim-pkgindex](https://github.com/openxlings/xim-pkgindex) builds and publishes the image: it is the package `llvm`
  on the platform openkal (`xlings install llvm --platform openkal`).
- [mcppls-clangd](https://github.com/Sunrisepeak/mcppls-clangd) builds clangd as an image with `okgen` and the series.

## Build

```bash
tools/image.sh 23.1.3 path/to/llvm-project x86_64 out    # cmake, ninja, a C++ compiler and mcpp on PATH
```

`llvm-project` is the source of that release as upstream publishes it. Nothing is downloaded but the packages mcpp
resolves.

## License

Apache-2.0 WITH LLVM-exception, as LLVM.
