#!/usr/bin/env python3
"""Check source and installed README links with relocatable GNUInstallDirs."""
import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest
from urllib.parse import unquote, urlsplit
from urllib.request import url2pathname

ARGS = None


class InstalledDocs(unittest.TestCase):
    def run_command(self, command, env=None):
        result = subprocess.run(command, env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                universal_newlines=True, timeout=60)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        return result.stdout

    def check_link(self, readme, header):
        match = re.search(r"\[public API\]\(([^)]+)\)", readme.read_text(encoding="utf-8"))
        self.assertIsNotNone(match)
        uri = urlsplit(match.group(1))
        self.assertIn(uri.scheme, ("", "file"))
        self.assertEqual(uri.fragment, "")
        self.assertEqual(uri.query, "")
        target = Path(url2pathname(("//" + uri.netloc if uri.netloc else "") + uri.path)) if uri.scheme == "file" else Path(unquote(uri.path))
        if not target.is_absolute():
            target = readme.parent / target
        self.assertTrue(target.is_file(), f"{readme}: {match.group(1)} -> {target}")
        self.assertEqual(target.resolve(), header.resolve())
        self.assertEqual(target.read_bytes(), header.read_bytes())

    def test_source_and_install_layouts(self):
        original = (ARGS.source / "README.md").read_bytes()
        self.check_link(ARGS.source / "README.md", ARGS.source / "include/xxdemangle/xxdemangle.h")
        ARGS.work.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(prefix="xxdemangle-docs-", dir=ARGS.work) as temporary:
            root = Path(temporary)
            source, build = root / "source", root / "build"
            source.mkdir()
            for name in ("src", "include", "cmake", "docs"):
                shutil.copytree(ARGS.source / name, source / name)
            for name in ("CMakeLists.txt", "README.md", "LICENSE"):
                shutil.copyfile(ARGS.source / name, source / name)
            (source / "README.md").chmod(0o444)
            symlinks = True
            probe = root / "symlink-probe"
            try:
                probe.symlink_to(source / "README.md")
                probe.unlink()
            except OSError:
                symlinks = False
            version = re.search(r"cmake version (\d+)\.(\d+)", self.run_command([ARGS.cmake, "--version"]))
            symlinks = symlinks and tuple(map(int, version.groups())) >= (3, 22)
            layouts = (
                ("default", "include", "share/doc/xxdemangle", False),
                ("in-place", "include", str(source), False),
                ("relative", "API Headers", "manual/docs", False),
                ("escaped", "API #1/100% (C)", "Manual #2/100% (D)", False),
                ("absolute-include", None, "manual docs", False),
                ("absolute-doc", "API #1/100% (C)", None, False),
                ("absolute-both", None, None, False),
                ("destdir", "include", "share/doc/xxdemangle", True),
                ("destdir-include", None, "manual #1", True),
                ("destdir-doc", "API #1/100% (C)", None, True),
                ("destdir-both", None, None, True),
            )
            for mode in ("COPY", "SYMLINK"):
                if mode == "SYMLINK" and not symlinks:
                    with self.subTest(mode=mode):
                        self.skipTest("host or CMake cannot install file symlinks")
                    continue
                for label, include, doc, stage in layouts:
                    if label == "in-place" and mode != "COPY":
                        continue
                    if stage and os.name == "nt":
                        continue  # CMake does not support DESTDIR with Windows drive prefixes.
                    with self.subTest(layout=label, mode=mode):
                        case = root / (mode + "-" + label)
                        prefix = case / "actual prefix #1"
                        include = include if include is not None else str(case / "absolute API #1/100% (C)")
                        doc = doc if doc is not None else str(case / "absolute Docs #1/100% (D)")
                        command = [ARGS.cmake, "-S", str(source), "-B", str(build), "-G", ARGS.generator,
                                   "-DCMAKE_C_COMPILER=" + ARGS.compiler, "-DCMAKE_BUILD_TYPE=" + ARGS.config,
                                   "-DCMAKE_INSTALL_PREFIX=" + str(case / "configured prefix"),
                                   "-DCMAKE_INSTALL_INCLUDEDIR=" + include, "-DCMAKE_INSTALL_DOCDIR=" + doc,
                                   "-DXXDEMANGLE_BUILD_TESTS=OFF", "-DXXDEMANGLE_BUILD_PRIVATE_TESTS=OFF",
                                   "-DXXDEMANGLE_BUILD_CLI=OFF", "-DBUILD_SHARED_LIBS=OFF"]
                        if ARGS.platform:
                            command += ["-A", ARGS.platform]
                        if ARGS.toolset:
                            command += ["-T", ARGS.toolset]
                        self.run_command(command)
                        self.run_command([ARGS.cmake, "--build", str(build), "--config", ARGS.config, "--parallel", "1"])
                        env = os.environ.copy()
                        env.pop("DESTDIR", None)
                        env["CMAKE_INSTALL_MODE"] = mode
                        include_dir = Path(include) if Path(include).is_absolute() else prefix / include
                        doc_dir = Path(doc) if Path(doc).is_absolute() else prefix / doc
                        if stage:
                            env["DESTDIR"] = str(case / "stage #1")
                        actual_doc = Path(env.get("DESTDIR", "") + str(doc_dir))
                        actual_include = Path(env.get("DESTDIR", "") + str(include_dir))
                        install = [ARGS.cmake, "--install", str(build), "--config", ARGS.config, "--prefix", str(prefix)]
                        self.run_command(install, env)
                        readme, header = actual_doc / "README.md", actual_include / "xxdemangle/xxdemangle.h"
                        if label == "in-place":
                            self.assertEqual(readme.read_bytes(), original)
                            self.check_link(readme, source / "include/xxdemangle/xxdemangle.h")
                            continue
                        if mode == "SYMLINK":
                            self.assertTrue(readme.is_symlink())
                        self.check_link(readme, header)
                        readme.chmod(0o444)
                        self.run_command(install, env)
                        self.check_link(readme, header)
                        self.assertEqual((source / "README.md").read_bytes(), original)
                        if label == "default" and symlinks:
                            readme.unlink()
                            readme.symlink_to(source / "README.md")
                            self.run_command(install, env)
                            self.check_link(readme, header)
                            self.assertEqual((source / "README.md").read_bytes(), original)
                        if label == "absolute-doc":
                            for replacement in (case / "actual prefix #2", prefix, case / "actual prefix #3"):
                                self.run_command(install[:-1] + [str(replacement)], env)
                                self.check_link(readme, replacement / include / "xxdemangle/xxdemangle.h")
                        manifest = (build / "install_manifest.txt").read_text(encoding="utf-8")
                        self.assertIn(str(doc_dir / "README.md").replace("\\", "/"), manifest.splitlines())
        self.assertEqual((ARGS.source / "README.md").read_bytes(), original)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, required=True)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--cmake", required=True)
    parser.add_argument("--compiler", required=True)
    parser.add_argument("--generator", required=True)
    parser.add_argument("--config", default="Release")
    parser.add_argument("--platform", default="")
    parser.add_argument("--toolset", default="")
    ARGS, remaining = parser.parse_known_args()
    unittest.main(argv=[__file__, *remaining])
