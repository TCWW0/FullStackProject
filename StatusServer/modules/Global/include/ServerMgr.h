#pragma once
#include "Singleton.h"
#include <string>
#include <map>
#include <vector>
#include <mutex>
#include <unordered_map>
#include <optional>
#include <chrono>

struct Server {
    std::string name;
    std::string host;
    int port; 
    std::string service_id;
    std::string token;
    std::map<std::string, std::string> metadata; // ¡û typo: meatdata -> metadata

    std::chrono::seconds ttl_seconds;
    std::chrono::steady_clock::time_point last_heartbeat;
    Server();
};


class ServerMgr : public Singleton<ServerMgr> {
    friend class Singleton<ServerMgr>;

public:
    void Register(const Server& server);

    void Unregister(const std::string& service_id);

    std::vector<Server> GetServersByName(const std::string& name);

    Server GetBestServer();

    bool GetServerById(const std::string& service_id, Server& out);

    void RefreshConns();

    bool UpdateHeartbeat(const std::string& service_id, std::chrono::seconds ttl);

private:
    ServerMgr() = default;

    std::mutex mutex_;
    std::unordered_map<std::string, Server> id_map_;                // key: service_id
    std::unordered_multimap<std::string, std::string> name_map_;    // key: name -> service_id
    std::unordered_map<std::string, int> conn_cache_;               // key: name -> conncount
};