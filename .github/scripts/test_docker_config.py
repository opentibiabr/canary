#!/usr/bin/env python3
"""Tests of docker/config.sh, also as start.sh runs it, which writes the values of an .env file into config.lua."""

import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SCRIPT = ROOT / "docker" / "config.sh"
CONFIG = 'mapDownloadUrl = ""\ntoggleDownloadMap = false\nmysqlPass = "root"\nmysqlPort = 3306\nserverName = "Canary"\n'


class DockerConfigTest(unittest.TestCase):
    def configure(self, env: str, *arguments: str) -> list[str]:
        with tempfile.TemporaryDirectory() as folder:
            config = Path(folder, "config.lua")
            config.write_text(CONFIG, encoding="utf-8", newline="\n")
            Path(folder, ".env").write_text(env, encoding="utf-8", newline="\n")
            shutil.copy(SCRIPT, folder)
            subprocess.run(["bash", "config.sh", *arguments], cwd=folder, check=True, capture_output=True, text=True)
            return config.read_text(encoding="utf-8").splitlines()

    def test_keeps_the_ampersands_of_a_map_address(self) -> None:
        lines = self.configure("CANARY_MAP_URL=https://example.com/map.otbm?a=1&b=2\n")
        self.assertIn('mapDownloadUrl = "https://example.com/map.otbm?a=1&b=2"', lines)
        self.assertIn("toggleDownloadMap = true", lines)

    def test_escapes_what_lua_and_sed_read_as_special(self) -> None:
        lines = self.configure('CANARY_DB_PASSWORD=a|b&c\\d"e\n')
        self.assertIn('mysqlPass = "a|b&c\\\\d\\"e"', lines)

    def test_escapes_the_values_of_the_command_line(self) -> None:
        lines = self.configure("CANARY_DB_PORT=3307\n", "serverName", "Fire & Ice")
        self.assertIn('serverName = "Fire & Ice"', lines)

    def test_reads_a_file_saved_on_windows(self) -> None:
        lines = self.configure("CANARY_DB_PORT=3307\r\n\r\nCANARY_DB_PASSWORD=secret\r\n")
        self.assertIn("mysqlPort = 3307", lines)
        self.assertIn('mysqlPass = "secret"', lines)

    def test_reads_a_last_line_without_a_line_break(self) -> None:
        self.assertIn('mysqlPass = "secret"', self.configure("CANARY_DB_PASSWORD=secret"))

    def test_writes_numbers_and_booleans_without_quotes(self) -> None:
        lines = self.configure("CANARY_DB_PORT=3307\ntoggleDownloadMap=true\n")
        self.assertIn("mysqlPort = 3307", lines)
        self.assertIn("toggleDownloadMap = true", lines)

    def test_start_script_configures_a_new_server(self) -> None:
        with tempfile.TemporaryDirectory() as folder:
            docker = Path(folder, "docker")
            docker.mkdir()
            Path(folder, "config.lua.dist").write_text(CONFIG, encoding="utf-8", newline="\n")
            Path(docker, ".env").write_text("CANARY_DB_PASSWORD=secret\n", encoding="utf-8", newline="\n")
            shutil.copy(SCRIPT, docker)
            shutil.copy(ROOT / "start.sh", folder)
            # "true" stands for the server, and "q" ends the loop that starts it again
            subprocess.run(["bash", "start.sh", "true"], cwd=folder, input="q", timeout=60, capture_output=True, text=True)
            self.assertIn('mysqlPass = "secret"', Path(folder, "config.lua").read_text(encoding="utf-8").splitlines())


if __name__ == "__main__":
    unittest.main()
