#define WIN32_LEAN_AND_MEAN
#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
#include <string>
#include <vector>
#include <cmath>
#include <cwchar>
#include <cwctype>
#include <algorithm>

#ifdef _MSC_VER
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#endif

static const double kEps = 1e-9;

struct PolyError {
    std::wstring msg;
};

struct Term {
    double coef;
    int    exp;
    Term*  next;

    Term(double c, int e, Term* n) : coef(c), exp(e), next(n) {}
};

class Poly {
public:
    Poly() : head_(nullptr), tail_(nullptr) {}

    ~Poly() { clear(); }

    Poly(const Poly& other) : head_(nullptr), tail_(nullptr) {
        copyFrom(other);
    }

    Poly(Poly&& other) noexcept : head_(other.head_), tail_(other.tail_) {
        other.head_ = other.tail_ = nullptr;
    }

    Poly& operator=(const Poly& other) {
        if (this != &other) {
            clear();
            copyFrom(other);
        }
        return *this;
    }

    Poly& operator=(Poly&& other) noexcept {
        if (this != &other) {
            clear();
            head_ = other.head_;
            tail_ = other.tail_;
            other.head_ = other.tail_ = nullptr;
        }
        return *this;
    }

    bool   isZero()  const { return head_ == nullptr; }

    int    degree()  const { return tail_ ? tail_->exp : -1; }

    double leadCoef() const { return tail_ ? tail_->coef : 0.0; }

    int    leadExp() const { return tail_ ? tail_->exp : -1; }

    const Term* begin() const { return head_; }

    int count() const {
        int n = 0;
        for (const Term* p = head_; p; p = p->next) ++n;
        return n;
    }

    void clear() {
        Term* p = head_;
        while (p) {
            Term* next = p->next;
            delete p;
            p = next;
        }
        head_ = tail_ = nullptr;
    }

    void insert(double coef, int exp) {
        if (std::fabs(coef) < kEps) return;

        Term* prev = nullptr;
        Term* cur  = head_;
        while (cur && cur->exp < exp) {
            prev = cur;
            cur  = cur->next;
        }

        if (cur && cur->exp == exp) {
            cur->coef += coef;
            if (std::fabs(cur->coef) < kEps) {
                removeNode(prev, cur);
            }
        } else {
            Term* node = new Term(coef, exp, cur);
            if (prev) prev->next = node; else head_ = node;
            if (!cur) tail_ = node;
        }
    }

    void append(double coef, int exp) {
        if (std::fabs(coef) < kEps) return;
        Term* node = new Term(coef, exp, nullptr);
        if (tail_) tail_->next = node; else head_ = node;
        tail_ = node;
    }

    void negate() {
        for (Term* p = head_; p; p = p->next) p->coef = -p->coef;
    }

    std::wstring toString(bool descending = true) const;

private:
    void copyFrom(const Poly& other) {
        for (const Term* p = other.head_; p; p = p->next) {
            append(p->coef, p->exp);
        }
    }

    void removeNode(Term* prev, Term* cur) {
        if (prev) prev->next = cur->next; else head_ = cur->next;
        if (tail_ == cur) tail_ = prev;
        delete cur;
    }

    Term* head_;
    Term* tail_;
};

static std::wstring numToStr(double v) {
    wchar_t buf[64];
    std::swprintf(buf, 64, L"%.10g", std::fabs(v));
    return buf;
}

static std::wstring termToStr(double absCoef, int exp) {
    std::wstring mag = numToStr(absCoef);
    if (exp == 0) return mag;
    std::wstring s;
    if (mag != L"1") s += mag;
    s += L'x';
    if (exp != 1) {
        s += L'^';
        s += std::to_wstring(exp);
    }
    return s;
}

std::wstring Poly::toString(bool descending) const {
    if (!head_) return L"0";

    std::vector<const Term*> terms;
    for (const Term* p = head_; p; p = p->next) terms.push_back(p);

    std::wstring out;
    const int n = static_cast<int>(terms.size());
    for (int i = 0; i < n; ++i) {
        const Term* t = terms[descending ? (n - 1 - i) : i];
        const bool neg = t->coef < 0;

        if (out.empty()) {
            if (neg) out += L'-';
        } else {
            out += neg ? L" - " : L" + ";
        }
        out += termToStr(std::fabs(t->coef), t->exp);
    }
    return out;
}

static Poly polyAdd(const Poly& a, const Poly& b) {
    Poly r;
    const Term* p = a.begin();
    const Term* q = b.begin();

    while (p && q) {
        if (p->exp < q->exp) {
            r.append(p->coef, p->exp);
            p = p->next;
        } else if (p->exp > q->exp) {
            r.append(q->coef, q->exp);
            q = q->next;
        } else {
            double sum = p->coef + q->coef;
            if (std::fabs(sum) >= kEps) r.append(sum, p->exp);
            p = p->next;
            q = q->next;
        }
    }
    for (; p; p = p->next) r.append(p->coef, p->exp);
    for (; q; q = q->next) r.append(q->coef, q->exp);
    return r;
}

static Poly polySub(const Poly& a, const Poly& b) {
    Poly negB = b;
    negB.negate();
    return polyAdd(a, negB);
}

static Poly polyMul(const Poly& a, const Poly& b) {
    Poly r;
    for (const Term* p = a.begin(); p; p = p->next) {
        for (const Term* q = b.begin(); q; q = q->next) {
            r.insert(p->coef * q->coef, p->exp + q->exp);
        }
    }
    return r;
}

static void polyDiv(const Poly& a, const Poly& b, Poly& quotient, Poly& remainder) {
    if (b.isZero()) throw PolyError{L"除式 Q 为零多项式，不能进行除法运算。"};

    quotient = Poly();
    remainder = a;

    int guard = 0;
    while (!remainder.isZero() && remainder.degree() >= b.degree()) {
        if (++guard > 200000) throw PolyError{L"除法迭代次数过多（次数差距过大）。"};

        const double c = remainder.leadCoef() / b.leadCoef();
        const int    e = remainder.leadExp() - b.leadExp();
        if (std::fabs(c) < kEps) break;

        quotient.insert(c, e);

        Poly monomial;
        monomial.insert(c, e);
        Poly product = polyMul(b, monomial);
        remainder = polySub(remainder, product);
    }
}

static std::wstring normalizeInput(const std::wstring& src) {
    std::wstring r;
    r.reserve(src.size());
    for (wchar_t ch : src) {
        switch (ch) {
        case L'　': r += L' '; break;
        case L'＋': r += L'+'; break;
        case L'－':
        case L'−':  r += L'-'; break;
        case L'＊':
        case L'×':  r += L'*'; break;
        case L'＾': r += L'^'; break;
        case L'／': r += L'/'; break;
        default:
            if (ch >= L'０' && ch <= L'９')
                r += static_cast<wchar_t>(L'0' + (ch - L'０'));
            else if (ch >= L'Ａ' && ch <= L'Ｚ')
                r += static_cast<wchar_t>(L'A' + (ch - L'Ａ'));
            else if (ch >= L'ａ' && ch <= L'ｚ')
                r += static_cast<wchar_t>(L'a' + (ch - L'ａ'));
            else
                r += ch;
        }
    }
    return r;
}

static Poly parsePoly(const std::wstring& raw) {
    const std::wstring s = normalizeInput(raw);
    Poly p;

    size_t i = 0;
    const size_t n = s.size();
    auto skipSpace = [&]() { while (i < n && iswspace(s[i])) ++i; };

    skipSpace();
    if (i == n) return p;

    while (true) {
        skipSpace();

        int sign = 1;
        if (i < n && (s[i] == L'+' || s[i] == L'-')) {
            if (s[i] == L'-') sign = -1;
            ++i;
            skipSpace();
        }

        double coef = 1.0;
        bool hasCoef = false;
        const size_t start = i;
        while (i < n && (iswdigit(s[i]) || s[i] == L'.')) ++i;

        if (i > start) {
            const std::wstring num = s.substr(start, i - start);
            wchar_t* endp = nullptr;
            coef = std::wcstod(num.c_str(), &endp);
            if (endp == num.c_str() || *endp != L'\0')
                throw PolyError{L"无法识别的数字：" + num};
            hasCoef = true;
        }

        skipSpace();

        bool sawStar = false;
        if (i < n && s[i] == L'*') {
            sawStar = true;
            ++i;
            skipSpace();
            if (!hasCoef)
                throw PolyError{L"乘号 * 前面缺少系数。"};
        }

        if (i < n && (s[i] == L'x' || s[i] == L'X')) {
            ++i;
            skipSpace();

            int exp = 1;
            if (i < n && s[i] == L'^') {
                ++i;
                skipSpace();

                const size_t eStart = i;
                while (i < n && iswdigit(s[i])) ++i;
                if (i == eStart)
                    throw PolyError{L"x 的指数必须是非负整数。"};
                if (i - eStart > 9)
                    throw PolyError{L"指数过大。"};

                exp = 0;
                for (size_t k = eStart; k < i; ++k)
                    exp = exp * 10 + static_cast<int>(s[k] - L'0');
                if (exp > 1000000)
                    throw PolyError{L"指数不能超过 1000000。"};
            }
            p.insert(sign * coef, exp);
        } else {
            if (sawStar)
                throw PolyError{L"乘号 * 后面应跟 x。"};
            if (!hasCoef)
                throw PolyError{L"表达式有误：缺少系数或 x。"};
            p.insert(sign * coef, 0);
        }

        skipSpace();
        if (i == n) break;

        if (s[i] == L'+' || s[i] == L'-')
            continue;

        throw PolyError{std::wstring(L"表达式中含有无法识别的字符：'") + s[i] + L"'。"};
    }

    return p;
}

namespace {

enum {
    IDC_P = 1001,
    IDC_Q,
    IDC_SHOW,
    IDC_ADD,
    IDC_SUB,
    IDC_MUL,
    IDC_DIV,
    IDC_CLEAR,
    IDC_OUT,
    IDC_STATUS,
    IDC_HINT,
    IDC_AUTHOR
};

HWND     g_hP      = nullptr;
HWND     g_hQ      = nullptr;
HWND     g_hOut    = nullptr;
HWND     g_hStatus = nullptr;
HFONT    g_hFont   = nullptr;
HBRUSH   g_hBgBrush = nullptr;
COLORREF g_statusColor = RGB(40, 44, 52);
int      g_dpi     = 96;

static int S(int v) { return MulDiv(v, g_dpi, 96); }

#ifndef EM_SETMARGINS
#define EM_SETMARGINS 0x00D3
#endif
#ifndef EC_LEFTMARGIN
#define EC_LEFTMARGIN  0x0001
#define EC_RIGHTMARGIN 0x0002
#endif

HWND makeChild(HWND parent, LPCWSTR cls, LPCWSTR text, DWORD style, DWORD exStyle,
               int x, int y, int w, int height, int id) {
    HWND h = CreateWindowExW(exStyle, cls, text, WS_CHILD | WS_VISIBLE | style,
                             x, y, w, height, parent,
                             reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                             GetModuleHandleW(nullptr), nullptr);
    if (g_hFont) SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(g_hFont), TRUE);
    return h;
}

std::wstring withCrlf(const std::wstring& s) {
    std::wstring r;
    r.reserve(s.size() + s.size() / 8);
    for (wchar_t ch : s) {
        if (ch == L'\n')      r += L"\r\n";
        else if (ch != L'\r') r += ch;
    }
    return r;
}

std::wstring getTextW(HWND h) {
    const int len = GetWindowTextLengthW(h);
    std::vector<wchar_t> buf(static_cast<size_t>(len) + 1, L'\0');
    if (len > 0) GetWindowTextW(h, buf.data(), len + 1);
    return std::wstring(buf.data());
}

void setStatus(const std::wstring& text, bool isError) {
    g_statusColor = isError ? RGB(200, 33, 33) : RGB(30, 120, 70);
    SetWindowTextW(g_hStatus, text.c_str());
    InvalidateRect(g_hStatus, nullptr, TRUE);
}

std::wstring describe(const Poly& p) {
    if (p.isZero()) return L"项数 0，次数 -1（零多项式）";
    return L"项数 " + std::to_wstring(p.count()) +
           L"，次数 " + std::to_wstring(p.degree());
}

void doOperation(int id) {
    if (id == IDC_CLEAR) {
        SetWindowTextW(g_hP, L"");
        SetWindowTextW(g_hQ, L"");
        SetWindowTextW(g_hOut, L"");
        setStatus(L"已清空，请重新输入多项式。", false);
        SetFocus(g_hP);
        return;
    }

    try {
        const Poly p = parsePoly(getTextW(g_hP));
        const Poly q = parsePoly(getTextW(g_hQ));
        std::wstring out;

        if (id == IDC_SHOW) {
            out  = L"【P】= " + p.toString() + L"\n";
            out += L"        " + describe(p) + L"\n\n";
            out += L"【Q】= " + q.toString() + L"\n";
            out += L"        " + describe(q) + L"\n\n";
            out += L"说明：输入顺序任意，程序读入后自动合并同类项，"
                   L"并按指数升序存储在链表中，输出时按降序显示。";
        } else if (id == IDC_ADD || id == IDC_SUB || id == IDC_MUL) {
            Poly r;
            const wchar_t* opName = L"";
            if (id == IDC_ADD) {
                r = polyAdd(p, q);
                opName = L" + ";
            } else if (id == IDC_SUB) {
                r = polySub(p, q);
                opName = L" - ";
            } else {
                r = polyMul(p, q);
                opName = L" × ";
            }

            out  = L"P = " + p.toString() + L"\n";
            out += L"Q = " + q.toString() + L"\n\n";
            out += std::wstring(L"P") + opName + L"Q = " + r.toString() + L"\n\n";
            if (id == IDC_MUL)
                out += L"说明：逐项相乘后自动合并同类项，结果按指数降序输出。";
            else
                out += L"（" + describe(r) + L"）";
        } else if (id == IDC_DIV) {
            Poly quo, rem;
            polyDiv(p, q, quo, rem);

            out  = L"P = " + p.toString() + L"\n";
            out += L"Q = " + q.toString() + L"\n\n";
            out += L"商式 = " + quo.toString() + L"\n";
            out += L"余式 = " + rem.toString();
            if (rem.isZero()) out += L"    （整除）";
            out += L"\n\n";
            out += L"验证：Q × 商式 + 余式 = " +
                   polyAdd(polyMul(q, quo), rem).toString();
        }

        SetWindowTextW(g_hOut, withCrlf(out).c_str());
        setStatus(L"计算完成。", false);
    } catch (const PolyError& e) {
        setStatus(e.msg, true);
        MessageBeep(MB_ICONWARNING);
    } catch (...) {
        setStatus(L"发生未知错误。", true);
        MessageBeep(MB_ICONWARNING);
    }
}

void onCreate(HWND hwnd) {
    g_hFont = CreateFontW(-MulDiv(11, g_dpi, 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                          DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                          CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"微软雅黑");

    makeChild(hwnd, L"STATIC", L"多项式 P：", SS_LEFT, 0,
              S(18), S(22), S(82), S(24), 0);
    g_hP = makeChild(hwnd, L"EDIT", L"", ES_AUTOHSCROLL | ES_LEFT, WS_EX_CLIENTEDGE,
                     S(104), S(16), S(758), S(30), IDC_P);

    makeChild(hwnd, L"STATIC", L"多项式 Q：", SS_LEFT, 0,
              S(18), S(66), S(82), S(24), 0);
    g_hQ = makeChild(hwnd, L"EDIT", L"", ES_AUTOHSCROLL | ES_LEFT, WS_EX_CLIENTEDGE,
                     S(104), S(60), S(758), S(30), IDC_Q);

    makeChild(hwnd, L"BUTTON", L"显示 P、Q", BS_PUSHBUTTON, 0,
              S(18),  S(108), S(118), S(36), IDC_SHOW);
    makeChild(hwnd, L"BUTTON", L"P + Q", BS_PUSHBUTTON, 0,
              S(148), S(108), S(88), S(36), IDC_ADD);
    makeChild(hwnd, L"BUTTON", L"P - Q", BS_PUSHBUTTON, 0,
              S(244), S(108), S(88), S(36), IDC_SUB);
    makeChild(hwnd, L"BUTTON", L"P × Q", BS_PUSHBUTTON, 0,
              S(340), S(108), S(88), S(36), IDC_MUL);
    makeChild(hwnd, L"BUTTON", L"P ÷ Q", BS_PUSHBUTTON, 0,
              S(436), S(108), S(88), S(36), IDC_DIV);
    makeChild(hwnd, L"BUTTON", L"清空", BS_PUSHBUTTON, 0,
              S(532), S(108), S(80), S(36), IDC_CLEAR);
    makeChild(hwnd, L"STATIC", L"系数可含小数，指数 ≥ 0", SS_LEFT, 0,
              S(628), S(116), S(234), S(22), IDC_HINT);

    makeChild(hwnd, L"STATIC", L"运算结果：", SS_LEFT, 0,
              S(18), S(158), S(120), S(24), 0);
    g_hOut = makeChild(hwnd, L"EDIT", L"",
                       ES_MULTILINE | ES_AUTOVSCROLL | WS_VSCROLL | ES_READONLY | ES_LEFT,
                       WS_EX_CLIENTEDGE,
                       S(18), S(186), S(844), S(408), IDC_OUT);
    SendMessageW(g_hOut, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN,
                 MAKELPARAM(S(8), S(8)));
    SendMessageW(g_hOut, EM_SETLIMITTEXT, 200000, 0);

    g_hStatus = makeChild(hwnd, L"STATIC", L"", SS_LEFT, 0,
                          S(18), S(604), S(700), S(24), IDC_STATUS);
    makeChild(hwnd, L"STATIC", L"github@spinner-bot", SS_RIGHT, 0,
              S(718), S(604), S(144), S(24), IDC_AUTHOR);

    SetWindowTextW(g_hP, L"3x^2 - 2x + 1 + x^2");
    SetWindowTextW(g_hQ, L"x - 1");

    doOperation(IDC_SHOW);
    setStatus(L"就绪：输入表达式后点击按钮进行运算。", false);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
        onCreate(hwnd);
        return 0;

    case WM_COMMAND: {
        const int id = LOWORD(wParam);
        if (HIWORD(wParam) == BN_CLICKED && id >= IDC_SHOW && id <= IDC_CLEAR)
            doOperation(id);
        return 0;
    }

    case WM_CTLCOLORSTATIC: {
        HDC hdc  = reinterpret_cast<HDC>(wParam);
        HWND hctl = reinterpret_cast<HWND>(lParam);

        wchar_t cls[16] = {};
        GetClassNameW(hctl, cls, 16);
        if (wcscmp(cls, L"Edit") == 0) {
            SetBkMode(hdc, OPAQUE);
            SetBkColor(hdc, RGB(255, 255, 255));
            return reinterpret_cast<LRESULT>(GetStockObject(WHITE_BRUSH));
        }

        SetBkMode(hdc, TRANSPARENT);

        const int id = GetDlgCtrlID(hctl);
        if (id == IDC_STATUS)
            SetTextColor(hdc, g_statusColor);
        else if (id == IDC_HINT)
            SetTextColor(hdc, RGB(120, 124, 130));
        else if (id == IDC_AUTHOR)
            SetTextColor(hdc, RGB(130, 134, 140));

        return reinterpret_cast<LRESULT>(g_hBgBrush);
    }

    case WM_DESTROY:
        if (g_hFont)     { DeleteObject(g_hFont);     g_hFont = nullptr; }
        if (g_hBgBrush)  { DeleteObject(g_hBgBrush);  g_hBgBrush = nullptr; }
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

int RunApp(HINSTANCE hInstance, int nCmdShow) {
    SetProcessDPIAware();

    HDC screenDC = GetDC(nullptr);
    g_dpi = GetDeviceCaps(screenDC, LOGPIXELSY);
    ReleaseDC(nullptr, screenDC);
    if (g_dpi <= 0) g_dpi = 96;

    if (GetConsoleWindow() != nullptr) FreeConsole();

    g_hBgBrush = CreateSolidBrush(RGB(246, 247, 250));

    WNDCLASSW wc = {};
    wc.style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = hInstance;
    wc.hCursor       = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    wc.hbrBackground = g_hBgBrush;
    wc.lpszClassName = L"PolyCalcWindow";
    if (!RegisterClassW(&wc)) return 0;

    const DWORD style = (WS_OVERLAPPEDWINDOW & ~WS_THICKFRAME & ~WS_MAXIMIZEBOX) |
                        WS_CLIPCHILDREN | WS_CLIPSIBLINGS;

    RECT rc = {0, 0, S(880), S(640)};
    AdjustWindowRectEx(&rc, style, FALSE, 0);
    const int winW = rc.right - rc.left;
    const int winH = rc.bottom - rc.top;

    RECT wa;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    const int winX = wa.left + ((wa.right - wa.left) - winW) / 2;
    const int winY = wa.top  + ((wa.bottom - wa.top) - winH) / 2;

    HWND hwnd = CreateWindowExW(0, L"PolyCalcWindow",
                                L"PolyCalc demo",
                                style | WS_VISIBLE, winX, winY, winW, winH,
                                nullptr, nullptr, hInstance, nullptr);
    if (!hwnd) return 0;

    ShowWindow(hwnd, nCmdShow);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return static_cast<int>(msg.wParam);
}

}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR, int nCmdShow) {
    return RunApp(hInstance, nCmdShow);
}

int main() {
    return RunApp(GetModuleHandleW(nullptr), SW_SHOW);
}
