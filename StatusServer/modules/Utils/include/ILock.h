#pragma once
#include <string>

class ILock {
public:
	virtual ~ILock() = default;
	virtual bool TryLock(const std::string& key, const std::string& owner, int ttl_sec) = 0;
	virtual bool Unlock(const std::string& key, const std::string& owner) = 0;
};