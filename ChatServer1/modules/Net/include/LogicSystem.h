#pragma once
#include "Singleton.h"
#include "CSession.h"
#include "json/value.h"
#include "json/reader.h"
#include "Data.h"
#include "message.grpc.pb.h"
#include "message.pb.h"

#include <thread>
#include <functional>
#include <string>
#include <map>
#include <queue>
#include <mutex>

using FunCallBack = std::function<void(std::shared_ptr<CSession>, const short& msg_id, const std::string& msg_data)>;

class CServer;
class LogicSystem : public Singleton<LogicSystem>
{
	friend class Singleton<LogicSystem>;
public:
	~LogicSystem();
	void postTaskToQue(std::shared_ptr<LogicNode> node);
	void setServer(std::shared_ptr<CServer> pserver);

private:
	void registerCallBack();
	void LoginHandler(std::shared_ptr<CSession> session, const short& msg_id, const std::string& msg_data);
	void SearchInfoHandler(std::shared_ptr<CSession> session, const short& msg_id, const std::string& msg_data);
	void AddFriendApply(std::shared_ptr<CSession> session, const short& msg_id, const std::string& msg_data);
	void DealChatTextMsg(std::shared_ptr<CSession> session, const short& msg_id, const std::string& msg_data);
	void AuthFriendApply(std::shared_ptr<CSession> session, const short& msg_id, const std::string& msg_data);

	bool GetBaseInfo(std::string base_key, int uid, std::shared_ptr<UserInfo>& userInfo);
	bool GetFriendApplyInfo(int to_uid, std::vector<std::shared_ptr<ApplyInfo>>& list);
	bool GetFriendList(int to_uid, std::vector<std::shared_ptr<UserInfo>>& list);
	bool isPureDigit(const std::string& str);
	void GetUserByUid(const std::string& uid_str, Json::Value& rtnValue);
	void GetUserByName(const std::string& name_str, Json::Value& rtnValue);
	
	void DealMsg();

	LogicSystem();
	std::mutex mutex_;
	std::condition_variable consume_cond_;
	std::thread worker_thread_;
	std::map<short, FunCallBack> fun_callbacks_;

	std::queue<std::shared_ptr<LogicNode>> consume_queue_;
	bool b_stop_;
	std::shared_ptr<CServer> p_server_;
};