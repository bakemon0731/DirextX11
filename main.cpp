#include <winsock2.h>
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <directxmath.h>
#include <wincodec.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "Player.h"
#include "Enemy.h"
#include "Graphics.h"
#include "NetworkManager.h"
#include "TCPServer.h"
#include "TCPClient.h"
#include "UDPSocket.h"
#include "GameSession.h"
#include "GameState.h"

#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "d3dcompiler.lib")
#pragma comment(lib, "Ws2_32.lib")

using namespace DirectX;

namespace
{
    constexpr UINT SCREEN_WIDTH = 800;
    constexpr UINT SCREEN_HEIGHT = 600;

    constexpr unsigned short TCP_PORT = 27015;
    constexpr unsigned short UDP_PORT = 27016;
    constexpr char HOST_IP[] = "127.0.0.1";

    constexpr float GAME_TIME_LIMIT = 60.0f;
    constexpr float NETWORK_SEND_INTERVAL = 0.05f;
    constexpr float REMOTE_INPUT_TIMEOUT = 0.25f;
    constexpr float PEER_TIMEOUT_SECONDS = 1.5f;

    ID3D11VertexShader* g_pVertexShader = nullptr;
    ID3D11PixelShader* g_pPixelShader = nullptr;
    ID3D11PixelShader* g_pPixelShaderEnemy = nullptr;
    ID3D11PixelShader* g_pPixelShaderMono = nullptr;
    ID3D11InputLayout* g_pVertexLayout = nullptr;
    ID3D11Buffer* g_pVertexBuffer = nullptr;
    ID3D11Buffer* g_pIndexBuffer = nullptr;
    ID3D11ShaderResourceView* g_pTextureRV = nullptr;
    ID3D11ShaderResourceView* g_pTextureEnemyRV = nullptr;
    ID3D11SamplerState* g_pSamplerState = nullptr;

    struct ConstantBufferData
    {
        XMMATRIX mWorld;
        XMMATRIX mView;
        XMMATRIX mProjection;
    };

    struct SimpleVertex
    {
        float x, y, z;
        float nx, ny, nz;
        float tu, tv;
    };

    class ComInitializer
    {
    public:
        ComInitializer() : m_result(CoInitialize(nullptr)) {}

        ~ComInitializer()
        {
            if (SUCCEEDED(m_result))
            {
                CoUninitialize();
            }
        }

        bool IsInitialized() const
        {
            return SUCCEEDED(m_result);
        }

        HRESULT GetResult() const
        {
            return m_result;
        }

    private:
        HRESULT m_result;
    };

    void ReleaseGlobalD3DResources()
    {
        if (g_pSamplerState) { g_pSamplerState->Release(); g_pSamplerState = nullptr; }
        if (g_pTextureEnemyRV) { g_pTextureEnemyRV->Release(); g_pTextureEnemyRV = nullptr; }
        if (g_pTextureRV) { g_pTextureRV->Release(); g_pTextureRV = nullptr; }
        if (g_pIndexBuffer) { g_pIndexBuffer->Release(); g_pIndexBuffer = nullptr; }
        if (g_pVertexBuffer) { g_pVertexBuffer->Release(); g_pVertexBuffer = nullptr; }
        if (g_pVertexLayout) { g_pVertexLayout->Release(); g_pVertexLayout = nullptr; }
        if (g_pVertexShader) { g_pVertexShader->Release(); g_pVertexShader = nullptr; }
        if (g_pPixelShaderMono) { g_pPixelShaderMono->Release(); g_pPixelShaderMono = nullptr; }
        if (g_pPixelShaderEnemy) { g_pPixelShaderEnemy->Release(); g_pPixelShaderEnemy = nullptr; }
        if (g_pPixelShader) { g_pPixelShader->Release(); g_pPixelShader = nullptr; }
    }

    class D3DResourceGuard
    {
    public:
        ~D3DResourceGuard()
        {
            ReleaseGlobalD3DResources();
        }
    };

    LRESULT CALLBACK WndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
    {
        if (message == WM_DESTROY)
        {
            PostQuitMessage(0);
            return 0;
        }

        return DefWindowProcW(hWnd, message, wParam, lParam);
    }

    // 指定した矩形内にGDIテキストを描画
    void RenderTextInRect(
        HWND hWnd,
        const wchar_t* text,
        RECT rect,
        int size,
        COLORREF color)
    {
        HDC hdc = GetDC(hWnd);
        if (!hdc)
        {
            return;
        }

        HFONT hFont = CreateFontW(
            size, 0, 0, 0, FW_BOLD,
            FALSE, FALSE, FALSE,
            SHIFTJIS_CHARSET,
            OUT_DEFAULT_PRECIS,
            CLIP_DEFAULT_PRECIS,
            DEFAULT_QUALITY,
            DEFAULT_PITCH | FF_DONTCARE,
            L"Yu Gothic UI"
        );

        HFONT hOldFont = nullptr;
        if (hFont)
        {
            hOldFont = static_cast<HFONT>(SelectObject(hdc, hFont));
        }

        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, color);
        DrawTextW(hdc, text, -1, &rect, DT_CENTER | DT_NOCLIP | DT_SINGLELINE);

        if (hOldFont)
        {
            SelectObject(hdc, hOldFont);
        }
        if (hFont)
        {
            DeleteObject(hFont);
        }

        ReleaseDC(hWnd, hdc);
    }

    // 画面中央に表示する既存UI用
    void RenderText(
        HWND hWnd,
        const wchar_t* text,
        int top,
        int size,
        COLORREF color)
    {
        RECT rect = {
            0,
            top,
            static_cast<LONG>(SCREEN_WIDTH),
            top + size + 20
        };

        RenderTextInRect(hWnd, text, rect, size, color);
    }

    // 指定した画面X座標を中心にラベルを描画
    void RenderTextAt(
        HWND hWnd,
        const wchar_t* text,
        int centerX,
        int top,
        int size,
        COLORREF color)
    {
        constexpr int LABEL_WIDTH = 190;

        RECT rect = {
            centerX - LABEL_WIDTH / 2,
            top,
            centerX + LABEL_WIDTH / 2,
            top + size + 12
        };

        RenderTextInRect(hWnd, text, rect, size, color);
    }

    // 3Dワールド座標を画面座標へ変換して、オブジェクトの上に名前を表示
    void RenderWorldLabel(
        HWND hWnd,
        const wchar_t* text,
        float worldX,
        float worldY,
        float worldZ,
        const XMMATRIX& viewMatrix,
        const XMMATRIX& projectionMatrix,
        int fontSize,
        COLORREF color)
    {
        XMVECTOR worldPosition = XMVectorSet(
            worldX,
            worldY,
            worldZ,
            1.0f
        );

        XMVECTOR projectedPosition = XMVector3Project(
            worldPosition,
            0.0f,
            0.0f,
            static_cast<float>(SCREEN_WIDTH),
            static_cast<float>(SCREEN_HEIGHT),
            0.0f,
            1.0f,
            projectionMatrix,
            viewMatrix,
            XMMatrixIdentity()
        );

        XMFLOAT3 screenPosition{};
        XMStoreFloat3(&screenPosition, projectedPosition);

        // カメラの外、または画面外にある場合は表示しない
        if (!std::isfinite(screenPosition.x) ||
            !std::isfinite(screenPosition.y) ||
            !std::isfinite(screenPosition.z) ||
            screenPosition.z < 0.0f || screenPosition.z > 1.0f ||
            screenPosition.x < 0.0f || screenPosition.x > SCREEN_WIDTH ||
            screenPosition.y < 0.0f || screenPosition.y > SCREEN_HEIGHT)
        {
            return;
        }

        RenderTextAt(
            hWnd,
            text,
            static_cast<int>(screenPosition.x),
            static_cast<int>(screenPosition.y),
            fontSize,
            color
        );
    }

    std::wstring GetExeDirPath(const wchar_t* fileName)
    {
        wchar_t buffer[MAX_PATH]{};
        GetModuleFileNameW(nullptr, buffer, MAX_PATH);

        std::wstring path(buffer);
        const size_t separator = path.find_last_of(L"\\/");

        if (separator != std::wstring::npos)
        {
            path.resize(separator + 1);
        }
        else
        {
            path.clear();
        }

        return path + fileName;
    }

    bool CompileShader(
        const wchar_t* fileName,
        const char* entry,
        const char* target,
        ID3DBlob** ppBlob)
    {
        ID3DBlob* pError = nullptr;
        std::wstring exePath = GetExeDirPath(fileName);

        HRESULT hr = D3DCompileFromFile(
            exePath.c_str(), nullptr, nullptr,
            entry, target, 0, 0, ppBlob, &pError
        );

        if (FAILED(hr))
        {
            if (pError)
            {
                pError->Release();
                pError = nullptr;
            }

            hr = D3DCompileFromFile(
                fileName, nullptr, nullptr,
                entry, target, 0, 0, ppBlob, &pError
            );
        }

        if (FAILED(hr))
        {
            if (pError)
            {
                OutputDebugStringA("Shader compile error:\n");
                OutputDebugStringA(static_cast<const char*>(pError->GetBufferPointer()));
                MessageBoxW(
                    nullptr,
                    L"シェーダーのコンパイルに失敗しました。\n詳細はVisual Studioの出力ウィンドウを確認してください。",
                    L"シェーダーコンパイルエラー",
                    MB_OK | MB_ICONERROR
                );
                pError->Release();
            }
            else
            {
                std::wstring message =
                    L"Shader.hlsl が見つかりません。\n次のフォルダを確認してください:\n" + exePath;
                MessageBoxW(nullptr, message.c_str(), L"シェーダーエラー", MB_OK | MB_ICONERROR);
            }

            return false;
        }

        if (pError)
        {
            pError->Release();
        }

        return true;
    }

    bool LoadTextureFromFile(
        ID3D11Device* pDevice,
        const wchar_t* filename,
        ID3D11ShaderResourceView** ppTextureView)
    {
        if (!pDevice || !ppTextureView)
        {
            return false;
        }

        IWICImagingFactory* pFactory = nullptr;
        HRESULT hr = CoCreateInstance(
            CLSID_WICImagingFactory,
            nullptr,
            CLSCTX_INPROC_SERVER,
            IID_PPV_ARGS(&pFactory)
        );

        if (FAILED(hr))
        {
            return false;
        }

        std::wstring fullPath = GetExeDirPath(filename);

        IWICBitmapDecoder* pDecoder = nullptr;
        hr = pFactory->CreateDecoderFromFilename(
            fullPath.c_str(), nullptr, GENERIC_READ,
            WICDecodeMetadataCacheOnLoad, &pDecoder
        );

        if (FAILED(hr))
        {
            hr = pFactory->CreateDecoderFromFilename(
                filename, nullptr, GENERIC_READ,
                WICDecodeMetadataCacheOnLoad, &pDecoder
            );
        }

        if (FAILED(hr))
        {
            pFactory->Release();
            return false;
        }

        IWICBitmapFrameDecode* pFrame = nullptr;
        hr = pDecoder->GetFrame(0, &pFrame);
        if (FAILED(hr))
        {
            pDecoder->Release();
            pFactory->Release();
            return false;
        }

        IWICFormatConverter* pConverter = nullptr;
        hr = pFactory->CreateFormatConverter(&pConverter);
        if (FAILED(hr))
        {
            pFrame->Release();
            pDecoder->Release();
            pFactory->Release();
            return false;
        }

        hr = pConverter->Initialize(
            pFrame,
            GUID_WICPixelFormat32bppPBGRA,
            WICBitmapDitherTypeNone,
            nullptr,
            0.0f,
            WICBitmapPaletteTypeMedianCut
        );

        if (FAILED(hr))
        {
            pConverter->Release();
            pFrame->Release();
            pDecoder->Release();
            pFactory->Release();
            return false;
        }

        UINT width = 0;
        UINT height = 0;
        hr = pConverter->GetSize(&width, &height);

        if (FAILED(hr) || width == 0 || height == 0)
        {
            pConverter->Release();
            pFrame->Release();
            pDecoder->Release();
            pFactory->Release();
            return false;
        }

        std::vector<BYTE> pixels(static_cast<size_t>(width) * height * 4);
        hr = pConverter->CopyPixels(
            nullptr,
            width * 4,
            static_cast<UINT>(pixels.size()),
            pixels.data()
        );

        if (FAILED(hr))
        {
            pConverter->Release();
            pFrame->Release();
            pDecoder->Release();
            pFactory->Release();
            return false;
        }

        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = width;
        desc.Height = height;
        desc.MipLevels = 1;
        desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

        D3D11_SUBRESOURCE_DATA subResource{};
        subResource.pSysMem = pixels.data();
        subResource.SysMemPitch = width * 4;

        ID3D11Texture2D* pTexture = nullptr;
        hr = pDevice->CreateTexture2D(&desc, &subResource, &pTexture);

        if (SUCCEEDED(hr))
        {
            hr = pDevice->CreateShaderResourceView(
                pTexture,
                nullptr,
                ppTextureView
            );
            pTexture->Release();
        }

        pConverter->Release();
        pFrame->Release();
        pDecoder->Release();
        pFactory->Release();

        return SUCCEEDED(hr);
    }

    bool IsNewerSequence(uint32_t candidate, uint32_t current)
    {
        // uint32_tの折り返しにも対応する比較
        return static_cast<int32_t>(candidate - current) > 0;
    }

    bool IsTerminalPhase(GamePhase phase)
    {
        return phase == GamePhase::PlayerAwon ||
            phase == GamePhase::PlayerBWon ||
            phase == GamePhase::Draw ||
            phase == GamePhase::TimeUp;
    }
}

int WINAPI WinMain(
    _In_ HINSTANCE hInstance,
    _In_opt_ HINSTANCE hPrevInstance,
    _In_ LPSTR lpCmdLine,
    _In_ int nCmdShow)
{
    (void)hPrevInstance;
    (void)lpCmdLine;

    ComInitializer comInitializer;
    if (!comInitializer.IsInitialized())
    {
        MessageBoxW(
            nullptr,
            L"COMの初期化に失敗しました。",
            L"初期化エラー",
            MB_OK | MB_ICONERROR
        );
        return 0;
    }

    D3DResourceGuard d3dResourceGuard;

    NetworkManager networkManager;
    TCPServer tcpServer;
    TCPClient tcpClient;
    UDPSocket udpSocket;

    // ----------------------------------------------------
    // Winsock初期化
    // ----------------------------------------------------
    if (!networkManager.Initialize())
    {
        wchar_t message[128]{};
        swprintf_s(
            message,
            L"Winsockの初期化に失敗しました。エラーコード: %d",
            networkManager.GetLastErrorCode()
        );

        MessageBoxW(nullptr, message, L"ネットワークエラー", MB_OK | MB_ICONERROR);
        return 0;
    }

    // ----------------------------------------------------
    // ホスト / クライアント選択
    // ----------------------------------------------------
    const int role = MessageBoxW(
        nullptr,
        L"ホストとして起動しますか？\n\n"
        L"はい：ホスト\n"
        L"いいえ：クライアント\n"
        L"キャンセル：終了",
        L"エネミーチェイス - 接続設定",
        MB_YESNOCANCEL | MB_ICONQUESTION
    );

    if (role == IDCANCEL)
    {
        return 0;
    }

    const bool isHost = (role == IDYES);

    // ----------------------------------------------------
    // TCP接続テスト（既存のTCP実装を維持）
    // ----------------------------------------------------
    if (isHost)
    {
        if (!tcpServer.Start(TCP_PORT))
        {
            wchar_t message[128]{};
            swprintf_s(
                message,
                L"サーバーの起動に失敗しました。エラーコード: %d",
                tcpServer.GetLastErrorCode()
            );
            MessageBoxW(nullptr, message, L"TCPエラー", MB_OK | MB_ICONERROR);
            return 0;
        }

        MessageBoxW(
            nullptr,
            L"TCPサーバーを起動しました。\nクライアントの接続を待っています。",
            L"TCPサーバー",
            MB_OK | MB_ICONINFORMATION
        );

        if (!tcpServer.AcceptClient())
        {
            wchar_t message[128]{};
            swprintf_s(
                message,
                L"クライアントの接続受付に失敗しました。エラーコード: %d",
                tcpServer.GetLastErrorCode()
            );
            MessageBoxW(nullptr, message, L"TCPエラー", MB_OK | MB_ICONERROR);
            return 0;
        }

        MessageBoxW(
            nullptr,
            L"クライアントとのTCP接続に成功しました。",
            L"TCPサーバー",
            MB_OK | MB_ICONINFORMATION
        );

        std::string receivedMessage;
        if (!tcpServer.ReceiveMessage(receivedMessage))
        {
            wchar_t message[128]{};
            swprintf_s(
                message,
                L"TCPメッセージの受信に失敗しました。エラーコード: %d",
                tcpServer.GetLastErrorCode()
            );
            MessageBoxW(nullptr, message, L"TCPエラー", MB_OK | MB_ICONERROR);
            return 0;
        }

        MessageBoxW(
            nullptr,
            L"クライアントから接続確認メッセージを受信しました。",
            L"TCP通信確認",
            MB_OK | MB_ICONINFORMATION
        );

        if (!tcpServer.SendMessageW("Hello Client!"))
        {
            wchar_t message[128]{};
            swprintf_s(
                message,
                L"TCPメッセージの送信に失敗しました。エラーコード: %d",
                tcpServer.GetLastErrorCode()
            );
            MessageBoxW(nullptr, message, L"TCPエラー", MB_OK | MB_ICONERROR);
            return 0;
        }
    }
    else
    {
        if (!tcpClient.Connect(HOST_IP, TCP_PORT))
        {
            wchar_t message[128]{};
            swprintf_s(
                message,
                L"ホストへの接続に失敗しました。エラーコード: %d",
                tcpClient.GetLastErrorCode()
            );
            MessageBoxW(nullptr, message, L"TCPエラー", MB_OK | MB_ICONERROR);
            return 0;
        }

        MessageBoxW(
            nullptr,
            L"ホストとのTCP接続に成功しました。",
            L"TCPクライアント",
            MB_OK | MB_ICONINFORMATION
        );

        if (!tcpClient.SendMessageW("Hello Server!"))
        {
            wchar_t message[128]{};
            swprintf_s(
                message,
                L"TCPメッセージの送信に失敗しました。エラーコード: %d",
                tcpClient.GetLastErrorCode()
            );
            MessageBoxW(nullptr, message, L"TCPエラー", MB_OK | MB_ICONERROR);
            return 0;
        }

        std::string receivedMessage;
        if (!tcpClient.ReceiveMessage(receivedMessage))
        {
            wchar_t message[128]{};
            swprintf_s(
                message,
                L"TCPメッセージの受信に失敗しました。エラーコード: %d",
                tcpClient.GetLastErrorCode()
            );
            MessageBoxW(nullptr, message, L"TCPエラー", MB_OK | MB_ICONERROR);
            return 0;
        }

        MessageBoxW(
            nullptr,
            L"ホストから接続確認メッセージを受信しました。",
            L"TCP通信確認",
            MB_OK | MB_ICONINFORMATION
        );
    }

    // ----------------------------------------------------
    // UDP初期化
    // ----------------------------------------------------
    if (!udpSocket.Open())
    {
        wchar_t message[128]{};
        swprintf_s(
            message,
            L"UDPソケットを開けませんでした。エラーコード: %d",
            udpSocket.GetLastErrorCode()
        );
        MessageBoxW(nullptr, message, L"UDPエラー", MB_OK | MB_ICONERROR);
        return 0;
    }

    if (isHost && !udpSocket.Bind(UDP_PORT))
    {
        wchar_t message[128]{};
        swprintf_s(
            message,
            L"UDPポートの設定に失敗しました。エラーコード: %d",
            udpSocket.GetLastErrorCode()
        );
        MessageBoxW(nullptr, message, L"UDPエラー", MB_OK | MB_ICONERROR);
        return 0;
    }

    if (!udpSocket.SetNonBlocking(true))
    {
        wchar_t message[128]{};
        swprintf_s(
            message,
            L"UDPのノンブロッキング設定に失敗しました。エラーコード: %d",
            udpSocket.GetLastErrorCode()
        );
        MessageBoxW(nullptr, message, L"UDPエラー", MB_OK | MB_ICONERROR);
        return 0;
    }

    // ----------------------------------------------------
    // Unicode版ウィンドウ作成
    // ----------------------------------------------------
    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(WNDCLASSEXW);
    windowClass.style = CS_HREDRAW | CS_VREDRAW;
    windowClass.lpfnWndProc = WndProc;
    windowClass.hInstance = hInstance;
    windowClass.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    windowClass.hbrBackground = reinterpret_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    windowClass.lpszClassName = L"DX11Class";

    if (!RegisterClassExW(&windowClass))
    {
        const DWORD errorCode = GetLastError();
        if (errorCode != ERROR_CLASS_ALREADY_EXISTS)
        {
            wchar_t message[128]{};
            swprintf_s(message, L"ウィンドウクラスの登録に失敗しました。エラーコード: %lu", errorCode);
            MessageBoxW(nullptr, message, L"ウィンドウエラー", MB_OK | MB_ICONERROR);
            return 0;
        }
    }

    RECT windowRect{ 0, 0, static_cast<LONG>(SCREEN_WIDTH), static_cast<LONG>(SCREEN_HEIGHT) };
    AdjustWindowRect(&windowRect, WS_OVERLAPPEDWINDOW, FALSE);

    HWND hWnd = CreateWindowExW(
        0,
        L"DX11Class",
        L"エネミーチェイス - ホスト",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        windowRect.right - windowRect.left,
        windowRect.bottom - windowRect.top,
        nullptr,
        nullptr,
        hInstance,
        nullptr
    );

    if (!hWnd)
    {
        wchar_t message[128]{};
        swprintf_s(message, L"ウィンドウの作成に失敗しました。エラーコード: %lu", GetLastError());
        MessageBoxW(nullptr, message, L"ウィンドウエラー", MB_OK | MB_ICONERROR);
        return 0;
    }

    SetWindowTextW(
        hWnd,
        isHost
        ? L"エネミーチェイス - ホスト（プレイヤーA）"
        : L"エネミーチェイス - クライアント（プレイヤーB）"
    );
    ShowWindow(hWnd, nCmdShow);
    UpdateWindow(hWnd);

    // ----------------------------------------------------
    // DirectX 11初期化
    // ----------------------------------------------------
    Graphics graphics;
    if (!graphics.Initialize(hWnd, SCREEN_WIDTH, SCREEN_HEIGHT))
    {
        MessageBoxW(nullptr, L"グラフィックスの初期化に失敗しました。", L"DirectXエラー", MB_OK | MB_ICONERROR);
        return 0;
    }

    ID3D11Device* device = graphics.GetDevice();
    ID3D11DeviceContext* context = graphics.GetContext();

    // 頂点シェーダー
    ID3DBlob* pVSBlob = nullptr;
    if (!CompileShader(L"Shader.hlsl", "VS", "vs_4_0", &pVSBlob))
    {
        return 0;
    }

    HRESULT hr = device->CreateVertexShader(
        pVSBlob->GetBufferPointer(),
        pVSBlob->GetBufferSize(),
        nullptr,
        &g_pVertexShader
    );

    if (FAILED(hr))
    {
        MessageBoxW(nullptr, L"頂点シェーダーの作成に失敗しました。", L"DirectXエラー", MB_OK | MB_ICONERROR);
        pVSBlob->Release();
        return 0;
    }

    D3D11_INPUT_ELEMENT_DESC layout[] =
    {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0,  D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,    0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0 }
    };

    hr = device->CreateInputLayout(
        layout,
        static_cast<UINT>(_countof(layout)),
        pVSBlob->GetBufferPointer(),
        pVSBlob->GetBufferSize(),
        &g_pVertexLayout
    );
    pVSBlob->Release();

    if (FAILED(hr))
    {
        MessageBoxW(nullptr, L"入力レイアウトの作成に失敗しました。", L"DirectXエラー", MB_OK | MB_ICONERROR);
        return 0;
    }

    // プレイヤー用ピクセルシェーダー
    ID3DBlob* pPSBlob = nullptr;
    if (!CompileShader(L"Shader.hlsl", "PS", "ps_4_0", &pPSBlob))
    {
        return 0;
    }

    hr = device->CreatePixelShader(
        pPSBlob->GetBufferPointer(),
        pPSBlob->GetBufferSize(),
        nullptr,
        &g_pPixelShader
    );
    pPSBlob->Release();

    if (FAILED(hr))
    {
        MessageBoxW(nullptr, L"ピクセルシェーダーの作成に失敗しました。", L"DirectXエラー", MB_OK | MB_ICONERROR);
        return 0;
    }

    // 敵用ピクセルシェーダー
    ID3DBlob* pPSEnemyBlob = nullptr;
    if (!CompileShader(L"Shader.hlsl", "PS_Enemy", "ps_4_0", &pPSEnemyBlob))
    {
        return 0;
    }

    hr = device->CreatePixelShader(
        pPSEnemyBlob->GetBufferPointer(),
        pPSEnemyBlob->GetBufferSize(),
        nullptr,
        &g_pPixelShaderEnemy
    );
    pPSEnemyBlob->Release();

    if (FAILED(hr))
    {
        MessageBoxW(nullptr, L"敵用ピクセルシェーダーの作成に失敗しました。", L"DirectXエラー", MB_OK | MB_ICONERROR);
        return 0;
    }

    // モノクロ用ピクセルシェーダー
    ID3DBlob* pPSMonoBlob = nullptr;
    if (!CompileShader(L"Shader.hlsl", "PS_Monochrome", "ps_4_0", &pPSMonoBlob))
    {
        return 0;
    }

    hr = device->CreatePixelShader(
        pPSMonoBlob->GetBufferPointer(),
        pPSMonoBlob->GetBufferSize(),
        nullptr,
        &g_pPixelShaderMono
    );
    pPSMonoBlob->Release();

    if (FAILED(hr))
    {
        MessageBoxW(nullptr, L"モノクロ用ピクセルシェーダーの作成に失敗しました。", L"DirectXエラー", MB_OK | MB_ICONERROR);
        return 0;
    }

    // ----------------------------------------------------
    // 立方体の頂点・インデックス
    // ----------------------------------------------------
    SimpleVertex vertices[] =
    {
        { -0.5f,  0.5f, -0.5f,  0.0f,  0.0f, -1.0f,  0.0f, 0.0f }, {  0.5f,  0.5f, -0.5f,  0.0f,  0.0f, -1.0f,  1.0f, 0.0f }, { -0.5f, -0.5f, -0.5f,  0.0f,  0.0f, -1.0f,  0.0f, 1.0f }, {  0.5f, -0.5f, -0.5f,  0.0f,  0.0f, -1.0f,  1.0f, 1.0f },
        {  0.5f,  0.5f,  0.5f,  0.0f,  0.0f,  1.0f,  0.0f, 0.0f }, { -0.5f,  0.5f,  0.5f,  0.0f,  0.0f,  1.0f,  1.0f, 0.0f }, {  0.5f, -0.5f,  0.5f,  0.0f,  0.0f,  1.0f,  0.0f, 1.0f }, { -0.5f, -0.5f,  0.5f,  0.0f,  0.0f,  1.0f,  1.0f, 1.0f },
        { -0.5f,  0.5f,  0.5f, -1.0f,  0.0f,  0.0f,  0.0f, 0.0f }, { -0.5f,  0.5f, -0.5f, -1.0f,  0.0f,  0.0f,  1.0f, 0.0f }, { -0.5f, -0.5f,  0.5f, -1.0f,  0.0f,  0.0f,  0.0f, 1.0f }, { -0.5f, -0.5f, -0.5f, -1.0f,  0.0f,  0.0f,  1.0f, 1.0f },
        {  0.5f,  0.5f, -0.5f,  1.0f,  0.0f,  0.0f,  0.0f, 0.0f }, {  0.5f,  0.5f,  0.5f,  1.0f,  0.0f,  0.0f,  1.0f, 0.0f }, {  0.5f, -0.5f, -0.5f,  1.0f,  0.0f,  0.0f,  0.0f, 1.0f }, {  0.5f, -0.5f,  0.5f,  1.0f,  0.0f,  0.0f,  1.0f, 1.0f },
        { -0.5f,  0.5f,  0.5f,  0.0f,  1.0f,  0.0f,  0.0f, 0.0f }, {  0.5f,  0.5f,  0.5f,  0.0f,  1.0f,  0.0f,  1.0f, 0.0f }, { -0.5f,  0.5f, -0.5f,  0.0f,  1.0f,  0.0f,  0.0f, 1.0f }, {  0.5f,  0.5f, -0.5f,  0.0f,  1.0f,  0.0f,  1.0f, 1.0f },
        { -0.5f, -0.5f, -0.5f,  0.0f, -1.0f,  0.0f,  0.0f, 0.0f }, {  0.5f, -0.5f, -0.5f,  0.0f, -1.0f,  0.0f,  1.0f, 0.0f }, { -0.5f, -0.5f,  0.5f,  0.0f, -1.0f,  0.0f,  0.0f, 1.0f }, {  0.5f, -0.5f,  0.5f,  0.0f, -1.0f,  0.0f,  1.0f, 1.0f }
    };

    D3D11_BUFFER_DESC vertexBufferDesc{};
    vertexBufferDesc.Usage = D3D11_USAGE_DEFAULT;
    vertexBufferDesc.ByteWidth = sizeof(vertices);
    vertexBufferDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;

    D3D11_SUBRESOURCE_DATA vertexData{};
    vertexData.pSysMem = vertices;

    hr = device->CreateBuffer(&vertexBufferDesc, &vertexData, &g_pVertexBuffer);
    if (FAILED(hr))
    {
        MessageBoxW(nullptr, L"頂点バッファの作成に失敗しました。", L"DirectXエラー", MB_OK | MB_ICONERROR);
        return 0;
    }

    WORD indices[] =
    {
        0, 1, 2,   2, 1, 3,   4, 5, 6,   6, 5, 7,   8, 9, 10,  10, 9, 11,
        12, 13, 14, 14, 13, 15, 16, 17, 18, 18, 17, 19, 20, 21, 22, 22, 21, 23
    };

    D3D11_BUFFER_DESC indexBufferDesc{};
    indexBufferDesc.Usage = D3D11_USAGE_DEFAULT;
    indexBufferDesc.ByteWidth = sizeof(indices);
    indexBufferDesc.BindFlags = D3D11_BIND_INDEX_BUFFER;

    D3D11_SUBRESOURCE_DATA indexData{};
    indexData.pSysMem = indices;

    hr = device->CreateBuffer(&indexBufferDesc, &indexData, &g_pIndexBuffer);
    if (FAILED(hr))
    {
        MessageBoxW(nullptr, L"インデックスバッファの作成に失敗しました。", L"DirectXエラー", MB_OK | MB_ICONERROR);
        return 0;
    }

    // ----------------------------------------------------
    // テクスチャとサンプラー
    // ----------------------------------------------------
    if (!LoadTextureFromFile(device, L"texture.png", &g_pTextureRV))
    {
        MessageBoxW(nullptr, L"texture.png の読み込みに失敗しました。EXEと同じフォルダを確認してください。", L"テクスチャエラー", MB_OK | MB_ICONERROR);
        return 0;
    }

    if (!LoadTextureFromFile(device, L"texture_enemy.png", &g_pTextureEnemyRV))
    {
        MessageBoxW(nullptr, L"texture_enemy.png の読み込みに失敗しました。EXEと同じフォルダを確認してください。", L"テクスチャエラー", MB_OK | MB_ICONERROR);
        return 0;
    }

    D3D11_SAMPLER_DESC samplerDesc{};
    samplerDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    samplerDesc.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
    samplerDesc.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
    samplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;

    hr = device->CreateSamplerState(&samplerDesc, &g_pSamplerState);
    if (FAILED(hr))
    {
        MessageBoxW(nullptr, L"サンプラーステートの作成に失敗しました。", L"DirectXエラー", MB_OK | MB_ICONERROR);
        return 0;
    }

    // ----------------------------------------------------
    // ゲームオブジェクト・セッションの初期化
    // ----------------------------------------------------
    GameSession gameSession;
    gameSession.Reset(GAME_TIME_LIMIT);

    std::unique_ptr<Player> player = std::make_unique<Player>();
    std::unique_ptr<Player> remotePlayer = std::make_unique<Player>();
    std::unique_ptr<Enemy> enemy = std::make_unique<Enemy>();

    // Player A（ホスト）は左、Player B（クライアント）は右
    const float localStartX = isHost ? -2.0f : 2.0f;
    const float remoteStartX = isHost ? 2.0f : -2.0f;

    player->SetPosition(localStartX, 0.0f);
    remotePlayer->SetPosition(remoteStartX, 0.0f);

    // ゲーム状態の表示用キャッシュ
    GamePhase currentPhase = GamePhase::Waiting;
    float displayedRemainingTime = GAME_TIME_LIMIT;
    int displayedWinnerId = 0;

    // クライアントがホストから最初のSTATEを受信したか
    bool hasServerSnapshot = false;

    // ホストがクライアントのUDP送信元を記録したか
    sockaddr_in remoteAddress{};
    bool hasRemoteAddress = false;

    // クライアントから受信した入力
    unsigned int remoteInputMask = 0;
    uint32_t lastInputSequence = 0;
    bool hasInputSequence = false;
    float remoteInputAge = REMOTE_INPUT_TIMEOUT + 1.0f;

    // 通信相手から最後に有効なパケットを受信してからの経過時間
    float remotePacketAge = 0.0f;
    float serverStateAge = 0.0f;

    // ホスト側の接続状態
    bool clientDisconnected = false;

    // クライアント側の接続状態
    bool hostConnectionLost = false;

    // ホストが送信するSTATEの通し番号
    uint32_t outgoingStateSequence = 0;
    uint32_t lastServerStateSequence = 0;
    bool hasServerStateSequence = false;

    // UDP送信タイマー
    float networkSendTimer = 0.0f;

    // ----------------------------------------------------
    // メインループ
    // ----------------------------------------------------
    LARGE_INTEGER frequency{};
    LARGE_INTEGER previousTime{};
    QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&previousTime);

    MSG msg{};

    while (msg.message != WM_QUIT)
    {
        if (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
            continue;
        }

        LARGE_INTEGER currentTime{};
        QueryPerformanceCounter(&currentTime);

        float deltaTime = static_cast<float>(
            static_cast<double>(currentTime.QuadPart - previousTime.QuadPart) /
            static_cast<double>(frequency.QuadPart)
            );
        previousTime = currentTime;
        deltaTime = std::clamp(deltaTime, 0.0f, 0.1f);

        const float animationTimeStep = deltaTime;
        static float animationTime = 0.0f;
        animationTime += animationTimeStep * 0.5f;

        networkSendTimer += deltaTime;

        // ====================================================
        // 1. 接続相手からのパケット受信タイムアウトを更新
        // ====================================================
        if (isHost)
        {
            if (hasRemoteAddress)
            {
                remotePacketAge += deltaTime;
            }

            // 入力タイムアウト：操作が途切れたら入力だけを解除
            remoteInputAge += deltaTime;
            if (remoteInputAge > REMOTE_INPUT_TIMEOUT)
            {
                remoteInputMask = 0;
            }

            // 接続タイムアウト：一定時間パケットがなければ切断と判断
            if (hasRemoteAddress &&
                remotePacketAge > PEER_TIMEOUT_SECONDS)
            {
                hasRemoteAddress = false;
                remoteAddress = sockaddr_in{};
                remotePacketAge = 0.0f;

                // 古い入力・シーケンス情報を破棄
                remoteInputMask = 0;
                remoteInputAge = REMOTE_INPUT_TIMEOUT + 1.0f;
                hasInputSequence = false;

                clientDisconnected = true;

                // 対戦を安全な待機状態へ戻す
                player->SetPosition(localStartX, 0.0f);
                remotePlayer->SetPosition(remoteStartX, 0.0f);
                enemy = std::make_unique<Enemy>();
                gameSession.Reset(GAME_TIME_LIMIT);

                currentPhase = GamePhase::Waiting;
                displayedRemainingTime = GAME_TIME_LIMIT;
                displayedWinnerId = 0;

                OutputDebugStringA("Network: Client disconnected (heartbeat timeout).\n");
            }
        }
        else if (hasServerSnapshot)
        {
            serverStateAge += deltaTime;

            // ホストからSTATEが一定時間届かなければ接続喪失
            if (serverStateAge > PEER_TIMEOUT_SECONDS)
            {
                hostConnectionLost = true;
            }
        }

        // ====================================================
        // 2. クライアント：入力情報を送信
        // ====================================================
        if (!isHost && networkSendTimer >= NETWORK_SEND_INTERVAL)
        {
            unsigned int inputMask = 0;

            if (!hostConnectionLost &&
                currentPhase == GamePhase::Playing &&
                GetForegroundWindow() == hWnd)
            {
                inputMask = player->GetInputMask(true);
            }

            char packetBuffer[64]{};
            const int written = std::snprintf(
                packetBuffer,
                sizeof(packetBuffer),
                "INPUT,%u,%u",
                static_cast<unsigned int>(lastInputSequence + 1),
                inputMask
            );

            if (written > 0 && written < static_cast<int>(sizeof(packetBuffer)))
            {
                if (udpSocket.SendTo(
                    std::string(packetBuffer, static_cast<size_t>(written)),
                    HOST_IP,
                    UDP_PORT))
                {
                    ++lastInputSequence;
                }
                else
                {
                    OutputDebugStringA("UDP: INPUT send failed.\n");
                }
            }
        }

        // ====================================================
        // 3. UDP受信
        // ====================================================
        while (true)
        {
            std::string receivedPacket;
            sockaddr_in senderAddress{};
            bool hasPacket = false;

            if (!udpSocket.TryReceiveFrom(receivedPacket, senderAddress, hasPacket))
            {
                OutputDebugStringA("UDP: Receive failed.\n");
                break;
            }

            if (!hasPacket)
            {
                break;
            }

            // ------------------------------------------------
            // ホスト：クライアントからINPUTを受信
            // ------------------------------------------------
            if (isHost)
            {
                unsigned int receivedSequence = 0;
                unsigned int receivedInputMask = 0;

                const int parsed = sscanf_s(
                    receivedPacket.c_str(),
                    "INPUT,%u,%u",
                    &receivedSequence,
                    &receivedInputMask
                );

                if (parsed != 2)
                {
                    continue;
                }

                // 未定義の入力ビットを拒否
                if ((receivedInputMask & ~0x0Fu) != 0)
                {
                    continue;
                }

                // 最初に届いた正しいクライアントを登録
                if (!hasRemoteAddress)
                {
                    remoteAddress = senderAddress;
                    hasRemoteAddress = true;
                }

                // 登録済みクライアント以外は拒否
                if (senderAddress.sin_addr.s_addr != remoteAddress.sin_addr.s_addr ||
                    senderAddress.sin_port != remoteAddress.sin_port)
                {
                    continue;
                }

                if (!hasInputSequence || IsNewerSequence(receivedSequence, lastInputSequence))
                {
                    remoteInputMask = receivedInputMask;
                    remoteInputAge = 0.0f;
                    remotePacketAge = 0.0f;
                    lastInputSequence = receivedSequence;
                    hasInputSequence = true;

                    clientDisconnected = false;
                }
            }
            // ------------------------------------------------
            // クライアント：ホストからSTATEを受信
            // ------------------------------------------------
            else
            {
                // 今回はlocalhostテスト。ホストのIPとUDPポートを確認
                if (senderAddress.sin_addr.s_addr != htonl(INADDR_LOOPBACK) ||
                    senderAddress.sin_port != htons(UDP_PORT))
                {
                    continue;
                }

                unsigned int receivedSequence = 0;
                int receivedPhase = 0;
                float receivedRemainingTime = 0.0f;
                int receivedWinner = 0;
                int receivedEnemyAlive = 0;

                float playerAX = 0.0f;
                float playerAY = 0.0f;
                float playerBX = 0.0f;
                float playerBY = 0.0f;
                float enemyX = 0.0f;
                float enemyY = 0.0f;

                const int parsed = sscanf_s(
                    receivedPacket.c_str(),
                    "STATE,%u,%d,%f,%d,%d,%f,%f,%f,%f,%f,%f",
                    &receivedSequence,
                    &receivedPhase,
                    &receivedRemainingTime,
                    &receivedWinner,
                    &receivedEnemyAlive,
                    &playerAX,
                    &playerAY,
                    &playerBX,
                    &playerBY,
                    &enemyX,
                    &enemyY
                );

                if (parsed != 11)
                {
                    continue;
                }

                if (receivedPhase < static_cast<int>(GamePhase::Waiting) ||
                    receivedPhase > static_cast<int>(GamePhase::TimeUp) ||
                    receivedWinner < 0 || receivedWinner > 2 ||
                    (receivedEnemyAlive != 0 && receivedEnemyAlive != 1))
                {
                    continue;
                }

                if (!std::isfinite(receivedRemainingTime) ||
                    !std::isfinite(playerAX) || !std::isfinite(playerAY) ||
                    !std::isfinite(playerBX) || !std::isfinite(playerBY) ||
                    !std::isfinite(enemyX) || !std::isfinite(enemyY))
                {
                    continue;
                }

                if (receivedRemainingTime < 0.0f ||
                    receivedRemainingTime > GAME_TIME_LIMIT)
                {
                    continue;
                }

                if (hasServerStateSequence &&
                    !IsNewerSequence(receivedSequence, lastServerStateSequence))
                {
                    continue;
                }

                lastServerStateSequence = receivedSequence;
                hasServerStateSequence = true;

                // 正常なSTATEを受信できたので接続状態を回復
                serverStateAge = 0.0f;
                hostConnectionLost = false;

                currentPhase = static_cast<GamePhase>(receivedPhase);
                displayedRemainingTime = receivedRemainingTime;
                displayedWinnerId = receivedWinner;

                // クライアントのLocalPlayerはPlayer B、RemotePlayerはPlayer A
                if (!hasServerSnapshot)
                {
                    remotePlayer->SetPosition(playerAX, playerAY);
                    player->SetPosition(playerBX, playerBY);
                    hasServerSnapshot = true;
                }
                else
                {
                    remotePlayer->SetTargetPosition(
                        playerAX,
                        playerAY,
                        NETWORK_SEND_INTERVAL
                    );

                    player->SetTargetPosition(
                        playerBX,
                        playerBY,
                        NETWORK_SEND_INTERVAL
                    );
                }

                enemy->SetPosition(enemyX, enemyY);
                enemy->SetAlive(receivedEnemyAlive != 0);
            }
        }

        // ====================================================
        // 4. ホスト：ゲームシミュレーションを実行
        // ====================================================
        if (isHost)
        {
            GamePhase phase = gameSession.GetState().phase;

            // ホストだけがゲームを開始できる
            if (phase == GamePhase::Waiting &&
                hasRemoteAddress &&
                GetForegroundWindow() == hWnd &&
                (GetAsyncKeyState(VK_RETURN) & 0x8000))
            {
                gameSession.Start(GAME_TIME_LIMIT);
                phase = GamePhase::Playing;
            }

            if (phase == GamePhase::Playing)
            {
                // Player A：ホスト自身の入力
                player->Update(
                    deltaTime,
                    GetForegroundWindow() == hWnd
                );

                // Player B：クライアントから届いた入力
                remotePlayer->UpdateFromInput(
                    deltaTime,
                    remoteInputMask
                );

                // Player AとPlayer Bの両方の位置を敵AIに渡す
                enemy->Update(
                    deltaTime,

                    // Player A（ホスト）
                    player->GetPosX(),
                    player->GetPosY(),

                    // Player B（クライアント）
                    remotePlayer->GetPosX(),
                    remotePlayer->GetPosY()
                );
            }

            // ホストがゲーム状態・衝突・タイマーを更新
            gameSession.Update(
                deltaTime,
                *player,
                *remotePlayer,
                *enemy
            );

            // 終了後のリトライはホストだけが実行
            const GamePhase updatedPhase = gameSession.GetState().phase;
            if (IsTerminalPhase(updatedPhase) &&
                GetForegroundWindow() == hWnd &&
                (GetAsyncKeyState(VK_SPACE) & 0x8000))
            {
                player->SetPosition(localStartX, 0.0f);
                remotePlayer->SetPosition(remoteStartX, 0.0f);
                enemy = std::make_unique<Enemy>();

                remoteInputMask = 0;
                remoteInputAge = REMOTE_INPUT_TIMEOUT + 1.0f;
                remotePacketAge = 0.0f;

                gameSession.Reset(GAME_TIME_LIMIT);
            }

            const GameState& state = gameSession.GetState();
            currentPhase = state.phase;
            displayedRemainingTime = state.remainingTime;
            displayedWinnerId = state.winnerPlayerId;
        }

        // ====================================================
        // 5. ホスト：最新GameStateをクライアントへ送信
        // ====================================================
        if (isHost && hasRemoteAddress && networkSendTimer >= NETWORK_SEND_INTERVAL)
        {
            const GameState& state = gameSession.GetState();

            char packetBuffer[256]{};
            const int written = std::snprintf(
                packetBuffer,
                sizeof(packetBuffer),
                "STATE,%u,%d,%.3f,%d,%d,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f",
                static_cast<unsigned int>(outgoingStateSequence),
                static_cast<int>(state.phase),
                state.remainingTime,
                state.winnerPlayerId,
                state.enemyAlive ? 1 : 0,
                state.playerAX,
                state.playerAY,
                state.playerBX,
                state.playerBY,
                state.enemyX,
                state.enemyY
            );

            if (written > 0 && written < static_cast<int>(sizeof(packetBuffer)))
            {
                if (udpSocket.SendTo(
                    std::string(packetBuffer, static_cast<size_t>(written)),
                    remoteAddress))
                {
                    ++outgoingStateSequence;
                }
                else
                {
                    OutputDebugStringA("UDP: STATE send failed.\n");
                }
            }
        }

        if (networkSendTimer >= NETWORK_SEND_INTERVAL)
        {
            networkSendTimer = 0.0f;
        }

        // ====================================================
        // 6. クライアント：受信した座標を補間
        // ====================================================
        if (!isHost && hasServerSnapshot)
        {
            player->UpdateInterpolation(deltaTime);
            remotePlayer->UpdateInterpolation(deltaTime);
        }

        // ====================================================
        // 7. 描画
        // ====================================================
        float clearColor[4]{};

        switch (currentPhase)
        {
        case GamePhase::Waiting:
            clearColor[0] = 0.05f;
            clearColor[1] = 0.10f;
            clearColor[2] = 0.20f;
            clearColor[3] = 1.0f;
            break;

        case GamePhase::Playing:
            clearColor[0] = 0.10f;
            clearColor[1] = 0.40f;
            clearColor[2] = 0.70f;
            clearColor[3] = 1.0f;
            break;

        case GamePhase::PlayerAwon:
        case GamePhase::PlayerBWon:
            clearColor[0] = 0.90f;
            clearColor[1] = 0.60f;
            clearColor[2] = 0.10f;
            clearColor[3] = 1.0f;
            break;

        case GamePhase::Draw:
            clearColor[0] = 0.20f;
            clearColor[1] = 0.20f;
            clearColor[2] = 0.20f;
            clearColor[3] = 1.0f;
            break;

        case GamePhase::TimeUp:
        default:
            clearColor[0] = 0.40f;
            clearColor[1] = 0.05f;
            clearColor[2] = 0.05f;
            clearColor[3] = 1.0f;
            break;
        }

        graphics.BeginRender(clearColor);

        // 待機中以外は3Dオブジェクトを描画
        if (currentPhase != GamePhase::Waiting)
        {
            ConstantBufferData constantBuffer{};

            XMVECTOR eye = XMVectorSet(0.0f, 2.0f, -4.0f, 0.0f);
            XMVECTOR at = XMVectorSet(0.0f, 0.0f, 0.0f, 0.0f);
            XMVECTOR up = XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);

            // 描画とワールド座標ラベルで共通のカメラ行列を使用
            XMMATRIX viewMatrix = XMMatrixLookAtLH(eye, at, up);
            XMMATRIX projectionMatrix = XMMatrixPerspectiveFovLH(
                XM_PIDIV4,
                SCREEN_WIDTH / static_cast<float>(SCREEN_HEIGHT),
                0.1f,
                100.0f
            );

            constantBuffer.mView = XMMatrixTranspose(viewMatrix);
            constantBuffer.mProjection = XMMatrixTranspose(projectionMatrix);

            context->IASetInputLayout(g_pVertexLayout);
            context->VSSetShader(g_pVertexShader, nullptr, 0);

            ID3D11Buffer* constantBufferPtr = graphics.GetConstantBuffer();
            context->VSSetConstantBuffers(0, 1, &constantBufferPtr);
            context->PSSetSamplers(0, 1, &g_pSamplerState);

            const UINT stride = sizeof(SimpleVertex);
            const UINT offset = 0;
            context->IASetVertexBuffers(0, 1, &g_pVertexBuffer, &stride, &offset);
            context->IASetIndexBuffer(g_pIndexBuffer, DXGI_FORMAT_R16_UINT, 0);
            context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

            const bool useMonochrome = (currentPhase == GamePhase::TimeUp);

            // Player A / ローカルPlayer
            context->PSSetShader(
                useMonochrome ? g_pPixelShaderMono : g_pPixelShader,
                nullptr,
                0
            );
            context->PSSetShaderResources(0, 1, &g_pTextureRV);

            constantBuffer.mWorld = XMMatrixTranspose(player->GetWorldMatrix(animationTime));
            context->UpdateSubresource(graphics.GetConstantBuffer(), 0, nullptr, &constantBuffer, 0, 0);
            context->DrawIndexed(36, 0, 0);

            // Player B / RemotePlayer
            if (isHost || hasServerSnapshot)
            {
                context->PSSetShader(
                    useMonochrome ? g_pPixelShaderMono : g_pPixelShader,
                    nullptr,
                    0
                );
                context->PSSetShaderResources(0, 1, &g_pTextureRV);

                constantBuffer.mWorld = XMMatrixTranspose(remotePlayer->GetWorldMatrix(animationTime));
                context->UpdateSubresource(graphics.GetConstantBuffer(), 0, nullptr, &constantBuffer, 0, 0);
                context->DrawIndexed(36, 0, 0);
            }

            // Enemy
            if (enemy->IsAlive())
            {
                context->PSSetShader(
                    useMonochrome ? g_pPixelShaderMono : g_pPixelShaderEnemy,
                    nullptr,
                    0
                );
                context->PSSetShaderResources(0, 1, &g_pTextureEnemyRV);

                constantBuffer.mWorld = XMMatrixTranspose(enemy->GetWorldMatrix(animationTime));
                context->UpdateSubresource(graphics.GetConstantBuffer(), 0, nullptr, &constantBuffer, 0, 0);
                context->DrawIndexed(36, 0, 0);
            }

            // 画面ごとにローカル/リモートが異なるため、Player A/Bを正しく割り当てる
            const Player* displayPlayerA =
                isHost ? player.get() : remotePlayer.get();

            const Player* displayPlayerB =
                isHost ? remotePlayer.get() : player.get();

            const wchar_t* playerAText =
                isHost ? L"プレイヤーA（操作中）" : L"プレイヤーA";

            const wchar_t* playerBText =
                isHost ? L"プレイヤーB" : L"プレイヤーB（操作中）";

            // プレイヤーキューブの少し上に名前を表示
            RenderWorldLabel(
                hWnd,
                playerAText,
                displayPlayerA->GetPosX(),
                displayPlayerA->GetPosY() + 0.43f,
                0.0f,
                viewMatrix,
                projectionMatrix,
                16,
                RGB(100, 210, 255)
            );

            RenderWorldLabel(
                hWnd,
                playerBText,
                displayPlayerB->GetPosX(),
                displayPlayerB->GetPosY() + 0.43f,
                0.0f,
                viewMatrix,
                projectionMatrix,
                16,
                RGB(255, 220, 100)
            );

            // 敵が生存している場合はENEMYラベルを表示
            if (enemy->IsAlive())
            {
                RenderWorldLabel(
                    hWnd,
                    L"敵",
                    enemy->GetPosX(),
                    enemy->GetPosY() + 0.43f,
                    0.0f,
                    viewMatrix,
                    projectionMatrix,
                    16,
                    RGB(255, 120, 120)
                );
            }
        }

        // ====================================================
        // 8. UIテキスト
        // ====================================================
        if (!isHost && hostConnectionLost)
        {
            RenderText(hWnd, L"ホストとの接続が切れました", 180, 55, RGB(255, 100, 100));
            RenderText(hWnd, L"ホストからの通信が1.5秒間ありません", 290, 24, RGB(220, 220, 220));
            RenderText(hWnd, L"再接続するには両方のアプリを再起動してください", 330, 20, RGB(180, 180, 180));
        }
        else if (currentPhase == GamePhase::Waiting)
        {
            RenderText(hWnd, L"エネミーチェイス", 180, 50, RGB(255, 255, 255));
            RenderText(hWnd, L"逃げる敵にぶつかれ！", 245, 28, RGB(255, 220, 120));

            if (isHost)
            {
                if (hasRemoteAddress)
                {
                    RenderText(hWnd, L"Enterキーでゲーム開始", 320, 24, RGB(200, 200, 200));
                }
                else if (clientDisconnected)
                {
                    RenderText(hWnd, L"クライアントとの接続が切れました", 320, 24, RGB(255, 100, 100));
                    RenderText(hWnd, L"クライアントの再接続を待っています...", 350, 20, RGB(180, 180, 180));
                }
                else
                {
                    RenderText(hWnd, L"プレイヤーBの接続待ち...", 320, 24, RGB(200, 200, 200));
                }
            }
            else
            {
                RenderText(hWnd, L"ホストの接続待ち...", 320, 24, RGB(200, 200, 200));
            }
        }
        else if (currentPhase == GamePhase::Playing)
        {
            wchar_t timerText[100]{};
            swprintf_s(timerText, L"残り時間：%d秒", static_cast<int>(displayedRemainingTime));
            RenderText(hWnd, timerText, 30, 28, RGB(255, 255, 255));
            RenderText(hWnd, L"逃げる敵にぶつかれ！", 68, 26, RGB(255, 220, 120));
        }
        else if (currentPhase == GamePhase::PlayerAwon || currentPhase == GamePhase::PlayerBWon)
        {
            const int localPlayerId = isHost ? 1 : 2;
            const bool localPlayerWon = (displayedWinnerId == localPlayerId);

            RenderText(
                hWnd,
                localPlayerWon ? L"あなたの勝ち！" : L"あなたの負け",
                200,
                55,
                RGB(255, 255, 255)
            );

            if (isHost)
            {
                RenderText(hWnd, L"Spaceキーで再戦", 350, 22, RGB(240, 240, 240));
            }
            else
            {
                RenderText(hWnd, L"ホストの再戦開始を待っています...", 350, 22, RGB(240, 240, 240));
            }
        }
        else if (currentPhase == GamePhase::Draw)
        {
            RenderText(hWnd, L"引き分け！", 200, 55, RGB(255, 255, 255));
            RenderText(hWnd, L"2人が同時に敵に接触しました", 280, 24, RGB(220, 220, 220));

            if (isHost)
            {
                RenderText(hWnd, L"Spaceキーで再戦", 360, 22, RGB(240, 240, 240));
            }
            else
            {
                RenderText(hWnd, L"ホストの再戦開始を待っています...", 360, 22, RGB(240, 240, 240));
            }
        }
        else if (currentPhase == GamePhase::TimeUp)
        {
            RenderText(hWnd, L"ゲームオーバー", 200, 60, RGB(255, 50, 50));
            RenderText(hWnd, L"制限時間終了", 280, 24, RGB(200, 200, 200));

            if (isHost)
            {
                RenderText(hWnd, L"Spaceキーで再挑戦", 380, 22, RGB(240, 240, 240));
            }
            else
            {
                RenderText(hWnd, L"ホストの再戦開始を待っています...", 380, 22, RGB(240, 240, 240));
            }
        }

        graphics.EndRender();
    }

    // ----------------------------------------------------
    // 終了処理：ソケットを閉じてからWinsockを終了
    // ----------------------------------------------------
    tcpClient.Disconnect();
    tcpServer.Shutdown();
    udpSocket.Close();

    if (!networkManager.Shutdown())
    {
        wchar_t message[128]{};
        swprintf_s(
            message,
            L"Winsockの終了処理に失敗しました。エラーコード: %d",
            networkManager.GetLastErrorCode()
        );
        MessageBoxW(nullptr, message, L"ネットワークエラー", MB_OK | MB_ICONERROR);
    }

    return static_cast<int>(msg.wParam);
}
