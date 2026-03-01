#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <WinSock2.h>
#include <ws2tcpip.h>
#include <commctrl.h>
#include <thread>
#include <atomic>
#include <string>

// VS2022 链接库声明
#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "comctl32.lib")

// 禁用新版编译器警告
#pragma warning(disable : 4996 26451)

// 按需使用std，避免命名空间污染
using std::atomic;
using std::string;
using std::thread;

// 自定义消息（保留）
#define WM_UPDATE_UI (WM_USER + 100)

// 全局变量（保留原有逻辑）
atomic<bool> g_isConnected(false);
SOCKET g_clientSock = INVALID_SOCKET;

HWND g_hwndMain = NULL;
HWND g_hwndChat = NULL;
HWND g_hwndInput = NULL;
HWND g_hwndSend = NULL;
HWND g_hwndConnect = NULL;
HWND g_hwndServerIP = NULL;
HWND g_hwndStatus = NULL;

// 向聊天框添加文本（修复类型转换）
void AppendTextToChat(const string& text) {
    if (g_hwndChat) {
        int len = static_cast<int>(GetWindowTextLengthA(g_hwndChat));
        SendMessageA(g_hwndChat, EM_SETSEL, (WPARAM)len, (LPARAM)len);
        SendMessageA(g_hwndChat, EM_REPLACESEL, 0, (LPARAM)text.c_str());
        SendMessage(g_hwndChat, EM_LINESCROLL, 0, 1000);
    }
}

// 窗口过程（保留UI逻辑，修复类型警告）
LRESULT CALLBACK WindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
    case WM_CREATE:
    {
        // 聊天显示框
        g_hwndChat = CreateWindowEx(
            WS_EX_CLIENTEDGE, TEXT("EDIT"), TEXT(""),
            WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE |
            ES_AUTOVSCROLL | ES_READONLY | ES_WANTRETURN,
            20, 60, 760, 400, hwnd, NULL, GetModuleHandle(NULL), NULL
        );

        // 消息输入框
        g_hwndInput = CreateWindowEx(
            WS_EX_CLIENTEDGE, TEXT("EDIT"), TEXT(""),
            WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
            20, 470, 660, 30, hwnd, NULL, GetModuleHandle(NULL), NULL
        );

        // 发送按钮
        g_hwndSend = CreateWindow(
            TEXT("BUTTON"), TEXT("发送"),
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
            690, 470, 90, 30, hwnd, (HMENU)1001, GetModuleHandle(NULL), NULL
        );

        // 服务器IP输入框
        g_hwndServerIP = CreateWindowEx(
            WS_EX_CLIENTEDGE, TEXT("EDIT"), TEXT("127.0.0.1"),
            WS_CHILD | WS_VISIBLE | WS_BORDER,
            20, 20, 200, 30, hwnd, NULL, GetModuleHandle(NULL), NULL
        );

        // 连接按钮
        g_hwndConnect = CreateWindow(
            TEXT("BUTTON"), TEXT("连接服务器"),
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
            230, 20, 100, 30, hwnd, (HMENU)1002, GetModuleHandle(NULL), NULL
        );

        // 状态栏
        g_hwndStatus = CreateWindowEx(
            0, STATUSCLASSNAME, TEXT("未连接"),
            WS_CHILD | WS_VISIBLE | SBARS_SIZEGRIP,
            0, 0, 0, 0, hwnd, NULL, GetModuleHandle(NULL), NULL
        );

        // 设置字体
        HFONT hFont = CreateFont(16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
            CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
            DEFAULT_PITCH | FF_DONTCARE, TEXT("宋体"));

        SendMessage(g_hwndChat, WM_SETFONT, (WPARAM)hFont, TRUE);
        SendMessage(g_hwndInput, WM_SETFONT, (WPARAM)hFont, TRUE);
        SendMessage(g_hwndSend, WM_SETFONT, (WPARAM)hFont, TRUE);
        SendMessage(g_hwndServerIP, WM_SETFONT, (WPARAM)hFont, TRUE);
        SendMessage(g_hwndConnect, WM_SETFONT, (WPARAM)hFont, TRUE);

        // 禁用发送按钮
        EnableWindow(g_hwndSend, FALSE);
        EnableWindow(g_hwndInput, FALSE);

        AppendTextToChat("===== 欢迎使用聊天室客户端 =====\r\n");
        AppendTextToChat("请输入服务器IP地址，然后点击\"连接服务器\"\r\n");
    }
    return 0;

    case WM_CTLCOLOREDIT:
    {
        HDC hdc = (HDC)wParam;
        if ((HWND)lParam == g_hwndChat) {
            SetBkColor(hdc, RGB(240, 255, 240));
            SetTextColor(hdc, RGB(0, 0, 139));
            return (LRESULT)CreateSolidBrush(RGB(240, 255, 240));
        }
        else if ((HWND)lParam == g_hwndInput) {
            SetBkColor(hdc, RGB(255, 255, 255));
            SetTextColor(hdc, RGB(0, 0, 0));
            return (LRESULT)CreateSolidBrush(RGB(255, 255, 255));
        }
        else if ((HWND)lParam == g_hwndServerIP) {
            SetBkColor(hdc, RGB(255, 255, 255));
            SetTextColor(hdc, RGB(0, 0, 0));
            return (LRESULT)CreateSolidBrush(RGB(255, 255, 255));
        }
    }
    break;

    case WM_COMMAND:
        if (LOWORD(wParam) == 1001) {
            char buffer[1024] = { 0 };
            GetWindowTextA(g_hwndInput, buffer, sizeof(buffer));

            if (strlen(buffer) > 0 && g_isConnected) {
                send(g_clientSock, buffer, static_cast<int>(strlen(buffer) + 1), 0);

                char msg[2048] = { 0 };
                sprintf_s(msg, sizeof(msg), "[我]：%s\r\n", buffer);
                AppendTextToChat(msg);

                SetWindowTextA(g_hwndInput, "");
                SetFocus(g_hwndInput);
            }
        }
        else if (LOWORD(wParam) == 1002) {
            if (g_isConnected) {
                MessageBox(hwnd, TEXT("已经连接到服务器！"), TEXT("提示"), MB_OK);
                return 0;
            }

            char serverIP[64] = { 0 };
            GetWindowTextA(g_hwndServerIP, serverIP, sizeof(serverIP));

            if (strlen(serverIP) == 0) {
                MessageBox(hwnd, TEXT("请输入服务器IP地址！"), TEXT("错误"), MB_ICONERROR);
                return 0;
            }

            // 线程参数捕获修复，避免悬空指针
            thread([hwnd, ip = string(serverIP)]() {
                WSADATA wsaData;
                if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
                    MessageBox(hwnd, TEXT("网络初始化失败！"), TEXT("错误"), MB_ICONERROR);
                    return;
                }

                g_clientSock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
                if (g_clientSock == INVALID_SOCKET) {
                    MessageBox(hwnd, TEXT("创建套接字失败！"), TEXT("错误"), MB_ICONERROR);
                    WSACleanup();
                    return;
                }

                sockaddr_in serverAddr;
                memset(&serverAddr, 0, sizeof(serverAddr));
                serverAddr.sin_family = AF_INET;
                serverAddr.sin_addr.s_addr = inet_addr(ip.c_str());
                serverAddr.sin_port = htons(8888);

                if (connect(g_clientSock, (SOCKADDR*)&serverAddr, sizeof(serverAddr)) == SOCKET_ERROR) {
                    char errorMsg[256] = { 0 };
                    sprintf_s(errorMsg, sizeof(errorMsg), "连接服务器失败！错误码：%d", WSAGetLastError());
                    MessageBoxA(hwnd, errorMsg, "错误", MB_ICONERROR);
                    closesocket(g_clientSock);
                    WSACleanup();
                    return;
                }

                g_isConnected = true;
                PostMessage(hwnd, WM_UPDATE_UI, 1, 0);

                // 接收线程
                thread recvThread([]() {
                    char buffer[1024] = { 0 };
                    while (g_isConnected) {
                        memset(buffer, 0, sizeof(buffer));
                        int recvLen = recv(g_clientSock, buffer, static_cast<int>(sizeof(buffer) - 1), 0);

                        if (recvLen <= 0) {
                            g_isConnected = false;
                            PostMessage(g_hwndMain, WM_UPDATE_UI, 0, 0);
                            break;
                        }

                        if (strcmp(buffer, "exit") == 0) {
                            g_isConnected = false;
                            PostMessage(g_hwndMain, WM_UPDATE_UI, 0, 0);
                            break;
                        }

                        char msg[2048] = { 0 };
                        sprintf_s(msg, sizeof(msg), "%s\r\n", buffer);
                        AppendTextToChat(msg);
                    }
                    });
                recvThread.detach();

                }).detach();
        }
        return 0;

    case WM_SIZE:
    {
        SendMessage(g_hwndStatus, WM_SIZE, 0, 0);
        RECT rect;
        GetClientRect(hwnd, &rect);
        int width = rect.right - rect.left;
        int height = rect.bottom - rect.top;

        MoveWindow(g_hwndChat, 20, 60, width - 40, height - 180, TRUE);
        MoveWindow(g_hwndInput, 20, height - 100, width - 130, 30, TRUE);
        MoveWindow(g_hwndSend, width - 100, height - 100, 80, 30, TRUE);
        MoveWindow(g_hwndServerIP, 20, 20, 200, 30, TRUE);
        MoveWindow(g_hwndConnect, 230, 20, 100, 30, TRUE);
    }
    return 0;

    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);

        // 背景色
        HBRUSH hBrush = CreateSolidBrush(RGB(255, 250, 240));
        FillRect(hdc, &ps.rcPaint, hBrush);
        DeleteObject(hBrush);

        // 标题
        HFONT hTitleFont = CreateFont(24, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
            CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
            DEFAULT_PITCH | FF_DONTCARE, TEXT("微软雅黑"));
        HFONT hOldFont = (HFONT)SelectObject(hdc, hTitleFont);
        SetTextColor(hdc, RGB(139, 0, 139));
        SetBkMode(hdc, TRANSPARENT);

        RECT titleRect = { 340, 20, 580, 50 };
        DrawText(hdc, TEXT("聊天室客户端"), -1, &titleRect, DT_LEFT | DT_VCENTER);

        SelectObject(hdc, hOldFont);
        DeleteObject(hTitleFont);

        EndPaint(hwnd, &ps);
    }
    return 0;

    case WM_CLOSE:
        if (g_isConnected) {
            char exitMsg[] = "exit";
            send(g_clientSock, exitMsg, static_cast<int>(sizeof(exitMsg)), 0);
            g_isConnected = false;
        }
        DestroyWindow(hwnd);
        return 0;

    case WM_DESTROY:
        g_isConnected = false;
        if (g_clientSock != INVALID_SOCKET) {
            closesocket(g_clientSock);
            WSACleanup();
        }
        PostQuitMessage(0);
        return 0;

    case WM_KEYDOWN:
        if (wParam == VK_RETURN && GetFocus() == g_hwndInput && g_isConnected) {
            PostMessage(hwnd, WM_COMMAND, MAKEWPARAM(1001, 0), 0);
        }
        return 0;

    case WM_UPDATE_UI:
        if (wParam == 1) {
            EnableWindow(g_hwndSend, TRUE);
            EnableWindow(g_hwndInput, TRUE);
            EnableWindow(g_hwndConnect, FALSE);
            EnableWindow(g_hwndServerIP, FALSE);

            SetWindowText(g_hwndStatus, TEXT("已连接到服务器"));
            SetFocus(g_hwndInput);

            AppendTextToChat("=== 已连接到服务器，可以开始聊天 ===\r\n");
        }
        else {
            EnableWindow(g_hwndSend, FALSE);
            EnableWindow(g_hwndInput, FALSE);
            EnableWindow(g_hwndConnect, TRUE);
            EnableWindow(g_hwndServerIP, TRUE);

            SetWindowText(g_hwndStatus, TEXT("连接已断开"));

            AppendTextToChat("=== 与服务器的连接已断开 ===\r\n");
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
    wc.lpszClassName = TEXT("ChatClientClass");
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hIcon = LoadIcon(NULL, IDI_APPLICATION);
    wc.style = CS_HREDRAW | CS_VREDRAW;

    if (!RegisterClass(&wc)) {
        MessageBox(NULL, TEXT("注册窗口类失败！"), TEXT("错误"), MB_ICONERROR);
        return false;
    }

    g_hwndMain = CreateWindowEx(
        0, TEXT("ChatClientClass"), TEXT("聊天室客户端"),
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

// VS2022 兼容的WinMain入口
int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
    INITCOMMONCONTROLSEX icex;
    icex.dwSize = sizeof(INITCOMMONCONTROLSEX);
    icex.dwICC = ICC_WIN95_CLASSES;
    InitCommonControlsEx(&icex);

    if (!InitWindow(hInstance, nCmdShow)) {
        return -1;
    }

    MSG msg = {};
    while (GetMessage(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    return static_cast<int>(msg.wParam);
}