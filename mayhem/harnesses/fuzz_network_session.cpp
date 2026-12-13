// Fuzz the multiplayer protocol: NetworkSession::update() polling a transport whose receive
// events carry peer-controlled bytes, so every message goes through the engine's own
// handleEvent -> handleMessage -> callRpc / onReplication path and the Packet tagged reader.
//
// Input: byte 0 picks the role (bit 0: host, else client connecting to a server), then a
// sequence of messages, each [connection: 1 byte][length: 2 bytes LE][payload]. A remote peer
// controls exactly these: which connection a datagram arrives on and its bytes. The transport
// reports a CONNECTED event for every connection first (the host case: peers that dialed in;
// the client case: the server), then one RECEIVED event per message. The RPC and replication
// handlers drain the packet the way a script binding does: peek the tag, read that value.
#include "engine_init.h"

#include "networking/NetworkSession.h"

#include <cstring>
#include <memory>
#include <set>
#include <vector>

using namespace doriax;

namespace {

class FuzzTransport : public NetworkTransport {
public:
    std::vector<NetworkEvent> pending;
    bool listen(uint16_t, int) override { return true; }
    bool connect(const std::string&, uint16_t) override { return true; }
    void close() override {}
    void poll(std::vector<NetworkEvent>& events) override {
        for (auto& e : pending) events.push_back(std::move(e));
        pending.clear();
    }
    bool send(uint32_t, const uint8_t*, size_t, NetworkDelivery) override { return true; }
    void flush() override {}
    void disconnect(uint32_t) override {}
};

// Read every tagged value left, as a script-side RPC handler converts them.
void drain(Packet& p) {
    for (int guard = 0; guard < 100000; guard++) {
        bool ok = false;
        switch (p.peekValue()) {
            case PacketValue::NIL: ok = p.readNil(); break;
            case PacketValue::BOOL_FALSE:
            case PacketValue::BOOL_TRUE: { bool v; ok = p.readValue(v); break; }
            case PacketValue::INT: { long long v; ok = p.readValue(v); break; }
            case PacketValue::FLOAT: { float v; ok = p.readValue(v); break; }
            case PacketValue::DOUBLE: { double v; ok = p.readValue(v); break; }
            case PacketValue::STRING: { std::string v; ok = p.readValue(v); break; }
            case PacketValue::VECTOR2: { Vector2 v; ok = p.readValue(v); break; }
            case PacketValue::VECTOR3: { Vector3 v; ok = p.readValue(v); break; }
            case PacketValue::VECTOR4: { Vector4 v; ok = p.readValue(v); break; }
            case PacketValue::QUATERNION: { Quaternion v; ok = p.readValue(v); break; }
            default: return;  // NONE (end) or an unknown tag
        }
        if (!ok || !p.isValid()) return;
    }
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    fuzzinit::initEngine();
    if (size < 1) return -1;
    bool hosting = data[0] & 1;
    size_t pos = 1;

    std::vector<NetworkEvent> received;
    std::set<uint32_t> connections;
    while (pos + 3 <= size) {
        uint32_t conn = data[pos];
        size_t len = (size_t)data[pos + 1] | ((size_t)data[pos + 2] << 8);
        pos += 3;
        if (len > size - pos) len = size - pos;
        NetworkEvent e;
        e.type = NetworkEventType::RECEIVED;
        e.connection = conn;
        e.data.assign(data + pos, data + pos + len);
        pos += len;
        connections.insert(conn);
        received.push_back(std::move(e));
    }

    NetworkSession session;  // fresh per input: no state is kept across inputs
    session.setVersion("fuzz");
    auto handler = [](int, Packet& p) { drain(p); };
    session.registerRpc("move", handler);
    session.registerRpc("chat", handler);
    session.onReplication = handler;

    auto owned = std::make_unique<FuzzTransport>();
    FuzzTransport* transport = owned.get();
    bool started;
    if (hosting) {
        std::vector<std::unique_ptr<NetworkTransport>> list;
        list.push_back(std::move(owned));
        started = session.host(std::move(list), 7777, 4);
    } else {
        started = session.connect(std::move(owned), "127.0.0.1", 7777);
    }
    if (!started) return 0;

    for (uint32_t c : connections) {
        NetworkEvent e;
        e.type = NetworkEventType::CONNECTED;
        e.connection = c;
        transport->pending.push_back(std::move(e));
    }
    session.update();
    // one message per update, as datagrams arrive over frames; stop once the session closed
    for (auto& e : received) {
        if (session.getState() == NetworkState::OFFLINE) break;
        transport->pending.push_back(std::move(e));
        session.update();
    }
    session.close();
    return 0;
}
