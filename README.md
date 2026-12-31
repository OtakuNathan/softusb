# Dock

A C++20 protocol for attaching independent software devices using Portal typed
RPC. A device can publish multiple interfaces on the same connection. The
driver defines each method and owns its payload semantics. No extra packet
header, endpoint registry, worker thread, or application runtime is required.

```cpp
#include <dock/protocol.hpp>
using Sample = dock::Method<0x101, 4096>;
using Display = dock::Method<0x201, 1024>;
using Device = dock::Protocol<dock::Interface<Sample>, dock::Interface<Display>>;
static_assert(Device::supports(dock::Descriptor::of<Sample>()));
```

When embedding Dock with CMake, use `add_subdirectory` and link the
header-only target `dock::dock`.

## Contract

* The host authorizes devices and links from its inventory. Descriptors select
  driver contracts by method ID, revision and Portal fingerprint. Knowing a
  method never grants permission to call it. Method IDs are unique on a bus.
* The management interface supplies Handshake, Describe, ProbeIdle, Drain and
  Shutdown. Match the expected device identity, verify the live description,
  then publish driver bindings. Issue a fresh nonzero attachment ID on every
  opening. Generation is local to a lifecycle owner. It is not a wire ID.
* Each direction issues strictly increasing nonzero serials per attachment.
  Requests contain attachment, serial and bounded bytes. The reply echoes both
  IDs, an acceptance bit and up to 1 MiB. The Portal frame cap is 2 MiB.
  Match the method and identity before delivering any reply. A negative reply
  is a valid protocol response. Only the interface knows the execution effect.
* The host owns every admitted transfer through one local completion. Stop
  admission before disconnect callbacks. Consume callbacks before invoking
  them. Timeout before a write permits removal. After a partial write finish
  framing, complete locally as uncertain, and retain only the correlation
  until the late reply or a bounded grace period. Expiry of that period
  retires the stream. Do not replay uncertain work. Reserved credits protect
  lifecycle and settlement traffic. Keep separate ledgers for delivery tokens
  and wire requests. Use a move-only Reservation for terminal cleanup only.
* Attach starts a child. For normal detach close admission, probe idle, drain,
  shut down and join. A busy probe may reject a voluntary operation. Reload
  is one serialized host operation with one result, including any failure
  after withdrawal. Rescan changes the inventory, never the live identity.
  Eject revokes routes and peer grants, completes outstanding transfers and
  reaps the device without waiting for cooperation. A fault is reported via
  exited, preserving the retry budget. Host shutdown disables new admission
  and retries, drains in reverse dependency order, and ejects stragglers.

The embedding host owns the event loop, rescan policy, process adapter,
class drivers, and the shutdown barrier. `device::Lifetime` supplies the
Jacquard transition relation and bounded restart policy. See
[tests/device.cpp](tests/device.cpp) for a two-interface loopback device.

## Verification

```sh
cmake -S . -B build -DDOCK_PORTAL_INCLUDE_DIR="$PORTAL" \
  -DDOCK_JACQUARD_INCLUDE_DIR="$JACQUARD/include"
cmake --build build
ctest --test-dir build --output-on-failure
python3 scripts/check.py --jacquard "$JACQUARD" --jar "$TLA2TOOLS"
```

For the optional strict gate use Clang 19 and set
`DOCK_LIMITED_CPP_DIR` to a Limited C++ checkout. Define
`DOCK_LIMITED_CPP` for checked consumers using the Limited C++ SDK.
The TLC checks cover the generated lifecycle topology and bounded safety
model. Wire validity, user callbacks, wall clock and process I/O are runtime
obligations. The original lifecycle and Portal envelope are extracted from
Pal (94e38bd71), under the MIT license.
