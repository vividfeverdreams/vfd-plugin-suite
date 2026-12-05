#!/usr/bin/env python3
"""Link console harness to the current processor archive, reusing the existing build."""
import pathlib, shlex, subprocess
plugin=pathlib.Path(__file__).resolve().parents[1]
build=plugin/'build'
flags={}
for line in (build/'CMakeFiles/YoiBoi.dir/flags.make').read_text().splitlines():
    if ' = ' in line:
        key,value=line.split(' = ',1); flags[key]=shlex.split(value)
out=build/'YoiBoiSuiteCompatibility'
subprocess.run(['/usr/bin/c++',*flags['CXX_DEFINES'],*flags['CXX_INCLUDES'],*flags['CXX_FLAGS'],'-std=c++20',str(plugin/'Tests/SuiteCompatibility.cpp'),'-c','-o',str(out)+'.o'],check=True)
link=shlex.split((build/'CMakeFiles/YoiBoiTests.dir/link.txt').read_text())
tail=link[link.index('-o')+2:]
libs=[str(build/token) if token.endswith('.a') else token for token in tail]
subprocess.run(['/usr/bin/c++',*flags['CXX_FLAGS'],str(out)+'.o',str(build/'YoiBoi_artefacts/Release/libYOI-BOI_SharedCode.a'),*libs,'-o',str(out)],check=True)
print(out)
