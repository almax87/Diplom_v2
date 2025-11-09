#pragma once
#include <string>
#include <vector>
#include <utility>
#include <memory>

class Database {
private:
    struct Impl;
    std::unique_ptr<Impl> pImpl;

    void check_tables_exist();
    void initialize_tables_safe();

public:
    Database();
    ~Database();

    // Запрещаем копирование
    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;

    bool connect(const std::string& host, const std::string& port,
        const std::string& dbname, const std::string& user,
        const std::string& password);
    void initialize_tables();
    bool insert_document(const std::string& url, const std::string& title);
    bool insert_word(const std::string& word, const std::string& url, int frequency);
    void search_documents(const std::vector<std::string>& words,
        std::vector<std::pair<std::string, std::string>>& results);
    bool is_connected() const;
    bool is_ready() const;
};