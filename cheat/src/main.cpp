#include "memory.hpp"
#include <iostream>
#include <atomic>
#include <future>

int main() {

    const DWORD pid = get_process_id(L"target_test.exe");
    if (pid == 0) {
        std::cout << "Failed to find target.\n";
        std::cin.get();
        return 1;
    }

    const HANDLE driver = CreateFileW(L"\\\\.\\kiocodeDriver", GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (driver == INVALID_HANDLE_VALUE) {
        std::cout << "Failed to create our driver handle.\n";
        std::cin.get();
        return 1;
    }

    if (driver::attach_to_process(driver, pid)) {
        std::cout << "Attachment successful.\n";

        //int hp = driver::read_memory<int>(driver, 0x635914FD28);
        //std::cout << "\nHP: " << hp;

        //driver::write_memory<int>(driver, 0x635914FD28, 100);

        //hp = driver::read_memory<int>(driver, 0x635914FD28);
        //std::cout << "\nHP: " << hp;
    }

    CloseHandle(driver);
    std::cin.get();

    return 0;

}

