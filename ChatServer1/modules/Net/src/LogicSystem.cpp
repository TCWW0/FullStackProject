#include "LogicSystem.h"
#include "Logger.h"
#include "RedisMgr.h"
#include "MySQLMgr.h"
#include "UserMgr.h"
#include "ChatGrpcClient.h"
#include <ConfigMgr.h>

LogicSystem::LogicSystem():b_stop_(false),p_server_(nullptr)
{
	registerCallBack();
	worker_thread_ = std::thread(&LogicSystem::DealMsg, this);
}

LogicSystem::~LogicSystem()
{
	b_stop_ = true;
	consume_cond_.notify_all();
	worker_thread_.join();
}

void LogicSystem::postTaskToQue(std::shared_ptr<LogicNode> node)
{
	std::unique_lock<std::mutex> lock(mutex_);
	consume_queue_.push(std::move(node));
	if (consume_queue_.size() == 1) {
		lock.unlock();
		consume_cond_.notify_one();
	}
}

void LogicSystem::setServer(std::shared_ptr<CServer> pserver)
{
	p_server_ = pserver;
}

void LogicSystem::registerCallBack()
{
	fun_callbacks_[MSG_CHAT_LOGIN] = std::bind(&LogicSystem::LoginHandler, this,
		std::placeholders::_1, std::placeholders::_2, std::placeholders::_3);
	fun_callbacks_[ID_SEARCH_USER_REQ] = std::bind(&LogicSystem::SearchInfoHandler, this,
		std::placeholders::_1, std::placeholders::_2, std::placeholders::_3);
	fun_callbacks_[ID_ADD_FRIEND_REQ] = std::bind(&LogicSystem::AddFriendApply, this,
		std::placeholders::_1, std::placeholders::_2, std::placeholders::_3);
	fun_callbacks_[ID_AUTH_FRIEND_REQ] = std::bind(&LogicSystem::AuthFriendApply, this,
		std::placeholders::_1, std::placeholders::_2, std::placeholders::_3);
	fun_callbacks_[ID_TEXT_CHAT_MSG_REQ] = std::bind(&LogicSystem::DealChatTextMsg, this,
		std::placeholders::_1, std::placeholders::_2, std::placeholders::_3);
}

void LogicSystem::LoginHandler(std::shared_ptr<CSession> session, const short& msg_id, const std::string& msg_data)
{
	Json::Reader reader;
	Json::Value root;
	reader.parse(msg_data, root);
	auto uid = root["uid"].asInt();
	auto token = root["token"].asString();
	LOG_DEBUG("Login uid is %d, token is %s", uid, token.c_str());

	Json::Value rtnValue;
	Defer defer([this, &rtnValue, session]() {
		std::string rtn_str = rtnValue.toStyledString();
		session->send(rtn_str, MSG_CHAT_LOGIN_RSP);
	});

	//验证用户身份，通过id+token查找信息验证
	std::string uid_str = std::to_string(uid);
	std::string token_key = USERTOKENPREFIX + uid_str;
	std::string token_value = "";
	bool success = RedisMgr::GetInstance().Get( token_key, token_value);
	if (!success) {
		rtnValue["error"] = ErrorCodes::UidInvalid;
		return;
	}
	if (token != token_value) {
		rtnValue["error"] = ErrorCodes::TokenInvalid;
		return;
	}
	rtnValue["error"] = ErrorCodes::Success;

	//此处添加分布式锁，线程独占登录
	auto lock_key = LOCK_PREFIX + uid_str;
	auto identifier = RedisMgr::GetInstance().acquireLock(lock_key, LOCK_TIME_OUT, ACQUIRE_TIME_OUT);
	Defer defer2([this, identifier, lock_key]() {
		RedisMgr::GetInstance().releaseLock(lock_key, identifier);
		});

	//判断为本服或它服上的逻辑
	std::string uid_ip_value = "";
	auto uid_ip_key = USERIPPREFIX + uid_str;
	bool b_ip = RedisMgr::GetInstance().Get(uid_ip_key, uid_ip_value);
	if (b_ip) {
		auto& cfg = ConfigMgr::Inst();
		auto self_name = cfg["SelfServer"]["Name"];
		if (uid_ip_value == self_name) {
			auto old_session = UserMgr::GetInstance().GetSession(uid);

			if (old_session) {
				old_session->notifyOffline(uid);	//双重检查，避免误踢，后续等待更加精确的设计
				p_server_->removeSession(old_session->getSessionId());
			}
			else {
				//TODO,实现跨服踢人逻辑
			}
		}
	}

	std::string base_key = USER_BASE_INFO + uid_str;
	auto user_info = std::make_shared<UserInfo>();
	bool b_base = GetBaseInfo(base_key, uid, user_info);
	if (!b_base) {
		rtnValue["error"] = ErrorCodes::UidInvalid;
		return;
	}

	rtnValue["uid"] = uid;
	rtnValue["pwd"] = user_info->pwd;
	rtnValue["name"] = user_info->name;

	rtnValue["token"] = token_value;
	rtnValue["email"] = user_info->email;
	rtnValue["nick"] = user_info->nick;
	rtnValue["desc"] = user_info->desc;
	rtnValue["sex"] = user_info->sex;
	rtnValue["icon"] = user_info->icon;

	//从数据库获取申请列表
	std::vector<std::shared_ptr<ApplyInfo>> apply_list;
	bool b_apply = GetFriendApplyInfo(uid, apply_list);
	if (b_apply) {
		for (auto& item : apply_list) {
			Json::Value obj;
			obj["name"] = item->_name;
			obj["uid"] = item->_uid;
			obj["icon"] = item->_icon;
			obj["nick"] = item->_nick;
			obj["sex"] = item->_sex;
			obj["desc"] = item->_desc;
			obj["status"] = item->_status;
			rtnValue["apply_list"].append(obj);
		}
	}

	//获取好友列表
	std::vector<std::shared_ptr<UserInfo>> friend_list;
	bool b_friend_list = GetFriendList(uid, friend_list);
	if (b_friend_list) {
		for (auto& item : friend_list) {
			Json::Value obj;
			obj["name"] = item->name;
			obj["uid"] = item->uid;
			obj["icon"] = item->icon;
			obj["nick"] = item->nick;
			obj["sex"] = item->sex;
			obj["desc"] = item->desc;
			obj["status"] = item->back;
			rtnValue["friend_list"].append(obj);
		}
	}

	//更新对应的连接数
	auto server_name = ConfigMgr::Inst().GetValue("SelfServer", "Name");

	//后续进行完善，一次登录请求可能人数增加也可能没有，考虑增加一个flag来进行标识？
	std::string conn_counts = "";
	auto rd_res = RedisMgr::GetInstance().HGet(LOGIN_COUNT, server_name, conn_counts);
	int count = 0;
	if (!conn_counts.empty()) {
		count = std::stoi(conn_counts);
	}
	count++;
	auto count_str = std::to_string(count);
	RedisMgr::GetInstance().HSet(LOGIN_COUNT, server_name, count_str);

	//对应的session绑定用户的uid
	session->setUserId(uid);

	//为用户设置登录ip server的名字
	std::string ipKey = USERIPPREFIX + uid_str;
	RedisMgr::GetInstance().Set(ipKey, server_name);

	//将对应的连接注册到对应的服务器管理用户连接类中，方便以后的踢人操作
	UserMgr::GetInstance().SetUserSession(uid, session);
	std::string uid_session_key = USER_SESSION_PREFIX + uid_str;
	RedisMgr::GetInstance().Set(uid_session_key, session->getSessionId());
		
	return;
}

void LogicSystem::SearchInfoHandler(std::shared_ptr<CSession> session, const short& msg_id, const std::string& msg_data)
{
	Json::Reader reader;
	Json::Value root;
	reader.parse(msg_data, root);
	auto uid = root["uid"].asString();

	Json::Value rtnValue;
	Defer defer([this, &rtnValue, session]() {
		std::string return_str = rtnValue.toStyledString();
		session->send(return_str, ID_SEARCH_USER_RSP);
		});

	bool success = isPureDigit(uid);
	if (success) {	
		GetUserByUid(uid, rtnValue);
	}
	else {
		GetUserByName(uid, rtnValue);
	}

	return;
}

void LogicSystem::AddFriendApply(std::shared_ptr<CSession> session, const short& msg_id, const std::string& msg_data)
{
	Json::Reader reader;
	Json::Value root;
	reader.parse(msg_data, root);
	auto fromuid = root["fromuid"].asInt();
	LOG_INFO("The person who initiated the add request is " + fromuid);
	auto applyName = root["applyname"].asString();		//这是该次请求中请求发出方设置的申请信息（名称等文字）
	auto backName = root["backname"].asString();
	auto to_uid = root["touid"].asInt();				//这是本次请求中要被加好友的用户的uid信息

	Json::Value rtnValue;
	rtnValue["error"] = ErrorCodes::Success;
	Defer defer([this, &rtnValue, &session]() {
		//只需要通知发送过去就行了，不需要多做修改
		std::string rtn_str = rtnValue.toStyledString();
		session->send(rtn_str, ID_ADD_FRIEND_RSP);
		});
	MySQLMgr::GetInstance().addFriendApply(fromuid, to_uid);
	//俩种情况，判断当前的该用户在不在当前的服务器上

	std::string uid_str = USERIPPREFIX + std::to_string(to_uid);
	std::string uid_server;
	bool success = RedisMgr::GetInstance().Get(uid_str, uid_server);
	if (!success) {	
		return;
	}
	auto& cfg = ConfigMgr::Inst();
	std::string selfServer = cfg["SelfServer"]["Name"];

	std::string base_key = USER_BASE_INFO + fromuid;
	auto apply_info = std::make_shared<UserInfo>();		
	bool b_info = GetBaseInfo(base_key, fromuid, apply_info);

	if (selfServer == uid_server) {	
		auto to_session = UserMgr::GetInstance().GetSession(to_uid);
		if (to_session == nullptr) {
			return;
		}
		Json::Value notify;
		notify["error"] = ErrorCodes::Success;
		notify["applyuid"] = fromuid;		
		notify["name"] = applyName;
		notify["desc"] = "";
		notify["icon"] = apply_info->icon;
		notify["sex"] = apply_info->sex;
		notify["nick"] = apply_info->nick;
		std::string return_str = notify.toStyledString();
		to_session->send(return_str, ID_NOTIFY_ADD_FRIEND_REQ);
	}

	message::AddFriendReq apply_req;
	apply_req.set_applyuid(fromuid);
	apply_req.set_touid(to_uid);
	apply_req.set_name(applyName);
	apply_req.set_desc("");
	if (b_info) {	//成功获取对应的用户信息(redis或者数据库中)
		apply_req.set_icon(apply_info->icon);
		apply_req.set_sex(apply_info->sex);
		apply_req.set_nick(apply_info->nick);
	}

	//通过grpc模块通知对应的服务器
	ChatGrpcClient::GetInstance().NotifyAddFriend(uid_server, apply_req);
}

void LogicSystem::AuthFriendApply(std::shared_ptr<CSession> session, const short& msg_id, const std::string& msg_data)
{
	Json::Reader reader;
	Json::Value root;
	reader.parse(msg_data, root);
	auto uid = root["fromuid"].asInt();			
	auto touid = root["touid"].asInt();			
	auto back_name = root["back"].asString();
	std::cout << "from " << uid << " auth friend to " << touid << std::endl;
	Json::Value  rtvalue;
	rtvalue["error"] = ErrorCodes::Success;
	auto user_info = std::make_shared<UserInfo>();
	std::string base_key = USER_BASE_INFO + std::to_string(touid);
	bool b_info = GetBaseInfo(base_key, touid, user_info);
	if (b_info) {
		rtvalue["name"] = user_info->name;
		rtvalue["nick"] = user_info->nick;
		rtvalue["icon"] = user_info->icon;
		rtvalue["sex"] = user_info->sex;
		rtvalue["uid"] = touid;
	}
	else {
		rtvalue["error"] = ErrorCodes::UidInvalid;
	}
	//这里是通过好友的第一次分流，这里是给同意方传输过去的数据
	Defer defer([this, &rtvalue, session]() {
		std::string return_str = rtvalue.toStyledString();
		session->send(return_str, ID_AUTH_FRIEND_RSP);
		});
	int res = MySQLMgr::GetInstance().authFriendApply(touid, uid);
	LOG_DEBUG("UPFATE RESULT IS " , std::to_string(res));
	if (res != 0) {	//只有为0的时候才是正常的时候
		rtvalue["error"] = ErrorCodes::UidInvalid;
		return;
	}

	auto to_str = std::to_string(touid);
	auto to_ip_key = USERIPPREFIX + to_str;
	std::string to_ip_value = "";
	bool b_ip = RedisMgr::GetInstance().Get(to_ip_key, to_ip_value);
	if (!b_ip) {
		return;
	}
	auto& cfg = ConfigMgr::Inst();
	auto self_name = cfg["SelfServer"]["Name"];
	if (to_ip_value == self_name) {
		auto session = UserMgr::GetInstance().GetSession(touid);
		if (session) {
			Json::Value  notify;
			notify["error"] = ErrorCodes::Success;
			notify["fromuid"] = uid;
			notify["touid"] = touid;
			std::string base_key = USER_BASE_INFO + std::to_string(uid);
			auto user_info = std::make_shared<UserInfo>();
			bool b_info = GetBaseInfo(base_key, uid, user_info);
			if (b_info) {
				notify["name"] = user_info->name;
				notify["nick"] = user_info->nick;
				notify["icon"] = user_info->icon;
				notify["sex"] = user_info->sex;
			}
			else {
				notify["error"] = ErrorCodes::UidInvalid;
			}
			std::string return_str = notify.toStyledString();
			session->send(return_str, ID_NOTIFY_AUTH_FRIEND_REQ);
		}
		return;
	}
	AuthFriendReq auth_req;
	auth_req.set_fromuid(uid);
	auth_req.set_touid(touid);
	ChatGrpcClient::GetInstance().NotifyAuthFriend(to_ip_value, auth_req);
}

void LogicSystem::DealChatTextMsg(std::shared_ptr<CSession> session, const short& msg_id, const std::string& msg_data)
{
	Json::Reader reader;
	Json::Value root;
	reader.parse(msg_data, root);

	auto uid = root["fromuid"].asInt();
	auto touid = root["touid"].asInt();

	const Json::Value  arrays = root["text_array"];

	Json::Value  rtvalue;
	rtvalue["error"] = ErrorCodes::Success;
	rtvalue["text_array"] = arrays;
	rtvalue["fromuid"] = uid;
	rtvalue["touid"] = touid;

	Defer defer([this, &rtvalue, session]() {
		std::string return_str = rtvalue.toStyledString();
		session->send(return_str, ID_TEXT_CHAT_MSG_RSP);
		});


	//查询redis 查找touid对应的server ip
	auto to_str = std::to_string(touid);
	auto to_ip_key = USERIPPREFIX + to_str;
	std::string to_ip_value = "";
	bool b_ip = RedisMgr::GetInstance().Get(to_ip_key, to_ip_value);
	if (!b_ip) {
		return;
	}

	auto& cfg = ConfigMgr::Inst();
	auto self_name = cfg["SelfServer"]["Name"];
	//是否在同一个服务器上
	if (to_ip_value == self_name) {
		auto session = UserMgr::GetInstance().GetSession(touid);
		if (session) {
			//内存中直接通知
			std::string return_str = rtvalue.toStyledString();
			session->send(return_str, ID_NOTIFY_TEXT_CHAT_MSG_REQ);
		}

		return;
	}


	TextChatMsgReq text_msg_req;
	text_msg_req.set_fromuid(uid);
	text_msg_req.set_touid(touid);
	for (const auto& txt_obj : arrays) {
		auto content = txt_obj["content"].asString();
		auto msgid = txt_obj["msgid"].asString();
		std::cout << "content is " << content << std::endl;
		std::cout << "msgid is " << msgid << std::endl;
		auto* text_msg = text_msg_req.add_textmsgs();
		text_msg->set_msgid(msgid);
		text_msg->set_msgcontent(content);
	}

	//?????? todo...
	ChatGrpcClient::GetInstance().NotifyTextChatMsg(to_ip_value, text_msg_req, rtvalue);
}

bool LogicSystem::GetBaseInfo(std::string base_key, int uid, std::shared_ptr<UserInfo>& userInfo)
{
	//优先查redis中查询用户信息
	std::string info_str = "";
	bool b_base = RedisMgr::GetInstance().Get(base_key, info_str);
	if (b_base) {
		Json::Reader reader;
		Json::Value root;
		reader.parse(info_str, root);
		userInfo->uid = root["uid"].asInt();
		userInfo->name = root["name"].asString();
		userInfo->pwd = root["pwd"].asString();
		userInfo->email = root["email"].asString();
		userInfo->nick = root["nick"].asString();
		userInfo->desc = root["desc"].asString();
		userInfo->sex = root["sex"].asInt();
		userInfo->icon = root["icon"].asString();
	}
	else
	{
		//redis中没有则查询mysql
		//查询数据库
		std::shared_ptr<UserInfo> user_info = nullptr;
		user_info = MySQLMgr::GetInstance().GetUserByUid(uid);
		if (user_info == nullptr) {
			return false;
		}

		userInfo = user_info;

		//将数据库内容写入redis缓存
		Json::Value redis_root;
		redis_root["uid"] = uid;
		redis_root["pwd"] = userInfo->pwd;
		redis_root["name"] = userInfo->name;
		redis_root["email"] = userInfo->email;
		redis_root["nick"] = userInfo->nick;
		redis_root["desc"] = userInfo->desc;
		redis_root["sex"] = userInfo->sex;
		redis_root["icon"] = userInfo->icon;
		//这里会将对应的用户信息写入到redis中
		RedisMgr::GetInstance().Set(base_key, redis_root.toStyledString());
	}
	return true;
}

bool LogicSystem::GetFriendList(int to_uid, std::vector<std::shared_ptr<UserInfo>>& list)
{
	return MySQLMgr::GetInstance().getFriendList(to_uid, list);
}

bool LogicSystem::GetFriendApplyInfo(int to_uid, std::vector<std::shared_ptr<ApplyInfo>>& list)
{
	return MySQLMgr::GetInstance().getApplyList(to_uid, list, 0, 10);
}

bool LogicSystem::isPureDigit(const std::string& str)
{
	for (char c : str) {
		if (!std::isdigit(c)) {
			return false;
		}
	}
	return true;
}

void LogicSystem::GetUserByUid(const std::string& uid_str, Json::Value& rtnValue)
{
	rtnValue["error"] = ErrorCodes::Success;

	std::string base_key = USER_BASE_INFO + uid_str;
	std::string info_str;
	Json::Value redis_root;
	Json::Reader reader;
	bool success = RedisMgr::GetInstance().Get(base_key, info_str);
	if (success) {	//成功在redis中找到对应的数据
		reader.parse(info_str, redis_root);
		rtnValue["uid"] = redis_root["uid"].asInt();
		rtnValue["pwd"] = redis_root["pwd"].asString();
		rtnValue["name"] = redis_root["name"].asString();
		rtnValue["email"] = redis_root["email"].asString();
		rtnValue["nick"] = redis_root["nick"].asString();
		rtnValue["desc"] = redis_root["desc"].asString();
		rtnValue["sex"] = redis_root["sex"].asInt();
		rtnValue["icon"] = redis_root["icon"].asString();
	}
	else {	
		auto userInfo = MySQLMgr::GetInstance().GetUserByUid(stoi(uid_str));
		if (userInfo == nullptr) {
			rtnValue["error"] = ErrorCodes::UidInvalid;
			return;
		}
		redis_root["uid"] = userInfo->uid;
		redis_root["pwd"] = userInfo->pwd;
		redis_root["name"] = userInfo->name;
		redis_root["email"] = userInfo->email;
		redis_root["nick"] = userInfo->nick;
		redis_root["desc"] = userInfo->desc;
		redis_root["sex"] = userInfo->sex;
		redis_root["icon"] = userInfo->icon;

		RedisMgr::GetInstance().Set(base_key, redis_root.toStyledString());

		rtnValue["uid"] = userInfo->uid;
		rtnValue["pwd"] = userInfo->pwd;
		rtnValue["name"] = userInfo->name;
		rtnValue["email"] = userInfo->email;
		rtnValue["nick"] = userInfo->nick;
		rtnValue["desc"] = userInfo->desc;
		rtnValue["sex"] = userInfo->sex;
		rtnValue["icon"] = userInfo->icon;
	}
}

void LogicSystem::GetUserByName(const std::string& name_str, Json::Value& rtnValue)
{
	rtnValue["error"] = ErrorCodes::Success;

	std::string base_key = NAME_INFO + name_str;
	std::string info_str;
	Json::Value redis_root;
	Json::Reader reader;
	bool success = RedisMgr::GetInstance().Get(base_key, info_str);
	if (success) {	
		reader.parse(info_str, redis_root);
		rtnValue["uid"] = redis_root["uid"].asInt();
		rtnValue["pwd"] = redis_root["pwd"].asString();
		rtnValue["name"] = redis_root["name"].asString();
		rtnValue["email"] = redis_root["email"].asString();
		rtnValue["nick"] = redis_root["nick"].asString();
		rtnValue["desc"] = redis_root["desc"].asString();
		rtnValue["sex"] = redis_root["sex"].asInt();
		rtnValue["icon"] = redis_root["icon"].asString();
	}
	else {	//此时就需要从数据库中去找了,
		auto userInfo = MySQLMgr::GetInstance().GetUserByName(name_str);
		if (userInfo == nullptr) {
			rtnValue["error"] = ErrorCodes::UidInvalid;
			return;
		}
		redis_root["uid"] = userInfo->uid;
		redis_root["pwd"] = userInfo->pwd;
		redis_root["name"] = userInfo->name;
		redis_root["email"] = userInfo->email;
		redis_root["nick"] = userInfo->nick;
		redis_root["desc"] = userInfo->desc;
		redis_root["sex"] = userInfo->sex;
		redis_root["icon"] = userInfo->icon;

		RedisMgr::GetInstance().Set(base_key, redis_root.toStyledString());

		rtnValue["uid"] = userInfo->uid;
		rtnValue["pwd"] = userInfo->pwd;
		rtnValue["name"] = userInfo->name;
		rtnValue["email"] = userInfo->email;
		rtnValue["nick"] = userInfo->nick;
		rtnValue["desc"] = userInfo->desc;
		rtnValue["sex"] = userInfo->sex;
		rtnValue["icon"] = userInfo->icon;
	}
}

void LogicSystem::DealMsg() {
	for (;;) {
		std::vector<std::shared_ptr<LogicNode>> nodes; // 本次要处理的任务列表
		{
			std::unique_lock<std::mutex> unique_lk(mutex_);
			while (consume_queue_.empty() && !b_stop_) {
				consume_cond_.wait(unique_lk);
			}

			if (b_stop_ && consume_queue_.empty()) {
				break; // 安全退出
			}

			// 一次性拷贝队列内容到本地容器
			while (!consume_queue_.empty()) {
				nodes.push_back(std::move(consume_queue_.front()));
				consume_queue_.pop();
			}
		} // <-- 在这里释放 mutex_，后续处理 nodes 时不会持锁

		// 执行回调
		for (auto& msg_node : nodes) {
			if (!msg_node) continue;

			auto call_back_iter = fun_callbacks_.find(msg_node->recv_node_->_msg_id);
			if (call_back_iter == fun_callbacks_.end()) {
				std::cout << "msg id [" << msg_node->recv_node_->_msg_id
					<< "] handler not found" << std::endl;
				continue;
			}

			try {
				call_back_iter->second(
					msg_node->session_,
					msg_node->recv_node_->_msg_id,
					std::string(msg_node->recv_node_->_data, msg_node->recv_node_->_cur_len)
				);
			}
			catch (const std::exception& e) {
				LOG_ERROR("handler exception: %s", e.what());
			}
		}
	}
}

