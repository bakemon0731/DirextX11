#include "UDPSocket.h"

#include <ws2tcpip.h>

#pragma comment(lib, "Ws2_32.lib")

namespace 
{
    // 許可する最大データサイズ
    constexpr int MAX_UDP_MESSAGE_SIZE = 1200;
}

UDPSocket::UDPSocket(): m_socket(INVALID_SOCKET),m_lastErrorCode(0)
{
}

UDPSocket::~UDPSocket()
{
    Close();
}

bool UDPSocket::Open()
{
    if (m_socket != INVALID_SOCKET)
    {
        return true;
    }
    
    // UDPソケットを作成
    m_socket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    
    if (m_socket == INVALID_SOCKET)
    {
        m_lastErrorCode = WSAGetLastError();
        return false;
    }
    
    m_lastErrorCode = 0;
    return true;
}

bool UDPSocket::Bind(unsigned short port)
{
    if (m_socket == INVALID_SOCKET)
    {
        m_lastErrorCode = WSAENOTSOCK;
        return false;
    }
    
    sockaddr_in localAddress{};
    
    localAddress.sin_family = AF_INET;
    localAddress.sin_addr.s_addr = htonl(INADDR_ANY);
    localAddress.sin_port = htons(port);
    
    if (bind(m_socket, reinterpret_cast<sockaddr*>(&localAddress), sizeof(localAddress)) == SOCKET_ERROR)
    {
        m_lastErrorCode = WSAGetLastError();
        return false;
    }
    
    m_lastErrorCode = 0;
    return true;
}

bool UDPSocket::SendTo(const std::string& message, const char* destinationIp, unsigned short destinationPort)
{
    sockaddr_in destination{};
    
    destination.sin_family = AF_INET;
    destination.sin_port = htons(destinationPort);
    
    const int addressResult = InetPtonA(AF_INET, destinationIp, &destination.sin_addr);
    
    if (addressResult != 1)
    {
        m_lastErrorCode = (addressResult == 0) ? WSAEINVAL : WSAGetLastError();
        
        return false;
    }
    
    return SendTo(message, destination);
}

bool UDPSocket::SendTo(const std::string& message, const sockaddr_in& destination)
{
    if (m_socket == INVALID_SOCKET)
    {
        m_lastErrorCode = WSAENOTSOCK;
        return false;
    }
    
    if (message.size() > MAX_UDP_MESSAGE_SIZE)
    {
        m_lastErrorCode = WSAEMSGSIZE;
        return false;
    }
    
    // UDPデータグラムを送信
    const int sentBytes = sendto(m_socket, message.data(), static_cast<int>(message.size()), 0,
        reinterpret_cast<const sockaddr*>(&destination), sizeof(destination));
    
    if (sentBytes == SOCKET_ERROR)
    {
        m_lastErrorCode = WSAGetLastError();
        return false;
    }
    
    if (sentBytes != static_cast<int>(message.size()))
    {
        m_lastErrorCode = WSAEMSGSIZE;
        return false;
    }
    
    m_lastErrorCode = 0;
    return true;
}

bool UDPSocket::ReceiveFrom(std::string& message, sockaddr_in& senderAddress)
{
    if (m_socket == INVALID_SOCKET)
    {
        m_lastErrorCode = WSAENOTSOCK;
        return false;
    }
    
    char buffer[MAX_UDP_MESSAGE_SIZE];
    
    int senderAddressLength = sizeof(senderAddress);
    
    // UDPデータグラムを受信
    const int receivedBytes = recvfrom(m_socket, buffer, sizeof(buffer), 0,
        reinterpret_cast<sockaddr*>(&senderAddress), &senderAddressLength);
    
    if (receivedBytes == SOCKET_ERROR)
    {
        m_lastErrorCode = WSAGetLastError();
        return false;
    }
    
    message.assign(buffer, static_cast<size_t>(receivedBytes));
    
    m_lastErrorCode = 0;
    return true;
}

void UDPSocket::Close()
{
    if (m_socket != INVALID_SOCKET)
    {
        closesocket(m_socket);
        m_socket = INVALID_SOCKET;
    }
}

int UDPSocket::GetLastErrorCode() const
{
    return m_lastErrorCode;
}

bool UDPSocket::SetNonBlocking(bool enabled)
{
    if (m_socket == INVALID_SOCKET)
    {
        m_lastErrorCode = WSAENOTSOCK;
        return false;
    }
    
    u_long mode = enabled ? 1UL : 0UL;
    
    if (ioctlsocket(m_socket, FIONBIO, &mode) == SOCKET_ERROR)
    {
        m_lastErrorCode = WSAGetLastError();
        return false;
    }
    m_lastErrorCode = 0;
    return true;
}

bool UDPSocket::TryReceiveFrom(std::string& message, sockaddr_in& senderAddress, bool& hasData)
{
    hasData = false;
    
    if (m_socket == INVALID_SOCKET)
    {
        m_lastErrorCode = WSAENOTSOCK;
        return false;
    }
    
    char buffer[1200];
    
    int senderAddressLength = sizeof(senderAddress);
    
    const int receivedBytes = recvfrom(m_socket, buffer, sizeof(buffer), 0,
        reinterpret_cast<sockaddr*>(&senderAddress), &senderAddressLength);
    
    if (receivedBytes == SOCKET_ERROR)
    {
        const int errorCode = WSAGetLastError();
        
        // まだデータが届いていないだけ
        if (errorCode == WSAEWOULDBLOCK)
        {
            m_lastErrorCode = 0;
            return true;
        }
        
        m_lastErrorCode = errorCode;
        return false;
    }
    
    message.assign(buffer, static_cast<size_t>(receivedBytes));
    
    hasData = true;
    
    m_lastErrorCode = 0;
    return true;
}


