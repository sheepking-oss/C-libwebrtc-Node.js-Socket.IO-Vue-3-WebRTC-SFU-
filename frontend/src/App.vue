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
import { ref, onMounted, onUnmounted, nextTick, watch, reactive, shallowRef } from 'vue'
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
const peerConnections = reactive({})
const remoteStreams = reactive({})
const remoteVideoRefs = reactive({})

const ICE_CONFIG = {
  iceServers: [
    { urls: 'stun:stun.l.google.com:19302' },
    { urls: 'stun:stun1.l.google.com:19302' }
  ],
  iceCandidatePoolSize: 10
}

const SIGNALING_SERVER = 'http://localhost:3001'

const safePlayVideo = (videoElement, stream) => {
  if (!videoElement || !stream) {
    console.warn('安全播放检查失败: videoElement 或 stream 为空')
    return false
  }
  
  try {
    videoElement.srcObject = stream
    
    const playPromise = videoElement.play()
    
    if (playPromise !== undefined) {
      playPromise.catch(err => {
        console.warn('自动播放被阻止，等待用户交互:', err.name)
        if (err.name === 'NotAllowedError') {
          document.addEventListener('click', function resumePlay() {
            if (videoElement && videoElement.paused) {
              videoElement.play().catch(e => console.warn('恢复播放失败:', e))
            }
            document.removeEventListener('click', resumePlay)
          }, { once: true })
        }
      })
    }
    
    return true
  } catch (err) {
    console.error('绑定媒体流到视频元素失败:', err)
    return false
  }
}

const bindRemoteStream = (userId) => {
  if (!userId) {
    console.warn('bindRemoteStream: userId 为空')
    return
  }
  
  const stream = remoteStreams[userId]
  const videoEl = remoteVideoRefs[userId]
  
  if (stream && videoEl) {
    console.log(`绑定远程流到视频元素: ${userId}`)
    safePlayVideo(videoEl, stream)
    return true
  } else {
    if (!stream) console.log(`远程流不存在: ${userId}`)
    if (!videoEl) console.log(`视频元素不存在: ${userId}`)
    return false
  }
}

const setRemoteVideoRef = (el, userId) => {
  if (!userId) return
  
  if (el) {
    console.log(`设置远程视频元素引用: ${userId}`)
    remoteVideoRefs[userId] = el
    bindRemoteStream(userId)
  } else {
    console.log(`移除远程视频元素引用: ${userId}`)
    if (remoteVideoRefs[userId]) {
      try {
        remoteVideoRefs[userId].srcObject = null
      } catch (e) {
        console.warn('清理视频元素 srcObject 失败:', e)
      }
      delete remoteVideoRefs[userId]
    }
  }
}

const storeRemoteStream = (userId, stream) => {
  if (!userId || !stream) {
    console.warn('storeRemoteStream: 参数无效')
    return
  }
  
  console.log(`存储远程流: ${userId}, 流ID: ${stream.id}`)
  remoteStreams[userId] = stream
  bindRemoteStream(userId)
}

const notifyReadyForCandidates = (targetId) => {
  if (socket.value && socket.value.connected && targetId) {
    console.log(`通知信令服务器已准备好接收来自 ${targetId} 的 ICE 候选者`)
    try {
      socket.value.emit('readyForCandidates', { targetId })
    } catch (err) {
      console.error('发送 readyForCandidates 失败:', err)
    }
  }
}

const initializeSocket = () => {
  console.log('初始化 Socket.IO 连接...')
  
  try {
    socket.value = io(SIGNALING_SERVER, {
      reconnection: true,
      reconnectionAttempts: 5,
      reconnectionDelay: 1000
    })
    
    socket.value.on('connect', () => {
      console.log('成功连接到信令服务器:', socket.value.id)
      errorMessage.value = ''
    })

    socket.value.on('connect_error', (err) => {
      console.error('连接信令服务器失败:', err)
      errorMessage.value = '无法连接到信令服务器，请检查网络'
    })

    socket.value.on('disconnect', (reason) => {
      console.log('与信令服务器断开连接:', reason)
    })

    socket.value.on('userJoined', (data) => {
      console.log('收到 userJoined 事件:', data)
      if (data && data.userId) {
        handleUserJoined(data)
      }
    })

    socket.value.on('userLeft', (data) => {
      console.log('收到 userLeft 事件:', data)
      if (data && data.userId) {
        handleUserLeft(data)
      }
    })

    socket.value.on('offer', async (data) => {
      console.log('收到 Offer 事件:', data?.fromId)
      if (data && data.fromId && data.offer) {
        await handleOffer(data)
      }
    })

    socket.value.on('answer', async (data) => {
      console.log('收到 Answer 事件:', data?.fromId)
      if (data && data.fromId && data.answer) {
        await handleAnswer(data)
      }
    })

    socket.value.on('candidate', async (data) => {
      console.log('收到 Candidate 事件:', data?.fromId)
      if (data && data.fromId && data.candidate) {
        await handleCandidate(data)
      }
    })
    
  } catch (err) {
    console.error('初始化 Socket.IO 失败:', err)
    errorMessage.value = '初始化网络连接失败'
  }
}

const getLocalStream = async () => {
  console.log('请求本地媒体流...')
  
  try {
    cameraStream.value = await navigator.mediaDevices.getUserMedia({
      video: {
        width: { ideal: 1280 },
        height: { ideal: 720 },
        facingMode: 'user'
      },
      audio: {
        echoCancellation: true,
        noiseSuppression: true,
        autoGainControl: true
      }
    })
    
    localStream.value = cameraStream.value
    
    console.log('本地媒体流获取成功')
    return true
    
  } catch (error) {
    console.error('获取本地媒体流失败:', error)
    
    let errorMsg = '无法访问摄像头和麦克风'
    if (error.name === 'NotAllowedError') {
      errorMsg = '请允许访问摄像头和麦克风权限'
    } else if (error.name === 'NotFoundError') {
      errorMsg = '未找到摄像头或麦克风设备'
    } else if (error.name === 'NotReadableError') {
      errorMsg = '摄像头或麦克风被其他应用占用'
    }
    
    errorMessage.value = errorMsg
    return false
  }
}

const bindLocalStream = async () => {
  await nextTick()
  
  if (localStream.value && localVideoRef.value) {
    console.log('绑定本地流到视频元素')
    safePlayVideo(localVideoRef.value, localStream.value)
  }
}

const createRoom = async () => {
  console.log('创建房间...')
  
  if (!socket.value || !socket.value.connected) {
    errorMessage.value = '未连接到信令服务器，请稍后重试'
    return
  }

  const streamSuccess = await getLocalStream()
  if (!streamSuccess) {
    return
  }

  socket.value.emit('createRoom', {}, (response) => {
    if (response && response.success) {
      currentRoomId.value = response.roomId
      localUserId.value = response.userId
      inRoom.value = true
      errorMessage.value = ''
      console.log('房间创建成功，房间号:', response.roomId)
    } else {
      errorMessage.value = response?.error || '创建房间失败'
    }
  })
}

const joinRoom = async () => {
  console.log('加入房间...')
  
  if (!socket.value || !socket.value.connected) {
    errorMessage.value = '未连接到信令服务器，请稍后重试'
    return
  }

  if (!joinRoomId.value || !joinRoomId.value.trim()) {
    errorMessage.value = '请输入房间号'
    return
  }

  const streamSuccess = await getLocalStream()
  if (!streamSuccess) {
    return
  }

  const roomId = joinRoomId.value.trim()
  
  socket.value.emit('joinRoom', { roomId }, async (response) => {
    if (response && response.success) {
      currentRoomId.value = roomId
      localUserId.value = response.userId
      inRoom.value = true
      errorMessage.value = ''
      console.log('加入房间成功，房间号:', roomId)
      
      if (response.participants && Array.isArray(response.participants)) {
        console.log('现有参与者:', response.participants)
      }
    } else {
      errorMessage.value = response?.error || '加入房间失败'
    }
  })
}

const handleExistingParticipants = async (participants) => {
  if (!participants || !Array.isArray(participants)) {
    console.warn('handleExistingParticipants: participants 无效')
    return
  }
  
  console.log('处理现有参与者:', participants)
  
  const otherParticipants = participants.filter(id => id !== localUserId.value)
  
  if (otherParticipants.length === 0) {
    console.log('没有其他参与者')
    return
  }
  
  for (const userId of otherParticipants) {
    try {
      console.log(`为现有参与者 ${userId} 创建 PeerConnection`)
      await createPeerConnection(userId, true)
    } catch (err) {
      console.error(`为参与者 ${userId} 创建 PeerConnection 失败:`, err)
    }
  }
}

const handleUserJoined = async (data) => {
  const { userId, participants } = data
  
  if (!userId) {
    console.warn('handleUserJoined: userId 为空')
    return
  }
  
  console.log(`用户 ${userId} 加入房间`)
  
  if (participants && Array.isArray(participants)) {
    updateRemoteParticipants(participants)
  }
  
  if (userId !== localUserId.value) {
    try {
      console.log(`为新用户 ${userId} 创建 PeerConnection (作为接收者)`)
      await createPeerConnection(userId, false)
    } catch (err) {
      console.error(`为新用户 ${userId} 创建 PeerConnection 失败:`, err)
    }
  }
}

const handleUserLeft = (data) => {
  const { userId, participants } = data
  
  if (!userId) {
    console.warn('handleUserLeft: userId 为空')
    return
  }
  
  console.log(`用户 ${userId} 离开房间`)
  
  if (peerConnections[userId]) {
    try {
      peerConnections[userId].close()
      console.log(`已关闭与 ${userId} 的 PeerConnection`)
    } catch (e) {
      console.warn(`关闭 PeerConnection 失败:`, e)
    }
    delete peerConnections[userId]
  }
  
  if (remoteStreams[userId]) {
    delete remoteStreams[userId]
  }
  
  if (remoteVideoRefs[userId]) {
    try {
      remoteVideoRefs[userId].srcObject = null
    } catch (e) {
      console.warn('清理视频元素失败:', e)
    }
    delete remoteVideoRefs[userId]
  }
  
  if (participants && Array.isArray(participants)) {
    updateRemoteParticipants(participants)
  }
}

const updateRemoteParticipants = (participants) => {
  if (!participants || !Array.isArray(participants)) {
    console.warn('updateRemoteParticipants: participants 无效')
    return
  }
  
  const filtered = participants
    .filter(id => id && id !== localUserId.value)
    .map(id => ({ userId: id }))
  
  console.log('更新远程参与者列表:', filtered.map(p => p.userId))
  remoteParticipants.value = filtered
}

const createPeerConnection = async (targetUserId, isInitiator) => {
  if (!targetUserId) {
    throw new Error('targetUserId 不能为空')
  }
  
  if (peerConnections[targetUserId]) {
    console.log(`PeerConnection 已存在: ${targetUserId}`)
    return peerConnections[targetUserId]
  }

  console.log(`创建 PeerConnection: ${targetUserId}, isInitiator: ${isInitiator}`)

  try {
    const pc = new RTCPeerConnection(ICE_CONFIG)
    peerConnections[targetUserId] = pc

    if (localStream.value) {
      const tracks = localStream.value.getTracks()
      console.log(`添加 ${tracks.length} 个本地轨道到 PeerConnection`)
      
      tracks.forEach(track => {
        try {
          console.log(`添加轨道: ${track.kind}`)
          pc.addTrack(track, localStream.value)
        } catch (err) {
          console.error(`添加轨道失败:`, err)
        }
      })
    }

    pc.onicecandidate = (event) => {
      if (event.candidate) {
        console.log(`生成 ICE 候选者 -> ${targetUserId}`)
        try {
          socket.value.emit('candidate', {
            targetId: targetUserId,
            candidate: event.candidate
          })
        } catch (err) {
          console.error('发送 ICE 候选者失败:', err)
        }
      } else {
        console.log(`ICE 候选者收集完成 -> ${targetUserId}`)
      }
    }

    pc.oniceconnectionstatechange = () => {
      const state = pc.iceConnectionState
      console.log(`ICE 连接状态 (${targetUserId}):`, state)
      
      if (state === 'failed') {
        console.log(`ICE 连接失败，尝试重启 ICE: ${targetUserId}`)
        try {
          pc.restartIce()
        } catch (err) {
          console.error('重启 ICE 失败:', err)
        }
      } else if (state === 'connected' || state === 'completed') {
        console.log(`ICE 连接成功建立: ${targetUserId}`)
      }
    }

    pc.onicegatheringstatechange = () => {
      console.log(`ICE 收集状态 (${targetUserId}):`, pc.iceGatheringState)
    }

    pc.onconnectionstatechange = () => {
      console.log(`连接状态 (${targetUserId}):`, pc.connectionState)
    }

    pc.onsignalingstatechange = () => {
      console.log(`信令状态 (${targetUserId}):`, pc.signalingState)
    }

    pc.ontrack = (event) => {
      console.log(`收到远程轨道 (${targetUserId}):`, event.track.kind)
      console.log(`流数量: ${event.streams.length}`)
      
      if (event.streams.length > 0) {
        const stream = event.streams[0]
        storeRemoteStream(targetUserId, stream)
      }
    }

    if (isInitiator) {
      console.log(`作为发起者创建 Offer -> ${targetUserId}`)
      
      try {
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
        throw error
      }
    }

    return pc
    
  } catch (error) {
    console.error(`创建 PeerConnection 失败:`, error)
    throw error
  }
}

const handleOffer = async (data) => {
  const { fromId, offer } = data
  
  if (!fromId || !offer) {
    console.warn('handleOffer: 参数无效')
    return
  }
  
  console.log(`处理来自 ${fromId} 的 Offer`)
  
  let pc = peerConnections[fromId]
  
  if (!pc) {
    try {
      console.log(`为 ${fromId} 创建新的 PeerConnection`)
      pc = await createPeerConnection(fromId, false)
    } catch (err) {
      console.error('创建 PeerConnection 失败:', err)
      return
    }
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
  
  if (!fromId || !answer) {
    console.warn('handleAnswer: 参数无效')
    return
  }
  
  console.log(`处理来自 ${fromId} 的 Answer`)
  
  const pc = peerConnections[fromId]
  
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
  
  if (!fromId || !candidate) {
    console.warn('handleCandidate: 参数无效')
    return
  }
  
  console.log(`处理来自 ${fromId} 的 ICE 候选者`)
  
  const pc = peerConnections[fromId]
  
  if (pc) {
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
  } else {
    console.warn(`收到 ICE 候选者但没有对应的 PeerConnection: ${fromId}`)
  }
}

const toggleVideo = () => {
  if (localStream.value) {
    const videoTracks = localStream.value.getVideoTracks()
    videoTracks.forEach(track => {
      track.enabled = !track.enabled
      console.log(`视频轨道 ${track.enabled ? '启用' : '禁用'}`)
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
      console.log(`音频轨道 ${track.enabled ? '启用' : '禁用'}`)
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
  console.log('开始屏幕共享...')
  
  try {
    screenStream.value = await navigator.mediaDevices.getDisplayMedia({
      video: {
        cursor: "always"
      },
      audio: false
    })
    
    const screenVideoTrack = screenStream.value.getVideoTracks()[0]
    
    if (screenVideoTrack) {
      console.log('获取屏幕共享流成功')
      
      const sender = findVideoSender()
      if (sender) {
        await sender.replaceTrack(screenVideoTrack)
        console.log('替换视频轨道为屏幕共享')
      }
      
      if (localVideoRef.value) {
        localVideoRef.value.srcObject = screenStream.value
      }
      
      screenVideoTrack.onended = () => {
        console.log('屏幕共享被用户终止')
        stopScreenShare()
      }
      
      isScreenSharing.value = true
      console.log('屏幕共享已开始')
    }
    
  } catch (error) {
    console.error('开始屏幕共享失败:', error)
    if (error.name !== 'NotAllowedError') {
      errorMessage.value = '无法共享屏幕: ' + error.message
    }
  }
}

const stopScreenShare = async () => {
  console.log('停止屏幕共享...')
  
  if (screenStream.value) {
    screenStream.value.getTracks().forEach(track => track.stop())
    screenStream.value = null
    console.log('已停止屏幕共享流')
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
  console.log('屏幕共享已停止')
}

const findVideoSender = () => {
  for (const userId in peerConnections) {
    const pc = peerConnections[userId]
    if (pc) {
      const senders = pc.getSenders()
      const videoSender = senders.find(sender => 
        sender.track && sender.track.kind === 'video'
      )
      if (videoSender) return videoSender
    }
  }
  return null
}

const leaveRoom = () => {
  console.log('离开房间...')
  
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
  
  for (const userId in peerConnections) {
    try {
      if (peerConnections[userId]) {
        peerConnections[userId].close()
        console.log(`已关闭与 ${userId} 的连接`)
      }
    } catch (e) {
      console.error(`关闭与 ${userId} 的连接失败:`, e)
    }
  }
  
  Object.keys(peerConnections).forEach(key => delete peerConnections[key])
  Object.keys(remoteStreams).forEach(key => delete remoteStreams[key])
  Object.keys(remoteVideoRefs).forEach(key => {
    try {
      if (remoteVideoRefs[key]) {
        remoteVideoRefs[key].srcObject = null
      }
    } catch (e) {
      console.warn('清理视频元素失败:', e)
    }
    delete remoteVideoRefs[key]
  })
  
  remoteParticipants.value = []
  
  if (socket.value) {
    try {
      socket.value.emit('leaveRoom')
    } catch (e) {
      console.warn('发送 leaveRoom 事件失败:', e)
    }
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

watch(inRoom, async (newInRoom, oldInRoom) => {
  console.log(`inRoom 状态变化: ${oldInRoom} -> ${newInRoom}`)
  
  if (newInRoom) {
    console.log('进入房间，等待 DOM 挂载...')
    
    await nextTick()
    await nextTick()
    
    console.log('DOM 已挂载，绑定本地流...')
    await bindLocalStream()
    
    console.log('准备好接收远程流')
  }
})

watch(
  () => remoteParticipants.value,
  async (newParticipants) => {
    console.log('远程参与者列表变化:', newParticipants.map(p => p.userId))
    
    await nextTick()
    
    for (const participant of newParticipants) {
      if (participant && participant.userId) {
        console.log(`检查参与者 ${participant.userId} 的流绑定状态`)
        bindRemoteStream(participant.userId)
      }
    }
  },
  { deep: true }
)

watch(
  () => ({ ...remoteStreams }),
  () => {
    console.log('远程流变化，检查绑定状态')
    for (const userId in remoteStreams) {
      bindRemoteStream(userId)
    }
  },
  { deep: true }
)

onMounted(() => {
  console.log('组件已挂载，初始化 Socket.IO')
  initializeSocket()
})

onUnmounted(() => {
  console.log('组件卸载，清理资源')
  leaveRoom()
  if (socket.value) {
    try {
      socket.value.disconnect()
    } catch (e) {
      console.warn('断开 Socket.IO 失败:', e)
    }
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
