#pragma once

#include <grpcpp/grpcpp.h>
#include <grpcpp/impl/status.h> 
#include "const.h"
#include "Singleton.h"
#include "ConfigMgr.h"
#include "message.grpc.pb.h"
#include "message.pb.h"
#include <map>
#include <json/json.h>
#include <json/value.h>
#include <json/reader.h>

using grpc::Channel;
using grpc::Status;
using grpc::ClientContext;

using message::AddFriendReq;
using message::AddFriendRsp;

using message::AuthFriendReq;
using message::AuthFriendRsp;

using message::GetChatServerRsp;
using message::LoginRsp;
using message::LoginReq;
using message::ChatService;

using message::TextChatMsgReq;
using message::TextChatMsgRsp;
using message::TextChatData;

class ChatGrpcConPool {
public:
	ChatGrpcConPool(size_t size, std::string host, std::string port)
		:_host(host), _port(port), _b_stop(false)
	{
		for (size_t i = 0; i < size; i++) {
			std::shared_ptr<Channel> channel = grpc::CreateChannel(host + ":" + port,
				grpc::InsecureChannelCredentials());
			_connections.push(ChatService::NewStub(channel));
		}
	}

	std::unique_ptr<ChatService::Stub> getConnection() {
		std::unique_lock<std::mutex> lock(_mutex);
		_cond.wait(lock, [this]() {
			if (_b_stop) {
				return true;		
			}
			else {
				return !_connections.empty();		
			}
			});
		if (_b_stop) {		
			return nullptr;
		}
		std::unique_ptr<ChatService::Stub> con = std::move(_connections.front());
		_connections.pop();
		return con;
	}

	void returnConnection(std::unique_ptr<ChatService::Stub> con) {
		std::lock_guard<std::mutex> lock(_mutex);
		if (_b_stop) {	
			return;
		}
		_connections.push(std::move(con));
		_cond.notify_one();
	}

	void Close() {
		std::lock_guard<std::mutex> lock(_mutex);
		_b_stop = true;
		while (!_connections.empty()) {
			_connections.pop();
		}
	}
	~ChatGrpcConPool() {
		Close();
		_cond.notify_all();
	}

private:
	std::atomic<bool> _b_stop;			//标识当前服务器是否已经准备结束
	std::string _host;
	std::string _port;
	std::queue<std::unique_ptr<ChatService::Stub>>_connections;	//用来储存该连接池管理着的连接
	std::mutex _mutex;
	std::condition_variable _cond;
};


class ChatGrpcClient :public Singleton<ChatGrpcClient> {
	friend class Singleton<ChatGrpcClient>;
public:
	~ChatGrpcClient();
	AuthFriendRsp NotifyAuthFriend(std::string server, AuthFriendReq request);
	AddFriendRsp NotifyAddFriend(std::string server, AddFriendReq request);
	TextChatMsgRsp NotifyTextChatMsg(std::string server_ip, const TextChatMsgReq& req, const Json::Value& rtvalue);

private:
	ChatGrpcClient();
	std::map<std::string, std::unique_ptr<ChatGrpcConPool>>_pools;
};
