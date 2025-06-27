#pragma once

#include "Singleton.h"
#include <unordered_map>
#include <memory>
#include <mutex>

class CSession;
class UserMgr : public Singleton<UserMgr>
{
	friend class Singleton<UserMgr>;

public:
	~UserMgr();
	std::shared_ptr<CSession> getSession(std::string uuid);
	void setUserSession(std::string uuid, std::shared_ptr<CSession> session);
	void removeUserSession(std::string uuid);

private:
	UserMgr();
	std::mutex mutex_;
	std::unordered_map<std::string, std::shared_ptr<CSession>> uid_to_session_;
};