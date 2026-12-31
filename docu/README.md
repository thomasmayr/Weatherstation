# Documentation

The project documentation is written in LaTeX. The source document is
`docu_weatherstation.tex`.

## Prerequisites

Install:

- PowerShell 7 (`pwsh`)
- A TeX distribution with `xelatex`, such as TeX Live or MiKTeX

## Build

Run the build script from the repository root:

```powershell
pwsh -NoProfile -File ./docu/build-docu.ps1
```

Alternatively, run it from the `docu` folder:

```powershell
pwsh -NoProfile -File ./build-docu.ps1
```

The script runs XeLaTeX twice so the table of contents and document references
are current. The resulting file is `docu/docu_weatherstation.pdf`.

Temporary LaTeX files are removed after a successful build. The generated PDF
is retained.
