#pragma once
#include "Singleton.h"
#include "MySQLDAO.h"

class MySQLMgr :public Singleton<MySQLMgr>
{
	friend class Singleton<MySQLMgr>;
public:
	~MySQLMgr();
	int regUser(UserRegistrationDTO& regInfo);
private:
	MySQLMgr();
	MysqlDAO dao_;
};