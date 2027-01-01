# The series

What LLVM decides from the host when it is compiled, an ok image has to decide when it starts (openkal clause 12). The
patches are in `series`, in order, in the form `git am` and `git apply` read, and apply to each release of
`llvm-project` that [`LLVM_VERSIONS`](../LLVM_VERSIONS) names.

| Patch | What it changes | Dropped when |
|---|---|---|
| `0001-run-as-an-ok-image.patch` | path style, the program's own name, the default target, the real name of a file | upstream decides them when a program for several systems starts |
| `0002-processors-and-claims.patch` | the physical cores, a thread's claim on the processors | upstream knows openkal as a target |
| `0003-a-lock-file-by-rename.patch` | how a lock file is published | openkal has a second name for a file |
| `0004-the-mode-of-an-output-by-its-name.patch` | how `llvm-objcopy` and `llvm-strip` give an output the mode of their input | openkal says of an open file that it can be started |

- Every change is under `__OPENKAL__`: a tree with the series builds the same native programs as one without it.
- A patch here is of `llvm/` or `clang/`. What one program of `clang-tools-extra` needs is that program's own, in the
  repository that builds it.
- The patches were split from the openkal series of
  [mcppls-clangd](https://github.com/Sunrisepeak/mcppls-clangd), whose clangd image has run with them on four systems
  since its 0.0.20.
