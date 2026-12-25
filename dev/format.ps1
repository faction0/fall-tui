$ErrorActionPreference = "Stop"

foreach ($Tool in @("git", "clang-format")) {
    if ($null -eq (Get-Command $Tool -CommandType Application -ErrorAction SilentlyContinue)) {
        throw "Required tool '$Tool' was not found on PATH"
    }
}

$ScriptDir = $PSScriptRoot
$RepoRoot = Split-Path -Parent $ScriptDir
$StyleFile = Join-Path $ScriptDir ".clang-format"
$ClangFormatCommand = Get-Command clang-format -CommandType Application -ErrorAction Stop
$ClangFormat = $ClangFormatCommand.Source

function ConvertTo-QuotedArgument {
    param([string]$Argument)

    $Escaped = $Argument -replace '(\\*)"', '$1$1\"'
    $Escaped = $Escaped -replace '(\\+)$', '$1$1'
    return '"' + $Escaped + '"'
}

$Files = @(& git -C $RepoRoot ls-files --cached --others --exclude-standard -- '*.cpp' '*.hpp')
if ($LASTEXITCODE -ne 0) { throw "git ls-files failed" }

foreach ($File in $Files) {
    if ([string]::IsNullOrEmpty($File)) { continue }

    & git -C $RepoRoot check-ignore --no-index -q -- $File
    $IgnoreStatus = $LASTEXITCODE
    if ($IgnoreStatus -eq 0) { continue }
    if ($IgnoreStatus -ne 1) { throw "git check-ignore failed for $File" }

    $SourcePath = Join-Path $RepoRoot $File
    $TempName = "." + [IO.Path]::GetFileName($File) + "." + [IO.Path]::GetRandomFileName()
    $TempPath = Join-Path (Split-Path -Parent $SourcePath) $TempName
    $Process = $null

    try {
        [IO.File]::Copy($SourcePath, $TempPath)

        $Arguments = @("--style=file:$StyleFile", "--", $SourcePath)
        $QuotedArguments = @($Arguments | ForEach-Object { ConvertTo-QuotedArgument $_ })
        $StartInfo = New-Object System.Diagnostics.ProcessStartInfo
        $StartInfo.FileName = $ClangFormat
        $StartInfo.Arguments = $QuotedArguments -join " "
        $StartInfo.UseShellExecute = $false
        $StartInfo.RedirectStandardOutput = $true

        $Process = New-Object System.Diagnostics.Process
        $Process.StartInfo = $StartInfo
        if (-not $Process.Start()) { throw "Could not start clang-format" }

        $Output = [IO.File]::Open($TempPath, [IO.FileMode]::Create, [IO.FileAccess]::Write,
            [IO.FileShare]::None)
        try {
            $Process.StandardOutput.BaseStream.CopyTo($Output)
        }
        finally {
            $Output.Dispose()
        }
        $Process.WaitForExit()

        if ($Process.ExitCode -ne 0) { throw "clang-format exited with code $($Process.ExitCode)" }
        if ((Get-Item -LiteralPath $TempPath).Length -lt 10) {
            throw "clang-format output is under 10 bytes"
        }

        [IO.File]::SetLastWriteTimeUtc($TempPath, [DateTime]::UtcNow)
        [IO.File]::Replace($TempPath, $SourcePath, $null)
    }
    catch {
        if (Test-Path -LiteralPath $TempPath) {
            Remove-Item -LiteralPath $TempPath -Force -ErrorAction SilentlyContinue
        }
        throw "Failed to format $File; original left unchanged. $($_.Exception.Message)"
    }
    finally {
        if ($Process -ne $null) { $Process.Dispose() }
    }
}