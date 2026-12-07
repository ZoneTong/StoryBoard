#!/usr/bin/env bash
#
# Cross-platform portable packager. The app name is derived from the project root folder.
#
# Supported hosts:
#   Windows : Git Bash / MSYS2 / Cygwin, packages a win64 zip with windeployqt
#   macOS   : packages <Project>.app with macdeployqt
#   Linux   : packages a tar.gz with Qt libraries/plugins
#   WSL     : treated as a Linux host (same code path as Linux). A Windows package
#             built on the Windows side is still packable via --platform windows
#             --build-dir <dir on the Windows drive>.
#
# The script never terminates a running project process. It refuses to
# overwrite a package directory that is currently in use.
#
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"

VERSION=""
BUILD_DIR=""
QT_DIR_ARG=""
OUTPUT_DIR="$ROOT"
PACKAGE_NAME=""
PLATFORM=""
DO_BUILD=0
SKIP_SELF_TEST=0
SELF_TEST_BASE=""
SKIP_ARCHIVE=0
EXPECTED_PASSED=""

usage() {
    cat <<'EOF'
Usage: package-portable.sh [options]

Options:
  --build                 Build the configured build directory before packaging
  --build-dir <dir>      Build directory (default: build)
  --qt-dir <dir>         Qt installation directory (default: auto-detect qmake/Qt roots)
  --version <version>    Assert version matches CMakeLists.txt (optional)
  --output-dir <dir>     Directory that receives the package/zip (default: project root)
  --package-name <name>  Override the package directory name
  --platform <name>      windows|macos|linux (default: host platform)
  --expected-passed <n>  Require exactly n passing checks (0 = accept current count)
  --self-test-dir <dir>  Base directory for the temporary self-test copy (default: system temp)
  --skip-self-test       Skip --self-test (not recommended)
  --no-archive           Prepare the package directory only, do not compress it
  -h, --help             Show this help

Examples:
  bash scripts/package-portable.sh
  bash scripts/package-portable.sh --build
  bash scripts/package-portable.sh --qt-dir /opt/Qt/6.8.0/gcc_64
EOF
}

die() {
    printf 'error: %s\n' "$*" >&2
    exit 1
}

# 应用名与根目录文件夹名一致；只做目标名安全化，避免空格或特殊字符破坏路径。
APP_NAME="${STORYBOARD_APP_NAME:-$(basename "$ROOT")}"
APP_NAME="$(printf '%s' "$APP_NAME" | sed 's/[^A-Za-z0-9_.+-]/_/g')"
case "$APP_NAME" in
    [0-9]*|.*) APP_NAME="_$APP_NAME" ;;
esac
[ -n "$APP_NAME" ] || die "cannot derive app name from project folder"

# WSL 归在 Linux 宿主里：内核与工具链都是 Linux，只是能直接调 Windows 的 exe。
# 只有「把路径交给 Windows 程序」这一件事需要区分，所以这里只保留两个路径助手，
# 不再按宿主各写一套分支。
is_wsl() {
    [ -r /proc/version ] && grep -qi microsoft /proc/version
}

# 交给 CMake / windeployqt 等 Windows 程序的路径：Git Bash 用 cygpath，WSL 用 wslpath，
# 其余平台原样返回。统一用 -m（正斜杠）形式，两者都接受，也免得再按工具分两套。
win_path() {
    local path="$1"
    if command -v cygpath >/dev/null 2>&1; then
        cygpath -m "$path"
    elif is_wsl && command -v wslpath >/dev/null 2>&1; then
        wslpath -m "$path"
    else
        printf '%s\n' "$path"
    fi
}

# 命令行上传进来的 Windows 写法（如 D:\Qt\6.8.0\mingw_64）先转成当前 shell 认识的路径。
to_posix_path() {
    local path="$1"
    if command -v cygpath >/dev/null 2>&1; then
        cygpath -u "$path"
    elif is_wsl && command -v wslpath >/dev/null 2>&1; then
        wslpath -u "$path" 2>/dev/null || printf '%s\n' "$path"
    else
        printf '%s\n' "$path"
    fi
}

while [ "$#" -gt 0 ]; do
    case "$1" in
        --build) DO_BUILD=1; shift ;;
        --build-dir) [ "$#" -ge 2 ] || die "--build-dir needs a value"; BUILD_DIR="$2"; shift 2 ;;
        --qt-dir) [ "$#" -ge 2 ] || die "--qt-dir needs a value"; QT_DIR_ARG="$2"; shift 2 ;;
        --version) [ "$#" -ge 2 ] || die "--version needs a value"; VERSION="$2"; shift 2 ;;
        --output-dir) [ "$#" -ge 2 ] || die "--output-dir needs a value"; OUTPUT_DIR="$2"; shift 2 ;;
        --package-name) [ "$#" -ge 2 ] || die "--package-name needs a value"; PACKAGE_NAME="$2"; shift 2 ;;
        --platform) [ "$#" -ge 2 ] || die "--platform needs a value"; PLATFORM="$2"; shift 2 ;;
        --expected-passed) [ "$#" -ge 2 ] || die "--expected-passed needs a value"; EXPECTED_PASSED="$2"; shift 2 ;;
        --skip-self-test) SKIP_SELF_TEST=1; shift ;;
        --self-test-dir) [ "$#" -ge 2 ] || die "--self-test-dir needs a value"; SELF_TEST_BASE="$2"; shift 2 ;;
        --no-archive) SKIP_ARCHIVE=1; shift ;;
        -h|--help) usage; exit 0 ;;
        *) die "unknown option: $1" ;;
    esac
done

[ -n "$QT_DIR_ARG" ] && QT_DIR_ARG="$(to_posix_path "$QT_DIR_ARG")"
[ -n "$BUILD_DIR" ] && BUILD_DIR="$(to_posix_path "$BUILD_DIR")"
[ -n "$OUTPUT_DIR" ] && OUTPUT_DIR="$(to_posix_path "$OUTPUT_DIR")"

case "$(uname -s)" in
    MINGW*|MSYS*|CYGWIN*) HOST_PLATFORM=windows ;;
    Darwin) HOST_PLATFORM=macos ;;
    Linux) HOST_PLATFORM=linux ;;
    *) die "unsupported host: $(uname -s)" ;;
esac

# 默认打宿主自己的包；要别的平台的包必须显式写 --platform。
if [ -z "$PLATFORM" ]; then
    PLATFORM="$HOST_PLATFORM"
fi
case "$PLATFORM" in
    windows|macos|linux) ;;
    *) die "unsupported platform: $PLATFORM" ;;
esac

# 一条跨平台规则替掉「WSL 特判」：构建必须在目标平台上做。
# MinGW 生成器只能在 Windows 侧跑，gcc/macdeployqt 也各自绑系统；
# 想从别的宿主打包，就在目标机器上构建好，再用 --build-dir 指过去。
if [ "$DO_BUILD" = 1 ] && [ "$PLATFORM" != "$HOST_PLATFORM" ]; then
    die "cannot --build a $PLATFORM package on a $HOST_PLATFORM host: build it on $PLATFORM and pass --build-dir"
fi

CMAKE_VERSION="$(sed -n 's/^[[:space:]]*project([^)]* VERSION \([0-9][0-9.]*\).*/\1/p' "$ROOT/CMakeLists.txt" | head -n 1)"
[ -n "$CMAKE_VERSION" ] || die "cannot read project version from CMakeLists.txt"
if [ -n "$VERSION" ] && [ "$VERSION" != "$CMAKE_VERSION" ]; then
    die "--version $VERSION does not match CMakeLists.txt project version $CMAKE_VERSION; bump CMakeLists.txt instead"
fi
VERSION="$CMAKE_VERSION"

if [ -z "$BUILD_DIR" ]; then
    # 默认与 CMake 预设 / 日常构建目录保持一致，避免误拿旧 out 里的二进制打包。
    BUILD_DIR="$ROOT/build"
fi
[ -n "$OUTPUT_DIR" ] || die "output directory must not be empty"
BUILD_DIR="$(cd "$(dirname "$BUILD_DIR")" 2>/dev/null && pwd)/$(basename "$BUILD_DIR")" || die "invalid build directory"

case "$PLATFORM" in
    windows) SUFFIX="win64" ;;
    macos) SUFFIX="macos" ;;
    linux) SUFFIX="linux-$(uname -m)" ;;
esac
if [ -z "$PACKAGE_NAME" ]; then
    PACKAGE_NAME="$APP_NAME-$VERSION-$SUFFIX-portable"
fi
[ -n "$PACKAGE_NAME" ] || die "package name must not be empty"
case "$PACKAGE_NAME" in
    */*|*\\*|*..*) die "invalid package name: $PACKAGE_NAME" ;;
esac
PACKAGE_DIR="$OUTPUT_DIR/$PACKAGE_NAME"
case "$PLATFORM" in
    windows|macos) ZIP_PATH="$PACKAGE_DIR.zip" ;;
    linux) ZIP_PATH="$PACKAGE_DIR.tar.gz" ;;
esac
REPORT_NAME="portable-selftest.txt"

mkdir -p "$OUTPUT_DIR"
OUTPUT_DIR="$(cd "$OUTPUT_DIR" && pwd)"
PACKAGE_DIR="$OUTPUT_DIR/$PACKAGE_NAME"
case "$PLATFORM" in
    windows|macos) ZIP_PATH="$PACKAGE_DIR.zip" ;;
    linux) ZIP_PATH="$PACKAGE_DIR.tar.gz" ;;
esac

# Only clean a directory that is directly under the chosen output directory.
case "$PACKAGE_DIR" in
    "$OUTPUT_DIR"/*) ;;
    *) die "refusing to clean a path outside the output directory: $PACKAGE_DIR" ;;
esac

if [ -n "$EXPECTED_PASSED" ]; then
    case "$EXPECTED_PASSED" in
        ''|*[!0-9]*) die "--expected-passed must be a number" ;;
    esac
else
    # 自检条数随功能增减而变，写死基线只会让每次加用例都漏一个必改点；
    # 默认只要求「0 failed」，需要卡住「用例被误删」时显式传 --expected-passed <n>。
    EXPECTED_PASSED=0
fi

qt_tool_exists() {
    [ -x "$1" ] || [ -x "$1.exe" ]
}

find_qt_dir() {
    if [ -n "$QT_DIR_ARG" ]; then
        qt_tool_exists "$QT_DIR_ARG/bin/qmake" || \
        qt_tool_exists "$QT_DIR_ARG/bin/qmake6" || \
        qt_tool_exists "$QT_DIR_ARG/bin/qtpaths" || \
            die "invalid Qt directory: $QT_DIR_ARG"
        (cd "$QT_DIR_ARG" && pwd)
        return
    fi

    # 这台机器上可能同时装着 Qt 5 和 Qt 6，PATH 里的 qmake 未必是 Qt 6，所以逐个校验大版本。
    local tool prefix version
    for tool in qmake6 qtpaths6 qmake qtpaths; do
        command -v "$tool" >/dev/null 2>&1 || continue
        version="$("$tool" -query QT_VERSION 2>/dev/null || true)"
        [ "${version%%.*}" = 6 ] || continue
        prefix="$("$tool" -query QT_INSTALL_PREFIX 2>/dev/null || true)"
        if [ -n "$prefix" ] && [ -d "$prefix/bin" ]; then
            (cd "$prefix" && pwd)
            return
        fi
    done

    local candidates=()
    shopt -s nullglob
    case "$PLATFORM" in
        windows)
            candidates=(/d/Qt/*/mingw*_64 /c/Qt/*/mingw*_64 "$HOME"/Qt/*/mingw*_64)
            ;;
        macos)
            candidates=("$HOME"/Qt/*/macos /opt/Qt/*/macos /usr/local/Qt/*/macos)
            ;;
        linux)
            candidates=("$HOME"/Qt/*/gcc_64 /opt/Qt/*/gcc_64 /usr/lib/qt6 /usr/lib/x86_64-linux-gnu/qt6)
            ;;
    esac
    shopt -u nullglob
    [ "${#candidates[@]}" -gt 0 ] || die "Qt 6 installation not found; use --qt-dir <dir>"

    # 按版本倒序排，跳过 Qt 5 之类的大版本，取最新的 Qt 6。
    local sorted=() candidate
    while IFS= read -r candidate; do
        [ -n "$candidate" ] || continue
        qt_tool_exists "$candidate/bin/qmake" || \
        qt_tool_exists "$candidate/bin/qmake6" || \
        qt_tool_exists "$candidate/bin/qtpaths" || continue
        version="$("$candidate/bin/qmake" -query QT_VERSION 2>/dev/null || \
                  "$candidate/bin/qmake6" -query QT_VERSION 2>/dev/null || true)"
        [ "${version%%.*}" = 6 ] || continue
        sorted+=("$candidate")
    done < <(printf '%s\n' "${candidates[@]}" | sort -rV)

    [ "${#sorted[@]}" -gt 0 ] || die "Qt 6 installation not found; use --qt-dir <dir>"
    printf '%s\n' "${sorted[0]}"
}

QT_DIR="$(find_qt_dir)"
QT_BIN="$QT_DIR/bin"
[ -d "$QT_BIN" ] || die "Qt bin directory not found: $QT_BIN"

qt_query() {
    local key="$1"
    local tool path out
    for tool in qmake qmake6; do
        for path in "$QT_BIN/$tool" "$QT_BIN/$tool.exe"; do
            if [ -x "$path" ]; then
                out="$("$path" -query "$key" 2>/dev/null || true)"
                if [ -n "$out" ]; then
                    printf '%s\n' "$out"
                    return 0
                fi
            fi
        done
        path="$(command -v "$tool" 2>/dev/null || command -v "$tool.exe" 2>/dev/null || true)"
        if [ -n "$path" ]; then
            out="$("$path" -query "$key" 2>/dev/null || true)"
            if [ -n "$out" ]; then
                printf '%s\n' "$out"
                return 0
            fi
        fi
    done
    return 1
}

find_cmake() {
    if command -v cmake >/dev/null 2>&1; then
        command -v cmake
        return
    fi
    local qt_root
    qt_root="$(cd "$QT_DIR/../.." && pwd)"
    for candidate in "$qt_root/Tools"/CMake*/bin/cmake.exe "$qt_root/Tools"/CMake*/bin/cmake; do
        [ -x "$candidate" ] && { printf '%s\n' "$candidate"; return; }
    done
    die "cmake not found; add it to PATH or use Qt's Tools/CMake"
}
CMAKE="$(find_cmake 2>/dev/null || true)"
if [ "$DO_BUILD" = 1 ] && [ -z "$CMAKE" ]; then
    die "cmake is required for --build"
fi

find_mingw() {
    local qt_root="$(cd "$QT_DIR/../.." && pwd)"
    for candidate in "$qt_root/Tools"/mingw*_64; do
        [ -x "$candidate/bin/g++.exe" ] && { printf '%s\n' "$candidate"; return; }
    done
    if command -v g++.exe >/dev/null 2>&1; then
        dirname "$(command -v g++.exe)"
        return
    fi
    die "MinGW toolchain not found under $qt_root/Tools"
}

join_jobs() {
    if command -v nproc >/dev/null 2>&1; then nproc
    elif command -v sysctl >/dev/null 2>&1; then sysctl -n hw.ncpu
    else printf '4\n'; fi
}

if [ "$DO_BUILD" = 1 ]; then
    build_arg="$BUILD_DIR"
    root_arg="$ROOT"
    qt_arg="$QT_DIR"
    mingw_arg=""
    if [ "$PLATFORM" = windows ]; then
        build_arg="$(win_path "$BUILD_DIR")"
        root_arg="$(win_path "$ROOT")"
        qt_arg="$(win_path "$QT_DIR")"
    fi
    if [ ! -f "$BUILD_DIR/CMakeCache.txt" ]; then
        printf 'Configuring %s ...\n' "$BUILD_DIR"
        if [ "$PLATFORM" = windows ]; then
            mingw="$(find_mingw)"
            mingw_arg="$(win_path "$mingw")"
            "$CMAKE" -S "$root_arg" -B "$build_arg" -G "MinGW Makefiles" \
                "-DCMAKE_BUILD_TYPE=Release" \
                "-DCMAKE_PREFIX_PATH=$qt_arg" \
                "-DCMAKE_C_COMPILER=$mingw_arg/bin/gcc.exe" \
                "-DCMAKE_CXX_COMPILER=$mingw_arg/bin/g++.exe" \
                "-DCMAKE_MAKE_PROGRAM=$mingw_arg/bin/mingw32-make.exe"
        else
            "$CMAKE" -S "$root_arg" -B "$build_arg" "-DCMAKE_BUILD_TYPE=Release" "-DCMAKE_PREFIX_PATH=$qt_arg"
        fi
    fi
    printf 'Building %s ...\n' "$BUILD_DIR"
    "$CMAKE" --build "$build_arg" --parallel "$(join_jobs)"
fi

case "$PLATFORM" in
    windows) EXE="$BUILD_DIR/bin/$APP_NAME.exe" ;;
    linux) EXE="$BUILD_DIR/bin/$APP_NAME" ;;
    macos) EXE="" ;;
esac
if [ "$PLATFORM" != macos ]; then
    [ -f "$EXE" ] || die "executable not found: $EXE (run with --build or build first)"
fi

if [ "$PLATFORM" = windows ]; then
    WINDEPLOYQT="$QT_BIN/windeployqt.exe"
    [ -x "$WINDEPLOYQT" ] || WINDEPLOYQT="$(command -v windeployqt 2>/dev/null || command -v windeployqt.exe 2>/dev/null || true)"
    [ -n "$WINDEPLOYQT" ] || die "windeployqt not found"
fi

if [ "$PLATFORM" = macos ]; then
    MACDEPLOYQT="$QT_BIN/macdeployqt"
    [ -x "$MACDEPLOYQT" ] || die "macdeployqt not found: $MACDEPLOYQT"
fi

# Refuse to delete a package that is currently running.
if [ -d "$PACKAGE_DIR" ]; then
    if [ "$PLATFORM" = linux ] || [ "$PLATFORM" = macos ]; then
        if command -v pgrep >/dev/null 2>&1 && pgrep -f "$PACKAGE_DIR" >/dev/null 2>&1; then
            die "package is currently running: $PACKAGE_DIR"
        fi
    elif [ "$PLATFORM" = windows ] && command -v powershell.exe >/dev/null 2>&1; then
        win_pkg="$(win_path "$PACKAGE_DIR")"
        if powershell.exe -NoProfile -Command "Get-Process '$APP_NAME' -ErrorAction SilentlyContinue | Where-Object { \$_.Path -like '$win_pkg\\*' } | Select-Object -First 1 -ExpandProperty Id" | grep -q '[0-9]'; then
            die "package is currently running: $PACKAGE_DIR"
        fi
    fi
    rm -rf "$PACKAGE_DIR"
fi
mkdir -p "$PACKAGE_DIR"

render_readme() {
    local dest="$1"
    local template="$SCRIPT_DIR/portable-readme-$PLATFORM.txt"
    if [ -f "$template" ]; then
        awk -v version="$VERSION" -v app="$APP_NAME" -v settings="StoryBoard.ini" \
            '{ gsub(/@VERSION@/, version); gsub(/@APP_NAME@/, app); gsub(/@SETTINGS_FILE@/, settings); print }' \
            "$template" > "$dest"
    else
        printf '%s %s portable package\n' "$APP_NAME" "$VERSION" > "$dest"
    fi
}

run_self_test() {
    local package_dir="$1"
    local report="$package_dir/$REPORT_NAME"
    # 自检的删除 / 移动 / 恢复类用例要真的能删掉自己的临时文件。包建在仓库树里时，
    # 仓库自带的 ACL（Everyone:(DENY)(DC)）会把这些用例成片踩挂，跟代码无关。
    # 便携包本来就是自包含的，所以复制到系统临时目录跑，跑完把报告抄回包旁边。
    local base_dir="${SELF_TEST_BASE:-${TMPDIR:-/tmp}}"
    mkdir -p "$base_dir" || die "cannot create the self-test base directory: $base_dir"
    local test_dir
    test_dir="$(mktemp -d "$base_dir/storyboard-selftest-XXXXXX")" ||
        die "cannot create a temporary directory under $base_dir"
    local staged="$test_dir/$APP_NAME"
    printf 'Self-test runs from a temporary copy: %s\n' "$test_dir"
    cp -R "$package_dir" "$staged" || { rm -rf "$test_dir"; die "cannot copy the package for the self-test"; }
    # Windows 分支在工作目录里写相对报告名（POSIX 绝对路径 Windows 程序认不了），
    # 其余平台直接用绝对路径。
    local staged_report="$test_dir/$REPORT_NAME"
    if [ "$PLATFORM" = windows ]; then
        staged_report="$staged/$REPORT_NAME"
    fi

    if [ "$PLATFORM" = windows ]; then
        (
            cd "$staged"
            # offscreen 让自检不弹窗也能写出报告；桌面直接跑脚本时同样生效。
            env -u QT_PLUGIN_PATH -u QT_QPA_PLATFORM_PLUGIN_PATH -u STORYBOARD_LANG \
                QT_QPA_PLATFORM=offscreen \
                "./$APP_NAME.exe" --self-test "$REPORT_NAME"
        )
    elif [ "$PLATFORM" = macos ]; then
        env -u QT_PLUGIN_PATH -u QT_QPA_PLATFORM_PLUGIN_PATH -u STORYBOARD_LANG \
            QT_QPA_PLATFORM=offscreen \
            "$staged/$APP_NAME.app/Contents/MacOS/$APP_NAME" --self-test "$staged_report"
    else
        env -u QT_QPA_PLATFORM_PLUGIN_PATH -u STORYBOARD_LANG \
            LD_LIBRARY_PATH="$staged${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" \
            QT_PLUGIN_PATH="$staged/plugins" \
            QT_QPA_PLATFORM=offscreen \
            "$staged/$APP_NAME" --self-test "$staged_report"
    fi

    if [ -f "$staged_report" ]; then
        cp "$staged_report" "$report"
    fi
    rm -rf "$test_dir"

    [ -f "$report" ] || die "self-test report not found: $report"
    local summary
    summary="$(awk '/^SUMMARY/{ p=$2; f=$4 } END { gsub(",", "", p); gsub(",", "", f); print p " " f }' "$report")"
    local passed failed
    read -r passed failed <<< "$summary"
    [ -n "$passed" ] && [ -n "$failed" ] || die "self-test summary not found in $report"
    printf 'Self-test: %s passed, %s failed\n' "$passed" "$failed"
    [ "$failed" -eq 0 ] || die "self-test failed: $failed case(s)"
    if [ "$EXPECTED_PASSED" -gt 0 ] && [ "$passed" -ne "$EXPECTED_PASSED" ]; then
        die "expected $EXPECTED_PASSED passing checks, got $passed (use --expected-passed 0 to accept)"
    fi
}

bundle_linux() {
    cp "$EXE" "$PACKAGE_DIR/$APP_NAME"
    local qt_libs qt_plugins
    qt_libs="$(qt_query QT_INSTALL_LIBS || true)"
    qt_plugins="$(qt_query QT_INSTALL_PLUGINS || true)"
    [ -n "$qt_libs" ] || die "cannot query QT_INSTALL_LIBS from Qt"
    [ -n "$qt_plugins" ] || die "cannot query QT_INSTALL_PLUGINS from Qt"
    shopt -s nullglob
    for lib in "$qt_libs"/libQt6*.so* "$qt_libs"/libicu*.so*; do
        [ -e "$lib" ] && cp -a "$lib" "$PACKAGE_DIR/"
    done
    shopt -u nullglob
    mkdir -p "$PACKAGE_DIR/plugins"
    for sub in platforms imageformats iconengines styles tls networkinformation generic; do
        if [ -d "$qt_plugins/$sub" ]; then
            cp -R "$qt_plugins/$sub" "$PACKAGE_DIR/plugins/"
        fi
    done
    cat > "$PACKAGE_DIR/qt.conf" <<'EOF'
[Paths]
Plugins = plugins
EOF
    if [ -d "$ROOT/examples" ]; then
        mkdir -p "$PACKAGE_DIR/examples"
        cp -R "$ROOT/examples/." "$PACKAGE_DIR/examples/"
    fi
    # 部署目录旁的 shapes 会被程序扫描：把仓库里的样例模板一并放进包里。
    if [ -d "$ROOT/examples/shapes" ]; then
        mkdir -p "$PACKAGE_DIR/shapes"
        cp -R "$ROOT/examples/shapes/." "$PACKAGE_DIR/shapes/"
    fi
    render_readme "$PACKAGE_DIR/README.txt"
}

bundle_macos() {
    local app_src
    app_src="$BUILD_DIR/bin/$APP_NAME.app"
    if [ ! -d "$app_src" ]; then
        app_src="$(find "$BUILD_DIR/bin" -maxdepth 1 -name '*.app' -type d | head -n 1)"
    fi
    [ -n "$app_src" ] || die "no .app bundle found under $BUILD_DIR/bin (build a macOS app first)"
    cp -R "$app_src" "$PACKAGE_DIR/$APP_NAME.app"
    "$MACDEPLOYQT" "$PACKAGE_DIR/$APP_NAME.app" -always-overwrite
    local app="$PACKAGE_DIR/$APP_NAME.app"
    mkdir -p "$app/Contents/PlugIns/platforms" "$app/Contents/MacOS/examples"
    if [ -f "$QT_DIR/plugins/platforms/libqoffscreen.dylib" ]; then
        cp "$QT_DIR/plugins/platforms/libqoffscreen.dylib" "$app/Contents/PlugIns/platforms/"
    fi
    if [ -d "$ROOT/examples" ]; then
        cp -R "$ROOT/examples/." "$app/Contents/MacOS/examples/"
        mkdir -p "$PACKAGE_DIR/examples"
        cp -R "$ROOT/examples/." "$PACKAGE_DIR/examples/"
    fi
    render_readme "$PACKAGE_DIR/README.txt"
}

bundle_windows() {
    cp "$EXE" "$PACKAGE_DIR/$APP_NAME.exe"
    "$WINDEPLOYQT" --release --no-translations --compiler-runtime \
        --dir "$(win_path "$PACKAGE_DIR")" "$(win_path "$PACKAGE_DIR/$APP_NAME.exe")"
    if [ -f "$QT_DIR/plugins/platforms/qoffscreen.dll" ]; then
        mkdir -p "$PACKAGE_DIR/platforms"
        cp "$QT_DIR/plugins/platforms/qoffscreen.dll" "$PACKAGE_DIR/platforms/"
    fi
    if [ -d "$ROOT/examples" ]; then
        mkdir -p "$PACKAGE_DIR/examples"
        cp -R "$ROOT/examples/." "$PACKAGE_DIR/examples/"
    fi
    # 部署目录旁的 shapes 会被程序扫描：把仓库里的样例模板一并放进包里。
    if [ -d "$ROOT/examples/shapes" ]; then
        mkdir -p "$PACKAGE_DIR/shapes"
        cp -R "$ROOT/examples/shapes/." "$PACKAGE_DIR/shapes/"
    fi
    render_readme "$PACKAGE_DIR/README.txt"
}

create_zip() {
    [ -e "$ZIP_PATH" ] && rm -f "$ZIP_PATH"
    case "$PLATFORM" in
        windows)
            if command -v zip >/dev/null 2>&1; then
                (cd "$OUTPUT_DIR" && zip -qr "$(basename "$ZIP_PATH")" "$PACKAGE_NAME")
            else
                [ -n "$CMAKE" ] || die "zip is unavailable and cmake was not found"
                (cd "$OUTPUT_DIR" && "$CMAKE" -E tar cf "$(basename "$ZIP_PATH")" --format=zip "$PACKAGE_NAME")
            fi
            ;;
        macos)
            if command -v ditto >/dev/null 2>&1; then
                ditto -c -k --keepParent "$PACKAGE_DIR" "$ZIP_PATH"
            else
                (cd "$OUTPUT_DIR" && zip -qr "$(basename "$ZIP_PATH")" "$PACKAGE_NAME")
            fi
            ;;
        linux)
            tar -C "$OUTPUT_DIR" -czf "$ZIP_PATH" "$PACKAGE_NAME"
            ;;
    esac
    [ -f "$ZIP_PATH" ] || die "zip was not created: $ZIP_PATH"
}

hash_file() {
    if command -v sha256sum >/dev/null 2>&1; then
        sha256sum "$1" | awk '{print $1}'
    elif command -v shasum >/dev/null 2>&1; then
        shasum -a 256 "$1" | awk '{print $1}'
    elif command -v certutil >/dev/null 2>&1; then
        certutil -hashfile "$1" SHA256 | sed -n '2p' | tr -d ' \r'
    elif command -v certutil.exe >/dev/null 2>&1; then
        certutil.exe -hashfile "$1" SHA256 | sed -n '2p' | tr -d ' \r'
    else
        printf 'unavailable\n'
    fi
}

case "$PLATFORM" in
    windows) bundle_windows ;;
    linux) bundle_linux ;;
    macos) bundle_macos ;;
esac

# 许可证要求分发时随附条款与第三方声明；README.md 按需求随包分发，方便包内用户查阅。
for doc in LICENSE LICENSE-LGPL-3.0 THIRD-PARTY-NOTICES.md README.md; do
    if [ -f "$ROOT/$doc" ]; then
        cp "$ROOT/$doc" "$PACKAGE_DIR/$doc"
    fi
done

if [ "$SKIP_SELF_TEST" -eq 0 ]; then
    run_self_test "$PACKAGE_DIR"
    work_dir="$PACKAGE_DIR/storyboard-selftest-work"
    [ -d "$work_dir" ] && rm -rf "$work_dir"
fi

if [ "$SKIP_ARCHIVE" -eq 0 ]; then
    create_zip
fi

printf '\nPortable package: %s\n' "$PACKAGE_DIR"
if [ "$SKIP_ARCHIVE" -eq 0 ]; then
    printf 'Archive:          %s\n' "$ZIP_PATH"
    printf 'Archive size:     %s bytes\n' "$(wc -c < "$ZIP_PATH" | tr -d '[:space:]')"
    printf 'Archive SHA256:   %s\n' "$(hash_file "$ZIP_PATH")"
else
    printf 'Archive:          skipped (package directory only)\n'
fi
if [ "$SKIP_SELF_TEST" -eq 0 ]; then
    printf 'Self-test report: %s\n' "$PACKAGE_DIR/$REPORT_NAME"
fi

