#include "TCPMessage.h"

#include <cstdint>

namespace 
{
    constexpr std::uint32_t MAX_MESSAGE_SIZE = 4096;
    
    // 指定されたサイズのデータをすべて送信する
    bool SendAll(SOCKET socket, const char* data, int length, int& errorCode)
    {
        int totalSent = 0;

        while (totalSent < length)
        {
            int result = send(socket, data + totalSent, length - totalSent, 0);
            
            if (result == SOCKET_ERROR)
            {
                errorCode = WSAGetLastError();
                return false;
            }
            
            if (result == 0)
            {
                return false;
            }
            
            totalSent += result;
        }
        return true;
    }
    
    // 指定されたサイズのデータをすべて受信する
    bool ReceiveAll(SOCKET socket, char* data, int length, int& errorCode)
    {
        int totalReceived = 0;

        while (totalReceived < length)
        {
            int result = recv(socket, data + totalReceived, length - totalReceived, 0);
            
            if (result == SOCKET_ERROR)
            {
                errorCode = WSAGetLastError();
                return false;
            }
            
            // 相手が接続を正常に閉じた
            if (result == 0)
            {
                return false;
            }
            
            totalReceived += result;
        }
        return true;
    }
}

bool TCPMessage::Send(SOCKET socket, const std::string& message, int& errorCode)
{
    errorCode = 0;
    
    if (socket == INVALID_SOCKET)
    {
        errorCode = WSAENOTSOCK;
        return false;
    }
    
    if (message.size() > MAX_MESSAGE_SIZE)
    {
        errorCode = WSAEMSGSIZE;
        return false;
    }
    
    // メッセージのサイズを取得
    const std::uint32_t messageSize = static_cast<std::uint32_t>(message.size());
    
    // ネットワークバイトオーダーに変換
    const std::uint32_t networkSize = htonl(messageSize);
    
    // 最初にサイズ情報を送信
    if (!SendAll(socket, reinterpret_cast<const char*>(&networkSize), static_cast<int>(sizeof(networkSize)), errorCode))
    {
        return false;
    }
    
    // 空文字列なら本文の送信は不要
    if (messageSize == 0)
    {
        return true;
    }
    
    // 続けて本文を送信
    return SendAll(socket, message.data(), static_cast<int>(messageSize), errorCode);
}

bool TCPMessage::Receive(SOCKET socket, std::string& message, int& errorCode)
{
    errorCode = 0;
    
    if (socket == INVALID_SOCKET)
    {
        errorCode = WSAENOTSOCK;
        return false;
    }
    
    std::uint32_t networkSize = 0;
    
    // 最初の4バイトを受信
    if (!ReceiveAll(socket, reinterpret_cast<char*>(&networkSize), static_cast<int>(sizeof(networkSize)), errorCode))
    {
        return false;
    }
    
    // 元のバイトオーダーに戻す
    const std::uint32_t messageSize = ntohl(networkSize);
    
    // サイズが大きすぎないか確認
    if (messageSize > MAX_MESSAGE_SIZE)
    {
        errorCode = WSAEMSGSIZE;
        return false;
    }
    
    message.clear();
    
    if (messageSize == 0)
    {
        return true;
    }
    
    // 必要なサイズだけメモリを確保
    message.resize(messageSize);
    
    // 指定されたサイズ分をすべて受信
    if (!ReceiveAll(socket, &message[0], static_cast<int>(messageSize), errorCode))
    {
        message.clear();
        return false;
    }
    
    return true;
}


