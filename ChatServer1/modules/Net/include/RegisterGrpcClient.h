#include "register.grpc.pb.h"
#include "register.pb.h"
#include "grpcpp/grpcpp.h"

#include <string>
#include <thread>

using grpc::Channel;
using grpc::ClientContext;
using register_service::RegisterService;
using register_service::RegisterRequest;
using register_service::RegisterResponse;
using register_service::HeartbeatRequest;
using register_service::HeartbeatResponse;

//实现当服务器启动时像Master注册本身的信息
class RegisterGrpcClient
{
public:
	RegisterGrpcClient();
	~RegisterGrpcClient();
	RegisterResponse registerToMaster();

private:
	void startHeartbeatThread();
	HeartbeatResponse sendHeartBeat();
	std::string name_;
	std::string host_;
	std::string port_;
	std::string version_;
	std::string service_ID;
	std::string token_;

	std::string master_host_;
	std::string master_port_;

	std::string lease_ID_;
	int heartbeat_interval_seconds;
	int ttl_seconds;

	std::unique_ptr<RegisterService::Stub> stub_;
	std::thread heartbeat_thread_;
	bool running_;
};