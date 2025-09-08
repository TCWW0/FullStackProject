#include "RedisLock.h"
#include <sw/redis++/redis++.h>
#include <chrono>

bool RedisLock::TryLock(const std::string& key, const std::string& owner, int ttl_sec)
{
	try {
		auto& redis = RedisMgr::GetInstance().GetClient();

		auto result = redis.set(key, owner, std::chrono::seconds(ttl_sec), sw::redis::UpdateType::NOT_EXIST);
		return result;
	}
	catch (const std::exception& e) {
		//TODO£¬Ìí¼ÓÈÕÖ¾×·×Ù
		return false;
	}
}

bool RedisLock::Unlock(const std::string& key, const std::string& owner)
{
	try {
		auto& redis = RedisMgr::GetInstance().GetClient();

		static const std::string lua_script = R"(
            if redis.call("get", KEYS[1]) == ARGV[1] then
                return redis.call("del", KEYS[1])
            else
                return 0
            end
        )";
		auto removed = redis.eval<long long>(lua_script, { key }, { owner });
		return removed == 1;
	}
	catch (const std::exception& e) {
		return false;
	}
}
