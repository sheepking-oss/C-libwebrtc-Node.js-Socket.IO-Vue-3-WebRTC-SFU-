#include "sfu_server.h"

#include <iostream>
#include <memory>

#include "peer_connection.h"
#include "media_router.h"
#include "signaling_client.h"

#include "api/peer_connection_interface.h"
#include "api/create_peerconnection_factory.h"
#include "rtc_base/ssl_adapter.h"
#include "rtc_base/thread.h"
#include "system_wrappers/include/field_trial.h"

namespace {

// WebRTC 配置
const char* kAudioCodecName = "opus";
const char* kVideoCodecName = "VP8";

// 单例实例
SFUServer* g_instance = nullptr;

} // namespace

SFUServer& SFUServer::Instance() {
    if (!g_instance) {
        g_instance = new SFUServer();
    }
    return *g_instance;
}

SFUServer::SFUServer() : initialized_(false) {
    std::cout << "SFUServer 构造函数" << std::endl;
}

SFUServer::~SFUServer() {
    Shutdown();
    if (g_instance == this) {
        g_instance = nullptr;
    }
    std::cout << "SFUServer 析构函数" << std::endl;
}

bool SFUServer::Initialize() {
    if (initialized_) {
        std::cout << "SFUServer 已经初始化" << std::endl;
        return true;
    }

    std::cout << "初始化 WebRTC 线程..." << std::endl;

    // 创建网络线程
    network_thread_ = rtc::Thread::CreateWithSocketServer();
    network_thread_->SetName("network_thread", nullptr);
    if (!network_thread_->Start()) {
        std::cerr << "无法启动网络线程" << std::endl;
        return false;
    }

    // 创建工作线程
    worker_thread_ = rtc::Thread::Create();
    worker_thread_->SetName("worker_thread", nullptr);
    if (!worker_thread_->Start()) {
        std::cerr << "无法启动工作线程" << std::endl;
        return false;
    }

    // 创建信令线程
    signaling_thread_ = rtc::Thread::Create();
    signaling_thread_->SetName("signaling_thread", nullptr);
    if (!signaling_thread_->Start()) {
        std::cerr << "无法启动信令线程" << std::endl;
        return false;
    }

    std::cout << "WebRTC 线程创建成功" << std::endl;

    // 创建 PeerConnectionFactory
    if (!CreatePeerConnectionFactory()) {
        std::cerr << "无法创建 PeerConnectionFactory" << std::endl;
        return false;
    }

    // 初始化媒体路由器
    InitializeMediaRouter();

    // 初始化信令客户端
    InitializeSignalingClient();

    initialized_ = true;
    std::cout << "SFUServer 初始化成功" << std::endl;

    return true;
}

bool SFUServer::CreatePeerConnectionFactory() {
    std::cout << "创建 PeerConnectionFactory..." << std::endl;

    webrtc::PeerConnectionFactoryDependencies dependencies;
    
    dependencies.network_thread = network_thread_.get();
    dependencies.worker_thread = worker_thread_.get();
    dependencies.signaling_thread = signaling_thread_.get();
    
    // 使用默认的音频设备模块
    dependencies.adm = nullptr;
    
    // 创建 PeerConnectionFactory
    peer_connection_factory_ = webrtc::CreatePeerConnectionFactory(
        std::move(dependencies)
    );

    if (!peer_connection_factory_) {
        std::cerr << "PeerConnectionFactory 创建失败" << std::endl;
        return false;
    }

    std::cout << "PeerConnectionFactory 创建成功" << std::endl;
    return true;
}

void SFUServer::InitializeMediaRouter() {
    std::cout << "初始化媒体路由器..." << std::endl;
    media_router_ = std::make_unique<MediaRouter>();
    std::cout << "媒体路由器初始化成功" << std::endl;
}

void SFUServer::InitializeSignalingClient() {
    std::cout << "初始化信令客户端..." << std::endl;
    signaling_client_ = std::make_unique<SignalingClient>();
    
    // 设置信令消息处理回调
    signaling_client_->SetOnOffer([this](const SignalingMessage& msg) {
        std::cout << "收到来自 " << msg.user_id << " 的 Offer" << std::endl;
        // 处理 Offer
    });
    
    signaling_client_->SetOnAnswer([this](const SignalingMessage& msg) {
        std::cout << "收到来自 " << msg.user_id << " 的 Answer" << std::endl;
        // 处理 Answer
    });
    
    signaling_client_->SetOnIceCandidate([this](const SignalingMessage& msg) {
        std::cout << "收到来自 " << msg.user_id << " 的 ICE Candidate" << std::endl;
        // 处理 ICE Candidate
    });
    
    signaling_client_->SetOnUserJoined([this](const SignalingMessage& msg) {
        std::cout << "用户 " << msg.user_id << " 加入房间 " << msg.room_id << std::endl;
        // 处理用户加入
    });
    
    signaling_client_->SetOnUserLeft([this](const SignalingMessage& msg) {
        std::cout << "用户 " << msg.user_id << " 离开房间 " << msg.room_id << std::endl;
        // 处理用户离开
    });
    
    std::cout << "信令客户端初始化成功" << std::endl;
}

void SFUServer::Run() {
    std::cout << "SFUServer 开始运行" << std::endl;
    // 这里可以启动信令客户端连接等
}

void SFUServer::Shutdown() {
    if (!initialized_) {
        return;
    }

    std::cout << "关闭 SFUServer..." << std::endl;

    // 关闭所有房间和参与者
    {
        std::lock_guard<std::mutex> lock(rooms_mutex_);
        for (auto& room_pair : rooms_) {
            room_pair.second.participants.clear();
        }
        rooms_.clear();
    }

    // 关闭信令客户端
    if (signaling_client_) {
        signaling_client_->Disconnect();
        signaling_client_.reset();
    }

    // 关闭媒体路由器
    media_router_.reset();

    // 释放 PeerConnectionFactory
    if (peer_connection_factory_) {
        peer_connection_factory_ = nullptr;
    }

    // 停止线程
    if (signaling_thread_) {
        signaling_thread_->Stop();
        signaling_thread_.reset();
    }
    
    if (worker_thread_) {
        worker_thread_->Stop();
        worker_thread_.reset();
    }
    
    if (network_thread_) {
        network_thread_->Stop();
        network_thread_.reset();
    }

    initialized_ = false;
    std::cout << "SFUServer 已关闭" << std::endl;
}

std::shared_ptr<PeerConnection> SFUServer::CreateParticipant(
    const std::string& room_id,
    const std::string& user_id
) {
    std::lock_guard<std::mutex> lock(rooms_mutex_);

    // 检查房间是否存在，不存在则创建
    if (rooms_.find(room_id) == rooms_.end()) {
        Room room;
        room.id = room_id;
        rooms_[room_id] = room;
        std::cout << "创建房间: " << room_id << std::endl;
    }

    // 检查用户是否已存在
    Room& room = rooms_[room_id];
    if (room.participants.find(user_id) != room.participants.end()) {
        std::cout << "用户 " << user_id << " 已在房间 " << room_id << " 中" << std::endl;
        return room.participants[user_id];
    }

    // 创建新的 PeerConnection
    auto pc = std::make_shared<PeerConnection>(
        room_id,
        user_id,
        peer_connection_factory_.get(),
        media_router_.get()
    );

    // 配置 PeerConnection
    webrtc::PeerConnectionInterface::RTCConfiguration config;
    config.sdp_semantics = webrtc::SdpSemantics::kUnifiedPlan;
    
    // 添加 STUN 服务器
    webrtc::PeerConnectionInterface::IceServer ice_server;
    ice_server.urls.push_back("stun:stun.l.google.com:19302");
    config.servers.push_back(ice_server);

    if (!pc->Initialize(config)) {
        std::cerr << "无法初始化 PeerConnection" << std::endl;
        return nullptr;
    }

    // 设置回调
    pc->SetOnIceCandidate([this, room_id, user_id](
        const std::string& sdp_mid,
        int sdp_mline_index,
        const std::string& candidate
    ) {
        // 发送 ICE candidate 到信令服务器
        std::cout << "用户 " << user_id << " 生成 ICE candidate" << std::endl;
    });

    pc->SetOnConnectionStateChange([this, room_id, user_id](const std::string& state) {
        std::cout << "用户 " << user_id << " 连接状态: " << state << std::endl;
    });

    pc->SetOnTrackAdded([this, room_id, user_id](
        const std::string& track_id,
        const std::string& stream_id,
        const std::string& kind
    ) {
        std::cout << "用户 " << user_id << " 添加轨道: " << track_id << " (" << kind << ")" << std::endl;
        
        // 通知媒体路由器有新轨道
        if (media_router_) {
            // 获取轨道并注册到媒体路由器
            // 实际实现中需要从 PeerConnection 获取轨道
        }
    });

    room.participants[user_id] = pc;
    std::cout << "用户 " << user_id << " 加入房间 " << room_id << std::endl;

    return pc;
}

void SFUServer::RemoveParticipant(
    const std::string& room_id,
    const std::string& user_id
) {
    std::lock_guard<std::mutex> lock(rooms_mutex_);

    auto room_it = rooms_.find(room_id);
    if (room_it == rooms_.end()) {
        return;
    }

    Room& room = room_it->second;
    auto pc_it = room.participants.find(user_id);
    
    if (pc_it == room.participants.end()) {
        return;
    }

    // 关闭 PeerConnection
    pc_it->second->Close();
    room.participants.erase(pc_it);

    std::cout << "用户 " << user_id << " 离开房间 " << room_id << std::endl;

    // 如果房间为空，删除房间
    if (room.participants.empty()) {
        rooms_.erase(room_it);
        std::cout << "房间 " << room_id << " 已空，删除" << std::endl;
    }
}

std::shared_ptr<PeerConnection> SFUServer::GetParticipant(
    const std::string& room_id,
    const std::string& user_id
) {
    std::lock_guard<std::mutex> lock(rooms_mutex_);

    auto room_it = rooms_.find(room_id);
    if (room_it == rooms_.end()) {
        return nullptr;
    }

    auto pc_it = room_it->second.participants.find(user_id);
    if (pc_it == room_it->second.participants.end()) {
        return nullptr;
    }

    return pc_it->second;
}

std::vector<std::string> SFUServer::GetRoomParticipants(const std::string& room_id) {
    std::lock_guard<std::mutex> lock(rooms_mutex_);

    std::vector<std::string> participants;

    auto room_it = rooms_.find(room_id);
    if (room_it == rooms_.end()) {
        return participants;
    }

    for (const auto& pair : room_it->second.participants) {
        participants.push_back(pair.first);
    }

    return participants;
}
