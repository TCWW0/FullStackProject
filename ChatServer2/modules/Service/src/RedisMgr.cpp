#include "RedisMgr.h"
#include "ConfigMgr.h"
#include "Logger.h"
#include "const.h"

//通过读取配置来初始化我们的池子
RedisMgr::RedisMgr() {
    auto& cfg = ConfigMgr::Inst();

    // 读取配置并赋值到成员变量
    host_ = cfg["Redis"]["Host"];
    port_ = std::stoi(cfg["Redis"]["Port"]);
    passwd_ = cfg["Redis"]["Passwd"];
    pool_size_ = std::stoi(cfg["Redis"]["PoolSize"]);
    timeout_ms_ = std::stoi(cfg["Redis"]["Timeout"]);
    connect_timeout_ms_ = std::stoi(cfg["Redis"]["ConnectTimeout"]);
    keep_alive_sec_ = std::stoi(cfg["Redis"]["KeepAlive"]);

    // 构建连接参数
    sw::redis::ConnectionOptions opts;
    opts.host = host_;
    opts.port = port_;
    opts.password = passwd_;
    opts.socket_timeout = std::chrono::milliseconds(timeout_ms_);
    opts.connect_timeout = std::chrono::milliseconds(connect_timeout_ms_);
    opts.keep_alive = true;

    // 构建连接池参数
    sw::redis::ConnectionPoolOptions pool_opts;
    pool_opts.size = pool_size_;
    pool_opts.wait_timeout = std::chrono::seconds(keep_alive_sec_);

    // 初始化 Redis 客户端池
    pool_ = std::make_unique<sw::redis::Redis>(opts, pool_opts);
    LOG_INFO("Redis Pool  initialization successful");
}


bool RedisMgr::Set(const std::string& key, const std::string& value, int ttl_sec) {
    try {
        if (ttl_sec > 0) {
            pool_->set(key, value, std::chrono::seconds(ttl_sec));
        }
        else {
            pool_->set(key, value);
        }
        return true;
    }
    catch (const sw::redis::Error& e) {
        LOG_ERROR("Redis Set Error: %s", e.what());
        return false;
    }
}

bool RedisMgr::Get(const std::string& key, std::string& value) {
    try {
        auto result = pool_->get(key);
        if (result) {
            value = *result;
            return true;
        }
        return false;
    }
    catch (const sw::redis::Error& e) {
        LOG_ERROR("Redis Get Error: %s", e.what());
        return false;
    }
}

bool RedisMgr::Del(const std::string& key) {
    try {
        return pool_->del(key) > 0;
    }
    catch (const sw::redis::Error& e) {
        LOG_ERROR("Redis Del Error: %s", e.what());
        return false;
    }
}

bool RedisMgr::Exists(const std::string& key) {
    try {
        return pool_->exists(key) > 0;
    }
    catch (const sw::redis::Error& e) {
        LOG_ERROR("Redis Exists Error: %s", e.what());
        return false;
    }
}

// -------------------- Hash 操作 --------------------

bool RedisMgr::HSet(const std::string& key, const std::string& field, const std::string& value) {
    try {
        pool_->hset(key, field, value);
        return true;
    }
    catch (const sw::redis::Error& e) {
        LOG_ERROR("Redis HSet Error: %s", e.what());
        return false;
    }
}

bool RedisMgr::HGet(const std::string& key, const std::string& field, std::string& value) {
    try {
        auto result = pool_->hget(key, field);
        if (result) {
            value = *result;
            return true;
        }
        return false;
    }
    catch (const sw::redis::Error& e) {
        LOG_ERROR("Redis HGet Error: %s", e.what());
        return false;
    }
}

bool RedisMgr::HDel(const std::string& key, const std::string& field) {
    try {
        return pool_->hdel(key, field) > 0;
    }
    catch (const sw::redis::Error& e) {
        LOG_ERROR("Redis HDel Error: %s", e.what());
        return false;
    }
}

// -------------------- List 操作 --------------------

bool RedisMgr::LPush(const std::string& key, const std::string& value) {
    try {
        pool_->lpush(key, value);
        return true;
    }
    catch (const sw::redis::Error& e) {
        LOG_ERROR("Redis LPush Error: %s", e.what());
        return false;
    }
}

bool RedisMgr::RPush(const std::string& key, const std::string& value) {
    try {
        pool_->rpush(key, value);
        return true;
    }
    catch (const sw::redis::Error& e) {
        LOG_ERROR("Redis RPush Error: %s", e.what());
        return false;
    }
}

bool RedisMgr::LPop(const std::string& key, std::string& value) {
    try {
        auto result = pool_->lpop(key);
        if (result) {
            value = *result;
            return true;
        }
        return false;
    }
    catch (const sw::redis::Error& e) {
        LOG_ERROR("Redis LPop Error: %s", e.what());
        return false;
    }
}

bool RedisMgr::RPop(const std::string& key, std::string& value) {
    try {
        auto result = pool_->rpop(key);
        if (result) {
            value = *result;
            return true;
        }
        return false;
    }
    catch (const sw::redis::Error& e) {
        LOG_ERROR("Redis RPop Error: %s", e.what());
        return false;
    }
}

std::string RedisMgr::acquireLock(const std::string& lockName, int lockTimeout, int acquireTimeout)
{
    std::string identifier = generateUUID();

    auto& redis = *pool_;
    auto start = std::chrono::steady_clock::now();
    auto timeout = std::chrono::milliseconds(acquireTimeout * 1000);

    while (std::chrono::steady_clock::now() - start < timeout) {
        try {
            auto result = redis.set(lockName, identifier,
                std::chrono::seconds(lockTimeout),
                sw::redis::UpdateType::NOT_EXIST);
            if (result) {
                return identifier;
            }
        }
        catch (const std::exception& e) {
            //TODO: 记录日志
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    return "";//获取锁失败
}

bool RedisMgr::releaseLock(const std::string& lockName, const std::string& identifier)
{
    if (identifier.empty())return true;

    auto& redis = *pool_;
    static const std::string lua_script = R"(
        if redis.call("get", KEYS[1]) == ARGV[1] then
            return redis.call("del", KEYS[1])
        else
            return 0
        end
    )";

    try {
        auto removed = redis.eval<long long>(lua_script, { lockName }, { identifier });
        return removed == 1;
    }
    catch (const std::exception& e) {
        // TODO: 记录日志
        return false;
    }
}

