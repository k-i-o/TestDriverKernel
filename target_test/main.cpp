#include <iostream>
#include <string>

int main()
{
    int hp = 100;
    std::string line;

    while (true) {
        std::cout << "\nHP: " << hp << " - Insert >> ";
        std::getline(std::cin, line);

        if (line.empty()) {
            continue;
        }

        hp = std::stoi(line);
    }
}
