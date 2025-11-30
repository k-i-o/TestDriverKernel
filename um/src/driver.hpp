#include <Windows.h>
#include <cstdint>

namespace driver {
    namespace codes {
        constexpr ULONG attach = 0x696;
        constexpr ULONG read = 0x697;
        constexpr ULONG write = 0x698;
    }

    struct Request {
        HANDLE processId;
        PVOID target;
        PVOID buffer;
        SIZE_T size;
        SIZE_T returnSize;
    };

    bool attachProcess(HANDLE driver, DWORD pid) {
        Request request = { 0 };
        request.processId = reinterpret_cast<HANDLE>(static_cast<std::uintptr_t>(pid));

        if (!DeviceIoControl(driver, codes::attach, &request, sizeof(request), &request, sizeof(request), nullptr, nullptr)) {
            return false;
        }

        return true;
    }

    template <class T>
    T readMemory(HANDLE driver, std::uintptr_t address) {
        T buffer;
        Request request = { 0 };
        request.target = reinterpret_cast<PVOID>(address);
        request.buffer = &buffer;
        request.size = sizeof(T);

        if (!DeviceIoControl(driver, codes::read, &request, sizeof(request), &request, sizeof(request), nullptr, nullptr)) {
            return T();
        }

        return buffer;
    }

    template <class T>
    bool writeMemory(HANDLE driver, std::uintptr_t address, const T& value) {
        Request request = { 0 };
        request.target = reinterpret_cast<PVOID>(address);
        request.buffer = static_cast<PVOID>(const_cast<T*>(&value));

        request.size = sizeof(T);

        if (!DeviceIoControl(driver, codes::write, &request, sizeof(request), &request, sizeof(request), nullptr, nullptr)) {
            return false;
        }

        return true;
    }
}