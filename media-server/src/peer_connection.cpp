#include "peer_connection.h"

#include <iostream>
#include <sstream>

#include "media_router.h"
#include "api/jsep.h"
#include "api/media_stream_interface.h"
#include "api/rtp_receiver_interface.h"
#include "api/rtp_sender_interface.h"
#include "rtc_base/checks.h"

// PeerConnectionObserver 实现
void PeerConnectionObserver::OnSignalingChange(
    webrtc::PeerConnectionInterface::SignalingState new_state
) {
    if (on_signaling_change_) {
        on_signaling_change_(new_state);
    }
}

void PeerConnectionObserver::OnAddStream(
    rtc::scoped_refptr<webrtc::MediaStreamInterface> stream
) {
    std::cout << "OnAddStream: " << stream->id() << std::endl;
}

void PeerConnectionObserver::OnRemoveStream(
    rtc::scoped_refptr<webrtc::MediaStreamInterface> stream
) {
    std::cout << "OnRemoveStream: " << stream->id() << std::endl;
}

void PeerConnectionObserver::OnDataChannel(
    rtc::scoped_refptr<webrtc::DataChannelInterface> data_channel
) {
    if (on_data_channel_) {
        on_data_channel_(data_channel);
    }
}

void PeerConnectionObserver::OnRenegotiationNeeded() {
    std::cout << "OnRenegotiationNeeded" << std::endl;
}

void PeerConnectionObserver::OnIceConnectionChange(
    webrtc::PeerConnectionInterface::IceConnectionState new_state
) {
    if (on_ice_connection_change_) {
        on_ice_connection_change_(new_state);
    }
}

void PeerConnectionObserver::OnStandardizedIceConnectionChange(
    webrtc::PeerConnectionInterface::IceConnectionState new_state
) {
    OnIceConnectionChange(new_state);
}

void PeerConnectionObserver::OnConnectionChange(
    webrtc::PeerConnectionInterface::PeerConnectionState new_state
) {
    std::cout << "OnConnectionChange: " << static_cast<int>(new_state) << std::endl;
}

void PeerConnectionObserver::OnIceGatheringChange(
    webrtc::PeerConnectionInterface::IceGatheringState new_state
) {
    std::cout << "OnIceGatheringChange: " << static_cast<int>(new_state) << std::endl;
}

void PeerConnectionObserver::OnIceCandidate(
    const webrtc::IceCandidateInterface* candidate
) {
    if (on_ice_candidate_) {
        on_ice_candidate_(candidate);
    }
}

void PeerConnectionObserver::OnIceCandidatesRemoved(
    const std::vector<cricket::Candidate>& candidates
) {
    std::cout << "OnIceCandidatesRemoved: " << candidates.size() << " candidates" << std::endl;
}

void PeerConnectionObserver::OnIceConnectionReceivingChange(bool receiving) {
    std::cout << "OnIceConnectionReceivingChange: " << (receiving ? "true" : "false") << std::endl;
}

void PeerConnectionObserver::OnAddTrack(
    rtc::scoped_refptr<webrtc::RtpReceiverInterface> receiver,
    const std::vector<rtc::scoped_refptr<webrtc::MediaStreamInterface>>& streams
) {
    if (on_add_track_) {
        on_add_track_(receiver, streams);
    }
}

void PeerConnectionObserver::OnRemoveTrack(
    rtc::scoped_refptr<webrtc::RtpReceiverInterface> receiver
) {
    if (on_remove_track_) {
        on_remove_track_(receiver);
    }
}

void PeerConnectionObserver::OnInterestingUsage(int usage_pattern) {
    std::cout << "OnInterestingUsage: " << usage_pattern << std::endl;
}

// CreateSessionDescriptionObserver 实现
rtc::scoped_refptr<CreateSessionDescriptionObserver> CreateSessionDescriptionObserver::Create(
    SuccessCallback success,
    FailureCallback failure
) {
    return rtc::scoped_refptr<CreateSessionDescriptionObserver>(
        new CreateSessionDescriptionObserver(std::move(success), std::move(failure))
    );
}

CreateSessionDescriptionObserver::CreateSessionDescriptionObserver(
    SuccessCallback success,
    FailureCallback failure
) : success_(std::move(success)), failure_(std::move(failure)) {}

void CreateSessionDescriptionObserver::OnSuccess(webrtc::SessionDescriptionInterface* desc) {
    if (success_) {
        success_(desc);
    }
}

void CreateSessionDescriptionObserver::OnFailure(webrtc::RTCError error) {
    if (failure_) {
        failure_(error.message());
    }
}

// SetSessionDescriptionObserver 实现
rtc::scoped_refptr<SetSessionDescriptionObserver> SetSessionDescriptionObserver::Create(
    SuccessCallback success,
    FailureCallback failure
) {
    return rtc::scoped_refptr<SetSessionDescriptionObserver>(
        new SetSessionDescriptionObserver(std::move(success), std::move(failure))
    );
}

SetSessionDescriptionObserver::SetSessionDescriptionObserver(
    SuccessCallback success,
    FailureCallback failure
) : success_(std::move(success)), failure_(std::move(failure)) {}

void SetSessionDescriptionObserver::OnSuccess() {
    if (success_) {
        success_();
    }
}

void SetSessionDescriptionObserver::OnFailure(webrtc::RTCError error) {
    if (failure_) {
        failure_(error.message());
    }
}

// PeerConnection 实现
PeerConnection::PeerConnection(
    const std::string& room_id,
    const std::string& user_id,
    webrtc::PeerConnectionFactoryInterface* factory,
    MediaRouter* media_router
) : room_id_(room_id),
    user_id_(user_id),
    peer_connection_factory_(factory),
    media_router_(media_router),
    initialized_(false) {
    
    observer_ = std::make_unique<PeerConnectionObserver>();
}

PeerConnection::~PeerConnection() {
    Close();
}

bool PeerConnection::Initialize(
    const webrtc::PeerConnectionInterface::RTCConfiguration& config
) {
    if (initialized_) {
        return true;
    }

    std::cout << "初始化 PeerConnection for user: " << user_id_ << std::endl;

    // 设置观察者回调
    observer_->SetOnIceCandidate(
        [this](const webrtc::IceCandidateInterface* candidate) {
            OnIceCandidate(candidate);
        }
    );

    observer_->SetOnIceConnectionChange(
        [this](webrtc::PeerConnectionInterface::IceConnectionState state) {
            OnIceConnectionChange(state);
        }
    );

    observer_->SetOnAddTrack(
        [this](
            rtc::scoped_refptr<webrtc::RtpReceiverInterface> receiver,
            const std::vector<rtc::scoped_refptr<webrtc::MediaStreamInterface>>& streams
        ) {
            OnAddTrack(receiver, streams);
        }
    );

    observer_->SetOnRemoveTrack(
        [this](rtc::scoped_refptr<webrtc::RtpReceiverInterface> receiver) {
            OnRemoveTrack(receiver);
        }
    );

    // 创建 PeerConnection
    webrtc::PeerConnectionDependencies dependencies(observer_.get());
    
    peer_connection_ = peer_connection_factory_->CreatePeerConnection(
        config,
        std::move(dependencies)
    );

    if (!peer_connection_) {
        std::cerr << "无法创建 PeerConnection" << std::endl;
        return false;
    }

    initialized_ = true;
    std::cout << "PeerConnection 初始化成功 for user: " << user_id_ << std::endl;

    return true;
}

void PeerConnection::CreateOffer(SDPReadyCallback on_ready) {
    if (!peer_connection_) {
        std::cerr << "PeerConnection 未初始化" << std::endl;
        return;
    }

    std::cout << "创建 Offer for user: " << user_id_ << std::endl;

    webrtc::PeerConnectionInterface::RTCOfferAnswerOptions options;
    
    auto observer = CreateSessionDescriptionObserver::Create(
        [this, on_ready](webrtc::SessionDescriptionInterface* desc) {
            OnCreateOfferSuccess(desc, on_ready);
        },
        [this](const std::string& error) {
            OnSDPError(error);
        }
    );

    peer_connection_->CreateOffer(observer, options);
}

void PeerConnection::CreateAnswer(SDPReadyCallback on_ready) {
    if (!peer_connection_) {
        std::cerr << "PeerConnection 未初始化" << std::endl;
        return;
    }

    std::cout << "创建 Answer for user: " << user_id_ << std::endl;

    webrtc::PeerConnectionInterface::RTCOfferAnswerOptions options;
    
    auto observer = CreateSessionDescriptionObserver::Create(
        [this, on_ready](webrtc::SessionDescriptionInterface* desc) {
            OnCreateAnswerSuccess(desc, on_ready);
        },
        [this](const std::string& error) {
            OnSDPError(error);
        }
    );

    peer_connection_->CreateAnswer(observer, options);
}

bool PeerConnection::SetRemoteDescription(
    const std::string& type,
    const std::string& sdp
) {
    if (!peer_connection_) {
        std::cerr << "PeerConnection 未初始化" << std::endl;
        return false;
    }

    std::cout << "设置远程描述 for user: " << user_id_ << ", type: " << type << std::endl;

    webrtc::SdpParseError error;
    std::unique_ptr<webrtc::SessionDescriptionInterface> desc(
        webrtc::CreateSessionDescription(type, sdp, &error)
    );

    if (!desc) {
        std::cerr << "解析 SDP 失败: " << error.description << std::endl;
        return false;
    }

    auto observer = SetSessionDescriptionObserver::Create(
        [this]() {
            OnSetRemoteDescriptionSuccess();
        },
        [this](const std::string& error) {
            OnSDPError(error);
        }
    );

    peer_connection_->SetRemoteDescription(observer, desc.release());

    return true;
}

bool PeerConnection::AddIceCandidate(
    const std::string& sdp_mid,
    int sdp_mline_index,
    const std::string& candidate
) {
    if (!peer_connection_) {
        std::cerr << "PeerConnection 未初始化" << std::endl;
        return false;
    }

    std::cout << "添加 ICE candidate for user: " << user_id_ << std::endl;

    webrtc::SdpParseError error;
    std::unique_ptr<webrtc::IceCandidateInterface> ice_candidate(
        webrtc::CreateIceCandidate(sdp_mid, sdp_mline_index, candidate, &error)
    );

    if (!ice_candidate) {
        std::cerr << "解析 ICE candidate 失败: " << error.description << std::endl;
        return false;
    }

    return peer_connection_->AddIceCandidate(ice_candidate.get());
}

void PeerConnection::Close() {
    if (!initialized_) {
        return;
    }

    std::cout << "关闭 PeerConnection for user: " << user_id_ << std::endl;

    // 关闭所有发送者
    for (auto& pair : outgoing_senders_) {
        if (pair.second) {
            peer_connection_->RemoveTrack(pair.second);
        }
    }
    outgoing_senders_.clear();

    // 关闭 PeerConnection
    if (peer_connection_) {
        peer_connection_->Close();
        peer_connection_ = nullptr;
    }

    incoming_tracks_.clear();
    initialized_ = false;
}

void PeerConnection::OnIceCandidate(const webrtc::IceCandidateInterface* candidate) {
    if (!on_ice_candidate_) {
        return;
    }

    std::string sdp;
    if (!candidate->ToString(&sdp)) {
        std::cerr << "无法序列化 ICE candidate" << std::endl;
        return;
    }

    on_ice_candidate_(candidate->sdp_mid(), candidate->sdp_mline_index(), sdp);
}

void PeerConnection::OnIceConnectionChange(
    webrtc::PeerConnectionInterface::IceConnectionState state
) {
    std::string state_str;
    
    switch (state) {
        case webrtc::PeerConnectionInterface::kIceConnectionNew:
            state_str = "new";
            break;
        case webrtc::PeerConnectionInterface::kIceConnectionChecking:
            state_str = "checking";
            break;
        case webrtc::PeerConnectionInterface::kIceConnectionConnected:
            state_str = "connected";
            break;
        case webrtc::PeerConnectionInterface::kIceConnectionCompleted:
            state_str = "completed";
            break;
        case webrtc::PeerConnectionInterface::kIceConnectionFailed:
            state_str = "failed";
            break;
        case webrtc::PeerConnectionInterface::kIceConnectionDisconnected:
            state_str = "disconnected";
            break;
        case webrtc::PeerConnectionInterface::kIceConnectionClosed:
            state_str = "closed";
            break;
        default:
            state_str = "unknown";
            break;
    }

    std::cout << "ICE 连接状态变化 for user " << user_id_ << ": " << state_str << std::endl;

    if (on_connection_state_change_) {
        on_connection_state_change_(state_str);
    }
}

void PeerConnection::OnAddTrack(
    rtc::scoped_refptr<webrtc::RtpReceiverInterface> receiver,
    const std::vector<rtc::scoped_refptr<webrtc::MediaStreamInterface>>& streams
) {
    auto track = receiver->track();
    if (!track) {
        return;
    }

    std::string track_id = track->id();
    std::string stream_id = streams.empty() ? "" : streams[0]->id();
    std::string kind = track->kind();

    std::cout << "添加轨道: " << track_id << " (" << kind << ") for user: " << user_id_ << std::endl;

    // 存储轨道信息
    TrackInfo info;
    info.track_id = track_id;
    info.stream_id = stream_id;
    info.kind = kind;
    info.track = track.get();
    incoming_tracks_[track_id] = info;

    // 注册到媒体路由器
    if (media_router_) {
        media_router_->RegisterTrack(
            room_id_,
            user_id_,
            track_id,
            stream_id,
            kind,
            track
        );
    }

    if (on_track_added_) {
        on_track_added_(track_id, stream_id, kind);
    }
}

void PeerConnection::OnRemoveTrack(rtc::scoped_refptr<webrtc::RtpReceiverInterface> receiver) {
    auto track = receiver->track();
    if (!track) {
        return;
    }

    std::string track_id = track->id();
    
    std::cout << "移除轨道: " << track_id << " for user: " << user_id_ << std::endl;

    // 从媒体路由器注销
    if (media_router_) {
        media_router_->UnregisterTrack(room_id_, user_id_, track_id);
    }

    // 从本地存储移除
    incoming_tracks_.erase(track_id);

    if (on_track_removed_) {
        on_track_removed_(track_id, "", track->kind());
    }
}

void PeerConnection::OnCreateOfferSuccess(
    webrtc::SessionDescriptionInterface* desc,
    SDPReadyCallback on_ready
) {
    std::cout << "Offer 创建成功 for user: " << user_id_ << std::endl;

    auto observer = SetSessionDescriptionObserver::Create(
        [this, desc, on_ready]() {
            std::string sdp;
            desc->ToString(&sdp);
            
            if (on_ready) {
                on_ready(desc->type(), sdp);
            }
        },
        [this](const std::string& error) {
            OnSDPError(error);
        }
    );

    peer_connection_->SetLocalDescription(observer, desc);
}

void PeerConnection::OnCreateAnswerSuccess(
    webrtc::SessionDescriptionInterface* desc,
    SDPReadyCallback on_ready
) {
    std::cout << "Answer 创建成功 for user: " << user_id_ << std::endl;

    auto observer = SetSessionDescriptionObserver::Create(
        [this, desc, on_ready]() {
            std::string sdp;
            desc->ToString(&sdp);
            
            if (on_ready) {
                on_ready(desc->type(), sdp);
            }
        },
        [this](const std::string& error) {
            OnSDPError(error);
        }
    );

    peer_connection_->SetLocalDescription(observer, desc);
}

void PeerConnection::OnSetLocalDescriptionSuccess() {
    std::cout << "本地描述设置成功 for user: " << user_id_ << std::endl;
}

void PeerConnection::OnSetRemoteDescriptionSuccess() {
    std::cout << "远程描述设置成功 for user: " << user_id_ << std::endl;
}

void PeerConnection::OnSDPError(const std::string& error) {
    std::cerr << "SDP 操作失败 for user " << user_id_ << ": " << error << std::endl;
}

bool PeerConnection::AddOutgoingTrack(
    const std::string& track_id,
    rtc::scoped_refptr<webrtc::MediaStreamTrackInterface> track
) {
    if (!peer_connection_ || !track) {
        return false;
    }

    std::cout << "添加出站轨道: " << track_id << " for user: " << user_id_ << std::endl;

    webrtc::RtpTransceiverInit init;
    init.stream_ids = { "stream_" + user_id_ };
    init.direction = webrtc::RtpTransceiverDirection::kSendOnly;

    auto result = peer_connection_->AddTrack(track, init.stream_ids);
    if (!result.ok()) {
        std::cerr << "添加轨道失败: " << result.error().message() << std::endl;
        return false;
    }

    outgoing_senders_[track_id] = result.value();
    return true;
}

bool PeerConnection::RemoveOutgoingTrack(const std::string& track_id) {
    if (!peer_connection_) {
        return false;
    }

    auto it = outgoing_senders_.find(track_id);
    if (it == outgoing_senders_.end()) {
        return false;
    }

    std::cout << "移除出站轨道: " << track_id << " for user: " << user_id_ << std::endl;

    auto result = peer_connection_->RemoveTrack(it->second);
    if (!result.ok()) {
        std::cerr << "移除轨道失败: " << result.error().message() << std::endl;
        return false;
    }

    outgoing_senders_.erase(it);
    return true;
}
