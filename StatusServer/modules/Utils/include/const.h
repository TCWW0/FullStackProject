#pragma once
#include <functional>
#include <memory>
#include <boost/asio/io_context.hpp>
#include "boost/uuid/uuid.hpp"
#include "boost/uuid/uuid_generators.hpp"
#include "boost/uuid/uuid_io.hpp"

enum ErrorCodes {
    Success = 0,
    Error_Json = 1001,  //Json解析错误
    RPCFailed = 1002,  //RPC请求错误
    VarifyExpired = 1003, //验证码过期
    VarifyCodeErr = 1004, //验证码错误
    UserExist = 1005,       //用户已经存在
    PasswdErr = 1006,    //密码错误
    EmailNotMatch = 1007,  //邮箱不匹配
    PasswdUpFailed = 1008,  //更新密码失败
    PasswdInvalid = 1009,   //密码更新失败
    TokenInvalid = 1010,   //Token失效
    UidInvalid = 1011,  //uid无效
    Unknown = 9999,
};

// 数据库操作状态码，专用于数据库模块相关操作的返回结果
enum class DBStatus {
    OK = 0,                      // 操作成功

    DBConnectionFail = 2001,    // 数据库连接失败
    DBQueryFail = 2002,         // 数据库查询失败（如语法错误或执行异常）
    DBInsertFail = 2003,        // 数据插入失败（如主键冲突等）
    DBUpdateFail = 2004,        // 数据更新失败（如数据未命中或逻辑错误）
    DBDeleteFail = 2005,        // 数据删除失败（如数据不存在）
    DBRecordNotFound = 2006,    // 数据库中未找到指定记录
};

/*
* 该类实现一种很有意思的功能，RAII的资源释放
* 以一个可调用对象为成员，在整个类对象死亡时调用对应的对象方法
* 使得被传入的方法会被延迟调用，但是同时能够保证在作用域死亡时一定能够执行
* 适合于在每个不同操作中需要相同结果的情况
* 就比如连接池取出连接后无论是否正确都需要返回连接的情况
* 但同时不适合那种需要立即执行的方法，毕竟这个类会导致一种延迟的执行
*/
class Defer {
public:
    //接受一个lambda表达式或者函数指针
    Defer(std::function<void()>func) :func_(func) {}
    //析构函数中执行传入的函数
    ~Defer() {
        func_();
    }
private:
    std::function<void()> func_;
};

static std::string generateUuid() {
    boost::uuids::uuid uuid_ = boost::uuids::random_generator()();
    std::string unique_string = boost::uuids::to_string(uuid_);
    return unique_string;
}

#define CODEPREFIX "code_"
#define USERIPPREFIX  "uip_"
#define USERTOKENPREFIX  "utoken_"
#define IPCOUNTPREFIX  "ipcount_"
#define USER_BASE_INFO "ubaseinfo_"
#define LOGIN_COUNT  "logincount"