$ErrorActionPreference = 'Stop'
$testDirectory = New-Item -ItemType Directory -Path (Join-Path ([IO.Path]::GetTempPath()) ('xled-i2c-' + [guid]::NewGuid().ToString('N')))
$testExecutable = Join-Path $testDirectory.FullName 'test_i2c_ip5389h.exe'
try {
    & gcc -std=c99 -Wall -Wextra -Werror -include "$PSScriptRoot/i2c_host_port.h" `
        "$PSScriptRoot/test_i2c_ip5389h.c" `
        "$PSScriptRoot/../normal/elab_i2c.c" `
        "$PSScriptRoot/../normal/elab_i2c_gpio.c" `
        "$PSScriptRoot/../user/lab_ip5389h.c" -o $testExecutable
    if ($LASTEXITCODE -ne 0) { throw 'Host test compilation failed' }
    & $testExecutable
    if ($LASTEXITCODE -ne 0) { throw 'Host tests failed' }
} finally {
    if (Test-Path -LiteralPath $testExecutable) { Remove-Item -LiteralPath $testExecutable }
    Remove-Item -LiteralPath $testDirectory.FullName
}
