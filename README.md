# UWP DLL Injector for Minecraft Bedrock Edition

This project is a C++ implementation of a DLL injector for the Universal Windows Platform (UWP), specifically targeting Minecraft Bedrock Edition. It uses the "Job Object Freeze/Thaw" technique combined with the `IPackageDebugSettings` COM interface to inject a DLL into the game's process in a way that avoids race conditions.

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

1.  **Find the Package Full Name for Minecraft:**
    Open a PowerShell terminal and run the following command:
    ```powershell
    Get-AppxPackage -Name "Microsoft.MinecraftUWP" | Select-Object -ExpandProperty PackageFullName
    ```
    This will output a string similar to `Microsoft.MinecraftUWP_1.20.12.1_x64__8wekyb3d8bbwe`. Copy this string.

2.  **Place the `payload.dll` in a known location.** For example, `C:\inject\payload.dll`.

3.  **Run the injector from the command line.** You may need to run this as an administrator. The command takes two arguments: the path to the payload DLL and the Package Full Name you copied in step 1.
    ```bash
    UWPInjector.exe "C:\inject\payload.dll" "Microsoft.MinecraftUWP_1.20.12.1_x64__8wekyb3d8bbwe"
    ```

4.  If the injection is successful, you will see a message box in Minecraft Bedrock Edition.

## How it Works

The injector uses a two-instance architecture to avoid race conditions:

1.  **Controller Instance:**
    -   Sets the necessary file permissions on the payload DLL.
    -   Uses the `IPackageDebugSettings` COM interface to set itself as the debugger for the Minecraft UWP package.
    -   Launches Minecraft using the `IApplicationActivationManager` COM interface.
    -   Waits for the debugger instance to provide the PID of the suspended Minecraft process.

2.  **Debugger Instance:**
    -   The OS launches a second instance of the injector with a `-p <pid>` command-line argument.
    -   This instance parses the PID and writes it to a temporary file (`pid.txt`).

3.  **Injection and Cleanup:**
    -   The controller instance reads the PID from the file.
    -   It then performs the "Job Object Freeze/Thaw" injection on the suspended process.
    -   Finally, it cleans up the debug settings.
