#pragma once
#include "Singleton.h"
#include "MySQLDAO.h"


class MySQLMgr :public Singleton<MySQLMgr>
{
	friend class Singleton<MySQLMgr>;
public:
	~MySQLMgr();
	int regUser(UserRegistrationDTO& regInfo);
	ErrorCodes resetPwd(UserResetPwdDTO& resetInfo);
	bool checkLogin(const UserLoginReqDTO& req, UserLoginRspDTO& rsp);
	bool getFriendList(int self_id, std::vector<std::shared_ptr<UserInfo>>& friendList);
	bool getApplyList(int touid, std::vector<std::shared_ptr<ApplyInfo>>& applyList, int begin, int limit);
	std::shared_ptr<UserInfo> GetUserByUid(int uid);
	std::shared_ptr<UserInfo> GetUserByName(std::string name);
	bool addFriendApply(const int& from, const int& to);
	int authFriendApply(const int& from, const int& to);
private:
	MySQLMgr();
	MysqlDAO dao_;
};