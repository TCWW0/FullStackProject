#pragma once
#include "ILock.h"
#include "RedisMgr.h"
#include "Singleton.h"

class RedisLock : public ILock ,public Singleton<RedisLock>{
	friend class Singleton<RedisLock>;
public:
	bool TryLock(const std::string& key, const std::string& owner, int ttl_sec) override;
	bool Unlock(const std::string& key, const std::string& owner) override;
private:
	RedisLock() = default;
};