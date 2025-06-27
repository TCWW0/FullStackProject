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


