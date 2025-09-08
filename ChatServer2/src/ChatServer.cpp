#include "RegisterGrpcClient.h"
#include "ConfigMgr.h"
#include "RedisMgr.h"
#include "const.h"
#include "ChatServiceImpl.h"
#include "AsioIOServicePool.h"
#include "CServer.h"
#include "LogicSystem.h"

int main() {
    RegisterGrpcClient client;
    client.registerToMaster();

    auto& cfg = ConfigMgr::Inst();
    auto server_name = cfg["SelfServer"]["Name"];

    try {
        auto& pool = AsioIOServicePool::GetInstance();
        RedisMgr::GetInstance().HSet(LOGIN_COUNT, server_name, "0");

        // RPC server
        std::string rpc_address(cfg["SelfServer"]["Host"] + ":" + cfg["SelfServer"]["RPCPort"]);
        ChatServiceImpl service;
        grpc::ServerBuilder builder;
        builder.AddListeningPort(rpc_address, grpc::InsecureServerCredentials());
        builder.RegisterService(&service);
        std::unique_ptr<grpc::Server> server(builder.BuildAndStart());
        LOG_INFO("RPC Server listening on %s", rpc_address.c_str());

        std::thread grpc_server_thread([&server]() {
            server->Wait();
            });

        boost::asio::io_context io_context;
        auto port_str = cfg["SelfServer"]["Port"];
        auto pointer_server = std::make_shared<CServer>(io_context, std::stoi(port_str));
        pointer_server.get()->Start();
        LOG_INFO("ChatServer2 listening on Port:%s", port_str.c_str());

        boost::asio::signal_set signals(io_context, SIGINT, SIGTERM);
        signals.async_wait([&io_context, &pool, &server](auto, auto) {
            io_context.stop();
            pool.Stop();
            server->Shutdown();
            });

        LogicSystem::GetInstance().setServer(pointer_server);
        io_context.run();
        grpc_server_thread.join();

        RedisMgr::GetInstance().HDel(LOGIN_COUNT, server_name);

    }
    catch (std::exception& e) {
        LOG_ERROR("Exception: %s", e.what());
    }
}
