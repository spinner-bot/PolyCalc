// ============================================================================
// test_core.cpp —— PolyCalc 核心算法测试程序（独立控制台程序）
// 通过重命名入口后 #include 主程序源码，直接复用同一份核心实现。
// 编译（MSVC）：
//   cl /nologo /EHsc /std:c++17 /utf-8 /O2 tools\test_core.cpp /Fe:tools\test_core.exe
// 输出：控制台汇总 + results/test_summary.csv
// ============================================================================
#define WinMain polycalc_WinMain
#define main polycalc_main
#include "../src/main.cpp"
#undef WinMain
#undef main

#include <chrono>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

struct Stat {
    std::string suite;
    int total = 0;
    int passed = 0;
};

static std::vector<Stat> g_stats;

static void check(Stat& s, bool ok, const char* name) {
    ++s.total;
    if (ok) ++s.passed;
    else {
        std::printf("  [FAIL] %s\n", name);
    }
}

static std::string narrow(const std::wstring& w) {
    std::string s;
    for (wchar_t c : w) s.push_back(c < 128 ? static_cast<char>(c) : '?');
    return s;
}

static bool samePoly(const Poly& a, const Poly& b) {
    return a.toString() == b.toString();
}

static Poly randomPoly(std::mt19937& rng, int maxExp, int maxTerms) {
    std::uniform_int_distribution<int> de(0, maxExp);
    std::uniform_int_distribution<int> dc(-5, 5);
    std::uniform_int_distribution<int> dt(1, maxTerms);
    Poly p;
    int k = dt(rng);
    for (int i = 0; i < k; ++i) {
        int c = dc(rng);
        if (c == 0) c = 1;
        p.insert(c, de(rng));
    }
    return p;
}

int main() {
    // -------------------- 1. 解析与格式化用例 --------------------
    Stat parseSuite{"parse_format"};
    struct ParseCase { const wchar_t* in; const wchar_t* out; };
    const ParseCase pcases[] = {
        {L"3x^2 - 2x + 1 + x^2", L"4x^2 - 2x + 1"},
        {L"x^2 + x - 1 - x^2 + x + 1", L"2x"},
        {L"3x^2 - 2x + x^2 + 2x - 4x^2 + 5", L"5"},
        {L"0", L"0"},
        {L"", L"0"},
        {L"  ", L"0"},
        {L"x", L"x"},
        {L"-x", L"-x"},
        {L"x^1", L"x"},
        {L"1x^2", L"x^2"},
        {L"2*x^3", L"2x^3"},
        {L"x^2+x^2+x^2+x^2+x^2+x^2+x^2+x^2+x^2+x^2", L"10x^2"},
        {L"3x^100000 - 1", L"3x^100000 - 1"},
        {L"2x^2 + 1 - 2x^2", L"1"},
        {L"５x^２ － ３", L"5x^2 - 3"},
        {L"x^2 - x^2", L"0"},
        {L"1.5x + 0.5x", L"2x"},
    };
    for (const auto& c : pcases) {
        bool ok = false;
        try { ok = parsePoly(c.in).toString() == c.out; } catch (...) { ok = false; }
        check(parseSuite, ok, narrow(c.in).c_str());
    }
    g_stats.push_back(parseSuite);

    // -------------------- 2. 错误输入检查 --------------------
    Stat errSuite{"error_handling"};
    const wchar_t* badInputs[] = {
        L"x^", L"x^-2", L"x^2.5", L"3*+2", L"*x", L"3x^2 + + y",
        L"3x^2 + #", L"x^1000001", L"1..2x"
    };
    for (const wchar_t* in : badInputs) {
        bool threw = false;
        try { parsePoly(in); } catch (const PolyError&) { threw = true; }
        check(errSuite, threw, narrow(in).c_str());
    }
    {
        bool threw = false;
        Poly a, b, q, r;
        a.insert(1.0, 1);
        try { polyDiv(a, b, q, r); } catch (const PolyError&) { threw = true; }
        check(errSuite, threw, "divide_by_zero");
    }
    g_stats.push_back(errSuite);

    // -------------------- 3. 算法功能用例 --------------------
    Stat algSuite{"algorithms"};
    {
        Poly p = parsePoly(L"x^2 + x - 1"), q = parsePoly(L"-x^2 + x + 1");
        check(algSuite, polyAdd(p, q).toString() == L"2x", "add_cancel");
        Poly s = polySub(parsePoly(L"x^2 + x"), parsePoly(L"x^2 - x"));
        check(algSuite, s.toString() == L"2x", "sub_cancel");
        Poly m = polyMul(parsePoly(L"x + 1"), parsePoly(L"x - 1"));
        check(algSuite, m.toString() == L"x^2 - 1", "mul_cancel");
        Poly q1, r1;
        polyDiv(parsePoly(L"x^3 - 1"), parsePoly(L"x - 1"), q1, r1);
        check(algSuite, q1.toString() == L"x^2 + x + 1" && r1.isZero(), "div_exact");
        polyDiv(parsePoly(L"x^2 + 1"), parsePoly(L"x + 1"), q1, r1);
        check(algSuite, q1.toString() == L"x - 1" && r1.toString() == L"2", "div_remainder");
        polyDiv(parsePoly(L"x + 1"), parsePoly(L"x^2 + 1"), q1, r1);
        check(algSuite, q1.isZero() && r1.toString() == L"x + 1", "div_deg_less");
    }
    g_stats.push_back(algSuite);

    // -------------------- 4. 性质随机测试 --------------------
    Stat propSuite{"property_tests"};
    std::mt19937 rng(20261219u);
    for (int i = 0; i < 500; ++i) {
        Poly a = randomPoly(rng, 12, 8);
        Poly b = randomPoly(rng, 12, 8);
        // (a + b) - b == a
        check(propSuite, samePoly(polySub(polyAdd(a, b), b), a), "add_sub_inverse");
        // (a - b) + b == a
        check(propSuite, samePoly(polyAdd(polySub(a, b), b), a), "sub_add_inverse");
        // a + b == b + a
        check(propSuite, samePoly(polyAdd(a, b), polyAdd(b, a)), "add_commutative");
        // a * b == b * a
        check(propSuite, samePoly(polyMul(a, b), polyMul(b, a)), "mul_commutative");
        // parse(toString(a)) == a
        check(propSuite, samePoly(parsePoly(a.toString()), a), "format_parse_roundtrip");
        // 除法带余恒等式
        if (!b.isZero()) {
            Poly q, r;
            polyDiv(a, b, q, r);
            Poly back = polyAdd(polyMul(b, q), r);
            bool inv = samePoly(back, a);
            bool degOk = r.isZero() || r.degree() < b.degree();
            check(propSuite, inv && degOk, "division_identity");
        }
    }
    g_stats.push_back(propSuite);

    // -------------------- 汇总输出 --------------------
    int total = 0, passed = 0;
    for (const auto& s : g_stats) { total += s.total; passed += s.passed; }
    std::printf("suite,total,passed,rate\n");
    for (const auto& s : g_stats) {
        double rate = s.total ? 100.0 * s.passed / s.total : 0.0;
        std::printf("%s,%d,%d,%.2f\n", s.suite.c_str(), s.total, s.passed, rate);
    }
    std::printf("TOTAL,%d,%d,%.2f\n", total, passed, total ? 100.0 * passed / total : 0.0);

    if (FILE* f = std::fopen("results/test_summary.csv", "w")) {
        std::fprintf(f, "suite,total,passed,rate\n");
        for (const auto& s : g_stats) {
            double rate = s.total ? 100.0 * s.passed / s.total : 0.0;
            std::fprintf(f, "%s,%d,%d,%.2f\n", s.suite.c_str(), s.total, s.passed, rate);
        }
        double rate = total ? 100.0 * passed / total : 0.0;
        std::fprintf(f, "TOTAL,%d,%d,%.2f\n", total, passed, rate);
        std::fclose(f);
    }
    return passed == total ? 0 : 1;
}
