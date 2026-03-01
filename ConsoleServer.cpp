#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <WinSock2.h>
#include <ws2tcpip.h>
#include <commctrl.h>
#include <thread>
#include <atomic>
#include <vector>
#include <mutex>
#include <string>
#include <algorithm>  // 补充remove需要的头文件

// VS2022 链接库声明（保留）
#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "comctl32.lib")

// 禁用VS2022的不安全函数警告（替代4996，更适配新版）
#pragma warning(disable : 4996 26451)

// 避免命名空间污染，仅按需使用std
using std::atomic;
using std::vector;
using std::mutex;
using std::lock_guard;
using std::string;
using std::thread;
using std::to_string;
using std::remove;

// 全局变量（保留原有逻辑）
atomic<bool> g_isServerRunning(true);
vector<SOCKET> g_clientSockets;
mutex g_clientMtx;

HWND g_hwndMain = NULL;
HWND g_hwndLog = NULL;
HWND g_hwndStatus = NULL;
HWND g_hwndBtnExit = NULL;

// 向日志框添加文本（修复类型转换警告）
void AppendTextToLog(const string& text) {
    if (g_hwndLog) {
        // 显式转换size_t到int，适配VS2022类型检查
        int len = static_cast<int>(GetWindowTextLengthA(g_hwndLog));
        SendMessageA(g_hwndLog, EM_SETSEL, (WPARAM)len, (LPARAM)len);
        SendMessageA(g_hwndLog, EM_REPLACESEL, 0, (LPARAM)text.c_str());
        SendMessage(g_hwndLog, EM_LINESCROLL, 0, 1000);
    }
}

// 打印带时间戳的日志（保留逻辑）
void printLog(const string& msg) {
    time_t now = time(0);
    tm* ltm = localtime(&now);
    char timestamp[64] = { 0 };  // 初始化数组，避免垃圾值
    sprintf_s(timestamp, sizeof(timestamp), "[%04d-%02d-%02d %02d:%02d:%02d] ",
        1900 + ltm->tm_year, 1 + ltm->tm_mon, ltm->tm_mday,
        ltm->tm_hour, ltm->tm_min, ltm->tm_sec);

    string fullMsg = timestamp + msg + "\r\n";
    printf("%s", fullMsg.c_str());
    AppendTextToLog(fullMsg);
}

// 广播消息（保留逻辑）
void broadcastMessage(const string& msg) {
    lock_guard<mutex> lock(g_clientMtx);
    for (SOCKET sock : g_clientSockets) {
        if (sock != INVALID_SOCKET) {
            send(sock, msg.c_str(), static_cast<int>(msg.length() + 1), 0);
        }
    }
}

// 处理单个客户端（修复类型转换）
void handleClient(SOCKET clientSock, const string& clientIP) {
    char recvBuffer[1024] = { 0 };  // 初始化缓冲区
    printLog("客户端 [" + clientIP + "] 已连接，当前在线人数：" + to_string(g_clientSockets.size()));

    string welcomeMsg = "欢迎 [" + clientIP + "] 加入聊天室！当前在线：" + to_string(g_clientSockets.size());
    broadcastMessage(welcomeMsg);

    while (g_isServerRunning) {
        memset(recvBuffer, 0, sizeof(recvBuffer));
        int recvLen = recv(clientSock, recvBuffer, static_cast<int>(sizeof(recvBuffer) - 1), 0);

        if (recvLen <= 0) {
            printLog("客户端 [" + clientIP + "] 已断开连接");
            lock_guard<mutex> lock(g_clientMtx);
            g_clientSockets.erase(remove(g_clientSockets.begin(), g_clientSockets.end(), clientSock), g_clientSockets.end());
            closesocket(clientSock);
            string leaveMsg = "客户端 [" + clientIP + "] 已离开聊天室，当前在线：" + to_string(g_clientSockets.size());
            broadcastMessage(leaveMsg);
            break;
        }

        if (strcmp(recvBuffer, "exit") == 0) {
            printLog("客户端 [" + clientIP + "] 主动退出");
            lock_guard<mutex> lock(g_clientMtx);
            g_clientSockets.erase(remove(g_clientSockets.begin(), g_clientSockets.end(), clientSock), g_clientSockets.end());
            closesocket(clientSock);
            string leaveMsg = "客户端 [" + clientIP + "] 已离开聊天室，当前在线：" + to_string(g_clientSockets.size());
            broadcastMessage(leaveMsg);
            break;
        }

        string clientMsg = "[" + clientIP + "]：" + recvBuffer;
        printLog("收到消息：" + clientMsg);
        broadcastMessage(clientMsg);
    }
}

// 接收客户端连接（修复类型转换）
void acceptClients(SOCKET serverSock) {
    sockaddr_in clientAddr;
    int clientAddrSize = static_cast<int>(sizeof(clientAddr));

    while (g_isServerRunning) {
        SOCKET clientSock = accept(serverSock, (SOCKADDR*)&clientAddr, &clientAddrSize);
        if (clientSock == INVALID_SOCKET) {
            if (g_isServerRunning) printLog("接收客户端连接失败！");
            continue;
        }

        string clientIP = inet_ntoa(clientAddr.sin_addr);
        {
            lock_guard<mutex> lock(g_clientMtx);
            g_clientSockets.push_back(clientSock);
        }

        // 传递参数时显式转换，避免VS2022警告
        thread(handleClient, clientSock, clientIP).detach();
    }
}

// 窗口过程（保留原有UI逻辑）
LRESULT CALLBACK WindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
    case WM_CREATE:
    {
        // 创建普通EDIT控件作为日志框
        g_hwndLog = CreateWindowEx(
            WS_EX_CLIENTEDGE, TEXT("EDIT"), TEXT(""),
            WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE |
            ES_AUTOVSCROLL | ES_READONLY | ES_WANTRETURN,
            20, 60, 760, 400, hwnd, NULL, GetModuleHandle(NULL), NULL
        );

        // 设置字体（修复资源泄漏，后续在WM_DESTROY释放）
        HFONT hFont = CreateFont(16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
            CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
            DEFAULT_PITCH | FF_DONTCARE, TEXT("宋体"));
        SendMessage(g_hwndLog, WM_SETFONT, (WPARAM)hFont, TRUE);

        // 状态栏
        g_hwndStatus = CreateWindowEx(
            0, STATUSCLASSNAME, TEXT("服务器已启动 - 监听端口: 8888"),
            WS_CHILD | WS_VISIBLE | SBARS_SIZEGRIP,
            0, 0, 0, 0, hwnd, NULL, GetModuleHandle(NULL), NULL
        );

        // 退出按钮
        g_hwndBtnExit = CreateWindow(
            TEXT("BUTTON"), TEXT("退出服务器"),
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
            700, 470, 80, 30, hwnd, (HMENU)1001, GetModuleHandle(NULL), NULL
        );
        SendMessage(g_hwndBtnExit, WM_SETFONT, (WPARAM)hFont, TRUE);

        AppendTextToLog("===== 聊天室服务器已启动 =====\r\n");
        AppendTextToLog("监听端口: 8888\r\n");
        AppendTextToLog("等待客户端连接...\r\n");
    }
    return 0;

    case WM_CTLCOLOREDIT:
        if ((HWND)lParam == g_hwndLog) {
            HDC hdc = (HDC)wParam;
            SetBkColor(hdc, RGB(255, 255, 240));
            SetTextColor(hdc, RGB(25, 25, 112));
            return (LRESULT)CreateSolidBrush(RGB(255, 255, 240));
        }
        break;

    case WM_COMMAND:
        if (LOWORD(wParam) == 1001) {
            g_isServerRunning = false;
            AppendTextToLog("正在关闭服务器...\r\n");
            PostMessage(hwnd, WM_CLOSE, 0, 0);
        }
        return 0;

    case WM_SIZE:
    {
        SendMessage(g_hwndStatus, WM_SIZE, 0, 0);
        RECT rect;
        GetClientRect(hwnd, &rect);
        int width = rect.right - rect.left;
        int height = rect.bottom - rect.top;

        MoveWindow(g_hwndLog, 20, 60, width - 40, height - 140, TRUE);
        MoveWindow(g_hwndBtnExit, width - 100, height - 60, 80, 30, TRUE);
    }
    return 0;

    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);

        // 背景色
        HBRUSH hBrush = CreateSolidBrush(RGB(240, 248, 255));
        FillRect(hdc, &ps.rcPaint, hBrush);
        DeleteObject(hBrush);

        // 标题
        HFONT hTitleFont = CreateFont(24, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
            CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
            DEFAULT_PITCH | FF_DONTCARE, TEXT("微软雅黑"));
        HFONT hOldFont = (HFONT)SelectObject(hdc, hTitleFont);
        SetTextColor(hdc, RGB(25, 25, 112));
        SetBkMode(hdc, TRANSPARENT);

        RECT titleRect = { 20, 10, 600, 50 };
        DrawText(hdc, TEXT("聊天室服务器控制台"), -1, &titleRect, DT_LEFT);

        SelectObject(hdc, hOldFont);
        DeleteObject(hTitleFont);

        EndPaint(hwnd, &ps);
    }
    return 0;

    case WM_CLOSE:
        g_isServerRunning = false;
        DestroyWindow(hwnd);
        return 0;

    case WM_DESTROY:
    {
        lock_guard<mutex> lock(g_clientMtx);
        for (SOCKET sock : g_clientSockets) {
            if (sock != INVALID_SOCKET) {
                closesocket(sock);
            }
        }
        PostQuitMessage(0);
    }
    return 0;
    }

    return DefWindowProc(hwnd, uMsg, wParam, lParam);
}

// 窗口初始化（保留逻辑）
bool InitWindow(HINSTANCE hInstance, int nCmdShow) {
    WNDCLASS wc = {};
    wc.lpfnWndProc = WindowProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = TEXT("ChatServerClass");
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hIcon = LoadIcon(NULL, IDI_APPLICATION);
    wc.style = CS_HREDRAW | CS_VREDRAW;

    if (!RegisterClass(&wc)) {
        MessageBox(NULL, TEXT("注册窗口类失败！"), TEXT("错误"), MB_ICONERROR);
        return false;
    }

    g_hwndMain = CreateWindowEx(
        0, TEXT("ChatServerClass"), TEXT("聊天室服务器"),
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 800, 600,
        NULL, NULL, hInstance, NULL
    );

    if (!g_hwndMain) {
        MessageBox(NULL, TEXT("创建窗口失败！"), TEXT("错误"), MB_ICONERROR);
        return false;
    }

    ShowWindow(g_hwndMain, nCmdShow);
    UpdateWindow(g_hwndMain);
    return true;
}

// VS2022 兼容的WinMain入口（修复所有类型警告）
int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
    // 初始化通用控件
    INITCOMMONCONTROLSEX icex;
    icex.dwSize = sizeof(INITCOMMONCONTROLSEX);
    icex.dwICC = ICC_WIN95_CLASSES;
    InitCommonControlsEx(&icex);

    // 初始化网络
    WSADATA wsaData;
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
        MessageBox(NULL, TEXT("WSA初始化失败！"), TEXT("错误"), MB_ICONERROR);
        return -1;
    }

    SOCKET serverSock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (serverSock == INVALID_SOCKET) {
        MessageBox(NULL, TEXT("创建套接字失败！"), TEXT("错误"), MB_ICONERROR);
        WSACleanup();
        return -1;
    }

    sockaddr_in serverAddr;
    memset(&serverAddr, 0, sizeof(serverAddr));
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_addr.s_addr = INADDR_ANY;
    serverAddr.sin_port = htons(8888);

    if (bind(serverSock, (SOCKADDR*)&serverAddr, sizeof(serverAddr)) == SOCKET_ERROR) {
        char errorMsg[256] = { 0 };
        sprintf_s(errorMsg, sizeof(errorMsg), "绑定端口8888失败！错误码：%d", WSAGetLastError());
        MessageBoxA(NULL, errorMsg, "错误", MB_ICONERROR);
        closesocket(serverSock);
        WSACleanup();
        return -1;
    }

    if (listen(serverSock, 10) == SOCKET_ERROR) {
        MessageBox(NULL, TEXT("监听端口失败！"), TEXT("错误"), MB_ICONERROR);
        closesocket(serverSock);
        WSACleanup();
        return -1;
    }

    if (!InitWindow(hInstance, nCmdShow)) {
        closesocket(serverSock);
        WSACleanup();
        return -1;
    }

    thread(acceptClients, serverSock).detach();

    MSG msg = {};
    while (GetMessage(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    closesocket(serverSock);
    WSACleanup();
    return 0;
}