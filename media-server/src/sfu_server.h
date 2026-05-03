#ifndef SFU_SERVER_H
#define SFU_SERVER_H

#include <memory>
#include <string>
#include <map>
#include <mutex>

namespace webrtc {
    class PeerConnectionFactoryInterface;
    class TaskQueueFactory;
}

namespace rtc {
    class Thread;
}

class PeerConnection;
class MediaRouter;
class SignalingClient;

struct Room {
    std::string id;
    std::map<std::string, std::shared_ptr<PeerConnection>> participants;
};

class SFUServer {
public:
    static SFUServer& Instance();
    
    bool Initialize();
    void Run();
    void Shutdown();
    
    std::shared_ptr<PeerConnection> CreateParticipant(
        const std::string& room_id,
        const std::string& user_id
    );
    
    void RemoveParticipant(const std::string& room_id, const std::string& user_id);
    
    std::shared_ptr<PeerConnection> GetParticipant(
        const std::string& room_id,
        const std::string& user_id
    );
    
    std::vector<std::string> GetRoomParticipants(const std::string& room_id);
    
    rtc::Thread* network_thread() const { return network_thread_.get(); }
    rtc::Thread* worker_thread() const { return worker_thread_.get(); }
    rtc::Thread* signaling_thread() const { return signaling_thread_.get(); }
    webrtc::PeerConnectionFactoryInterface* peer_connection_factory() const { 
        return peer_connection_factory_.get(); 
    }
    MediaRouter* media_router() const { return media_router_.get(); }

private:
    SFUServer();
    ~SFUServer();
    SFUServer(const SFUServer&) = delete;
    SFUServer& operator=(const SFUServer&) = delete;
    
    bool CreatePeerConnectionFactory();
    void InitializeMediaRouter();
    void InitializeSignalingClient();
    
    std::unique_ptr<rtc::Thread> network_thread_;
    std::unique_ptr<rtc::Thread> worker_thread_;
    std::unique_ptr<rtc::Thread> signaling_thread_;
    std::unique_ptr<webrtc::PeerConnectionFactoryInterface> peer_connection_factory_;
    std::unique_ptr<webrtc::TaskQueueFactory> task_queue_factory_;
    
    std::map<std::string, Room> rooms_;
    std::mutex rooms_mutex_;
    
    std::unique_ptr<MediaRouter> media_router_;
    std::unique_ptr<SignalingClient> signaling_client_;
    
    bool initialized_;
};

#endif // SFU_SERVER_H
