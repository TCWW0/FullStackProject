#include "RegisterServiceImpl.h"
#include "ServerMgr.h"
#include "ConfigMgr.h"
#include <sstream>
#include "Logger.h"

static std::chrono::seconds ComputeTTL(
	const std::chrono::system_clock::time_point& client_ts,
	const std::chrono::system_clock::time_point& now) {
	auto drift = now - client_ts;

	// 基础 TTL，60 秒,实际上是心跳之间的间隔控制
	auto base_ttl = std::chrono::seconds(60);

	// 如果时间漂移过大，就缩短 TTL
	if (drift > std::chrono::seconds(10)) {
		return base_ttl / 2;
	}

	// 未来可以加上负载因子、网络延迟因子等
	return base_ttl;
}

RegisterGrpcImpl::RegisterGrpcImpl()
{
	//读取白名单信息进行验证
	auto& cfg = ConfigMgr::Inst();
	auto tokens = cfg["RegisterWhiteList"]["Tokens"];
	std::stringstream ss(tokens);
	std::string token;
	while (std::getline(ss, token, ',')) {
		tokensWhiteList.insert(token);
	}
}

Status RegisterGrpcImpl::RegisterToMaster(ServerContext* context, const RegisterRequest* request, RegisterResponse* response)
{
	//TODO。实现更强的检验token逻辑
	if (!valifyToken(request->token())) {
		response->set_success(false);
		response->set_error_msg("Illegal token");
		response->set_heartbeat_interval_seconds(60);
		response->set_lease_id("");
		return Status::OK;
	}

	auto tmp_server = Server();
	tmp_server.host = request->host();
	tmp_server.port = request->port();
	tmp_server.name = request->name();
	tmp_server.service_id = request->service_id();
	tmp_server.token = request->token();
	//TODO 待使用tmp_server.metadata = request->metadata();

	LOG_INFO("A New Server Register Successfully,info is host: ", tmp_server.host.c_str(), " port: ", request->port(),
			"name: ", request->name().c_str(), "service_id: ", request->service_id().c_str(), "token: ", request->token().c_str());


	response->set_success(true);
	response->set_error_msg("success");
	response->set_heartbeat_interval_seconds(60);		//默认心跳时间为1分钟，TODO，实现更加敏感的心跳机制
	response->set_lease_id("");		//TODO，实现更强的生成标识符，UUID？

	ServerMgr::GetInstance().Register(tmp_server);

	return Status::OK;
}

Status RegisterGrpcImpl::Heartbeat(ServerContext* context,
	const HeartbeatRequest* request,
	HeartbeatResponse* response) {
	auto& service_id = request->service_id();
	LOG_DEBUG("Receive server %s heartbeat", request->service_id().c_str());
	Server tmp;
	if (!ServerMgr::GetInstance().GetServerById(service_id, tmp)) {
		response->set_success(false);
		response->set_error_msg("Unknown service_id: " + service_id);
		return Status::OK;
	}

	// 根据 ts 算延迟
	auto client_ts = std::chrono::system_clock::from_time_t(request->ts().seconds());
	client_ts = client_ts + std::chrono::duration_cast<std::chrono::system_clock::duration>(
		std::chrono::nanoseconds(request->ts().nanos())
	);

	auto now = std::chrono::system_clock::now();
	auto new_ttl = ComputeTTL(client_ts, now);
	bool ok = ServerMgr::GetInstance().UpdateHeartbeat(service_id, new_ttl);

	if (!ok) {
		response->set_success(false);
		response->set_error_msg("Failed to update heartbeat");
		return Status::OK;
	}

	response->set_success(true);
	response->set_error_msg("ok");
	response->set_ttl_seconds(static_cast<int32_t>(new_ttl.count()));
	return Status::OK;
}



bool RegisterGrpcImpl::valifyToken(const std::string& token)
{
	if (tokensWhiteList.find(token) != tokensWhiteList.end()) {
		return true;
	}
	return false;
}


