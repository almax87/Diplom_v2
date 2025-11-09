#include "Spider.h"
#include "Database.h"
#include "Config.h"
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

        // Проверяем готовность базы данных
        if (!db.is_ready()) {
            std::cerr << "Database is not ready. Please check if tables exist." << std::endl;
            return 1;
        }

        std::cout << "Database is ready. Starting spider..." << std::endl;

        Spider spider(db, config);
        spider.start();

        std::cout << "Spider is running. Press Enter to stop..." << std::endl;
        std::cin.get();

        spider.stop();
        std::cout << "Spider stopped." << std::endl;

    }
    catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << std::endl;
        return 1;
    }

    return 0;
}