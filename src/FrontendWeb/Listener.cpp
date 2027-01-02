#include "FrontendWeb/Listener.h"

#include "FrontendWeb/Credentials.h"
#include <algorithm>
#include <chrono>
#include <deque>
#include <fstream>
#include <map>
#include <utility>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/post.hpp>
#include <boost/asio/steady_timer.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/http.hpp>
#include <boost/beast/websocket.hpp>

namespace MajorcaWeb {

namespace asio = boost::asio;
namespace beast = boost::beast;
namespace http = beast::http;
namespace ws = beast::websocket;
using tcp = asio::ip::tcp;
using Error = beast::error_code;
using namespace std::chrono_literals;

namespace {
constexpr std::size_t MaxConnections = 256;
constexpr std::size_t MaxMessage = 64 * 1024;
constexpr std::size_t MaxQueueBytes = 2 * 1024 * 1024;
constexpr std::size_t MaxQueueSize = 128;

std::string DeviceCookie(const http::request<http::empty_body>& Request, std::string_view Name) {
    if (Request.count(http::field::cookie) != 1)
        return {};
    std::string_view Cookies = Request[http::field::cookie];
    while (!Cookies.empty()) {
        const auto End = Cookies.find(';');
        auto Pair = Cookies.substr(0, End);
        Pair.remove_prefix(std::min(Pair.size(), Pair.find_first_not_of(" \t")));
        if (Pair.starts_with(Name)) {
            auto Value = Pair.substr(Name.size());
            if (Value.size() == 64 && Value.find_first_not_of("0123456789abcdef") == Value.npos)
                return std::string(Value);
            return {};
        }
        if (End == Cookies.npos)
            break;
        Cookies.remove_prefix(End + 1);
    }
    return {};
}

bool AllowedOrigin(const http::request<http::empty_body>& Request, const std::string& PublicOrigin) {
    if (!PublicOrigin.empty())
        return Request.count(http::field::origin) == 1 &&
               beast::iequals(Request[http::field::origin], PublicOrigin);
    if (Request.count(http::field::host) != 1 || Request[http::field::host].empty())
        return false;
    // Native clients can omit Origin. Browsers must use this HTTP server's
    // scheme and authority, including any non-default port.
    if (!Request.count(http::field::origin))
        return true;
    return Request.count(http::field::origin) == 1 &&
           beast::iequals(Request[http::field::origin],
                          "http://" + std::string(Request[http::field::host]));
}
} // namespace

struct Listener::Impl {
    struct Session;
    struct Asset {
        const char* Type;
        std::string Data;
    };

    Handler& Events;
    const std::string PublicOrigin;
    std::string CookieName;
    std::map<std::string_view, Asset> Files;
    asio::io_context Context{1};
    tcp::acceptor Acceptor;
    asio::steady_timer Retry{Context};
    asio::steady_timer Clock{Context};
    std::map<Peer, std::shared_ptr<Session>> Sessions;
    Peer NextId = 1;

    Impl(const std::string& Address, unsigned short Port, const std::filesystem::path& Assets,
         Handler& Callbacks, std::string Origin)
        : Events(Callbacks), PublicOrigin(std::move(Origin)),
          Acceptor(Context, {asio::ip::make_address(Address), Port}) {
        if (!PublicOrigin.empty() &&
            (!PublicOrigin.starts_with("https://") || PublicOrigin.size() == 8 ||
             PublicOrigin.find_first_of("/?#@ \\\t\r\n", 8) != std::string::npos))
            throw std::invalid_argument("Expected --public-origin https://host[:port]");
        CookieName = PublicOrigin.empty()
                         ? "majorca_" + std::to_string(Acceptor.local_endpoint().port()) + "="
                         : "__Host-majorca=";
        // Only these fixed names ever reach the filesystem. Read them once
        // before Run so disk I/O cannot stall a turn.
        auto Load = [&](std::string_view Route, const char* Name, const char* Type) {
            std::ifstream Input(Assets / Name, std::ios::binary | std::ios::ate);
            const std::streamoff Size = Input.tellg();
            if (Size < 0 || Size > 4 * 1024 * 1024)
                return;
            std::string Data(static_cast<std::size_t>(Size), '\0');
            if (Input.seekg(0).read(Data.data(), Size))
                Files.emplace(Route, Asset{Type, std::move(Data)});
        };
        Load("/", "index.html", "text/html; charset=utf-8");
        Load("/i18n.js", "i18n.js", "text/javascript; charset=utf-8");
        Load("/two-hand.js", "two-hand.js", "text/javascript; charset=utf-8");
        Load("/app.js", "app.js", "text/javascript; charset=utf-8");
        Load("/scoresheet.js", "scoresheet.js", "text/javascript; charset=utf-8");
        Load("/menu.js", "menu.js", "text/javascript; charset=utf-8");
        Load("/tiles.js", "tiles.js", "text/javascript; charset=utf-8");
        Load("/riichi.svg", "riichi.svg", "image/svg+xml");
        Load("/style.css", "style.css", "text/css; charset=utf-8");
    }

    void Accept();

    void ScheduleTick() {
        Clock.expires_after(25ms);
        Clock.async_wait([this](Error Ec) {
            if (!Ec) {
                Events.Tick();
                ScheduleTick();
            }
        });
    }
};

struct Listener::Impl::Session : std::enable_shared_from_this<Session> {
    Impl& Owner;
    Peer Id;
    ws::stream<beast::tcp_stream, false> Stream;
    asio::steady_timer Deadline;
    beast::flat_buffer Input{MaxMessage};
    http::request_parser<http::empty_body> Parser;
    http::response<http::span_body<const char>> Response;
    std::deque<std::string> Queue;
    std::size_t QueuedBytes = 0;
    ws::close_code Reason = ws::close_code::normal;
    bool Connected = false;
    bool Closing = false;
    bool Finished = false;

    Session(Impl& Server, Peer Key, tcp::socket Socket)
        : Owner(Server), Id(Key), Stream(std::move(Socket)), Deadline(Server.Context) {}

    void Start() {
        Parser.header_limit(8192);
        Parser.body_limit(0);
        Stream.next_layer().expires_after(10s);
        http::async_read(Stream.next_layer(), Input, Parser,
                         [Self = shared_from_this()](Error Ec, std::size_t) {
                             if (Ec)
                                 return Self->Finish();
                             Self->Route();
                         });
    }

    void Route() {
        const auto& Request = Parser.get();
        if (Request.method() != http::verb::get) {
            Response.set(http::field::allow, "GET");
            return Reply(http::status::method_not_allowed);
        }
        if (!Owner.PublicOrigin.empty() &&
            (Request.count(http::field::host) != 1 ||
             !beast::iequals(Request[http::field::host], Owner.PublicOrigin.substr(8))))
            return Reply(http::status::forbidden);
        if (Request.target() == "/play") {
            if (!ws::is_upgrade(Request) || Input.size() != 0)
                return Reply(http::status::bad_request);
            if (!AllowedOrigin(Request, Owner.PublicOrigin))
                return Reply(http::status::forbidden);

            Stream.next_layer().expires_never();
            Stream.set_option(ws::stream_base::timeout{10s, 60s, true});
            Stream.read_message_max(MaxMessage);
            Stream.text(true);
            Stream.async_accept(Request, [Self = shared_from_this()](Error Ec) {
                if (Ec)
                    return Self->Finish();
                Self->Connected = true;
                const auto& Request = Self->Parser.get();
                Self->Owner.Events.Connected(Self->Id, Request.count(http::field::origin)
                    ? DeviceCookie(Request, Self->Owner.CookieName) : std::string{});
                Self->Read();
            });
            return;
        }

        const auto Target = Request.target();
        auto It = Owner.Files.find({Target.data(), Target.size()});
        if (It == Owner.Files.end())
            return Reply(http::status::not_found);
        Response.set(http::field::content_type, It->second.Type);
        if (Target == "/") {
            auto Device = DeviceCookie(Request, Owner.CookieName);
            if (Device.empty())
                Device = NewSecret();
            Response.set(http::field::set_cookie, Owner.CookieName + Device +
                "; Path=/; Max-Age=2592000; HttpOnly; SameSite=Lax" +
                (Owner.PublicOrigin.empty() ? "" : "; Secure"));
            Response.set("Referrer-Policy", "no-referrer");
            Response.set("X-Frame-Options", "DENY");
        }
        Response.set(http::field::cache_control, Target == "/" ? "no-store" : "no-cache");
        Response.body() = {It->second.Data.data(), It->second.Data.size()};
        Reply(http::status::ok);
    }

    void Reply(http::status Status) {
        Response.result(Status);
        Response.keep_alive(false);
        Response.prepare_payload();
        Stream.next_layer().expires_after(10s);
        http::async_write(Stream.next_layer(), Response,
                          [Self = shared_from_this()](Error, std::size_t) { Self->Finish(); });
    }

    void Read() {
        if (Closing)
            return;
        Stream.async_read(Input, [Self = shared_from_this()](Error Ec, std::size_t) {
            if (Ec)
                return Self->Finish();
            if (Self->Closing)
                return;
            if (!Self->Stream.got_text())
                return Self->Close(ws::close_code::unknown_data);
            const auto Data = Self->Input.data();
            Self->Owner.Events.Message(Self->Id,
                                       {static_cast<const char*>(Data.data()), Data.size()});
            Self->Input.consume(Data.size());
            Self->Read();
        });
    }

    void Send(std::string Text) {
        if (!Connected || Closing)
            return;
        if (Queue.size() >= MaxQueueSize || Text.size() > MaxQueueBytes - QueuedBytes) {
            // Never invoke Disconnected inside a handler broadcasting to peers.
            Closing = true;
            asio::post(Owner.Context, [Self = shared_from_this()] { Self->Finish(); });
            return;
        }
        QueuedBytes += Text.size();
        Queue.push_back(std::move(Text));
        if (Queue.size() == 1)
            Write();
    }

    void Write() {
        // Keep the front string alive until async_write completes, even if
        // another operation closes the socket in the meantime.
        if (!Closing)
            SetDeadline(15s);
        Stream.async_write(asio::buffer(Queue.front()),
                           [Self = shared_from_this()](Error Ec, std::size_t) {
                               if (Ec || Self->Finished)
                                   return Self->Finish();
                               Self->QueuedBytes -= Self->Queue.front().size();
                               Self->Queue.pop_front();
                               if (!Self->Queue.empty())
                                   Self->Write();
                               else if (Self->Closing)
                                   Self->CloseStream();
                               else
                                   Self->Deadline.cancel();
                           });
    }

    void Close(ws::close_code Code = ws::close_code::normal) {
        if (!Connected || Closing)
            return;
        Closing = true;
        Reason = Code;
        SetDeadline(5s);
        if (Queue.empty())
            CloseStream();
    }

    void CloseStream() {
        Stream.async_close(Reason, [Self = shared_from_this()](Error) { Self->Finish(); });
    }

    void SetDeadline(std::chrono::seconds Duration) {
        Deadline.expires_after(Duration);
        Deadline.async_wait([Self = shared_from_this()](Error Ec) {
            if (!Ec)
                Self->Finish();
        });
    }

    void Finish() {
        if (Finished)
            return;
        Finished = Closing = true;
        Deadline.cancel();
        Error Ignored;
        Stream.next_layer().socket().close(Ignored);
        const bool Resume = Owner.Sessions.size() == MaxConnections;
        Owner.Sessions.erase(Id);
        if (Resume)
            Owner.Accept();
        if (Connected)
            Owner.Events.Disconnected(Id);
    }
};

void Listener::Impl::Accept() {
    Acceptor.async_accept([this](Error Ec, tcp::socket Socket) {
        if (Ec) {
            Retry.expires_after(1s);
            Retry.async_wait([this](Error Err) {
                if (!Err)
                    Accept();
            });
            return;
        }
        const Peer Id = NextId++;
        auto Client = std::make_shared<Session>(*this, Id, std::move(Socket));
        Sessions.emplace(Id, Client);
        Client->Start();
        if (Sessions.size() < MaxConnections)
            Accept();
    });
}

Listener::Listener(std::string Address, unsigned short Port, std::filesystem::path Assets,
                   Handler& Events, std::string PublicOrigin)
    : Server(std::make_unique<Impl>(Address, Port, Assets, Events, std::move(PublicOrigin))) {}

Listener::~Listener() = default;

unsigned short Listener::Port() const {
    return Server->Acceptor.local_endpoint().port();
}

std::string Listener::LocalUrl() const {
    const auto Endpoint = Server->Acceptor.local_endpoint();
    const auto Address = Endpoint.address();
    // Connect to wildcard listeners through the corresponding loopback address.
    std::string Host = Address.to_string();
    if (Address.is_unspecified())
        Host = Address.is_v6() ? "::1" : "127.0.0.1";
    if (Address.is_v6())
        Host = "[" + Host + "]";
    return "http://" + Host + ":" + std::to_string(Endpoint.port()) + "/";
}

void Listener::Stop() {
    Server->Context.stop();
}

void Listener::Run() {
    Server->Accept();
    Server->ScheduleTick();
    Server->Context.run();
}

void Listener::Send(Peer Id, std::string Text) {
    auto It = Server->Sessions.find(Id);
    if (It != Server->Sessions.end())
        It->second->Send(std::move(Text));
}

void Listener::Close(Peer Id) {
    auto It = Server->Sessions.find(Id);
    if (It != Server->Sessions.end())
        It->second->Close();
}

} // namespace MajorcaWeb
