#!/usr/bin/env python3
"""Check a built public checkout: import, editor, native catalogue and examples."""
import argparse
import os
from pathlib import Path
import re
import subprocess
import sys


def run_checked(command, *, cwd, log_path, timeout=300):
    result = subprocess.run(command, cwd=cwd, capture_output=True, text=True,
                            encoding='utf-8', errors='replace', timeout=timeout)
    output = result.stdout + result.stderr
    log_path.write_text(output, encoding='utf-8')
    print(output, end='')
    if result.returncode:
        raise RuntimeError(f'{log_path.name}: process exited {result.returncode}')
    if re.search(r'(?m)^\s*(?:ERROR|SCRIPT ERROR|Parse Error):', output):
        raise RuntimeError(f'{log_path.name}: Godot reported errors')
    return output


CATALOGUE_GATE = '''extends SceneTree

func _initialize() -> void:
    var failures: Array[String] = []
    var catalogue = load("res://addons/gdlink/editor/bricks/brick_catalog.gd")
    var schemas := {}
    for id in GDLinkBrickRegistry.get_brick_ids():
        var schema: Dictionary = GDLinkBrickRegistry.get_schema(id)
        var key: String = str(schema.category) + ":" + str(schema.name)
        if schemas.has(key):
            failures.append("Duplicate catalogue identity: " + key)
        schemas[key] = schema
        var native_class: String = schema.native_class
        if not ClassDB.class_exists(native_class) or not ClassDB.can_instantiate(native_class):
            failures.append("Unavailable native class: " + native_class)
        else:
            var brick = ClassDB.instantiate(native_class)
            if brick == null:
                failures.append("Failed native instantiation: " + native_class)
            elif brick is Node:
                brick.free()
    var expected := {}
    var layout: Dictionary = catalogue.get_brick_types_layout()
    for category in layout:
        for name in layout[category]:
            if name == "---":
                continue
            var key: String = str(category) + ":" + str(name)
            expected[key] = true
            if not schemas.has(key):
                failures.append("Missing schema: " + key)
    for key in schemas:
        if not expected.has(key):
            failures.append("Schema absent from public catalogue: " + str(key))
    if not GDLinkBrickRegistry.get_registry_errors().is_empty():
        failures.append("Registry reports invalid schemas")
    if expected.is_empty():
        failures.append("Public catalogue is empty")
    print("PUBLIC_CATALOGUE " + JSON.stringify({"bricks":expected.size(),"errors":failures}))
    quit(0 if failures.is_empty() else 1)
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--godot', required=True)
    parser.add_argument('--root', type=Path, default=Path.cwd())
    parser.add_argument('--logs', type=Path, default=Path('ci-logs'))
    args = parser.parse_args()
    root, logs = args.root.resolve(), args.logs.resolve()
    logs.mkdir(parents=True, exist_ok=True)
    prefix = [str(Path(args.godot).resolve()), '--headless', '--path', str(root)]
    run_checked(prefix + ['--editor', '--import', '--quit'], cwd=root, log_path=logs / 'import.log')
    output = run_checked(prefix + ['--editor', '--quit-after', '120'], cwd=root,
                         log_path=logs / 'editor.log')
    if not re.search(r'GDLink v\d', output):
        raise RuntimeError('Editor did not print the GDLink startup banner')
    probe = root / f'.gdlink_catalogue_probe_{os.getpid()}.gd'
    created = False
    try:
        with probe.open('x', encoding='utf-8') as handle:
            created = True
            handle.write(CATALOGUE_GATE)
        output = run_checked(prefix + ['-s', str(probe)], cwd=root, log_path=logs / 'catalogue.log')
        if 'PUBLIC_CATALOGUE ' not in output:
            raise RuntimeError('Catalogue probe produced no result')
    finally:
        if created:
            probe.unlink(missing_ok=True)
            probe.with_suffix(probe.suffix + '.uid').unlink(missing_ok=True)
    examples = sorted((root / 'examples').glob('*.tscn'))
    if not examples:
        raise RuntimeError('Public checkout has no examples to test')
    for example in examples:
        run_checked(prefix + ['res://examples/' + example.name, '--quit-after', '180'], cwd=root,
                    log_path=logs / (example.stem + '.log'), timeout=120)
    controls = Path(__file__).resolve().with_name('check_examples.gd')
    output = run_checked(prefix + ['--fixed-fps', '60', '--script', str(controls)],
                         cwd=root, log_path=logs / 'controls.log', timeout=120)
    if 'PASS: tutorial controls and bounds' not in output:
        raise RuntimeError('Example interaction checks did not finish')
    print(f'PASS: editor, catalogue and {len(examples)} examples')


if __name__ == '__main__':
    try:
        main()
    except (OSError, RuntimeError, subprocess.TimeoutExpired) as exc:
        print(f'FAIL: {exc}', file=sys.stderr)
        sys.exit(1)
