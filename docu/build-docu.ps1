$ErrorActionPreference = 'Stop'

$document = 'docu_weatherstation.tex'
$auxiliaryPattern = '\.(aux|bcf|blg|dvi|fdb_latexmk|fls|idx|ilg|ind|lof|log|lot|mx1|nav|out|run\.xml|snm|synctex\.gz|toc|xdv)$'

if (-not (Get-Command xelatex -ErrorAction SilentlyContinue)) {
    throw 'xelatex not found. Install TeX Live or MiKTeX and try again.'
}

Push-Location $PSScriptRoot
try {
    foreach ($pass in 1..2) {
        Write-Host "Building $document (pass $pass of 2)"
        & xelatex -interaction=nonstopmode -halt-on-error $document
        if ($LASTEXITCODE -ne 0) {
            throw "XeLaTeX failed on pass $pass with exit code $LASTEXITCODE."
        }
    }

    Get-ChildItem -LiteralPath $PSScriptRoot -File -Recurse |
    Where-Object { $_.Name -match $auxiliaryPattern } |
    Remove-Item -Force

    Write-Host 'Documentation built; auxiliary files removed.'
}
finally {
    Pop-Location
}