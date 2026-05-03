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

// 生成唯一ID
const generateId = () => Math.random().toString(36).substring(2, 10);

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
    
    socket.to(targetUser.socketId).emit('answer', {
      fromId: user.userId,
      answer
    });
    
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
    
    socket.to(targetUser.socketId).emit('candidate', {
      fromId: user.userId,
      candidate
    });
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
});
