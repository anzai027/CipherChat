#pragma once

#include <QtGlobal>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>

namespace timing {
enum class Step { Ffi, Protect, Persist, Spool, History, Relay, Receipt, RetireJournal, HistoryStatus,
                  Trust, Stock, Session, Account, Consume, Encrypt, Decrypt, Count };

inline bool enabled() {
    static const bool value=qEnvironmentVariableIntValue("CIPHERCHAT_TIMING")==1;
    return value;
}

struct Totals {
    struct Count { std::atomic<quint64> calls{}, nanos{}; };
    std::array<Count,size_t(Step::Count)> values;
    ~Totals() {
        constexpr std::array names{"ffi_call","dpapi_protect","device_persist","sqlite_spool",
                                   "sqlite_history","relay_write","receipt_processing","journal_retire","sqlite_history_status",
                                   "device_trust","device_stock","device_session","device_account","sqlite_consume",
                                   "signal_encrypt","signal_decrypt"};
        for (size_t i=0; i<names.size(); ++i) {
            const auto calls=values[i].calls.load(std::memory_order_relaxed);
            const auto nanos=values[i].nanos.load(std::memory_order_relaxed);
            if (calls) std::fprintf(stderr,"cipherchat-timing %s %llu %llu\n",names[i],
                                    static_cast<unsigned long long>(calls),static_cast<unsigned long long>(nanos));
        }
    }
};

inline Totals &totals() {
    static Totals value;
    return value;
}

inline quint64 calls(Step step) {
    return totals().values[size_t(step)].calls.load(std::memory_order_relaxed);
}

class Scope final {
public:
    explicit Scope(Step step) : step(step), start(enabled() ? Clock::now() : Clock::time_point{}) {}
    ~Scope() {
        if (start==Clock::time_point{}) return;
        const auto elapsed=std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-start).count();
        auto &count=totals().values[size_t(step)];
        count.calls.fetch_add(1,std::memory_order_relaxed);
        count.nanos.fetch_add(elapsed,std::memory_order_relaxed);
    }
private:
    using Clock=std::chrono::steady_clock;
    const Step step;
    const Clock::time_point start;
};
}
