#include "UserMgr.h"

UserMgr::~UserMgr()
{
	uid_to_session_.clear();
}

std::shared_ptr<CSession> UserMgr::getSession(std::string uuid)
{
	std::lock_guard<std::mutex> lock(mutex_);
	auto iter = uid_to_session_.find(uuid);
	if (iter == uid_to_session_.end()) {
		return nullptr;
	}
	return iter->second;
}

void UserMgr::setUserSession(std::string uuid, std::shared_ptr<CSession>session)
{
	std::lock_guard<std::mutex> lock(mutex_);
	uid_to_session_[uuid] = session;
}

void UserMgr::removeUserSession(std::string uuid)
{
	{
		std::lock_guard<std::mutex> lock(mutex_);
		uid_to_session_.erase(uuid);
	}
}

UserMgr::UserMgr()
{
}
