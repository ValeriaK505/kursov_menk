Запуск: Quality.exe (пример из записки: Quality.exe 2026)

Сборка из исходников (папка src):
  Visual Studio: пустой проект "Классическое приложение Windows", добавить 4 файла из src,
                 Свойства > C/C++ > Язык: стандарт C++17, затем Сборка.
  MinGW-w64:     g++ -std=c++17 -O2 -DUNICODE -mwindows -static src/main.cpp -o Quality.exe -lcomctl32
