#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>

namespace MajorcaWeb {

using Peer = std::uint64_t;

struct Handler {
    virtual ~Handler() = default;
    virtual void Connected(Peer, std::string_view /* Device */) {}
    // The text is valid until this callback returns.
    virtual void Message(Peer, std::string_view) = 0;
    virtual void Disconnected(Peer) = 0;
    virtual void Tick() = 0;
};

// Run drives all callbacks on its calling thread. Call Send and Close from
// that same thread. Neither function invokes the handler synchronously.
class Listener {
public:
    Listener(std::string Address, unsigned short Port, std::filesystem::path Assets,
             Handler& Events, std::string PublicOrigin = {});
    ~Listener();
    void Run();
    // Port zero requests an ephemeral port. Read the bound port before Run.
    unsigned short Port() const;
    std::string LocalUrl() const;
    void Stop(); // May be called from another thread.
    void Send(Peer Id, std::string Text);
    void Close(Peer Id);

private:
    struct Impl;
    std::unique_ptr<Impl> Server;
};

} // namespace MajorcaWeb
