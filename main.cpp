#include <iostream>
#include <windows.h>
#include <string>
#include <vector>
#include <combaseapi.h>
#include <shobjidl.h>
#include <algorithm>
#include <fstream>
#include <chrono>
#include <thread>

// Undocumented structure for Job Object Freeze
typedef struct _JOBOBJECT_FREEZE_INFORMATION {
    BOOLEAN Freeze;
} JOBOBJECT_FREEZE_INFORMATION, *PJOBOBJECT_FREEZE_INFORMATION;

// Function pointer for NtSetInformationJobObject
typedef NTSTATUS (NTAPI *pNtSetInformationJobObject)(
    HANDLE JobHandle,
    JOBOBJECTINFOCLASS JobObjectInformationClass,
    LPVOID JobObjectInformation,
    ULONG JobObjectInformationLength
);

void logError(const std::wstring& message, HRESULT hr = S_OK) {
    std::wcerr << L"[ERROR] " << message;
    if (hr != S_OK) {
        std::wcerr << L" (HRESULT: 0x" << std::hex << hr << std::dec << L")";
    }
    std::wcerr << L" (LastError: " << GetLastError() << L")" << std::endl;
}

bool setDllPermissions(const std::wstring& dllPath) {
    std::wstring command = L"icacls.exe \"" + dllPath + L"\" /grant \"ALL APPLICATION PACKAGES\":(RX)";
    
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    ZeroMemory(&pi, sizeof(pi));

    if (!CreateProcessW(NULL, (LPWSTR)command.c_str(), NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
        logError(L"CreateProcessW for icacls.exe failed");
        return false;
    }

    WaitForSingleObject(pi.hProcess, INFINITE);
    
    DWORD exitCode;
    if (!GetExitCodeProcess(pi.hProcess, &exitCode)) {
        logError(L"GetExitCodeProcess failed");
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
        return false;
    }

    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    
    if (exitCode != 0) {
        std::wcerr << L"[ERROR] icacls.exe exited with non-zero code: " << exitCode << std::endl;
        return false;
    }
    
    return true;
}

DWORD getPidFromArgs(int argc, char* argv[]) {
    for (int i = 1; i < argc - 1; ++i) {
        if (std::string(argv[i]) == "-p" && (i + 1 < argc)) {
            return std::stoul(argv[i + 1]);
        }
    }
    return 0;
}

bool writePidToFile(DWORD pid) {
    std::ofstream pidFile("pid.txt");
    if (pidFile.is_open()) {
        pidFile << pid;
        pidFile.close();
        return true;
    }
    return false;
}

DWORD readPidFromFile() {
    DWORD pid = 0;
    for (int i = 0; i < 10; ++i) { // Try for 5 seconds
        std::ifstream pidFile("pid.txt");
        if (pidFile.is_open()) {
            pidFile >> pid;
            pidFile.close();
            DeleteFileA("pid.txt");
            return pid;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }
    return 0;
}

bool inject(DWORD processId, const std::wstring& dllPath) {
    HANDLE job = NULL;
    HANDLE hProcess = NULL;
    HANDLE remoteThread = NULL;
    LPVOID remoteMem = NULL;
    bool success = false;
    
    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    if (!ntdll) {
        logError(L"GetModuleHandleW for ntdll.dll failed");
        return false;
    }

    pNtSetInformationJobObject NtSetInformationJobObject = (pNtSetInformationJobObject)GetProcAddress(ntdll, "NtSetInformationJobObject");
    if (!NtSetInformationJobObject) {
        logError(L"GetProcAddress for NtSetInformationJobObject failed");
        return false;
    }

    job = CreateJobObjectW(NULL, NULL);
    if (!job) {
        logError(L"CreateJobObjectW failed");
        return false;
    }

    JOBOBJECT_FREEZE_INFORMATION freezeInfo;
    freezeInfo.Freeze = TRUE;
    NTSTATUS status = NtSetInformationJobObject(job, (JOBOBJECTINFOCLASS)17, &freezeInfo, sizeof(freezeInfo));
    if (status != 0) {
        logError(L"NtSetInformationJobObject to freeze failed");
        CloseHandle(job);
        return false;
    }

    hProcess = OpenProcess(PROCESS_ALL_ACCESS, FALSE, processId);
    if (!hProcess) {
        logError(L"OpenProcess failed");
        CloseHandle(job);
        return false;
    }

    if (!AssignProcessToJobObject(job, hProcess)) {
        logError(L"AssignProcessToJobObject failed");
        CloseHandle(hProcess);
        CloseHandle(job);
        return false;
    }

    remoteMem = VirtualAllocEx(hProcess, NULL, (dllPath.size() + 1) * sizeof(wchar_t), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!remoteMem) {
        logError(L"VirtualAllocEx failed");
        CloseHandle(hProcess);
        CloseHandle(job);
        return false;
    }

    if (!WriteProcessMemory(hProcess, remoteMem, dllPath.c_str(), (dllPath.size() + 1) * sizeof(wchar_t), NULL)) {
        logError(L"WriteProcessMemory failed");
        VirtualFreeEx(hProcess, remoteMem, 0, MEM_RELEASE);
        CloseHandle(hProcess);
        CloseHandle(job);
        return false;
    }

    LPVOID loadLibraryAddr = (LPVOID)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "LoadLibraryW");
    if (!loadLibraryAddr) {
        logError(L"GetProcAddress for LoadLibraryW failed");
        VirtualFreeEx(hProcess, remoteMem, 0, MEM_RELEASE);
        CloseHandle(hProcess);
        CloseHandle(job);
        return false;
    }

    remoteThread = CreateRemoteThread(hProcess, NULL, 0, (LPTHREAD_START_ROUTINE)loadLibraryAddr, remoteMem, 0, NULL);
    if (!remoteThread) {
        logError(L"CreateRemoteThread failed");
        VirtualFreeEx(hProcess, remoteMem, 0, MEM_RELEASE);
        CloseHandle(hProcess);
        CloseHandle(job);
        return false;
    }

    freezeInfo.Freeze = FALSE;
    NtSetInformationJobObject(job, (JOBOBJECTINFOCLASS)17, &freezeInfo, sizeof(freezeInfo));
    
    WaitForSingleObject(remoteThread, INFINITE);

    // Clean up
    VirtualFreeEx(hProcess, remoteMem, 0, MEM_RELEASE);
    CloseHandle(remoteThread);
    CloseHandle(hProcess);
    CloseHandle(job);
    
    return true;
}


int main(int argc, char* argv[]) {
    if (argc > 1 && std::string(argv[1]) == "-p") {
        DWORD pid = getPidFromArgs(argc, argv);
        if (pid != 0) {
            writePidToFile(pid);
        }
        return 0;
    }


    if (argc < 2 || argc > 4) {
        std::cout << "Usage: " << argv[0] << " <path_to_dll> [AUMID] [PackageFullName]" << std::endl;
        return 1;
    }

    const char* dllPathAnsi = argv[1];
    int size_needed = MultiByteToWideChar(CP_ACP, 0, dllPathAnsi, -1, NULL, 0);
    std::wstring dllPath(size_needed, 0);
    MultiByteToWideChar(CP_ACP, 0, dllPathAnsi, -1, &dllPath[0], size_needed);
    
    if (size_needed > 0 && dllPath[size_needed - 1] == L'\0') {
        dllPath.resize(size_needed - 1);
    }

    std::wstring appAumid = L"Microsoft.MinecraftUWP_8wekyb3d8bbwe!App";
    std::wstring packageFullName = L"Microsoft.MinecraftUWP_1.20.12.1_x64__8wekyb3d8bbwe";

    if (argc >= 3) {
        const char* aumidAnsi = argv[2];
        size_needed = MultiByteToWideChar(CP_ACP, 0, aumidAnsi, -1, NULL, 0);
        appAumid.resize(size_needed, 0);
        MultiByteToWideChar(CP_ACP, 0, aumidAnsi, -1, &appAumid[0], size_needed);
        if (size_needed > 0 && appAumid[size_needed - 1] == L'\0') {
            appAumid.resize(size_needed - 1);
        }
    }

    if (argc == 4) {
        const char* packageFullNameAnsi = argv[3];
        size_needed = MultiByteToWideChar(CP_ACP, 0, packageFullNameAnsi, -1, NULL, 0);
        packageFullName.resize(size_needed, 0);
        MultiByteToWideChar(CP_ACP, 0, packageFullNameAnsi, -1, &packageFullName[0], size_needed);
        if (size_needed > 0 && packageFullName[size_needed - 1] == L'\0') {
            packageFullName.resize(size_needed - 1);
        }
    }

    if (argc < 4) {
        if (argc == 2) {
            std::wcout << L"Using default AUMID: " << appAumid << std::endl;
        }
        std::wcout << L"Using default PackageFullName: " << packageFullName << std::endl;
        std::wcout << L"If these are incorrect, please provide them as arguments." << std::endl;
    }

    if (!setDllPermissions(dllPath)) {
        std::wcout << L"Failed to set DLL permissions. This may require administrator privileges." << std::endl;
    }

    IApplicationActivationManager* appManager = NULL;
    IPackageDebugSettings* pPackageDebugSettings = NULL;
    HRESULT hr = S_OK;

    CoInitialize(NULL);

    hr = CoCreateInstance(CLSID_PackageDebugSettings, NULL, CLSCTX_INPROC_SERVER, IID_IPackageDebugSettings, (LPVOID*)&pPackageDebugSettings);
    if (FAILED(hr)) {
        logError(L"CoCreateInstance for PackageDebugSettings failed", hr);
        CoUninitialize();
        return 1;
    }
    
    wchar_t selfPath[MAX_PATH];
    GetModuleFileNameW(NULL, selfPath, MAX_PATH);
    hr = pPackageDebugSettings->EnableDebugging(packageFullName.c_str(), selfPath, NULL);
    if (FAILED(hr)) {
        logError(L"EnableDebugging failed", hr);
        pPackageDebugSettings->Release();
        CoUninitialize();
        return 1;
    }

    hr = CoCreateInstance(CLSID_ApplicationActivationManager, NULL, CLSCTX_INPROC_SERVER, IID_IApplicationActivationManager, (LPVOID*)&appManager);
    if (FAILED(hr)) {
        logError(L"CoCreateInstance for ApplicationActivationManager failed", hr);
        pPackageDebugSettings->DisableDebugging(packageFullName.c_str());
        pPackageDebugSettings->Release();
        CoUninitialize();
        return 1;
    }
    
    DWORD activatedProcessId = 0;
    hr = appManager->ActivateApplication(appAumid.c_str(), NULL, AO_NONE, &activatedProcessId);
    appManager->Release();

    if (FAILED(hr)) {
        logError(L"ActivateApplication failed", hr);
    }

    DWORD suspendedPid = readPidFromFile();
    if (suspendedPid == 0) {
        logError(L"Failed to get suspended PID from debugger instance.");
    } else {
        std::wcout << L"Suspended PID received: " << suspendedPid << std::endl;
        if (inject(suspendedPid, dllPath)) {
            std::wcout << L"Injection successful." << std::endl;
        } else {
            std::wcout << L"Injection failed." << std::endl;
        }
    }

    pPackageDebugSettings->DisableDebugging(packageFullName.c_str());
    pPackageDebugSettings->Release();
    CoUninitialize();
    
    return 0;
}
