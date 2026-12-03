#!/usr/bin/env python3
"""对账 src 里的翻译调用与 translations/storyboard_zh.ts 的条目。

两类调用都要覆盖：
  * uiText("English")        —— 手工维护的 StoryBoard 上下文条目（无 location）
  * tr("English") / X::tr()   —— 各 Qt 类上下文条目（lupdate 常规产物）

ts 是手工维护的（见项目约定：不直接跑 lupdate），所以这里只做只读对账：
  HARD 缺失：源码里的串在 ts 里任何上下文都找不到
  SOFT 偏差：串存在，但不在调用点应有的上下文里

用法： python scripts/check-translations.py [--quiet]
返回码：0 无 HARD 缺失；1 有 HARD 缺失。
"""

from __future__ import annotations

import argparse
import html
import re
import sys
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "src"
TS = ROOT / "translations" / "storyboard_zh.ts"
CALL_RE = re.compile(r"(?:([A-Za-z_][A-Za-z0-9_]*)\s*::\s*)?(uiText|tr|translate)\s*\(")
LITERAL_RE = re.compile(r'"((?:[^"\\]|\\.)*)"')
# 只认行首的成员定义（`void CanvasScene::foo()`），避免把局部变量调用当成所属类。
CLASS_DEF_RE = re.compile(r"^[\w:<>,*&\s]*?\b([A-Z][A-Za-z0-9_]*)::[A-Za-z_~]", re.M)


def unescape(text: str) -> str:
    return (
        text.replace("\\n", "\n")
        .replace("\\t", "\t")
        .replace('\\"', '"')
        .replace("\\\\", "\\")
    )


def ts_source(text: str) -> str:
    """ts 里的串是 XML 文本：&amp; / &apos; / &quot; / &lt; 先还原成真实字符。"""
    return html.unescape(text)


def call_arguments(source: str, open_paren: int) -> str:
    """返回从 open_paren（指向 '('）起配平的括号内文本。"""
    depth = 0
    for index in range(open_paren, len(source)):
        char = source[index]
        if char == "(":
            depth += 1
        elif char == ")":
            depth -= 1
            if depth == 0:
                return source[open_paren + 1 : index]
        elif char == '"':
            # 跳过字符串字面量，避免其中的括号干扰配平。
            index += 1
            while index < len(source):
                if source[index] == "\\":
                    index += 2
                    continue
                if source[index] == '"':
                    break
                index += 1
    return source[open_paren + 1 :]


def dominant_context(path: Path, source: str) -> str | None:
    """按文件里的成员定义推断所属类（拆分的 CanvasSceneXxx.cpp 都实现 CanvasScene）。"""
    skip = {"QString", "QPointF", "QSizeF", "QColor", "QPainterPath", "QJsonObject", "QRectF"}
    counts: dict[str, int] = defaultdict(int)
    for match in CLASS_DEF_RE.finditer(source):
        name = match.group(1)
        if name not in skip:
            counts[name] += 1
    if not counts:
        return None
    best = max(counts.items(), key=lambda item: item[1])
    return best[0]


def parse_ts() -> tuple[set[tuple[str, str]], set[tuple[str, str]]]:
    """返回 (全部条目, 复数条目)。复数条目的 numerus 标在 <message> 上。"""
    raw = TS.read_text(encoding="utf-8")
    pairs: set[tuple[str, str]] = set()
    numerus_pairs: set[tuple[str, str]] = set()
    for context_block in re.findall(r"<context>(.*?)</context>", raw, re.S):
        name_match = re.search(r"<name>(.*?)</name>", context_block, re.S)
        context = name_match.group(1).strip() if name_match else ""
        for message_open, message in re.findall(r"(<message(?:\s[^>]*)?>)(.*?)</message>", context_block, re.S):
            source_match = re.search(r"<source>(.*?)</source>", message, re.S)
            if not source_match:
                continue
            source = ts_source(unescape(source_match.group(1)))
            pairs.add((context, source))
            if 'numerus="yes"' in message_open:
                numerus_pairs.add((context, source))
    return pairs, numerus_pairs


def split_arguments(arguments: str) -> list[str]:
    """按顶层逗号切实参；括号、字符串字面量里的逗号不切。"""
    parts: list[str] = []
    depth = 0
    start = 0
    index = 0
    while index < len(arguments):
        char = arguments[index]
        if char == '"':
            index += 1
            while index < len(arguments):
                if arguments[index] == "\\":
                    index += 2
                    continue
                if arguments[index] == '"':
                    break
                index += 1
        elif char in "([{":
            depth += 1
        elif char in ")]}":
            depth -= 1
        elif char == "," and depth == 0:
            parts.append(arguments[start:index])
            start = index + 1
        index += 1
    parts.append(arguments[start:])
    return parts


def strip_literals(text: str) -> str:
    """去掉字面量内容，只留下运算符与括号，用来判断有没有真的三元表达式。"""
    return LITERAL_RE.sub('""', text)


def code_calls() -> list[tuple[str, int, str, str]]:
    calls: list[tuple[str, int, str, str]] = []
    for path in sorted(SRC.rglob("*")):
        if path.suffix not in {".cpp", ".h"} or "selftest" in path.parts:
            continue
        text = path.read_text(encoding="utf-8", errors="replace")
        fallback = dominant_context(path, text)
        for match in CALL_RE.finditer(text):
            qualifier, kind = match.group(1), match.group(2)
            arguments = split_arguments(call_arguments(text, match.end() - 1))
            if not arguments:
                continue
            if kind == "translate":
                # translate("上下文", "源串")：前两个实参分别是上下文与源串。
                if len(arguments) < 2:
                    continue
                context_literals = LITERAL_RE.findall(arguments[0])
                source_literals = LITERAL_RE.findall(arguments[1])
                if not context_literals or not source_literals:
                    continue
                context = unescape(context_literals[0])
                candidates = [unescape("".join(source_literals))]
            else:
                # 只对账第一个实参：.arg() 里的串由各自的 tr() 调用负责，
                # 把它们拼进来会造出 ts 里不存在的“整句”。
                source_argument = arguments[0]
                literals = LITERAL_RE.findall(source_argument)
                if not literals:
                    continue
                if qualifier:
                    context = qualifier
                elif kind == "uiText":
                    context = "StoryBoard"
                else:
                    context = fallback or "?"
                # 三元里的两个串是两个条目："cond ? \"A\" : \"B\""；问号必须落在
                # 字面量之外才算三元，否则 "%3?" 这种串会被误拆成两条。
                ternary = "?" in strip_literals(source_argument)
                candidates = (
                    [unescape(literal) for literal in literals] if ternary else [unescape("".join(literals))]
                )
            line = text.count("\n", 0, match.start()) + 1
            for source in candidates:
                calls.append((str(path.relative_to(ROOT)), line, context, source))
    return calls


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--quiet", action="store_true", help="只打印汇总")
    parser.add_argument("--root", help="仓库根目录（默认取脚本所在仓库，便于跨工作树对账）")
    args = parser.parse_args()
    global ROOT, SRC, TS
    if args.root:
        ROOT = Path(args.root).resolve()
        SRC = ROOT / "src"
        TS = ROOT / "translations" / "storyboard_zh.ts"

    known, numerus_known = parse_ts()
    sources_by_context: dict[str, set[str]] = defaultdict(set)
    all_sources: set[str] = set()
    for context, source in known:
        sources_by_context[context].add(source)
        all_sources.add(source)

    calls = code_calls()
    hard: list[tuple[str, int, str, str]] = []
    soft: list[tuple[str, int, str, str]] = []
    plural: list[tuple[str, int, str, str]] = []
    for call in calls:
        context, source = call[2], call[3]
        # 带 %n 的串必须配 numerus 条目，否则 Qt 会按普通条目替换、复数永远出不来。
        if "%n" in source and (context, source) not in numerus_known:
            plural.append(call)
            continue
        if (context, source) in known:
            continue
        if source not in all_sources:
            hard.append(call)
        else:
            soft.append(call)

    unique_hard = sorted({(call[2], call[3]) for call in hard})
    print(f"ts 条目: {len(known)}  (上下文 {len(sources_by_context)}，复数 {len(numerus_known)})")
    print(f"源码调用: {len(calls)}  唯一串: {len({(c[2], c[3]) for c in calls})}")
    print(f"HARD 缺失(全表找不到): {len(unique_hard)}")
    if hard and not args.quiet:
        for path, line, context, source in hard:
            print(f"  {path}:{line}  [{context}] {source!r}")
    print(f"SOFT 偏差(上下文不同): {len({(c[2], c[3]) for c in soft})}")
    if soft and not args.quiet:
        for path, line, context, source in soft:
            print(f"  {path}:{line}  [{context}] {source!r}")
    print(f"PLURAL 未配 numerus: {len({(c[2], c[3]) for c in plural})}")
    if plural and not args.quiet:
        for path, line, context, source in plural:
            print(f"  {path}:{line}  [{context}] {source!r}")
    return 1 if unique_hard or plural else 0


if __name__ == "__main__":
    sys.exit(main())
