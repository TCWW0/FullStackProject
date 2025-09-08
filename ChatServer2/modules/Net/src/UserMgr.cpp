#include "UserMgr.h"
#include "CSession.h"

UserCenter::~UserCenter()
{
	this->_users.clear();
}

std::shared_ptr<CSession> UserCenter::getSessionByToken(const std::string& token)
{
	std::lock_guard<std::mutex> lock(_mutex);
	auto it = _users.find(token);
	if (it == _users.end()) {		//未找到返回一个空指针
		return nullptr;
	}
	return it->second;

}

bool UserCenter::findSessionByToken(const std::string& token)
{
	std::lock_guard<std::mutex> lock(_mutex);
	if (_users.find(token) == _users.end()) {	//未找到返回一个空指针
		return false;
	}
	return true;
}

bool UserCenter::deleteSessionByToken(const std::string& token)
{
	std::lock_guard<std::mutex> lock(_mutex);
	if (_users.find(token) == _users.end()) {	//未找到返回一个空指针
		LOG_WARN("[UserInfo] try to delete a unknown session");
		return false;
	}
	_users.erase(token);
	return true;
}

UserCenter::UserCenter()
{
}
//=========================================================================

UserMgr:: ~UserMgr() {
	_uid_to_session.clear();
}


std::shared_ptr<CSession> UserMgr::GetSession(int uid)
{
	std::lock_guard<std::mutex> lock(_session_mtx);
	auto iter = _uid_to_session.find(uid);
	if (iter == _uid_to_session.end()) {
		return nullptr;
	}

	return iter->second;
}

void UserMgr::SetUserSession(int uid, std::shared_ptr<CSession> session)
{
	std::lock_guard<std::mutex> lock(_session_mtx);
	_uid_to_session[uid] = session;
}

void UserMgr::RmvUserSession(int uid, std::string session_id)
{
	{
		std::lock_guard<std::mutex> lock(_session_mtx);
		auto iter = _uid_to_session.find(uid);
		if (iter == _uid_to_session.end()) {
			return;
		}
		auto session_id_ = iter->second->getSessionId();
		if (session_id != session_id_) {
			return;
		}
		_uid_to_session.erase(uid);
	}

}

UserMgr::UserMgr()
{

}