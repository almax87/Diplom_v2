#include "Searcher.h"
#include "HTMLParser.h"
#include <fstream>
#include <sstream>
#include <iostream>

Searcher::Searcher(Database& database, Config& cfg, net::io_context& context)
    : db(database), config(cfg), ioc(context) {
}

void Searcher::run() {
    int port = config.get_int("searcher.port", 8080);

    try {
        auto const address = net::ip::make_address("0.0.0.0");

        // Создаем acceptor
        tcp::acceptor acceptor(ioc, { address, static_cast<unsigned short>(port) });

        std::cout << "Searcher server running on port " << port << std::endl;

        while (true) {
            tcp::socket socket(ioc);
            acceptor.accept(socket);

            try {
                beast::flat_buffer buffer;
                http::request<http::string_body> req;
                http::read(socket, buffer, req);

                http::response<http::string_body> res;
                handle_request(std::move(req), res);

                http::write(socket, res);

            }
            catch (const std::exception& e) {
                std::cerr << "Request handling error: " << e.what() << std::endl;
            }
        }

    }
    catch (const std::exception& e) {
        std::cerr << "Server error: " << e.what() << std::endl;
    }
}

void Searcher::handle_request(http::request<http::string_body>&& req,
    http::response<http::string_body>& res) {
    res.version(req.version());
    res.keep_alive(false);

    try {
        if (req.method() == http::verb::get) {
            handle_form(res);
        }
        else if (req.method() == http::verb::post) {
            // Парсим POST данные
            std::string body = req.body();
            size_t pos = body.find("query=");
            if (pos != std::string::npos) {
                std::string query = body.substr(pos + 6);
                // Декодируем URL encoding (упрощенно)
                std::replace(query.begin(), query.end(), '+', ' ');
                handle_search(query, res);
            }
            else {
                handle_form(res);
            }
        }
        else {
            res.result(http::status::bad_request);
            res.set(http::field::content_type, "text/html");
            res.body() = "<html><body><h1>Bad Request</h1></body></html>";
        }
    }
    catch (const std::exception& e) {
        res.result(http::status::internal_server_error);
        res.set(http::field::content_type, "text/html");
        res.body() = "<html><body><h1>Internal Server Error</h1><p>" +
            std::string(e.what()) + "</p></body></html>";
    }

    res.prepare_payload();
}

void Searcher::handle_search(const std::string& query, http::response<http::string_body>& res) {
    std::vector<std::string> search_words;
    std::istringstream iss(query);
    std::string word;

    // Разбиваем запрос на слова
    while (iss >> word && search_words.size() < 4) {
        search_words.push_back(HTMLParser::to_lower_case(word));
    }

    std::vector<std::pair<std::string, std::string>> results;
    db.search_documents(search_words, results);

    std::string html = load_html_template("results.html");
    std::string results_html;

    if (results.empty()) {
        results_html = "<p>No results found for: " + query + "</p>";
    }
    else {
        results_html = "<h3>Search results for: " + query + "</h3><ul>";
        for (const auto& result : results) {
            results_html += "<li><a href=\"" + result.first + "\">" + result.second + "</a></li>";
        }
        results_html += "</ul>";
    }

    // Заменяем placeholder в шаблоне
    size_t pos = html.find("<!-- RESULTS -->");
    if (pos != std::string::npos) {
        html.replace(pos, 16, results_html);
    }

    res.result(http::status::ok);
    res.set(http::field::content_type, "text/html");
    res.body() = html;
}

void Searcher::handle_form(http::response<http::string_body>& res) {
    std::string html = load_html_template("search_form.html");

    res.result(http::status::ok);
    res.set(http::field::content_type, "text/html");
    res.body() = html;
}

std::string Searcher::load_html_template(const std::string& filename) {
    std::ifstream file("html/" + filename);
    if (!file.is_open()) {
        // Возвращаем простой шаблон если файл не найден
        if (filename == "search_form.html") {
            return R"(
<html>
<head><title>Search Engine</title></head>
<body>
    <h1>Search Engine</h1>
    <form method="post">
        <input type="text" name="query" placeholder="Enter search query..." style="width: 300px;">
        <button type="submit">Search</button>
    </form>
</body>
</html>
            )";
        }
        else {
            return R"(
<html>
<head><title>Search Results</title></head>
<body>
    <h1>Search Engine</h1>
    <form method="post">
        <input type="text" name="query" placeholder="Enter search query..." style="width: 300px;">
        <button type="submit">Search</button>
    </form>
    <!-- RESULTS -->
    <br>
    <a href="/">New Search</a>
</body>
</html>
            )";
        }
    }

    std::stringstream buffer;
    buffer << file.rdbuf();
    return buffer.str();
}