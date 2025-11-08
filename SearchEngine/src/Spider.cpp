#include "Spider.h"
#include "HTMLParser.h"
#include <iostream>
#include <boost/beast.hpp>
#include <boost/asio.hpp>

namespace beast = boost::beast;
namespace http = beast::http;
namespace net = boost::asio;
using tcp = boost::asio::ip::tcp;

Spider::Spider(Database& database, Config& cfg) : db(database), config(cfg) {}

Spider::~Spider() {
    stop();
}

void Spider::start() {
    std::string start_url = config.get_string("spider.start_url");
    int max_depth = config.get_int("spider.max_depth", 2);
    int thread_count = config.get_int("spider.thread_count", 4);

    // Добавляем стартовый URL в очередь
    {
        std::lock_guard<std::mutex> lock(queue_mutex);
        URLTask task;
        task.url = start_url;
        task.depth = 0;
        url_queue.push(task);
        visited_urls.insert(start_url);
    }

    // Запускаем рабочие потоки
    for (int i = 0; i < thread_count; ++i) {
        workers.emplace_back(&Spider::worker_thread, this);
    }

    std::cout << "Spider started with " << thread_count << " threads" << std::endl;
}

void Spider::stop() {
    {
        std::lock_guard<std::mutex> lock(queue_mutex);
        stop_flag = true;
    }
    condition.notify_all();

    for (auto& worker : workers) {
        if (worker.joinable()) {
            worker.join();
        }
    }
    workers.clear();
}

void Spider::worker_thread() {
    while (true) {
        URLTask task;

        {
            std::unique_lock<std::mutex> lock(queue_mutex);
            condition.wait(lock, [this]() {
                return stop_flag || !url_queue.empty();
                });

            if (stop_flag && url_queue.empty()) {
                return;
            }

            if (!url_queue.empty()) {
                task = url_queue.front();
                url_queue.pop();
            }
        }

        if (!task.url.empty()) {
            process_url(task.url, task.depth);
        }
    }
}

void Spider::process_url(const std::string& url, int depth) {
    std::cout << "Processing: " << url << " (depth: " << depth << ")" << std::endl;

    try {
        std::string html_content = download_page(url);

        if (!html_content.empty()) {
            // Извлекаем и сохраняем данные
            std::string title = HTMLParser::extract_title(html_content);
            db.insert_document(url, title);

            std::string text = HTMLParser::extract_text(html_content);
            auto word_counts = HTMLParser::count_words(text);

            // Исправленный цикл для word_counts
            for (const auto& word_pair : word_counts) {
                db.insert_word(word_pair.first, url, word_pair.second);
            }

            // Если не достигли максимальной глубины, добавляем ссылки
            int max_depth = config.get_int("spider.max_depth", 2);
            if (depth < max_depth) {
                auto links = HTMLParser::extract_links(html_content, url);

                std::lock_guard<std::mutex> lock(queue_mutex);
                for (const auto& link : links) {
                    if (visited_urls.find(link) == visited_urls.end()) {
                        visited_urls.insert(link);
                        URLTask new_task;
                        new_task.url = link;
                        new_task.depth = depth + 1;
                        url_queue.push(new_task);
                    }
                }
            }
        }
    }
    catch (const std::exception& e) {
        std::cerr << "Error processing URL " << url << ": " << e.what() << std::endl;
    }
}

std::string Spider::download_page(const std::string& url) {
    try {
        // Упрощенная версия для тестирования
        std::cout << "Downloading: " << url << std::endl;

        // Заглушка - возвращаем простой HTML
        return R"(<html>
<head><title>Test Page</title></head>
<body>
    <h1>Welcome to Test Page</h1>
    <p>This is a test page for the search engine spider.</p>
    <a href="https://example.com/page1">Page 1</a>
    <a href="https://example.com/page2">Page 2</a>
</body>
</html>)";

    }
    catch (const std::exception& e) {
        std::cerr << "Download failed for " << url << ": " << e.what() << std::endl;
    }

    return "";
}