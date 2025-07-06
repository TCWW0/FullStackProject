// Services/DTOs/UserDTOs.h
#pragma once

#include <string>
#include <json/json.h>

//相对而言抽离出这一层其实也是考虑到后面的安全性
//目前我们还完全没有对其进行一次后端的格式检验，这其实是非常危险的
//我们需要对于对应的格式进行对应的检验然后再回到对应的逻辑处理层次中
//否则现在就是信任前端的操作，这是非常不推荐的

struct UserRegistrationDTO {
    std::string email;
    std::string username;
    std::string password;
    std::string confirm_password;
    std::string verify_code;
    
    static UserRegistrationDTO from_json(const Json::Value& json) {
        return {
            json["email"].asString(),
            json["user"].asString(),
            json["passwd"].asString(),
            json["confirm"].asString(),
            json["varifycode"].asString()
        };
    }
    bool confirmPwd() const {
        return password == confirm_password;
    }
    bool isValid() const {
        return !email.empty() && !username.empty() && !password.empty() &&
            !confirm_password.empty() && !verify_code.empty();
    }
};

struct UserResetPwdDTO {
    std::string email;
    std::string name;
    std::string password;
    std::string verify_code;

    static UserResetPwdDTO from_json(const Json::Value& json) {
        return {
            json["email"].asString(),
            json["user"].asString(),
            json["passwd"].asString(),
            json["varifycode"].asString()
        };
    }
    bool isValid()const {
        return !email.empty() && !name.empty() && !password.empty() &&
             !verify_code.empty();
    }
};

struct UserLoginReqDTO {
    std::string email;
    std::string password;

    UserLoginReqDTO(std::string email, std::string pwd)
    {
        this->email = email;
        this->password = pwd;
    }

    //从对应的用户回传的数据中解析出来的
    static UserLoginReqDTO from_json(const Json::Value& json)
    {
        return UserLoginReqDTO(json["email"].asString(), json["passwd"].asString());
    }
};

struct UserLoginRspDTO {
    std::string email;
    std::string name;
    std::string password;
    int uid;
};
