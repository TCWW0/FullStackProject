#pragma once

#include "ChatGrpcClient.h"
#include "UserMgr.h"
#include "MysqlMgr.h"
#include "RedisMgr.h"

using grpc::ServerContext;
using message::AddFriendReq;
using message::RplyFriendRsp;
using message::RplyFriendReq;
using message::SendChatMsgReq;
using message::SendChatMsgRsp;

/* 该类是我们一个服务器中配套的GRPC连接中的服务端
* 该类负责接收来自别的服务器的GRPC请求并且进行一次分发
* 考虑这个服务器启动的时机(入口函数中)
* 这个的存在其实就是一个GRPC服务器中实际服务提供的层次
* 使用原生的service你想实现什么功能呢，就比如只使用对应的JAVA中的接口是没有意义的
*/

class ChatServiceImpl final :public ChatService::Service
{
public:
    ChatServiceImpl();
    ~ChatServiceImpl();
    Status NotifyAddFriend(ServerContext* context, const AddFriendReq* request, AddFriendRsp* response)override;
    Status RplyAddFriend(ServerContext* context, const RplyFriendReq* request, RplyFriendRsp* response)override;
    Status SendChatMsg(ServerContext* context, const SendChatMsgReq* request, SendChatMsgRsp* response)override;
    Status NotifyAuthFriend(ServerContext* context, const AuthFriendReq* request, AuthFriendRsp* response)override;
    Status NotifyTextChatMsg(ServerContext* context, const TextChatMsgReq* request, TextChatMsgRsp* response)override;
    bool GetBaseInfo(std::string base_key, int uid, std::shared_ptr<UserInfo>& userInfo);
private:

};