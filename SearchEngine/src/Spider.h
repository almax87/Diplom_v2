#pragma once
#include <string>
#include <queue>
#include <unordered_set>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <boost/beast.hpp>
#include <boost/asio.hpp>
#include <boost/asio/ssl.hpp>
#include "Database.h"
#include "Config.h"

namespace beast = boost::beast;
namespace http = beast::http;
namespace net = boost::asio;
namespace ssl = net::ssl;
using tcp = net::ip::tcp;

struct URLTask {
    std::string url;
    int depth;
};

class Spider {
private:
    Database& db;
    Config& config;

    std::queue<URLTask> url_queue;
    std::unordered_set<std::string> visited_urls;
    std::mutex queue_mutex;
    std::mutex visited_mutex;
    std::condition_variable condition;
    bool stop_flag = false;

    std::vector<std::thread> workers;

    ssl::context ssl_ctx;

    void worker_thread();
    void process_url(const std::string& url, int depth);
    std::string download_page(const std::string& url);
    std::string download_http(const std::string& host, const std::string& port, const std::string& target);
    std::string download_https(const std::string& host, const std::string& port, const std::string& target);
    std::string follow_redirect(const std::string& location, int redirect_count = 0);
    std::string normalize_url(const std::string& url, const std::string& base_url);
    std::string remove_fragment(const std::string& url);

public:
    Spider(Database& database, Config& cfg);
    ~Spider();
    void start();
    void stop();
};