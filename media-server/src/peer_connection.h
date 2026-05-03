#ifndef PEER_CONNECTION_H
#define PEER_CONNECTION_H

#include <memory>
#include <string>
#include <map>
#include <functional>

#include "api/peer_connection_interface.h"
#include "api/media_stream_interface.h"
#include "api/scoped_refptr.h"
#include "rtc_base/thread.h"

class MediaRouter;

struct TrackInfo {
    std::string track_id;
    std::string stream_id;
    std::string kind; // "audio" or "video"
    webrtc::MediaStreamTrackInterface* track;
};

class PeerConnectionObserver : public webrtc::PeerConnectionObserver {
public:
    using OnIceCandidateCallback = std::function<void(const webrtc::IceCandidateInterface*)>;
    using OnIceConnectionChangeCallback = std::function<void(webrtc::PeerConnectionInterface::IceConnectionState)>;
    using OnAddTrackCallback = std::function<void(rtc::scoped_refptr<webrtc::RtpReceiverInterface>, const std::vector<rtc::scoped_refptr<webrtc::MediaStreamInterface>>&)>;
    using OnRemoveTrackCallback = std::function<void(rtc::scoped_refptr<webrtc::RtpReceiverInterface>)>;
    using OnDataChannelCallback = std::function<void(rtc::scoped_refptr<webrtc::DataChannelInterface>)>;
    using OnSignalingChangeCallback = std::function<void(webrtc::PeerConnectionInterface::SignalingState)>;

    void SetOnIceCandidateCallback(OnIceCandidateCallback callback) {
        on_ice_candidate_ = callback;
    }

    void SetOnIceConnectionChangeCallback(OnIceConnectionChangeCallback callback) {
        on_ice_connection_change_ = callback;
    }

    void SetOnAddTrackCallback(OnAddTrackCallback callback) {
        on_add_track_ = callback;
    }

    void SetOnRemoveTrackCallback(OnRemoveTrackCallback callback) {
        on_remove_track_ = callback;
    }

    void SetOnDataChannelCallback(OnDataChannelCallback callback) {
        on_data_channel_ = callback;
    }

    void SetOnSignalingChangeCallback(OnSignalingChangeCallback callback) {
        on_signaling_change_ = callback;
    }

    // PeerConnectionObserver 接口实现
    void OnSignalingChange(webrtc::PeerConnectionInterface::SignalingState new_state) override;
    void OnAddStream(rtc::scoped_refptr<webrtc::MediaStreamInterface> stream) override;
    void OnRemoveStream(rtc::scoped_refptr<webrtc::MediaStreamInterface> stream) override;
    void OnDataChannel(rtc::scoped_refptr<webrtc::DataChannelInterface> data_channel) override;
    void OnRenegotiationNeeded() override;
    void OnIceConnectionChange(webrtc::PeerConnectionInterface::IceConnectionState new_state) override;
    void OnStandardizedIceConnectionChange(webrtc::PeerConnectionInterface::IceConnectionState new_state) override;
    void OnConnectionChange(webrtc::PeerConnectionInterface::PeerConnectionState new_state) override;
    void OnIceGatheringChange(webrtc::PeerConnectionInterface::IceGatheringState new_state) override;
    void OnIceCandidate(const webrtc::IceCandidateInterface* candidate) override;
    void OnIceCandidatesRemoved(const std::vector<cricket::Candidate>& candidates) override;
    void OnIceConnectionReceivingChange(bool receiving) override;
    void OnAddTrack(rtc::scoped_refptr<webrtc::RtpReceiverInterface> receiver, const std::vector<rtc::scoped_refptr<webrtc::MediaStreamInterface>>& streams) override;
    void OnRemoveTrack(rtc::scoped_refptr<webrtc::RtpReceiverInterface> receiver) override;
    void OnInterestingUsage(int usage_pattern) override;

private:
    OnIceCandidateCallback on_ice_candidate_;
    OnIceConnectionChangeCallback on_ice_connection_change_;
    OnAddTrackCallback on_add_track_;
    OnRemoveTrackCallback on_remove_track_;
    OnDataChannelCallback on_data_channel_;
    OnSignalingChangeCallback on_signaling_change_;
};

class CreateSessionDescriptionObserver : public webrtc::CreateSessionDescriptionObserver {
public:
    using SuccessCallback = std::function<void(webrtc::SessionDescriptionInterface*)>;
    using FailureCallback = std::function<void(const std::string&)>;

    static rtc::scoped_refptr<CreateSessionDescriptionObserver> Create(
        SuccessCallback success,
        FailureCallback failure
    );

    void OnSuccess(webrtc::SessionDescriptionInterface* desc) override;
    void OnFailure(webrtc::RTCError error) override;

protected:
    CreateSessionDescriptionObserver(SuccessCallback success, FailureCallback failure);
    ~CreateSessionDescriptionObserver() override = default;

private:
    SuccessCallback success_;
    FailureCallback failure_;
};

class SetSessionDescriptionObserver : public webrtc::SetSessionDescriptionObserver {
public:
    using SuccessCallback = std::function<void()>;
    using FailureCallback = std::function<void(const std::string&)>;

    static rtc::scoped_refptr<SetSessionDescriptionObserver> Create(
        SuccessCallback success,
        FailureCallback failure
    );

    void OnSuccess() override;
    void OnFailure(webrtc::RTCError error) override;

protected:
    SetSessionDescriptionObserver(SuccessCallback success, FailureCallback failure);
    ~SetSessionDescriptionObserver() override = default;

private:
    SuccessCallback success_;
    FailureCallback failure_;
};

class PeerConnection {
public:
    using SDPReadyCallback = std::function<void(const std::string& type, const std::string& sdp)>;
    using IceCandidateCallback = std::function<void(const std::string& sdp_mid, int sdp_mline_index, const std::string& candidate)>;
    using StateChangeCallback = std::function<void(const std::string& state)>;
    using TrackCallback = std::function<void(const std::string& track_id, const std::string& stream_id, const std::string& kind)>;

    PeerConnection(
        const std::string& room_id,
        const std::string& user_id,
        webrtc::PeerConnectionFactoryInterface* factory,
        MediaRouter* media_router
    );
    
    ~PeerConnection();

    bool Initialize(const webrtc::PeerConnectionInterface::RTCConfiguration& config);
    
    void CreateOffer(SDPReadyCallback on_ready);
    void CreateAnswer(SDPReadyCallback on_ready);
    
    bool SetRemoteDescription(const std::string& type, const std::string& sdp);
    bool AddIceCandidate(const std::string& sdp_mid, int sdp_mline_index, const std::string& candidate);
    
    void Close();
    
    std::string room_id() const { return room_id_; }
    std::string user_id() const { return user_id_; }
    
    webrtc::PeerConnectionInterface* peer_connection() const { return peer_connection_.get(); }
    
    const std::map<std::string, TrackInfo>& incoming_tracks() const { return incoming_tracks_; }
    const std::map<std::string, rtc::scoped_refptr<webrtc::RtpSenderInterface>>& outgoing_senders() const { 
        return outgoing_senders_; 
    }
    
    void SetOnIceCandidate(IceCandidateCallback callback) { on_ice_candidate_ = callback; }
    void SetOnConnectionStateChange(StateChangeCallback callback) { on_connection_state_change_ = callback; }
    void SetOnTrackAdded(TrackCallback callback) { on_track_added_ = callback; }
    void SetOnTrackRemoved(TrackCallback callback) { on_track_removed_ = callback; }
    
    bool AddOutgoingTrack(const std::string& track_id, rtc::scoped_refptr<webrtc::MediaStreamTrackInterface> track);
    bool RemoveOutgoingTrack(const std::string& track_id);

private:
    void OnIceCandidate(const webrtc::IceCandidateInterface* candidate);
    void OnIceConnectionChange(webrtc::PeerConnectionInterface::IceConnectionState state);
    void OnAddTrack(
        rtc::scoped_refptr<webrtc::RtpReceiverInterface> receiver,
        const std::vector<rtc::scoped_refptr<webrtc::MediaStreamInterface>>& streams
    );
    void OnRemoveTrack(rtc::scoped_refptr<webrtc::RtpReceiverInterface> receiver);
    
    void OnCreateOfferSuccess(webrtc::SessionDescriptionInterface* desc, SDPReadyCallback on_ready);
    void OnCreateAnswerSuccess(webrtc::SessionDescriptionInterface* desc, SDPReadyCallback on_ready);
    void OnSetLocalDescriptionSuccess();
    void OnSetRemoteDescriptionSuccess();
    void OnSDPError(const std::string& error);

    std::string room_id_;
    std::string user_id_;
    
    webrtc::PeerConnectionFactoryInterface* peer_connection_factory_;
    rtc::scoped_refptr<webrtc::PeerConnectionInterface> peer_connection_;
    std::unique_ptr<PeerConnectionObserver> observer_;
    
    MediaRouter* media_router_;
    
    std::map<std::string, TrackInfo> incoming_tracks_;
    std::map<std::string, rtc::scoped_refptr<webrtc::RtpSenderInterface>> outgoing_senders_;
    
    IceCandidateCallback on_ice_candidate_;
    StateChangeCallback on_connection_state_change_;
    TrackCallback on_track_added_;
    TrackCallback on_track_removed_;
    
    bool initialized_;
};

#endif // PEER_CONNECTION_H
