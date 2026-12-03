#!/usr/bin/env bash
# 格式检查：按根目录 .clang-format 对 .cpp / .h 跑 clang-format --dry-run。
# 参考版本 clang-format 18.1.8：换版本可能改变折行策略，版本不同只提示不阻断，
# 真正阻断的是「文件与 .clang-format 的输出不一致」。
#
# 用法：
#   bash scripts/check-format.sh                 # 检查暂存的 .cpp / .h
#   bash scripts/check-format.sh src/ArcItem.cpp # 检查指定文件
#
# 环境变量：CLANG_FORMAT 覆盖可执行文件；SKIP_FORMAT_CHECK=1 直接跳过。
set -uo pipefail

REFERENCE_VERSION="18.1.8"

if [ "${SKIP_FORMAT_CHECK:-0}" = "1" ]; then
    echo "check-format: skipped (SKIP_FORMAT_CHECK=1)"
    exit 0
fi

ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT"

CLANG_FORMAT=${CLANG_FORMAT:-clang-format}
if ! command -v "$CLANG_FORMAT" >/dev/null 2>&1; then
    echo "check-format: 未找到 clang-format，跳过（参考版本 $REFERENCE_VERSION）"
    exit 0
fi

version="$("$CLANG_FORMAT" --version 2>/dev/null | grep -oE '[0-9]+\.[0-9]+\.[0-9]+' | head -n 1)"
if [ "${version:-unknown}" != "$REFERENCE_VERSION" ]; then
    echo "check-format: 当前 clang-format ${version:-unknown}，参考版本 $REFERENCE_VERSION；差异若只在折行，先确认版本再改代码"
fi

if [ "$#" -gt 0 ]; then
    FILES=("$@")
else
    mapfile -t FILES < <(git diff --cached --name-only --diff-filter=ACMR -- '*.cpp' '*.h')
fi

EXISTING=()
for file in "${FILES[@]}"; do
    case "$file" in
        *.cpp|*.h) [ -f "$file" ] && EXISTING+=("$file") ;;
    esac
done

if [ "${#EXISTING[@]}" -eq 0 ]; then
    echo "check-format: 没有需要检查的文件"
    exit 0
fi

if output="$("$CLANG_FORMAT" --dry-run --Werror "${EXISTING[@]}" 2>&1)"; then
    echo "check-format: 通过（${#EXISTING[@]} 个文件）"
    exit 0
fi

printf '%s\n' "$output"
echo "check-format: 有文件不符合 .clang-format，先跑 clang-format -i 再提交" >&2
exit 1
