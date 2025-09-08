#pragma once

#include <sw/redis++/redis++.h>
#include <memory>
#include "Singleton.h"

class RedisMgr: public Singleton<RedisMgr>
{
	friend class Singleton<RedisMgr>;
public:
    // Key-Value ²Ù×÷
    bool Set(const std::string& key, const std::string& value, int ttl_sec = -1);
    bool Get(const std::string& key, std::string& value);
    bool Del(const std::string& key);
    bool Exists(const std::string& key);

    // Hash ²Ù×÷
    bool HSet(const std::string& key, const std::string& field, const std::string& value);
    bool HGet(const std::string& key, const std::string& field, std::string& value);
    bool HGetAll(const std::string& key, std::unordered_map<std::string, std::string>& out);
    bool HDel(const std::string& key, const std::string& field);

    // List ²Ù×÷
    bool LPush(const std::string& key, const std::string& value);
    bool RPush(const std::string& key, const std::string& value);
    bool LPop(const std::string& key, std::string& value);
    bool RPop(const std::string& key, std::string& value);

    sw::redis::Redis& GetClient() { return *pool_; }

//Config
private:
    RedisMgr();
    std::string host_;
    int port_;
    std::string passwd_;
    int pool_size_;
    int timeout_ms_;
    int connect_timeout_ms_;
    int keep_alive_sec_;
    std::unique_ptr<sw::redis::Redis> pool_;
};