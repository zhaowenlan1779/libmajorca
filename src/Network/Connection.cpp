#include "Network/Connection.h"

#include <chrono>
#include <deque>
#include <stdexcept>
#include <utility>
#include <boost/asio/ip/tcp.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/websocket.hpp>

namespace MajorcaNet {
namespace asio = boost::asio;
namespace beast = boost::beast;
namespace ws = beast::websocket;
using tcp = asio::ip::tcp;
using Error = beast::error_code;
using namespace std::chrono_literals;

struct Connection::Impl {
    static constexpr std::size_t MaxIncoming = 2 * 1024 * 1024;
    beast::flat_buffer Input{MaxIncoming};
    std::deque<std::string> Queue;
    bool Ready = false;
    asio::io_context Context{1};
    ws::stream<beast::tcp_stream, false> Stream{Context};

    Impl(const std::string& Host, unsigned short Port) {
        tcp::resolver Resolver(Context);
        const auto Service = std::to_string(Port);
        const auto Endpoints = Resolver.resolve(Host, Service);
        const auto Authority =
            (Host.find(':') == std::string::npos ? Host : "[" + Host + "]") + ":" + Service;
        Stream.next_layer().expires_after(10s);
        Stream.set_option(ws::stream_base::timeout{10s, 60s, true});
        Stream.read_message_max(MaxIncoming);
        Stream.text(true);
        bool Connected = false;
        Stream.next_layer().async_connect(Endpoints, [&](Error Ec, tcp::endpoint) {
            if (Ec)
                throw boost::system::system_error(Ec);
            Stream.next_layer().expires_never();
            Stream.async_handshake(Authority, "/play", [&](Error Err) {
                if (Err)
                    throw boost::system::system_error(Err);
                Connected = true;
            });
        });
        while (!Connected)
            Context.run_one();
        Read();
    }

    void Read() {
        Stream.async_read(Input, [this](Error Ec, std::size_t) {
            if (Ec)
                throw boost::system::system_error(Ec);
            if (!Stream.got_text())
                throw std::runtime_error("Expected a text message from the game server");
            Ready = true;
        });
    }

    void Write() {
        Stream.async_write(asio::buffer(Queue.front()), [this](Error Ec, std::size_t) {
            if (Ec)
                throw boost::system::system_error(Ec);
            Queue.pop_front();
            if (!Queue.empty())
                Write();
        });
    }
};

Connection::Connection(std::string Host, unsigned short Port)
    : Client(std::make_unique<Impl>(Host, Port)) {}

Connection::~Connection() = default;

void Connection::Send(std::string Text) {
    if (Text.size() > 64 * 1024 || Client->Queue.size() >= 32)
        throw std::length_error("Game client send limit exceeded");
    Client->Queue.push_back(std::move(Text));
    if (Client->Queue.size() == 1)
        Client->Write();
}

std::optional<std::string> Connection::Poll() {
    if (Client->Context.stopped())
        Client->Context.restart();
    Client->Context.poll();
    if (!Client->Ready)
        return std::nullopt;

    // Schedule the next read only after consuming this message. Even a busy
    // server cannot grow a backlog in memory or keep poll() draining frames.
    std::string Text = beast::buffers_to_string(Client->Input.data());
    Client->Input.consume(Client->Input.size());
    Client->Ready = false;
    Client->Read();
    return Text;
}

} // namespace MajorcaNet
