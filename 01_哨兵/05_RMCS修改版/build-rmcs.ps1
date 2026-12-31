param([string[]]$Packages=@('rmcs_core','rmcs_bringup'))
$env:WSL_UTF8='1'
Push-Location $PSScriptRoot
try {
    wsl.exe -d RMCS-Dev -u root -- bash ./build-linux.sh @Packages
    if ($LASTEXITCODE -ne 0) { throw "Linux build exited $LASTEXITCODE" }
} finally { Pop-Location }

