param(
    [Parameter(Mandatory=$true)]
    [string]$SdkPath
)
$ErrorActionPreference = "Stop"
cmake -S . -B build -A x64 "-DVISE_SDK_ROOT=$SdkPath"
if ($LASTEXITCODE -ne 0) { throw "CMake configure failed." }
cmake --build build --config Release
if ($LASTEXITCODE -ne 0) { throw "Build failed." }
ctest --test-dir build -C Release --output-on-failure
