# Minimalna wersja CMake potrzebna do obsługi tego projektu.
cmake_minimum_required(VERSION 4.0)

# Nazwa projektu.
project(flappy)


# Ustawiamy standard języka C++ na C++17.
set(CMAKE_CXX_STANDARD 17)

# Wymagamy C++17. Jeśli kompilator go nie obsługuje, CMake ma zgłosić błąd.
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Szukamy zainstalowanej biblioteki raylib.
# REQUIRED oznacza, że brak raylib ma zatrzymać konfigurację.
find_package(raylib REQUIRED)
find_package(box2d REQUIRED)

# Tworzymy program wykonywalny 'flappy' z pliku main.cpp.
add_executable(flappy main.cpp)

# Podpinamy biblioteki raylib i Box2D do programu flappy
target_link_libraries(flappy raylib box2d::box2d)
