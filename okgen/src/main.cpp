// okgen: the objects and static libraries of one program of llvm-project for an ok image (`<arch>-openkal`), built by
// llvm-project's own CMake with the conventions mcpp states for the target (its build's contract), and named for the
// link mcpp performs (`okgen --help`).
//
// 1. A CMake toolchain file from the contract: the C and C++ compilers and their words, which hold the target side (the
//    C library's and the C++ runtime's headers, `__OPENKAL__`, the realised C environment), and the archiver. Nothing
//    is linked by CMake.
// 2. llvm-project configured for the target once, with the host's tablegen; a word that changes configures it again.
// 3. The objects and libraries the program's own link line names, and the compiler's headers, built.
// 4. Those objects, then the libraries, in that order, between --start-group and --end-group, as a response file the
//    link reads (`@<file>`).
import std;
import nlohmann.json;
import mcpplibs.os;

namespace {

using Json = nlohmann::json;
namespace fs = std::filesystem;
namespace os = mcpplibs::os;

[[noreturn]] void fail(std::string_view what) {
    std::println(std::cerr, "okgen: {}", what);
    std::exit(1);
}

std::string read_file(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    if (!in) fail(std::format("cannot read {}", p.string()));
    return std::string(std::istreambuf_iterator<char>(in), {});
}

void write_file(const fs::path& p, std::string_view text) {
    fs::create_directories(p.parent_path());
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    if (!out) fail(std::format("cannot write {}", p.string()));
    out << text;
}

// A word as CMake reads it inside a quoted string.
std::string cmake_quoted(std::string_view word) {
    std::string out;
    for (char c : word) {
        if (c == '"' || c == '\\' || c == '$') out.push_back('\\');
        out.push_back(c);
    }
    return out;
}

// The words, joined for a CMake flags string; a word with a blank is quoted for the shell CMake
// hands the line to.
std::string flags_string(const Json& words) {
    std::string out;
    for (const auto& w : words) {
        if (!w.is_string()) continue;
        auto word = w.get<std::string>();
        if (word.find(' ') != std::string::npos) word = "'" + word + "'";
        if (!out.empty()) out += ' ';
        out += word;
    }
    return out;
}

constexpr std::string_view USAGE { R"(usage: okgen build <option>... [-- <word>...]

  --contract <file>        what mcpp states of the build for the target (`${mcpp.contract}`)
  --llvm <dir>             llvm-project, with the series of this repository
  --host-tools <dir>       this machine's tablegen programs
  --zlib <dir>             zlib's headers; the library is linked by mcpp
  --build <dir>            where CMake builds
  --response <file>        the response file to write
  --program <name>         the program of llvm-project (`llvm`, `clangd`)
  --version-suffix <text>  what follows LLVM's version in the program's own
  --own-main               the program's own units (its main among them) are left out: the link has others

The words go to CMake after the ones every image has, and win over them (`-DLLVM_ENABLE_PROJECTS=clang;lld`).
)" };

struct Options {
    fs::path contract, llvm, hostTools, zlib, build, response;
    std::string program, versionSuffix;
    bool ownMain = false;
    std::vector<std::string> words;
};

Options parsed(std::span<const std::string> args) {
    Options o;
    const std::map<std::string_view, fs::path*> paths {
        {"--contract", &o.contract}, {"--llvm", &o.llvm}, {"--host-tools", &o.hostTools},
        {"--zlib", &o.zlib}, {"--build", &o.build}, {"--response", &o.response},
    };
    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string_view name = args[i];
        if (name == "--") { o.words.assign(args.begin() + static_cast<std::ptrdiff_t>(i) + 1, args.end()); break; }
        if (name == "--own-main") { o.ownMain = true; continue; }
        if (i + 1 == args.size()) fail(std::format("{} has no value\n{}", name, USAGE));
        const auto& value = args[++i];
        if (const auto at = paths.find(name); at != paths.end()) *at->second = value;
        else if (name == "--program") o.program = value;
        else if (name == "--version-suffix") o.versionSuffix = value;
        else fail(std::format("there is no option {}\n{}", name, USAGE));
    }
    for (const auto& [name, path] : paths)
        if (path->empty()) fail(std::format("{} is missing\n{}", name, USAGE));
    if (o.program.empty()) fail(std::format("--program is missing\n{}", USAGE));
    return o;
}

// Runs a program with this one's streams; its failure is this program's.
void run(const fs::path& program, std::vector<std::string> args, const fs::path& cwd = {}) {
    os::process::spawn_options o;
    o.program = program;
    o.args = std::move(args);
    o.cwd = cwd;
    o.out = os::process::stdio::inherit;
    o.err = os::process::stdio::inherit;
    auto p = os::process::process::spawn(o);
    if (!p) fail(std::format("cannot start {}: {}", program.string(), p.error().message()));
    auto status = p->wait();
    if (!status || !status->success()) fail(std::format("{} failed", program.filename().string()));
}

// The program's standard output.
std::string output_of(const fs::path& program, std::vector<std::string> args) {
    os::process::spawn_options o;
    o.program = program;
    o.args = std::move(args);
    auto r = os::process::run(o);
    if (!r) fail(std::format("cannot start {}: {}", program.string(), r.error().message()));
    if (!r->status.success()) fail(std::format("{} failed: {}", program.filename().string(), r->err));
    return r->out;
}

// The toolchain file. `<arch>-openkal` is a target CMake does not know, so the system is named
// Linux, which selects the POSIX paths of LLVM's sources, and the code itself is told otherwise by
// `__OPENKAL__`, which the contract's words carry.
std::string toolchain_of(const Json& contract, std::string_view arch, const fs::path& zlib, const Options& o) {
    const auto& c = contract.at("compile").at("c");
    const auto& cxx = contract.at("compile").at("cxx");
    const auto archiver = contract.at("link").value("archiver", "");
    const fs::path bin = fs::path(cxx.value("program", "")).parent_path();
    std::string ranlib = (bin / "llvm-ranlib").generic_string();
    std::string stated = "# " + o.program + o.versionSuffix + "\n";   // so that another word configures the tree again
    for (const auto& word : o.words) stated += "# " + word + "\n";
    return std::format(
        "# Generated by okgen from mcpp's contract for {0}-openkal.\n"
        "# zlib (LLVM_ENABLE_ZLIB=FORCE_ON), headers from {7}; another tree reconfigures this one.\n"
        "set(CMAKE_SYSTEM_NAME Linux)\n"
        "set(CMAKE_SYSTEM_PROCESSOR {0})\n"
        "set(CMAKE_C_COMPILER \"{1}\")\n"
        "set(CMAKE_CXX_COMPILER \"{2}\")\n"
        "set(CMAKE_AR \"{3}\")\n"
        "set(CMAKE_RANLIB \"{4}\")\n"
        "set(CMAKE_C_FLAGS_INIT \"{5}\")\n"
        "set(CMAKE_CXX_FLAGS_INIT \"{6}\")\n"
        "# Nothing is linked by CMake: the image is linked and sealed by mcpp.\n"
        "set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)\n"
        "set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)\n"
        "set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)\n"
        "set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)\n"
        "set(CMAKE_FIND_ROOT_PATH /nonexistent)\n{8}",
        arch, cmake_quoted(c.value("program", "")), cmake_quoted(cxx.value("program", "")),
        cmake_quoted(archiver), cmake_quoted(ranlib),
        cmake_quoted(flags_string(c.value("args", Json::array()))),
        cmake_quoted(flags_string(cxx.value("args", Json::array()))), zlib.generic_string(), stated);
}

// The words of a ninja command line, as the shell would split them (single and double quotes).
std::vector<std::string> split_command(std::string_view line) {
    std::vector<std::string> out;
    std::string cur;
    char quote = 0;
    bool any = false;
    for (std::size_t i = 0; i < line.size(); ++i) {
        const char c = line[i];
        if (quote) {
            if (c == quote) quote = 0;
            else if (c == '\\' && quote == '"' && i + 1 < line.size()) cur.push_back(line[++i]);
            else cur.push_back(c);
            continue;
        }
        if (c == '\'' || c == '"') { quote = c; any = true; continue; }
        if (c == ' ' || c == '\t') {
            if (any || !cur.empty()) out.push_back(std::move(cur));
            cur.clear();
            any = false;
            continue;
        }
        if (c == '\\' && i + 1 < line.size()) { cur.push_back(line[++i]); continue; }
        cur.push_back(c);
    }
    if (any || !cur.empty()) out.push_back(std::move(cur));
    return out;
}

// The directory of zlib.h in compat.zlib-ng's tree: the tree itself or its one top directory.
fs::path zlib_headers(const fs::path& root) {
    if (fs::exists(root / "zlib.h")) return root;
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(root, ec))
        if (entry.is_directory() && fs::exists(entry.path() / "zlib.h")) return entry.path();
    fail(std::format("{} has no zlib.h", root.string()));
}

int build(const Options& o) {
    const Json contract = Json::parse(read_file(o.contract), nullptr, false);
    if (!contract.is_object()) fail(std::format("{} is not a contract", o.contract.string()));
    const auto target = contract.value("target", "");
    const auto dash = target.find('-');
    if (dash == std::string::npos || target.substr(dash + 1) != "openkal")
        fail(std::format("the contract is for {}, not an ok image (<arch>-openkal)", target));
    const auto arch = target.substr(0, dash);

    const auto cmake = os::env::find_executable("cmake");
    const auto ninja = os::env::find_executable("ninja");
    if (!cmake || !ninja) fail("cmake and ninja are needed on PATH");

    // 1, 2: the toolchain file, and the configuration when it changed.
    const auto& buildDir = o.build;
    const auto toolchain = buildDir / "openkal.cmake";
    const auto zlibHeaders = zlib_headers(o.zlib);
    const auto text = toolchain_of(contract, arch, zlibHeaders, o);
    const bool changed = !fs::exists(toolchain) || read_file(toolchain) != text;
    if (changed) {
        write_file(toolchain, text);
        // CMake reads a toolchain file's `*_FLAGS_INIT` at a directory's first configuration
        // only, so a changed contract (another platform, C library or openkal) is configured
        // from the start; ninja then rebuilds what the new commands change.
        std::error_code ec;
        fs::remove(buildDir / "CMakeCache.txt", ec);
        fs::remove_all(buildDir / "CMakeFiles", ec);
    }
    if (changed || !fs::exists(buildDir / "build.ninja")) {
        const auto tool = [&](std::string_view name) { return (o.hostTools / name).generic_string(); };
        std::vector<std::string> configure {
            "-G", "Ninja", "-S", (o.llvm / "llvm").generic_string(), "-B", buildDir.generic_string(),
            "-DCMAKE_TOOLCHAIN_FILE=" + toolchain.generic_string(),
            "-DCMAKE_BUILD_TYPE=Release",
            "-DLLVM_APPEND_VC_REV=OFF",
            "-DLLVM_TARGETS_TO_BUILD=X86;AArch64",
            "-DLLVM_HOST_TRIPLE=" + arch + "-unknown-linux-gnu",
            "-DLLVM_TABLEGEN=" + tool("llvm-tblgen"),
            "-DCLANG_TABLEGEN=" + tool("clang-tblgen"),
            "-DLLVM_NATIVE_TOOL_DIR=" + o.hostTools.generic_string(),
            "-DLLVM_ENABLE_PLUGINS=OFF", "-DLLVM_ENABLE_WERROR=OFF",
            // zlib, as the native programs have it (compressed debug sections, clangd's index shards). CMake is given
            // the headers; the library is linked by mcpp, so the one CMake names (`z`) appears only in the program's
            // link line here, which nothing runs.
            "-DLLVM_ENABLE_ZLIB=FORCE_ON",
            "-DZLIB_INCLUDE_DIR=" + zlibHeaders.generic_string(), "-DZLIB_LIBRARY=z",
            "-DLLVM_ENABLE_ZSTD=OFF", "-DLLVM_ENABLE_LIBXML2=OFF",
            "-DLLVM_ENABLE_TERMINFO=OFF", "-DLLVM_ENABLE_LIBEDIT=OFF", "-DLLVM_ENABLE_FFI=OFF",
            "-DLLVM_ENABLE_LIBPFM=OFF", "-DLLVM_ENABLE_CURL=OFF", "-DLLVM_ENABLE_HTTPLIB=OFF",
            "-DLLVM_INCLUDE_TESTS=OFF", "-DLLVM_INCLUDE_BENCHMARKS=OFF", "-DLLVM_INCLUDE_EXAMPLES=OFF",
            "-DLLVM_BUILD_TOOLS=OFF", "-DLLVM_INCLUDE_UTILS=OFF",
            "-DCLANG_ENABLE_ARCMT=OFF", "-DCLANG_PLUGIN_SUPPORT=OFF",
            "-DLLVM_VERSION_SUFFIX=" + o.versionSuffix,
        };
        configure.insert(configure.end(), o.words.begin(), o.words.end());
        run(*cmake, std::move(configure));
    }

    // 3: the program's own link line names its libraries (`ninja -t commands`: its last command).
    const auto commands = output_of(*ninja, {"-C", buildDir.generic_string(), "-t", "commands", "bin/" + o.program});
    std::string last;
    for (std::size_t at = 0; at < commands.size();) {
        const auto end = commands.find('\n', at);
        const auto line = commands.substr(at, end == std::string::npos ? std::string::npos : end - at);
        if (!line.empty()) last = line;
        if (end == std::string::npos) break;
        at = end + 1;
    }
    std::vector<std::string> libraries;
    // The objects the line names beside the libraries: the program's own units, and object libraries whose units register
    // themselves when the program starts and which nothing refers to (clangd's refactorings). As members of an archive
    // none of those would be linked, and the line names them for that reason.
    std::vector<std::string> objects;
    const auto own = "/CMakeFiles/" + o.program + ".dir/";
    for (const auto& word : split_command(last)) {
        if (word.ends_with(".a")) {
            if (std::ranges::find(libraries, word) == libraries.end()) libraries.push_back(word);
        } else if (word.ends_with(".o") && (!o.ownMain || word.find(own) == std::string::npos)) {
            if (std::ranges::find(objects, word) == objects.end()) objects.push_back(word);
        }
    }
    if (libraries.empty()) fail(std::format("{}'s link line names no static library", o.program));
    if (objects.empty()) fail(std::format("{}'s link line names no object", o.program));
    std::vector<std::string> targets = libraries;
    targets.insert(targets.end(), objects.begin(), objects.end());
    // The compiler's own headers, which are read beside the program (lib/clang/<version>/include).
    targets.push_back("clang-resource-headers");
    std::vector<std::string> args{"-C", buildDir.generic_string()};
    if (auto jobs = os::env::get("JOBS")) { args.push_back("-j"); args.push_back(*jobs); }
    for (const auto& t : targets) args.push_back(t);
    run(*ninja, args);

    // 4: the response file, the objects and the libraries absolute.
    std::string rsp;
    for (const auto& o : objects) rsp += (buildDir / o).lexically_normal().generic_string() + "\n";
    rsp += "--start-group\n";
    for (const auto& l : libraries) rsp += (buildDir / l).lexically_normal().generic_string() + "\n";
    rsp += "--end-group\n";
    write_file(o.response, rsp);
    std::println("okgen: {} libraries and {} objects for {}-openkal in {}", libraries.size(), objects.size(), arch, o.response.string());
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    const std::vector<std::string> args(argv + 1, argv + argc);
    if (args.size() > 1 && args[0] == "build") return build(parsed(std::span(args).subspan(1)));
    const bool help = !args.empty() && (args[0] == "--help" || args[0] == "-h");
    std::print(help ? std::cout : std::cerr, "{}", USAGE);
    return help ? 0 : 2;
}
