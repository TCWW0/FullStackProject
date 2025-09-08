#include <sstream>
#include <vector>
#include <string>

#include "StatusGrpcImpl.h"

#include "RedisMgr.h"
#include "ConfigMgr.h"
#include "Logger.h"
#include "const.h"
#include "ServerMgr.h"

//之后再逐步的消除这些信息
StatusGrpcImpl::StatusGrpcImpl()
{
    auto& cfgMgr = ConfigMgr::Inst();
    auto servers = cfgMgr["ChatServers"]["Servers"];
    std::stringstream ss(servers);
    std::string server_name;
    while (std::getline(ss, server_name,',')) {
        ChatServer server;
        server.name = cfgMgr[server_name]["Name"];
        server.host = cfgMgr[server_name]["Host"];
        server.port = cfgMgr[server_name]["Port"];
        servers_.insert(std::make_pair(server_name, server));
    }
    if (servers_.empty()) {
        LOG_ERROR("empty peer server,check the config");
    }
}

Status StatusGrpcImpl::GetChatServer(ServerContext* context, const GetChatServerReq* request, GetChatServerRsp* response)
{
    //auto server = getChatServer();
    auto server = ServerMgr::GetInstance().GetBestServer();
    std::cout << "the server info is " << server.host << ":" << server.port << std::endl;
    std::string token = generateUuid();

    response->set_error(ErrorCodes::Success);
    response->set_host(server.host);
    response->set_port(std::to_string(server.port));
    response->set_token(token);

    insertToken(request->uid(), token);
    return Status::OK;
}

Status StatusGrpcImpl::Login(ServerContext* context, const LoginReq* request, LoginRsp* reply)
{
    auto uid = request->uid();
    auto token = request->token();
    std::string token_key = USERTOKENPREFIX + uid;
    std::string token_value;
    bool success = RedisMgr::GetInstance().Get(token_key, token_value);
    if (!success) {
        reply->set_error(ErrorCodes::UidInvalid);
        return Status::OK;
    }
    if (token_value != token) {
        reply->set_error(ErrorCodes::TokenInvalid);
        return Status::OK;
    }
    reply->set_error(ErrorCodes::Success);
    reply->set_uid(uid);
    reply->set_token(token);
    return Status::OK;
}

void StatusGrpcImpl::insertToken(int uid, std::string token)
{
    std::string user_token = USERTOKENPREFIX + std::to_string(uid);
    RedisMgr::GetInstance().Set(user_token, token);
}

ChatServer StatusGrpcImpl::getChatServer()
{
    if (servers_.empty()) {
        LOG_ERROR("empty peer server,check the config");
        throw std::runtime_error("No available chat servers in _servers map.");
    }

    int less_con = INT_MAX;
    std::string min_server_name = "";

    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& server : servers_) {
        int conns ;
        std::string name = server.second.name;
        std::string conns_str = "";
        min_server_name = server.second.name;
        bool success = RedisMgr::GetInstance().HGet(LOGIN_COUNT, name, conns_str);
        if (!success || conns_str.empty()) {  //当对应的服务器无法在本次无法提供服务时，对应的设置为最大
            server.second.con_count = INT_MAX;
            conns = INT_MAX;
        }
        else {
            conns = std::stoi(conns_str);
        }
        if (conns < less_con) {
            min_server_name = name;
            less_con = conns;
        }
    }
    return servers_[min_server_name];
}
