#pragma once
#include <memory>

class MsgNode {
public:
    MsgNode( short max_len)
        :  _total_len(max_len), _cur_len(0) {
        _data = new char[max_len + 1];
        _data[_total_len] = '\0';
    }

    void Clear() {
        std::memset(_data, 0, _total_len);
        _cur_len = 0;
    }

    short _cur_len;
    short _total_len;
    char* _data;

};

class RecvNode :public MsgNode {
    friend class LogicSystem;
public:
    RecvNode(short max_len, short msg_id);
    ~RecvNode() {}
private:
    short _msg_id;
};

class SendNode :public MsgNode {
    friend class LogicSystem;
public:
    SendNode() = delete;
    ~SendNode() {}
    SendNode(const char* send_data, short msg_len, short msg_id);
private:
    short _msg_id;
};