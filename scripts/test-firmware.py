#!/usr/bin/env python3
"""Testes nativos e compilacao AVR opcional, sem gravar placas."""
import argparse
import pathlib
import shutil
import subprocess
import tempfile

parser = argparse.ArgumentParser()
parser.add_argument('--compile', action='store_true', help='Compilar os tres papeis com Arduino CLI instalado')
args = parser.parse_args()
root = pathlib.Path(__file__).resolve().parent.parent
with tempfile.TemporaryDirectory(prefix='escape-room-check-') as directory:
    for name in ('buttons', 'potentiometer', 'safe_lock', 'button_challenge', 'game_config', 'safe_start_jitter'):
        executable = str(pathlib.Path(directory) / name)
        subprocess.run(['c++', '-std=c++11', '-Wall', '-Wextra', '-Werror', str(root / 'tests' / (name + '_test.cpp')), '-o', executable], check=True)
        subprocess.run([executable], check=True)
    executable = str(pathlib.Path(directory) / 'contention')
    subprocess.run(['c++', '-std=c++11', '-Wall', '-Wextra', '-Werror', '-I' + str(root / 'tests/stubs'), str(root / 'tests/radio_contention_test.cpp'), '-o', executable], check=True)
    subprocess.run([executable], check=True)
    executable = str(pathlib.Path(directory) / 'idle-buttons')
    subprocess.run(['c++', '-std=c++11', '-Wall', '-Wextra', '-Werror', '-I' + str(root / 'tests/stubs'), str(root / 'tests/buttons_idle_test.cpp'), '-o', executable], check=True)
    subprocess.run([executable], check=True)
    executable = str(pathlib.Path(directory) / 'fifo')
    subprocess.run(['c++', '-std=c++11', '-Wall', '-Wextra', '-Werror', '-I' + str(root / 'tests/stubs'), str(root / 'tests/radio_fifo_test.cpp'), '-o', executable], check=True)
    subprocess.run([executable], check=True)
    for role in (0, 1):
        executable = str(pathlib.Path(directory) / ('radio' + str(role)))
        subprocess.run(['c++', '-std=c++11', '-Wall', '-Wextra', '-Werror', '-I' + str(root / 'tests/stubs'), '-DNODE_ID=' + str(role), str(root / 'tests/simple_communication_test.cpp'), '-o', executable], check=True)
        subprocess.run([executable], check=True)
    if args.compile:
        cli = shutil.which('arduino-cli') or '/Applications/Arduino IDE.app/Contents/Resources/app/lib/backend/resources/arduino-cli'
        if not pathlib.Path(cli).exists():
            raise SystemExit('Arduino CLI nao encontrado. Compile os tres NODE_ID pelo Arduino IDE.')
        for role in (0, 1, 2):
            print('Compilando Nano NODE_ID=' + str(role), flush=True)
            subprocess.run([cli, 'compile', '--fqbn', 'arduino:avr:nano:cpu=atmega328old', '--build-property', 'compiler.cpp.extra_flags=-DNODE_ID=' + str(role), '--build-path', str(pathlib.Path(directory) / ('build' + str(role))), str(root / 'firmware/CommunicationTest')], check=True)
