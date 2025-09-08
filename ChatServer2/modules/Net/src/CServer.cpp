#include "CServer.h"
#include "CSession.h"
#include "AsioIOServicePool.h"
#include "Logger.h"
#include "const.h"
#include "UserMgr.h"

CServer::CServer(boost::asio::io_context& ioc, short port)
	:ioc_(ioc), port_(port), acceptor_(ioc_, tcp::endpoint(tcp::v4(), port))
{
}

//不要在构造函数内部去启动它，在外部自己手动start下就行
void CServer::Start()
{
	auto& service = AsioIOServicePool::GetInstance().GetIOService();
	std::shared_ptr<CSession> session = std::make_shared<CSession>(service, this);
	acceptor_.async_accept(session->getSocket(), std::bind(&CServer::HandleAccept, this, session, std::placeholders::_1));
}

void CServer::removeSession(const std::string& uuid)
{
	LOG_DEBUG("CServer::removeSession called for session: %s", uuid.c_str());
	std::lock_guard<std::mutex> lock(mutex_);
	if (uid_to_session_.find(uuid) != uid_to_session_.end()) {
		auto uid = uid_to_session_[uuid]->getUserId();
		UserMgr::GetInstance().RmvUserSession(uid, uuid);
	}
	uid_to_session_.erase(uuid);
	LOG_DEBUG("CServer::removeSession completed for session: %s", uuid.c_str());
}

void CServer::HandleAccept(std::shared_ptr<CSession> session, const boost::system::error_code& ec)
{
	if (ec) {
		LOG_DEBUG("Failed To Acceptor a New Connection");
		return;
	}
	LOG_DEBUG("Accepted a new connection");
	session->Start();
	{
		std::lock_guard<std::mutex> lock(mutex_);
		uid_to_session_.emplace(std::make_pair(session->getSessionId(), session));
	}
	Start();
}
