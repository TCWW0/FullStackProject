#include "MsgNode.h"
#include "boost/asio.hpp"
#include "const.h"

RecvNode::RecvNode(short max_len, short msg_id) :MsgNode(max_len), _msg_id(msg_id)
{
}

SendNode::SendNode(const char* send_data, short msg_len, short msg_id)
	:MsgNode(msg_len + HEAD_TOTAL_LEN)
{
	short msg_id_host = boost::asio::detail::socket_ops::host_to_network_short(msg_id);
	//将对应的头部数据拷贝到发送区域中
	memcpy(_data, &msg_id_host, HEAD_ID_LEN);
	short msg_len_host = boost::asio::detail::socket_ops::host_to_network_short(msg_len);
	memcpy(_data + HEAD_DATA_LEN, &msg_len_host, HEAD_DATA_LEN);
	memcpy(_data + HEAD_TOTAL_LEN, send_data, msg_len);
}