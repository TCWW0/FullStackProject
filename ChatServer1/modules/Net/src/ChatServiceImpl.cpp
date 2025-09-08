#include "ChatServiceImpl.h"
#include "CSession.h"

ChatServiceImpl::~ChatServiceImpl()
{
}

//发到这一端的业务场景是接受到来自客户端想要添加当前服务器上的用户的请求
//由于其使用的是redis上的服务器索引，所以该用户可能在我们当前的服务器上已经掉线
//所以我们还是得考虑用户是否存在的情况，由于我们肯定对应的申请数据是存在了对应的数据库中了
//所以在这里可以不用考虑一个数据持久性，至于之后的推送，可以在登录中直接拉取一次
Status ChatServiceImpl::NotifyAddFriend(ServerContext* context, const AddFriendReq* request,
	AddFriendRsp* response)
{
	//查找当前被申请的用户是否存在于内存中
	auto touid = request->touid();
	auto session = UserMgr::GetInstance().GetSession(touid);

	//无论是否需要发送，对于grpc的通信，需要构建一个回包过去，虽然好像在这里空包也可以接受
	Defer defer([request, response]() {
		response->set_error(ErrorCodes::Success);
		response->set_applyuid(request->applyuid());
		response->set_touid(request->touid());
		});

	if (session == nullptr) {
		return Status::OK;		//离线直接返回，之后由服务器在登录时拉取请求
	}
	Json::Value rtnValue;	//构造发生的内容，发送给对应的在线客户端,需要发送完整的数据捏
	rtnValue["error"] = ErrorCodes::Success;
	rtnValue["applyuid"] = request->applyuid();
	rtnValue["name"] = request->name();
	rtnValue["desc"] = request->desc();
	rtnValue["icon"] = request->icon();
	rtnValue["sex"] = request->sex();
	rtnValue["nick"] = request->nick();

	std::string rtn_str = rtnValue.toStyledString();
	session->send(rtn_str, ID_ADD_FRIEND_RSP);
	LOG_INFO("send msg to client :%s" , rtn_str);
	return Status::OK;
}

Status ChatServiceImpl::RplyAddFriend(ServerContext* context, const RplyFriendReq* request,
	RplyFriendRsp* response)
{
	return Status();
}

Status ChatServiceImpl::SendChatMsg(ServerContext* context, const SendChatMsgReq* request,
	SendChatMsgRsp* response)
{
	return Status();
}

Status ChatServiceImpl::NotifyAuthFriend(ServerContext* context, const AuthFriendReq* request,
	AuthFriendRsp* response)
{
	auto to_uid = request->touid();		//我们要通知的用户的uid
	auto from_uid = request->fromuid();	//同意方用户的uid
	auto session = UserMgr::GetInstance().GetSession(to_uid);
	Defer defer([request, response]() {
		//这里其实没什么意义，但为了安全，而且这个可以混乱一下破解的人
		response->set_error(ErrorCodes::Success);
		response->set_fromuid(request->fromuid());
		response->set_touid(request->touid());
		});
	if (!session) {	//离线的情况
		return Status::OK;
	}
	//在线则直接通知
	Json::Value rtnValue;
	rtnValue["error"] = ErrorCodes::Success;
	rtnValue["fromuid"] = request->fromuid();	//这里是通过方的uid
	rtnValue["touid"] = request->touid();		//这里是本方通知的uid

	//需要去获取对应的数据信息返回，我们的客户端在申请时没有写储存对应的逻辑（从redis中获取）
	std::string base_key = USER_BASE_INFO + std::to_string(from_uid);
	auto user_info = std::make_shared<UserInfo>();
	bool b_info = GetBaseInfo(base_key, from_uid, user_info);
	if (b_info) {
		rtnValue["name"] = user_info->name;
		rtnValue["nick"] = user_info->nick;
		rtnValue["icon"] = user_info->icon;
		rtnValue["sex"] = user_info->sex;
	}
	else {
		rtnValue["error"] = ErrorCodes::UidInvalid;
	}
	std::string return_str = rtnValue.toStyledString();
	session->send(return_str, ID_NOTIFY_AUTH_FRIEND_REQ);

	return Status::OK;
}

Status ChatServiceImpl::NotifyTextChatMsg(::grpc::ServerContext* context, const::message::TextChatMsgReq* request, ::message::TextChatMsgRsp* response)
{
	//查找用户是否在本服务器
	auto touid = request->touid();
	auto session = UserMgr::GetInstance().GetSession(touid);
	response->set_error(ErrorCodes::Success);

	//用户不在内存中则直接返回
	if (session == nullptr) {
		return Status::OK;
	}

	//在内存中则直接发送通知对方
	Json::Value  rtvalue;
	rtvalue["error"] = ErrorCodes::Success;
	rtvalue["fromuid"] = request->fromuid();
	rtvalue["touid"] = request->touid();

	//将聊天数据组织为数组
	Json::Value text_array;
	for (auto& msg : request->textmsgs()) {
		Json::Value element;
		element["content"] = msg.msgcontent();
		element["msgid"] = msg.msgid();
		text_array.append(element);
	}
	rtvalue["text_array"] = text_array;

	std::string return_str = rtvalue.toStyledString();

	session->send(return_str, ID_NOTIFY_TEXT_CHAT_MSG_REQ);
	return Status::OK;
}

bool ChatServiceImpl::GetBaseInfo(std::string base_key, int uid, std::shared_ptr<UserInfo>& userInfo)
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
	else {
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

ChatServiceImpl::ChatServiceImpl()
{

}
