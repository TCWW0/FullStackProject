#pragma once
#include <boost/filesystem.hpp>
#include <boost/property_tree/ptree.hpp>
#include <boost/property_tree/json_parser.hpp>
#include <map>

struct SectionInfo {
    SectionInfo() {}
    ~SectionInfo() {
        _section_datas.clear();
    }
    SectionInfo(const SectionInfo& src) {
        _section_datas = src._section_datas;
    }
    SectionInfo& operator = (const SectionInfo& src) {
        if (&src == this) {
            return *this;
        }
        this->_section_datas = src._section_datas;
        return *this;
    }
    std::map<std::string, std::string> _section_datas;
    std::string  operator[](const std::string& key) {
        if (_section_datas.find(key) == _section_datas.end()) {
            return "";
        }
        // 这里可以添加一些边界检查  
        return _section_datas[key];
    }
};

class ConfigMgr
{
private:
    // 存储section和key-value对的map  
    std::map<std::string, SectionInfo> _config_map;
    ConfigMgr();
public:
    ~ConfigMgr() {
        _config_map.clear();;
    }
     
    SectionInfo& operator[](const std::string & section)
    {
        auto it = _config_map.find(section);
        if (it == _config_map.end()) {
            throw std::out_of_range("Section not found: " + section);
        }
        return it->second;
    } 
    ConfigMgr& operator=(const ConfigMgr& src) {
        if (&src == this) {
            return *this;
        }
        this->_config_map = src._config_map;
        return *this;
    };
    ConfigMgr(const ConfigMgr& src) {
        this->_config_map = src._config_map;
    }
    static ConfigMgr& Inst() {
        static ConfigMgr cfg_mgr;
        return cfg_mgr; 
    }
};