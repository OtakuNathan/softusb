#include <softusb/device.hpp>
#include <softusb/transfer.hpp>
#include <cassert>
#include <memory>
#include <string>
#include <utility>
namespace {
using namespace softusb;
using Ping = Method<0x101, 4>;
using Sample = Method<0x102, 16>;
using TestDevice = Protocol<Interface<Ping>, Interface<Sample>>;
static_assert(TestDevice::supports(Descriptor::of<Ping>()));
static_assert(TestDevice::supports(Descriptor::of<control::Shutdown>()));
static_assert(!TestDevice::supports(Descriptor::of<Method<Ping::id, 3>>()));
static_assert(!TestDevice::supports(Descriptor::of<Method<Ping::id, 4, 2>>()));
static_assert(!TestDevice::supports(Descriptor::of<Method<0x103, 4>>()));
struct Peer {
    Id id{7};
    unsigned releases{};
    Id attachment() const noexcept { return id; }
    void settle(std::string token) noexcept {
        assert(token == "ticket");
        ++releases;
    }
};
void lifecycle() {
    using namespace device;
    Lifetime a, b;
    assert(a.launch().generation == 1);
    assert(b.launch().generation == 1);
    assert(!a.admits(1));
    assert(a.authenticated(1, 0).action == Action::available);
    assert(b.authenticated(1, 0).action == Action::available);
    assert(a.stop(1).action == Action::terminate);
    assert(!a.admits(1) && b.admits(1));
    assert(a.exited(1, 3).action == Action::detached);
    assert(a.launch().generation == 2);
    assert(a.authenticated(1, 4).code == Code::stale);
    assert(a.authenticated(2, 5).action == Action::available);
    for (auto delay : {1000u, 5000u, 30000u}) {
        auto id = a.generation();
        auto step = a.exited(id, 10);
        assert(step.action == Action::delay && step.delay_ms == delay);
        assert(!a.admits(id));
        assert(a.retry(id, 9 + delay).code == Code::early);
        assert(a.retry(id, 10 + delay).action == Action::spawn);
        assert(a.exited(id, 11 + delay).code == Code::stale);
    }
    assert(a.exited(a.generation(), 40000).action == Action::unavailable);
    assert(a.stop(a.generation()).action == Action::detached);
    assert(b.admits(1));
}
void communication() {
    wire::bytes frame;
    assert(rpc::encode_request<Ping>(frame, limits, Id{7}, Id{1}, std::string("echo")) == wire::errc::ok);
    auto query = TestDevice::decode(wire::view(frame));
    assert(query && query.value.method == Ping::id && query.value.body == "echo");
    assert(!Protocol<Interface<Sample>>::decode(wire::view(frame)));
    assert((incoming<Ping, Sample>(wire::view(frame), 7, 0)));
    assert(!incoming<Sample>(wire::view(frame), 7, 0));
    assert(!incoming<Ping>(wire::view(frame), 7, 1));
    assert(!incoming<Ping>(wire::view(frame), 8, 0));
    assert((!incoming<Method<0x101, 8>>(wire::view(frame), 7, 0)));
    frame.pop_back();
    assert(!TestDevice::decode(wire::view(frame)));
    assert(rpc::encode_request<Ping>(frame, limits, Id{7}, Id{1}, std::string("excess")) != wire::errc::ok);
    assert(rpc::encode_request<Ping>(frame, limits, Id{0}, Id{2}, std::string()) == wire::errc::ok);
    assert(!TestDevice::decode(wire::view(frame)));
    assert(TestDevice::respond(&frame, Ping::id, {7, 1, false, "declined"}) == wire::errc::ok);
    auto reply = TestDevice::read_reply(wire::view(frame), Ping::id);
    assert(reply && !reply.value.accepted && reply.value.body == "declined");
    assert(!TestDevice::read_reply(wire::view(frame), Sample::id));
    assert(TestDevice::respond(&frame, Ping::id, {7, 0, true, {}}) != wire::errc::ok);
    constexpr TransferId key{7, 1};
    assert(key.matches({7, 1}) && !key.matches({7, 2}) && !key.matches({8, 1}));
    assert(!can_submit(28, Credit::ordinary) && can_submit(28, Credit::reserved));
    assert(!can_submit(32, Credit::reserved));
    assert(expire(true, false) == Expiry::withdraw);
    assert(expire(true, true) == Expiry::await_late_reply);
    assert(expire(false, true) == Expiry::disconnect);
    {
        Reservation only(std::make_unique<Peer>(), "ticket");
        auto terminal = detail::move(only);
        terminal.release();
    }
    Peer peer;
    {
        Reservation first(&peer, "ticket");
        auto outstanding = detail::move(first);
        outstanding.release();
        outstanding.release();
    }
    assert(peer.releases == 1);
    {
        Reservation second(&peer, "ticket");
    }
    assert(peer.releases == 2);
    {
        Reservation stale(&peer, "ticket");
        ++peer.id;
    }
    assert(peer.releases == 2);
}
} // namespace
int main() {
    lifecycle();
    communication();
}
