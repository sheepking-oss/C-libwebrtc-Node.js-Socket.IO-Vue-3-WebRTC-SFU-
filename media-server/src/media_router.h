#ifndef MEDIA_ROUTER_H
#define MEDIA_ROUTER_H

#include <memory>
#include <string>
#include <map>
#include <set>
#include <mutex>
#include <vector>

#include "api/media_stream_interface.h"
#include "api/rtp_sender_interface.h"
#include "rtc_base/scoped_ref_ptr.h"

class PeerConnection;

struct MediaTrack {
    std::string track_id;
    std::string stream_id;
    std::string kind; // "audio" or "video"
    std::string source_user_id;
    std::string room_id;
    rtc::scoped_refptr<webrtc::MediaStreamTrackInterface> track;
};

struct Subscription {
    std::string subscriber_user_id;
    std::string publisher_user_id;
    std::string track_id;
    std::string room_id;
    rtc::scoped_refptr<webrtc::RtpSenderInterface> sender;
};

class MediaRouter {
public:
    MediaRouter();
    ~MediaRouter();

    void RegisterTrack(
        const std::string& room_id,
        const std::string& user_id,
        const std::string& track_id,
        const std::string& stream_id,
        const std::string& kind,
        rtc::scoped_refptr<webrtc::MediaStreamTrackInterface> track
    );

    void UnregisterTrack(
        const std::string& room_id,
        const std::string& user_id,
        const std::string& track_id
    );

    void SubscribeToTrack(
        const std::string& room_id,
        const std::string& subscriber_user_id,
        const std::string& publisher_user_id,
        const std::string& track_id,
        PeerConnection* subscriber_pc
    );

    void UnsubscribeFromTrack(
        const std::string& room_id,
        const std::string& subscriber_user_id,
        const std::string& publisher_user_id,
        const std::string& track_id
    );

    void UnsubscribeAllFromUser(
        const std::string& room_id,
        const std::string& user_id
    );

    void UnsubscribeUserFromAll(
        const std::string& room_id,
        const std::string& user_id
    );

    std::vector<std::shared_ptr<MediaTrack>> GetRoomTracks(const std::string& room_id);

    std::vector<std::shared_ptr<MediaTrack>> GetUserTracks(
        const std::string& room_id,
        const std::string& user_id
    );

    void OnUserJoined(
        const std::string& room_id,
        const std::string& user_id,
        PeerConnection* pc
    );

    void OnUserLeft(
        const std::string& room_id,
        const std::string& user_id
    );

    bool ForwardTrackToSubscriber(
        const std::shared_ptr<MediaTrack>& track,
        PeerConnection* subscriber_pc
    );

private:
    std::string GenerateSubscriptionKey(
        const std::string& room_id,
        const std::string& subscriber,
        const std::string& publisher,
        const std::string& track_id
    );

    std::string GenerateTrackKey(
        const std::string& room_id,
        const std::string& user_id,
        const std::string& track_id
    );

    std::map<std::string, std::shared_ptr<MediaTrack>> tracks_;
    std::map<std::string, std::shared_ptr<Subscription>> subscriptions_;
    
    std::map<std::string, std::set<std::string>> room_tracks_;
    std::map<std::string, std::set<std::string>> user_tracks_;
    
    std::mutex mutex_;
};

#endif // MEDIA_ROUTER_H
