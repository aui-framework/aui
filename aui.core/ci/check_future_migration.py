# SPDX-License-Identifier: MPL-2.0
"""Run with python aui.core/ci/check_future_migration.py build on a Clang or GCC compile database."""

import json
import shlex
import subprocess
import sys
from pathlib import Path

PRELUDE = """#include <AUI/Thread/AAsyncHolder.h>
using F = AFuture<int>;
F work(int value) { co_return value; }
"""
VALID = """
F consume(F f) { co_return co_await std::move(f); }
F nested() { co_return co_await work(42); }
F eager() { return nested().start(); }
void test(F f) {
    auto reader = std::move(f).share();
    auto other = reader;
    AAsyncHolder holder;
    holder << work(1);
    auto next = eager().then([](int v) { return v + 1; });
    auto both = AFuture<>::all(eager(), std::move(next));
}
"""
REJECT = [
    "void test(F f) { auto copy = f; }",
    "void test(F f, F g) { g = f; }",
    "void test(F f) { auto callback = [f] {}; }",
    "F test(F f) { co_return co_await f; }",
    "F test(int&& n) { co_return n; }",
    "F test(const int& n) { co_return n; }",
    "struct X { int n; F test() { co_return n; } };",
    "void test(int n) { auto f = [n]() -> F { co_return n; }(); }",
    "void test() { auto lazy = work(1); auto copy = lazy; }",
    "F test() { auto lazy = work(1); co_return co_await lazy; }",
    "void test() { auto lazy = work(1); auto running = lazy.start(); }",
    "void test() { work(1); }",
    "void test() { work(1).start(); }",
    "F eager() { return work(1).start(); } void test() { eager(); }",
    "void test(F f) { auto g = f.share(); }",
    "void test(F f) { auto g = f.then([](int v) { return v; }); }",
    "void test(F f) { auto g = f.withTimeout(std::chrono::milliseconds(1)); }",
    "void take(F); void test(F f) { take(f); }",
    "void test(F f) { auto g = std::move(f).share(); g.get() = 2; }",
    "int test(F f) { return std::move(f).share().get(); }",
    "F test(F::Shared g) { co_return co_await std::move(g); }",
    "void test(F f) { AAsyncHolder holder; holder << f; }",
    "void test(F f) { auto g = AFuture<>::all(f, f); }",
]


def main(build):
    commands = json.loads((build / "compile_commands.json").read_text())
    entry = next(c for c in commands if Path(c["file"]).name == "AFuture.cpp")
    args = entry.get("arguments") or shlex.split(entry["command"])
    output = args.index("-o")
    del args[output:output + 2]
    args.remove("-c")
    args.remove(entry["file"])
    args += ["-fsyntax-only", "-Werror=unused-value", "-Werror=unused-result", "-x", "c++", "-"]

    for case in [VALID, *REJECT]:
        result = subprocess.run(args, cwd=entry["directory"], input=PRELUDE + case, text=True, capture_output=True)
        if result.returncode != int(case != VALID) or "internal compiler error" in result.stderr:
            sys.exit(f"Unexpected compiler result for {case}\n{result.stderr}")
    print(f"Accepted the migrated client and rejected {len(REJECT)} invalid clients.")


if __name__ == "__main__":
    main(Path(sys.argv[1]))
