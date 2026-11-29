#pragma once

#include <winsock2.h>
#include <string>

namespace TCPMessage
{
    // メッセージを送信する
    bool Send(SOCKET socket, const std::string& message, int& errorCode);
    
    // メッセージを受信する
    bool Receive(SOCKET socket, std::string& message, int& errorCode);
}
