#include <sstream>
#include <vector>
#include <string>

#include "StatusGrpcImpl.h"
#include "boost/uuid/uuid.hpp"
#include "boost/uuid/uuid_generators.hpp"
#include "boost/uuid/uuid_io.hpp"
#include "RedisMgr.h"
#include "ConfigMgr.h"
#include "Logger.h"
#include "const.h"

std::string generateUuid() {
    boost::uuids::uuid uuid_ = boost::uuids::random_generator()();
    std::string unique_string = boost::uuids::to_string(uuid_);
    return unique_string;
}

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
    auto server = getChatServer();
    std::string token = generateUuid();

    response->set_error(ErrorCodes::Success);
    response->set_host(server.host);
    response->set_port(server.port);
    response->set_token(token);

    insertToken(request->uid(), token);
    return Status::OK;
}

Status StatusGrpcImpl::Login(ServerContext* context, const LoginReq* request, LoginRsp* response)
{
    return Status();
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
