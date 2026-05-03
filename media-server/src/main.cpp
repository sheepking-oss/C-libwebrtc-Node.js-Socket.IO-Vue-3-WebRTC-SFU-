#include <iostream>
#include <string>
#include <csignal>
#include <thread>
#include <chrono>

#include "sfu_server.h"
#include "rtc_base/ssl_adapter.h"
#include "rtc_base/thread.h"

// 全局变量用于信号处理
volatile sig_atomic_t g_quit = 0;

void SignalHandler(int signal) {
    std::cout << "收到信号: " << signal << std::endl;
    g_quit = 1;
}

void PrintUsage(const char* program_name) {
    std::cout << "用法: " << program_name << " [选项]" << std::endl;
    std::cout << "选项:" << std::endl;
    std::cout << "  --help          显示此帮助信息" << std::endl;
    std::cout << "  --port <port>   设置媒体服务器端口 (默认: 8080)" << std::endl;
    std::cout << "  --signaling <url> 设置信令服务器地址 (默认: http://localhost:3001)" << std::endl;
}

int main(int argc, char* argv[]) {
    int port = 8080;
    std::string signaling_url = "http://localhost:3001";

    // 解析命令行参数
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--help") {
            PrintUsage(argv[0]);
            return 0;
        } else if (arg == "--port" && i + 1 < argc) {
            port = std::stoi(argv[++i]);
        } else if (arg == "--signaling" && i + 1 < argc) {
            signaling_url = argv[++i];
        }
    }

    // 设置信号处理
    signal(SIGINT, SignalHandler);
    signal(SIGTERM, SignalHandler);

    std::cout << "========================================" << std::endl;
    std::cout << "WebRTC SFU 媒体服务器" << std::endl;
    std::cout << "========================================" << std::endl;
    std::cout << "端口: " << port << std::endl;
    std::cout << "信令服务器: " << signaling_url << std::endl;
    std::cout << "========================================" << std::endl;

    // 初始化 SSL
    rtc::InitializeSSL();

    // 获取 SFU 服务器实例
    SFUServer& server = SFUServer::Instance();

    // 初始化服务器
    std::cout << "初始化 SFU 服务器..." << std::endl;
    if (!server.Initialize()) {
        std::cerr << "SFU 服务器初始化失败!" << std::endl;
        rtc::CleanupSSL();
        return 1;
    }

    std::cout << "SFU 服务器初始化成功!" << std::endl;
    std::cout << "按 Ctrl+C 停止服务器" << std::endl;

    // 运行服务器
    server.Run();

    // 主循环
    while (!g_quit) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }

    std::cout << std::endl << "正在关闭 SFU 服务器..." << std::endl;

    // 关闭服务器
    server.Shutdown();

    // 清理 SSL
    rtc::CleanupSSL();

    std::cout << "SFU 服务器已关闭" << std::endl;

    return 0;
}
