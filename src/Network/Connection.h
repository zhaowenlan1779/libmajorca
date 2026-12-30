#pragma once

#include <memory>
#include <optional>
#include <string>

namespace MajorcaNet {

// Single-threaded WebSocket client. Construction waits for the handshake.
// Call Poll regularly to drive both reads and queued writes. A transport
// error or disconnect throws and the connection should then be discarded.
class Connection {
public:
    Connection(std::string Host, unsigned short Port);
    ~Connection();
    void Send(std::string Text);
    std::optional<std::string> Poll();

private:
    struct Impl;
    std::unique_ptr<Impl> Client;
};

} // namespace MajorcaNet
