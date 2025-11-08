#include "HTMLParser.h"
#include <regex>
#include <algorithm>
#include <cctype>
#include <sstream>

std::string HTMLParser::extract_text(const std::string& html) {
    // Упрощенная очистка HTML тегов
    std::string text = html;

    // Удаляем script и style теги
    std::regex script_regex("<script[^>]*>[\\s\\S]*?</script>", std::regex::icase);
    text = std::regex_replace(text, script_regex, "");

    std::regex style_regex("<style[^>]*>[\\s\\S]*?</style>", std::regex::icase);
    text = std::regex_replace(text, style_regex, "");

    // Удаляем HTML теги
    std::regex tag_regex("<[^>]*>");
    text = std::regex_replace(text, tag_regex, " ");

    // Удаляем лишние пробелы
    std::regex space_regex("\\s+");
    text = std::regex_replace(text, space_regex, " ");

    return text;
}

std::vector<std::string> HTMLParser::extract_links(const std::string& html, const std::string& base_url) {
    std::vector<std::string> links;
    std::regex link_regex("<a\\s+[^>]*href\\s*=\\s*\"([^\"]*)\"[^>]*>", std::regex::icase);

    auto words_begin = std::sregex_iterator(html.begin(), html.end(), link_regex);
    auto words_end = std::sregex_iterator();

    for (std::sregex_iterator i = words_begin; i != words_end; ++i) {
        std::smatch match = *i;
        std::string link = match[1].str();

        // Преобразование относительных ссылок в абсолютные
        if (link.find("http") != 0) {
            if (link[0] == '/') {
                size_t protocol_end = base_url.find("://");
                size_t domain_end = base_url.find('/', protocol_end + 3);
                if (domain_end == std::string::npos) {
                    link = base_url + link;
                }
                else {
                    link = base_url.substr(0, domain_end) + link;
                }
            }
            else {
                link = base_url + (base_url.back() == '/' ? "" : "/") + link;
            }
        }

        links.push_back(link);
    }

    return links;
}

std::string HTMLParser::extract_title(const std::string& html) {
    std::regex title_regex("<title>([\\s\\S]*?)</title>", std::regex::icase);
    std::smatch match;

    if (std::regex_search(html, match, title_regex) && match.size() > 1) {
        return match[1].str();
    }
    return "No Title";
}

std::unordered_map<std::string, int> HTMLParser::count_words(const std::string& text) {
    std::unordered_map<std::string, int> word_count;
    std::string clean_text = text;

    // Удаляем знаки препинания
    std::regex punctuation_regex("[^\\w\\s]");
    clean_text = std::regex_replace(clean_text, punctuation_regex, " ");

    std::istringstream iss(clean_text);
    std::string word;

    while (iss >> word) {
        word = to_lower_case(word);

        // Фильтруем слова по длине
        if (word.length() >= 3 && word.length() <= 32) {
            word_count[word]++;
        }
    }

    return word_count;
}

std::string HTMLParser::to_lower_case(const std::string& str) {
    std::string result = str;
    std::transform(result.begin(), result.end(), result.begin(), ::tolower);
    return result;
}