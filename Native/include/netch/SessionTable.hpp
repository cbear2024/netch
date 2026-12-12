#pragma once
#include "Transport.hpp"
#include <chrono>
#include <optional>
#include <unordered_map>

namespace netch {
// Serialized by the network executor. Generation prevents endpoint/PID reuse
// from attaching a late completion to a new game session.
struct SessionKey {
    std::uint64_t endpointId{}, generation{};
    Endpoint local;
    bool operator==(const SessionKey&) const = default;
};
struct SessionHash {
    std::size_t operator()(const SessionKey& key) const {
        auto hash = std::hash<std::uint64_t>{}(key.endpointId);
        auto mix = [&](std::size_t part) { hash ^= part + 0x9e3779b9 + (hash << 6) + (hash >> 2); };
        mix(std::hash<std::uint64_t>{}(key.generation));
        mix(std::hash<std::string>{}(key.local.address)); mix(key.local.port);
        return hash;
    }
};
struct UdpSession {
    std::chrono::steady_clock::time_point lastActivity;
    std::uint64_t sentBytes{}, receivedBytes{};
    std::uint16_t boundPort{};
};
class SessionTable {
public:
    using Clock = std::chrono::steady_clock;
    explicit SessionTable(std::size_t capacity) : capacity_(capacity) { sessions_.reserve(capacity); }
    UdpSession* touch(const SessionKey& key, Clock::time_point now) {
        auto it = sessions_.find(key);
        if (it != sessions_.end()) { it->second.lastActivity = now; return &it->second; }
        if (sessions_.size() >= capacity_) return nullptr;
        return &sessions_.emplace(key, UdpSession{now, 0, 0, key.local.port}).first->second;
    }
    // Never evict active sessions merely to admit a new flow.
    template<class OnExpire> void expire(Clock::time_point now, Clock::duration idle, OnExpire close) {
        for (auto it = sessions_.begin(); it != sessions_.end();) {
            if (now - it->second.lastActivity >= idle) { close(it->first); it = sessions_.erase(it); }
            else ++it;
        }
    }
    bool close(const SessionKey& key) { return sessions_.erase(key) != 0; }
    std::size_t size() const { return sessions_.size(); }
private:
    std::size_t capacity_;
    std::unordered_map<SessionKey, UdpSession, SessionHash> sessions_;
};
struct MtuPolicy {
    std::size_t pathMtu{1500}, encapsulationBytes{22};
    bool ipv6{}, allowIpFragmentation{false};
    std::size_t payloadLimit() const {
        const auto overhead = (ipv6 ? 48u : 28u) + encapsulationBytes;
        return pathMtu > overhead ? pathMtu - overhead : 0;
    }
    bool accepts(std::size_t bytes) const {
        const std::size_t udpMaximum = ipv6 ? 65527 : 65507;
        return bytes <= udpMaximum && (allowIpFragmentation || bytes <= payloadLimit());
    }
};
}
