#pragma once
#include <grpcpp/grpcpp.h>
#include <string>

#include "message.grpc.pb.h"
#include "message.pb.h"

using grpc::Channel;
using grpc::ServerContext;
using grpc::Status;
using message::GetChatServerReq;
using message::GetChatServerRsp;
using message::LoginReq;
using message::LoginRsp;
using message::StatusService;

//用于本服务器进行调度的聊天服务器的元信息
class  ChatServer {
public:
	ChatServer() :host(""), port(""), name(""), con_count(0) {}
	ChatServer(const ChatServer& cs) :host(cs.host), port(cs.port), name(cs.name), con_count(cs.con_count) {}
	ChatServer& operator=(const ChatServer& cs) {
		if (&cs == this) {
			return *this;
		}

		host = cs.host;
		name = cs.name;
		port = cs.port;
		con_count = cs.con_count;
		return *this;
	}
	std::string host;
	std::string port;
	std::string name;
	int con_count;
};

class  StatusGrpcImpl final :public StatusService::Service
{
public:
	StatusGrpcImpl();
	Status GetChatServer(ServerContext* context, const GetChatServerReq* request, GetChatServerRsp* response);
	Status Login(ServerContext* context, const LoginReq* request, LoginRsp* response);
private:
	void insertToken(int uid, std::string token);
	ChatServer getChatServer();
	std::unordered_map<std::string, ChatServer> servers_;
	std::mutex mutex_;
};