#pragma once

#include <winsock2.h>
#include <string>

class TCPClient
{
public:
    TCPClient();
    ~TCPClient();

    // サーバーに接続
    bool Connect(const char* serverIp, unsigned short port);

    // 接続を終了
    void Disconnect();

    int GetLastErrorCode() const;
    
    bool SendMessageW(const std::string& message);
    
    bool ReceiveMessage(std::string& message);

private:
    SOCKET m_socket;
    int m_lastErrorCode;
};