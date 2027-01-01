# Design

## Why LLVM needs more than a target

An ok image is one ELF program for each architecture, started on every system. LLVM asks the host about itself in many
places when it is compiled: how paths are written, what the default target is, where the program lies, how many
processors there are. In an image each of these is a question to the system it is started on. The series answers them by
openkal's calls; everything else LLVM asks of a POSIX system is the C library's, and needs no change.

## Who builds what

| Step | By |
|---|---|
| the libraries of LLVM, clang and lld | llvm-project's own CMake, configured by `okgen` from what mcpp states of the target |
| the link and the seal of the image | mcpp, as for any program for openkal |
| the image that is published | xim-pkgindex's `res-build`, by `tools/image.sh` of a commit of this repository |

CMake links nothing. It is told that the system is Linux, which selects the POSIX paths of the sources; the code itself
is told otherwise by `__OPENKAL__`. `okgen` reads the program's link line out of the build CMake wrote, so the list of
libraries is LLVM's and not a copy of it.

## One program

The compiler, the linker and the binary tools are LLVM's multi-call program. It takes the name it is started as, so
each tool is that name of one file: a link where the system starts images itself, and a name the runner is given
elsewhere. What no build needs of it is left out, and it is compiled for size (`image/build.mcpp`): on a web page an
image is translated to WebAssembly, and what the page holds for a module is several times the module. A machine with a
compiler of its own system uses that one for its builds.

## What is checked

- The series applies to every release `LLVM_VERSIONS` names.
- On each architecture the image compiles C for its own architecture and for WebAssembly, links both, and its archiver
  and object tools read the result.
