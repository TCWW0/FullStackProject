
#pragma once
#include "Singleton.h"
#include "Logger.h"
#include <unordered_map>
#include <memory>
#include <mutex>

/*该类的存在动机很简单
* 就是我们需要为当前所有连接到该服务器上的客户端进行一次管理
* 通信的基础是一个无状态的，但是我们需要一个有状态的服务
* 我们在这里会进行一次客户端的会话储存来标识对应的状态
* 实现也很简单，就是通过一个map来进行对应的uid与对应的会话Session的标识
* 该uid实际上是客户端登录时由状态服务器产生的token
* 通过这个token来标识状态来提供服务
*/
class CSession;		//该类是我们tcp长连接的一个聊天会话类，非单例，持久存在知道双端一端链接关闭

//需要且只需要几个简单的功能，能够插入对应的uid和会话标识
//能够通过对应的uid查找对应的会话类
//能够通过uid来删除对应的会话类

/*
 * 该类是全局会话信息的管理中心。
 * 所有模块均可通过此类查找指定 token 对应的会话对象。
 *
 * 此类信任调用方对会话对象进行访问和一定程度的控制，
 * 但始终保留对会话生命周期的最终控制权
 * 只要管理类未主动释放该会话，其对象将保持有效。
 *
 * 换言之，外部模块只能共享会话，但无权销毁会话，
 * 保证了生命周期的集中式管理与使用过程的高安全性。
 */

class UserCenter :Singleton<UserCenter>
{
	friend class Singleton<UserCenter>;
public:
	~UserCenter();
	std::shared_ptr<CSession> getSessionByToken(const std::string& token);
	bool findSessionByToken(const std::string& token);
	bool deleteSessionByToken(const std::string& token);
private:
	UserCenter();
	std::mutex _mutex;
	std::unordered_map<std::string, std::shared_ptr<CSession> > _users;
};

//下面给出第二个版本，通过用户的数据库中的唯一标识uid进行用户的管理标识
//可以选择使用uid还是使用token进行状态的标识
//其实相对来说我们的token标识在CServer类中也存在，但是那个其实不是很好用，毕竟不是单例无法全局访问

class UserMgr : public Singleton<UserMgr>
{
	friend class Singleton<UserMgr>;
public:
	~UserMgr();
	std::shared_ptr<CSession> GetSession(int uid);
	void SetUserSession(int uid, std::shared_ptr<CSession> session);
	void RmvUserSession(int uid, std::string session_id);
private:
	UserMgr();
	std::mutex _session_mtx;
	std::unordered_map<int, std::shared_ptr<CSession>> _uid_to_session;
};