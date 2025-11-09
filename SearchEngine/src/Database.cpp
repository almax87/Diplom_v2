#include "Database.h"
#include <iostream>
#include <stdexcept>
#include <pqxx/pqxx>

struct Database::Impl {
    std::unique_ptr<pqxx::connection> conn;
    bool connected = false;
    bool tables_initialized = false;
};

Database::Database() : pImpl(std::make_unique<Impl>()) {}

Database::~Database() = default;

bool Database::connect(const std::string& host, const std::string& port,
    const std::string& dbname, const std::string& user,
    const std::string& password) {
    try {
        std::string connection_str =
            "host=" + host + " " +
            "port=" + port + " " +
            "dbname=" + dbname + " " +
            "user=" + user + " " +
            "password=" + password;

        std::cout << "Connecting to database: " << host << ":" << port << "/" << dbname << std::endl;

        pImpl->conn = std::make_unique<pqxx::connection>(connection_str);

        if (pImpl->conn->is_open()) {
            pImpl->connected = true;
            std::cout << "✓ Connected to PostgreSQL database successfully" << std::endl;
            std::cout << "Server version: " << pImpl->conn->server_version() << std::endl;

            // Проверяем существование таблиц
            check_tables_exist();
            return true;
        }
    }
    catch (const std::exception& e) {
        std::cerr << "✗ Database connection failed: " << e.what() << std::endl;
    }

    pImpl->connected = false;
    return false;
}

void Database::check_tables_exist() {
    if (!pImpl->connected) return;

    try {
        pqxx::work txn(*pImpl->conn);

        // Проверяем существование основных таблиц
        pqxx::result result = txn.exec(
            "SELECT EXISTS ("
            "SELECT FROM information_schema.tables "
            "WHERE table_schema = 'public' "
            "AND table_name = 'documents'"
            ")"
        );

        bool tables_exist = result[0][0].as<bool>();

        if (!tables_exist) {
            std::cout << "Tables don't exist, initializing..." << std::endl;
            initialize_tables();
        }
        else {
            pImpl->tables_initialized = true;
            std::cout << "✓ Database tables already exist" << std::endl;
        }

        txn.commit();

    }
    catch (const std::exception& e) {
        std::cerr << "✗ Error checking tables: " << e.what() << std::endl;
    }
}

void Database::initialize_tables() {
    if (!pImpl->connected) {
        std::cerr << "Cannot initialize tables: database not connected" << std::endl;
        return;
    }

    try {
        pqxx::work txn(*pImpl->conn);

        std::cout << "Creating database tables..." << std::endl;

        // Таблица документов
        txn.exec(
            "CREATE TABLE documents ("
            "id SERIAL PRIMARY KEY,"
            "url TEXT UNIQUE NOT NULL,"
            "title TEXT,"
            "created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,"
            "last_visited TIMESTAMP DEFAULT CURRENT_TIMESTAMP"
            ")"
        );

        // Таблица слов
        txn.exec(
            "CREATE TABLE words ("
            "id SERIAL PRIMARY KEY,"
            "word TEXT UNIQUE NOT NULL,"
            "created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP"
            ")"
        );

        // Промежуточная таблица для связи многие-ко-многим
        txn.exec(
            "CREATE TABLE document_words ("
            "document_id INTEGER REFERENCES documents(id) ON DELETE CASCADE,"
            "word_id INTEGER REFERENCES words(id) ON DELETE CASCADE,"
            "frequency INTEGER NOT NULL DEFAULT 1,"
            "created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,"
            "PRIMARY KEY (document_id, word_id)"
            ")"
        );

        // Индексы для ускорения поиска
        txn.exec("CREATE INDEX idx_documents_url ON documents(url)");
        txn.exec("CREATE INDEX idx_words_word ON words(word)");
        txn.exec("CREATE INDEX idx_document_words_word_id ON document_words(word_id)");
        txn.exec("CREATE INDEX idx_document_words_document_id ON document_words(document_id)");

        txn.commit();

        pImpl->tables_initialized = true;
        std::cout << "✓ Database tables created successfully" << std::endl;

    }
    catch (const std::exception& e) {
        std::cerr << "✗ Table creation failed: " << e.what() << std::endl;
        // Попробуем использовать IF NOT EXISTS
        initialize_tables_safe();
    }
}

void Database::initialize_tables_safe() {
    if (!pImpl->connected) return;

    try {
        pqxx::work txn(*pImpl->conn);

        std::cout << "Trying safe table creation with IF NOT EXISTS..." << std::endl;

        // Таблица документов
        txn.exec(
            "CREATE TABLE IF NOT EXISTS documents ("
            "id SERIAL PRIMARY KEY,"
            "url TEXT UNIQUE NOT NULL,"
            "title TEXT,"
            "created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,"
            "last_visited TIMESTAMP DEFAULT CURRENT_TIMESTAMP"
            ")"
        );

        // Таблица слов
        txn.exec(
            "CREATE TABLE IF NOT EXISTS words ("
            "id SERIAL PRIMARY KEY,"
            "word TEXT UNIQUE NOT NULL,"
            "created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP"
            ")"
        );

        // Промежуточная таблица для связи многие-ко-многим
        txn.exec(
            "CREATE TABLE IF NOT EXISTS document_words ("
            "document_id INTEGER REFERENCES documents(id) ON DELETE CASCADE,"
            "word_id INTEGER REFERENCES words(id) ON DELETE CASCADE,"
            "frequency INTEGER NOT NULL DEFAULT 1,"
            "created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,"
            "PRIMARY KEY (document_id, word_id)"
            ")"
        );

        txn.commit();

        pImpl->tables_initialized = true;
        std::cout << "✓ Database tables initialized successfully" << std::endl;

    }
    catch (const std::exception& e) {
        std::cerr << "✗ Safe table initialization also failed: " << e.what() << std::endl;
        pImpl->tables_initialized = false;
    }
}

bool Database::insert_document(const std::string& url, const std::string& title) {
    if (!is_ready()) {
        std::cerr << "✗ Cannot insert document: database not ready" << std::endl;
        return false;
    }

    try {
        pqxx::work txn(*pImpl->conn);

        // Вставляем или обновляем документ
        txn.exec_params(
            "INSERT INTO documents (url, title, last_visited) "
            "VALUES ($1, $2, CURRENT_TIMESTAMP) "
            "ON CONFLICT (url) DO UPDATE SET "
            "title = EXCLUDED.title, "
            "last_visited = CURRENT_TIMESTAMP",
            url, title
        );

        txn.commit();
        std::cout << "✓ Document inserted: " << url << std::endl;
        return true;

    }
    catch (const std::exception& e) {
        std::cerr << "✗ Failed to insert document '" << url << "': " << e.what() << std::endl;
        return false;
    }
}

bool Database::insert_word(const std::string& word, const std::string& url, int frequency) {
    if (!is_ready()) {
        std::cerr << "✗ Cannot insert word: database not ready" << std::endl;
        return false;
    }

    try {
        pqxx::work txn(*pImpl->conn);

        // Вставляем слово и получаем ID
        std::string word_query =
            "INSERT INTO words (word) VALUES (" + txn.quote(word) + ") "
            "ON CONFLICT (word) DO UPDATE SET word = EXCLUDED.word "
            "RETURNING id";

        pqxx::result word_result = txn.exec(word_query);
        int word_id = word_result[0][0].as<int>();

        // Получаем ID документа
        std::string doc_query =
            "SELECT id FROM documents WHERE url = " + txn.quote(url);
        pqxx::result doc_result = txn.exec(doc_query);

        if (doc_result.empty()) {
            std::cerr << "✗ Document not found for URL: " << url << std::endl;
            txn.commit();
            return false;
        }

        int doc_id = doc_result[0][0].as<int>();

        // Вставляем связь
        std::string link_query =
            "INSERT INTO document_words (document_id, word_id, frequency) "
            "VALUES (" + std::to_string(doc_id) + ", " + std::to_string(word_id) + ", " + std::to_string(frequency) + ") "
            "ON CONFLICT (document_id, word_id) DO UPDATE SET "
            "frequency = EXCLUDED.frequency";

        txn.exec(link_query);
        txn.commit();

        std::cout << "✓ Word inserted: '" << word << "' for " << url << " (freq: " << frequency << ")" << std::endl;
        return true;

    }
    catch (const std::exception& e) {
        std::cerr << "✗ Failed to insert word '" << word << "' for URL '" << url << "': " << e.what() << std::endl;
        return false;
    }
}

void Database::search_documents(const std::vector<std::string>& words,
    std::vector<std::pair<std::string, std::string>>& results) {
    if (!is_ready()) {
        std::cerr << "Cannot search: database not ready" << std::endl;
        return;
    }

    if (words.empty()) {
        return;
    }

    try {
        pqxx::work txn(*pImpl->conn);

        std::cout << "Searching for: ";
        for (const auto& word : words) {
            std::cout << word << " ";
        }
        std::cout << std::endl;

        // Строим запрос
        std::string query =
            "SELECT d.url, d.title, SUM(dw.frequency) as total_relevance "
            "FROM documents d "
            "JOIN document_words dw ON d.id = dw.document_id "
            "JOIN words w ON dw.word_id = w.id "
            "WHERE w.word IN (";

        // Добавляем слова
        for (size_t i = 0; i < words.size(); ++i) {
            query += txn.quote(words[i]);
            if (i < words.size() - 1) query += ", ";
        }
        query += ") ";

        query += "GROUP BY d.url, d.title ";
        query += "HAVING COUNT(DISTINCT w.word) = " + std::to_string(words.size()) + " ";
        query += "ORDER BY total_relevance DESC ";
        query += "LIMIT 20";

        pqxx::result result = txn.exec(query);

        // Обрабатываем результаты
        for (auto row = result.begin(); row != result.end(); ++row) {
            std::string url = row[0].as<std::string>();
            std::string title = row[1].as<std::string>();
            results.emplace_back(url, title);
        }

        std::cout << "✓ Search found " << results.size() << " documents" << std::endl;

    }
    catch (const std::exception& e) {
        std::cerr << "✗ Search failed: " << e.what() << std::endl;
    }
}

bool Database::is_connected() const {
    return pImpl->connected && pImpl->conn && pImpl->conn->is_open();
}

bool Database::is_ready() const {
    return is_connected() && pImpl->tables_initialized;
}