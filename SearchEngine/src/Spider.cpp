#include "Spider.h"
#include "HTMLParser.h"
#include <iostream>
#include <regex>

Spider::Spider(Database& database, Config& cfg)
    : db(database), config(cfg), ssl_ctx(ssl::context::tls_client) {

    // Настройка SSL контекста
    ssl_ctx.set_default_verify_paths();
    ssl_ctx.set_verify_mode(ssl::verify_none); // Для тестирования
}

Spider::~Spider() {
    stop();
}

void Spider::start() {
    std::string start_url = config.get_string("spider.start_url");
    int max_depth = config.get_int("spider.max_depth", 2);
    int thread_count = config.get_int("spider.thread_count", 4);

    // Инициализируем базу данных
    db.initialize_tables();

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
    std::cout << "Starting URL: " << start_url << std::endl;
    std::cout << "Max depth: " << max_depth << std::endl;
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
            if (!db.insert_document(url, title)) {
                std::cerr << "Failed to insert document: " << url << std::endl;
            }

            std::string text = HTMLParser::extract_text(html_content);
            auto word_counts = HTMLParser::count_words(text);

            // Сохраняем слова в базу данных
            for (const auto& word_pair : word_counts) {
                if (!db.insert_word(word_pair.first, url, word_pair.second)) {
                    std::cerr << "Failed to insert word: " << word_pair.first << " for URL: " << url << std::endl;
                }
            }

            // Если не достигли максимальной глубины, добавляем ссылки
            int max_depth = config.get_int("spider.max_depth", 2);
            if (depth < max_depth) {
                auto links = HTMLParser::extract_links(html_content, url);

                std::lock_guard<std::mutex> lock(queue_mutex);
                for (const auto& link : links) {
                    std::string normalized_link = normalize_url(link, url);
                    normalized_link = remove_fragment(normalized_link);

                    if (visited_urls.find(normalized_link) == visited_urls.end()) {
                        visited_urls.insert(normalized_link);
                        URLTask new_task;
                        new_task.url = normalized_link;
                        new_task.depth = depth + 1;
                        url_queue.push(new_task);
                        std::cout << "Added to queue: " << normalized_link << std::endl;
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
        // Парсим URL
        std::regex url_regex(R"(^(https?)://([^/:/]+)(?::(\d+))?(/.*)?$)");
        std::smatch match;

        if (!std::regex_match(url, match, url_regex)) {
            throw std::runtime_error("Invalid URL format: " + url);
        }

        std::string protocol = match[1];
        std::string host = match[2];
        std::string port = match[3];
        std::string target = match[4];

        if (target.empty()) target = "/";
        if (port.empty()) port = (protocol == "https") ? "443" : "80";

        std::cout << "Downloading: " << protocol << "://" << host << ":" << port << target << std::endl;

        if (protocol == "https") {
            return download_https(host, port, target);
        }
        else {
            return download_http(host, port, target);
        }

    }
    catch (const std::exception& e) {
        std::cerr << "Download failed for " << url << ": " << e.what() << std::endl;
        return "";
    }
}

std::string Spider::download_http(const std::string& host, const std::string& port, const std::string& target) {
    try {
        net::io_context ioc;
        tcp::resolver resolver(ioc);
        tcp::socket socket(ioc);

        // Разрешаем домен
        auto const results = resolver.resolve(host, port);

        // Устанавливаем соединение
        net::connect(socket, results.begin(), results.end());

        // Отправляем HTTP запрос
        http::request<http::string_body> req{ http::verb::get, target, 11 };
        req.set(http::field::host, host);
        req.set(http::field::user_agent, "SearchEngine Spider/1.0");
        req.set(http::field::accept, "text/html");
        req.set(http::field::connection, "close");

        http::write(socket, req);

        // Получаем ответ
        beast::flat_buffer buffer;
        http::response<http::dynamic_body> res;
        http::read(socket, buffer, res);

        // Закрываем соединение
        beast::error_code ec;
        socket.shutdown(tcp::socket::shutdown_both, ec);

        // Обрабатываем редиректы
        if (res.result() == http::status::moved_permanently ||
            res.result() == http::status::found ||
            res.result() == http::status::see_other) {

            auto location = res.find(http::field::location);
            if (location != res.end()) {
                std::string new_location = location->value();
                std::cout << "HTTP Redirect to: " << new_location << std::endl;
                return follow_redirect(new_location);
            }
            return "";
        }

        if (res.result() == http::status::ok) {
            return beast::buffers_to_string(res.body().data());
        }
        else {
            std::cerr << "HTTP error: " << res.result() << " for " << target << std::endl;
            return "";
        }

    }
    catch (const std::exception& e) {
        throw std::runtime_error("HTTP download failed: " + std::string(e.what()));
    }
}

std::string Spider::download_https(const std::string& host, const std::string& port, const std::string& target) {
    try {
        net::io_context ioc;
        tcp::resolver resolver(ioc);
        ssl::stream<tcp::socket> stream(ioc, ssl_ctx);

        // Устанавливаем SNI hostname
        if (!SSL_set_tlsext_host_name(stream.native_handle(), host.c_str())) {
            beast::error_code ec{ static_cast<int>(::ERR_get_error()), net::error::get_ssl_category() };
            throw beast::system_error{ ec };
        }

        // Разрешаем домен
        auto const results = resolver.resolve(host, port);

        // Устанавливаем соединение
        net::connect(stream.next_layer(), results.begin(), results.end());

        // SSL handshake
        stream.handshake(ssl::stream_base::client);

        // Отправляем HTTP запрос
        http::request<http::string_body> req{ http::verb::get, target, 11 };
        req.set(http::field::host, host);
        req.set(http::field::user_agent, "SearchEngine Spider/1.0");
        req.set(http::field::accept, "text/html");
        req.set(http::field::connection, "close");

        http::write(stream, req);

        // Получаем ответ
        beast::flat_buffer buffer;
        http::response<http::dynamic_body> res;
        http::read(stream, buffer, res);

        // Закрываем соединение
        beast::error_code ec;
        stream.shutdown(ec);

        // Обрабатываем редиректы
        if (res.result() == http::status::moved_permanently ||
            res.result() == http::status::found ||
            res.result() == http::status::see_other) {

            auto location = res.find(http::field::location);
            if (location != res.end()) {
                std::string new_location = location->value();
                std::cout << "HTTPS Redirect to: " << new_location << std::endl;
                return follow_redirect(new_location);
            }
            return "";
        }

        if (res.result() == http::status::ok) {
            return beast::buffers_to_string(res.body().data());
        }
        else {
            std::cerr << "HTTPS error: " << res.result() << " for " << target << std::endl;
            return "";
        }

    }
    catch (const std::exception& e) {
        throw std::runtime_error("HTTPS download failed: " + std::string(e.what()));
    }
}

std::string Spider::follow_redirect(const std::string& location, int redirect_count) {
    // Максимум 5 редиректов
    if (redirect_count >= 5) {
        std::cerr << "Too many redirects" << std::endl;
        return "";
    }

    try {
        std::cout << "Following redirect (" << (redirect_count + 1) << "): " << location << std::endl;
        return download_page(location);
    }
    catch (const std::exception& e) {
        std::cerr << "Redirect failed: " << e.what() << std::endl;
        return "";
    }
}

std::string Spider::normalize_url(const std::string& url, const std::string& base_url) {
    if (url.empty()) return "";

    // Если URL абсолютный (начинается с http:// или https://), возвращаем как есть
    if (url.find("http://") == 0 || url.find("https://") == 0) {
        return url;
    }

    // Если URL начинается с //, добавляем протокол
    if (url.find("//") == 0) {
        size_t protocol_end = base_url.find("://");
        if (protocol_end != std::string::npos) {
            std::string protocol = base_url.substr(0, protocol_end);
            return protocol + ":" + url;
        }
    }

    // Извлекаем базовый URL
    size_t protocol_end = base_url.find("://");
    if (protocol_end == std::string::npos) return "";

    std::string protocol = base_url.substr(0, protocol_end);
    std::string base_domain = base_url.substr(protocol_end + 3);

    // Находим позицию первого слеша после домена
    size_t domain_end = base_domain.find('/');
    if (domain_end == std::string::npos) {
        // Если в базовом URL нет пути, используем весь как домен
        base_domain = base_domain + "/";
        domain_end = base_domain.length() - 1;
    }
    else {
        base_domain = base_domain.substr(0, domain_end);
    }

    // Обрабатываем относительные URL
    if (url[0] == '/') {
        // Абсолютный путь от корня домена
        return protocol + "://" + base_domain + url;
    }
    else {
        // Относительный путь
        // Извлекаем путь из базового URL
        std::string base_path = base_url.substr(protocol_end + 3 + base_domain.length());
        size_t last_slash = base_path.find_last_of('/');
        if (last_slash != std::string::npos) {
            base_path = base_path.substr(0, last_slash + 1);
        }
        else {
            base_path = "/";
        }
        return protocol + "://" + base_domain + base_path + url;
    }
}

std::string Spider::remove_fragment(const std::string& url) {
    size_t fragment_pos = url.find('#');
    if (fragment_pos != std::string::npos) {
        return url.substr(0, fragment_pos);
    }
    return url;
}