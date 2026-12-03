#!/usr/bin/env bash
# 命名检查：按 .clang-tidy 的 readability-identifier-naming 诊断改动文件，只报告不修改。
#
# 用法：
#   bash scripts/naming-check.sh                 # 检查本次暂存的 .cpp
#   bash scripts/naming-check.sh src/ArcItem.cpp # 检查指定文件
#
# 环境变量：TIDY / MINGW_DIR / QT_DIR 可覆盖默认路径；SKIP_NAMING_CHECK=1 直接跳过。
# 说明：clang 不能直接解析 GCC 15 的 libstdc++，因此只把 libstdc++ 与 win32 头按
# -isystem 传入，并补 __GCC_ATOMIC_* 宏与 windows-gnu target（与 .clang-tidy 注释一致）。
set -euo pipefail

if [ "${SKIP_NAMING_CHECK:-0}" = "1" ]; then
    echo "naming-check: skipped (SKIP_NAMING_CHECK=1)"
    exit 0
fi

ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT"

if [ ! -f build/compile_commands.json ]; then
    echo "naming-check: build/compile_commands.json 不存在，跳过（先配置构建目录才有编译数据库）"
    exit 0
fi

# clang-tidy 与 MinGW 头目录：先认环境变量，再按 Qt / VS Code 的常见安装位置找。
find_tidy() {
    local candidate
    for candidate in \
        "$HOME/.vscode/extensions/"ms-vscode.cpptools-*/LLVM/bin/clang-tidy.exe \
        /c/Users/*/.vscode/extensions/ms-vscode.cpptools-*/LLVM/bin/clang-tidy.exe \
        /mnt/c/Users/*/.vscode/extensions/ms-vscode.cpptools-*/LLVM/bin/clang-tidy.exe \
        /d/Qt/Tools/QtCreator/bin/clang/bin/clang-tidy.exe \
        /mnt/d/Qt/Tools/QtCreator/bin/clang/bin/clang-tidy.exe; do
        [ -x "$candidate" ] && { printf '%s' "$candidate"; return 0; }
    done
    command -v clang-tidy 2>/dev/null || true
}

find_mingw() {
    local candidate
    for candidate in "${MINGW_DIR:-}" /d/Qt/Tools/mingw1510_64 /mnt/d/Qt/Tools/mingw1510_64 \
        /c/Qt/Tools/mingw1510_64 /mnt/c/Qt/Tools/mingw1510_64; do
        [ -n "$candidate" ] && [ -d "$candidate/lib/gcc/x86_64-w64-mingw32" ] && {
            printf '%s' "$candidate"
            return 0
        }
    done
    return 0
}

TIDY=${TIDY:-$(find_tidy)}
MINGW_DIR=${MINGW_DIR:-$(find_mingw)}
CXX_INC=$(ls -d "$MINGW_DIR"/lib/gcc/x86_64-w64-mingw32/*/include/c++ 2>/dev/null | head -n 1 || true)
GCC_INC=$(ls -d "$MINGW_DIR"/lib/gcc/x86_64-w64-mingw32/*/include 2>/dev/null | head -n 1 || true)
if [ -z "$CXX_INC" ] || [ ! -x "$TIDY" ]; then
    echo "naming-check: 找不到 clang-tidy 或 MinGW 头目录（可用 TIDY / MINGW_DIR 覆盖），跳过命名检查"
    exit 0
fi

# Windows 上的 clang-tidy.exe 只认盘符路径：MSYS 用 cygpath，WSL 用 wslpath，其余原样。
if command -v cygpath >/dev/null 2>&1; then
    to_win() { cygpath -m "$1"; }
elif command -v wslpath >/dev/null 2>&1 && [[ "$TIDY" == *.exe ]]; then
    to_win() { wslpath -m "$1"; }
else
    to_win() { printf '%s' "$1"; }
fi
EXTRA=(
    --extra-arg=--target=x86_64-w64-windows-gnu
    "--extra-arg=-isystem$(to_win "$CXX_INC")"
    "--extra-arg=-isystem$(to_win "$CXX_INC/x86_64-w64-mingw32")"
    "--extra-arg=-isystem$(to_win "$CXX_INC/backward")"
    "--extra-arg=-isystem$(to_win "$GCC_INC")"
    "--extra-arg=-isystem$(to_win "$MINGW_DIR/x86_64-w64-mingw32/include")"
)
for m in BOOL CHAR CHAR16_T CHAR32_T WCHAR_T SHORT INT LONG LLONG POINTER; do
    EXTRA+=("--extra-arg=-D__GCC_ATOMIC_${m}_LOCK_FREE=2")
done
EXTRA+=("--extra-arg=-D__GCC_ATOMIC_TEST_AND_SET_TRUEVAL=1")

if [ "$#" -gt 0 ]; then
    FILES=("$@")
else
    mapfile -t FILES < <(git diff --cached --name-only --diff-filter=ACMR -- '*.cpp')
fi

if [ "${#FILES[@]}" -eq 0 ]; then
    echo "naming-check: 没有需要检查的 .cpp"
    exit 0
fi

status=0
for f in "${FILES[@]}"; do
    case "$f" in
        *.cpp | *.h) ;;
        *) continue ;;
    esac
    hits=$("$TIDY" -p build --config-file=.clang-tidy "${EXTRA[@]}" "$f" 2>&1 |
        grep -E "warning: .*\[readability-identifier-naming\]" || true)
    if [ -n "$hits" ]; then
        echo "$hits"
        status=1
    fi
done

if [ "$status" -ne 0 ]; then
    echo "naming-check: 命名不合规范，见上方 \`invalid case style\` 条目" >&2
else
    echo "naming-check: 通过（${#FILES[@]} 个文件）"
fi
exit "$status"
