#pragma once
#include <string>
#include <queue>
#include <unordered_set>
#include <thread>
#include <mutex>
#include <condition_variable>
#include "Database.h"
#include "Config.h"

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

    void worker_thread();
    void process_url(const std::string& url, int depth);
    std::string download_page(const std::string& url);

public:
    Spider(Database& database, Config& cfg);
    ~Spider();
    void start();
    void stop();
};