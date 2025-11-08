#include "Searcher.h"
#include "Database.h"
#include "Config.h"
#include <boost/asio.hpp>
#include <iostream>

int main() {
    try {
        Config config;
        if (!config.load("config.ini")) {
            std::cerr << "Failed to load configuration" << std::endl;
            return 1;
        }

        Database db;
        if (!db.connect(
            config.get_string("database.host", "localhost"),
            config.get_string("database.port", "5432"),
            config.get_string("database.dbname", "search_engine"),
            config.get_string("database.user", "postgres"),
            config.get_string("database.password", "")
        )) {
            std::cerr << "Failed to connect to database" << std::endl;
            return 1;
        }

        boost::asio::io_context ioc;
        Searcher searcher(db, config, ioc);

        // Запускаем в отдельном потоке
        std::thread server_thread([&searcher]() {
            searcher.run();
            });

        std::cout << "Searcher server is running. Press Enter to stop..." << std::endl;
        std::cin.get();

        ioc.stop();
        if (server_thread.joinable()) {
            server_thread.join();
        }

    }
    catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << std::endl;
        return 1;
    }

    return 0;
}