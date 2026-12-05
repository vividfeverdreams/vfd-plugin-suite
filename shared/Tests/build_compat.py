#!/usr/bin/env python3
"""Reuse existing processor archives and JUCE module objects. Writes only shared/Tests/build.
Run from work/: python3 shared/Tests/build_compat.py throw-up|cork-screw
"""
import pathlib,shlex,subprocess,sys
work=pathlib.Path(__file__).resolve().parents[2]
plugin=sys.argv[1]
assert plugin in ('throw-up','cork-screw')
build=work/plugin/('build' if plugin=='throw-up' else 'build-codex')
target='ThrowUp' if plugin=='throw-up' else 'CorkScrew'
flags={}
for line in (build/f'CMakeFiles/{target}.dir/flags.make').read_text().splitlines():
    if ' = ' in line:
        k,v=line.split(' = ',1);flags[k]=shlex.split(v)
out=work/'shared/Tests/build'/f'{target}Compatibility'
cmd=['/usr/bin/c++',*flags['CXX_DEFINES'],*flags['CXX_INCLUDES'],*flags['CXX_FLAGS'],f'-DVFD_THROW_UP={int(plugin=="throw-up")}',f'-I{work/plugin/"Source"}',str(work/'shared/Tests/ProcessorCompatibility.cpp'),'-c','-o',str(out)+'.o']
subprocess.run(cmd,check=True)
link=shlex.split((build/f'CMakeFiles/{target}Tests.dir/link.txt').read_text()) if plugin!='throw-up' else shlex.split((build/'CMakeFiles/ThrowUpHostTests.dir/link.txt').read_text())
tail=link[link.index('-o')+2:]
# Keep static deps/frameworks; the archived shared code already includes JUCE modules.
libs=[]
for token in tail:
    if token.endswith('.a'): libs.append(str(build/token))
    else: libs.append(token)
archive=build/f'{target}_artefacts/Release'/('libTHROW-UP_SharedCode.a' if plugin=='throw-up' else 'libCORK-SCREW_SharedCode.a')
libs=[x for x in libs if x!=str(archive)]
subprocess.run(['/usr/bin/c++',*flags['CXX_FLAGS'],str(out)+'.o',str(archive),*libs,'-o',str(out)],check=True)
print(out)
