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
private:
	MySQLMgr();
	MysqlDAO dao_;
};