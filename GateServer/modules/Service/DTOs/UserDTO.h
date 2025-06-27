// Services/DTOs/UserDTOs.h
#pragma once

#include <string>
#include <json/json.h>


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
};

struct UserProfile {
    int user_id;
    std::string display_name;
    std::string avatar_url;
    // ...
    
    Json::Value to_json() const {
        Json::Value root;
        root["user_id"] = user_id;
        root["display_name"] = display_name;
        root["avatar_url"] = avatar_url;
        return root;
    }
};
