#include "ChatGrpcClient.h"

//我们需要向对端所在的服务器发出一次数据包用来通知该服务器去通知对应的客户端通过好友了
AuthFriendRsp ChatGrpcClient::NotifyAuthFriend(std::string server, AuthFriendReq request)
{
	AuthFriendRsp rsp;
	Defer defer([&rsp, &request]() {
		rsp.set_error(ErrorCodes::Success);
		rsp.set_fromuid(request.fromuid());
		rsp.set_touid(request.touid());
		});
	auto find_iter = _pools.find(server);
	if (find_iter == _pools.end()) {
		return rsp;
	}
	auto& pool = find_iter->second;
	ClientContext context;
	auto stub = pool->getConnection();
	Status status = stub->NotifyAuthFriend(&context, request, &rsp);
	Defer defercon([&stub, this, &pool]() {
		pool->returnConnection(std::move(stub));
		});
	if (!status.ok()) {
		rsp.set_error(ErrorCodes::RPCFailed);
	}

	return rsp;
}


AddFriendRsp ChatGrpcClient::NotifyAddFriend(std::string server, AddFriendReq request)
{
	AddFriendRsp rsp;
	Defer defer([&rsp, &request]() {
		rsp.set_error(ErrorCodes::Success);
		rsp.set_applyuid(request.applyuid());
		rsp.set_touid(request.touid());
		});
	auto find_iter = _pools.find(server);
	if (find_iter == _pools.end()) {
		return rsp;
	}
	auto& pool = find_iter->second;
	ClientContext context;
	auto stub = pool->getConnection();
	Status status = stub->NotifyAddFriend(&context, request, &rsp);
	Defer defercon([&stub, this, &pool]() {
		pool->returnConnection(std::move(stub));
		});
	if (!status.ok()) {
		rsp.set_error(ErrorCodes::RPCFailed);
		return rsp;
	}

	return rsp;
}

TextChatMsgRsp ChatGrpcClient::NotifyTextChatMsg(std::string server_ip, const TextChatMsgReq& req, const Json::Value& rtvalue)
{
	TextChatMsgRsp rsp;
	rsp.set_error(ErrorCodes::Success);

	Defer defer([&rsp, &req]() {
		rsp.set_fromuid(req.fromuid());
		rsp.set_touid(req.touid());
		for (const auto& text_data : req.textmsgs()) {
			TextChatData* new_msg = rsp.add_textmsgs();
			new_msg->set_msgid(text_data.msgid());
			new_msg->set_msgcontent(text_data.msgcontent());
		}

		});

	auto find_iter = _pools.find(server_ip);
	if (find_iter == _pools.end()) {
		return rsp;
	}

	auto& pool = find_iter->second;
	ClientContext context;
	auto stub = pool->getConnection();
	Status status = stub->NotifyTextChatMsg(&context, req, &rsp);
	Defer defercon([&stub, this, &pool]() {
		pool->returnConnection(std::move(stub));
		});

	if (!status.ok()) {
		rsp.set_error(ErrorCodes::RPCFailed);
		return rsp;
	}

	return rsp;
}

ChatGrpcClient::~ChatGrpcClient()
{
	for (auto& pool : _pools) {
		pool.second->Close();
	}
}

ChatGrpcClient::ChatGrpcClient()
{
	ConfigMgr cfgr = ConfigMgr::Inst();
	std::string server_list = cfgr["PeerServer"]["Servers"];		

	std::stringstream ss(server_list);		
	std::string server;						

	while (getline(ss, server, ',')) {
		std::string host = cfgr[server]["Host"];
		std::string port = cfgr[server]["Port"];
		_pools[server] = std::make_unique< ChatGrpcConPool>(5, host, port);
	}
}
