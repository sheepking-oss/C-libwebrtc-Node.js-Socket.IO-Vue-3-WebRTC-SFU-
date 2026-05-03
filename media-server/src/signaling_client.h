#ifndef SIGNALING_CLIENT_H
#define SIGNALING_CLIENT_H

#include <memory>
#include <string>
#include <functional>
#include <map>
#include <mutex>

namespace rtc {
    class Thread;
}

class SignalingMessageHandler;

struct SignalingMessage {
    std::string type;
    std::string room_id;
    std::string user_id;
    std::string target_id;
    std::string sdp;
    std::string sdp_type;
    std::string candidate;
    std::string sdp_mid;
    int sdp_mline_index;
    std::map<std::string, std::string> data;
};

class SignalingClient {
public:
    using MessageCallback = std::function<void(const SignalingMessage&)>;
    using ConnectedCallback = std::function<void()>;
    using DisconnectedCallback = std::function<void()>;
    using ErrorCallback = std::function<void(const std::string&)>;

    SignalingClient();
    ~SignalingClient();

    bool Connect(const std::string& server_url);
    void Disconnect();
    bool IsConnected() const;

    void SendOffer(
        const std::string& room_id,
        const std::string& user_id,
        const std::string& target_id,
        const std::string& sdp
    );

    void SendAnswer(
        const std::string& room_id,
        const std::string& user_id,
        const std::string& target_id,
        const std::string& sdp
    );

    void SendIceCandidate(
        const std::string& room_id,
        const std::string& user_id,
        const std::string& target_id,
        const std::string& sdp_mid,
        int sdp_mline_index,
        const std::string& candidate
    );

    void JoinRoom(const std::string& room_id, const std::string& user_id);
    void LeaveRoom(const std::string& room_id, const std::string& user_id);

    void SetOnOffer(MessageCallback callback) { on_offer_ = callback; }
    void SetOnAnswer(MessageCallback callback) { on_answer_ = callback; }
    void SetOnIceCandidate(MessageCallback callback) { on_ice_candidate_ = callback; }
    void SetOnUserJoined(MessageCallback callback) { on_user_joined_ = callback; }
    void SetOnUserLeft(MessageCallback callback) { on_user_left_ = callback; }
    void SetOnConnected(ConnectedCallback callback) { on_connected_ = callback; }
    void SetOnDisconnected(DisconnectedCallback callback) { on_disconnected_ = callback; }
    void SetOnError(ErrorCallback callback) { on_error_ = callback; }

private:
    void InitializeHandlers();
    void SendMessage(const std::string& event_name, const std::map<std::string, std::string>& data);

    std::string server_url_;
    bool connected_;
    mutable std::mutex mutex_;

    MessageCallback on_offer_;
    MessageCallback on_answer_;
    MessageCallback on_ice_candidate_;
    MessageCallback on_user_joined_;
    MessageCallback on_user_left_;
    ConnectedCallback on_connected_;
    DisconnectedCallback on_disconnected_;
    ErrorCallback on_error_;

    // 实际的 Socket.IO 客户端实现将依赖于具体的库
    // 这里使用抽象接口，实际实现可以使用 socket.io-client-cpp 或其他库
    class Impl;
    std::unique_ptr<Impl> impl_;
};

#endif // SIGNALING_CLIENT_H
