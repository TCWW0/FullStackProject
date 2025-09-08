#include "CSession.h"
#include "Logger.h"
#include "LogicSystem.h"
#include "RedisMgr.h"
#include <boost/uuid.hpp>

CSession::CSession(boost::asio::io_context& ioc, CServer* server)
	:socket_(ioc), buffer_{}, fServer_(server), b_stop_(false), user_id_(-1)
{
	boost::uuids::random_generator generator;
	boost::uuids::uuid uuid_ = generator();
	session_id_ = to_string(uuid_);
	recv_head_node_ = std::make_shared<MsgNode>(HEAD_TOTAL_LEN);
}

void CSession::Start()
{
	handleReadHead(HEAD_TOTAL_LEN);
}

std::string CSession::getSessionId()
{
	return session_id_;
}

tcp::socket& CSession::getSocket()
{
	return socket_;
}

void CSession::setUserId(int uid)
{
	this->user_id_ = uid;
}

int CSession::getUserId()
{
	return user_id_;
}

void CSession::send(const std::string& msg, const short& msg_id)
{
	std::lock_guard<std::mutex> lock(send_mutex_);
	int send_que_size = send_queue_.size();
	if (send_que_size > MAX_SENDQUE) {
		LOG_WARN("Session had too much info to send");
		return;
	}

	send_queue_.push(std::make_shared<SendNode>(msg.c_str(), msg.length(), msg_id));
	if (send_que_size > 0) {
		return;		//避免重复唤醒
	}
	auto& msg_node = send_queue_.front();
	boost::asio::async_write(socket_, boost::asio::buffer(msg_node->_data, msg_node->_total_len),
		std::bind(&CSession::handleWrite, this, std::placeholders::_1, shared_from_this()));
}

void CSession::notifyOffline(int uid)
{
	Json::Value rtnValue;
	rtnValue["error"] = ErrorCodes::Success;
	rtnValue["uid"] = uid;
	std::string rtn_str = rtnValue.toStyledString();
	send(rtn_str, ID_NOTIFY_OFF_LINE_REQ);
	return;
}

void CSession::handleReadHead(std::size_t len)
{
	auto self = shared_from_this();
	handleReadFull(len, [self](const boost::system::error_code& ec, std::size_t bytes_transferred) {
		if (ec) {
			//这里可能是对端发送的Fin包可能，所以不要在这里给出日志打印，可以给出简单的提示
			//发生错误，直接从上层移除对应的监控，本身等待杀死，引用计数归零
			self->fServer_->removeSession(self->getSessionId());
			return;
		}
		if (bytes_transferred < HEAD_TOTAL_LEN) {	//理论上是不会到达这里的，谁知道呢
			LOG_ERROR("Unknown Error,To Many Data Read In handleReadLen");
			self->fServer_->removeSession(self->getSessionId());
			return;
		}

		self->recv_head_node_->Clear();
		short msg_id = 0;
		memcpy(&msg_id, self->buffer_, HEAD_ID_LEN);
		msg_id = boost::asio::detail::socket_ops::network_to_host_short(msg_id);
		if (msg_id > MAX_LENGTH) {
			LOG_ERROR("Unvalid Msg ID");
			self->fServer_->removeSession(self->getSessionId());
			return;
		}

		short msg_len = 0;
		memcpy(&msg_len, self->buffer_ + HEAD_ID_LEN, HEAD_DATA_LEN);
		msg_len = boost::asio::detail::socket_ops::network_to_host_short(msg_len);
		if (msg_len > MAX_LENGTH) {
			LOG_ERROR("Unvalid Msg Length");
			self->fServer_->removeSession(self->getSessionId());
			return;
		}

		self->recv_body_node_ = std::make_shared<RecvNode>(msg_len, msg_id);
		self->handleReadBody(msg_len);
		});

}

void CSession::handleReadBody(short len)
{
	auto self = shared_from_this();
	handleReadFull(len, [self, len](const boost::system::error_code& ec, std::size_t bytes_transferred) {
		if (ec) {
			self->fServer_->removeSession(self->getSessionId());
			self->close();

			auto uid_str = std::to_string(self->user_id_);
			auto lock_key = LOCK_PREFIX + uid_str;
			auto identifier = RedisMgr::GetInstance().acquireLock(lock_key, LOCK_TIME_OUT, ACQUIRE_TIME_OUT);
			Defer defer([identifier, lock_key, self]() {
				self->fServer_->removeSession(self->session_id_);
				RedisMgr::GetInstance().releaseLock(lock_key, identifier);
				});
			if (identifier.empty()) {
				return;
			}
			std::string redis_session_id = "";
			auto bsuccess = RedisMgr::GetInstance().Get(USER_SESSION_PREFIX + uid_str, redis_session_id);
			if (!bsuccess) {
				return;
			}
			if (redis_session_id != self->getSessionId()) {
				//此处说明有服务器异地登录了
				return;
			}
			RedisMgr::GetInstance().Del(USER_SESSION_PREFIX + uid_str);
			RedisMgr::GetInstance().Del(USERIPPREFIX + uid_str);
			return;
		}
		if (bytes_transferred < len) {	//理论上是不会到达这里的，谁知道呢
			LOG_ERROR("Unknown Error,To Many Data Read In handleReadLen");
			self->close();
			self->fServer_->removeSession(self->getSessionId());
			return;
		}
		//一般来说，这里的bytes_transferred和len的长度是一样的
		memcpy(self->recv_body_node_->_data, self->buffer_, bytes_transferred);
		self->recv_body_node_->_cur_len += bytes_transferred;
		self->recv_body_node_->_data[self->recv_body_node_->_total_len] = '\0';

		//TODO.实现对应的消息处理的投递
		LogicSystem::GetInstance().postTaskToQue(std::make_shared<LogicNode>(self->shared_from_this(), self->recv_body_node_));

		self->handleReadHead(HEAD_TOTAL_LEN);
		});
}

//一次性读取total_len长度的数据，并在读取完成之后触发回调
//当然，读取本身可能失败，此时也直接触发回调
void CSession::handleReadFull(std::size_t total_len, Handler hanlder)
{
	::memset(buffer_, 0, MAX_LENGTH);
	handleReadLen(0, total_len, hanlder);
}

void CSession::handleReadLen(std::size_t read_len, std::size_t total_len, Handler handler)
{
	auto self = shared_from_this();
	socket_.async_read_some(boost::asio::buffer(buffer_ + read_len, total_len - read_len),
		[handler, self, read_len, total_len](const boost::system::error_code& ec, std::size_t bytestransferred) {
			if (ec) {	//若发生错误，不必继续读取，只需要回送给上层让其自行处理即可
				handler(ec, read_len + bytestransferred);
				return;
			}
			//实际上只可能出现==这种情况，一但出现>的情况是严重的错误
			if (read_len + bytestransferred == total_len) {
				handler(ec, read_len + bytestransferred);
				return;
			}
			if (read_len + bytestransferred >= total_len) {
				std::cerr << "error design,cause error read from data" << std::endl;
				handler(ec, read_len + bytestransferred);
				return;
			}
			//此时就是对应的没有收到足够的数据，继续注册回调，等待下次唤醒
			self->handleReadLen(read_len + bytestransferred, total_len, handler);
		});
}

void CSession::close()
{
	if (!b_stop_) {
		socket_.close();
		b_stop_ = true;
	}
}

void CSession::handleWrite(const boost::system::error_code& error, std::shared_ptr<CSession> shared_self)
{
	try {
		if (!error) {
			std::lock_guard<std::mutex> lock(send_mutex_);
			send_queue_.pop();
			if (!send_queue_.empty()) {
				auto& msgNode = send_queue_.front();
				boost::asio::async_write(socket_, boost::asio::buffer(msgNode->_data, msgNode->_total_len),
					std::bind(&CSession::handleWrite, this, std::placeholders::_1, shared_from_this()));
			}
		}
		else {
			LOG_ERROR("handle write failed,error is %s", error.message());
			close();
			//_server->ClearSession(_session_id);
		}
	}
	catch (std::exception& e) {
		std::cerr << "Exception code: " << e.what() << std::endl;
	}
}

LogicNode::LogicNode(std::shared_ptr<CSession>session, std::shared_ptr<RecvNode>recv_node)
{
	session_ = session;
	recv_node_ = recv_node;
}
