#pragma once
#include "register.grpc.pb.h"
#include "register.pb.h"
#include <grpcpp/grpcpp.h>
#include <set>

using grpc::Status;
using grpc::ServerContext;
using register_service::RegisterRequest;
using register_service::RegisterResponse;
using register_service::RegisterService;
using register_service::HeartbeatRequest;
using register_service::HeartbeatResponse;

//注册服务，接受对应的动态上线处理，替换硬编码
class RegisterGrpcImpl final :public RegisterService::Service
{
public:
	RegisterGrpcImpl();
	Status RegisterToMaster(ServerContext* context, const RegisterRequest* request, RegisterResponse* response);
	Status Heartbeat(ServerContext* context, const HeartbeatRequest* request, HeartbeatResponse* response);
private:
	bool valifyToken(const std::string& token);
	std::set<std::string> tokensWhiteList;
};
