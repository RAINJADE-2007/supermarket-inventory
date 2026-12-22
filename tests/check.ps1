param([switch]$BuildOnly)
$ErrorActionPreference = 'Stop'
Push-Location (Split-Path $PSScriptRoot -Parent)
try {
    New-Item -ItemType Directory -Force build/check | Out-Null
    $core = @('src/product.cpp','src/query.cpp','src/stock.cpp','src/data_io.cpp')
    $gui = @('gui/surface.cpp','gui/backup_dialog.cpp','gui/operations_dialogs.cpp')
    $libs = @('-lcomctl32','-lcomdlg32','-lgdi32','-lgdiplus','-ldwmapi','-ld2d1','-ldwrite','-lshell32','-lole32','-lbcrypt','-lwindowscodecs')
    function Invoke-CheckedBuild {
        param($Program, [string[]]$Parameters)
        & $Program @Parameters
        if ($LASTEXITCODE -ne 0) { throw "$Program failed ($LASTEXITCODE)" }
    }
    $flags = @('-O2','-std=c++11','-Wall','-Iinclude','-Igui')
    $objects = @()
    foreach ($src in ($core + $gui)) {
        $obj = 'build/check/' + [IO.Path]::GetFileNameWithoutExtension($src) + '.o'
        Invoke-CheckedBuild g++ ($flags + @('-c',$src,'-o',$obj))
        $objects += $obj
    }
    Invoke-CheckedBuild windres @('-I','gui','-i','gui/windows.rc','-o','build/check/icons.o')
    foreach ($case in @('core','experiments')) {
        Invoke-CheckedBuild g++ ($flags + @("tests/$case.cpp") + $objects[0..3] + @('-o',"build/check/$case.exe"))
        Invoke-CheckedBuild "./build/check/$case.exe" @()
    }
    foreach ($case in @('gui/main','tests/windows')) {
        $mode = if ($case -eq 'gui/main') { @('-municode','-mwindows') } else { @() }
        $output = if ($case -eq 'gui/main') {'build/check/supermarket-desktop.exe'} else {'build/check/ui-check.exe'}
        Invoke-CheckedBuild g++ ($flags + $mode + @("$case.cpp") + $objects + @('build/check/icons.o','-o',$output) + $libs)
    }
    Copy-Item tests/fixture.tsv -Destination 'build/check/库存记录.txt'
    if (!$BuildOnly) { Invoke-CheckedBuild './build/check/ui-check.exe' @() }
} finally {
    Pop-Location
}
