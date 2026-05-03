const express = require('express');
const http = require('http');
const { Server } = require('socket.io');
const cors = require('cors');

const app = express();
app.use(cors());
app.use(express.json());

const server = http.createServer(app);
const io = new Server(server, {
  cors: {
    origin: "*",
    methods: ["GET", "POST"]
  }
});

// 房间管理
const rooms = new Map();
// 用户映射：socket.id -> { roomId, userId, role }
const users = new Map();

// 信令状态管理：用于解决 ICE 候选者时序问题
// 结构: signalingState[roomId][fromUserId][toUserId] = { hasRemoteDescription: boolean, bufferedCandidates: [] }
const signalingState = new Map();

// 生成唯一ID
const generateId = () => Math.random().toString(36).substring(2, 10);

// 获取或创建信令状态
const getSignalingState = (roomId, fromId, toId) => {
  if (!signalingState.has(roomId)) {
    signalingState.set(roomId, new Map());
  }
  const roomState = signalingState.get(roomId);
  
  if (!roomState.has(fromId)) {
    roomState.set(fromId, new Map());
  }
  const fromState = roomState.get(fromId);
  
  if (!fromState.has(toId)) {
    fromState.set(toId, {
      hasRemoteDescription: false,
      bufferedCandidates: []
    });
  }
  
  return fromState.get(toId);
};

// 清除用户的信令状态
const clearUserSignalingState = (roomId, userId) => {
  if (!signalingState.has(roomId)) return;
  
  const roomState = signalingState.get(roomId);
  
  // 清除作为发送者的状态
  roomState.delete(userId);
  
  // 清除作为接收者的状态
  for (const [fromId, fromState] of roomState) {
    fromState.delete(userId);
  }
  
  // 如果房间状态为空，删除房间
  if (roomState.size === 0) {
    signalingState.delete(roomId);
  }
};

// 发送缓冲的 ICE 候选者
const sendBufferedCandidates = (socket, roomId, fromId, toId, targetSocketId) => {
  const state = getSignalingState(roomId, fromId, toId);
  
  if (state.bufferedCandidates.length > 0) {
    console.log(`发送缓冲的 ${state.bufferedCandidates.length} 个 ICE 候选者: ${fromId} -> ${toId}`);
    
    state.bufferedCandidates.forEach(candidate => {
      socket.to(targetSocketId).emit('candidate', {
        fromId: fromId,
        candidate: candidate
      });
    });
    
    state.bufferedCandidates = [];
  }
};

io.on('connection', (socket) => {
  console.log(`用户连接: ${socket.id}`);

  // 创建房间
  socket.on('createRoom', (data, callback) => {
    const roomId = generateId();
    const userId = generateId();
    
    rooms.set(roomId, {
      id: roomId,
      host: userId,
      participants: new Map([[userId, { id: userId, socketId: socket.id, role: 'host' }]]),
      mediaServer: null
    });
    
    users.set(socket.id, { roomId, userId, role: 'host' });
    socket.join(roomId);
    
    console.log(`房间创建: ${roomId}，主持人: ${userId}`);
    callback({ success: true, roomId, userId, role: 'host' });
  });

  // 加入房间
  socket.on('joinRoom', (data, callback) => {
    const { roomId } = data;
    
    if (!rooms.has(roomId)) {
      callback({ success: false, error: '房间不存在' });
      return;
    }
    
    const room = rooms.get(roomId);
    const userId = generateId();
    
    room.participants.set(userId, { id: userId, socketId: socket.id, role: 'participant' });
    users.set(socket.id, { roomId, userId, role: 'participant' });
    socket.join(roomId);
    
    // 通知房间内其他用户有新用户加入
    socket.to(roomId).emit('userJoined', { 
      userId, 
      participants: Array.from(room.participants.keys()) 
    });
    
    console.log(`用户 ${userId} 加入房间: ${roomId}`);
    callback({ 
      success: true, 
      userId, 
      role: 'participant',
      participants: Array.from(room.participants.keys())
    });
  });

  // WebRTC 信令：发送 SDP 提议
  socket.on('offer', (data) => {
    const { targetId, offer } = data;
    const user = users.get(socket.id);
    
    if (!user) return;
    
    const room = rooms.get(user.roomId);
    if (!room) return;
    
    const targetUser = room.participants.get(targetId);
    if (!targetUser) return;
    
    // 重置发送者到接收者的信令状态
    const state = getSignalingState(user.roomId, user.userId, targetId);
    state.hasRemoteDescription = false;
    state.bufferedCandidates = [];
    
    // 发送给目标用户
    socket.to(targetUser.socketId).emit('offer', {
      fromId: user.userId,
      offer
    });
    
    console.log(`用户 ${user.userId} 向 ${targetId} 发送 SDP 提议`);
  });

  // WebRTC 信令：发送 SDP 应答
  socket.on('answer', (data) => {
    const { targetId, answer } = data;
    const user = users.get(socket.id);
    
    if (!user) return;
    
    const room = rooms.get(user.roomId);
    if (!room) return;
    
    const targetUser = room.participants.get(targetId);
    if (!targetUser) return;
    
    // 标记：应答的接收者（原始 Offer 的发送者）现在可以处理 ICE 候选者了
    // 也就是说，targetId（Offer 的发送者）到 user.userId（Answer 的发送者）的方向
    const state = getSignalingState(user.roomId, targetId, user.userId);
    state.hasRemoteDescription = true;
    
    // 发送缓冲的 ICE 候选者（如果有）
    sendBufferedCandidates(socket, user.roomId, targetId, user.userId, socket.id);
    
    // 发送 Answer 给目标用户（Offer 的发送者）
    socket.to(targetUser.socketId).emit('answer', {
      fromId: user.userId,
      answer
    });
    
    // 同时，Answer 的发送者也设置了远程描述（Offer），所以也可以处理来自 Offer 发送者的候选者
    const reverseState = getSignalingState(user.roomId, user.userId, targetId);
    reverseState.hasRemoteDescription = true;
    
    console.log(`用户 ${user.userId} 向 ${targetId} 发送 SDP 应答`);
  });

  // WebRTC 信令：发送 ICE 候选者
  socket.on('candidate', (data) => {
    const { targetId, candidate } = data;
    const user = users.get(socket.id);
    
    if (!user) return;
    
    const room = rooms.get(user.roomId);
    if (!room) return;
    
    const targetUser = room.participants.get(targetId);
    if (!targetUser) return;
    
    // 获取信令状态
    const state = getSignalingState(user.roomId, user.userId, targetId);
    
    if (state.hasRemoteDescription) {
      // 目标用户已经设置了远程描述，可以直接发送
      socket.to(targetUser.socketId).emit('candidate', {
        fromId: user.userId,
        candidate
      });
      console.log(`直接转发 ICE 候选者: ${user.userId} -> ${targetId}`);
    } else {
      // 目标用户还没有设置远程描述，缓冲候选者
      state.bufferedCandidates.push(candidate);
      console.log(`缓冲 ICE 候选者: ${user.userId} -> ${targetId} (已缓冲 ${state.bufferedCandidates.length} 个)`);
    }
  });

  // 新增：客户端确认已设置远程描述
  // 这个消息可以在 setRemoteDescription 成功后发送，确保时序正确
  socket.on('readyForCandidates', (data) => {
    const { targetId } = data;
    const user = users.get(socket.id);
    
    if (!user) return;
    
    const room = rooms.get(user.roomId);
    if (!room) return;
    
    const targetUser = room.participants.get(targetId);
    if (!targetUser) return;
    
    // 标记：user.userId 已经准备好接收来自 targetId 的候选者
    const state = getSignalingState(user.roomId, targetId, user.userId);
    state.hasRemoteDescription = true;
    
    // 发送缓冲的候选者
    sendBufferedCandidates(socket, user.roomId, targetId, user.userId, socket.id);
    
    console.log(`用户 ${user.userId} 准备好接收来自 ${targetId} 的 ICE 候选者`);
  });

  // 离开房间
  socket.on('leaveRoom', () => {
    const user = users.get(socket.id);
    if (!user) return;
    
    const { roomId, userId } = user;
    const room = rooms.get(roomId);
    
    if (room) {
      room.participants.delete(userId);
      socket.leave(roomId);
      
      // 清除信令状态
      clearUserSignalingState(roomId, userId);
      
      // 通知房间内其他用户
      socket.to(roomId).emit('userLeft', { 
        userId, 
        participants: Array.from(room.participants.keys()) 
      });
      
      console.log(`用户 ${userId} 离开房间: ${roomId}`);
      
      // 如果房间为空，删除房间
      if (room.participants.size === 0) {
        rooms.delete(roomId);
        console.log(`房间已删除: ${roomId}`);
      }
    }
    
    users.delete(socket.id);
  });

  // 断开连接
  socket.on('disconnect', () => {
    console.log(`用户断开连接: ${socket.id}`);
    
    const user = users.get(socket.id);
    if (user) {
      const { roomId, userId } = user;
      const room = rooms.get(roomId);
      
      if (room) {
        room.participants.delete(userId);
        socket.leave(roomId);
        
        // 清除信令状态
        clearUserSignalingState(roomId, userId);
        
        // 通知房间内其他用户
        socket.to(roomId).emit('userLeft', { 
          userId, 
          participants: Array.from(room.participants.keys()) 
        });
        
        console.log(`用户 ${userId} 断开连接，从房间 ${roomId} 移除`);
        
        // 如果房间为空，删除房间
        if (room.participants.size === 0) {
          rooms.delete(roomId);
          console.log(`房间已删除: ${roomId}`);
        }
      }
      
      users.delete(socket.id);
    }
  });
});

const PORT = process.env.PORT || 3001;
server.listen(PORT, () => {
  console.log(`信令服务器运行在端口 ${PORT}`);
  console.log(`ICE 候选者缓冲机制已启用`);
});
