// ============================================================================
// [L1] 文件：import_demo.cpp
// 模块：PolyCalc demo（外部演示控制器，完全独立于主程序）
// ----------------------------------------------------------------------------
// 职责：
//   读取“演示数据.txt”中的一组组 (P, Q, 运算)，把 P、Q 通过 Windows 窗口消息
//   注入到正在运行的 PolyCalc 主窗口，再触发对应运算按钮，最后读取结果框内容。
//   本工具只调用主程序已有的控件与消息，不修改、不重新编译 main.cpp。
//
// 界面（小型自动化控制器）：
//   · 选择/重新载入数据文件；
//   · “下一组”手动执行；
//   · “自动模式”开关，间隔秒数可调（如每 2 秒计算一组）；
//   · 进度、日志、结果自动保存到“批量结果.txt”。
//
// 数据文件格式（两种都支持）：
//   ① 分块写法（推荐，可读性好）：
//        [用例 1] 基础合并同类项
//        P: 3x^2 - 2x + 1 + x^2
//        Q: x - 1
//        OP: +
//   ② 紧凑写法：每行 “P表达式 | Q表达式 | 运算”，可选 “名称 | P | Q | 运算”。
//   运算可取 + - * / 或 加 减 乘 除 / add sub mul div / × ÷ / show（显示）。
//
// 编译：
//   MinGW：g++ -std=c++17 import_demo.cpp -o "PolyCalc demo.exe" -mwindows -luser32 -lcomdlg32
//   MSVC ：cl /nologo /EHsc /std:c++17 /utf-8 import_demo.cpp /link /SUBSYSTEM:WINDOWS "/OUT:PolyCalc demo.exe"
// ============================================================================

#define WIN32_LEAN_AND_MEAN
#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
#include <commdlg.h>
#include <string>
#include <vector>
#include <cwctype>
#include <cwchar>
#include <cstdlib>

#ifdef _MSC_VER
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "comdlg32.lib")
#endif

// [L4] 兼容性宏：老版本 SDK 可能没有这两个常量，手动补齐以免编译失败。
#ifndef EM_SETMARGINS
#define EM_SETMARGINS 0x00D3
#endif
#ifndef EC_LEFTMARGIN
#define EC_LEFTMARGIN  0x0001
#define EC_RIGHTMARGIN 0x0002
#endif

// ----------------------------------------------------------------------------
// [L2] 数据结构：一条演示记录
//   name     用例名称（来自 [用例 N] 标题，可空）
//   p / q    两个多项式的原始表达式
//   opText   运算类型的原始文本（如 "+"）
//   buttonId 映射到主程序按钮 ID（APP_ADD 等）；0 表示无法识别
// ----------------------------------------------------------------------------
struct DemoCase {
    std::wstring name;
    std::wstring p;
    std::wstring q;
    std::wstring opText;
    int          buttonId = 0;
};

// [L2] 主程序（main.cpp）中的控件 ID，必须与 main.cpp 的 enum 完全一致。
//      控制器靠这些 ID 找到输入框、结果框与状态栏。
enum {
    APP_P = 1001, APP_Q, APP_SHOW, APP_ADD, APP_SUB, APP_MUL, APP_DIV,
    APP_CLEAR, APP_OUT, APP_STATUS
};

// [L2] 控制器自己的控件 ID（2001 起，避免与主程序混用）。
enum {
    IDC_FILE_PATH = 2001,
    IDC_BROWSE, IDC_RELOAD, IDC_AUTO, IDC_INTERVAL,
    IDC_NEXT, IDC_RESET, IDC_LAUNCH,
    IDC_PROGRESS, IDC_LOG, IDC_STATUS, IDC_AUTHOR
};

// [L2] 控制器全局状态。
//   g_cases      已解析的用例表
//   g_index      下一条待执行用例下标（= size 表示全部完成）
//   g_dataPath   当前数据文件路径
//   g_resultPath 结果文件路径（与 exe 同目录）
//   g_auto       自动模式是否开启
//   g_timer      自动模式定时器（0 表示未启动）
static std::vector<DemoCase> g_cases;
static size_t     g_index      = 0;
static std::wstring g_dataPath;
static std::wstring g_resultPath;
static bool       g_auto       = false;
static UINT_PTR   g_timer      = 0;
static int        g_dpi        = 96;
static bool       g_appFront   = false;   // 是否已把主程序窗口提到前台（只做一次）

static HWND g_hwnd      = nullptr;
static HWND g_hPath     = nullptr;
static HWND g_hProgress = nullptr;
static HWND g_hLog      = nullptr;
static HWND g_hStatus   = nullptr;
static HWND g_hAuto     = nullptr;
static HWND g_hInterval = nullptr;
static HWND g_hNext     = nullptr;
static HFONT  g_hFont   = nullptr;
static HBRUSH g_hBg     = nullptr;
static COLORREF g_statusColor = RGB(40, 44, 52);

// [L3] S：按 DPI 缩放 96 DPI 设计值；O(1)。
static int S(int v) { return MulDiv(v, g_dpi, 96); }

// [L3] trim：去掉首尾空白（含全角空格）；O(n)。
static std::wstring trim(const std::wstring& s) {
    size_t a = 0, b = s.size();
    while (a < b && iswspace(s[a])) ++a;
    while (b > a && iswspace(s[b - 1])) --b;
    return s.substr(a, b - a);
}

// [L3] lowerAscii：只把 ASCII 字母转小写，用于关键字比较；O(n)。
static std::wstring lowerAscii(const std::wstring& s) {
    std::wstring r = s;
    for (auto& c : r) {
        if (c >= L'A' && c <= L'Z') c = static_cast<wchar_t>(c - L'A' + L'a');
    }
    return r;
}

// [L3] toUtf8：宽字符串转 UTF-8 字节串；O(n)。
static std::string toUtf8(const std::wstring& w) {
    if (w.empty()) return std::string();
    int len = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()),
                                  nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<size_t>(len), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()),
                        &s[0], len, nullptr, nullptr);
    return s;
}

// [L3] exeDir：取本程序所在目录；O(n)。
static std::wstring exeDir() {
    wchar_t buf[MAX_PATH];
    DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    std::wstring path(buf, n);
    size_t pos = path.find_last_of(L"\\/");
    return (pos == std::wstring::npos) ? L"." : path.substr(0, pos);
}

// [L3] readWholeFile：按字节读取整个文件；成功返回 true。
// [L4] 用 CreateFileW/ReadFile 而不是 ifstream，便于配合宽字符路径。
static bool readWholeFile(const std::wstring& path, std::string& bytes) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size = {};
    if (!GetFileSizeEx(h, &size)) { CloseHandle(h); return false; }
    bytes.resize(static_cast<size_t>(size.QuadPart));
    DWORD read = 0;
    BOOL ok = ReadFile(h, bytes.empty() ? nullptr : &bytes[0],
                       static_cast<DWORD>(bytes.size()), &read, nullptr);
    CloseHandle(h);
    if (!ok) return false;
    bytes.resize(read);
    return true;
}

// [L3] decodeText：把文件字节解码为宽字符串；自动识别 UTF-16 / UTF-8 / ANSI。
// [L4] BOM 判断在前；UTF-8 先用 MB_ERR_INVALID_CHARS 验证，失败则按本地 ANSI(GBK) 解。
static std::wstring decodeText(const std::string& bytes) {
    const unsigned char* p = reinterpret_cast<const unsigned char*>(bytes.data());
    const size_t n = bytes.size();
    if (n >= 2 && p[0] == 0xFF && p[1] == 0xFE) {           // UTF-16 LE BOM
        return std::wstring(reinterpret_cast<const wchar_t*>(bytes.data() + 2),
                            (n - 2) / sizeof(wchar_t));
    }
    size_t off = 0;
    if (n >= 3 && p[0] == 0xEF && p[1] == 0xBB && p[2] == 0xBF) off = 3;  // UTF-8 BOM

    int len = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                                  bytes.data() + off, static_cast<int>(n - off), nullptr, 0);
    UINT cp = CP_UTF8;
    if (len <= 0) {                                          // 不是合法 UTF-8 → 本地编码
        cp  = CP_ACP;
        off = 0;
        len = MultiByteToWideChar(cp, 0, bytes.data(), static_cast<int>(n), nullptr, 0);
    }
    std::wstring w(static_cast<size_t>(len), L'\0');
    if (len > 0) {
        MultiByteToWideChar(cp, cp == CP_UTF8 ? MB_ERR_INVALID_CHARS : 0,
                            bytes.data() + off, static_cast<int>(n - off), &w[0], len);
    }
    return w;
}

// [L3] opToButton：把运算文本映射到主程序按钮 ID；无法识别返回 0。
// [L4] 接受符号、中文、英文三类写法，大小写不敏感。
static int opToButton(const std::wstring& raw) {
    const std::wstring t = lowerAscii(trim(raw));
    if (t == L"+" || t == L"加" || t == L"add" || t == L"plus")          return APP_ADD;
    if (t == L"-" || t == L"减" || t == L"sub" || t == L"minus")         return APP_SUB;
    if (t == L"*" || t == L"x" || t == L"×" || t == L"乘" ||
        t == L"mul" || t == L"times")                                    return APP_MUL;
    if (t == L"/" || t == L"÷" || t == L"除" || t == L"div")             return APP_DIV;
    if (t == L"show" || t == L"=" || t == L"显示")                       return APP_SHOW;
    return 0;
}

// [L3] opName：按钮 ID 对应的显示名称；O(1)。
static std::wstring opName(int id) {
    switch (id) {
    case APP_SHOW: return L"显示 P、Q";
    case APP_ADD:  return L"P + Q";
    case APP_SUB:  return L"P - Q";
    case APP_MUL:  return L"P × Q";
    case APP_DIV:  return L"P ÷ Q";
    default:       return L"（未知运算）";
    }
}

// [L3] splitBar：按 '|' 切分紧凑写法的一行；O(n)。
static std::vector<std::wstring> splitBar(const std::wstring& line) {
    std::vector<std::wstring> parts;
    size_t start = 0;
    while (true) {
        size_t pos = line.find(L'|', start);
        if (pos == std::wstring::npos) {
            parts.push_back(trim(line.substr(start)));
            break;
        }
        parts.push_back(trim(line.substr(start, pos - start)));
        start = pos + 1;
    }
    return parts;
}

// [L3] parseCases：把数据文件文本解析成用例表；O(文件长度)。
// 参数：text 文本；warnings 收集无法识别的行/未知运算等提示。
// 返回：用例表。
// [L4] 分块写法：P/Q/OP 三个字段齐了才提交一条记录；
//      紧凑写法：一行内用 '|' 分隔，直接提交。
static std::vector<DemoCase> parseCases(const std::wstring& text,
                                        std::vector<std::wstring>& warnings) {
    std::vector<DemoCase> list;
    DemoCase cur;
    bool hasP = false, hasQ = false, hasOp = false;
    std::wstring section;              // 最近的 [用例 ...] 标题

    auto commit = [&](const std::wstring& whose) {
        if (!(hasP && hasQ && hasOp)) {
            warnings.push_back(L"忽略不完整的记录（" + whose + L"）。");
            cur = DemoCase(); hasP = hasQ = hasOp = false;
            return;
        }
        cur.name     = section;
        cur.buttonId = opToButton(cur.opText);
        if (cur.buttonId == 0) {
            warnings.push_back(L"未知运算类型：" + cur.opText + L"（该组将被跳过）。");
        }
        list.push_back(cur);
        cur = DemoCase(); hasP = hasQ = hasOp = false;
    };

    size_t start = 0;
    while (start <= text.size()) {
        size_t end = text.find(L'\n', start);
        if (end == std::wstring::npos) end = text.size();
        std::wstring line = text.substr(start, end - start);
        if (!line.empty() && line.back() == L'\r') line.pop_back();
        start = end + 1;
        std::wstring t = trim(line);
        if (t.empty() || t[0] == L'#') continue;

        // 标题行：[用例 N] 说明 → 只保留“说明”部分作为用例名
        if (t[0] == L'[') {
            const size_t rb = t.find(L']');
            section = (rb == std::wstring::npos) ? t : trim(t.substr(rb + 1));
            continue;
        }

        // 紧凑写法：含有 '|' 且不是 P:/Q:/OP: 标签行
        bool labeled = false;
        std::wstring key, value;
        {
            size_t i = 0;
            while (i < t.size() && (iswspace(t[i]) || t[i] == L'\uFEFF')) ++i;
            size_t k0 = i;
            while (i < t.size() && iswalpha(t[i])) ++i;
            std::wstring k = lowerAscii(t.substr(k0, i - k0));
            size_t j = i;
            while (j < t.size() && iswspace(t[j])) ++j;
            if (!k.empty() && j < t.size() && (t[j] == L':' || t[j] == L'：')) {
                labeled = true;
                key   = k;
                value = trim(t.substr(j + 1));
            }
            // 中文标签“运算：”
            if (!labeled && t.compare(0, 6, L"运算") == 0) {
                size_t j2 = 6;
                while (j2 < t.size() && iswspace(t[j2])) ++j2;
                if (j2 < t.size() && (t[j2] == L':' || t[j2] == L'：')) {
                    labeled = true;
                    key   = L"op";
                    value = trim(t.substr(j2 + 1));
                }
            }
        }

        if (labeled) {
            if (key == L"p")      { cur.p = value;      hasP  = true; }
            else if (key == L"q") { cur.q = value;      hasQ  = true; }
            else if (key == L"op"){ cur.opText = value; hasOp = true; }
            else warnings.push_back(L"忽略未知字段：" + key);
            if (hasP && hasQ && hasOp) commit(L"分块写法");
            continue;
        }

        // 紧凑写法
        if (t.find(L'|') != std::wstring::npos) {
            std::vector<std::wstring> parts = splitBar(t);
            if (parts.size() == 3) {
                DemoCase c;
                c.name = section;
                c.p = parts[0];
                c.q = parts[1];
                c.opText = parts[2];
                c.buttonId = opToButton(c.opText);
                if (c.buttonId == 0)
                    warnings.push_back(L"未知运算类型：" + c.opText + L"（该行将被跳过）。");
                list.push_back(c);
            } else if (parts.size() == 4) {
                DemoCase c;
                c.name = parts[0].empty() ? section : parts[0];
                c.p = parts[1];
                c.q = parts[2];
                c.opText = parts[3];
                c.buttonId = opToButton(c.opText);
                if (c.buttonId == 0)
                    warnings.push_back(L"未知运算类型：" + c.opText + L"（该行将被跳过）。");
                list.push_back(c);
            } else {
                warnings.push_back(L"忽略格式不正确的紧凑行：" + t);
            }
            continue;
        }

        warnings.push_back(L"忽略无法识别的行：" + t);
    }

    if (hasP || hasQ || hasOp) warnings.push_back(L"文件末尾存在不完整的记录，已忽略。");
    return list;
}

// [L3] setStatus：更新底部状态文字与颜色；O(1)。
static void setStatus(const std::wstring& text, bool isError) {
    g_statusColor = isError ? RGB(200, 33, 33) : RGB(30, 120, 70);
    SetWindowTextW(g_hStatus, text.c_str());
    InvalidateRect(g_hStatus, nullptr, TRUE);
}

// [L3] getTextLocal：读取本进程控件文本；O(n)。
static std::wstring getTextLocal(HWND h) {
    int len = GetWindowTextLengthW(h);
    std::wstring buf(static_cast<size_t>(len) + 1, L'\0');
    if (len > 0) GetWindowTextW(h, &buf[0], len + 1);
    buf.resize(static_cast<size_t>(len));
    return buf;
}

// [L3] getTextForeign：跨进程读取主程序控件文本；O(n)。
// [L4] 不能用 GetWindowTextW 读其他进程的控件（它只对窗口标题有效），
//      必须发 WM_GETTEXT；该消息由系统负责跨进程封送（marshalling）。
static std::wstring getTextForeign(HWND h) {
    int len = static_cast<int>(SendMessageW(h, WM_GETTEXTLENGTH, 0, 0));
    if (len <= 0) return std::wstring();
    std::wstring buf(static_cast<size_t>(len) + 1, L'\0');
    SendMessageW(h, WM_GETTEXT, static_cast<WPARAM>(len + 1),
                 reinterpret_cast<LPARAM>(&buf[0]));
    buf.resize(wcslen(buf.c_str()));
    return buf;
}

// [L3] setTextForeign：跨进程设置主程序控件文本；O(n)。
// [L4] WM_SETTEXT 同样由系统封送，lParam 指向本进程字符串即可。
static void setTextForeign(HWND h, const std::wstring& s) {
    SendMessageW(h, WM_SETTEXT, 0, reinterpret_cast<LPARAM>(s.c_str()));
}

// [L3] findChildById：按控件 ID 在主窗口子控件中查找；O(子控件数)。
static HWND findChildById(HWND parent, int id) {
    HWND child = nullptr;
    while ((child = FindWindowExW(parent, child, nullptr, nullptr)) != nullptr) {
        if (GetDlgCtrlID(child) == id) return child;
    }
    return nullptr;
}

// [L3] launchPolyCalc：启动同目录的 PolyCalc.exe；成功返回 true。
static bool launchPolyCalc() {
    const std::wstring dir = exeDir();
    const std::wstring exe = dir + L"\\PolyCalc.exe";
    std::wstring cmd = L"\"" + exe + L"\"";
    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi = {};
    if (!CreateProcessW(exe.c_str(), &cmd[0], nullptr, nullptr, FALSE, 0,
                        nullptr, dir.c_str(), &si, &pi)) {
        return false;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

// [L3] ensureApp：找到主窗口，必要时启动 PolyCalc 并等待控件就绪；O(等待时间)。
// 返回：主窗口句柄；失败返回 nullptr。
static HWND ensureApp() {
    HWND app = FindWindowW(L"PolyCalcWindow", nullptr);
    if (!app) {
        if (!launchPolyCalc()) return nullptr;
        for (int i = 0; i < 100; ++i) {          // 最多等待约 10 秒
            Sleep(100);
            app = FindWindowW(L"PolyCalcWindow", nullptr);
            if (app) break;
        }
    }
    if (!app) return nullptr;
    // 再确认输入框已创建，避免窗口刚出现、控件还没建好的瞬间。
    for (int i = 0; i < 50; ++i) {
        if (findChildById(app, APP_P) && findChildById(app, APP_Q) &&
            findChildById(app, APP_OUT)) {
            // 只在第一次找到时把主程序提到最上层，但不抢焦点（NOACTIVATE），
            // 避免自动模式运行时打断用户在其他窗口上的操作。
            if (!g_appFront) {
                ShowWindow(app, SW_RESTORE);
                SetWindowPos(app, HWND_TOP, 0, 0, 0, 0,
                             SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
                g_appFront = true;
            }
            return app;
        }
        Sleep(100);
    }
    return nullptr;
}

// [L3] truncateResultFile：清空结果文件（下一次追加时会写入 BOM）；O(1)。
static void truncateResultFile() {
    HANDLE h = CreateFileW(g_resultPath.c_str(), GENERIC_WRITE, 0, nullptr,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
}

// [L3] appendResultFile：把一段文本追加到结果文件；O(n)。
// [L4] 首次写入时补 UTF-8 BOM，保证记事本/VS Code 正确识别中文。
static void appendResultFile(const std::wstring& text) {
    const std::string u8 = toUtf8(text);
    HANDLE h = CreateFileW(g_resultPath.c_str(),
                           FILE_APPEND_DATA | FILE_WRITE_DATA, FILE_SHARE_READ,
                           nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    LARGE_INTEGER size = {};
    DWORD written = 0;
    if (GetFileSizeEx(h, &size) && size.QuadPart == 0) {
        const unsigned char bom[3] = { 0xEF, 0xBB, 0xBF };
        WriteFile(h, bom, 3, &written, nullptr);
    }
    WriteFile(h, u8.data(), static_cast<DWORD>(u8.size()), &written, nullptr);
    CloseHandle(h);
}

// [L3] appendLog：把文本追加到日志框末尾，并在过长时只保留最近部分；O(n)。
// [L4] 大批量演示时日志可达数 MB。编辑框文本存放在 USER 堆中，长期累积会拖慢
//      重绘甚至影响整个桌面；这里超过 10 万字符就裁剪到最近 6 万字符。
//      完整内容始终由 appendResultFile 写入 批量结果.txt，不会丢失。
// [L4] EM_EMPTYUNDOBUFFER：清空撤销缓冲，避免每次追加都保留一份旧文本副本。
static void appendLog(const std::wstring& text) {
    int len = GetWindowTextLengthW(g_hLog);
    SendMessageW(g_hLog, EM_SETSEL, static_cast<WPARAM>(len), static_cast<LPARAM>(len));
    SendMessageW(g_hLog, EM_REPLACESEL, FALSE, reinterpret_cast<LPARAM>(text.c_str()));

    const int total = GetWindowTextLengthW(g_hLog);
    if (total > 100000) {
        const int keep = 60000;
        std::vector<wchar_t> buf(static_cast<size_t>(total) + 1, L'\0');
        GetWindowTextW(g_hLog, buf.data(), total + 1);
        const std::wstring tail(buf.data() + (total - keep));
        const std::wstring note =
            L"……（日志过长，已省略较早内容；完整结果见 批量结果.txt）\r\n";
        SetWindowTextW(g_hLog, (note + tail).c_str());
    }
    SendMessageW(g_hLog, EM_EMPTYUNDOBUFFER, 0, 0);
}

// [L3] intervalMs：读取“间隔(秒)”输入并换算为毫秒；O(1)。
// [L4] 限制在 0.1 秒 ~ 1 小时，防止非法输入把定时器打满。
static UINT intervalMs() {
    const std::wstring s = getTextLocal(g_hInterval);
    double sec = _wtof(s.c_str());
    if (sec < 0.1)   sec = 0.1;
    if (sec > 3600.0) sec = 3600.0;
    return static_cast<UINT>(sec * 1000.0);
}

// [L3] updateProgress：刷新“进度 N / M”与当前用例名称；O(1)。
static void updateProgress() {
    std::wstring text = L"进度：" + std::to_wstring(g_index) + L" / " +
                        std::to_wstring(g_cases.size());
    if (g_index < g_cases.size()) {
        const DemoCase& c = g_cases[g_index];
        text += L"    下一组：";
        text += c.name.empty() ? (L"第 " + std::to_wstring(g_index + 1) + L" 组") : c.name;
        text += L"（" + opName(c.buttonId) + L"）";
    } else if (!g_cases.empty()) {
        text += L"    已全部完成";
    }
    SetWindowTextW(g_hProgress, text.c_str());
}

// [L3] stopAuto：关闭自动模式并停表；O(1)。
static void stopAuto() {
    g_auto = false;
    SendMessageW(g_hAuto, BM_SETCHECK, BST_UNCHECKED, 0);
    if (g_timer) {
        KillTimer(g_hwnd, g_timer);
        g_timer = 0;
    }
    EnableWindow(g_hNext, TRUE);
}

// [L3] restartTimerIfAuto：按当前间隔重启自动定时器；O(1)。
static void restartTimerIfAuto() {
    if (g_timer) {
        KillTimer(g_hwnd, g_timer);
        g_timer = 0;
    }
    if (!g_auto) return;
    g_timer = SetTimer(g_hwnd, 1, intervalMs(), nullptr);
}

// [L3] resetRun：进度归零、清空日志与结果文件；O(1)。
static void resetRun() {
    g_index = 0;
    SetWindowTextW(g_hLog, L"");
    truncateResultFile();
    updateProgress();
    setStatus(L"已重置，可重新开始演示。", false);
}

// [L3] loadDataFile：读取并解析 g_dataPath；O(文件长度)。
static void loadDataFile() {
    std::string bytes;
    if (!readWholeFile(g_dataPath, bytes)) {
        g_cases.clear();
        g_index = 0;
        updateProgress();
        setStatus(L"无法读取数据文件：" + g_dataPath, true);
        return;
    }
    std::vector<std::wstring> warnings;
    g_cases = parseCases(decodeText(bytes), warnings);
    g_index = 0;
    SetWindowTextW(g_hLog, L"");
    truncateResultFile();
    updateProgress();

    std::wstring msg = L"已载入 " + std::to_wstring(g_cases.size()) + L" 组用例";
    if (!warnings.empty()) {
        msg += L"，有 " + std::to_wstring(warnings.size()) + L" 条提示（见日志）";
        for (const auto& w : warnings) appendLog(L"[提示] " + w + L"\r\n");
    }
    setStatus(msg, g_cases.empty());
}

// [L3] runOneCase：执行队首一组，并把结果写入日志与结果文件；O(输入输出 + 主程序运算)。
// 返回：true 表示成功执行了一组；false 表示没有可执行用例或发生错误。
// [L4] 流程：找窗口 → 找控件 → 写 P/Q → 发 WM_COMMAND 点按钮 → 读状态与结果。
static bool runOneCase() {
    if (g_cases.empty()) {
        setStatus(L"没有可执行的用例，请先选择数据文件。", true);
        return false;
    }
    if (g_index >= g_cases.size()) {
        stopAuto();
        setStatus(L"全部用例执行完成。", false);
        updateProgress();
        return false;
    }

    HWND app = ensureApp();
    if (!app) {
        setStatus(L"未找到 PolyCalc 窗口，且启动失败。请先运行 启动.bat。", true);
        stopAuto();
        return false;
    }
    HWND hp    = findChildById(app, APP_P);
    HWND hq    = findChildById(app, APP_Q);
    HWND hout  = findChildById(app, APP_OUT);
    HWND hstat = findChildById(app, APP_STATUS);
    if (!hp || !hq || !hout || !hstat) {
        setStatus(L"截图控件不完整，可能 PolyCalc 版本不一致。", true);
        stopAuto();
        return false;
    }

    const DemoCase c = g_cases[g_index];
    if (c.buttonId == 0) {
        appendLog(L"【跳过】" + c.name + L"：未知运算类型 " + c.opText + L"\r\n");
        ++g_index;
        updateProgress();
        return g_index < g_cases.size();
    }

    // 把 P、Q 写入主程序输入框
    setTextForeign(hp, c.p);
    setTextForeign(hq, c.q);

    // 计时并点击运算按钮（SendMessage 会等主程序算完才返回）
    LARGE_INTEGER freq, t0, t1;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&t0);
    SendMessageW(app, WM_COMMAND, MAKEWPARAM(c.buttonId, BN_CLICKED), 0);
    QueryPerformanceCounter(&t1);
    const double seconds = static_cast<double>(t1.QuadPart - t0.QuadPart) /
                           static_cast<double>(freq.QuadPart);

    const std::wstring appStatus = getTextForeign(hstat);
    const bool ok = (appStatus == L"计算完成。");
    std::wstring result = ok ? getTextForeign(hout)
                             : (L"【错误】" + appStatus);

    // 去掉结果里的 \r，统一成 \n 再按日志框要求转回 \r\n
    std::wstring clean;
    for (wchar_t ch : result) if (ch != L'\r') clean += ch;

    wchar_t timebuf[32];
    swprintf(timebuf, 32, L"%.3f", seconds);

    std::wstring block;
    block += L"────────────────────────────────────────────\r\n";
    block += L"【" + std::to_wstring(g_index + 1) + L"/" +
             std::to_wstring(g_cases.size()) + L"】";
    if (!c.name.empty()) block += c.name + L"    ";
    block += L"运算：" + opName(c.buttonId) + L"\r\n";
    block += L"P = " + c.p + L"\r\n";
    block += L"Q = " + c.q + L"\r\n";
    block += std::wstring(L"结果（用时 ") + timebuf + L" 秒）：\r\n";
    block += clean + L"\r\n";

    appendLog(block);
    appendResultFile(block);

    ++g_index;
    updateProgress();

    if (!ok)
        setStatus(L"第 " + std::to_wstring(g_index) + L" 组计算报错：" + appStatus, true);
    else
        setStatus(L"第 " + std::to_wstring(g_index) + L" 组完成：" + opName(c.buttonId) +
                  L"，用时 " + timebuf + L" 秒。", false);

    if (g_index >= g_cases.size()) {
        stopAuto();
        updateProgress();
        setStatus(L"全部用例执行完成，结果已写入 批量结果.txt。", false);
        return false;
    }
    return true;
}

// [L3] makeChild：创建控制器子控件并设置字体；O(1)。
static HWND makeChild(HWND parent, LPCWSTR cls, LPCWSTR text, DWORD style, DWORD exStyle,
                      int x, int y, int w, int h, int id) {
    HWND hw = CreateWindowExW(exStyle, cls, text, WS_CHILD | WS_VISIBLE | style,
                              x, y, w, h, parent,
                              reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                              GetModuleHandleW(nullptr), nullptr);
    if (g_hFont) SendMessageW(hw, WM_SETFONT, reinterpret_cast<WPARAM>(g_hFont), TRUE);
    return hw;
}

// [L3] onCreate：创建控制器界面的全部控件；O(1)。
static void onCreate(HWND hwnd) {
    g_hFont = CreateFontW(-MulDiv(10, g_dpi, 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                          DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                          CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"微软雅黑");

    // 第一行：数据文件
    makeChild(hwnd, L"STATIC", L"数据文件：", SS_LEFT, 0,
              S(14), S(18), S(80), S(24), 0);
    g_hPath = makeChild(hwnd, L"EDIT", L"", ES_AUTOHSCROLL | ES_READONLY | ES_LEFT,
                        WS_EX_CLIENTEDGE, S(96), S(14), S(470), S(28), IDC_FILE_PATH);
    makeChild(hwnd, L"BUTTON", L"选择文件…", BS_PUSHBUTTON, 0,
              S(576), S(14), S(108), S(28), IDC_BROWSE);
    makeChild(hwnd, L"BUTTON", L"重新载入", BS_PUSHBUTTON, 0,
              S(692), S(14), S(92), S(28), IDC_RELOAD);

    // 第二行：自动模式 / 间隔 / 手动执行
    g_hAuto = makeChild(hwnd, L"BUTTON", L"自动模式", BS_AUTOCHECKBOX, 0,
                        S(14), S(58), S(104), S(28), IDC_AUTO);
    makeChild(hwnd, L"STATIC", L"间隔(秒)：", SS_LEFT, 0,
              S(128), S(60), S(80), S(24), 0);
    g_hInterval = makeChild(hwnd, L"EDIT", L"2", ES_AUTOHSCROLL | ES_LEFT,
                            WS_EX_CLIENTEDGE, S(212), S(56), S(64), S(28), IDC_INTERVAL);
    g_hNext = makeChild(hwnd, L"BUTTON", L"下一组", BS_PUSHBUTTON, 0,
                        S(292), S(56), S(100), S(28), IDC_NEXT);
    makeChild(hwnd, L"BUTTON", L"重置", BS_PUSHBUTTON, 0,
              S(404), S(56), S(80), S(28), IDC_RESET);
    makeChild(hwnd, L"BUTTON", L"启动计算器", BS_PUSHBUTTON, 0,
              S(496), S(56), S(120), S(28), IDC_LAUNCH);
    makeChild(hwnd, L"STATIC", L"（间隔可填小数，如 0.5）", SS_LEFT, 0,
              S(628), S(60), S(164), S(24), 0);

    // 第三行：进度
    g_hProgress = makeChild(hwnd, L"STATIC", L"", SS_LEFT, 0,
                            S(14), S(94), S(770), S(24), IDC_PROGRESS);

    // 第四行：日志
    makeChild(hwnd, L"STATIC", L"执行日志：", SS_LEFT, 0,
              S(14), S(122), S(120), S(24), 0);
    g_hLog = makeChild(hwnd, L"EDIT", L"",
                       ES_MULTILINE | ES_AUTOVSCROLL | WS_VSCROLL | WS_CLIPSIBLINGS |
                       ES_READONLY | ES_LEFT,
                       WS_EX_CLIENTEDGE, S(14), S(148), S(770), S(330), IDC_LOG);
    SendMessageW(g_hLog, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN,
                 MAKELPARAM(S(6), S(6)));
    // [L4] 日志只保留最近一段，避免上千组结果把编辑框撑到几 MB。
    //      编辑框文本占用 USER 堆，文本过大时重绘会明显变慢，甚至拖累整个桌面；
    //      完整结果始终写入 批量结果.txt，界面日志只用于实时观察。
    SendMessageW(g_hLog, EM_SETLIMITTEXT, 200000, 0);

    // 第五行：状态栏 + 作者标识
    g_hStatus = makeChild(hwnd, L"STATIC", L"", SS_LEFT, 0,
                          S(14), S(488), S(620), S(24), IDC_STATUS);
    makeChild(hwnd, L"STATIC", L"github@spinner-bot", SS_RIGHT, 0,
              S(640), S(488), S(144), S(24), IDC_AUTHOR);

    // 默认数据文件在 exe 同目录的 data\ 下，兼容旧的同目录布局；
    // 结果文件仍放在 exe 同目录。
    const std::wstring dir = exeDir();
    g_dataPath   = dir + L"\\data\\演示数据.txt";
    if (GetFileAttributesW(g_dataPath.c_str()) == INVALID_FILE_ATTRIBUTES)
        g_dataPath = dir + L"\\演示数据.txt";
    g_resultPath = dir + L"\\批量结果.txt";
    SetWindowTextW(g_hPath, g_dataPath.c_str());
    loadDataFile();
}

// [L3] WndProc：控制器窗口的消息回调；O(1) 分发。
static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
        g_hwnd = hwnd;
        onCreate(hwnd);
        return 0;

    case WM_COMMAND: {
        const int id = LOWORD(wParam);
        const int note = HIWORD(wParam);

        if (id == IDC_BROWSE && note == BN_CLICKED) {
            wchar_t file[1024] = L"";
            OPENFILENAMEW ofn = {};
            ofn.lStructSize = sizeof(ofn);
            ofn.hwndOwner   = hwnd;
            ofn.lpstrFilter = L"文本文件 (*.txt)\0*.txt\0所有文件 (*.*)\0*.*\0";
            ofn.lpstrFile   = file;
            ofn.nMaxFile    = 1024;
            ofn.Flags       = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
            if (GetOpenFileNameW(&ofn)) {
                g_dataPath = file;
                SetWindowTextW(g_hPath, g_dataPath.c_str());
                loadDataFile();
            }
            return 0;
        }
        if (id == IDC_RELOAD && note == BN_CLICKED) {
            loadDataFile();
            return 0;
        }
        if (id == IDC_AUTO && note == BN_CLICKED) {
            const bool on = SendMessageW(g_hAuto, BM_GETCHECK, 0, 0) == BST_CHECKED;
            if (on) {
                if (g_cases.empty()) {
                    SendMessageW(g_hAuto, BM_SETCHECK, BST_UNCHECKED, 0);
                    setStatus(L"没有可执行用例，无法开启自动模式。", true);
                    return 0;
                }
                g_auto = true;
                EnableWindow(g_hNext, FALSE);
                setStatus(L"自动模式已开启，间隔 " + getTextLocal(g_hInterval) + L" 秒。", false);
                runOneCase();                 // 立即先算一组
                restartTimerIfAuto();
            } else {
                stopAuto();
                setStatus(L"自动模式已关闭，可点击“下一组”手动执行。", false);
            }
            return 0;
        }
        if (id == IDC_INTERVAL && note == EN_CHANGE) {
            if (g_auto) restartTimerIfAuto();  // 改间隔即时生效
            return 0;
        }
        if (id == IDC_NEXT && note == BN_CLICKED) {
            runOneCase();
            return 0;
        }
        if (id == IDC_RESET && note == BN_CLICKED) {
            resetRun();
            return 0;
        }
        if (id == IDC_LAUNCH && note == BN_CLICKED) {
            HWND app = ensureApp();
            g_appFront = false;   // 手动启动后允许下一次重新置前
            setStatus(app ? L"已找到/启动 PolyCalc。" : L"启动 PolyCalc 失败。", app == nullptr);
            return 0;
        }
        return 0;
    }

    case WM_TIMER:
        if (wParam == 1) {
            KillTimer(hwnd, 1);
            g_timer = 0;
            if (g_auto) {
                runOneCase();
                restartTimerIfAuto();
            }
        }
        return 0;

    case WM_CTLCOLORSTATIC: {
        HDC hdc = reinterpret_cast<HDC>(wParam);
        HWND hctl = reinterpret_cast<HWND>(lParam);

        // [L4] 只读 EDIT 控件也会发 WM_CTLCOLORSTATIC（而不是 WM_CTLCOLOREDIT）。
        //      若对它使用 TRANSPARENT 背景，滚动条拖动时编辑框不擦除旧文字，会出现重影。
        //      因此这里按控件类名区分：EDIT 用不透明白色背景，STATIC 才用透明背景。
        wchar_t cls[16] = {};
        GetClassNameW(hctl, cls, 16);
        if (wcscmp(cls, L"Edit") == 0) {
            SetBkMode(hdc, OPAQUE);
            SetBkColor(hdc, RGB(255, 255, 255));
            return reinterpret_cast<LRESULT>(GetStockObject(WHITE_BRUSH));
        }

        SetBkMode(hdc, TRANSPARENT);
        if (GetDlgCtrlID(hctl) == IDC_STATUS) SetTextColor(hdc, g_statusColor);
        else if (GetDlgCtrlID(hctl) == IDC_PROGRESS) SetTextColor(hdc, RGB(60, 70, 90));
        else if (GetDlgCtrlID(hctl) == IDC_AUTHOR) SetTextColor(hdc, RGB(130, 134, 140));
        return reinterpret_cast<LRESULT>(g_hBg);
    }

    case WM_DESTROY:
        if (g_timer) KillTimer(hwnd, g_timer);
        if (g_hFont) { DeleteObject(g_hFont); g_hFont = nullptr; }
        if (g_hBg)   { DeleteObject(g_hBg);   g_hBg   = nullptr; }
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

// [L3] RunApp：注册窗口类、创建控制器窗口、进入消息循环；返回退出码。
static int RunApp(HINSTANCE hInstance, int nCmdShow) {
    SetProcessDPIAware();
    HDC screen = GetDC(nullptr);
    g_dpi = GetDeviceCaps(screen, LOGPIXELSY);
    ReleaseDC(nullptr, screen);
    if (g_dpi <= 0) g_dpi = 96;

    g_hBg = CreateSolidBrush(RGB(246, 247, 250));

    WNDCLASSW wc = {};
    wc.style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = hInstance;
    wc.hCursor       = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    wc.hbrBackground = g_hBg;
    wc.lpszClassName = L"PolyCalcDemoController";
    if (!RegisterClassW(&wc)) return 0;

    // [L4] WS_CLIPCHILDREN：父窗口重绘时裁掉子控件区域，避免子控件滚动时出现重影；
    //      WS_CLIPSIBLINGS 让同级控件之间相互裁剪，拖动滚动条时不再互相覆盖。
    const DWORD style = (WS_OVERLAPPEDWINDOW & ~WS_THICKFRAME & ~WS_MAXIMIZEBOX) |
                        WS_CLIPCHILDREN | WS_CLIPSIBLINGS;
    RECT rc = { 0, 0, S(798), S(526) };
    AdjustWindowRectEx(&rc, style, FALSE, 0);
    const int winW = rc.right - rc.left;
    const int winH = rc.bottom - rc.top;

    RECT wa;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    const int winX = wa.left + ((wa.right - wa.left) - winW) / 2;
    const int winY = wa.top  + ((wa.bottom - wa.top) - winH) / 2;

    HWND hwnd = CreateWindowExW(0, L"PolyCalcDemoController", L"PolyCalc demo 控制器",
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

// [L3] WinMain：Windows 子系统入口；O(1) 后转入 RunApp。
int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR, int nCmdShow) {
    return RunApp(hInstance, nCmdShow);
}
