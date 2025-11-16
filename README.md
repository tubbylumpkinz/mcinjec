# UWP DLL Injector for Minecraft Bedrock Edition

This project is a C++ implementation of a DLL injector for the Universal Windows Platform (UWP), specifically targeting Minecraft Bedrock Edition. It uses the "Job Object Freeze/Thaw" technique to inject a DLL into the game's process.

## Prerequisites

- A C++ compiler that supports C++17
- CMake (version 3.10 or higher)
- A Windows environment to run the injector

## Building the Injector

1.  **Clone the repository:**
    ```bash
    git clone <repository_url>
    cd <repository_name>
    ```

2.  **Create a build directory:**
    ```bash
    mkdir build
    cd build
    ```

3.  **Configure the project with CMake:**
    -   If you are building on a non-Windows machine, you will need a cross-compiler like MinGW-w64 and a toolchain file. An example toolchain file (`toolchain-mingw.cmake`) is provided.
        ```bash
        cmake .. -DCMAKE_TOOLCHAIN_FILE=../toolchain-mingw.cmake
        ```
    -   If you are building on Windows with Visual Studio, you can generate the project files with:
        ```bash
        cmake ..
        ```

4.  **Build the project:**
    ```bash
    cmake --build .
    ```
    This will generate two files in the `build` directory: `UWPInjector.exe` and `payload.dll`.

## Usage

1.  **Place the `payload.dll` in a known location.** For example, `C:\inject\payload.dll`.

2.  **Run the injector from the command line with the path to the payload DLL as an argument.** You may need to run this as an administrator.
    ```bash
    UWPInjector.exe "C:\inject\payload.dll"
    ```

3.  If the injection is successful, you will see a message box in Minecraft Bedrock Edition.

## How it Works

The injector uses the following steps to inject the DLL:

1.  **Sets DLL Permissions:** It calls `icacls.exe` to grant the "ALL APPLICATION PACKAGES" security group the necessary "Read & Execute" permissions on the payload DLL.
2.  **Creates a Job Object:** It creates a new Job Object and "freezes" it using the undocumented `NtSetInformationJobObject` function.
3.  **Launches the Application:** It launches Minecraft Bedrock Edition using the `IApplicationActivationManager` COM interface.
4.  **Injects the DLL:** It injects the `payload.dll` into the suspended process using `VirtualAllocEx`, `WriteProcessMemory`, and `CreateRemoteThread`.
5.  **Resumes the Application:** It "thaws" the Job Object, allowing the game to resume execution and load the injected DLL.
