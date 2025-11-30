#include <ntifs.h>
#include <wdm.h>

extern "C" {
	NTKERNELAPI NTSTATUS PsLookupProcessByProcessId(HANDLE ProcessId, PEPROCESS* Process);
	NTKERNELAPI NTSTATUS MmCopyVirtualMemory(
		PEPROCESS SourceProcess,
		PVOID SourceAddress,
		PEPROCESS TargetProcess,
		PVOID TargetAddress,
		SIZE_T BufferSize,
		KPROCESSOR_MODE PreviousMode,
		PSIZE_T ReturnSize
	);
}

#define DRIVER_TAG 'KCDr'
#define dbg_prt(format, ...) DbgPrintEx(DPFLTR_DEFAULT_ID, DPFLTR_ERROR_LEVEL, "KCDriver: " format "\n", __VA_ARGS__)

namespace driver {
	namespace codes {
		constexpr ULONG attach = CTL_CODE(FILE_DEVICE_UNKNOWN, 0x696, METHOD_BUFFERED, FILE_SPECIAL_ACCESS);
		constexpr ULONG read = CTL_CODE(FILE_DEVICE_UNKNOWN, 0x697, METHOD_BUFFERED, FILE_SPECIAL_ACCESS);
		constexpr ULONG write = CTL_CODE(FILE_DEVICE_UNKNOWN, 0x698, METHOD_BUFFERED, FILE_SPECIAL_ACCESS);
	}

	struct Request {
		HANDLE processId;
		PVOID target;
		PVOID buffer;
		SIZE_T size;
		SIZE_T returnSize;
	};

	PEPROCESS TargetProcess = nullptr;
	FAST_MUTEX ProcessMutex;

	VOID DriverUnload(PDRIVER_OBJECT DriverObject);
	NTSTATUS DriverCreateClose(PDEVICE_OBJECT DeviceObject, PIRP Irp);
	NTSTATUS DriverDeviceControl(PDEVICE_OBJECT DeviceObject, PIRP Irp);

	NTSTATUS HandleAttach(Request* request) {
		ExAcquireFastMutex(&ProcessMutex);

		NTSTATUS status = STATUS_SUCCESS;
		PEPROCESS newTargetProcess = nullptr;

		if (TargetProcess != nullptr) {
			dbg_prt("Process already attached. PID: %p", PsGetProcessId(TargetProcess));
			status = STATUS_ALREADY_REGISTERED;
			goto exit;
		}

		status = PsLookupProcessByProcessId(request->processId, &newTargetProcess);

		if (NT_SUCCESS(status)) {
			TargetProcess = newTargetProcess;
			dbg_prt("Target process attached successfully. PID: %p", PsGetProcessId(TargetProcess));
		}
		else {
			dbg_prt("Failed to lookup process by ID. Status: 0x%X", status);
		}

	exit:
		ExReleaseFastMutex(&ProcessMutex);
		return status;
	}

	NTSTATUS HandleReadWrite(Request* request, bool isWrite) {
		NTSTATUS status = STATUS_UNSUCCESSFUL;
		PEPROCESS localTarget = nullptr;

		ExAcquireFastMutex(&ProcessMutex);
		localTarget = TargetProcess;
		if (localTarget) {
			ObReferenceObject(localTarget);
		}
		ExReleaseFastMutex(&ProcessMutex);

		if (!localTarget) {
			dbg_prt("Read/Write failed: Target process not attached.");
			return STATUS_NOT_FOUND;
		}

		if (!isWrite) {
			status = MmCopyVirtualMemory(
				localTarget,
				request->target,
				PsGetCurrentProcess(),
				request->buffer,
				request->size,
				KernelMode,
				&request->returnSize
			);
		}
		else {
			status = MmCopyVirtualMemory(
				PsGetCurrentProcess(),
				request->buffer,
				localTarget,
				request->target,
				request->size,
				KernelMode,
				&request->returnSize
			);
		}

		ObDereferenceObject(localTarget);

		if (!NT_SUCCESS(status)) {
			dbg_prt("MmCopyVirtualMemory failed. Status: 0x%X", status);
		}

		return status;
	}

	NTSTATUS DriverCreateClose(PDEVICE_OBJECT DeviceObject, PIRP Irp) {
		UNREFERENCED_PARAMETER(DeviceObject);
		Irp->IoStatus.Status = STATUS_SUCCESS;
		Irp->IoStatus.Information = 0;
		IoCompleteRequest(Irp, IO_NO_INCREMENT);
		return STATUS_SUCCESS;
	}

	NTSTATUS DriverDeviceControl(PDEVICE_OBJECT DeviceObject, PIRP Irp) {
		UNREFERENCED_PARAMETER(DeviceObject);

		NTSTATUS status = STATUS_UNSUCCESSFUL;
		PIO_STACK_LOCATION irpStack = IoGetCurrentIrpStackLocation(Irp);

		auto request = reinterpret_cast<Request*>(Irp->AssociatedIrp.SystemBuffer);
		const ULONG inputBufferLength = irpStack->Parameters.DeviceIoControl.InputBufferLength;
		const ULONG controlCode = irpStack->Parameters.DeviceIoControl.IoControlCode;

		if (inputBufferLength < sizeof(Request) || request == nullptr) {
			status = STATUS_INVALID_PARAMETER;
			goto End;
		}

		switch (controlCode) {
		case codes::attach:
			status = HandleAttach(request);
			break;

		case codes::read:
			status = HandleReadWrite(request, false);
			break;

		case codes::write:
			status = HandleReadWrite(request, true);
			break;

		default:
			dbg_prt("Unknown control code: 0x%X", controlCode);
			status = STATUS_INVALID_DEVICE_REQUEST;
			break;
		}

	End:
		Irp->IoStatus.Status = status;
		Irp->IoStatus.Information = NT_SUCCESS(status) ? sizeof(Request) : 0;
		IoCompleteRequest(Irp, IO_NO_INCREMENT);
		return status;
	}

	VOID DriverUnload(PDRIVER_OBJECT DriverObject) {
		dbg_prt("Unloading driver: starting cleanup...");

		UNICODE_STRING symLinkName;
		RtlInitUnicodeString(&symLinkName, L"\\DosDevices\\KioSecureDriver");
		IoDeleteSymbolicLink(&symLinkName);

		if (DriverObject->DeviceObject) {
			IoDeleteDevice(DriverObject->DeviceObject);
		}

		ExAcquireFastMutex(&ProcessMutex);
		if (TargetProcess != nullptr) {
			ObDereferenceObject(TargetProcess);
			TargetProcess = nullptr;
		}
		ExReleaseFastMutex(&ProcessMutex);

		dbg_prt("Driver unloaded.");
	}
}

NTSTATUS InitializeDriver(PDRIVER_OBJECT DriverObject) {
	dbg_prt("InitializeDriver START. Executing core initialization logic...");

	ExInitializeFastMutex(&driver::ProcessMutex);

	UNICODE_STRING driverName, symLinkName;
	PDEVICE_OBJECT deviceObject = nullptr;

	RtlInitUnicodeString(&driverName, L"\\Device\\KioSecureDriver");
	NTSTATUS status = IoCreateDevice(
		DriverObject,
		0,
		&driverName,
		FILE_DEVICE_UNKNOWN,
		FILE_DEVICE_SECURE_OPEN,
		FALSE,
		&deviceObject
	);

	if (!NT_SUCCESS(status)) {
		dbg_prt("ERROR: Failed to create device. Status: 0x%X", status);
		return status;
	}

	dbg_prt("STEP 1: Device object created successfully.");

	RtlInitUnicodeString(&symLinkName, L"\\DosDevices\\KioSecureDriver");
	status = IoCreateSymbolicLink(&symLinkName, &driverName);
	if (!NT_SUCCESS(status)) {
		dbg_prt("ERROR: Failed to create symbolic link. Status: 0x%X", status);
		IoDeleteDevice(deviceObject);
		return status;
	}

	dbg_prt("STEP 2: Symbolic link created successfully.");

	DriverObject->DriverUnload = driver::DriverUnload;
	DriverObject->MajorFunction[IRP_MJ_CREATE] = driver::DriverCreateClose;
	DriverObject->MajorFunction[IRP_MJ_CLOSE] = driver::DriverCreateClose;
	DriverObject->MajorFunction[IRP_MJ_DEVICE_CONTROL] = driver::DriverDeviceControl;

	deviceObject->Flags |= DO_BUFFERED_IO;

	if (DriverObject->DeviceObject) {
		DriverObject->DeviceObject->Flags &= ~DO_DEVICE_INITIALIZING;
	}

	dbg_prt("InitializeDriver END. Initialization successful.");

	return STATUS_SUCCESS;
}

extern "C"
NTSTATUS DriverEntry(PDRIVER_OBJECT DriverObject, PUNICODE_STRING RegistryPath) {
	UNREFERENCED_PARAMETER(RegistryPath);

	return InitializeDriver(DriverObject);
}