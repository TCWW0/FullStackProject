#pragma once
#include "message.grpc.pb.h"
#include "message.pb.h"
#include "Singleton.h"
#include <grpcpp/grpcpp.h>
#include <queue>
#include <condition_variable>
#include <atomic>
#include <mutex>

using grpc::Channel;
using grpc::Status;
using grpc::ClientContext;
using message::StatusService;
using message::GetChatServerReq;
using message::GetChatServerRsp;

//对于StatusServer服务器进行连接的Grpc服务池
class StatusServerConnPool
{
public:
	StatusServerConnPool();
	std::unique_ptr<StatusService::Stub> getStatusStub();
	void returnStatusStub(std::unique_ptr<StatusService::Stub>);
	void close();
	~StatusServerConnPool();

private:
	std::queue<std::unique_ptr<StatusService::Stub>> pool_;

	std::atomic<bool> b_stop_;
	std::string server_ip_;
	std::string port_;
	int poolSize_;

	std::mutex mutex_;
	std::condition_variable cond_;
};

class StatusGrpcClient :public Singleton< StatusGrpcClient>
{
	friend class Singleton< StatusGrpcClient>;
public:
	~StatusGrpcClient();
	GetChatServerRsp GetChatServer(int uid);
private:
	StatusGrpcClient();
	std::unique_ptr<StatusServerConnPool> pool_;
};