#include "ServerMgr.h"
#include "Logger.h"
#include "RedisMgr.h"
#include "const.h"
#include <iostream>

void ServerMgr::Register(const Server& server) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = id_map_.find(server.service_id);
    if (it != id_map_.end()) {
        it->second = server;
        it->second.last_heartbeat = std::chrono::steady_clock::now();
        return;
    }

    // 新增服务
    LOG_INFO("the new server info is %s:%d, name is %s",server.host.c_str(), server.port, server.name.c_str());
    Server new_server = server;
    new_server.last_heartbeat = std::chrono::steady_clock::now();
    id_map_[server.service_id] = new_server;
    name_map_.insert({ server.name, server.service_id });
}

void ServerMgr::Unregister(const std::string& service_id) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = id_map_.find(service_id);
    if (it == id_map_.end()) return;

    auto range = name_map_.equal_range(it->second.name);
    for (auto& iter = range.first; iter != range.second;) {
        if (iter->second == service_id) {
            iter = name_map_.erase(iter);
        }
        else {
            ++iter;
        }
    }

    id_map_.erase(it);
}

std::vector<Server> ServerMgr::GetServersByName(const std::string& name) {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<Server> result;
    auto range = name_map_.equal_range(name);
    for (auto& it = range.first; it != range.second; ++it) {
        const auto& sid = it->second;
        auto found = id_map_.find(sid);
        if (found != id_map_.end()) {
            result.push_back(found->second);
        }
    }
    return result;
}

//这里默认使用对应的缓存机制
Server ServerMgr::GetBestServer()
{
    std::unordered_map<std::string, std::string> conn_map;
    //之后再对这里做更加健壮的处理
    if (!RedisMgr::GetInstance().HGetAll(LOGIN_COUNT, conn_map)) {
        LOG_ERROR("Failed to get connect Redis");
        return Server();
    }

    std::cout << "the content of the map is\n";
    for (auto& conn : conn_map) {
        std::cout << conn.first << ":" << conn.second << std::endl;
    }

    int min_conn = INT_MAX;
    Server best_server;

    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& [service_id, server] : id_map_) {
        int conn = INT_MAX;
        auto it = conn_map.find(server.name);
        if (it != conn_map.end()) {
            conn = std::stoi(it->second);
        }

        if (conn < min_conn) {
            min_conn = conn;
            best_server = server;
        }
    }

    if (min_conn == INT_MAX) return Server();
    return best_server;
}

bool ServerMgr::GetServerById(const std::string& service_id, Server& out) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = id_map_.find(service_id);
    if (it != id_map_.end()) {
        out = it->second;
        return true;
    }
    return false;
}

void ServerMgr::RefreshConns()
{
    std::lock_guard<std::mutex> lock(mutex_);
    auto now = std::chrono::steady_clock::now();
    for (auto it = id_map_.begin(); it != id_map_.end();) {
        auto& server = it->second;
        auto ttl = server.ttl_seconds.count() > 0 ? server.ttl_seconds : std::chrono::seconds(60);
        if (now-server.last_heartbeat>ttl*3) {
            LOG_WARN("Server expired: %s", server.service_id.c_str());

            bool success = RedisMgr::GetInstance().HDel(LOGIN_COUNT, server.name);
            if (!success) {
                LOG_WARN("Fail to delete server[%s] from redis", server.name.c_str());
            }

            //删除name_map_ 索引
            auto range = name_map_.equal_range(server.name);
            for (auto iter = range.first; iter != range.second; ) {
                if (iter->second == server.service_id) {
                    iter = name_map_.erase(iter);
                }
                else {
                    ++iter;
                }
            }

            // 删除 id_map_ 中的服务
            LOG_INFO("Service %s had Unregister", server.name.c_str());
            it = id_map_.erase(it);
            
        }
        else {
            ++it;
        }
    }
}

bool ServerMgr::UpdateHeartbeat(const std::string& service_id, std::chrono::seconds ttl) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = id_map_.find(service_id);
    if (it == id_map_.end()) return false;

    it->second.last_heartbeat = std::chrono::steady_clock::now();
    if (ttl.count() > 0) {
        it->second.ttl_seconds = ttl;
    }
    return true;
}

Server::Server():
    name(""),host(""),port(8080),service_id(""),token(""),ttl_seconds(std::chrono::seconds(60))
{
}
