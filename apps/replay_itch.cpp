#include "ob/itch_parser.hpp"
#include "ob/itch_reader.hpp"
#include "ob/match_engine.hpp"
#include "ob/sinks.hpp"

#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <string>
#include <thread>

namespace {

struct Args {
    std::string       file;
    std::string       symbol;
    std::string       audit_path;
    std::string       snapshot_path;
    std::uint64_t     snap_interval_ns = 1'000'000;
    std::size_t       snap_depth       = 10;
};

Args parse_args(int argc, char** argv) {
    Args a;
    for (int i = 1; i < argc; ++i) {
        std::string k = argv[i];
        auto need = [&](const char* name) -> const char* {
            if (i + 1 >= argc) {
                std::cerr << "missing value for " << name << "\n";
                std::exit(2);
            }
            return argv[++i];
        };
        if      (k == "--file")             a.file             = need("--file");
        else if (k == "--symbol")           a.symbol           = need("--symbol");
        else if (k == "--audit")            a.audit_path       = need("--audit");
        else if (k == "--snapshot")         a.snapshot_path    = need("--snapshot");
        else if (k == "--snap-interval-ns") a.snap_interval_ns = std::stoull(need("--snap-interval-ns"));
        else if (k == "--snap-depth")       a.snap_depth       = static_cast<std::size_t>(std::stoull(need("--snap-depth")));
        else {
            std::cerr << "unknown arg: " << k << "\n";
            std::exit(2);
        }
    }
    if (a.file.empty() || a.symbol.empty()) {
        std::cerr << "usage: replay_itch --file <path> --symbol <TICKER>"
                     " [--audit <path>] [--snapshot <path>]"
                     " [--snap-interval-ns <N>] [--snap-depth <N>]\n";
        std::exit(2);
    }
    return a;
}

class NullAudit : public ob::IAuditSink {
public:
    void write(const ob::AuditRecord&) override {}
    void flush() override {}
};

}  // namespace

int main(int argc, char** argv) {
    const Args args = parse_args(argc, argv);
    ob::ItchReader reader(args.file);
    auto ring = std::make_unique<ob::EventRing>();

    std::unique_ptr<ob::IAuditSink> audit;
    if (!args.audit_path.empty()) audit = std::make_unique<ob::FileAuditSink>(args.audit_path);
    else                          audit = std::make_unique<NullAudit>();

    std::unique_ptr<ob::FileSnapshotSink> snap;
    if (!args.snapshot_path.empty())
        snap = std::make_unique<ob::FileSnapshotSink>(args.snapshot_path);

    ob::ItchParser parser(reader.begin(), reader.end(), args.symbol, *ring);
    ob::MatchEngine engine(*ring, *audit, snap.get(),
                           args.snap_interval_ns, args.snap_depth);

    std::atomic<bool> producer_done{false};
    std::atomic<bool> stop_requested{false};

    std::thread parser_thread([&] {
        parser.run(stop_requested);
        producer_done.store(true, std::memory_order_release);
    });

    engine.run(producer_done);
    parser_thread.join();

    std::cout << "applied=" << engine.applied()
              << " resident=" << engine.book().resident_orders()
              << " live_orders_in_pool=" << engine.pool().live_count()
              << " best_bid=" << engine.book().best_bid()
              << " best_ask=" << engine.book().best_ask()
              << "\n";
    return 0;
}
