#!/usr/bin/env python3
"""Inline the logo into web/index.html:  build_web.py <logo.png> <out.html>"""
import base64
import pathlib
import sys

root = pathlib.Path(__file__).resolve().parent.parent
logo = "data:image/png;base64," + base64.b64encode(pathlib.Path(sys.argv[1]).read_bytes()).decode()
out = pathlib.Path(sys.argv[2])
out.parent.mkdir(parents=True, exist_ok=True)
out.write_text((root / "web/index.html").read_text("utf-8").replace("{{LOGO}}", logo), "utf-8")
