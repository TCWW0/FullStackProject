#pragma once
#define LIBMYSQLCPPCONN_STATIC
#include <mysqlx/xdevapi.h>
#include <mysqlx/devapi/common.h>
#include <memory>
#include <string>
#include <queue>
#include <mutex>
#include <thread>
#include <condition_variable>

#include "UserDTO.h"
#include "const.h"

class SqlSession {
public:
	SqlSession(mysqlx::Session&& session, int64_t lasttime) :
		session_(std::make_unique<mysqlx::Session>(std::move(session))),last_open_time_(lasttime){ }
	std::unique_ptr<mysqlx::Session> session_;
	int64_t last_open_time_;
};

using MysqlService = std::unique_ptr<SqlSession>;

/**
* 1.不要滥用读写锁优化
* 2.注意外层需要通过RAII或者其他什么保证对应的连接的返回防止资源泄露
* 3.注意连接的保活，后续可以考虑引入对应的连接死亡时候的重新创建
*/
class MysqlPool
{
public:
	MysqlPool();
	MysqlService getConnection();
	void returnConnection(MysqlService service);
	void close();
	void run();
private:
	void checkAndKeepAlive();

	std::string ip_;
	int port_;
	std::string user_;
	std::string password_;
	std::string schema_;
	std::size_t poolSize_;		//这里其实更改为原子变量也行，毕竟瓶颈不在这里，但是没必要引入复杂性

	std::queue<MysqlService> pool_;
	std::mutex mutex_;
	std::atomic<bool> b_stop_;
	std::thread check_thread_;
	std::condition_variable wait_cond_;
};

class MysqlDAO
{
public:
	MysqlDAO();
	~MysqlDAO();
	int regUser(UserRegistrationDTO& regInfo);
	ErrorCodes resetPwd(UserResetPwdDTO& resetInfo);
	bool checkLogin(const UserLoginReqDTO& req, UserLoginRspDTO& rsp);
private:
	std::unique_ptr<MysqlPool> pool_;
};