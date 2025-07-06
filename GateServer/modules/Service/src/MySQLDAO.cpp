#include "MySQLDAO.h"
#include "ConfigMgr.h"
#include "Logger.h"

MysqlPool::MysqlPool()
{
	try {
		auto& cfgMgr = ConfigMgr::Inst();

		ip_ = cfgMgr["Mysql"]["Host"];
		port_ = static_cast<int>(std::stoi(cfgMgr["Mysql"]["Port"]));
		user_ = cfgMgr["Mysql"]["User"];
		password_ = cfgMgr["Mysql"]["Passwd"];
		schema_ = cfgMgr["Mysql"]["Schema"];
		poolSize_ = static_cast<size_t>(std::stoull(cfgMgr["Mysql"]["PoolSize"]));

		LOG_INFO("Mysql.Host: %s", ip_.c_str());
		LOG_INFO("Mysql.Port: %d", port_);
		LOG_INFO("Mysql.User: %s", user_.c_str());
		LOG_INFO("Mysql.Passwd: %s", password_.c_str());
		LOG_INFO("Mysql.Schema: %s", schema_.c_str());
		LOG_INFO("Mysql.PoolSize: %d", poolSize_);

		std::string host = cfgMgr["Mysql"]["Host"];
		std::string portStr = cfgMgr["Mysql"]["Port"];
		std::string user = cfgMgr["Mysql"]["User"];
		std::string passwd = cfgMgr["Mysql"]["Passwd"];
		std::string schema = cfgMgr["Mysql"]["Schema"];

		int port = std::stoi(portStr);

		for (int i = 0; i < poolSize_; i++) {
			mysqlx::Session session(ip_, port_, user_, password_, schema_);
			auto currentTime = std::chrono::system_clock::now().time_since_epoch();
			int64_t timestamp = std::chrono::duration_cast<std::chrono::seconds>(currentTime).count();
			pool_.push(std::make_unique<SqlSession>(std::move(session), timestamp));
		}
	}
	catch (std::exception& e) {
		LOG_ERROR("Fail To Initialize the MySQLPool,message is %s", e.what());
	}
	
}

MysqlService MysqlPool::getConnection()
{
	std::unique_lock<std::mutex> lock(mutex_);
	wait_cond_.wait(lock, [this]() {
		if (b_stop_)return true;	//当池子本身已经停止时没必要等待，直接跳出进行对应的返回
		return !pool_.empty();		//当池子为空时，返回false，进入休眠
	});
	if (b_stop_) {
		return nullptr;
	}
	MysqlService conn(std::move(pool_.front()));
	pool_.pop();
	return conn;
}

//TODO,进行一层更强大的防护，只对于有效的连接返回
void MysqlPool::returnConnection(MysqlService service)
{
	std::unique_lock<std::mutex> lock(mutex_);
	if (b_stop_)return;
	pool_.push(std::move(service));
	wait_cond_.notify_one();
}

//需要注意，我们在这里就直接停止对应的服务，清空连接，不在对应的析构中做，可能竞态
void MysqlPool::close()
{
	std::lock_guard<std::mutex> lock(mutex_);
	b_stop_ = true;
	wait_cond_.notify_all();
	while (!pool_.empty()) {
		pool_.pop();
	}
}

//安全启动，设置对应的休眠事件为每一分钟检测一次
void MysqlPool::run()
{
	check_thread_ = std::thread([this]() {
		while (!b_stop_) {
			checkAndKeepAlive();
			std::this_thread::sleep_for(std::chrono::seconds(60));
		}
	});
	check_thread_.detach();
	LOG_INFO("MySQLPool initialization successful");
}

void MysqlPool::checkAndKeepAlive()
{
	std::lock_guard<std::mutex> lock(mutex_);
	int currentSize = pool_.size();
	auto currentTime = std::chrono::system_clock::now().time_since_epoch();
	int64_t currentTimestamp = std::chrono::duration_cast<std::chrono::seconds>(currentTime).count();
	for (int i = 0; i < currentSize; i++) {
		MysqlService  conn= std::move(pool_.front());
		pool_.pop();
		Defer defer([this, &conn]() {
			pool_.push(std::move(conn));
		});
		if (currentTimestamp - conn->last_open_time_ < 20)continue;	

		try {
			conn->session_->sql("SELECT 1").execute();
			conn->last_open_time_ = currentTimestamp;
		}
		catch (std::exception& e) {
			LOG_ERROR("One Mysql Connection dead");
			try {
				conn = std::make_unique<SqlSession>(
					mysqlx::Session(ip_, port_, user_, password_, schema_),
					currentTimestamp);
			}
			catch (...) {
				LOG_ERROR("Failed to recreate MySQL connection");
			}
		}
	}

}

MysqlDAO::MysqlDAO()
{
	pool_ = std::make_unique<MysqlPool>();
	pool_->run();
}

MysqlDAO::~MysqlDAO()
{

}

int MysqlDAO::regUser(UserRegistrationDTO& regInfo)
{
	auto conn = this->pool_->getConnection();
	Defer defer([this, &conn]() {
		pool_->returnConnection(std::move(conn));
	});

	try {
		auto res = conn->session_->sql("CALL proc_reg_user(? , ? , ?)").bind(regInfo.username, regInfo.email, regInfo.password).execute();
		auto row = res.fetchOne();
		if (!row.isNull()) {
			return static_cast<int>(row[0]);
		}
		return -10086;
	}
	catch (const mysqlx::Error& e) {
		LOG_ERROR("MySQL error: %s", e.what());
		return -99999;
	}
	catch (const std::exception& e) {
		LOG_ERROR("Exception: %s", e.what());
		return -99999;
	}

}

ErrorCodes MysqlDAO::resetPwd(UserResetPwdDTO& resetInfo)
{
	auto conn = this->pool_->getConnection();
	Defer defer([this, &conn]() {
		pool_->returnConnection(std::move(conn));
		});

	try {
		auto res = conn->session_->sql("CALL proc_reg_user(? , ? , ?)").bind(resetInfo.name, resetInfo.email, resetInfo.password).execute();
		auto row = res.fetchOne();
		if (!row.isNull()) {
			int  num = static_cast<int>(row[0]);
			return static_cast<ErrorCodes> (num);
		}
		return ErrorCodes::Unknown;
	}
	catch (const mysqlx::Error& e) {
		LOG_ERROR("MySQL error: %s", e.what());
		return ErrorCodes::Unknown;
	}
	catch (const std::exception& e) {
		LOG_ERROR("Exception: %s", e.what());
		return ErrorCodes::Unknown;
	}
}

bool MysqlDAO::checkLogin(const UserLoginReqDTO& req, UserLoginRspDTO& rsp)
{
	auto conn = this->pool_->getConnection();
	Defer defer([this, &conn]() {
		pool_->returnConnection(std::move(conn));
	});
	if (conn == nullptr) return false;
	try {
		auto& res = conn->session_->sql("SELECT  uid, name, email, pwd FROM user WHERE email = ?").bind(req.email).execute();
		auto row = res.fetchOne();

		// 如果没有找到用户，则返回 false
		if (!row) return false;

		std::string pwd = row[3].get<std::string>();
		if (pwd != req.password) {
			return false;
		}

		rsp.uid = row[0].get<int>();
		rsp.name = row[1].get<std::string>();
		rsp.email = row[2].get<std::string>();
		rsp.password = pwd;
		return true;
	}
	catch (const mysqlx::Error& e) {
		LOG_ERROR("MySQL error: %s", e.what());
		return false;
	}
	catch (const std::exception& e) {
		LOG_ERROR("Exception: %s", e.what());
		return false;
	}
}