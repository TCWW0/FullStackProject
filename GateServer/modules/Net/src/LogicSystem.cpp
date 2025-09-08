#include "LogicSystem.h"
#include "HttpConnection.h"
#include "Logger.h"
#include "MySQLMgr.h"
#include "RedisMgr.h"
#include "VerifyGrpcClient.h"
#include "StatusGrpcClient.h"

//handleJsonRequest该函数本身只提供最基础的解析，对应的内部是否有成员需要自己判断

LogicSystem::LogicSystem()
{
	LOG_INFO("LogicSystem start successfully");
	regGet("/get_test", [](std::shared_ptr<HttpConnection> conn) {
		return handleJsonRequest(conn, [](const Json::Value& req, Json::Value& rsp) -> bool {
			rsp["text"] = "Hello World";
			return true;
			});
		});

	//对于这个服务，其的时间的消耗相当的大，一个完整的调用链之后对应的客户端的延迟为751ms
	//这是由于状态一致性的保证导致的
	regPost("/get_varifycode", [](std::shared_ptr<HttpConnection> conn) {
		//对于本服务，其内部只存在一个邮箱的信息，不必要分出一个DTO处理
		return handleJsonRequest(conn, [](const Json::Value& req, Json::Value& rsp) -> bool {
			if (!req.isMember("email")) {
				rsp["error"] = ErrorCodes::Error_Json;
				return true;
			}
			auto email = req["email"].asString();
			GetVarifyRsp verifyRsp = VerifyGrpcClient::GetInstance().getVerifyCode(email);

			rsp["error"] = verifyRsp.error();	//对应的错误码同步即可
			rsp["email"] = email;
			return true;
			});
		});

	/* 对于这个服务，压测后的数据其对应的处理响应时间在15ms左右
	* 注意，15ms是只涉及到对应的数据库的查询的，没有涉及实际的数据库写入
	* 之后可以去进行对应的数据库写入的测试
	*/
	regPost("/user_register", [](std::shared_ptr<HttpConnection> conn) {
		return handleJsonRequest(conn, [](const Json::Value& req, Json::Value& rsp) -> bool {
			// 从 req 中解析注册信息
			auto regInfo = UserRegistrationDTO::from_json(req);

			// 业务校验：确认密码是否匹配
			if (!regInfo.confirmPwd()) {
				rsp["error"] = ErrorCodes::PasswdErr;
				return false;
			}

			// TODO: 验证码逻辑
			std::string global_verify_code;
			bool exist_code = RedisMgr::GetInstance().Get(CODEPREFIX + regInfo.email, global_verify_code);
			if (!exist_code) {	//对于本身服务失败的情况，可以考虑拓展？
				rsp["error"] = ErrorCodes::VarifyExpired;	//验证码超时
				return true;
			}
			if (global_verify_code != regInfo.verify_code) {
				rsp["error"] = ErrorCodes::VarifyCodeErr;
				return true;
			}

			// 执行注册逻辑，返回用户ID或错误码
			int code = MySQLMgr::GetInstance().regUser(regInfo);
			if (code <= 0) {
				rsp["error"] = ErrorCodes::UserExist;
				return false;
			}

			// 成功时设置响应数据
			rsp["error"] = 0;
			rsp["email"] = regInfo.email;
			rsp["uid"] = code;
			rsp["user"] = regInfo.username;
			rsp["passwd"] = regInfo.password;
			rsp["confirm"] = regInfo.confirm_password;
			rsp["varifycode"] = req["varifycode"].asString();

			return true;
			});
		}
	);

	regPost("/reset_pwd", [](std::shared_ptr<HttpConnection> conn) {
		return handleJsonRequest(conn, [](const Json::Value& req, Json::Value& rsp) -> bool {
			auto resetInfo = UserResetPwdDTO::from_json(req);
			if (!resetInfo.isValid()) {
				rsp["error"] = ErrorCodes::Error_Json;
				return true;
			}
			//判断验证码
			std::string confirmVerifyCode;
			bool success = RedisMgr::GetInstance().Get(CODEPREFIX + resetInfo.email, confirmVerifyCode);
			if (!success) {
				rsp["error"] = ErrorCodes::VarifyExpired;
				return true;
			}
			if (confirmVerifyCode != resetInfo.verify_code) {
				rsp["error"] = ErrorCodes::VarifyCodeErr;
				return true;
			}
			//查询并更新数据库
			auto code = MySQLMgr::GetInstance().resetPwd(resetInfo);
			rsp["error"] = code;
			rsp["email"] = resetInfo.email;
			rsp["user"] = resetInfo.name;
			rsp["passwd"] = resetInfo.password;
			rsp["varifycode"] = resetInfo.verify_code;
			return true;
			});
		});

	regPost("/user_login", [](std::shared_ptr<HttpConnection> conn) {
		return handleJsonRequest(conn, [](const Json::Value& req, Json::Value& rsp)->bool {
			auto loginInfo = UserLoginReqDTO::from_json(req);
			auto loginRsp = UserLoginRspDTO();

			bool pwd_valid = MySQLMgr::GetInstance().checkLogin(loginInfo, loginRsp);
			if (!pwd_valid) {
				rsp["error"] = ErrorCodes::PasswdInvalid;
				return true;
			}
			auto reply = StatusGrpcClient::GetInstance().GetChatServer(loginRsp.uid);
			if (reply.error()) {
				rsp["error"] = ErrorCodes::RPCFailed;
				return true;
			}
			rsp["error"] = ErrorCodes::Success;
			rsp["email"] = loginRsp.email;
			rsp["uid"] = loginRsp.uid;
			rsp["token"] = reply.token();
			rsp["host"] = reply.host();
			rsp["port"] = reply.port();
			std::cout << "the server info is " << reply.host() << ":" << reply.port() << std::endl;
			return true;
			}
		);
	});
}

LogicSystem::~LogicSystem()
{
}

bool LogicSystem::handleGet(std::string url, std::shared_ptr<HttpConnection> conn)
{
	auto iter = get_handlers_.find(url);
	if (iter == get_handlers_.end()) {
		LOG_DEBUG("UnValid URL,Check the client");
		return false;
	}
	get_handlers_[url](conn);
	return true;
}

bool LogicSystem::handlePost(std::string url, std::shared_ptr<HttpConnection> conn)
{
	auto iter = post_handlers_.find(url);
	if (iter == post_handlers_.end()) {
		LOG_DEBUG("UnValid URL,Check the client");
		return false;
	}
	post_handlers_[url](conn);
	return true;
}



void LogicSystem::regGet(std::string url, HttpHandler handler)
{
	get_handlers_.insert(std::make_pair(url, handler));
}

void LogicSystem::regPost(std::string url, HttpHandler handler)
{
	post_handlers_.insert(std::make_pair(url, handler));
}
