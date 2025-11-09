cmake_minimum_required(VERSION 3.15)
project(SearchEngine)

# Явно указываем C++17
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(C:/vcpkg/scripts/buildsystems/vcpkg.cmake)

# Настройки для Windows
if(WIN32)
    set(CMAKE_WINDOWS_EXPORT_ALL_SYMBOLS ON)
    add_definitions(-D_WIN32_WINNT=0x0601)
endif()

# Поиск необходимых пакетов
find_package(Boost REQUIRED COMPONENTS system locale)
find_package(Threads REQUIRED)
find_package(OpenSSL REQUIRED)
find_package(libpqxx CONFIG REQUIRED)

# Поиск PostgreSQL
find_package(PostgreSQL REQUIRED)

# Добавление исполняемых файлов
add_executable(spider 
    src/main_spider.cpp 
    src/Spider.cpp 
    src/Database.cpp 
    src/Config.cpp 
    src/HTMLParser.cpp
)

add_executable(searcher 
    src/main_searcher.cpp 
    src/Searcher.cpp 
    src/Database.cpp 
    src/Config.cpp 
    src/HTMLParser.cpp
)

# Подключение библиотек для spider
target_link_libraries(spider 
    Boost::boost 
    Boost::system 
    Boost::locale 
    OpenSSL::SSL 
    OpenSSL::Crypto 
    Threads::Threads
    libpqxx::pqxx
    ${PostgreSQL_LIBRARIES}
    ws2_32
    crypt32
)

# Подключение библиотек для searcher
target_link_libraries(searcher 
    Boost::boost 
    Boost::system 
    Boost::locale 
    OpenSSL::SSL 
    OpenSSL::Crypto 
    Threads::Threads
    libpqxx::pqxx
    ${PostgreSQL_LIBRARIES}
    ws2_32
    crypt32
)

# Включение директорий
target_include_directories(spider PRIVATE 
    src 
    ${PostgreSQL_INCLUDE_DIRS}
)
target_include_directories(searcher PRIVATE 
    src 
    ${PostgreSQL_INCLUDE_DIRS}
)

# Отключаем предупреждения о C++20
if(MSVC)
    target_compile_options(spider PRIVATE /wd4068)
    target_compile_options(searcher PRIVATE /wd4068)
endif()