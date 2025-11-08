#pragma once
#include <string>
#include <unordered_map>

class Config {
private:
    std::unordered_map<std::string, std::string> config_map;

public:
    bool load(const std::string& filename);
    std::string get_string(const std::string& key, const std::string& default_value = "");
    int get_int(const std::string& key, int default_value = 0);
};