$ErrorActionPreference='Stop'
Push-Location $PSScriptRoot
try {
    $null=New-Item -ItemType Directory -Path build -Force
    python -B tools/profiles.py
    if($LASTEXITCODE){throw 'profiles failed'}
    gcc -std=c11 -Isrc -Wall -Wextra -Werror -O2 src/profiles.c src/motor.c src/robot.c src/debug.c tests/test.c -o build/test.exe
    if($LASTEXITCODE){throw 'host compile failed'}
    & .\build\test.exe
    if($LASTEXITCODE){throw 'C tests failed'}
    python -B tests/interface.py
    if($LASTEXITCODE){throw 'protocol tests failed'}
} finally {Pop-Location}
