#include <iostream>
#include <iomanip>
#include <Windows.h>
#include <cstdint>

#define DRIVER_DEVICE_NAME "\\\\.\\KioSecureDriver"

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

int main() {
	HWND hwnd = FindWindowA("Notepad", NULL);
	DWORD pid = 0;

	if (hwnd) {
		GetWindowThreadProcessId(hwnd, &pid);
	}

	if (!hwnd || pid == 0) {
		std::cerr << "ERROR: Cannot find Notepad window or get PID!" << std::endl;
		std::cerr << "(Ensure Notepad is running and you are running um.exe as Administrator)." << std::endl;
		std::cin.get();
		return 1;
	}

	std::cout << "Target PID found: " << pid << std::endl;

	const HANDLE driver = CreateFileA(
		DRIVER_DEVICE_NAME,
		GENERIC_READ | GENERIC_WRITE,
		FILE_SHARE_READ | FILE_SHARE_WRITE,
		nullptr,
		OPEN_EXISTING,
		FILE_ATTRIBUTE_NORMAL,
		nullptr
	);

	if (driver == INVALID_HANDLE_VALUE) {
		DWORD error = GetLastError();
		std::cerr << "ERROR: Failed to open driver handle. (Error code: " << error << ")" << std::endl;
		std::cerr << "Common reasons: 1. Driver not injected by kdmapper. 2. um.exe not run as Administrator." << std::endl;
		std::cin.get();
		return 1;
	}

	std::cout << "Driver handle opened successfully!" << std::endl;

	if (driver::attachProcess(driver, pid)) {
		std::cout << "Process attached successfully! PID: " << pid << std::endl;

		const std::uintptr_t testAddress = 0x400000;

		int valueRead = driver::readMemory<int>(driver, testAddress);
		std::cout << "Attempting to read from 0x" << std::hex << testAddress << ": 0x" << valueRead << std::dec << std::endl;

		const int newValue = 42;
		if (driver::writeMemory<int>(driver, testAddress, newValue)) {
			std::cout << "Writing " << newValue << " to 0x" << std::hex << testAddress << " completed!" << std::dec << std::endl;
			int valueCheck = driver::readMemory<int>(driver, testAddress);
			std::cout << "Verification (read after write): 0x" << std::hex << valueCheck << std::dec << std::endl;
		}
		else {
			std::cerr << "ERROR: Write failed. (Might not have write permissions or address is not writable)" << std::endl;
		}

	}
	else {
		std::cerr << "ERROR: Failed to attach process (PID: " << pid << ")! Kernel driver rejected the request." << std::endl;
		std::cerr << "Common reason: The driver was already attached to another PID." << std::endl;
	}

	CloseHandle(driver);
	std::cout << "Driver handle closed. Press ENTER to exit..." << std::endl;
	std::cin.get();
	return 0;
}