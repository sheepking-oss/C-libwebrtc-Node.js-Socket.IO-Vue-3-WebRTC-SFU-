#include "signaling_client.h"

#include <iostream>
#include <sstream>
#include <thread>
#include <chrono>

// SignalingClient 的实现细节
// 注意：实际的 Socket.IO 客户端实现需要使用 socket.io-client-cpp 库
// 这里提供一个简化的接口实现

class SignalingClient::Impl {
public:
    Impl() : connected_(false) {}
    ~Impl() { Disconnect(); }

    bool Connect(const std::string& server_url) {
        std::cout << "连接到信令服务器: " << server_url << std::endl;
        
        // 这里应该使用实际的 Socket.IO 客户端库
        // 例如：sioclient::client::connect(server_url)
        
        // 模拟连接过程
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        
        server_url_ = server_url;
        connected_ = true;
        
        std::cout << "已连接到信令服务器: " << server_url << std::endl;
        return true;
    }

    void Disconnect() {
        if (!connected_) {
            return;
        }

        std::cout << "断开与信令服务器的连接" << std::endl;
        
        // 这里应该调用实际的 Socket.IO 断开连接
        // 例如：sioclient::client::sync_close()
        
        connected_ = false;
        std::cout << "已断开与信令服务器的连接" << std::endl;
    }

    bool IsConnected() const {
        return connected_;
    }

    void SendMessage(
        const std::string& event_name,
        const std::map<std::string, std::string>& data
    ) {
        if (!connected_) {
            std::cerr << "未连接到信令服务器，无法发送消息" << std::endl;
            return;
        }

        std::cout << "发送消息: " << event_name << std::endl;
        
        // 这里应该使用实际的 Socket.IO 客户端发送消息
        // 例如：sioclient::client::socket()->emit(event_name, data)
        
        // 模拟发送
        std::ostringstream oss;
        oss << "{";
        bool first = true;
        for (const auto& pair : data) {
            if (!first) oss << ", ";
            oss << "\"" << pair.first << "\": \"" << pair.second << "\"";
            first = false;
        }
        oss << "}";
        
        std::cout << "消息内容: " << oss.str() << std::endl;
    }

    std::string server_url_;
    bool connected_;
};

// SignalingClient 实现
SignalingClient::SignalingClient() : connected_(false) {
    impl_ = std::make_unique<Impl>();
}

SignalingClient::~SignalingClient() {
    Disconnect();
}

bool SignalingClient::Connect(const std::string& server_url) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (impl_->IsConnected()) {
        std::cout << "已连接到信令服务器" << std::endl;
        return true;
    }

    server_url_ = server_url;
    
    if (!impl_->Connect(server_url)) {
        std::cerr << "无法连接到信令服务器: " << server_url << std::endl;
        
        if (on_error_) {
            on_error_("无法连接到信令服务器");
        }
        
        return false;
    }

    connected_ = true;
    
    if (on_connected_) {
        on_connected_();
    }

    return true;
}

void SignalingClient::Disconnect() {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (!impl_->IsConnected()) {
        return;
    }

    impl_->Disconnect();
    connected_ = false;
    
    if (on_disconnected_) {
        on_disconnected_();
    }
}

bool SignalingClient::IsConnected() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return impl_->IsConnected();
}

void SignalingClient::SendOffer(
    const std::string& room_id,
    const std::string& user_id,
    const std::string& target_id,
    const std::string& sdp
) {
    std::map<std::string, std::string> data;
    data["room_id"] = room_id;
    data["user_id"] = user_id;
    data["target_id"] = target_id;
    data["sdp_type"] = "offer";
    data["sdp"] = sdp;

    SendMessage("offer", data);
}

void SignalingClient::SendAnswer(
    const std::string& room_id,
    const std::string& user_id,
    const std::string& target_id,
    const std::string& sdp
) {
    std::map<std::string, std::string> data;
    data["room_id"] = room_id;
    data["user_id"] = user_id;
    data["target_id"] = target_id;
    data["sdp_type"] = "answer";
    data["sdp"] = sdp;

    SendMessage("answer", data);
}

void SignalingClient::SendIceCandidate(
    const std::string& room_id,
    const std::string& user_id,
    const std::string& target_id,
    const std::string& sdp_mid,
    int sdp_mline_index,
    const std::string& candidate
) {
    std::map<std::string, std::string> data;
    data["room_id"] = room_id;
    data["user_id"] = user_id;
    data["target_id"] = target_id;
    data["sdp_mid"] = sdp_mid;
    data["sdp_mline_index"] = std::to_string(sdp_mline_index);
    data["candidate"] = candidate;

    SendMessage("candidate", data);
}

void SignalingClient::JoinRoom(
    const std::string& room_id,
    const std::string& user_id
) {
    std::map<std::string, std::string> data;
    data["room_id"] = room_id;
    data["user_id"] = user_id;

    SendMessage("joinRoom", data);
}

void SignalingClient::LeaveRoom(
    const std::string& room_id,
    const std::string& user_id
) {
    std::map<std::string, std::string> data;
    data["room_id"] = room_id;
    data["user_id"] = user_id;

    SendMessage("leaveRoom", data);
}

void SignalingClient::SendMessage(
    const std::string& event_name,
    const std::map<std::string, std::string>& data
) {
    std::lock_guard<std::mutex> lock(mutex_);
    impl_->SendMessage(event_name, data);
}

void SignalingClient::InitializeHandlers() {
    // 这里应该设置 Socket.IO 客户端的事件处理器
    // 例如：
    // socket->on("offer", [this](const sio::message::ptr& msg) {
    //     if (on_offer_) {
    //         SignalingMessage sm;
    //         // 解析消息
    //         on_offer_(sm);
    //     }
    // });
    
    std::cout << "信令客户端处理器已初始化" << std::endl;
}
