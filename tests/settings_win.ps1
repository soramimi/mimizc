# Run in an x64 Visual Studio developer PowerShell after the Qt build.
param([string]$QtRoot = 'build/mozc/src/third_party/qt')
$ErrorActionPreference = 'Stop'
$qt = (Resolve-Path $QtRoot).Path
$oldPath = $env:PATH
$oldPlugins = $env:QT_QPA_PLATFORM_PLUGIN_PATH
$oldPlatform = $env:QT_QPA_PLATFORM
$oldScale = $env:QT_SCALE_FACTOR
try {
    $env:PATH = "$qt/bin;$oldPath"
    $env:QT_QPA_PLATFORM_PLUGIN_PATH = "$qt/plugins/platforms"
    $env:QT_QPA_PLATFORM = 'minimal'
    $flags = '/nologo','/std:c++20','/EHsc','/utf-8','/Isrc','/MD','/permissive-','/Zc:__cplusplus'
    cl.exe @flags "/I$qt/include" "/I$qt/include/QtWidgets" "/I$qt/include/QtGui" "/I$qt/include/QtCore" /Fo:build/settings_test.obj /Fe:build/settings_test.exe tests/settings_test.cc /link "/LIBPATH:$qt/lib" Qt6Widgets.lib Qt6Gui.lib Qt6Core.lib user32.lib
    if ($LASTEXITCODE) { throw 'Qt settings test build failed' }
    foreach ($platform in 'minimal','windows') {
        $env:QT_QPA_PLATFORM = $platform
        foreach ($scale in '1','1.5','2') {
            $env:QT_SCALE_FACTOR = $scale
            ./build/settings_test.exe
            if ($LASTEXITCODE) { throw "Settings test failed on $platform at scale $scale" }
        }
    }
    foreach ($test in 'input_control_test','hotkey_test') {
        cl.exe @flags "/Fo:build/$test.obj" "/Fe:build/$test.exe" "tests/$test.cc" user32.lib advapi32.lib
        if ($LASTEXITCODE) { throw "$test build failed" }
        & "./build/$test.exe"
        if ($LASTEXITCODE) { throw "$test failed" }
    }
} finally {
    $env:PATH = $oldPath
    $env:QT_QPA_PLATFORM_PLUGIN_PATH = $oldPlugins
    $env:QT_QPA_PLATFORM = $oldPlatform
    $env:QT_SCALE_FACTOR = $oldScale
}
