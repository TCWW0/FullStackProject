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