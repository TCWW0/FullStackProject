#include "MySQLMgr.h"

MySQLMgr::MySQLMgr()
{
}

MySQLMgr::~MySQLMgr()
{
}

int MySQLMgr::regUser(UserRegistrationDTO& regInfo)
{
	return dao_.regUser(regInfo);
}

ErrorCodes MySQLMgr::resetPwd(UserResetPwdDTO& resetInfo)
{
	return dao_.resetPwd(resetInfo);
}

bool MySQLMgr::checkLogin(const UserLoginReqDTO& req, UserLoginRspDTO& rsp)
{
	return dao_.checkLogin(req, rsp);
}

std::shared_ptr<UserInfo> MySQLMgr::GetUserByUid(int uid)
{
	return dao_.getUserByUid(uid);
}

bool MySQLMgr::getFriendList(int self_id, std::vector<std::shared_ptr<UserInfo>>& friendList)
{
	return dao_.getFriendList(self_id, friendList);
}

bool MySQLMgr::getApplyList(int touid, std::vector<std::shared_ptr<ApplyInfo>>& applyList, int begin, int limit)
{
	return dao_.getApplyList(touid, applyList, begin, limit);
}

std::shared_ptr<UserInfo> MySQLMgr::GetUserByName(std::string name)
{
	return dao_.GetUserByName(name);
}

bool MySQLMgr::addFriendApply(const int& from, const int& to)
{
	return dao_.addFriendApply(from, to);
}

int MySQLMgr::authFriendApply(const int& from, const int& to)
{
	return dao_.authFriendApply(from, to);
}