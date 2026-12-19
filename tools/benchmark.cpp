// ============================================================================
// benchmark.cpp —— PolyCalc 核心算法性能基准测试（独立控制台程序）
// 直接复用 src/main.cpp 中的核心实现（通过重命名入口后 #include）。
// 计时：std::chrono::steady_clock，每档规模重复 REPS 次，取中位数/最小值/最大值。
// 输出：控制台 + results/benchmark.csv
// 编译（MSVC）：
//   cl /nologo /EHsc /std:c++17 /utf-8 /O2 tools\benchmark.cpp /Fe:tools\benchmark.exe
// ============================================================================
#define WinMain polycalc_WinMain
#define main polycalc_main
#include "../src/main.cpp"
#undef WinMain
#undef main

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

using Clock = std::chrono::steady_clock;

struct Timing {
    double median_ms = 0;
    double min_ms = 0;
    double max_ms = 0;
};

template <typename Fn>
static Timing measure(Fn fn, int reps) {
    std::vector<double> ts;
    ts.reserve(static_cast<size_t>(reps));
    for (int r = 0; r < reps; ++r) {
        auto t0 = Clock::now();
        fn();
        auto t1 = Clock::now();
        double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
        ts.push_back(ms);
    }
    std::sort(ts.begin(), ts.end());
    Timing out;
    out.min_ms = ts.front();
    out.max_ms = ts.back();
    out.median_ms = ts[ts.size() / 2];
    return out;
}

// 稠密多项式：n 项，指数 0..n-1，系数非零
static Poly densePoly(int n) {
    Poly p;
    for (int i = 0; i < n; ++i) {
        double c = static_cast<double>((i % 7) + 1);
        if (i % 2) c = -c;
        p.insert(c, i);
    }
    return p;
}

static std::wstring denseExpr(int n) {
    std::wstring s;
    for (int i = 0; i < n; ++i) {
        if (i) s += L" + ";
        s += L"x^";
        s += std::to_wstring(i);
    }
    return s;
}

int main() {
    const int REPS = 5;
    FILE* out = std::fopen("results/benchmark.csv", "w");
    if (!out) { std::printf("cannot open results/benchmark.csv\n"); return 1; }
    std::fprintf(out, "op,n,median_ms,min_ms,max_ms,repeats\n");
    std::printf("op,n,median_ms,min_ms,max_ms\n");

    auto record = [&](const char* op, int n, const Timing& t) {
        std::fprintf(out, "%s,%d,%.6f,%.6f,%.6f,%d\n", op, n, t.median_ms, t.min_ms, t.max_ms, REPS);
        std::printf("%-10s n=%-5d median=%10.4f ms  min=%10.4f  max=%10.4f\n",
                    op, n, t.median_ms, t.min_ms, t.max_ms);
    };

    // ---------------- 解析 ----------------
    for (int n : {20, 50, 100, 200, 400}) {
        std::wstring expr = denseExpr(n);
        Timing t = measure([&] { volatile Poly p = parsePoly(expr); (void)p; }, REPS);
        record("parse", n, t);
    }

    // ---------------- 格式化输出 ----------------
    for (int n : {20, 50, 100, 200, 400, 800}) {
        Poly p = densePoly(n);
        Timing t = measure([&] { volatile size_t k = p.toString().size(); (void)k; }, REPS);
        record("toString", n, t);
    }

    // ---------------- 加法 ----------------
    for (int n : {50, 100, 200, 400, 800, 1600}) {
        Poly a = densePoly(n), b = densePoly(n + n / 2);
        Timing t = measure([&] { volatile Poly r = polyAdd(a, b); (void)r; }, REPS);
        record("add", n, t);
    }

    // ---------------- 乘法 ----------------
    for (int n : {4, 8, 12, 16, 20, 30, 40, 50, 65, 80}) {
        Poly a = densePoly(n), b = densePoly(n);
        Timing t = measure([&] { volatile Poly r = polyMul(a, b); (void)r; }, REPS);
        record("mul", n, t);
    }

    // ---------------- 除法 ----------------
    for (int m : {5, 10, 15, 20, 25, 30}) {
        Poly b = densePoly(m);
        Poly q0 = densePoly(m);
        Poly a = polyMul(b, q0);
        Timing t = measure([&] {
            Poly q, r;
            polyDiv(a, b, q, r);
        }, REPS);
        record("div", m, t);
    }

    std::fclose(out);
    return 0;
}
