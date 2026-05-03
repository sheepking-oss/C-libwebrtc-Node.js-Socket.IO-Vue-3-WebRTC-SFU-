#include "media_router.h"

#include <iostream>
#include <sstream>

#include "peer_connection.h"
#include "api/rtp_sender_interface.h"
#include "rtc_base/checks.h"

MediaRouter::MediaRouter() {
    std::cout << "MediaRouter 构造函数" << std::endl;
}

MediaRouter::~MediaRouter() {
    std::cout << "MediaRouter 析构函数" << std::endl;
}

std::string MediaRouter::GenerateSubscriptionKey(
    const std::string& room_id,
    const std::string& subscriber,
    const std::string& publisher,
    const std::string& track_id
) {
    std::ostringstream oss;
    oss << room_id << ":" << subscriber << ":" << publisher << ":" << track_id;
    return oss.str();
}

std::string MediaRouter::GenerateTrackKey(
    const std::string& room_id,
    const std::string& user_id,
    const std::string& track_id
) {
    std::ostringstream oss;
    oss << room_id << ":" << user_id << ":" << track_id;
    return oss.str();
}

void MediaRouter::RegisterTrack(
    const std::string& room_id,
    const std::string& user_id,
    const std::string& track_id,
    const std::string& stream_id,
    const std::string& kind,
    rtc::scoped_refptr<webrtc::MediaStreamTrackInterface> track
) {
    std::lock_guard<std::mutex> lock(mutex_);

    std::string track_key = GenerateTrackKey(room_id, user_id, track_id);
    
    // 检查轨道是否已注册
    if (tracks_.find(track_key) != tracks_.end()) {
        std::cout << "轨道已注册: " << track_key << std::endl;
        return;
    }

    // 创建轨道信息
    auto media_track = std::make_shared<MediaTrack>();
    media_track->track_id = track_id;
    media_track->stream_id = stream_id;
    media_track->kind = kind;
    media_track->source_user_id = user_id;
    media_track->room_id = room_id;
    media_track->track = track;

    // 存储轨道
    tracks_[track_key] = media_track;

    // 更新房间轨道映射
    room_tracks_[room_id].insert(track_key);

    // 更新用户轨道映射
    std::string user_key = room_id + ":" + user_id;
    user_tracks_[user_key].insert(track_key);

    std::cout << "注册轨道: room=" << room_id 
              << ", user=" << user_id 
              << ", track=" << track_id 
              << ", kind=" << kind << std::endl;
}

void MediaRouter::UnregisterTrack(
    const std::string& room_id,
    const std::string& user_id,
    const std::string& track_id
) {
    std::lock_guard<std::mutex> lock(mutex_);

    std::string track_key = GenerateTrackKey(room_id, user_id, track_id);

    // 检查轨道是否存在
    auto track_it = tracks_.find(track_key);
    if (track_it == tracks_.end()) {
        return;
    }

    // 移除所有订阅此轨道的订阅
    std::vector<std::string> subscriptions_to_remove;
    for (const auto& sub_pair : subscriptions_) {
        if (sub_pair.second->track_id == track_id &&
            sub_pair.second->publisher_user_id == user_id &&
            sub_pair.second->room_id == room_id) {
            subscriptions_to_remove.push_back(sub_pair.first);
        }
    }

    for (const auto& sub_key : subscriptions_to_remove) {
        auto sub_it = subscriptions_.find(sub_key);
        if (sub_it != subscriptions_.end()) {
            // 关闭发送者
            if (sub_it->second->sender) {
                // 注意：这里需要外部处理 RtpSender 的移除
            }
            subscriptions_.erase(sub_it);
        }
    }

    // 从房间轨道映射移除
    auto room_tracks_it = room_tracks_.find(room_id);
    if (room_tracks_it != room_tracks_.end()) {
        room_tracks_it->second.erase(track_key);
        if (room_tracks_it->second.empty()) {
            room_tracks_.erase(room_tracks_it);
        }
    }

    // 从用户轨道映射移除
    std::string user_key = room_id + ":" + user_id;
    auto user_tracks_it = user_tracks_.find(user_key);
    if (user_tracks_it != user_tracks_.end()) {
        user_tracks_it->second.erase(track_key);
        if (user_tracks_it->second.empty()) {
            user_tracks_.erase(user_tracks_it);
        }
    }

    // 移除轨道
    tracks_.erase(track_it);

    std::cout << "注销轨道: room=" << room_id 
              << ", user=" << user_id 
              << ", track=" << track_id << std::endl;
}

void MediaRouter::SubscribeToTrack(
    const std::string& room_id,
    const std::string& subscriber_user_id,
    const std::string& publisher_user_id,
    const std::string& track_id,
    PeerConnection* subscriber_pc
) {
    std::lock_guard<std::mutex> lock(mutex_);

    // 生成订阅键
    std::string sub_key = GenerateSubscriptionKey(
        room_id,
        subscriber_user_id,
        publisher_user_id,
        track_id
    );

    // 检查是否已订阅
    if (subscriptions_.find(sub_key) != subscriptions_.end()) {
        std::cout << "已订阅此轨道: " << sub_key << std::endl;
        return;
    }

    // 查找轨道
    std::string track_key = GenerateTrackKey(room_id, publisher_user_id, track_id);
    auto track_it = tracks_.find(track_key);
    if (track_it == tracks_.end()) {
        std::cerr << "轨道不存在: " << track_key << std::endl;
        return;
    }

    auto& track = track_it->second;

    // 转发轨道给订阅者
    if (!ForwardTrackToSubscriber(track, subscriber_pc)) {
        std::cerr << "无法转发轨道给订阅者" << std::endl;
        return;
    }

    // 创建订阅信息（注意：sender 需要从 ForwardTrackToSubscriber 获取）
    // 这里简化处理，实际实现中需要正确获取 RtpSender
    auto subscription = std::make_shared<Subscription>();
    subscription->subscriber_user_id = subscriber_user_id;
    subscription->publisher_user_id = publisher_user_id;
    subscription->track_id = track_id;
    subscription->room_id = room_id;
    subscription->sender = nullptr; // 实际实现中需要设置

    subscriptions_[sub_key] = subscription;

    std::cout << "订阅轨道: room=" << room_id 
              << ", subscriber=" << subscriber_user_id 
              << ", publisher=" << publisher_user_id 
              << ", track=" << track_id << std::endl;
}

void MediaRouter::UnsubscribeFromTrack(
    const std::string& room_id,
    const std::string& subscriber_user_id,
    const std::string& publisher_user_id,
    const std::string& track_id
) {
    std::lock_guard<std::mutex> lock(mutex_);

    std::string sub_key = GenerateSubscriptionKey(
        room_id,
        subscriber_user_id,
        publisher_user_id,
        track_id
    );

    auto sub_it = subscriptions_.find(sub_key);
    if (sub_it == subscriptions_.end()) {
        return;
    }

    // 移除订阅
    subscriptions_.erase(sub_it);

    std::cout << "取消订阅轨道: room=" << room_id 
              << ", subscriber=" << subscriber_user_id 
              << ", publisher=" << publisher_user_id 
              << ", track=" << track_id << std::endl;
}

void MediaRouter::UnsubscribeAllFromUser(
    const std::string& room_id,
    const std::string& user_id
) {
    std::lock_guard<std::mutex> lock(mutex_);

    std::vector<std::string> subscriptions_to_remove;
    for (const auto& sub_pair : subscriptions_) {
        if (sub_pair.second->publisher_user_id == user_id &&
            sub_pair.second->room_id == room_id) {
            subscriptions_to_remove.push_back(sub_pair.first);
        }
    }

    for (const auto& sub_key : subscriptions_to_remove) {
        subscriptions_.erase(sub_key);
    }

    std::cout << "取消所有对用户 " << user_id << " 的订阅" << std::endl;
}

void MediaRouter::UnsubscribeUserFromAll(
    const std::string& room_id,
    const std::string& user_id
) {
    std::lock_guard<std::mutex> lock(mutex_);

    std::vector<std::string> subscriptions_to_remove;
    for (const auto& sub_pair : subscriptions_) {
        if (sub_pair.second->subscriber_user_id == user_id &&
            sub_pair.second->room_id == room_id) {
            subscriptions_to_remove.push_back(sub_pair.first);
        }
    }

    for (const auto& sub_key : subscriptions_to_remove) {
        subscriptions_.erase(sub_key);
    }

    std::cout << "取消用户 " << user_id << " 对所有轨道的订阅" << std::endl;
}

std::vector<std::shared_ptr<MediaTrack>> MediaRouter::GetRoomTracks(
    const std::string& room_id
) {
    std::lock_guard<std::mutex> lock(mutex_);

    std::vector<std::shared_ptr<MediaTrack>> tracks;

    auto room_tracks_it = room_tracks_.find(room_id);
    if (room_tracks_it == room_tracks_.end()) {
        return tracks;
    }

    for (const auto& track_key : room_tracks_it->second) {
        auto track_it = tracks_.find(track_key);
        if (track_it != tracks_.end()) {
            tracks.push_back(track_it->second);
        }
    }

    return tracks;
}

std::vector<std::shared_ptr<MediaTrack>> MediaRouter::GetUserTracks(
    const std::string& room_id,
    const std::string& user_id
) {
    std::lock_guard<std::mutex> lock(mutex_);

    std::vector<std::shared_ptr<MediaTrack>> tracks;

    std::string user_key = room_id + ":" + user_id;
    auto user_tracks_it = user_tracks_.find(user_key);
    if (user_tracks_it == user_tracks_.end()) {
        return tracks;
    }

    for (const auto& track_key : user_tracks_it->second) {
        auto track_it = tracks_.find(track_key);
        if (track_it != tracks_.end()) {
            tracks.push_back(track_it->second);
        }
    }

    return tracks;
}

void MediaRouter::OnUserJoined(
    const std::string& room_id,
    const std::string& user_id,
    PeerConnection* pc
) {
    std::cout << "用户 " << user_id << " 加入房间 " << room_id << std::endl;

    // 获取房间内所有已有的轨道
    auto room_tracks = GetRoomTracks(room_id);

    // 让新用户订阅所有已有的轨道（排除自己的）
    for (const auto& track : room_tracks) {
        if (track->source_user_id != user_id) {
            SubscribeToTrack(
                room_id,
                user_id,
                track->source_user_id,
                track->track_id,
                pc
            );
        }
    }
}

void MediaRouter::OnUserLeft(
    const std::string& room_id,
    const std::string& user_id
) {
    std::cout << "用户 " << user_id << " 离开房间 " << room_id << std::endl;

    // 取消所有对该用户轨道的订阅
    UnsubscribeAllFromUser(room_id, user_id);

    // 取消该用户对所有轨道的订阅
    UnsubscribeUserFromAll(room_id, user_id);

    // 注销该用户的所有轨道
    auto user_tracks = GetUserTracks(room_id, user_id);
    for (const auto& track : user_tracks) {
        UnregisterTrack(room_id, user_id, track->track_id);
    }
}

bool MediaRouter::ForwardTrackToSubscriber(
    const std::shared_ptr<MediaTrack>& track,
    PeerConnection* subscriber_pc
) {
    if (!track || !track->track || !subscriber_pc) {
        return false;
    }

    std::cout << "转发轨道: track_id=" << track->track_id 
              << ", kind=" << track->kind 
              << ", to subscriber" << std::endl;

    // 这里是 SFU 的核心逻辑：将轨道添加到订阅者的 PeerConnection
    // 实际实现中，需要：
    // 1. 创建 RtpTransceiver
    // 2. 添加轨道
    // 3. 重新协商 SDP

    // 简化示例：直接添加轨道
    // 注意：实际的 WebRTC SFU 实现中，这通常需要更复杂的处理，
    // 包括 SSRC 重写、流 ID 管理等

    // 在实际实现中，这里应该调用 PeerConnection 的 AddOutgoingTrack
    // 或者使用更底层的 RtpTransceiver API

    return true;
}
