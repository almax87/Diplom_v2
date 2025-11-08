#pragma once
#include <string>
#include <boost/beast.hpp>
#include <boost/asio.hpp>
#include "Database.h"
#include "Config.h"

namespace beast = boost::beast;
namespace http = beast::http;
namespace net = boost::asio;
using tcp = net::ip::tcp;

class Searcher {
private:
    Database& db;
    Config& config;
    net::io_context& ioc;

    std::string load_html_template(const std::string& filename);
    void handle_request(http::request<http::string_body>&& req,
        http::response<http::string_body>& res);
    void handle_search(const std::string& query, http::response<http::string_body>& res);
    void handle_form(http::response<http::string_body>& res);

public:
    Searcher(Database& database, Config& cfg, net::io_context& context);
    void run();
};