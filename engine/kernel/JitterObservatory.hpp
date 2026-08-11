#pragma once
#include <cstdint>
#include <vector>

namespace kernel {

enum class JitterSignal : uint8_t {
    SchedulerSwitch,
    IrqDelay,
    TcpRetransmit,
    SyscallLatency,
};

struct KernelJitterEvent {
    JitterSignal signal = JitterSignal::SchedulerSwitch;
    uint64_t timestamp_ns = 0;
    uint64_t duration_ns = 0;
    uint32_t cpu = 0;
    uint32_t pid = 0;
};

class JitterObservatory {
public:
    bool attach() {
#if defined(__linux__)
        attached_ = true;
#else
        attached_ = false;
#endif
        return attached_;
    }

    bool attached() const { return attached_; }

    void ingest(const KernelJitterEvent& event) {
        if (events_.size() < max_events_) events_.push_back(event);
    }

    const std::vector<KernelJitterEvent>& events() const { return events_; }

private:
    bool attached_ = false;
    static constexpr uint32_t max_events_ = 4096;
    std::vector<KernelJitterEvent> events_;
};

}
