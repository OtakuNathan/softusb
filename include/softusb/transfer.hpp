#pragma once
#include "protocol.hpp"
#include <variant>

namespace softusb {
// One owner loop per attachment. A full duplex stream has independent
// monotonically increasing serial spaces in the two directions.
struct TransferId {
    Id attachment;
    Id serial;
    constexpr bool matches(TransferId peer) const noexcept {
        return attachment && serial && attachment == peer.attachment && serial == peer.serial;
    }
};
struct Failure {
    int system;
    wire::errc protocol;
    bool submitted; // At least one byte may have reached the peer.
};
using Response = std::variant<Receipt, Failure>;

enum class Credit { ordinary, reserved };
inline constexpr std::size_t capacity = 32;
inline constexpr std::size_t ordinary_limit = capacity - 4;
constexpr bool can_submit(std::size_t pending, Credit credit) noexcept {
    return pending < (credit == Credit::reserved ? capacity : ordinary_limit);
}

// The caller's continuation is consumed on the first timeout. A partially
// written frame must finish on this stream. A bounded correlation remains
// until the late reply or the forced retirement of this connection.
enum class Expiry { withdraw, await_late_reply, disconnect };
constexpr Expiry expire(bool has_waiter, bool submitted) noexcept {
    if (!has_waiter)
        return Expiry::disconnect;
    return submitted ? Expiry::await_late_reply : Expiry::withdraw;
}
constexpr Id retire_by(Id now, Id grace) noexcept {
    constexpr auto max = std::numeric_limits<Id>::max();
    return grace > max - now ? max : now + grace;
}

// Blindly releasing an unrelated generation can unblock a different
// device. Bind the terminal cleanup to the original live attachment.
template <class Port> class Reservation final {
    Port port_;
    Id attachment_;
    std::string token_;

  public:
    Reservation(Port port, std::string token) noexcept
        : port_(detail::move(port)), attachment_(port_->attachment()), token_(detail::move(token)) {}
    Reservation(Reservation const &) = delete;
    Reservation &operator=(Reservation const &) = delete;
    Reservation(Reservation &&other) noexcept
        : port_(other.port_), attachment_(std::exchange(other.attachment_, 0)),
          token_(std::exchange(other.token_, {})) {}
    Reservation &operator=(Reservation &&) = delete;
    void release() noexcept {
        auto id = std::exchange(attachment_, 0);
        if (id && port_->attachment() == id)
            port_->settle(token_);
    }
    ~Reservation() { release(); }
};
} // namespace softusb
