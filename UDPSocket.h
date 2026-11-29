#pragma once

#include <winsock2.h>
#include <string>

class UDPSocket
{
public:
    UDPSocket();
    ~UDPSocket();

    // UDPソケットの作成
    bool Open();

    // ローカルポートの割り当て
    bool Bind(unsigned short port);

    // 指定したIPアドレスに送信
    bool SendTo(
        const std::string& message,
        const char* destinationIp,
        unsigned short destinationPort
    );

    // 受信した相手に返信
    bool SendTo(
        const std::string& message,
        const sockaddr_in& destination
    );

    // データの受信
    bool ReceiveFrom(
        std::string& message,
        sockaddr_in& senderAddress
    );

    // ソケットを閉じる
    void Close();

    int GetLastErrorCode() const;
    
    // ブロッキングモードの切り替え
    bool SetNonBlocking(bool enabled);
    
    // データがあれば受信する（なければ待たない）
    bool TryReceiveFrom(std::string& message, sockaddr_in& senderAddress, bool& hasData);

private:
    SOCKET m_socket;
    int m_lastErrorCode;
};