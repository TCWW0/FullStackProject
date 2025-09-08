#pragma once

#include <boost/asio.hpp>
#include <memory>
#include <queue>
#include <mutex>
#include <functional>
#include <queue>
#include "const.h"
#include "MsgNode.h"
#include "CServer.h"

using boost::asio::ip::tcp;

using Handler = std::function<void(const boost::system::error_code&, std::size_t)>;

class CSession :public std::enable_shared_from_this<CSession>
{
public:
	CSession(boost::asio::io_context& ioc, CServer* server);
	void Start();
	std::string getSessionId();
	tcp::socket& getSocket();
	void setUserId(int uid);
	int getUserId();

	void send(const std::string& msg, const short& msg_id);
	void notifyOffline(int uid);
private:
	void handleReadHead(std::size_t len = HEAD_TOTAL_LEN);
	void handleReadBody(short len);
	void handleReadFull(std::size_t total_len, Handler hanlder);
	void handleReadLen(std::size_t read_len, std::size_t total_len, Handler handler);

	void handleWrite(const boost::system::error_code& error, std::shared_ptr<CSession> shared_self);
	void close();

	std::mutex mutex_;
	tcp::socket socket_;
	char buffer_[MAX_LENGTH];

	int user_id_;
	CServer* fServer_;
	std::string session_id_;
	bool b_stop_;

	std::shared_ptr<RecvNode> recv_body_node_;		//接受TLV的Body信息
	std::shared_ptr<MsgNode> recv_head_node_;		//接受TLV的头部信息

	std::mutex send_mutex_;
	std::queue<std::shared_ptr<SendNode>> send_queue_;				//当前本session的信息发送队列
};

class LogicSystem;
class LogicNode {
	friend class LogicSystem;
public:
	LogicNode(std::shared_ptr<CSession>, std::shared_ptr<RecvNode>);
private:
	std::shared_ptr<CSession> session_;
	std::shared_ptr<RecvNode> recv_node_;
};