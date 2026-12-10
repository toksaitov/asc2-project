if (!(Test-Path -LiteralPath (Join-Path $PSScriptRoot 'bin/asa.exe'))) {
    throw 'Open the unpacked SDK directory.'
}
$env:Path = (Join-Path $PSScriptRoot 'bin') + ';' + $env:Path
