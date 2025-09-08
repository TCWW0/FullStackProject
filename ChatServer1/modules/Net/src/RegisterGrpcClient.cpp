#include "RegisterGrpcClient.h"
#include "ConfigMgr.h"
#include "Logger.h"
#include <google/protobuf/timestamp.pb.h>
#include <chrono>
#include <iostream>

RegisterGrpcClient::RegisterGrpcClient()
{
	auto& cfg = ConfigMgr::Inst();
	auto& info = cfg["SelfServer"];
	name_ = info["Name"];
	host_ = info["Host"];
	port_ = info["Port"];
	version_ = info["Version"];
	service_ID = info["ServiceId"];
	token_ = info["Token"];

	master_host_ = cfg["StatusServer"]["Host"];
	master_port_ = cfg["StatusServer"]["Port"];

	std::shared_ptr<Channel> channel = grpc::CreateChannel(master_host_ + ":" + master_port_, grpc::InsecureChannelCredentials());
	stub_ = RegisterService::NewStub(channel);

	running_ = false;
	heartbeat_interval_seconds = 60;
	ttl_seconds = 0;
}

RegisterGrpcClient::~RegisterGrpcClient() {
	running_ = false;
	if (heartbeat_thread_.joinable()) {
		heartbeat_thread_.join();
	}
}


RegisterResponse RegisterGrpcClient::registerToMaster()
{
	ClientContext context;
	RegisterResponse response;
	RegisterRequest request;

	request.set_host(host_);
	request.set_port(stoi(port_));
	request.set_name(name_);
	request.set_service_id(service_ID);
	request.set_token(token_);
	request.set_version(version_);

	auto status = stub_->RegisterToMaster(&context, request, &response);

	while (!status.ok()) {
		LOG_INFO("NetWork Error: %s, (code = %s)", status.error_message(), status.error_code());
		// 等待一段时间后重试，避免死循环
		std::this_thread::sleep_for(std::chrono::seconds(2));
		status = stub_->RegisterToMaster(&context, request, &response);
	}

	if (!response.success()) {
		LOG_INFO("Register To Master Failed,msg is %s", response.error_msg());
	}
	else {
		LOG_INFO("成功向上游服务器注册信息,开始发送心跳");
		startHeartbeatThread();
	}
	lease_ID_ = response.lease_id();
	heartbeat_interval_seconds = response.heartbeat_interval_seconds();

	return response;
}

void RegisterGrpcClient::startHeartbeatThread()
{
	running_ = true;
	heartbeat_thread_ = std::thread([this]() {
		int i = 0;
		while (running_) {
			auto reply = sendHeartBeat();
			if (!reply.success()) {
				// TODO: 心跳重试逻辑，可能需要重新注册
			}
			LOG_INFO("service %s send heartbeat ,total counts %d", service_ID.c_str(), i++);
			std::this_thread::sleep_for(std::chrono::seconds(heartbeat_interval_seconds));
		}
	});
}

HeartbeatResponse RegisterGrpcClient::sendHeartBeat()
{
	ClientContext context;
	HeartbeatRequest args;
	HeartbeatResponse reply;

	args.set_service_id(service_ID);
	args.set_lease_id(lease_ID_);

	// 获取当前时间
	auto now = std::chrono::system_clock::now();
	auto seconds = std::chrono::time_point_cast<std::chrono::seconds>(now);
	auto nanos = std::chrono::duration_cast<std::chrono::nanoseconds>(now - seconds).count();

	google::protobuf::Timestamp* ts = args.mutable_ts();
	ts->set_seconds(seconds.time_since_epoch().count());
	ts->set_nanos(static_cast<int32_t>(nanos));
	
	// 发送 RPC
	auto status = stub_->Heartbeat(&context, args, &reply);
	if (!status.ok()) {
		// 错误处理
	}
	ttl_seconds = reply.ttl_seconds();
	return reply;
}
