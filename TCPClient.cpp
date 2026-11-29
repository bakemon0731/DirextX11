#include "TCPClient.h"

#include <ws2tcpip.h>

#include "TCPMessage.h"

#pragma comment(lib, "Ws2_32.lib")

TCPClient::TCPClient()
    : m_socket(INVALID_SOCKET),
    m_lastErrorCode(0)
{
}

TCPClient::~TCPClient()
{
    Disconnect();
}

bool TCPClient::Connect(
    const char* serverIp,
    unsigned short port
)
{
    // ① 通信用ソケットを作成
    m_socket = socket(
        AF_INET,
        SOCK_STREAM,
        IPPROTO_TCP
    );

    if (m_socket == INVALID_SOCKET)
    {
        m_lastErrorCode = WSAGetLastError();
        return false;
    }

    // ② 接続先のアドレス情報を作成
    sockaddr_in serverAddress{};

    serverAddress.sin_family = AF_INET;
    serverAddress.sin_port = htons(port);

    // ③ IPアドレスを変換
    const int addressResult = InetPtonA(
        AF_INET,
        serverIp,
        &serverAddress.sin_addr
    );

    if (addressResult != 1)
    {
        if (addressResult == 0)
        {
            m_lastErrorCode = WSAEINVAL;
        }
        else
        {
            m_lastErrorCode = WSAGetLastError();
        }

        Disconnect();
        return false;
    }

    // ④ サーバーに接続
    if (connect(
        m_socket,
        reinterpret_cast<sockaddr*>(&serverAddress),
        sizeof(serverAddress)
    ) == SOCKET_ERROR)
    {
        m_lastErrorCode = WSAGetLastError();

        Disconnect();
        return false;
    }

    m_lastErrorCode = 0;

    return true;
}

void TCPClient::Disconnect()
{
    if (m_socket != INVALID_SOCKET)
    {
        shutdown(m_socket, SD_BOTH);
        closesocket(m_socket);

        m_socket = INVALID_SOCKET;
    }
}

int TCPClient::GetLastErrorCode() const
{
    return m_lastErrorCode;
}

bool TCPClient::SendMessageW(
    const std::string& message
)
{
    return TCPMessage::Send(
        m_socket,
        message,
        m_lastErrorCode
    );
}

bool TCPClient::ReceiveMessage(
    std::string& message
)
{
    return TCPMessage::Receive(
        m_socket,
        message,
        m_lastErrorCode
    );
}