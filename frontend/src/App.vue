<template>
  <div class="app-container">
    <div v-if="!inRoom" class="lobby">
      <h1>WebRTC SFU 视频会议</h1>
      <div class="lobby-actions">
        <div class="form-group">
          <label>创建房间</label>
          <button @click="createRoom" class="btn primary">创建新房间</button>
        </div>
        <div class="divider">或</div>
        <div class="form-group">
          <label>加入房间</label>
          <input 
            v-model="joinRoomId" 
            type="text" 
            placeholder="输入房间号"
            class="input"
          />
          <button @click="joinRoom" class="btn secondary">加入房间</button>
        </div>
      </div>
      <div v-if="errorMessage" class="error-message">
        {{ errorMessage }}
      </div>
    </div>

    <div v-else class="room-container">
      <div class="room-header">
        <h2>房间号: {{ currentRoomId }}</h2>
        <div class="room-controls">
          <button 
            @click="toggleVideo" 
            :class="['btn', videoEnabled ? 'primary' : 'danger']"
          >
            {{ videoEnabled ? '关闭视频' : '开启视频' }}
          </button>
          <button 
            @click="toggleAudio" 
            :class="['btn', audioEnabled ? 'primary' : 'danger']"
          >
            {{ audioEnabled ? '关闭麦克风' : '开启麦克风' }}
          </button>
          <button 
            @click="toggleScreenShare" 
            :class="['btn', isScreenSharing ? 'warning' : 'primary']"
          >
            {{ isScreenSharing ? '停止共享' : '共享屏幕' }}
          </button>
          <button @click="leaveRoom" class="btn danger">离开房间</button>
        </div>
      </div>

      <div class="video-grid">
        <div class="video-container" v-if="localStream">
          <video 
            ref="localVideoRef" 
            autoplay 
            muted 
            playsinline
            class="video-player"
          ></video>
          <div class="video-label">我 (本地)</div>
        </div>

        <div 
          v-for="participant in remoteParticipants" 
          :key="participant.userId"
          class="video-container"
        >
          <video 
            :ref="el => setRemoteVideoRef(el, participant.userId)"
            autoplay 
            playsinline
            class="video-player"
          ></video>
          <div class="video-label">参与者 {{ participant.userId.slice(0, 4) }}</div>
        </div>
      </div>

      <div class="participants-list">
        <h3>参与者列表</h3>
        <ul>
          <li v-if="localUserId">我 ({{ localUserId.slice(0, 4) }})</li>
          <li v-for="participant in remoteParticipants" :key="participant.userId">
            参与者 {{ participant.userId.slice(0, 4) }}
          </li>
        </ul>
      </div>
    </div>
  </div>
</template>

<script setup>
import { ref, onMounted, onUnmounted, nextTick, watch } from 'vue'
import { io } from 'socket.io-client'

const socket = ref(null)
const inRoom = ref(false)
const currentRoomId = ref('')
const localUserId = ref('')
const joinRoomId = ref('')
const errorMessage = ref('')

const localStream = ref(null)
const localVideoRef = ref(null)
const videoEnabled = ref(true)
const audioEnabled = ref(true)
const isScreenSharing = ref(false)
const cameraStream = ref(null)
const screenStream = ref(null)

const remoteParticipants = ref([])
const remoteVideoRefs = ref({})
const peerConnections = ref({})
const remoteStreams = ref({})

const ICE_CONFIG = {
  iceServers: [
    { urls: 'stun:stun.l.google.com:19302' },
    { urls: 'stun:stun1.l.google.com:19302' }
  ],
  iceCandidatePoolSize: 10
}

const SIGNALING_SERVER = 'http://localhost:3001'

const bindStreamToVideo = (userId, stream) => {
  if (remoteVideoRefs.value[userId] && stream) {
    console.log(`绑定媒体流到视频元素: ${userId}`)
    remoteVideoRefs.value[userId].srcObject = stream
    remoteVideoRefs.value[userId].play().catch(err => {
      console.warn(`自动播放失败 ${userId}:`, err)
    })
  }
}

const setRemoteVideoRef = (el, userId) => {
  if (el) {
    console.log(`设置视频元素引用: ${userId}`)
    remoteVideoRefs.value[userId] = el
    
    if (remoteStreams.value[userId]) {
      bindStreamToVideo(userId, remoteStreams.value[userId])
    }
  } else {
    delete remoteVideoRefs.value[userId]
  }
}

const notifyReadyForCandidates = (targetId) => {
  if (socket.value && socket.value.connected) {
    console.log(`通知信令服务器已准备好接收来自 ${targetId} 的 ICE 候选者`)
    socket.value.emit('readyForCandidates', { targetId })
  }
}

const initializeSocket = () => {
  socket.value = io(SIGNALING_SERVER)
  
  socket.value.on('connect', () => {
    console.log('连接到信令服务器:', socket.value.id)
  })

  socket.value.on('userJoined', (data) => {
    console.log('用户加入:', data)
    handleUserJoined(data)
  })

  socket.value.on('userLeft', (data) => {
    console.log('用户离开:', data)
    handleUserLeft(data)
  })

  socket.value.on('offer', async (data) => {
    console.log('收到 SDP 提议:', data.fromId)
    await handleOffer(data)
  })

  socket.value.on('answer', async (data) => {
    console.log('收到 SDP 应答:', data.fromId)
    await handleAnswer(data)
  })

  socket.value.on('candidate', async (data) => {
    console.log('收到 ICE 候选者:', data.fromId)
    await handleCandidate(data)
  })

  socket.value.on('disconnect', () => {
    console.log('与信令服务器断开连接')
  })
}

const getLocalStream = async () => {
  try {
    cameraStream.value = await navigator.mediaDevices.getUserMedia({
      video: {
        width: { ideal: 1280 },
        height: { ideal: 720 }
      },
      audio: {
        echoCancellation: true,
        noiseSuppression: true
      }
    })
    localStream.value = cameraStream.value
    
    await nextTick()
    if (localVideoRef.value) {
      localVideoRef.value.srcObject = localStream.value
    }
    
    console.log('获取本地媒体流成功')
  } catch (error) {
    console.error('获取本地媒体流失败:', error)
    errorMessage.value = '无法访问摄像头和麦克风: ' + error.message
  }
}

const createRoom = async () => {
  if (!socket.value || !socket.value.connected) {
    errorMessage.value = '未连接到信令服务器'
    return
  }

  await getLocalStream()

  socket.value.emit('createRoom', {}, (response) => {
    if (response.success) {
      currentRoomId.value = response.roomId
      localUserId.value = response.userId
      inRoom.value = true
      errorMessage.value = ''
      console.log('房间创建成功:', response.roomId)
    } else {
      errorMessage.value = response.error || '创建房间失败'
    }
  })
}

const joinRoom = async () => {
  if (!socket.value || !socket.value.connected) {
    errorMessage.value = '未连接到信令服务器'
    return
  }

  if (!joinRoomId.value.trim()) {
    errorMessage.value = '请输入房间号'
    return
  }

  await getLocalStream()

  socket.value.emit('joinRoom', { roomId: joinRoomId.value.trim() }, async (response) => {
    if (response.success) {
      currentRoomId.value = joinRoomId.value.trim()
      localUserId.value = response.userId
      inRoom.value = true
      errorMessage.value = ''
      console.log('加入房间成功:', currentRoomId.value)
      
      await handleExistingParticipants(response.participants)
    } else {
      errorMessage.value = response.error || '加入房间失败'
    }
  })
}

const handleExistingParticipants = async (participants) => {
  console.log('处理现有参与者:', participants)
  
  const otherParticipants = participants.filter(id => id !== localUserId.value)
  
  if (otherParticipants.length > 0) {
    updateRemoteParticipants(participants)
    
    await nextTick()
    
    for (const userId of otherParticipants) {
      await createPeerConnection(userId, true)
    }
  }
}

const handleUserJoined = async (data) => {
  const { userId, participants } = data
  
  console.log(`用户 ${userId} 加入，当前参与者:`, participants)
  
  updateRemoteParticipants(participants)
  
  if (userId !== localUserId.value) {
    await nextTick()
    await createPeerConnection(userId, false)
  }
}

const handleUserLeft = (data) => {
  const { userId, participants } = data
  
  console.log(`用户 ${userId} 离开，当前参与者:`, participants)
  
  if (peerConnections.value[userId]) {
    peerConnections.value[userId].close()
    delete peerConnections.value[userId]
  }
  
  if (remoteStreams.value[userId]) {
    delete remoteStreams.value[userId]
  }
  
  if (remoteVideoRefs.value[userId]) {
    delete remoteVideoRefs.value[userId]
  }
  
  updateRemoteParticipants(participants)
}

const updateRemoteParticipants = (participants) => {
  const filtered = participants
    .filter(id => id !== localUserId.value)
    .map(id => ({ userId: id }))
  
  console.log('更新远程参与者列表:', filtered.map(p => p.userId))
  remoteParticipants.value = filtered
}

const createPeerConnection = async (targetUserId, isInitiator) => {
  if (peerConnections.value[targetUserId]) {
    console.log(`PeerConnection 已存在: ${targetUserId}`)
    return peerConnections.value[targetUserId]
  }

  console.log(`创建 PeerConnection: ${targetUserId}, isInitiator: ${isInitiator}`)

  const pc = new RTCPeerConnection(ICE_CONFIG)
  peerConnections.value[targetUserId] = pc

  if (localStream.value) {
    localStream.value.getTracks().forEach(track => {
      console.log(`添加本地轨道到 PeerConnection: ${track.kind}`)
      pc.addTrack(track, localStream.value)
    })
  }

  pc.onicecandidate = (event) => {
    if (event.candidate) {
      console.log(`生成 ICE 候选者 -> ${targetUserId}`)
      socket.value.emit('candidate', {
        targetId: targetUserId,
        candidate: event.candidate
      })
    } else {
      console.log(`ICE 候选者收集完成 -> ${targetUserId}`)
    }
  }

  pc.oniceconnectionstatechange = () => {
    console.log(`ICE 连接状态 (${targetUserId}):`, pc.iceConnectionState)
    
    if (pc.iceConnectionState === 'failed') {
      console.log(`ICE 连接失败，尝试重启 ICE: ${targetUserId}`)
      pc.restartIce()
    }
  }

  pc.onicegatheringstatechange = () => {
    console.log(`ICE 收集状态 (${targetUserId}):`, pc.iceGatheringState)
  }

  pc.onconnectionstatechange = () => {
    console.log(`连接状态 (${targetUserId}):`, pc.connectionState)
  }

  pc.ontrack = (event) => {
    console.log(`收到远程轨道 (${targetUserId}):`, event.track.kind)
    console.log(`流数量: ${event.streams.length}`)
    
    if (event.streams.length > 0) {
      const stream = event.streams[0]
      remoteStreams.value[targetUserId] = stream
      
      console.log(`存储远程流: ${targetUserId}, 流ID: ${stream.id}`)
      
      bindStreamToVideo(targetUserId, stream)
    }
  }

  if (isInitiator) {
    try {
      console.log(`创建 Offer -> ${targetUserId}`)
      
      const offerOptions = {
        offerToReceiveAudio: true,
        offerToReceiveVideo: true
      }
      
      const offer = await pc.createOffer(offerOptions)
      await pc.setLocalDescription(offer)
      
      console.log(`设置本地描述成功 -> ${targetUserId}`)
      
      socket.value.emit('offer', {
        targetId: targetUserId,
        offer: pc.localDescription
      })
      
      console.log(`发送 Offer -> ${targetUserId}`)
    } catch (error) {
      console.error(`创建 Offer 失败:`, error)
      errorMessage.value = '创建连接失败: ' + error.message
    }
  }

  return pc
}

const handleOffer = async (data) => {
  const { fromId, offer } = data
  
  console.log(`处理来自 ${fromId} 的 Offer`)
  
  let pc = peerConnections.value[fromId]
  if (!pc) {
    console.log(`为 ${fromId} 创建新的 PeerConnection`)
    pc = await createPeerConnection(fromId, false)
  }

  try {
    console.log(`设置远程描述 (Offer) -> ${fromId}`)
    await pc.setRemoteDescription(new RTCSessionDescription(offer))
    
    notifyReadyForCandidates(fromId)
    
    console.log(`创建 Answer -> ${fromId}`)
    const answer = await pc.createAnswer()
    
    await pc.setLocalDescription(answer)
    
    console.log(`设置本地描述 (Answer) -> ${fromId}`)
    
    socket.value.emit('answer', {
      targetId: fromId,
      answer: pc.localDescription
    })
    
    console.log(`发送 Answer -> ${fromId}`)
  } catch (error) {
    console.error(`处理 Offer 失败:`, error)
    errorMessage.value = '处理连接请求失败: ' + error.message
  }
}

const handleAnswer = async (data) => {
  const { fromId, answer } = data
  
  console.log(`处理来自 ${fromId} 的 Answer`)
  
  const pc = peerConnections.value[fromId]
  if (pc) {
    try {
      await pc.setRemoteDescription(new RTCSessionDescription(answer))
      console.log(`设置远程描述 (Answer) 成功 -> ${fromId}`)
      
      notifyReadyForCandidates(fromId)
    } catch (error) {
      console.error(`设置远程描述失败:`, error)
      errorMessage.value = '建立连接失败: ' + error.message
    }
  } else {
    console.warn(`收到 Answer 但没有对应的 PeerConnection: ${fromId}`)
  }
}

const handleCandidate = async (data) => {
  const { fromId, candidate } = data
  
  console.log(`处理来自 ${fromId} 的 ICE 候选者`)
  
  const pc = peerConnections.value[fromId]
  if (pc && candidate) {
    try {
      if (pc.remoteDescription) {
        await pc.addIceCandidate(new RTCIceCandidate(candidate))
        console.log(`添加 ICE 候选者成功 -> ${fromId}`)
      } else {
        console.warn(`远程描述未设置，无法添加 ICE 候选者 -> ${fromId}`)
      }
    } catch (error) {
      console.error(`添加 ICE 候选者失败:`, error)
    }
  } else if (!pc) {
    console.warn(`收到 ICE 候选者但没有对应的 PeerConnection: ${fromId}`)
  }
}

const toggleVideo = () => {
  if (localStream.value) {
    const videoTracks = localStream.value.getVideoTracks()
    videoTracks.forEach(track => {
      track.enabled = !track.enabled
    })
    videoEnabled.value = !videoEnabled.value
    console.log(`视频 ${videoEnabled.value ? '开启' : '关闭'}`)
  }
}

const toggleAudio = () => {
  if (localStream.value) {
    const audioTracks = localStream.value.getAudioTracks()
    audioTracks.forEach(track => {
      track.enabled = !track.enabled
    })
    audioEnabled.value = !audioEnabled.value
    console.log(`音频 ${audioEnabled.value ? '开启' : '关闭'}`)
  }
}

const toggleScreenShare = async () => {
  if (isScreenSharing.value) {
    await stopScreenShare()
  } else {
    await startScreenShare()
  }
}

const startScreenShare = async () => {
  try {
    screenStream.value = await navigator.mediaDevices.getDisplayMedia({
      video: {
        cursor: "always"
      },
      audio: false
    })
    
    const screenVideoTrack = screenStream.value.getVideoTracks()[0]
    
    if (screenVideoTrack) {
      const sender = findVideoSender()
      if (sender) {
        await sender.replaceTrack(screenVideoTrack)
        console.log('替换视频轨道为屏幕共享')
      }
    }
    
    if (localVideoRef.value) {
      localVideoRef.value.srcObject = screenStream.value
    }
    
    screenVideoTrack.onended = () => {
      console.log('屏幕共享被用户终止')
      stopScreenShare()
    }
    
    isScreenSharing.value = true
    console.log('开始屏幕共享')
  } catch (error) {
    console.error('开始屏幕共享失败:', error)
    if (error.name !== 'NotAllowedError') {
      errorMessage.value = '无法共享屏幕: ' + error.message
    }
  }
}

const stopScreenShare = async () => {
  if (screenStream.value) {
    screenStream.value.getTracks().forEach(track => track.stop())
    screenStream.value = null
  }
  
  if (cameraStream.value) {
    const cameraVideoTrack = cameraStream.value.getVideoTracks()[0]
    if (cameraVideoTrack) {
      const sender = findVideoSender()
      if (sender) {
        await sender.replaceTrack(cameraVideoTrack)
        console.log('替换视频轨道为摄像头')
      }
    }
    
    if (localVideoRef.value) {
      localVideoRef.value.srcObject = cameraStream.value
    }
    
    localStream.value = cameraStream.value
  }
  
  isScreenSharing.value = false
  console.log('停止屏幕共享')
}

const findVideoSender = () => {
  for (const userId in peerConnections.value) {
    const pc = peerConnections.value[userId]
    const senders = pc.getSenders()
    const videoSender = senders.find(sender => 
      sender.track && sender.track.kind === 'video'
    )
    if (videoSender) return videoSender
  }
  return null
}

const leaveRoom = () => {
  console.log('离开房间')
  
  if (localStream.value) {
    localStream.value.getTracks().forEach(track => track.stop())
    localStream.value = null
  }
  
  if (cameraStream.value) {
    cameraStream.value.getTracks().forEach(track => track.stop())
    cameraStream.value = null
  }
  
  if (screenStream.value) {
    screenStream.value.getTracks().forEach(track => track.stop())
    screenStream.value = null
  }
  
  for (const userId in peerConnections.value) {
    try {
      peerConnections.value[userId].close()
    } catch (e) {
      console.error(`关闭 PeerConnection 失败:`, e)
    }
  }
  peerConnections.value = {}
  remoteStreams.value = {}
  remoteVideoRefs.value = {}
  remoteParticipants.value = []
  
  if (socket.value) {
    socket.value.emit('leaveRoom')
  }
  
  inRoom.value = false
  currentRoomId.value = ''
  localUserId.value = ''
  joinRoomId.value = ''
  errorMessage.value = ''
  videoEnabled.value = true
  audioEnabled.value = true
  isScreenSharing.value = false
  
  console.log('已离开房间')
}

onMounted(() => {
  initializeSocket()
})

onUnmounted(() => {
  leaveRoom()
  if (socket.value) {
    socket.value.disconnect()
  }
})
</script>

<style scoped>
.app-container {
  min-height: 100vh;
  background: linear-gradient(135deg, #1a1a2e 0%, #16213e 100%);
}

.lobby {
  display: flex;
  flex-direction: column;
  align-items: center;
  justify-content: center;
  min-height: 100vh;
  padding: 2rem;
}

.lobby h1 {
  font-size: 2.5rem;
  margin-bottom: 3rem;
  color: #00d4ff;
  text-shadow: 0 0 10px rgba(0, 212, 255, 0.5);
}

.lobby-actions {
  display: flex;
  flex-direction: column;
  align-items: center;
  gap: 2rem;
  background: rgba(255, 255, 255, 0.05);
  padding: 2rem;
  border-radius: 16px;
  border: 1px solid rgba(255, 255, 255, 0.1);
}

.form-group {
  display: flex;
  flex-direction: column;
  gap: 1rem;
  width: 100%;
  min-width: 300px;
}

.form-group label {
  font-size: 1.1rem;
  color: #aaa;
}

.input {
  padding: 0.8rem 1rem;
  border: 1px solid rgba(255, 255, 255, 0.2);
  border-radius: 8px;
  background: rgba(255, 255, 255, 0.05);
  color: #fff;
  font-size: 1rem;
  transition: all 0.3s;
}

.input:focus {
  outline: none;
  border-color: #00d4ff;
  box-shadow: 0 0 10px rgba(0, 212, 255, 0.3);
}

.btn {
  padding: 0.8rem 1.5rem;
  border: none;
  border-radius: 8px;
  font-size: 1rem;
  font-weight: 600;
  cursor: pointer;
  transition: all 0.3s;
  text-transform: uppercase;
  letter-spacing: 0.5px;
}

.btn.primary {
  background: linear-gradient(135deg, #00d4ff 0%, #0099cc 100%);
  color: #1a1a2e;
}

.btn.primary:hover {
  transform: translateY(-2px);
  box-shadow: 0 5px 20px rgba(0, 212, 255, 0.4);
}

.btn.secondary {
  background: linear-gradient(135deg, #9b59b6 0%, #8e44ad 100%);
  color: #fff;
}

.btn.secondary:hover {
  transform: translateY(-2px);
  box-shadow: 0 5px 20px rgba(155, 89, 182, 0.4);
}

.btn.danger {
  background: linear-gradient(135deg, #e74c3c 0%, #c0392b 100%);
  color: #fff;
}

.btn.danger:hover {
  transform: translateY(-2px);
  box-shadow: 0 5px 20px rgba(231, 76, 60, 0.4);
}

.btn.warning {
  background: linear-gradient(135deg, #f39c12 0%, #e67e22 100%);
  color: #1a1a2e;
}

.btn.warning:hover {
  transform: translateY(-2px);
  box-shadow: 0 5px 20px rgba(243, 156, 18, 0.4);
}

.divider {
  color: #666;
  font-size: 1.2rem;
}

.error-message {
  margin-top: 1rem;
  padding: 1rem;
  background: rgba(231, 76, 60, 0.2);
  border: 1px solid rgba(231, 76, 60, 0.5);
  border-radius: 8px;
  color: #e74c3c;
}

.room-container {
  display: flex;
  flex-direction: column;
  height: 100vh;
}

.room-header {
  display: flex;
  justify-content: space-between;
  align-items: center;
  padding: 1rem 2rem;
  background: rgba(0, 0, 0, 0.3);
  border-bottom: 1px solid rgba(255, 255, 255, 0.1);
}

.room-header h2 {
  color: #00d4ff;
  font-size: 1.5rem;
}

.room-controls {
  display: flex;
  gap: 1rem;
}

.video-grid {
  flex: 1;
  display: grid;
  grid-template-columns: repeat(auto-fill, minmax(300px, 1fr));
  gap: 1rem;
  padding: 1rem;
  overflow-y: auto;
}

.video-container {
  position: relative;
  background: rgba(0, 0, 0, 0.5);
  border-radius: 12px;
  overflow: hidden;
  border: 2px solid rgba(255, 255, 255, 0.1);
  transition: all 0.3s;
}

.video-container:hover {
  border-color: rgba(0, 212, 255, 0.5);
  box-shadow: 0 0 20px rgba(0, 212, 255, 0.2);
}

.video-player {
  width: 100%;
  height: 100%;
  object-fit: cover;
  min-height: 200px;
  background: #000;
}

.video-label {
  position: absolute;
  bottom: 0;
  left: 0;
  right: 0;
  padding: 0.5rem 1rem;
  background: linear-gradient(transparent, rgba(0, 0, 0, 0.8));
  color: #fff;
  font-size: 0.9rem;
}

.participants-list {
  padding: 1rem 2rem;
  background: rgba(0, 0, 0, 0.3);
  border-top: 1px solid rgba(255, 255, 255, 0.1);
}

.participants-list h3 {
  margin-bottom: 0.5rem;
  color: #aaa;
  font-size: 1rem;
}

.participants-list ul {
  list-style: none;
  display: flex;
  flex-wrap: wrap;
  gap: 1rem;
}

.participants-list li {
  padding: 0.3rem 0.8rem;
  background: rgba(0, 212, 255, 0.1);
  border: 1px solid rgba(0, 212, 255, 0.3);
  border-radius: 20px;
  color: #00d4ff;
  font-size: 0.9rem;
}
</style>
