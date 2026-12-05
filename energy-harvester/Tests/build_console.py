#!/usr/bin/env python3
"""Reuse this plug-in's existing Release archive and flags; no new build folder."""
import pathlib,shlex,subprocess,sys
plugin=pathlib.Path(__file__).resolve().parents[1];build=plugin/'build';name=sys.argv[1] if len(sys.argv)>1 else 'SuiteCompatibility'
assert name in ('SuiteCompatibility','UiConsoleTests')
flags={}
for line in (build/'CMakeFiles/EnergyHarvester.dir/flags.make').read_text().splitlines():
    if ' = ' in line:
        k,v=line.split(' = ',1);flags[k]=shlex.split(v)
out=build/('Energy'+name)
subprocess.run(['/usr/bin/c++',*flags['CXX_DEFINES'],*flags['CXX_INCLUDES'],*flags['CXX_FLAGS'],str(plugin/'Tests'/f'{name}.cpp'),'-c','-o',str(out)+'.o'],check=True)
link=shlex.split((build/'CMakeFiles/EnergyHostTests.dir/link.txt').read_text());tail=link[link.index('-o')+2:]
libs=[str(build/x) if x.endswith('.a') else x for x in tail]
subprocess.run(['/usr/bin/c++',*flags['CXX_FLAGS'],str(out)+'.o',*libs,'-o',str(out)],check=True)
print(out)
