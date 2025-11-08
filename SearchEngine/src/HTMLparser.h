#pragma once
#include <string>
#include <vector>
#include <unordered_map>

class HTMLParser {
public:
    static std::string extract_text(const std::string& html);
    static std::vector<std::string> extract_links(const std::string& html, const std::string& base_url);
    static std::string extract_title(const std::string& html);
    static std::unordered_map<std::string, int> count_words(const std::string& text);
    static std::string to_lower_case(const std::string& str);
};