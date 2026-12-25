// S_Code (ban viet moi) - soan code, bien dich, chay, cham bai
// Build: g++ main.cpp -o S_Code.exe -O2 -std=c++17 -municode -mwindows -static -lcomdlg32 -lshell32 -lole32
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <commdlg.h>
#include <shlobj.h>
#include <algorithm>
#include <sstream>
#include <string>
#include <vector>
using std::wstring;

enum { ID_NEW = 1, ID_OPEN, ID_SAVE, ID_BUILD, ID_RUN, ID_JUDGE };
static HWND win, edit, result, timeBox, nameBox, status;
static wstring path, tmpDir;

static wstring textOf(HWND h) {
    wstring s(GetWindowTextLengthW(h) + 1, 0);
    s.resize(GetWindowTextW(h, &s[0], (int)s.size()));
    return s;
}
static void setStatus(const wstring& s) { SetWindowTextW(status, s.c_str()); UpdateWindow(status); }
static void title() {
    SetWindowTextW(win, (L"S_Code - " + (path.empty() ? wstring(L"chưa đặt tên") : path)).c_str());
}
static bool exists(const wstring& p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }
static wstring folderOf(const wstring& p) { return p.substr(0, p.find_last_of(L"\\/")); }

static HANDLE openFile(const wstring& p, bool write) {
    SECURITY_ATTRIBUTES sa = { sizeof sa, nullptr, TRUE };
    return CreateFileW(p.c_str(), write ? GENERIC_WRITE : GENERIC_READ, FILE_SHARE_READ, &sa,
                       write ? CREATE_ALWAYS : OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
}
static std::string readAll(const wstring& p) {
    std::string s;
    HANDLE f = openFile(p, false);
    if (f == INVALID_HANDLE_VALUE) return s;
    char buf[65536]; DWORD n;
    while (s.size() < (32u << 20) && ReadFile(f, buf, sizeof buf, &n, nullptr) && n) s.append(buf, n);
    CloseHandle(f);
    return s;
}
static wstring widen(const std::string& s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    wstring w(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
    return w;
}
static bool writeSource(const wstring& p) {
    wstring w = textOf(edit);
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], n, nullptr, nullptr);
    HANDLE f = openFile(p, true);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD done = 0;
    bool ok = WriteFile(f, s.data(), (DWORD)s.size(), &done, nullptr) && done == s.size();
    CloseHandle(f);
    return ok;
}

static bool pickFile(bool save, wstring& out) {
    wchar_t buf[MAX_PATH] = L"";
    OPENFILENAMEW o = { sizeof o };
    o.hwndOwner = win; o.lpstrFile = buf; o.nMaxFile = MAX_PATH; o.lpstrDefExt = L"cpp";
    o.lpstrFilter = L"C++ (*.cpp)\0*.cpp\0Tất cả\0*.*\0";
    o.Flags = save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST;
    if (!(save ? GetSaveFileNameW(&o) : GetOpenFileNameW(&o))) return false;
    out = buf;
    return true;
}
static bool save() {
    wstring p = path;
    if (p.empty() && !pickFile(true, p)) return false;
    if (!writeSource(p)) { MessageBoxW(win, L"Không lưu được file.", L"Lỗi", MB_ICONERROR); return false; }
    path = p; title();
    SendMessageW(edit, EM_SETMODIFY, FALSE, 0);
    return true;
}
static bool canDiscard() {
    if (!SendMessageW(edit, EM_GETMODIFY, 0, 0)) return true;
    int r = MessageBoxW(win, L"Lưu thay đổi trước khi tiếp tục?", L"S_Code", MB_YESNOCANCEL | MB_ICONQUESTION);
    return r == IDNO || (r == IDYES && save());
}

// Chay tien trinh, tra ve exit code; timedOut = qua thoi gian
static DWORD runProc(wstring cmd, const wstring& dir, HANDLE in, HANDLE out, HANDLE err,
                     DWORD limit, bool& timedOut, bool& started) {
    STARTUPINFOW si = { sizeof si };
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = in; si.hStdOutput = out; si.hStdError = err;
    PROCESS_INFORMATION pi = {};
    DWORD code = 1;
    timedOut = false;
    started = CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr,
                             dir.c_str(), &si, &pi);
    if (!started) return code;
    if (WaitForSingleObject(pi.hProcess, limit) == WAIT_TIMEOUT) {
        timedOut = true;
        TerminateProcess(pi.hProcess, 1);
        WaitForSingleObject(pi.hProcess, 2000);
    }
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    return code;
}

static wstring findGpp() {
    wchar_t buf[MAX_PATH];
    if (SearchPathW(nullptr, L"g++.exe", nullptr, MAX_PATH, buf, nullptr)) return buf;
    for (const wchar_t* p : { L"C:\\MinGW\\bin\\g++.exe", L"C:\\msys64\\ucrt64\\bin\\g++.exe",
                              L"C:\\Program Files\\CodeBlocks\\MinGW\\bin\\g++.exe" })
        if (exists(p)) return p;
    return L"";
}
static bool build() {
    wstring gpp = findGpp(), src = tmpDir + L"\\main.cpp", exe = tmpDir + L"\\main.exe", log = tmpDir + L"\\build.txt";
    if (gpp.empty()) { SetWindowTextW(result, L"Không tìm thấy g++.exe (cài MinGW và thêm vào PATH)."); return false; }
    DeleteFileW(exe.c_str());
    if (!writeSource(src)) return false;
    setStatus(L"Đang biên dịch...");
    // them thu muc cua g++ vao PATH de tim duoc DLL di kem
    static bool added = false;
    if (!added) {
        std::vector<wchar_t> env(32768);
        GetEnvironmentVariableW(L"PATH", env.data(), (DWORD)env.size());
        SetEnvironmentVariableW(L"PATH", (folderOf(gpp) + L";" + env.data()).c_str());
        added = true;
    }
    HANDLE f = openFile(log, true);
    bool slow, started;
    DWORD code = runProc(L"\"" + gpp + L"\" main.cpp -O2 -std=c++17 -static -o main.exe",
                         tmpDir, nullptr, f, f, 60000, slow, started);
    CloseHandle(f);
    bool ok = started && !slow && code == 0 && exists(exe);
    wstring msg = widen(readAll(log)), crlf;
    for (wchar_t c : msg) { if (c == L'\n') crlf += L'\r'; if (c != L'\r') crlf += c; }
    SetWindowTextW(result, (wstring(ok ? L"Biên dịch thành công.\r\n" : L"Lỗi biên dịch:\r\n") + crlf).c_str());
    setStatus(ok ? L"Sẵn sàng" : L"Lỗi biên dịch");
    return ok;
}

static void run() {
    if (!save() || !build()) return;
    // chay trong thu muc cua bai de freopen tim dung file .inp
    wstring cmd = L"cmd.exe /s /c \"\"" + tmpDir + L"\\main.exe\" & echo. & pause\"";
    STARTUPINFOW si = { sizeof si };
    PROCESS_INFORMATION pi = {};
    if (CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, FALSE, CREATE_NEW_CONSOLE, nullptr,
                       folderOf(path).c_str(), &si, &pi)) {
        CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    }
}

struct Test { wstring name, inp, out; };
static std::vector<wstring> list(const wstring& pattern, bool dirs) {
    std::vector<wstring> v;
    WIN32_FIND_DATAW d;
    HANDLE h = FindFirstFileW(pattern.c_str(), &d);
    if (h == INVALID_HANDLE_VALUE) return v;
    do {
        bool isDir = d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY;
        if (isDir == dirs && d.cFileName[0] != L'.') v.push_back(d.cFileName);
    } while (FindNextFileW(h, &d));
    FindClose(h);
    std::sort(v.begin(), v.end(), [](const wstring& a, const wstring& b) {
        return a.size() != b.size() ? a.size() < b.size() : a < b;
    });
    return v;
}
// Ho tro 2 kieu: test1.inp + test1.out cung thu muc, hoac moi test mot thu muc con
static std::vector<Test> findTests(const wstring& root) {
    std::vector<Test> t;
    auto add = [&](const wstring& dir, const wstring& label) {
        for (const wstring& f : list(dir + L"\\*.inp", false)) {
            wstring base = f.substr(0, f.size() - 4), out = dir + L"\\" + base + L".out";
            if (exists(out)) t.push_back({ label.empty() ? base : label, dir + L"\\" + f, out });
        }
    };
    add(root, L"");
    for (const wstring& d : list(root + L"\\*", true)) add(root + L"\\" + d, d);
    return t;
}
static std::vector<std::string> tokens(const std::string& s) {
    std::istringstream in(s);
    std::vector<std::string> v;
    for (std::string x; in >> x;) v.push_back(x);
    return v;
}

static void judge() {
    BROWSEINFOW bi = {};
    bi.hwndOwner = win; bi.lpszTitle = L"Chọn thư mục test"; bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    PIDLIST_ABSOLUTE id = SHBrowseForFolderW(&bi);
    if (!id) return;
    wchar_t dir[MAX_PATH] = L"";
    SHGetPathFromIDListW(id, dir);
    CoTaskMemFree(id);
    std::vector<Test> tests = findTests(dir);
    if (tests.empty()) { SetWindowTextW(result, L"Không tìm thấy cặp file .inp / .out."); return; }
    if (!build()) return;
    DWORD limit = std::max(1, _wtoi(textOf(timeBox).c_str()));
    wstring name = textOf(nameBox), report;
    int passed = 0, i = 0;
    for (const Test& t : tests) {
        setStatus(L"Đang chấm " + std::to_wstring(++i) + L"/" + std::to_wstring(tests.size()));
        wstring stdoutFile = tmpDir + L"\\stdout.txt", inCopy, outCopy;
        if (!name.empty()) {   // bai dung freopen
            inCopy = tmpDir + L"\\" + name + L".inp";
            outCopy = tmpDir + L"\\" + name + L".out";
            DeleteFileW(outCopy.c_str());
            CopyFileW(t.inp.c_str(), inCopy.c_str(), FALSE);
        }
        HANDLE in = openFile(t.inp, false), out = openFile(stdoutFile, true);
        bool slow, started;
        ULONGLONG start = GetTickCount64();
        DWORD code = runProc(L"\"" + tmpDir + L"\\main.exe\"", tmpDir, in, out, out, limit, slow, started);
        ULONGLONG ms = GetTickCount64() - start;
        CloseHandle(in); CloseHandle(out);
        bool fileOut = !outCopy.empty() && exists(outCopy);
        const wchar_t* verdict;
        if (slow) verdict = L"Quá thời gian";
        else if (!started || code != 0) verdict = L"Lỗi khi chạy";
        else if (tokens(readAll(fileOut ? outCopy : stdoutFile)) == tokens(readAll(t.out))) { verdict = L"Đúng"; passed++; }
        else verdict = L"Sai kết quả";
        report += t.name + L":  " + verdict + L"  (" + std::to_wstring(ms) + L" ms)\r\n";
        SetWindowTextW(result, report.c_str());
        UpdateWindow(result);
    }
    wstring sum = L"Đúng " + std::to_wstring(passed) + L"/" + std::to_wstring(tests.size()) + L" test";
    SetWindowTextW(result, (sum + L"\r\n\r\n" + report).c_str());
    setStatus(sum);
}

static HWND make(const wchar_t* cls, const wchar_t* text, DWORD style, int id = 0) {
    HWND h = CreateWindowExW(wcscmp(cls, L"EDIT") ? 0 : WS_EX_CLIENTEDGE, cls, text, WS_CHILD | WS_VISIBLE | style,
                             0, 0, 0, 0, win, (HMENU)(INT_PTR)id, nullptr, nullptr);
    SendMessageW(h, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), TRUE);
    return h;
}

static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    static HWND buttons[6], labels[2];
    switch (m) {
    case WM_CREATE: {
        win = h;
        const wchar_t* names[] = { L"Mới", L"Mở (Ctrl+O)", L"Lưu (Ctrl+S)", L"Biên dịch (F9)", L"Chạy (F5)", L"Chấm bài (F10)" };
        for (int i = 0; i < 6; i++) buttons[i] = make(L"BUTTON", names[i], 0, ID_NEW + i);
        labels[0] = make(L"STATIC", L"Thời gian (ms):", 0);
        timeBox = make(L"EDIT", L"1000", ES_NUMBER);
        labels[1] = make(L"STATIC", L"Tên file freopen:", 0);
        nameBox = make(L"EDIT", L"", ES_AUTOHSCROLL);
        const DWORD multi = ES_MULTILINE | ES_AUTOVSCROLL | ES_AUTOHSCROLL | WS_VSCROLL | WS_HSCROLL;
        edit = make(L"EDIT", L"#include <bits/stdc++.h>\r\nusing namespace std;\r\n\r\nint main() {\r\n\r\n    return 0;\r\n}\r\n",
                    multi | ES_WANTRETURN);
        result = make(L"EDIT", L"", multi | ES_READONLY);
        status = make(L"STATIC", L"Sẵn sàng", 0);
        HFONT mono = CreateFontW(-16, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, FIXED_PITCH, L"Consolas");
        SendMessageW(edit, WM_SETFONT, (WPARAM)mono, TRUE);
        SendMessageW(result, WM_SETFONT, (WPARAM)mono, TRUE);
        SendMessageW(edit, EM_SETLIMITTEXT, 0, 0);
        int tab = 16;
        SendMessageW(edit, EM_SETTABSTOPS, 1, (LPARAM)&tab);
        return 0;
    }
    case WM_SIZE: {
        int W = LOWORD(l), H = HIWORD(l), split = W * 3 / 5;
        for (int i = 0; i < 6; i++) MoveWindow(buttons[i], 8 + i * 112, 8, 106, 28, TRUE);
        MoveWindow(labels[0], 8, 48, 90, 18, TRUE);
        MoveWindow(timeBox, 100, 45, 80, 22, TRUE);
        MoveWindow(labels[1], 200, 48, 100, 18, TRUE);
        MoveWindow(nameBox, 302, 45, 140, 22, TRUE);
        MoveWindow(edit, 8, 74, split - 12, H - 100, TRUE);
        MoveWindow(result, split + 4, 74, W - split - 12, H - 100, TRUE);
        MoveWindow(status, 8, H - 20, W - 16, 18, TRUE);
        return 0;
    }
    case WM_COMMAND:
        switch (LOWORD(w)) {
        case ID_NEW:
            if (canDiscard()) { SetWindowTextW(edit, L""); path.clear(); title(); }
            break;
        case ID_OPEN: {
            wstring p;
            if (!canDiscard() || !pickFile(false, p)) break;
            wstring s = widen(readAll(p)), crlf;
            if (!s.empty() && s[0] == 0xFEFF) s.erase(0, 1);
            for (wchar_t c : s) { if (c == L'\n') crlf += L'\r'; if (c != L'\r') crlf += c; }
            SetWindowTextW(edit, crlf.c_str());
            path = p; title();
            break;
        }
        case ID_SAVE: save(); break;
        case ID_BUILD: build(); break;
        case ID_RUN: run(); break;
        case ID_JUDGE: judge(); break;
        }
        return 0;
    case WM_CLOSE:
        if (canDiscard()) DestroyWindow(h);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int show) {
    CoInitialize(nullptr);
    wchar_t t[MAX_PATH];
    GetTempPathW(MAX_PATH, t);
    tmpDir = wstring(t) + L"scode_" + std::to_wstring(GetCurrentProcessId());
    CreateDirectoryW(tmpDir.c_str(), nullptr);

    WNDCLASSW wc = {};
    wc.lpfnWndProc = proc; wc.hInstance = inst; wc.lpszClassName = L"SCodeNew";
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    RegisterClassW(&wc);
    CreateWindowExW(0, L"SCodeNew", L"S_Code", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT,
                    1100, 700, nullptr, nullptr, inst, nullptr);
    title();
    ShowWindow(win, show);

    ACCEL keys[] = { { FVIRTKEY | FCONTROL, 'N', ID_NEW }, { FVIRTKEY | FCONTROL, 'O', ID_OPEN },
                     { FVIRTKEY | FCONTROL, 'S', ID_SAVE }, { FVIRTKEY, VK_F9, ID_BUILD },
                     { FVIRTKEY, VK_F5, ID_RUN }, { FVIRTKEY, VK_F10, ID_JUDGE } };
    HACCEL acc = CreateAcceleratorTableW(keys, 6);
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0)
        if (!TranslateAcceleratorW(win, acc, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    return 0;
}
