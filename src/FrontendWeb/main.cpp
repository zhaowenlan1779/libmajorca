#include <charconv>
#include <iostream>
#include <spdlog/spdlog.h>
#include "FrontendWeb/Lobby.h"

namespace {
int Number(std::string_view Text, int Min, int Max) {
    int Value;
    const auto End = Text.data() + Text.size();
    const auto Result = std::from_chars(Text.data(), End, Value);
    if (Result.ec != std::errc{} || Result.ptr != End || Value < Min || Value > Max)
        throw std::invalid_argument("Invalid number: " + std::string(Text));
    return Value;
}
} // namespace

int main(int argc, char** argv) try {
    using namespace MajorcaWeb;
    std::string Bind = "127.0.0.1";
    int Port = 8080;
    int Humans = 1;
    int Delay = 500;
    auto Options = StandardRiichiOptions();
    auto Assets = std::filesystem::absolute(argv[0]).parent_path() / "web";
    for (int I = 1; I < argc; ++I) {
        const std::string_view Arg = argv[I];
        if (Arg == "--bind" && I + 1 < argc)
            Bind = argv[++I];
        else if (Arg == "--port" && I + 1 < argc)
            Port = Number(argv[++I], 1, 65535);
        else if (Arg == "--humans" && I + 1 < argc)
            Humans = Number(argv[++I], 1, 4);
        else if (Arg == "--bot-ms" && I + 1 < argc)
            Delay = Number(argv[++I], 0, 60000);
        else if (Arg == "--assets" && I + 1 < argc)
            Assets = argv[++I];
        else if (Arg == "--manual-tenpai")
            Options.CommonOptions.bAutoDetermineTenPai = false;
        else if (Arg == "--reveal-no-ten")
            Options.CommonOptions.bRevealNoTenAtWallGame = true;
        else if (Arg == "--optional-oya")
            Options.CommonOptions.bIsOyaRepeatOptional = true;
        else {
            std::cout << "majorca-server [--bind IP] [--port PORT] [--humans 1..4] [--bot-ms MS] "
                         "[--assets DIR] [--manual-tenpai] [--reveal-no-ten] [--optional-oya]\n";
            return Arg == "--help" ? 0 : 1;
        }
    }
    spdlog::set_level(spdlog::level::warn);
    for (auto File : {"index.html", "app.js", "two-hand.js", "i18n.js", "menu.js", "style.css", "tiles.js", "riichi.svg"})
        if (!std::filesystem::is_regular_file(Assets / File))
            throw std::runtime_error("Missing web asset: " + (Assets / File).string());
    Listener* Socket = nullptr;
    Lobby Match([&](Peer Id, std::string Text) { Socket->Send(Id, std::move(Text)); }, Humans,
                Options, std::chrono::milliseconds(Delay));
    Listener Server(Bind, static_cast<unsigned short>(Port), Assets, Match);
    Socket = &Server;
    const auto Host = Bind.find(':') == std::string::npos ? Bind : "[" + Bind + "]";
    std::cout << "Majorca listening on http://" << Host << ":" << Port << "/ (" << Humans
              << " human, " << 4 - Humans << " AI). Press Ctrl+C to stop." << std::endl;
    Server.Run();
} catch (const std::exception& E) {
    std::cerr << "majorca-server: " << E.what() << '\n';
    return 1;
}
